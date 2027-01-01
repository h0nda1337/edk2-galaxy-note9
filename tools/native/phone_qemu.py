#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Run the diagnostic as a QEMU virt guest on the Note9, entirely under Android."""
import argparse
import json
from pathlib import Path
import re
import subprocess as sp
import time
import struct
import sys
import tempfile

from prepare_qemu import require, runtime_files, sha256
from test import cases
from device import Phone

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from crown_video import MODES, check_log, frame


class GuestPhone(Phone):
    def start(self):
        self.directory = self.shell('mktemp -d /data/local/tmp/crown-vm.XXXXXXXX')
        require(re.fullmatch(r'/data/local/tmp/crown-vm\.[a-zA-Z0-9]{8}',self.directory),
                'Unexpected temporary directory')
        print('Temporary directory:', self.directory, flush=True)

    def clean(self, files):
        names = ['payload.bin','entry.bin','test.dtb','status.dat','trace.dat','frame.dat']
        names.extend('runtime/'+n for n in files)
        self.run('rm -f '+' '.join(names))
        self.run('if [ -d runtime ]; then rmdir runtime; fi')
        self.shell('rmdir '+self.directory+' && test ! -e '+self.directory)


QEMU = 'timeout 40 ./runtime/ld-linux-aarch64.so.1 --library-path ./runtime ./runtime/qemu-system-aarch64 '
VIRT = ('-machine virt -cpu cortex-a57 -accel tcg -smp 1 -m 2048 -nodefaults -display none '
        '-nic none -qmp stdio -S -no-reboot '
        '-device loader,file=entry.bin,addr=0x80000000,force-raw=on,cpu-num=0 '
        '-device loader,file=payload.bin,addr=0x80080000,force-raw=on '
        '-device loader,file=test.dtb,addr=0x83000000,force-raw=on')


def boot(phone, folder, dtb, capture=None):
    path = folder/'test.dtb'
    path.write_bytes(dtb)
    phone.push(path,'test.dtb')
    remote = 'cd '+phone.directory+' && rm -f status.dat trace.dat frame.dat && '+QEMU+VIRT
    with sp.Popen([*phone.prefix,'shell','-T',remote], stdin=sp.PIPE, stdout=sp.PIPE, text=True) as vm:
        def receive():
            # Windows ADB may turn QMP's CRLF into CRCRLF.
            for line in vm.stdout:
                if line.strip():
                    return json.loads(line)
            raise RuntimeError('QMP connection closed')

        def request(name, **params):
            vm.stdin.write(json.dumps(dict(execute=name,arguments=params))+'\n')
            vm.stdin.flush()
            while True:
                response = receive()
                if 'return' in response:
                    return
                require('event' in response, response)

        def read_guest(addr, size, filename):
            request('pmemsave',val=addr,size=size,filename=filename)
            data = phone.pull(filename,folder/filename)
            require(len(data)==size, 'Unexpected QMP capture size')
            return data

        try:
            require('QMP' in receive(), 'QMP handshake failed')
            request('qmp_capabilities')
            request('cont')
            deadline = time.monotonic()+20
            while True:
                time.sleep(0.4)
                verdict, = struct.unpack('<I',read_guest(0x80080058,4,'status.dat'))
                data = read_guest(0xa2010000,65536,'trace.dat')
                count, = struct.unpack_from('<I',data)
                require(count<=len(data)-4,'Invalid RAM log')
                log = data[4:4+count].decode('ascii',errors='replace').replace('\r','')
                if verdict > 1 or any(s in log for s in ('CROWN DXE PASS\n','CROWN DXE FAIL\n',
                                                         'CROWN SEC REJECT\n','ASSERT ')):
                    request('stop')
                    if 'CROWN DXE PASS' in log:
                        base = check_log(log)
                        if capture:
                            _, h, pitch, _, _ = MODES[-1]
                            frame(read_guest(base,h*pitch*4,'frame.dat'), 2, capture)
                    return verdict, log
                require(time.monotonic()<deadline, 'Guest timeout: '+log[-600:])
        finally:
            if vm.poll() is None:
                try:
                    vm.stdin.write('{"execute":"quit"}\n')
                    vm.stdin.flush()
                    vm.wait(timeout=4)
                except (sp.TimeoutExpired, BrokenPipeError):
                    vm.kill()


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
    phone = GuestPhone(args.adb,args.transport)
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
                capture = args.logs/'ram-gop.png' if label == 'rev10-simulated' else None
                code, text = boot(phone,folder,tree,capture)
                success = all(s in text for s in ('CROWN SEC PASS','CROWN MMU: RAM windows ready',
                               'CrownProbe.efi','CROWN APP: GetMemoryMap Success',
                               'CROWN DXE: StartImage returned Success','CROWN DXE PASS'))
                (args.logs/(label+'.log')).write_text(text)
                require(code==expected and (success if code==1 else not text) and 'ASSERT ' not in text,
                        f'{label}: unexpected verdict {code} or incomplete trace')
                if code==1 and label.startswith('rev'):
                    require('PROJECT Rev'+label[3:5] in text, 'Wrong tree in guest')
                report['cases'].append(dict(case=label,expected=expected,observed=code,
                                            guest_application_passed=success,
                                            gop_crc32=[m[3] for m in MODES] if success else []))
                print(label, 'DXE PASS' if success else f'REJECT {code}', flush=True)
        finally:
            phone.clean(hashes)
    (args.logs/'results.json').write_text(json.dumps(report,indent=2)+'\n')
    print(f'{len(tests)} on-phone QEMU checks passed. Temporary files removed.')


if __name__ == '__main__':
    main()
