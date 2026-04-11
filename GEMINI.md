# ART Build and Test Instructions

## 1. Build

Commands must be run from android tree (`echo $ANDROID_BUILD_TOP`).
You might be in the ./art now so `cd $ANDROID_BUILD_TOP` is needed.

Ensure the lunch target is already configured (`echo $TARGET_PRODUCT`).
If not, run `source build/envsetup.sh && lunch armv8-trunk_staging-eng`.

Always rebuild before running tests. Note that `SOONG_ONLY=false` is needed.
Note that the build directory gets locked, so run only one build at a time.

* **Build host:** `./art/tools/buildbot-build.sh --host`
* **Build target:** `./art/tools/buildbot-build.sh --target`

## 2. Test

Before running device tests, prepare the device and copy the tests on the device:
`./art/tools/buildbot-setup-device.sh && ./art/tools/buildbot-sync.sh`

* **Run host gtests:** `./art/test.py --host --gtest`
* **Run host run-tests:** `./art/test.py --host --run-test`
* **Run target gtests:** `./art/tools/run-gtests.sh`
* **Run target run-tests:** `./art/test.py --target --run-test`
