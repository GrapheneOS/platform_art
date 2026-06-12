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

package com.android.server.art;

import android.annotation.Hide;
import android.os.Build;

import androidx.annotation.NonNull;
import androidx.annotation.RequiresApi;

import com.android.server.art.model.DetailedDexInfo;
import com.android.server.art.model.DexMetadata;
import com.android.server.art.utils.Utils;
import com.android.server.art.utils.Utils.Abi;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * A class to report dex2oat metrics to StatsD.
 */
@Hide
@RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
public class Dex2OatStatsReporter {
    private static int translateCompilerFilter(String compilerFilter) {
        return switch (compilerFilter) {
            case "assume-verified" ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_ASSUMED_VERIFIED;
            case "verify" ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_VERIFY;
            case "space-profile" ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_SPACE_PROFILE;
            case "space" ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_SPACE;
            case "speed-profile" ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_SPEED_PROFILE;
            case "speed" ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_SPEED;
            case "everything-profile" ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_EVERYTHING_PROFILE;
            case "everything" ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_EVERYTHING;
            case "skip" ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_SKIP;
            default ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__COMPILER_FILTER__ART_COMPILATION_FILTER_UNKNOWN;
        };
    }

    private static int translateCompilationReason(String compilationReason) {
        return switch (compilationReason) {
            case ReasonMapping.REASON_FIRST_BOOT ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_FIRST_BOOT;
            case ReasonMapping.REASON_BOOT_AFTER_OTA ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_BOOT_AFTER_OTA;
            case ReasonMapping.REASON_BOOT_AFTER_MAINLINE_UPDATE ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_BOOT_AFTER_MAINLINE_UPDATE;
            case ReasonMapping.REASON_INSTALL ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INSTALL;
            case ReasonMapping.REASON_BG_DEXOPT ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_BG_DEXOPT;
            case ReasonMapping.REASON_CMDLINE ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_CMDLINE;
            case ReasonMapping.REASON_INACTIVE ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INACTIVE;
            case ReasonMapping.REASON_PRE_REBOOT_DEXOPT ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_AB_OTA;
            case ReasonMapping.REASON_INSTALL_FAST ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INSTALL_FAST;
            case ReasonMapping.REASON_INSTALL_BULK ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INSTALL_BULK;
            case ReasonMapping.REASON_INSTALL_BULK_SECONDARY ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INSTALL_BULK_SECONDARY;
            case ReasonMapping.REASON_INSTALL_BULK_DOWNGRADED ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INSTALL_BULK_DOWNGRADED;
            case ReasonMapping.REASON_INSTALL_BULK_SECONDARY_DOWNGRADED ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_INSTALL_BULK_SECONDARY_DOWNGRADED;
            default ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__COMPILATION_REASON__ART_COMPILATION_REASON_UNKNOWN;
        };
    }

    private static int translateIsa(String isa) {
        return switch (isa) {
            case "arm" -> ArtStatsLog.ART_DEX2_OAT_REPORTED__ISA__ART_ISA_ARM;
            case "arm64" -> ArtStatsLog.ART_DEX2_OAT_REPORTED__ISA__ART_ISA_ARM64;
            case "riscv64" -> ArtStatsLog.ART_DEX2_OAT_REPORTED__ISA__ART_ISA_RISCV64;
            case "x86" -> ArtStatsLog.ART_DEX2_OAT_REPORTED__ISA__ART_ISA_X86;
            case "x86_64" -> ArtStatsLog.ART_DATUM_DELTA_REPORTED__ISA__ART_ISA_X86_64;
            default -> ArtStatsLog.ART_DEX2_OAT_REPORTED__ISA__ART_ISA_UNKNOWN;
        };
    }

    private static int translateDexMetadataType(@DexMetadata.Type int dexMetadataType) {
        return switch (dexMetadataType) {
            case DexMetadata.TYPE_PROFILE ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_PROFILE;
            case DexMetadata.TYPE_VDEX ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_VDEX;
            case DexMetadata.TYPE_PROFILE_AND_VDEX ->
                ArtStatsLog
                        .ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_PROFILE_AND_VDEX;
            case DexMetadata.TYPE_NONE ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_NONE;
            case DexMetadata.TYPE_ERROR ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_ERROR;
            case DexMetadata.TYPE_UNKNOWN ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_UNKNOWN;
            default ->
                ArtStatsLog.ART_DEX2_OAT_REPORTED__DEX_METADATA_TYPE__ART_DEX_METADATA_TYPE_UNKNOWN;
        };
    }

