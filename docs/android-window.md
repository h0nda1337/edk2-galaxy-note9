# Display test on a physical SM-N9600

The [temporary Android application](../tools/android) rendered the test card using the port's AArch64 GOP code and presented it in a full-screen Android window. The card was visible to the operator. The app read back **2,397,600 matching pixels, zero differences**. See the [recorded result](android-window.json).

| Measurement | Value |
| --- | --- |
| Android version and firmware | Android 10, N9600ZHU9FWC1 |
| Display mode reported by Android | 1440 × 2960 |
| Application window | 1080 × 2220 |
| Lab row pitch | 1088 pixels |
| CRC-32 including guard padding | `E57C51AB` |
| Input focus at readback | No |
| Test app remaining after the run | No |

Two initial attempts stopped because a timer-based check required input focus. The final test distinguished focus from window geometry. It requested a [frame commit callback](https://developer.android.com/reference/android/view/ViewTreeObserver#registerFrameCommitCallback(java.lang.Runnable)) and included a timed fallback for software renderers. [PixelCopy](https://developer.android.com/reference/android/view/PixelCopy) read only the app's own attached window. The native frame CRC was checked before converting BGRX to opaque Android pixels. Every visible ARGB pixel was then compared to the reference.

This exercises the Android window path. It does not measure optical output, physical scanout, Samsung bootloader display configuration or a bare-metal boot. No screenshot or device identifier is exported.

## Optional reproduction

Use a trusted checkout and the same Debian 13 environment as the [firmware build](../README.md#build-and-test), plus JDK 21, Python 3.11+, ADB and x86-64 Linux. Build the firmware first. The APK builder downloads pinned AAPT2, R8, apksig, Android 10 framework classes and the AOSP JNI header. It checks SHA-256 digests and uses a temporary local signing key. The signed APK is for local testing only.

```bash
python3 tools/android/build.py
adb devices -l
python3 tools/android/test_window.py --transport TRANSPORT_ID --sha256 SHA256_FROM_BUILD
```

Replace the placeholders with the connected phone's transport ID and the digest printed by the APK builder. With WSL and a Windows JDK use `--windows-jdk --work /mnt/d/your-test-dir` when building and `--adb adb.exe --apk /mnt/d/your-test-dir/crown-test.apk` when testing. Keep that directory private.

The final command installs a **test-only package** with no requested permissions. The user must unlock the primary Android session and leave the display on. The runner checks the target model, firmware and transport. It refuses an existing package of the same name. The card appears for a few seconds and the runner removes the package, including on a failed test. Leave the cable connected. If a disconnect interrupts cleanup, check for `org.crownlab.note9.goptest` in Settings and remove only the lab app installed by this run.

The runner writes `logs/android-window.json` on success. It never reboots, changes the display resolution, opens a boot partition or installs a recovery.
