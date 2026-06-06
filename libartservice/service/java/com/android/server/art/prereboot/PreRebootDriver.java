/*
 * Copyright (C) 2024 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

package com.android.server.art.prereboot;

import static com.android.server.art.IDexoptChrootSetup.CHROOT_DIR;

import android.annotation.Hide;
import android.annotation.NonNull;
import android.annotation.Nullable;
import android.content.Context;
import android.os.ArtModuleServiceManager;
import android.os.Build;
import android.os.CancellationSignal;
import android.os.RemoteException;
import android.os.ServiceSpecificException;
import android.system.ErrnoException;
import android.system.Os;

import androidx.annotation.RequiresApi;

import com.android.internal.annotations.VisibleForTesting;
import com.android.server.LocalManagerRegistry;
import com.android.server.art.ArtJni;
import com.android.server.art.ArtManagerLocal;
import com.android.server.art.ArtModuleServiceInitializer;
import com.android.server.art.GlobalInjector;
import com.android.server.art.IArtd;
import com.android.server.art.IDexoptChrootSetup;
import com.android.server.art.PreRebootDexoptJob;
import com.android.server.art.ReasonMapping;
import com.android.server.art.model.BatchDexoptParams;
import com.android.server.art.prereboot.PreRebootManagerInterface.SystemRequirementException;
import com.android.server.art.proto.PreRebootStats.FailureReason;
import com.android.server.art.proto.PreRebootStats.Status;
import com.android.server.art.utils.ArtdRefCache;
import com.android.server.art.utils.AsLog;
import com.android.server.art.utils.Utils;
import com.android.server.pm.PackageManagerLocal;

import dalvik.system.DelegateLastClassLoader;

import libcore.io.Streams;

import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.Objects;

/**
 * Drives Pre-reboot Dexopt, through reflection.
 *
 * DO NOT use this class directly. Use {@link PreRebootDexoptJob}.
 *
 * During Pre-reboot Dexopt, the old version of this code is run.
 */
@Hide
@RequiresApi(Build.VERSION_CODES.VANILLA_ICE_CREAM)
public class PreRebootDriver {
    @NonNull private final Injector mInjector;

    public PreRebootDriver(@NonNull Context context, @NonNull ArtManagerLocal artManagerLocal) {
        this(new Injector(context, artManagerLocal));
    }

    @VisibleForTesting
    public PreRebootDriver(@NonNull Injector injector) {
        mInjector = injector;
    }

    /**
     * Runs Pre-reboot Dexopt and returns the result.
     *
     * @param otaSlot The slot that contains the OTA update, "_a" or "_b", or null for a Mainline
     *         update.
     * @param mapSnapshotsForOta Whether to map/unmap snapshots. Only applicable to an OTA update.
     */
    public @NonNull PreRebootResult run(@Nullable String otaSlot, boolean mapSnapshotsForOta,
            @NonNull CancellationSignal cancellationSignal, @NonNull String reason) {
        Utils.check(reason == ReasonMapping.REASON_PRE_REBOOT_DEXOPT
                || reason == ReasonMapping.REASON_PRE_REBOOT_DEXOPT_SYNC);
        try {
            try (var snapshot = mInjector.getPackageManagerLocal().withFilteredSnapshot()) {
                BatchDexoptParams params = mInjector.getArtManagerLocal().getBatchDexoptParams(
                        snapshot, reason, cancellationSignal);
                if (!cancellationSignal.isCanceled()) {
                    setUp(otaSlot, mapSnapshotsForOta);
                    runFromChroot(cancellationSignal, snapshot, params, reason);
                }
            }
            return new PreRebootResult(Status.STATUS_FINISHED);
        } catch (RemoteException e) {
            Utils.logArtdException(e);
            return new PreRebootResult(Status.STATUS_FAILED);
        } catch (ServiceSpecificException e) {
            AsLog.e("Failed to set up chroot", e);
            return new PreRebootResult(Status.STATUS_FAILED, FailureReason.FAILURE_CHROOT_SETUP);
        } catch (SystemRequirementException e) {
            AsLog.e("System requirement check failed", e);
            return new PreRebootResult(Status.STATUS_ABORTED_SYSTEM_REQUIREMENTS);
        } catch (ReflectiveOperationException e) {
            Throwable cause = e.getCause();
            if (cause != null
                    && cause.getClass().getName().equals(
                            SystemRequirementException.class.getName())) {
                // For future use only. Can't happen for now.
                AsLog.e("System requirement check failed in chroot", cause);
                return new PreRebootResult(Status.STATUS_ABORTED_SYSTEM_REQUIREMENTS);
            } else {
                AsLog.wtf("Failed to run Pre-reboot Dexopt", e);
                return new PreRebootResult(Status.STATUS_FAILED);
            }
        } catch (IOException | ErrnoException e) {
            AsLog.e("Failed to create a class loader for the new service-art.jar", e);
            return new PreRebootResult(Status.STATUS_FAILED, FailureReason.FAILURE_CLASS_LOADER);
        } finally {
            try {
                // No need to pass `mapSnapshotsForOta` because `setUp` stores this information in a
                // temp file.
                tearDown();
            } catch (RemoteException e) {
                Utils.logArtdException(e);
            } catch (ServiceSpecificException | IOException e) {
                AsLog.e("Failed to tear down chroot", e);
            }
        }
    }

