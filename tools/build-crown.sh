#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Run in a dedicated checkout. Produce a lab payload, never an Android image.
set -eo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
source configs/devices/crownqltechn.conf
# Give BaseTools deterministic PE/COFF timestamps.
export SOURCE_DATE_EPOCH=1672531200
export WORKSPACE="$root/workspace-crown"
export EDK_TOOLS_PATH="$root/Common/edk2/BaseTools"
export PACKAGES_PATH="$root/Common/edk2:$root/GPLDrivers/Library/SimpleInit:$root:$root/GPLDrivers"
export CLANG38_AARCH64_PREFIX=aarch64-linux-gnu-
export GCC5_AARCH64_PREFIX=aarch64-linux-gnu-
export CONF_PATH="$WORKSPACE/Conf"
mkdir -p "$CONF_PATH"
source "$root/Common/edk2/edksetup.sh"
cp tools/{build_rule.txt,tools_def.txt} "$CONF_PATH/"
# GenFw records its input name in PE debug metadata. Pass a basename to
# avoid embedding an absolute build path. Only edit this build's local rule.
python3 - "$CONF_PATH/build_rule.txt" <<'PY'
from pathlib import Path
import sys
rule = Path(sys.argv[1])
text = rule.read_text()
old = '"$(GENFW)" -e $(MODULE_TYPE) -o ${dst} ${src} $(GENFW_FLAGS)'
new = 'cd "$(DEBUG_DIR)" && "$(GENFW)" -e $(MODULE_TYPE) -o ${dst} $(MODULE_NAME).dll $(GENFW_FLAGS)'
if text.count(old) != 1:
    raise SystemExit('Unexpected upstream GenFw rule')
rule.write_text(text.replace(old, new))

# SafeString.c also logs __FILE__ in a diagnostic branch.
tools = rule.with_name('tools_def.txt')
text = tools.read_text()
flag = 'DEBUG_CLANG38_AARCH64_CC_FLAGS    = DEF(CLANG38_AARCH64_CC_FLAGS)'
if text.count(flag) != 1:
    raise SystemExit('Unexpected upstream Clang flags')
tools.write_text(text.replace(flag, flag + f' -ffile-prefix-map={Path.cwd()}=.'))
PY
make -C "$EDK_TOOLS_PATH" -j"${JOBS:-6}"
build -s -n "${JOBS:-6}" -a AARCH64 -t CLANG38 -b DEBUG \
  -p Platform/Samsung/sdm845/crownqltechn.dsc
fv="$WORKSPACE/Build/crownqltechn/DEBUG_CLANG38/FV"
fd="$fv/CROWN_DIAGNOSTIC.fd"
test "$(stat -c %s "$fd")" -eq "$((FD_SIZE))"
src=Platform/Samsung/sdm845/crownqltechn
edk=Common/edk2
fdt="$edk/EmbeddedPkg/Library/FdtLib"
aarch64-linux-gnu-gcc -c -DUEFI_BASE="$FD_BASE" -DUEFI_SIZE="$FD_SIZE" \
  "$src/CrownEntry.S" -o "$fv/entry.o"
aarch64-linux-gnu-gcc -Os -Wall -Werror -Wno-sign-compare -include Base.h -ffreestanding -fpie -nostdlib -static -mgeneral-regs-only \
  -fshort-wchar -mstrict-align -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections \
  -DCROWN_SHIM -DMDEPKG_NDEBUG -DUEFI_BASE="$FD_BASE" -DUEFI_SIZE="$FD_SIZE" \
  -I"$edk/MdePkg/Include" -I"$edk/MdePkg/Include/AArch64" -I"$edk/EmbeddedPkg/Include" \
  "$fv/entry.o" "$src"/{CrownEarly.c,CrownPrimitives.c} "$fdt"/{fdt.c,fdt_ro.c,fdt_addresses.c} \
  -Wl,--gc-sections,--build-id=none -T "$src/CrownEntry.ld" -o "$fv/crown-shim.elf"
aarch64-linux-gnu-objcopy -O binary "$fv/crown-shim.elf" "$fv/crown-shim.bin"
test "$(stat -c %s "$fv/crown-shim.bin")" -eq 32768
cat "$fv/crown-shim.bin" "$fd" > "$WORKSPACE/crown-ram.bin"
sha256sum "$WORKSPACE/crown-ram.bin"
