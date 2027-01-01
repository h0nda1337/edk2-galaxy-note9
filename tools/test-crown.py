#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the AArch64 RAM target in QEMU without a disk, USB or network."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess as sp
import tempfile
import time

from crown_video import MODES, check_log, frame


REASONS = {
    2:'load address', 3:'FDT header or address', 4:'initrd', 5:'compatible or root cell widths',
    6:'model', 7:'SoC', 8:'board', 9:'memory encoding', 10:'RAM coverage',
    11:'reservation table', 12:'reserved-memory bus', 13:'reg encoding', 14:'reservation collision',
}
EXPECTED = {
    'missing-ram':10, 'short-ram':10, 'wrong-board':8, 'wrong-model':6, 'wrong-soc':7,
    'bad-cells':12, 'reserve-heap':14, 'reserve-fd':14, 'reserve-cross':14, 'reserve-multi':14,
    'reserve-overflow':14, 'reserve-invalid':13, 'initrd-incomplete':4, 'initrd-conflict':4,
    'nonidentity-ranges':12, 'memreserve-conflict':11, 'wrong-compat':5,
    'bank-gap':10, 'bank-overflow':9, 'too-many-banks':9,
    'malformed-memory':9, 'bad-magic':3, 'outside-load-window':2,
}


def require(value, reason):
    if not value:
        raise RuntimeError(reason)


def put(path, node, prop, *values):
    sp.run(['fdtput', '-tx', path, node, prop, *(f'{i:x}' for i in values)], check=True)


def synthetic(dest, rev):
    # Minimal fixture only. No Samsung code or boot files are needed.
    dts = f"""/dts-v1/;
    / {{
      model = "Samsung CROWNQLTE CHN HK PROJECT Rev{rev:02d}";
      compatible = "qcom,sdm845";
      #address-cells = <2>; #size-cells = <2>;
      qcom,msm-id = <321 0x20001>;
      qcom,board-id = <8 {rev}>;
      memory {{ device_type = "memory"; reg = <0 0 0 0>; }};
      reserved-memory {{
        #address-cells = <2>; #size-cells = <2>; ranges;
        cont_splash_region@9d400000 {{ reg = <0 0x9d400000 0 0x800000>; }};
        rkp_region@9fa00000 {{ reg = <0 0x9fa00000 0 0x1100000>; }};
        camera_mem_region {{ reg = <0 0xc0000000 0 0x24400000>; }};
      }};
    }};"""
    sp.run(['dtc','-q','-I','dts','-O','dtb','-o',dest], input=dts.encode(), check=True)


