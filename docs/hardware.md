# Galaxy Note9 hardware test log

## Native AArch64 preflight

The physical SM-N9600 ran the C function used by the firmware's entry stub, compiled as an AArch64 Linux process. The phone stayed in Android 10. The process ran as the ordinary ADB shell at EL0 and read test DTBs through a private read-only mapping. It had no access to physical addresses or boot partitions.

| Test input | Cases | Expected and observed |
| --- | ---: | --- |
| Original FWC1 board trees with an empty memory declaration | 4 | 10, missing RAM coverage |
| Copies of the four trees with a simulated 1 GiB RAM bank | 4 | 1, accepted |
| Fixed reservation covering the firmware destination | 1 | 14, collision |
| Different SoC ID | 1 | 7, SoC mismatch |

**10/10 checks passed.** See [machine-readable results](native-results.json). This verifies the preflight logic on the Snapdragon CPU. The active bootloader FDT was unreadable from the Android shell. Hardware boot, the actual RAM layout at handoff and display output remain unverified.

### Reproduce

Use a trusted checkout. Build the [firmware](../README.md#build-and-test) and [extract local board trees](tests.md#local-samsung-firmware) first. The host needs the AArch64 cross libc development package, `libc6-dev-arm64-cross`, and ADB. On a Linux host run

```bash
bash tools/native/build.sh
adb devices -l
python3 tools/native/test.py --trees trees --transport TRANSPORT_ID
```

Replace `TRANSPORT_ID` with the numeric transport ID of the intended phone. Do not post the device list publicly. With WSL using Windows Platform Tools, pass `--adb adb.exe` and keep the program on a drive accessible to Windows.

The script verifies the device model, codename, SoC family and FWC1 build before creating a private directory under `/data/local/tmp`. It checks the copied executable's SHA-256 and removes the test files in a finally block. Keep the cable connected through the cleanup message. Optional `--out` writes a local JSON record without a serial number. No root, reboot or Download Mode is involved.
