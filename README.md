# EDK II for Samsung Galaxy Note9

**SM-N9600 · Snapdragon 845 · `crownqltechn`**

[Guía en español](docs/README.es.md) · [Memory map](docs/memory.md) · [QEMU test results](docs/tests.md) · [Physical device tests](docs/hardware.md)

This experimental AArch64 port starts EDK II, dispatches a DXE driver and runs a UEFI application in QEMU. The application checks the memory map exposed by Boot Services. The current target stops after reporting the result to a RAM log.

> **Windows USB error 43 in Download Mode?** See the companion [Galaxy Note9 Download Mode fix](https://github.com/h0nda1337/galaxy-note9-download-mode-fix) for detection checks and the Android-to-Download workaround tested on this model.

> [!WARNING]
> Hardware boot is unverified. Do not flash `crown-ram.bin` with Odin or write it to a partition. This repository builds a diagnostic payload for a test harness. It contains no Android boot image, installer, storage driver or operating system boot manager.

## What works

| Stage | Evidence |
| --- | --- |
| Board identification | SM-N9600, Qualcomm SDM845, firmware `N9600ZHU9FWC1` |
| Native CPU test | [14/14 checks](docs/hardware.md) of the preflight code on a physical Note9 under Android, at EL0 |
| Preflight | Checks boot parameters, board identity, RAM coverage and reservations before relocating the firmware |
| SEC and DXE | A private memory map, a RAM console, page allocation and release |
| UEFI application | `CrownProbe.efi` calls `GetMemoryMap` and checks every conventional memory range |
| QEMU on a PC | [34 synthetic and 34 FWC1 tests](docs/tests.md) with simulated RAM |
| QEMU on the Note9 | [14/14 checks](docs/hardware.md#qemu-on-the-phone) in Android, including six complete guest runs of `CrownProbe.efi` |

The Exynos Note9 and other Snapdragon variants have not been validated. The [board files](Platform/Samsung/sdm845/crownqltechn) are maintained here as an overlay for [edk2-sdm845](https://github.com/edk2-porting/edk2-sdm845/tree/e1952621f419f8db60ed28271264e1b5184c571d).

## Build and test

Use Debian 13 or a similar Linux environment. On Windows use WSL and a Linux build directory. The first build downloads pinned source archives and checks their SHA-256 digests. No phone or Samsung firmware is required.

```bash
sudo apt install build-essential curl ca-certificates git uuid-dev python3 python3-venv \
  clang llvm lld nasm acpica-tools gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu \
  device-tree-compiler qemu-system-arm
git clone https://github.com/h0nda1337/edk2-galaxy-note9.git
cd edk2-galaxy-note9
bash build.sh
```

Choose a fresh path with `bash build.sh /path/to/new-build` if `build-note9` already exists. Set `CROWN_CACHE` to an absolute directory to reuse downloaded archives. The default outputs are

- `build-note9/workspace-crown/crown-ram.bin` — AArch64 entry stub and firmware volume
- `build-note9/workspace-crown/synthetic/results.json` — test outcomes and payload digest
- `build-note9/workspace-crown/synthetic/rev10.log` — one complete guest log

A successful run ends with `34 tests passed (synthetic)`. The suite expects 23 inputs to be rejected before firmware relocation. See [how to reproduce the FWC1 tests](docs/tests.md).

## Hardware milestones

The Android shell exposed the length of the live RAM property but could not read the addresses. The preflight now handles multiple contiguous RAM banks in either order. The next hardware milestone requires a bootloader-populated device tree, a verified display or serial handoff and a recoverable way to load the diagnostic. Android's screen resolution alone cannot establish the boot framebuffer stride. The port deliberately leaves the display and UFS untouched.

Keep device trees, firmware archives, serial numbers and boot arguments out of public issues. Share the model, firmware revision, test label and a short redacted log.

## Credits and licensing

Built on [TianoCore EDK II](https://github.com/tianocore/edk2), [Renegade Project](https://github.com/edk2-porting/edk2-sdm845) and [Simple Init](https://github.com/BigfootACA/simple-init). See [LICENSE](LICENSE), individual SPDX headers and [the pinned sources](build.sh). Dependencies retain their own licenses. Samsung firmware and device-specific dumps are excluded.
