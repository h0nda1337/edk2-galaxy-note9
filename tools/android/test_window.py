#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Temporarily install, run and remove the local test-only Note9 app."""
import argparse
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'native'))
from device import Phone, adb_path
from prepare_qemu import require, sha256

PACKAGE = 'org.crownlab.note9.goptest'


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--apk', type=Path, default=Path('build-note9/android-lab/crown-test.apk'))
    cli.add_argument('--sha256', required=True, help='Digest printed by your local build')
    cli.add_argument('--transport', type=int, required=True)
    cli.add_argument('--adb', default='adb')
    cli.add_argument('--out', type=Path, default=Path('logs/android-window.json'))
    args = cli.parse_args()
    require(sha256(args.apk) == args.sha256.lower(), 'APK does not match the local build')
    phone = Phone(args.adb, args.transport, minimum_kib=300000)
    require(phone.shell('am get-current-user') == '0', 'Use the primary user')
    require(phone.shell('getprop ro.build.version.sdk') == '29', 'Expected Android 10')

    def installed():
        packages = phone.shell('pm list packages -u '+PACKAGE).splitlines()
        return ('package:'+PACKAGE) in packages

    require(not installed(), 'A previous installation exists. Will not replace or uninstall it.')
    require('mWakefulness=Awake' in phone.shell("dumpsys power | grep mWakefulness="), 'Display asleep')
    response = phone.command('install','-t','--user','0',adb_path(args.apk,args.adb))
    require('Success' in response, 'Test-only installation failed')
    try:
        require(installed(), 'Unexpected installation state')
        output = phone.shell('am instrument -w -r '+PACKAGE+'/.CardRunner')
        values = dict(re.findall(r'^INSTRUMENTATION_RESULT: (verdict|surface|readSize|focused|displayMode|crc32|pixels|mismatches)=([A-Za-z0-9_]+)\r?$',
                                 output, flags=re.M))
        print(values,flush=True)
        if 'verdict' not in values:
            raise RuntimeError('No test result. Check Android instrumentation output locally.')
        require('INSTRUMENTATION_CODE: -1' in output and values.get('verdict')=='PASS',
                'Test did not pass: '+values['verdict'])
        expected = {'1440x2960':'498d7d99','1080x2220':'e57c51ab','720x1480':'2545feeb'}
        require(expected.get(values['surface']) == values['crc32'], 'Unexpected rendering checksum')
        w,h = map(int,values['surface'].split('x'))
        require(int(values['pixels'])==w*h and values['mismatches']=='0', 'Pixel mismatch')
    finally:
        require('Success' in phone.command('uninstall',PACKAGE), 'Test package removal failed')
        require(not installed(), 'Test package still present')
        print('Temporary test app removed.')
    report = dict(device='SM-N9600',firmware='N9600ZHU9FWC1',method='Android 10 PixelCopy on the test window',
                  width=w,height=h,android_display_mode=values['displayMode'],gop_crc32=values['crc32'].upper(),
                  pixels=w*h,mismatches=0,window_focused=(values['focused']=='true'),app_removed=True)
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(report,indent=2)+'\n')


if __name__ == '__main__':
    main()
