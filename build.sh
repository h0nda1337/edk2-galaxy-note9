#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Builds a fresh Linux tree from pinned upstream archives. No ADB or flashing.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
dest="${1:-$PWD/build-note9}"
if [[ "$dest" == *" "* || -e "$dest" ]]; then
  echo "Choose a new output directory without spaces." >&2
  exit 1
fi
for tool in curl sha256sum tar make python3 dtc fdtget fdtput qemu-system-aarch64 gcc g++ clang llvm-ar aarch64-linux-gnu-gcc aarch64-linux-gnu-objcopy; do
  command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"
cache="${CROWN_CACHE:-$dest/.sources}"
mkdir -p "$cache"
fetch() {
  local name=$1 repo=$2 rev=$3 digest=$4 target=$5
  local file="$cache/$name-$rev.tar.gz"
  if [[ ! -f "$file" ]]; then
    curl -fsSL --retry 3 "https://codeload.github.com/$repo/tar.gz/$rev" -o "$file.part"
    echo "$digest  $file.part" | sha256sum -c -
    mv "$file.part" "$file"
  fi
  echo "$digest  $file" | sha256sum -c -
  mkdir -p "$dest/$target"
  tar -xzf "$file" --strip-components=1 -C "$dest/$target"
}
fetch edk2-sdm845 edk2-porting/edk2-sdm845 e1952621f419f8db60ed28271264e1b5184c571d d14a2633425e5ad2155578626e6c0c5bd32712f77d9e33f2b6fe794cb8689d61 .
fetch edk2 tianocore/edk2 e7aac7fc137e247edad22f7ee53b9a1fba227397 76b3a5f5875c6c8461dcef42376c1c5c87e584d531958be2d2b98eca3e6dd8b6 Common/edk2
fetch brotli google/brotli f4153a09f87cbb9c826d8fc12c74642bb2d879ea 6d6cacce05086b7debe75127415ff9c3661849f564fe2f5f3b0383d48aa4ed77 Common/edk2/BaseTools/Source/C/BrotliCompress/brotli
fetch brotli google/brotli f4153a09f87cbb9c826d8fc12c74642bb2d879ea 6d6cacce05086b7debe75127415ff9c3661849f564fe2f5f3b0383d48aa4ed77 Common/edk2/MdeModulePkg/Library/BrotliCustomDecompressLib/brotli
fetch SimpleInit BigfootACA/simple-init 29e062805776db5ab7a61d07ef040d43aed71161 bb338818d45d0dbab5ecc8975593359521bfa90456d800802ac9d19b0eac665f GPLDrivers/Library/SimpleInit
fetch freetype freetype/freetype 6a2b3e4007e794bfc6c91030d0ed987f925164a8 03c24e827bba60a2c9e32913fa665c6a0871d0d03f5909f2e6a5e55c151d76c0 GPLDrivers/Library/SimpleInit/libs/freetype
# Install only the reviewed board files and tools. Keep local firmware out.
cd "$here"
for file in Platform/Samsung/sdm845/crownqltechn.{dsc,fdf,fdf.inc} \
            Platform/Samsung/sdm845/crownqltechn/*.{c,h,S,ld,inf} \
            configs/devices/crownqltechn.conf tools/{build-crown.sh,crown_ap.py,crown_video.py,test-crown.py}; do
  install -Dm644 "$file" "$dest/$file"
done
cd "$dest"
bash tools/build-crown.sh
python3 tools/test-crown.py --logs workspace-crown/synthetic
