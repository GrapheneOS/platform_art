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

import static com.google.common.truth.Truth.assertThat;

import static org.mockito.Mockito.doReturn;
import static org.mockito.Mockito.lenient;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.when;

import androidx.test.filters.SmallTest;

import com.android.server.art.ArtManagerLocal;
import com.android.server.art.ArtStatsLog;
import com.android.server.art.PreRebootDexoptJob;
import com.android.server.art.model.DexoptStatus;
import com.android.server.art.model.DexoptStatus.DexContainerFileDexoptStatus;
import com.android.server.art.prereboot.PreRebootDriver.PreRebootResult;
import com.android.server.art.proto.PreRebootStats;
import com.android.server.art.proto.PreRebootStats.FailureReason;
import com.android.server.art.proto.PreRebootStats.JobRun;
import com.android.server.art.proto.PreRebootStats.JobType;
import com.android.server.art.proto.PreRebootStats.Status;
import com.android.server.art.testing.MockClock;
import com.android.server.art.testing.PreRebootStatsReporterHarness;
import com.android.server.pm.PackageManagerLocal;

import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.mockito.Mock;
import org.mockito.junit.MockitoJUnitRunner;

import java.io.FileInputStream;
import java.io.InputStream;
import java.util.List;

@SmallTest
@RunWith(MockitoJUnitRunner.StrictStubs.class)
public class PreRebootStatsReporterTest {
    private static final String PKG_NAME_FOO = "com.example.foo";
    private static final String PKG_NAME_BAR = "com.example.bar";
    private static final String PKG_NAME_BAZ = "com.example.baz";

    @Mock private PackageManagerLocal mPackageManagerLocal;
    @Mock private PackageManagerLocal.FilteredSnapshot mSnapshot;
    @Mock private ArtManagerLocal mArtManagerLocal;
    private PreRebootStatsReporterHarness mReporterHarness;
    private PreRebootStatsReporter.Injector mInjector;
    private MockClock mMockClock;

    @Before
    public void setUp() throws Exception {
        mReporterHarness = new PreRebootStatsReporterHarness();
        mInjector = mReporterHarness.getInjector();
        mMockClock = new MockClock();

        lenient().when(mPackageManagerLocal.withFilteredSnapshot()).thenReturn(mSnapshot);

        lenient().when(mInjector.getPackageManagerLocal()).thenReturn(mPackageManagerLocal);
        lenient().when(mInjector.getArtManagerLocal()).thenReturn(mArtManagerLocal);
        lenient().when(mInjector.getClock()).thenReturn(mMockClock);
    }

