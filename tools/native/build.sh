#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# User-mode validators only. No SEC entry, physical memory or display writes.
set -euo pipefail
cd "$(dirname "$0")/../.."
edk="${1:-build-note9/Common/edk2}"
out="${2:-build-note9/workspace-crown/native}"
src=Platform/Samsung/sdm845/crownqltechn
fdt="$edk/EmbeddedPkg/Library/FdtLib"
mkdir -p "$out"
cc=aarch64-linux-gnu-gcc
"$cc" -Os -Wall -Werror -fPIE -c tools/native/preflight.c -o "$out/main.o"
"$cc" -Os -Wall -Werror -Wno-sign-compare -include Base.h -ffreestanding -fPIE \
  -fshort-wchar -mstrict-align -ffunction-sections -fdata-sections \
  -DCROWN_SHIM -DMDEPKG_NDEBUG -I"$edk/MdePkg/Include" \
  -I"$edk/MdePkg/Include/AArch64" -I"$edk/EmbeddedPkg/Include" \
  "$out/main.o" "$src"/{CrownEarly.c,CrownPrimitives.c} \
  "$fdt"/{fdt.c,fdt_ro.c,fdt_addresses.c} \
  -static-pie -s -Wl,--gc-sections,-z,noexecstack -o "$out/crown-preflight"
"$cc" -Os -Wall -Werror -fPIE -fno-strict-aliasing -fshort-wchar -mstrict-align \
  -DMDEPKG_NDEBUG -I"$edk/MdePkg/Include" -I"$edk/MdePkg/Include/AArch64" -I"$src" \
  tools/native/screen.c "$src"/{CrownGop.c,CrownVideoTest.c,CrownCard.c} \
  -static-pie -s -Wl,-z,noexecstack -o "$out/crown-screen"
sha256sum "$out/crown-preflight" "$out/crown-screen"
