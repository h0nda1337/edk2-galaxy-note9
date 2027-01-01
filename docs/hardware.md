# Galaxy Note9 hardware test log

All tests ran on an SM-N9600 with a Snapdragon 845, Android 10 and firmware `N9600ZHU9FWC1`. The phone stayed in Android throughout. **Direct boot through the Samsung bootloader remains untested.**

| Input | Cases | Preflight result | QEMU guest |
| --- | ---: | --- | --- |
| Original FWC1 trees with an empty RAM declaration | 4 | 10, missing RAM coverage | Stopped before SEC |
| Copies of the four trees with a simulated 1 GiB bank | 4 | 1, accepted | DXE PASS |
| Two contiguous banks in either order | 2 | 1, accepted | DXE PASS |
| 4 KiB hole inside the required range | 1 | 10, missing RAM coverage | Stopped before SEC |
| Bank end exceeds 64 bits | 1 | 9, invalid bank | Stopped before SEC |
| Fixed reservation covering the firmware destination | 1 | 14, collision | Stopped before SEC |
| Different SoC ID | 1 | 7, SoC mismatch | Stopped before SEC |

## Native AArch64 preflight

[14/14 native checks passed](native-results.json). The physical CPU executed the C validation function used by the entry stub, compiled as an AArch64 Linux process. The ordinary ADB shell ran it at EL0. The process read local test DTBs through a private, read-only mapping. Its addresses were virtual. It did not access physical memory or boot partitions.

## Native graphics

[Three display sizes passed](native-gop-results.json) in a separate EL0 executable that uses the same GOP implementation, drawing code and graphics checks as the firmware. Android reported the mode sizes. Pitch and format are lab settings. [See the exported pixels and test method](graphics.md).

An additional [Android window test](android-window.md) displayed the native test card. It verified 2,397,600 pixels of a 1080 × 2220 application window before removing the test package.

## QEMU on the phone

[14/14 guest checks passed](android-qemu-results.json). The same `crown-ram.bin` used on the [Linux host](tests.md) ran in QEMU 10.0.13 on Android. QEMU used software translation (TCG), a single Cortex-A57 vCPU, the Arm virt machine, no network device and no disks. The runner read the guest's preflight word and RAM log via QMP. Six cases reached `CrownProbe.efi`, checked the UEFI memory map and returned successfully. Eight rejected cases had the expected code and an empty RAM log.

The runner also verified the three frame CRCs on every successful guest run. In the Rev10 simulated case, it stopped the guest and exported the small test card through QMP. The active device tree was unreadable from the Android shell. The addresses in the positive cases are simulated. See [memory layout and remaining questions](memory.md).

## Reproduce

Use a trusted checkout. [Build the firmware](../README.md#build-and-test) and [extract your local board trees](tests.md#local-samsung-firmware) first. Use an authorized, connected SM-N9600 running FWC1. On a Debian host install ADB and `libc6-dev-arm64-cross`. Use Python 3.11 or later, curl and dpkg for the optional QEMU runtime.

```bash
bash tools/native/build.sh
adb devices -l
python3 tools/native/test.py --trees trees --transport TRANSPORT_ID --out logs/native.json
python3 tools/native/screen.py --transport TRANSPORT_ID
```

Replace `TRANSPORT_ID` with the numeric transport ID of the intended phone. Keep the device list private. For the QEMU test run

```bash
python3 tools/native/prepare_qemu.py
python3 tools/native/phone_qemu.py --trees trees --transport TRANSPORT_ID
```

The [package manifest](../tools/native/debian-arm64.json) pins the archive and file digests from the Debian 13.8 arm64 package index. The preparation script checks the SHA-256 of each of the 46 packages and extracts 51 regular files into `build-note9/arm64-qemu`. It does not install packages or run their maintainer scripts. If a mirror retires a version, use the matching verified archives in the cache. Never substitute an unchecked runtime.

With WSL and Windows Platform Tools, pass `--adb adb.exe` to the phone runners. Put `--program`, `--runtime`, `--payload` and the phone QEMU `--logs` on a Windows-accessible drive. Keep the EDK II build itself on the Linux filesystem. Run each script with `--help` for paths.

All three runners check the device and ADB shell identity before creating a unique directory under `/data/local/tmp`. They verify the copied program and remove test files in a finally block. Keep the cable connected through the cleanup message. A disconnection can leave temporary files behind. The reports omit serial numbers. Neither test needs root, a reboot, Download Mode or a recovery change.