    @Test
    public void testSuccess() throws Exception {
        var reporter = mReporterHarness.createStatsReporter();

        mMockClock.setCurrentTimeMillis(50l);
        reporter.recordJobScheduled(
                PreRebootDexoptJob.JobSynchronicity.ASYNC, false /* isOtaUpdate */);
        checkProto(PreRebootStats.newBuilder()
                        .setStatus(Status.STATUS_SCHEDULED)
                        .setJobType(JobType.JOB_TYPE_MAINLINE)
                        .setJobSynchronicity(
                                PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                        .setJobScheduledTimestampMillis(50)
                        .build());

        {
            mMockClock.setCurrentTimeMillis(200l);
            reporter.recordJobStarted();
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(0)
                            .setOptimizedPackageCount(0)
                            .setFailedPackageCount(0)
                            .setTotalPackageCount(0)
                            .setPackagesWithArtifactsBeforeRebootCount(0)
                            .build());

            var reporterInChroot = mReporterHarness.createStatsReporter();
            var progressSession = reporterInChroot.new ProgressSession();

            progressSession.recordProgress(1 /* skippedPackageCount */,
                    2 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                    10 /* totalPackageCount */, 4 /* packagesWithArtifactsBeforeRebootCount */);
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(2)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(4)
                            .build());

            mMockClock.setCurrentTimeMillis(300l);
            reporter.recordJobEnded(new PreRebootResult(Status.STATUS_FINISHED));
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_FINISHED)
                            .setFailureReason(FailureReason.FAILURE_UNSPECIFIED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(200)
                                            .setJobEndedTimestampMillis(300))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(2)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(4)
                            .build());
        }

        {
            mMockClock.setCurrentTimeMillis(400l);
            reporter.recordJobStarted();
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(200)
                                            .setJobEndedTimestampMillis(300))
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(400))
                            .setSkippedPackageCount(0)
                            .setOptimizedPackageCount(0)
                            .setFailedPackageCount(0)
                            .setTotalPackageCount(0)
                            .setPackagesWithArtifactsBeforeRebootCount(0)
                            .build());

            var reporterInChroot = mReporterHarness.createStatsReporter();
            var progressSession = reporterInChroot.new ProgressSession();

            progressSession.recordProgress(1 /* skippedPackageCount */,
                    6 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                    10 /* totalPackageCount */, 8 /* packagesWithArtifactsBeforeRebootCount */);
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(200)
                                            .setJobEndedTimestampMillis(300))
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(400))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(6)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(8)
                            .build());

            mMockClock.setCurrentTimeMillis(600l);
            reporter.recordJobEnded(new PreRebootResult(Status.STATUS_FINISHED));
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_FINISHED)
                            .setFailureReason(FailureReason.FAILURE_UNSPECIFIED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(200)
                                            .setJobEndedTimestampMillis(300))
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(400)
                                            .setJobEndedTimestampMillis(600))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(6)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(8)
                            .build());
        }

        {
            var reporterAfterReboot = mReporterHarness.createStatsReporter();
            var afterRebootSession = reporterAfterReboot.new AfterRebootSession();
            afterRebootSession.recordArtifactsEndStatus(
                    PreRebootStatsReporter.END_STATUS_COMMITTED, 2000 /* ageMillis */);

            // For primary dex.
            afterRebootSession.recordPackageWithArtifacts(PKG_NAME_FOO);
            afterRebootSession.recordPackageWithArtifacts(PKG_NAME_BAR);

            // For secondary dex.
            afterRebootSession.recordPackageWithArtifacts(PKG_NAME_FOO);
            afterRebootSession.recordPackageWithArtifacts(PKG_NAME_BAZ);

            // No status has "ab-ota".
            doReturn(DexoptStatus.create(List.of(DexContainerFileDexoptStatus.create(
                             "/somewhere/app/foo/base.apk", true /* isPrimaryDex */,
                             true /* isPrimaryAbi */, "arm64-v8a", "verify", "vdex", "location",
                             "none" /* imageLocationDebugString */))))
                    .when(mArtManagerLocal)
                    .getDexoptStatus(mSnapshot, PKG_NAME_FOO);

            // One status has "ab-ota".
            doReturn(DexoptStatus.create(List.of(
                             DexContainerFileDexoptStatus.create("/somewhere/app/bar/base.apk",
                                     true /* isPrimaryDex */, true /* isPrimaryAbi */, "arm64-v8a",
                                     "speed", "ab-ota", "location", "none" /* imageLocationDebugString */),
                             DexContainerFileDexoptStatus.create("/somewhere/app/bar/base.apk",
                                     true /* isPrimaryDex */, true /* isPrimaryAbi */, "arm64-v8a",
                                     "verify", "vdex", "location", "none" /* imageLocationDebugString */))))
                    .when(mArtManagerLocal)
                    .getDexoptStatus(mSnapshot, PKG_NAME_BAR);

            // All statuses have "ab-ota".
            doReturn(DexoptStatus.create(List.of(
                             DexContainerFileDexoptStatus.create("/somewhere/app/baz/base.apk",
                                     true /* isPrimaryDex */, true /* isPrimaryAbi */, "arm64-v8a",
                                     "verify", "ab-ota", "location", "none" /* imageLocationDebugString */),
                             DexContainerFileDexoptStatus.create("/somewhere/app/baz/base.apk",
                                     true /* isPrimaryDex */, true /* isPrimaryAbi */, "arm64-v8a",
                                     "speed-profile", "ab-ota", "location",
                                     "none" /* imageLocationDebugString */))))
                    .when(mArtManagerLocal)
                    .getDexoptStatus(mSnapshot, PKG_NAME_BAZ);

            afterRebootSession.reportAsync();
        }

        verify(mInjector).writeStats(ArtStatsLog.PREREBOOT_DEXOPT_JOB_ENDED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_FINISHED,
                6 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                1 /* skippedPackageCount */, 10 /* totalPackageCount */,
                300 /* jobDurationMillis */, 150 /* jobLatencyMillis */,
                3 /* packagesWithArtifactsAfterRebootCount */,
                2 /* packagesWithArtifactsUsableAfterRebootCount */, 2 /* jobRunCount */,
                8 /* packagesWithArtifactsBeforeRebootCount */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_TYPE__JOB_TYPE_MAINLINE,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_UNSPECIFIED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__ARTIFACTS_END_STATUS__END_STATUS_COMMITTED,
                2000 /* artifactsAgeMillis */,
                ArtStatsLog
                        .PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_SYNCHRONICITY__JOB_SYNCHRONICITY_ASYNC);
    }

    @Test
    public void testSuccessSync() throws Exception {
        var reporter = mReporterHarness.createStatsReporter();

        reporter.recordJobScheduled(
                PreRebootDexoptJob.JobSynchronicity.SYNC, true /* isOtaUpdate */);
        checkProto(PreRebootStats.newBuilder()
                        .setStatus(Status.STATUS_SCHEDULED)
                        .setJobType(JobType.JOB_TYPE_OTA)
                        .setJobSynchronicity(PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_SYNC)
                        .build());

        {
            mMockClock.setCurrentTimeMillis(200l);
            reporter.recordJobStarted();
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_OTA)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_SYNC)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(0)
                            .setOptimizedPackageCount(0)
                            .setFailedPackageCount(0)
                            .setTotalPackageCount(0)
                            .setPackagesWithArtifactsBeforeRebootCount(0)
                            .build());

            var reporterInChroot = mReporterHarness.createStatsReporter();
            var progressSession = reporterInChroot.new ProgressSession();

            progressSession.recordProgress(1 /* skippedPackageCount */,
                    6 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                    10 /* totalPackageCount */, 8 /* packagesWithArtifactsBeforeRebootCount */);
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_OTA)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_SYNC)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(6)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(8)
                            .build());

            mMockClock.setCurrentTimeMillis(300l);
            reporter.recordJobEnded(new PreRebootResult(Status.STATUS_FINISHED));
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_FINISHED)
                            .setFailureReason(FailureReason.FAILURE_UNSPECIFIED)
                            .setJobType(JobType.JOB_TYPE_OTA)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_SYNC)
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(200)
                                            .setJobEndedTimestampMillis(300))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(6)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(8)
                            .build());
        }

        {
            var reporterAfterReboot = mReporterHarness.createStatsReporter();
            var afterRebootSession = reporterAfterReboot.new AfterRebootSession();
            afterRebootSession.recordArtifactsEndStatus(
                    PreRebootStatsReporter.END_STATUS_COMMITTED, 2000 /* ageMillis */);

            afterRebootSession.reportAsync();
        }

        verify(mInjector).writeStats(ArtStatsLog.PREREBOOT_DEXOPT_JOB_ENDED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_FINISHED,
                6 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                1 /* skippedPackageCount */, 10 /* totalPackageCount */,
                100 /* jobDurationMillis */, -1 /* jobLatencyMillis */,
                0 /* packagesWithArtifactsAfterRebootCount */,
                0 /* packagesWithArtifactsUsableAfterRebootCount */, 1 /* jobRunCount */,
                8 /* packagesWithArtifactsBeforeRebootCount */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_TYPE__JOB_TYPE_OTA,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_UNSPECIFIED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__ARTIFACTS_END_STATUS__END_STATUS_COMMITTED,
                2000 /* artifactsAgeMillis */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_SYNCHRONICITY__JOB_SYNCHRONICITY_SYNC);
    }

    private void checkFailure(Status status, FailureReason failureReason, int statusForStatsd,
            int failureReasonForStatsd) throws Exception {
        var reporter = mReporterHarness.createStatsReporter();

        mMockClock.setCurrentTimeMillis(50l);
        reporter.recordJobScheduled(
                PreRebootDexoptJob.JobSynchronicity.ASYNC, false /* isOtaUpdate */);
        checkProto(PreRebootStats.newBuilder()
                        .setStatus(Status.STATUS_SCHEDULED)
                        .setJobType(JobType.JOB_TYPE_MAINLINE)
                        .setJobSynchronicity(
                                PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                        .setJobScheduledTimestampMillis(50)
                        .build());

        {
            mMockClock.setCurrentTimeMillis(200l);
            reporter.recordJobStarted();
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(0)
                            .setOptimizedPackageCount(0)
                            .setFailedPackageCount(0)
                            .setTotalPackageCount(0)
                            .setPackagesWithArtifactsBeforeRebootCount(0)
                            .build());

            mMockClock.setCurrentTimeMillis(300l);
            reporter.recordJobEnded(new PreRebootResult(status, failureReason));
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(status)
                            .setFailureReason(failureReason)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder()
                                            .setJobStartedTimestampMillis(200)
                                            .setJobEndedTimestampMillis(300))
                            .setSkippedPackageCount(0)
                            .setOptimizedPackageCount(0)
                            .setFailedPackageCount(0)
                            .setTotalPackageCount(0)
                            .setPackagesWithArtifactsBeforeRebootCount(0)
                            .build());
        }

        {
            var reporterAfterReboot = mReporterHarness.createStatsReporter();
            var afterRebootSession = reporterAfterReboot.new AfterRebootSession();
            afterRebootSession.recordArtifactsEndStatus(
                    PreRebootStatsReporter.END_STATUS_MISSING, 0 /* ageMillis */);

            afterRebootSession.reportAsync();
        }

        verify(mInjector).writeStats(ArtStatsLog.PREREBOOT_DEXOPT_JOB_ENDED, statusForStatsd,
                0 /* optimizedPackageCount */, 0 /* failedPackageCount */,
                0 /* skippedPackageCount */, 0 /* totalPackageCount */, 100 /* jobDurationMillis */,
                150 /* jobLatencyMillis */, 0 /* packagesWithArtifactsAfterRebootCount */,
                0 /* packagesWithArtifactsUsableAfterRebootCount */, 1 /* jobRunCount */,
                0 /* packagesWithArtifactsBeforeRebootCount */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_TYPE__JOB_TYPE_MAINLINE,
                failureReasonForStatsd,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__ARTIFACTS_END_STATUS__END_STATUS_MISSING,
                0 /* artifactsAgeMillis */,
                ArtStatsLog
                        .PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_SYNCHRONICITY__JOB_SYNCHRONICITY_ASYNC);
    }

    @Test
    public void testUnexpectedFailure() throws Exception {
        checkFailure(Status.STATUS_FAILED, FailureReason.FAILURE_CHROOT_SETUP,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_FAILED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_CHROOT_SETUP);
    }

    @Test
    public void testSystemRequirementCheckFailure() throws Exception {
        checkFailure(Status.STATUS_ABORTED_SYSTEM_REQUIREMENTS, FailureReason.FAILURE_UNSPECIFIED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_ABORTED_SYSTEM_REQUIREMENTS,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_UNSPECIFIED);
    }

    @Test
    public void testStarted() throws Exception {
        var reporter = mReporterHarness.createStatsReporter();

        mMockClock.setCurrentTimeMillis(50l);
        reporter.recordJobScheduled(
                PreRebootDexoptJob.JobSynchronicity.ASYNC, false /* isOtaUpdate */);
        checkProto(PreRebootStats.newBuilder()
                        .setStatus(Status.STATUS_SCHEDULED)
                        .setJobType(JobType.JOB_TYPE_MAINLINE)
                        .setJobSynchronicity(
                                PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                        .setJobScheduledTimestampMillis(50)
                        .build());

        {
            mMockClock.setCurrentTimeMillis(200l);
            reporter.recordJobStarted();
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(0)
                            .setOptimizedPackageCount(0)
                            .setFailedPackageCount(0)
                            .setTotalPackageCount(0)
                            .setPackagesWithArtifactsBeforeRebootCount(0)
                            .build());

            var reporterInChroot = mReporterHarness.createStatsReporter();
            var progressSession = reporterInChroot.new ProgressSession();

            progressSession.recordProgress(1 /* skippedPackageCount */,
                    2 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                    10 /* totalPackageCount */, 4 /* packagesWithArtifactsBeforeRebootCount */);
            checkProto(PreRebootStats.newBuilder()
                            .setStatus(Status.STATUS_STARTED)
                            .setJobType(JobType.JOB_TYPE_MAINLINE)
                            .setJobSynchronicity(
                                    PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                            .setJobScheduledTimestampMillis(50)
                            .addJobRuns(JobRun.newBuilder().setJobStartedTimestampMillis(200))
                            .setSkippedPackageCount(1)
                            .setOptimizedPackageCount(2)
                            .setFailedPackageCount(3)
                            .setTotalPackageCount(10)
                            .setPackagesWithArtifactsBeforeRebootCount(4)
                            .build());
        }

        {
            var reporterAfterReboot = mReporterHarness.createStatsReporter();
            var afterRebootSession = reporterAfterReboot.new AfterRebootSession();
            afterRebootSession.recordArtifactsEndStatus(
                    PreRebootStatsReporter.END_STATUS_COMMITTED, 2000 /* ageMillis */);

            afterRebootSession.reportAsync();
        }

        verify(mInjector).writeStats(ArtStatsLog.PREREBOOT_DEXOPT_JOB_ENDED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_STARTED,
                2 /* optimizedPackageCount */, 3 /* failedPackageCount */,
                1 /* skippedPackageCount */, 10 /* totalPackageCount */, -1 /* jobDurationMillis */,
                150 /* jobLatencyMillis */, 0 /* packagesWithArtifactsAfterRebootCount */,
                0 /* packagesWithArtifactsUsableAfterRebootCount */, 1 /* jobRunCount */,
                4 /* packagesWithArtifactsBeforeRebootCount */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_TYPE__JOB_TYPE_MAINLINE,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_UNSPECIFIED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__ARTIFACTS_END_STATUS__END_STATUS_COMMITTED,
                2000 /* artifactsAgeMillis */,
                ArtStatsLog
                        .PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_SYNCHRONICITY__JOB_SYNCHRONICITY_ASYNC);
    }

    @Test
    public void testScheduled() throws Exception {
        var reporter = mReporterHarness.createStatsReporter();

        mMockClock.setCurrentTimeMillis(50l);
        reporter.recordJobScheduled(
                PreRebootDexoptJob.JobSynchronicity.ASYNC, false /* isOtaUpdate */);
        checkProto(PreRebootStats.newBuilder()
                        .setStatus(Status.STATUS_SCHEDULED)
                        .setJobType(JobType.JOB_TYPE_MAINLINE)
                        .setJobSynchronicity(
                                PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                        .setJobScheduledTimestampMillis(50)
                        .build());

        mReporterHarness.recordFakeAfterRebootDataAndReport();

        verify(mInjector).writeStats(ArtStatsLog.PREREBOOT_DEXOPT_JOB_ENDED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_SCHEDULED,
                0 /* optimizedPackageCount */, 0 /* failedPackageCount */,
                0 /* skippedPackageCount */, 0 /* totalPackageCount */, -1 /* jobDurationMillis */,
                -1 /* jobLatencyMillis */, 0 /* packagesWithArtifactsAfterRebootCount */,
                0 /* packagesWithArtifactsUsableAfterRebootCount */, 0 /* jobRunCount */,
                0 /* packagesWithArtifactsBeforeRebootCount */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_TYPE__JOB_TYPE_MAINLINE,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_UNSPECIFIED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__ARTIFACTS_END_STATUS__END_STATUS_MISSING,
                0 /* artifactsAgeMillis */,
                ArtStatsLog
                        .PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_SYNCHRONICITY__JOB_SYNCHRONICITY_ASYNC);
    }

    @Test
    public void testNotScheduled() throws Exception {
        var reporter = mReporterHarness.createStatsReporter();

        reporter.recordJobNotScheduled(Status.STATUS_NOT_SCHEDULED_DISABLED,
                PreRebootDexoptJob.JobSynchronicity.ASYNC, false /* isOtaUpdate */);
        checkProto(PreRebootStats.newBuilder()
                        .setStatus(Status.STATUS_NOT_SCHEDULED_DISABLED)
                        .setJobType(JobType.JOB_TYPE_MAINLINE)
                        .setJobSynchronicity(
                                PreRebootStats.JobSynchronicity.JOB_SYNCHRONICITY_ASYNC)
                        .build());

        mReporterHarness.recordFakeAfterRebootDataAndReport();

        verify(mInjector).writeStats(ArtStatsLog.PREREBOOT_DEXOPT_JOB_ENDED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__STATUS__STATUS_NOT_SCHEDULED_DISABLED,
                0 /* optimizedPackageCount */, 0 /* failedPackageCount */,
                0 /* skippedPackageCount */, 0 /* totalPackageCount */, -1 /* jobDurationMillis */,
                -1 /* jobLatencyMillis */, 0 /* packagesWithArtifactsAfterRebootCount */,
                0 /* packagesWithArtifactsUsableAfterRebootCount */, 0 /* jobRunCount */,
                0 /* packagesWithArtifactsBeforeRebootCount */,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_TYPE__JOB_TYPE_MAINLINE,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__FAILURE_REASON__FAILURE_UNSPECIFIED,
                ArtStatsLog.PRE_REBOOT_DEXOPT_JOB_ENDED__ARTIFACTS_END_STATUS__END_STATUS_MISSING,
                0 /* artifactsAgeMillis */,
                ArtStatsLog
                        .PRE_REBOOT_DEXOPT_JOB_ENDED__JOB_SYNCHRONICITY__JOB_SYNCHRONICITY_ASYNC);
    }

    private void checkProto(PreRebootStats expected) throws Exception {
        PreRebootStats actual;
        try (InputStream in = new FileInputStream(mInjector.getFilename())) {
            actual = PreRebootStats.parseFrom(in);
        }
        assertThat(actual).isEqualTo(expected);
    }
}
