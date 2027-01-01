#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build a temporary test-only, permission-free APK with a disposable signing key."""
import argparse
import base64
import hashlib
from pathlib import Path
import secrets
import shutil
import subprocess as sp
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GOOGLE = 'https://dl.google.com/dl/android/maven2/com/android/tools/'
AAPT = '8.6.1-11315950'
ANDROID = ('https://repo.maven.apache.org/maven2/org/robolectric/android-all/'
           '10-robolectric-5803371/android-all-10-robolectric-5803371.jar')
JNI = ('https://android.googlesource.com/platform/libnativehelper/+/'
       'refs/tags/android-10.0.0_r47/include_jni/jni.h?format=TEXT')


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def fetch(cache, url, expected):
    name = url.split('/')[-1].split('?')[0]
    file = cache/name
    if not file.exists():
        with tempfile.TemporaryDirectory(dir=cache) as td:
            temp = Path(td)/'download'
            sp.run(['curl','--proto','=https','-fsSL','--retry','2','--max-time','300',
                    '-o', temp, url], check=True, stdin=sp.DEVNULL)
            if url == JNI:
                temp.write_bytes(base64.b64decode(temp.read_bytes()))
            if sha(temp) != expected:
                raise RuntimeError('Download digest mismatch: '+name)
            temp.rename(file)
    elif sha(file) != expected:
        raise RuntimeError('Cache digest mismatch: '+name)
    return '../' + name


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--edk',type=Path,default=ROOT/'build-note9/Common/edk2')
    cli.add_argument('--work',type=Path,default=ROOT/'build-note9/android-lab')
    cli.add_argument('--windows-jdk',action='store_true',help='Use Windows JDK from WSL on a Windows drive')
    args = cli.parse_args()
    cache = args.work.resolve()
    cache.mkdir(exist_ok=True,parents=True)
    suffix, osname, sep = ('.exe','windows',';') if args.windows_jdk else ('','linux',':')
    aapt_hash = ('d7911de3afa8d5de1f1213f5244de7144093442d4fc20c8eb75d188ebe132ea5'
                 if args.windows_jdk else '955f14e61cac2e1d70a4703b1aa539ca4f348469ac64a155dcce47bda3de52c8')
    android = fetch(cache,ANDROID,'a0ad701eedd47bdaefbac1c2cc80dd400c0adea3cccd8a3ad286f79da1ca294c')
    aapt_jar = fetch(cache,GOOGLE+f'build/aapt2/{AAPT}/aapt2-{AAPT}-{osname}.jar',aapt_hash)
    r8 = fetch(cache,GOOGLE+'r8/8.6.27/r8-8.6.27.jar',
               '9007144728d47b5f11338c9292d5b74899b6579ad9ddc6942d419e3600c3d6d7')
    sign = fetch(cache,GOOGLE+'build/apksig/8.6.1/apksig-8.6.1.jar',
                 'c070ed1394629d74641aa0906f60b2ffa1ee77e6366a1f93437f59717b1aeb89')
    fetch(cache,JNI,'e5a7def850c0e5e0776f97b73430fac6413b24a503ed8dbbe4f44ad15d95f68b')
    with tempfile.TemporaryDirectory(dir=cache) as td:
        d = Path(td)

        def run(*cmd, data=b''):
            return sp.run(cmd,cwd=d,check=True,input=data,timeout=180,stdout=sp.PIPE).stdout

        src = ROOT/'Platform/Samsung/sdm845/crownqltechn'
        inc = args.edk.resolve()/'MdePkg/Include'
        run('aarch64-linux-gnu-gcc','-std=c11','-Os','-shared','-fPIC','-ffixed-x18',
            '-fvisibility=hidden','-mstrict-align','-fshort-wchar','-ffreestanding','-nostdlib',
            '-mgeneral-regs-only','-fno-strict-aliasing','-DMDEPKG_NDEBUG','-Wall','-Werror',
            '-I..','-I'+str(inc),'-I'+str(inc/'AArch64'),'-I'+str(src),HERE/'AndroidGop.c',
            src/'CrownGop.c',src/'CrownVideoTest.c',src/'CrownCard.c',
            '-Wl,-soname,libcrown.so,-z,relro,-z,now,-z,noexecstack,-z,defs,-z,max-page-size=16384',
            '-s','-o','libcrown.so')
        for name in ('AndroidManifest.xml','CardActivity.java','CardRunner.java','SignTest.java'):
            shutil.copyfile(HERE/name, d/name)
        tool = 'aapt2'+suffix
        with zipfile.ZipFile(d/aapt_jar) as z:
            z.extract(tool, d)
        (d/tool).chmod(0o700)
        run('./'+tool,'link','--manifest','AndroidManifest.xml','-I',android,'-o','base.apk')
        (d/'classes').mkdir()
        javac = ('javac'+suffix,'-J-Djava.io.tmpdir=.','-proc:none','-Xlint:-options')
        run(*javac,'--release','8','-cp',android,'-d','classes','CardActivity.java','CardRunner.java')
        run(*javac,'-cp',sign,'SignTest.java')
        run('jar'+suffix,'--create','--file','app.jar','-C','classes','.')
        java = ('java'+suffix,'-Djava.io.tmpdir=.')
        run(*java,'-cp',r8,'com.android.tools.r8.D8','--min-api','29','--lib',android,
            '--output','.','app.jar')
        with zipfile.ZipFile(d/'base.apk','a',compression=zipfile.ZIP_DEFLATED) as z:
            z.write(d/'classes.dex','classes.dex')
            z.write(d/'libcrown.so','lib/arm64-v8a/libcrown.so')

        # Keep the ephemeral signing material in the private build directory.
        password = secrets.token_hex(24).encode()+b'\n'
        run('keytool'+suffix,'-genkeypair','-noprompt','-keystore','temporary.p12',
            '-storetype','PKCS12','-alias','lab','-keyalg','RSA','-keysize','2048',
            '-validity','2','-dname','CN=Note9 local test',data=password*2+b'\n')
        print(run(*java,'-cp','.'+sep+sign,'SignTest',data=password).decode().strip())
        badging = run('./'+tool,'dump','badging','test.apk').decode()
        if ("package: name='org.crownlab.note9.goptest'" not in badging or
                "testOnly='-1'" not in badging or 'uses-permission' in badging):
            raise RuntimeError('Unexpected package, test mode or manifest permission')
        out = cache/'crown-test.apk'
        (d/'test.apk').replace(out)
        print('No requested permissions. APK SHA-256', sha(out))


if __name__ == '__main__':
    main()
