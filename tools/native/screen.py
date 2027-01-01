#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Test the private GOP in an ordinary Android process. Never capture the phone screen."""
import argparse
import json
from pathlib import Path
import re
import subprocess as sp
import sys

from device import Phone
from prepare_qemu import require, sha256

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from crown_video import MODES, frame


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--program', type=Path, default=Path('build-note9/workspace-crown/native/crown-screen'))
    cli.add_argument('--transport', type=int, required=True)
    cli.add_argument('--adb', default='adb')
    cli.add_argument('--logs', type=Path, default=Path('logs/native-gop'))
    args = cli.parse_args()
    with args.program.open('rb') as stream:
        header = stream.read(20)
    require(header[:6] == b'\x7fELF\x02\x01' and header[18:20] == b'\xb7\x00',
            'Expected the locally built AArch64 test executable')
    args.logs.mkdir(parents=True, exist_ok=True)
    phone = Phone(args.adb, args.transport, minimum_kib=128000)
    # Collect mode geometry only. Do not store display IDs or any user content.
    info = phone.shell("dumpsys display | grep 'DisplayDeviceInfo{' | grep 'type BUILT_IN' | head -1")
    sizes = {(int(w), int(h)) for w, h in re.findall(r'width=(\d+), height=(\d+)', info)}
    require(all((w,h) in sizes for w,h,*_ in MODES), 'Expected the three Note9 Android display modes')
    report = dict(device='SM-N9600', firmware='N9600ZHU9FWC1', execution='native AArch64 EL0',
                  target='guarded private RAM only', program_sha256=sha256(args.program), cases=[])
    where = phone.shell('mktemp -d /data/local/tmp/crown-gop.XXXXXXXX')
    require(re.fullmatch(r'/data/local/tmp/crown-gop\.[a-zA-Z0-9]{8}', where), 'Bad temporary path')
    phone.directory = where
    print('Temporary directory:', where, flush=True)
    try:
        phone.push(args.program, 'check')
        phone.run('chmod 700 check')
        for index, (w,h,*_) in enumerate(MODES):
            data = sp.check_output([*phone.prefix,'shell','-T', f'{where}/check {index}'],
                                   stdin=sp.DEVNULL, stderr=sp.PIPE, timeout=75)
            record = frame(data, index, args.logs/f'ram-{w}x{h}.png')
            report['cases'].append(record)
            print(w, h, record['size_bytes'], record['crc32'], 'PASS', flush=True)
    finally:
        phone.shell(f'rm -f {where}/check && rmdir {where} && test ! -e {where}')
    (args.logs/'results.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Three RAM-only graphics tests passed. Temporary executable removed.')


if __name__ == '__main__':
    main()