    public void test() {
        boolean teardownAttempted = false;
        try {
            setUp(null /* otaSlot */, false /* mapSnapshotsForOta */);
            // Ideally, we should try dexopting some packages here. However, it's not trivial to
            // pass a package list into chroot. Besides, we need to generate boot images even if we
            // dexopt only one package, and that can easily make the test fail the CTS quality
            // requirement on test duration (<30s).
            teardownAttempted = true;
            tearDown();
        } catch (SystemRequirementException e) {
            throw new AssertionError("System requirement check failed", e);
        } catch (RemoteException | IOException e) {
            throw new AssertionError("Unexpected exception", e);
        } finally {
            if (!teardownAttempted) {
                try {
                    tearDown();
                } catch (RemoteException | IOException | RuntimeException e) {
                    // Do nothing.
                }
            }
        }
    }

    public void maybeCleanUpChroot() {
        if (!Files.exists(Paths.get(CHROOT_DIR))) {
            return;
        }
        try {
            ArtJni.ensureNoProcessInDir(CHROOT_DIR, 5000 /* timeoutMs */);
            mInjector.getDexoptChrootSetup().tearDown(true /* allowConcurrent */);
        } catch (RemoteException e) {
            Utils.logArtdException(e);
        } catch (ServiceSpecificException | IOException e) {
            AsLog.e("Failed to clean up leftover chroot", e);
        }
    }

    private void setUp(@Nullable String otaSlot, boolean mapSnapshotsForOta)
            throws RemoteException, SystemRequirementException {
        mInjector.getDexoptChrootSetup().setUp(otaSlot, mapSnapshotsForOta);
        if (!mInjector.getArtd().checkPreRebootSystemRequirements(CHROOT_DIR)) {
            throw new SystemRequirementException("See logs for details");
        }
        mInjector.getDexoptChrootSetup().init();
    }

    private void tearDown() throws RemoteException, IOException {
        // In general, the teardown unmounts apexes and partitions. Any open files in the chroot
        // environment, including the executables of running processes and the files opened by them,
        // can keep the mounts busy so that they cannot be unmounted, preventing the teardown from
        // succeeding. Therefore, it is important to make sure no process is running in the chroot
        // environment.
        //
        // At this point, it is true that no process in the chroot environment is expected to be
        // running because:
        // 1. During `PreRebootManager.run` (called by `runFromChroot`), any `artd` calls block
        //    until all child processes of `artd` involved in the call have terminated, even upon
        //    cancellation.
        // 2. At the end of `PreRebootManager.run`, the method proactively stops the `artd` process
        //    itself.
        //
        // As a final guarantee, we call `ensureNoProcessInDir` to wait for any running processes to
        // exit. If they don't exit in 2 seconds, `ensureNoProcessInDir` will then kill them.
        ArtJni.ensureNoProcessInDir(CHROOT_DIR, 2000 /* timeoutMs */);
        mInjector.getDexoptChrootSetup().tearDown(false /* allowConcurrent */);
    }

