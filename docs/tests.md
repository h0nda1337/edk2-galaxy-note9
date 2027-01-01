# Boot diagnostics

Tested with Debian 13, Clang 19, GCC AArch64 14, DTC 1.7.2, QEMU 10.0.13 and Python 3.13. The EDK II toolchain name is CLANG38.

| Suite | Booted to UEFI application | Expected early rejections | Total passed |
| --- | ---: | ---: | ---: |
| [Synthetic](qemu-synthetic.json) | 11 | 23 | 34 |
| [FWC1 with simulated RAM](qemu-fwc1.json) | 11 | 23 | 34 |

Each suite checks four board revisions, both memory window edges, an alternate load address, EL2, an initrd below the diagnostic and two contiguous banks in both orders. Memory tests also cover a 4 KiB hole, overflow and an excessive bank count. Negative cases check the specific rejection reason, five memory sentinels and absence of SEC output. See [test-crown.py](../tools/test-crown.py).

The [phone results](hardware.md) use the same payload in QEMU on Android and a separate native build of the preflight code.

Every successful case now checks the [RAM GOP](graphics.md). Rev10 also saves the final image from guest memory. Two fresh builds in different absolute directories gave byte-identical firmware, EFI applications, synthetic results and test cards on the same Debian host. GenFw uses the module basename and Clang remaps the build root in source filenames. Toolchain or source changes can still change a digest.

## Local Samsung firmware

After [building](../README.md#build-and-test), run these commands from the repository root. Use your own unmodified SM-N9600 AP archive for N9600ZHU9FWC1. The extractor reads only the boot member. It verifies the uncompressed image digest and compares the reserved-memory layouts.

```bash
python3 -m venv .venv
.venv/bin/pip install lz4==4.4.5
.venv/bin/python tools/crown_ap.py /path/to/AP_N9600ZHU9FWC1.tar.md5 trees
python3 tools/test-crown.py --payload build-note9/workspace-crown/crown-ram.bin \
  --trees trees --logs logs/fwc1
```

An uncompressed `boot.img` can replace the AP path without installing lz4. Only temporary copies receive simulated RAM or negative test mutations. QEMU uses the Arm virt machine. The firmware does not rely on a phone-specific peripheral in this test.

Selected lines from a successful run

```text
CROWN SEC PASS
CROWN MMU: RAM windows ready
CROWN DXE: boot services online
CROWN APP: GetMemoryMap Success, free pages=60917
CROWN GOP: 1440x2960 stride=1472 bytes=17428480 crc=498D7D99
CROWN GOP: 1080x2220 stride=1088 bytes=9661440 crc=E57C51AB
CROWN GOP: 720x1480 stride=768 bytes=4546560 crc=2545FEEB
CROWN GOP PASS: RAM only at 0xB1B60000
CROWN DXE: StartImage returned Success
CROWN DXE PASS
```

## Unmodified handoff

For a trusted, local bootloader-populated DTB, test its original memory declaration in the emulator

```bash
python3 tools/test-crown.py --payload build-note9/workspace-crown/crown-ram.bin \
  --handoff /path/to/local-handoff.dtb
```

An unpopulated stock tree returns rejection 10. A successful handoff test does not establish hardware bootability. The emulator still supplies the CPU and physical addresses. Do not publish raw trees or boot arguments.

| Code | Reason |
| --- | --- |
| 2–5 | Load location, FDT header, initrd, compatibility or root cell widths |
| 6–8 | Model, SoC or board |
| 9–10 | RAM encoding or coverage |
| 11–14 | Reserve table, reserved-memory bus, reg encoding or overlap |

The debug build produces linker warnings about RWX segments in intermediate EDK II ELF files. Memory permissions require review before hardware use.
