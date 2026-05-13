# Building the ART Module

ART is built as a module in the form of an APEX package, `com.android.art.apex`.
That package can be installed with `adb install` on a device running Android S
or later. It is also included in the system partition (in the `system/apex`
directory) of platform releases, to ensure it is always available.

The way to check out and build the ART module depends on your development needs:

- If your development focuses on the runtime and the compiler, the recommended
  way to build the ART Module is to use the `master-art` manifest, which
  contains only the sources and dependencies required for the module and builds
  much faster than normal.
- If your development involves changes to the platform or components that
  integrate deeply with the platform, such as ART Service, please use the full
  Android source tree.

## Other variants

The ART Module is also available as a debug variant,
`com.android.art.debug.apex`, which has extra internal consistency checks
(e.g., `DCHECK`s) enabled, and some debug tools. A device cannot have both the
non-debug and debug variants installed at once - it may not boot then.

`com.google.android.art.apex` (note `.google.`) is the Google signed variant of
the module. It is also mutually exclusive with the other ones.

## Building as a module on `master-art`

1.  Check out the `master-art` tree:

    ```
    repo init -b master-art -u <repository url>
    ```

    See the [Android source access
    instructions](https://source.android.com/setup/build/downloading) for
    further details. Google internal users please see [go/sync](http://go/sync).

2.  Set up the development environment:

    See
    [art/test/README.chroot.md](https://android.googlesource.com/platform/art/+/refs/heads/main/test/README.chroot.md)
    for details on how to set up the environment on `master-art`, but the
    `lunch` step can be skipped. Instead use `banchan` to initialize an
    unbundled module build:

    ```
    source build/envsetup.sh
    banchan com.android.art <arch>
    ```

    `<arch>` is the device architecture - use `hmm` to see the options.
    Regardless of the device architecture, the build also includes the usual
    host architectures, and 64/32-bit multilib for the 64-bit products.

    To build the debug variant of the module, specify `com.android.art.debug`
    instead of `com.android.art`. It is also possible to list both.

3.  Build the module:

    ```
    m apps_only dist
    ```

4.  Install the module and reboot:

    ```
    adb install out/dist/com.android.art.apex
    adb reboot
    ```

    The name of the APEX file depends on what you passed to `banchan`.


## Building from the full Android source tree

1.  Check out a full Android source tree.

    ```
    repo init -b main -u <repository url>
    ```

    See the [Android source access
    instructions](https://source.android.com/setup/build/downloading) for
    further details. Google internal users please see [go/sync](http://go/sync).

2.  Lunch the appropriate product the normal way.

    ```
    source build/envsetup.sh
    lunch <product>-<release_config>-<variant> # E.g., lunch aosp_cf_x86_64_phone-trunk_staging-userdebug
    ```

3.  Ensure the ART Module is built from source:

    On a full Android source tree, the ART module may be built from source or
    from prebuilts (binaries checked into the source tree), depending on the
    release configuration. On a release configuration that uses prebuilts,
    changes to ART source code will not take any effect, unless manually switch
    to building from source.

    Active development on ART module happens in `trunk_staging` release
    configuration, which always builds ART from source. Whenever possible, use
    this configuration for local development.

    ```
    lunch <product>-trunk_staging-<variant>
    ```

    Some release configurations use prebuilts of ART module. To verify whether a
    particular release configuration uses ART prebuilts, run the following
    command.

    ```
    build-flag get RELEASE_APEX_CONTRIBUTIONS_ART
    ```

    You may ignore the warnings in the output and only look at the last line.
    If it shows a non-empty value, it usually means that this release
    configuration uses ART prebuilts. (To verify, you can inspect the `contents`
    of the `apex_contributions` Android.bp module reported by the above
    command.)

    For troubleshooting in that release configuration, it might be desirable to
    manually switch to building from source. To do so,

    1. Find the `.textproto` file that sets the build flag value.

      ```
      build-flag trace RELEASE_APEX_CONTRIBUTIONS_ART
      ```

    2. Use `rm` command to remove it.

4. Use uncompressed APEXes.

    By default, the build system builds the ART APEX compressed (into a
    `.capex` file), which is not suitable for `adb install`. Configure it to
    use uncompressed APEXes.

    ```
    export OVERRIDE_PRODUCT_COMPRESSED_APEX=false
    ```

5.  Build the ART module.

    ```
    m com.android.art
    ```

    If you want other variants, specify `com.android.art.debug` or
    `com.google.android.art` instead of `com.android.art`.

6.  Install the module and reboot:

    ```
    adb install $ANDROID_PRODUCT_OUT/system/apex/com.android.art.apex
    adb reboot
    ```

    The name of the APEX file depends on what you passed to `m`.

## Prebuilts (Advanced)

Prebuilts are used for the ART Module dependencies that have sources outside the
`master-art` manifest. Conversely the ART Module may be a prebuilt when used in
platform builds of the base system image.

The locations of the prebuilts are:

*  `prebuilts/runtime/mainline` for prebuilts and SDKs required to build the ART
   Module.

   See
   [prebuilts/runtime/mainline/README.md](https://android.googlesource.com/platform/prebuilts/runtime/+/master/mainline/README.md)
   for instructions on how to update them.

*  `packages/modules/ArtPrebuilt` for the ART Module APEX packages, if present.

*  `prebuilts/module_sdk/art` for the ART Module SDK and other tools, needed to
   build platform images and other modules that depend on the ART Module.