def run_guest(tmp, base, dt_addr, el2=False, capture=None):
    sentinels = [0xa2000000, 0xa2020000, 0xa3000000, 0xb2fc0000, 0xb4000000]
    args = ['qemu-system-aarch64','-machine','virt,virtualization=on' if el2 else 'virt','-cpu','cortex-a57','-accel','tcg',
            '-m','2048','-smp','1','-nodefaults','-display','none','-nic','none',
            '-qmp','stdio','-S','-no-reboot',
            '-device','loader,file=entry.bin,addr=0x80000000,force-raw=on,cpu-num=0',
            '-device',f'loader,file=payload.bin,addr={base:#x},force-raw=on',
            '-device',f'loader,file=test.dtb,addr={dt_addr:#x},force-raw=on']
    for address in sentinels:
        args += ['-device',f'loader,addr={address:#x},data=0x695ac30f,data-len=4']
    with sp.Popen(args, cwd=tmp, stdin=sp.PIPE, stdout=sp.PIPE, text=True) as vm:
        def request(name, **params):
            vm.stdin.write(json.dumps(dict(execute=name, arguments=params))+'\n')
            vm.stdin.flush()
            while True:
                packet = json.loads(vm.stdout.readline())
                if 'return' in packet:
                    return packet['return']
                require('event' in packet, packet)
        try:
            require('QMP' in json.loads(vm.stdout.readline()), 'QMP handshake failed')
            request('qmp_capabilities')
            request('cont')
            deadline = time.monotonic()+10
            while True:
                time.sleep(0.08)
                request('pmemsave', val=base+88, size=4, filename='verdict')
                verdict, = struct.unpack('<I',(tmp/'verdict').read_bytes())
                if verdict in REASONS:
                    request('stop')
                    for address in sentinels:
                        request('pmemsave', val=address, size=4, filename='canary')
                        require((tmp/'canary').read_bytes() == struct.pack('<I',0x695ac30f),
                                f'memory changed before rejection at {address:#x}')
                    request('pmemsave', val=0xa2010000, size=4, filename='count')
                    require((tmp/'count').read_bytes() == bytes(4), 'unexpected SEC output')
                    return f'CROWN PREFLIGHT REJECT {verdict} ({REASONS[verdict]}), five sentinel words intact, no SEC log\n'
                require(verdict in (0,1), 'unexpected preflight status')
                request('pmemsave', val=0xa2010000, size=65536, filename='ram.trace')
                data = (tmp/'ram.trace').read_bytes()
                count, = struct.unpack_from('<I',data)
                require(count <= len(data)-4, 'RAM log overflow')
                text = data[4:4+count].decode('ascii', errors='replace').replace('\r','')
                if any(k in text for k in ('CROWN DXE PASS\n','CROWN DXE FAIL\n','CROWN SEC REJECT\n','ASSERT ')):
                    require(verdict == 1, "missing preflight acceptance")
                    if 'CROWN DXE PASS' in text:
                        video = check_log(text)
                        if capture:
                            request('stop')
                            _, h, pitch, _, _ = MODES[-1]
                            request('pmemsave', val=video, size=h*pitch*4, filename='gop.raw')
                            frame((tmp/'gop.raw').read_bytes(), 2, capture)
                    return text
                require(time.monotonic() < deadline, 'guest timeout\n'+text[-1000:])
        finally:
            if vm.poll() is None:
                vm.stdin.write('{"execute":"quit"}\n')
                vm.stdin.flush()
                try:
                    vm.wait(timeout=3)
                except sp.TimeoutExpired:
                    vm.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--payload', type=Path, default=Path('workspace-crown/crown-ram.bin'))
    inputs = parser.add_mutually_exclusive_group()
    inputs.add_argument('--handoff', type=Path, help='run one trusted live DTB without rewriting its memory data')
    inputs.add_argument('--trees', type=Path, help='output directory from crown_ap.py')
    parser.add_argument('--logs', type=Path, default=Path('workspace-crown/test-logs'))
    args = parser.parse_args()
    payload = args.payload.read_bytes()
    require(len(payload) == 0x700000+0x8000 and payload[56:60] == b'ARMd' and
            payload[64:72] == b'CROWN-LB' and
            struct.unpack_from('<QQ',payload,72) == (0xb4000000,0x700000) and
            payload[0x8000+40:0x8000+44] == b'_FVH', 'unexpected diagnostic format or address')
    args.logs.mkdir(exist_ok=True, parents=True)
    results = dict(payload_sha256=hashlib.sha256(payload).hexdigest(),
                   qemu=sp.check_output(['qemu-system-aarch64','--version'],text=True).splitlines()[0],
                   device_trees='FWC1 with simulated RAM' if args.trees else 'synthetic',
                   cases=[])
    if args.trees:
        known = json.loads((args.trees/'fwc1.json').read_text())['boards']
        hashes = {i['board_id'][1]: i['sha256'] for i in known}
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        (tmp/'payload.bin').write_bytes(payload)
        tree = tmp/'test.dtb'
        def launch(base, dt_addr, el2=False, capture=None):
            # ldr x0, fdt; ldr x1, payload; br x1; .align 3; .quad fdt, payload
            (tmp/'entry.bin').write_bytes(struct.pack('<IIIIQQ',0x58000080,0x580000a1,0xd61f0020,0,dt_addr,base))
            return run_guest(tmp,base,dt_addr,el2,capture)

        if args.handoff:
            require(40 <= args.handoff.stat().st_size <= 0x200000, 'FDT size outside lab window')
            data = args.handoff.read_bytes()
            require(40 <= struct.unpack_from('>I',data,4)[0] <= len(data), 'invalid FDT totalsize')
            tree.write_bytes(data)
            observation = launch(0x80080000,0x83000000)
            print('\n'.join(line for line in observation.splitlines() if line.startswith('CROWN ')))
            if 'CROWN DXE PASS' not in observation:
                raise SystemExit(2)
            return

        def case(label, rev=10, reject=False):
            if args.trees:
                raw = (args.trees/f'crown-rev{rev:02d}.dtb').read_bytes()
                require(hashlib.sha256(raw).hexdigest() == hashes[rev], 'DTB hash mismatch')
                tree.write_bytes(raw)
            else:
                synthetic(tree,rev)
            if label != 'missing-ram':
                # Only the upper 1 GiB of the QEMU virt 2 GiB RAM is described.
                put(tree,'/memory','reg',0,0x80000000,0,0x40000000)
            if label == 'bad-magic':
                tree.write_bytes(bytes(4) + tree.read_bytes()[4:])
            elif label == 'wrong-compat':
                sp.run(['fdtput','-ts',tree,'/','compatible','qcom,other'],check=True)
            elif label == 'malformed-memory':
                put(tree,'/memory','reg',0,0x80000000,0x40000000)
            elif label in ('bank-pair','bank-reverse','bank-gap','bank-overflow','too-many-banks'):
                low = (0,0x80000000,0,0x28000000)
                high = (0,0xa8000000,0,0x18000000)
                banks = {
                    'bank-pair': low+high,
                    'bank-reverse': high+low,
                    'bank-gap': low+(0,0xa8001000,0,0x17fff000),
                    'bank-overflow': (0,0x80000000,0,0x40000000,0xffffffff,0xfffff000,0,0x2000),
                    'too-many-banks': low*64+high,
                }
                put(tree,'/memory','reg',*banks[label])
            elif label == 'wrong-board':
                put(tree,'/','qcom,board-id',8,7)
            elif label == 'wrong-soc':
                put(tree,'/','qcom,msm-id',322,0x20001)
            elif label == 'short-ram':
                put(tree,'/memory','reg',0,0x80000000,0,0x30000000)
            elif label == 'bad-cells':
                put(tree,'/reserved-memory','#size-cells',1)
            elif label == 'wrong-model':
                sp.run(['fdtput','-ts',tree,'/','model','Other device'],check=True)
            elif label.startswith('reserve-'):
                node = '/reserved-memory/test'
                sp.run(['fdtput','-c',tree,node],check=True)
                values = {
                    'reserve-heap': (0,0xa3000000,0,4096),
                    'reserve-fd': (0,0xb4000000,0,4096),
                    'reserve-end': (0,0xb4700000,0,4096),
                    'reserve-before': (0,0xa1fff000,0,4096),
                    'reserve-cross': (0,0xa1fff000,0,8192),
                    'reserve-multi': (0,0x81000000,0,4096,0,0xb2fc0000,0,4096),
                    'reserve-overflow': (0xffffffff,0xfffff000,0,8192),
                    'reserve-invalid': (0,0x81000000,4096)}
                put(tree,node,'reg',*values[label])
            elif label.startswith('initrd-'):
                if not args.trees:
                    sp.run(['fdtput','-c',tree,'/chosen'],check=True)
                first = 0xb4000000 if label == 'initrd-conflict' else 0x82000000
                put(tree,'/chosen','linux,initrd-start',0,first)
                if label != 'initrd-incomplete':
                    put(tree,'/chosen','linux,initrd-end',0,first+0x100000)
            elif label == 'nonidentity-ranges':
                put(tree,'/reserved-memory','ranges',0,0,0,0x10000,0,4096)
            elif label == 'memreserve-conflict':
                blob = bytearray(tree.read_bytes())
                off, = struct.unpack_from('>I',blob,16)
                struct.pack_into('>QQ',blob,off,0xb4000000,0x2000)
                tree.write_bytes(blob)
            base, dt_addr = (0x80008000,0x81e00000) if label == 'alternate-base' else (0x80080000,0x83000000)
            if label == 'outside-load-window':
                base = 0x86000000
            text = launch(base,dt_addr,label == 'el2', args.logs/'ram-gop.png' if label == 'rev10' else None)
            (args.logs/(label+'.log')).write_text(text)
            if reject:
                ok = f'CROWN PREFLIGHT REJECT {EXPECTED[label]} (' in text and 'CROWN SEC PASS' not in text and 'CROWN DXE' not in text
            else:
                ok = all(key in text for key in (f'PROJECT Rev{rev:02d}', 'CROWN SEC PASS',
                    'CROWN MMU: RAM windows ready', 'CrownProbe.efi', 'CROWN APP: GetMemoryMap Success',
                    'CROWN DXE: StartImage returned Success', 'CROWN DXE PASS'))
                page = re.search(r'CROWN DXE: page=0x([0-9A-Fa-f]+) status=Success',text)
                ok = ok and page and 0xa3000000 <= int(page[1],16) < 0xb2fc0000
            require(ok and 'ASSERT ' not in text, label+' failed:\n'+text[-900:])
            outcome = 'REJECT ' + str(EXPECTED[label]) if reject else 'DXE PASS'
            observed = re.search(r'CROWN (?:PREFLIGHT )?(REJECT [0-9]+|DXE PASS)',text)[1]
            record = dict(test=label, expected=outcome, observed=observed)
            if not reject:
                record['gop_crc32'] = [row[3] for row in MODES]
            results['cases'].append(record)
            print(label, outcome, flush=True)
        for rev in (3,5,6,10):
            case(f'rev{rev:02d}', rev)
        for label in ('reserve-before','reserve-end','alternate-base','el2','initrd-ok','bank-pair','bank-reverse'):
            case(label)
        for label in EXPECTED:
            case(label,reject=True)
    (args.logs/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print(f"{len(results['cases'])} tests passed ({results['device_trees']})")


if __name__ == '__main__':
    main()