    private void runFromChroot(@NonNull CancellationSignal cancellationSignal,
            @NonNull PackageManagerLocal.FilteredSnapshot snapshot,
            @NonNull BatchDexoptParams params, @NonNull String reason)
            throws ReflectiveOperationException, IOException, ErrnoException {
        // Load the new `service-art.jar` on top of the current classloader, which has the old
        // system server, framework, and Libcore.
        // Note that the current classloader also includes the old `service-art.jar`, so this load
        // inevitably introduces duplicate classes. We use `DelegateLastClassLoader` so that the
        // classes in the new `service-art.jar` shadow the old ones, to make sure only new classes
        // are used. Be careful not to pass an instance of a class between the old `service-art.jar`
        // and the new `service-art.jar` (across the API boundary in `PreRebootManagerInterface`,
        // either as a parameter or a return value).
        // For this reason, a serialized protobuf is used for passing `BatchDexoptParams`.
        String chrootArtDir = CHROOT_DIR + "/apex/com.android.art";
        String dexPath = chrootArtDir + "/javalib/service-art.jar";

        // We load the dex file into the memory and close it. In this way, the classloader won't
        // prevent unmounting even if it fails to unload.
        ClassLoader classLoader;
        FileDescriptor memfd = Os.memfd_create("in memory from " + dexPath, 0 /* flags */);
        try (FileOutputStream out = new FileOutputStream(memfd);
                InputStream in = new FileInputStream(dexPath)) {
            Streams.copy(in, out);
            classLoader = new DelegateLastClassLoader("/proc/self/fd/" + memfd.getInt$(),
                    this.getClass().getClassLoader() /* parent */);
        }

        Class<?> preRebootManagerClass =
                classLoader.loadClass("com.android.server.art.prereboot.PreRebootManager");
        // Check if the dex file is loaded successfully. Note that the constructor of
        // `DelegateLastClassLoader` does not throw when the load fails.
        if (preRebootManagerClass == PreRebootManager.class) {
            throw new IllegalStateException(String.format("Failed to load %s", dexPath));
        }
        Object preRebootManager = preRebootManagerClass.getConstructor().newInstance();
        preRebootManagerClass
                .getMethod("run", ArtModuleServiceManager.class, Context.class,
                        CancellationSignal.class, PackageManagerLocal.FilteredSnapshot.class,
                        byte[].class, String.class)
                .invoke(preRebootManager, ArtModuleServiceInitializer.getArtModuleServiceManager(),
                        mInjector.getContext(), cancellationSignal, snapshot,
                        params.toProto().toByteArray(), reason);
    }

    /**
     * @param success {@link Status.STATUS_FINISHED} if successful, {@link Status.STATUS_FAILED} if
     *         Pre-reboot dexopt failed (including failed to perform the system requirement check)
     *         or {@link Status.STATUS_ABORTED_SYSTEM_REQUIREMENTS} if system requirements are not
     *         met.
     * @param failureStatus A value indicating the failure reason, if {@code status} is {@link
     *         Status.STATUS_FAILED}. Ignored otherwise.
     */
    public record PreRebootResult(@NonNull Status status, @NonNull FailureReason failureReason) {
        public PreRebootResult(@NonNull Status status) {
            this(status, FailureReason.FAILURE_UNSPECIFIED);
        }
    }

    /**
     * Injector pattern for testing purpose.
     */
    @Hide
    @VisibleForTesting
    public static class Injector {
        @NonNull private final Context mContext;
        @NonNull private final ArtManagerLocal mArtManagerLocal;

        Injector(@NonNull Context context, @NonNull ArtManagerLocal artManagerLocal) {
            mContext = context;
            mArtManagerLocal = artManagerLocal;
        }

        @NonNull
        public Context getContext() {
            return mContext;
        }

        @NonNull
        public IDexoptChrootSetup getDexoptChrootSetup() {
            return GlobalInjector.getInstance().getDexoptChrootSetup();
        }

        @NonNull
        public IArtd getArtd() {
            return ArtdRefCache.getInstance().getArtd();
        }

        @NonNull
        public ArtManagerLocal getArtManagerLocal() {
            return mArtManagerLocal;
        }

        @NonNull
        public PackageManagerLocal getPackageManagerLocal() {
            return Objects.requireNonNull(
                    LocalManagerRegistry.getManager(PackageManagerLocal.class));
        }
    }
}
