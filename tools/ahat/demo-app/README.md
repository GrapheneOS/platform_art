# Ahat Demo App

This is a simple Android application designed to demonstrate an activity leak for testing `ahat`.

## 1. Build and Install the Demo App

### Option A: In an AOSP Checkout
```bash
source build/envsetup.sh
lunch <target>   # e.g. aosp_x86_64-trunk_staging-userdebug
m AhatDemoApp

adb install -r $ANDROID_PRODUCT_OUT/system/app/AhatDemoApp/AhatDemoApp.apk
```

### Option B: In Android Studio (Outside AOSP)
If working outside of an AOSP tree, copy `src/com/android/ahat/demo/MainActivity.java` into any standard Android Studio project and run it on your device.

## 2. Trigger the Leak & Capture a Heap Dump

1. **Launch the app**:
   ```bash
   adb shell am start -n com.android.ahat.demo/.MainActivity
   ```

2. **Rotate the screen**:
   Rotate the device to destroy and recreate the activity. Because `MainActivity` stores instances in a static list, the destroyed activity instance will be leaked.

3. **Capture and pull the heap dump**:
   ```bash
   # Dump heap from the app process
   adb shell am dumpheap com.android.ahat.demo /data/local/tmp/dump.hprof

   # Pull the file to your computer
   adb pull /data/local/tmp/dump.hprof
   ```

## 3. Analyze with `ahat`

**Tip:** You do **not** need a full AOSP source checkout (~300+ GB) to build `ahat` or test heap dumps. See **Building ahat Standalone** at the end of this document.

### A. In an AOSP Checkout
```bash
m ahat
ahat dump.hprof
```

### B. Outside of AOSP
```bash
java -jar ahat.jar dump.hprof
```

### Inspect the Leak
1. Open [http://localhost:7100](http://localhost:7100) in your web browser.
2. Click on the **Activity Leaks** tab in the top navigation bar.
3. You will see the leaked `com.android.ahat.demo.MainActivity`.

## Standalone: Building `ahat` Without AOSP

You can clone and build only the `platform/art` repository on Linux or macOS in seconds:

```bash
# 1. Clone only the ART repository
git clone --depth=1 -b main https://android.googlesource.com/platform/art
cd art/tools/ahat

# 2. Compile Java sources
mkdir -p out/classes
javac -d out/classes $(find src/main -name "*.java")

# 3. Include CSS resource & package JAR
mkdir -p out/classes/etc
cp etc/style.css out/classes/etc/
jar cfm out/ahat.jar etc/ahat.mf -C out/classes .

# 4. Run
java -jar out/ahat.jar <path-to-dump.hprof>
```