    private static int getApkType(DetailedDexInfo dexInfo) {
        if (dexInfo instanceof PrimaryDexUtils.PrimaryDexInfo primaryDexInfo) {
            return primaryDexInfo.splitName() == null
                    ? ArtStatsLog.ART_DEX2_OAT_REPORTED__APK_TYPE__ART_APK_TYPE_BASE
                    : ArtStatsLog.ART_DEX2_OAT_REPORTED__APK_TYPE__ART_APK_TYPE_SPLIT;
        } else if (dexInfo instanceof DexUseManagerLocal.CheckedSecondaryDexInfo) {
            return ArtStatsLog.ART_DEX2_OAT_REPORTED__APK_TYPE__ART_APK_TYPE_SECONDARY;
        }
        return ArtStatsLog.ART_DEX2_OAT_REPORTED__APK_TYPE__ART_APK_TYPE_UNKNOWN;
    }

    public static class Session {
        private final int mAppId;
        private final DexMetadataHelper.DexMetadataInfo mDmInfo;
        private final DetailedDexInfo mDexInfo;
        private String mCompilerFilter;
        private final String mCompilationReason;
        private final List<Abi> mAbis;

        private boolean mIsEnabled = true;
        private boolean mUseCompOS = false;
        private final Map<Abi, Result> mResultsToRecord = new HashMap<>();

        public Session(int appId, @NonNull DexMetadataHelper.DexMetadataInfo dmInfo,
                @NonNull DetailedDexInfo dexInfo, @NonNull String compilerFilter,
                @NonNull String compilationReason, @NonNull List<Abi> abis) {
            mAppId = appId;
            mDmInfo = dmInfo;
            mDexInfo = dexInfo;
            mCompilerFilter = compilerFilter;
            mCompilationReason = compilationReason;
            mAbis = new ArrayList<>(abis);

            // By default, set the results for all ABIs to "Not Run"
            for (Abi abi : abis) {
                mResultsToRecord.put(abi,
                        new Result(
                                Dex2OatResult.notRun(), 0L /* sizeBytes */, 0L /* wallTimeMs */));
            }
        }

        public void setUseCompOS(boolean useCompOS) {
            mUseCompOS = useCompOS;
        }

        public void disable() {
            mIsEnabled = false;
        }

        public void setCompilerFilter(@NonNull String compilerFilter) {
            mCompilerFilter = compilerFilter;
        }

        public void recordResultForAbi(
                @NonNull Abi abi, @NonNull Dex2OatResult result, long sizeBytes, long wallTimeMs) {
            mResultsToRecord.replace(abi, new Result(result, sizeBytes, wallTimeMs));
            mAbis.remove(abi);
        }

        public void recordResultForRemainingAbis(@NonNull Dex2OatResult result) {
            for (Abi abi : mAbis) {
                mResultsToRecord.replace(
                        abi, new Result(result, 0L /* sizeBytes */, 0L /* wallTimeMs */));
            }
            mAbis.clear();
        }

        public void report() {
            if (!mIsEnabled) {
                return;
            }

            for (Map.Entry<Abi, Result> entry : mResultsToRecord.entrySet()) {
                Abi abi = entry.getKey();
                Result result = entry.getValue();
                ArtStatsLog.write(ArtStatsLog.ART_DEX2OAT_REPORTED, mAppId,
                        translateCompilerFilter(mCompilerFilter),
                        translateCompilationReason(mCompilationReason),
                        translateDexMetadataType(mDmInfo.type()), getApkType(mDexInfo),
                        translateIsa(abi.isa()), result.dex2OatResult.status,
                        result.dex2OatResult.exitCode, result.dex2OatResult.signal,
                        (int) (result.sizeBytes / 1024), (int) result.wallTimeMs, mUseCompOS);
            }
        }

        public record Result(Dex2OatResult dex2OatResult, long sizeBytes, long wallTimeMs) {}
    }

    public record Dex2OatResult(int status, int exitCode, int signal) {
        public static Dex2OatResult notRun() {
            return baseResultWithStatus(
                    ArtStatsLog.ART_DEX2_OAT_REPORTED__RESULT_STATUS__EXEC_RESULT_STATUS_NOT_RUN);
        }

        public static Dex2OatResult exited(int exitCode) {
            return new Dex2OatResult(
                    ArtStatsLog.ART_DEX2_OAT_REPORTED__RESULT_STATUS__EXEC_RESULT_STATUS_EXITED,
                    exitCode, 0 /* signal */);
        }

        public static Dex2OatResult cancelled() {
            return baseResultWithStatus(
                    ArtStatsLog.ART_DEX2_OAT_REPORTED__RESULT_STATUS__EXEC_RESULT_STATUS_CANCELLED);
        }

        public static Dex2OatResult failedToStart() {
            return baseResultWithStatus(ArtStatsLog
                            .ART_DEX2_OAT_REPORTED__RESULT_STATUS__EXEC_RESULT_STATUS_START_FAILED);
        }

        private static Dex2OatResult baseResultWithStatus(int status) {
            return new Dex2OatResult(status, -1 /* exitCode */, 0 /* signal */);
        }
    }
}
