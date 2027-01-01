#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Test CrownPreflight on a single authorized SM-N9600 via ADB, without root."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import os
import subprocess as sp
import tempfile


def run(args):
    return sp.run(args, stdin=sp.DEVNULL, stdout=sp.PIPE, check=True, timeout=30).stdout


def cases(trees):
    report = json.loads((trees/'fwc1.json').read_text())
    hashes = {board['board_id'][1]:board['sha256'] for board in report['boards']}
    samples = []
    with tempfile.TemporaryDirectory() as wd:
        tmp = Path(wd)/'sample.dtb'
        for rev in (3,5,6,10):
            raw = (trees/f'crown-rev{rev:02d}.dtb').read_bytes()
            if hashlib.sha256(raw).hexdigest() != hashes[rev]:
                raise ValueError('Unexpected DTB digest')
            samples.append((f'rev{rev:02d}-stock',raw,10))
            tmp.write_bytes(raw)
            run(['fdtput','-tx',tmp,'/memory','reg','0','80000000','0','40000000'])
            samples.append((f'rev{rev:02d}-simulated',tmp.read_bytes(),1))
        original = tmp.read_bytes()
        low = ['0','80000000','0','28000000']
        high = ['0','a8000000','0','18000000']
        for label, banks, code in (
                ('bank-pair',low+high,1),
                ('bank-reverse',high+low,1),
                ('bank-gap',low+['0','a8001000','0','17fff000'],10),
                ('bank-overflow',low+['ffffffff','fffff000','0','2000'],9)):
            run(['fdtput','-tx',tmp,'/memory','reg',*banks])
            samples.append((label,tmp.read_bytes(),code))
        tmp.write_bytes(original)
        run(['fdtput','-c',tmp,'/reserved-memory/test'])
        run(['fdtput','-tx',tmp,'/reserved-memory/test','reg','0','b4000000','0','1000'])
        samples.append(('firmware-conflict',tmp.read_bytes(),14))
        tmp.write_bytes(original)
        run(['fdtput','-tx',tmp,'/','qcom,msm-id','142','20001'])
        samples.append(('wrong-soc',tmp.read_bytes(),7))
    return samples


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--trees',type=Path,required=True)
    cli.add_argument('--program',type=Path,default=Path('build-note9/workspace-crown/native/crown-preflight'))
    cli.add_argument('--transport',type=int,required=True)
    cli.add_argument('--adb',default='adb')
    cli.add_argument('--out',type=Path)
    args = cli.parse_args()
    program = args.program.read_bytes()
    if program[:6] != b'\x7fELF\x02\x01' or program[18:20] != b'\xb7\x00':
        raise ValueError('Expected a locally built AArch64 ELF')
    digest = hashlib.sha256(program).hexdigest()
    tests = cases(args.trees)
    def shell(command):
        return run([args.adb,'-t',str(args.transport),'shell','-T',command]).decode().strip()
    for key,expected in [('ro.product.model','SM-N9600'),('ro.product.device','crownqltechn'),
                         ('ro.board.platform','sdm845'),('ro.build.PDA','N9600ZHU9FWC1')]:
        if shell('getprop '+key) != expected:
            raise RuntimeError('Unexpected device property: '+key)
    if shell('uname -m') != 'aarch64' or shell('id -u') != '2000':
        raise RuntimeError('Expected the ordinary AArch64 ADB shell')
    temp = shell('mktemp -d /data/local/tmp/crown-preflight.XXXXXXXX')
    if not re.fullmatch(r'/data/local/tmp/crown-preflight\.[a-zA-Z0-9]{8}',temp):
        raise RuntimeError('Unexpected temporary directory')
    remote = temp+'/check'
    sample = temp+'/tree.dtb'
    def push(path, dst):
        arg = str(path.resolve())
        if os.name == 'posix' and args.adb.lower().endswith('.exe'):
            arg = run(['wslpath','-w',arg]).decode().strip()
        run([args.adb,'-t',str(args.transport),'push',arg,dst])
    report = dict(mode='native AArch64 EL0 on Android', model='SM-N9600',
                  firmware='N9600ZHU9FWC1', sha256=digest, tests=[])
    try:
        push(args.program,remote)
        if shell('sha256sum '+remote).split()[0] != digest:
            raise RuntimeError('Transfer verification failed')
        shell('chmod 700 '+remote)
        for label,tree,expected in tests:
            with tempfile.TemporaryDirectory(dir=args.program.parent) as wd:
                path = Path(wd)/'tree.dtb'
                path.write_bytes(tree)
                push(path,sample)
            result = shell(remote+' < '+sample)
            print(label, result, flush=True)
            if result != f'CROWN EL0 bytes={len(tree)} verdict={expected}':
                raise RuntimeError('Unexpected preflight result: '+label)
            report['tests'].append(dict(case=label,expected=expected,observed=int(result.split('=')[-1])))
    finally:
        shell('rm -f '+remote+' '+sample+' && rmdir '+temp+' && test ! -e '+temp)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(report,indent=2)+'\n')
    print(f'{len(tests)} native checks passed. Temporary program removed.')


if __name__ == '__main__':
    main()
