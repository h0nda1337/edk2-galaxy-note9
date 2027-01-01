# SM-N9600 memory layout

The FWC1 Android v0 boot header uses 4096-byte pages. Its compressed kernel is followed by four board trees for revisions 03, 05, 06 and 10, then an auxiliary RTIC tree. The Android hardware revision property alone does not identify the selected tree.

The 27 fixed ranges agree across the four stock trees. The generic SDM845 vector and stack locations intersect `rkp_region`. Its firmware destination lies inside `camera_mem_region`. The board therefore uses a separate [memory map](../Platform/Samsung/sdm845/crownqltechn/CrownMap.c).

| Use | Start | End, exclusive |
| --- | --- | --- |
| Device tree pointer | `0xA2000000` | `0xA2001000` |
| RAM trace | `0xA2010000` | `0xA2020000` |
| Exception vectors | `0xA2020000` | `0xA2021000` |
| DXE pool including stack | `0xA3000000` | `0xB3000000` |
| Initial stack | `0xB2FC0000` | `0xB3000000` |
| Firmware | `0xB4000000` | `0xB4700000` |

The entry code checks a conservative envelope covering these regions before copying the firmware. Dynamic reservations can change at boot. Stock trees have a zeroed `/memory/reg` field, so their static layout alone cannot establish that this memory is available on a physical device.

Android 10 on the SM-N9600 reported a 32-byte `/proc/device-tree/memory/reg` property. Its contents and `/sys/firmware/fdt` were unreadable to the ordinary ADB shell. With two address cells and two size cells, 32 bytes would describe two banks. The [validator](../Platform/Samsung/sdm845/crownqltechn/CrownEarly.c) handles up to 64 entries in any order and checks for overflow and gaps. The test bank boundaries are fixtures. Actual RAM addresses and the selected board revision remain unknown.

The stock splash reservation starts at `0x9D400000` and spans 8 MiB. A 1440 × 2960 frame at 32 bits per pixel needs 17,049,600 bytes before any row padding. The active boot resolution, format, stride and actual reserved size must be checked before enabling framebuffer output. Android's virtual framebuffer and resolution override do not provide that evidence.

The RAM log starts with a little-endian 32-bit byte count followed by ASCII. The diagnostic has a single boot CPU and stops after the UEFI application returns.
