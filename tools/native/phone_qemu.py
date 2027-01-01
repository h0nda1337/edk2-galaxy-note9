#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Run the diagnostic as a QEMU virt guest on the Note9, entirely under Android."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import struct
import subprocess as sp
import tempfile

from prepare_qemu import require, runtime_files, sha256
from test import cases


def adb_path(path, adb):
    arg = str(path.resolve())
    if os.name == 'posix' and adb.lower().endswith('.exe'):
        return sp.check_output(['wslpath','-w',arg],text=True).strip()
    return arg


class Phone:
    def __init__(self, adb, transport):
        self.adb = adb
        self.prefix = [adb,'-t',str(transport)]
        identity = self.shell('getprop ro.product.model; getprop ro.product.device; '
                              'getprop ro.board.platform; getprop ro.build.PDA; uname -m; id -u')
        require(identity.split() == ['SM-N9600','crownqltechn','sdm845','N9600ZHU9FWC1','aarch64','2000'],
                'Use the ordinary ADB shell on an SM-N9600 running FWC1')
        available = int(self.shell('grep MemAvailable /proc/meminfo').split()[1])
        require(available > 800000, 'Not enough free memory for this test')

    def command(self, *args):
        return sp.check_output([*self.prefix,*args],timeout=60,stdin=sp.DEVNULL,stderr=sp.PIPE).decode().strip()

    def shell(self, command):
        return self.command('shell','-T',command)

    def run(self, command):
        return self.shell('cd '+self.directory+' && '+command)

    def push(self, path, filename):
        self.command('push',adb_path(path,self.adb),self.directory+'/'+filename)
        if path.is_file():
            require(self.run('sha256sum '+filename).split()[0] == sha256(path), 'Transfer error')

    def pull(self, filename, host):
        self.command('pull',self.directory+'/'+filename,adb_path(host,self.adb))
        return host.read_bytes()

    def start(self):
        self.directory = self.shell('mktemp -d /data/local/tmp/crown-vm.XXXXXXXX')
        require(re.fullmatch(r'/data/local/tmp/crown-vm\.[a-zA-Z0-9]{8}',self.directory),
                'Unexpected temporary directory')
        print('Temporary directory:', self.directory, flush=True)

    def clean(self, files):
        names = ['payload.bin','entry.bin','test.dtb','status.dat','trace.dat']
        names.extend('runtime/'+n for n in files)
        self.run('rm -f '+' '.join(names))
        self.run('if [ -d runtime ]; then rmdir runtime; fi')
        self.shell('rmdir '+self.directory+' && test ! -e '+self.directory)


QEMU = 'timeout 25 ./runtime/ld-linux-aarch64.so.1 --library-path ./runtime ./runtime/qemu-system-aarch64 '
VIRT = ('-machine virt -cpu cortex-a57 -accel tcg -smp 1 -m 2048 -nodefaults -display none '
        '-nic none -qmp stdio -S -no-reboot '
        '-device loader,file=entry.bin,addr=0x80000000,force-raw=on,cpu-num=0 '
        '-device loader,file=payload.bin,addr=0x80080000,force-raw=on '
        '-device loader,file=test.dtb,addr=0x83000000,force-raw=on')


def boot(phone, folder, dtb):
    path = folder/'test.dtb'
    path.write_bytes(dtb)
    phone.push(path,'test.dtb')
    requests = [
        dict(execute='qmp_capabilities'),dict(execute='cont'),dict(execute='stop'),
        dict(execute='pmemsave',arguments=dict(val=0x80080058,size=4,filename='status.dat')),
        dict(execute='pmemsave',arguments=dict(val=0xa2010000,size=65536,filename='trace.dat')),
        dict(execute='quit')]
    commands = '; '.join(('sleep 2; ' if i==2 else '')+'echo '+shlex.quote(json.dumps(req))
                         for i,req in enumerate(requests))
    response = phone.run('rm -f status.dat trace.dat && ( '+commands+' ) | '+QEMU+VIRT+' 2>&1')
    require('"QMP"' in response and '"error"' not in response, response[-800:])
    verdict, = struct.unpack('<I',phone.pull('status.dat',folder/'status.dat'))
    data = phone.pull('trace.dat',folder/'trace.dat')
    count, = struct.unpack_from('<I',data)
    require(len(data)==65536 and count<=len(data)-4,'Invalid RAM log')
    return verdict, data[4:4+count].decode('ascii', errors='replace').replace('\r','')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--runtime',type=Path,default=Path('build-note9/arm64-qemu'))
    cli.add_argument('--payload',type=Path,default=Path('build-note9/workspace-crown/crown-ram.bin'))
    cli.add_argument('--trees',type=Path,required=True)
    cli.add_argument('--logs',type=Path,default=Path('logs/phone-qemu'))
    cli.add_argument('--transport',type=int,required=True)
    cli.add_argument('--adb',default='adb')
    args = cli.parse_args()
    hashes = runtime_files(args.runtime)
    with args.payload.open('rb') as fp:
        header = fp.read(96)
    require(header[64:72]==b'CROWN-LB' and args.payload.stat().st_size==0x708000,
            'Use the Crown diagnostic payload')
    tests = cases(args.trees)
    args.logs.mkdir(parents=True, exist_ok=True)
    phone = Phone(args.adb,args.transport)
    report = dict(device='SM-N9600',host='Android 10',guest='QEMU virt, Cortex-A57, TCG',
                  payload_sha256=sha256(args.payload), cases=[])
    with tempfile.TemporaryDirectory(dir=args.logs) as td:
        folder = Path(td)
        entry = folder/'entry.bin'
        entry.write_bytes(struct.pack('<IIIIQQ',0x58000080,0x580000a1,0xd61f0020,0,0x83000000,0x80080000))
        phone.start()
        try:
            phone.push(args.runtime,'runtime')
            remote = phone.run('sha256sum runtime/*').splitlines()
            actual = {line.split()[1]:line.split()[0] for line in remote if line.strip()}
            require(actual == {'runtime/'+k:v for k,v in hashes.items()}, 'Remote runtime mismatch')
            phone.run('chmod 700 runtime/ld-linux-aarch64.so.1 runtime/qemu-system-aarch64')
            version = phone.run(QEMU+'--version')
            require('QEMU emulator version' in version, 'Failed to start QEMU')
            report['qemu'] = version.splitlines()[0]
            phone.push(args.payload,'payload.bin')
            phone.push(entry,'entry.bin')
            for label, tree, expected in tests:
                code, text = boot(phone,folder,tree)
                success = all(s in text for s in ('CROWN SEC PASS','CROWN MMU: RAM windows ready',
                               'CrownProbe.efi','CROWN APP: GetMemoryMap Success',
                               'CROWN DXE: StartImage returned Success','CROWN DXE PASS'))
                (args.logs/(label+'.log')).write_text(text)
                require(code==expected and (success if code==1 else not text) and 'ASSERT ' not in text,
                        f'{label}: unexpected verdict {code} or incomplete trace')
                if code==1 and label.startswith('rev'):
                    require('PROJECT Rev'+label[3:5] in text, 'Wrong tree in guest')
                report['cases'].append(dict(case=label,expected=expected,observed=code,
                                            guest_application_passed=success))
                print(label, 'DXE PASS' if success else f'REJECT {code}', flush=True)
        finally:
            phone.clean(hashes)
    (args.logs/'results.json').write_text(json.dumps(report,indent=2)+'\n')
    print(f'{len(tests)} on-phone QEMU checks passed. Temporary files removed.')


if __name__ == '__main__':
    main()
