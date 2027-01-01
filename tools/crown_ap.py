#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Read a local FWC1 boot.img or AP tar. Only process boot.img.lz4."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tarfile
import tempfile
import zlib

BOOT_SHA256 = '8fe2171c95e7a3660e5cdff34c01937b75938c2edd72d4259e3595784d74a7d4'
WINDOW = (0xA2000000, 0xB4700000)
GENERIC = {
    'vectors': (0x9ff8c000, 0x9ff8d000),
    'stack': (0x9ff90000, 0x9ffd0000),
    'pool': (0xa0000000, 0xce000000),
    'firmware': (0xce000000, 0xce700000),
}


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def read_boot(src):
    if src.name.endswith(('.tar.md5', '.tar')):
        import lz4.frame
        with tarfile.open(src, 'r:') as archive:
            for member in archive:
                if member.name != 'boot.img.lz4':
                    continue
                check(member.isfile() and member.size < 64 << 20, 'unexpected boot member')
                with archive.extractfile(member) as stream, lz4.frame.open(stream, 'rb') as image:
                    return image.read((64 << 20) + 1)
        raise ValueError('boot.img.lz4 missing from AP')
    check(src.stat().st_size < 64 << 20, 'expected an uncompressed boot.img')
    return src.read_bytes()


def parse_boot(boot):
    check(boot[:8] == b'ANDROID!' and len(boot) >= 4096, 'not an Android boot image')
    ks, ka, rs, ra, ss, sa, tags, page, version, os = struct.unpack_from('<10I', boot, 8)
    check((version, page, ss) == (0, 4096, 0), 'expected FWC1 v0 header, 4 KiB pages')
    check(page + ((ks + page - 1) // page) * page + rs <= len(boot), 'truncated image')
    digest = hashlib.sha256(boot).hexdigest()
    check(digest == BOOT_SHA256, 'not the measured N9600ZHU9FWC1 boot image')
    kernel = boot[page:page+ks]
    unpack = zlib.decompressobj(31)
    raw = unpack.decompress(kernel, 96 << 20)
    check(unpack.eof and raw[56:60] == b'ARM\x64', 'unexpected arm64 kernel')
    tail = unpack.unused_data
    entries = []
    while tail:
        check(len(tail) >= 40, 'incomplete FDT header')
        magic, sz = struct.unpack_from('>II', tail)
        check(magic == 0xd00dfeed and 40 <= sz <= len(tail), 'invalid appended FDT')
        entries.append(tail[:sz])
        tail = tail[sz:]
    check(len(entries) == 5, 'expected four board DTBs plus one RTIC tree')
    info = dict(boot_sha256=digest, boot_size=len(boot), header_version=version,
                page_size=page, os_version='.'.join(str(os >> sh & 127) for sh in (25,18,11)),
                patch_month=f'{2000+((os >> 4)&127):04d}-{os&15:02d}',
                kernel_size=ks, ramdisk_size=rs, second_size=ss,
                kernel_addr=hex(ka), ramdisk_addr=hex(ra), second_addr=hex(sa), tags_addr=hex(tags),
                board=boot[48:64].rstrip(b'\0').decode('ascii'), gzip_kernel_bytes=ks-sum(map(len,entries)),
                rtic_bytes=len(entries[-1]))
    return info, entries


def fget(path, *args):
    return subprocess.check_output(['fdtget', *args[:1], str(path), *args[1:]], text=True).strip()


def cells(path, node, prop):
    return [int(x, 16) for x in fget(path, '-tx', node, prop).split()]


def ranges(path):
    parent = '/reserved-memory'
    fixed, dynamic, other = [], [], []
    for node in ('/', parent):
        for key in ('#address-cells', '#size-cells'):
            check(cells(path, node, key) == [2], 'unexpected DT cell width')
    for name in fget(path, '-l', parent).splitlines():
        node = f'{parent}/{name}'
        props = fget(path, '-p', node).splitlines()
        if 'reg' not in props:
            if 'size' in props:
                hi, lo = cells(path, node, 'size')
                dynamic.append(dict(node=name, size=hex((hi << 32) | lo)))
            else:
                other.append(name)
            continue
        reg = cells(path, node, 'reg')
        check(reg and len(reg) % 4 == 0, f'bad reg in {name}')
        for i in range(0, len(reg), 4):
            ah, al, sh, sl = reg[i:i+4]
            start, size = (ah << 32) | al, (sh << 32) | sl
            end = start + size
            check(size and end <= 1 << 64, f'bad length in {name}')
            check(end <= WINDOW[0] or start >= WINDOW[1], f'diagnostic overlaps {name}')
            overlaps = [label for label, (a, b) in GENERIC.items() if end > a and start < b]
            fixed.append(dict(node=name, base=hex(start), size=hex(size),
                              end_exclusive=hex(end), generic_conflicts=overlaps))
    return dict(fixed=sorted(fixed, key=lambda x:int(x['base'],16)), dynamic=dynamic,
                no_reg_or_size=other)


def extract(source, dest):
    info, blobs = parse_boot(read_boot(source))
    report = dict(firmware='N9600ZHU9FWC1', boot=info, boards=[],
                  diagnostic_window=list(map(hex, WINDOW)))
    trees = {}
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/'tree.dtb'
        for blob in blobs[:-1]:
            path.write_bytes(blob)
            model = fget(path, '-ts', '/', 'model')
            msm = cells(path, '/', 'qcom,msm-id')
            board = cells(path, '/', 'qcom,board-id')
            check(msm == [321, 0x20001] and board[0] == 8, 'unexpected SoC or board')
            rev = board[1]
            check(model == f'Samsung CROWNQLTE CHN HK PROJECT Rev{rev:02d}', 'wrong Note9 variant')
            layout = ranges(path)
            check(report.setdefault('reserved_memory', layout) == layout, 'board layouts differ')
            report['boards'].append(dict(model=model, msm_id=msm, board_id=board,
                                         ram_reg=cells(path, '/memory', 'reg'),
                                         sha256=hashlib.sha256(blob).hexdigest(), size=len(blob)))
            trees[rev] = blob
        path.write_bytes(blobs[-1])
        check(cells(path, '/', 'qcom,rtic-id') == [1], 'unexpected trailer')
    check(sorted(trees) == [3,5,6,10], 'missing or duplicate revision')
    dest.mkdir(parents=True, exist_ok=True)
    for rev, blob in trees.items():
        (dest/f'crown-rev{rev:02d}.dtb').write_bytes(blob)
    (dest/'fwc1.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print('N9600ZHU9FWC1: boot v0, four DTBs, fixed ranges checked, original images unchanged.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('source', type=Path)
    cli.add_argument('dest', type=Path)
    args = cli.parse_args()
    extract(args.source, args.dest)
