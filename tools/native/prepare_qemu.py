#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Extract a verified Debian arm64 QEMU runtime into a new directory, without installing packages."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess as sp
import tarfile
import tempfile

LOCK = Path(__file__).with_name('debian-arm64.json')


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def runtime_files(folder):
    expected = json.loads(LOCK.read_text())['runtime']
    require({f.name for f in folder.iterdir()} == set(expected), 'Unexpected runtime contents')
    for name, digest in expected.items():
        path = folder / name
        require(re.fullmatch(r'[a-zA-Z0-9._+-]+', name) and not name.startswith('.'), name)
        require(path.is_file() and not path.is_symlink() and sha256(path) == digest,
                'Runtime digest mismatch: ' + name)
    return expected


def extract(archive, files, dest):
    # Do not unpack symlinks, run maintainer scripts or install on either system.
    with sp.Popen(['dpkg-deb','--fsys-tarfile', archive], stdout=sp.PIPE) as proc:
        with tarfile.open(fileobj=proc.stdout, mode='r|') as tar:
            for member in tar:
                if member.name not in files:
                    continue
                name = files[member.name]
                require(member.isfile() and re.fullmatch(r'[a-zA-Z0-9._+-]+', name)
                        and not name.startswith('.'), 'Unexpected member')
                with (dest / name).open('xb') as output:
                    output.write(tar.extractfile(member).read())
        proc.stdout.read()
        require(proc.wait() == 0, 'dpkg-deb failed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache', type=Path, default=Path('build-note9/debs'))
    parser.add_argument('--runtime', type=Path, default=Path('build-note9/arm64-qemu'))
    args = parser.parse_args()
    if args.runtime.exists():
        runtime_files(args.runtime)
        print('Existing runtime verified')
        return
    args.cache.mkdir(parents=True, exist_ok=True)
    args.runtime.parent.mkdir(parents=True, exist_ok=True)
    packages = json.loads(LOCK.read_text())['packages']
    with tempfile.TemporaryDirectory(dir=args.runtime.parent) as td:
        staging = Path(td)/'arm64'
        staging.mkdir()
        for name, package in packages.items():
            require(re.fullmatch(r'[a-z0-9][a-z0-9.+-]+', name), 'Bad package name')
            archive = args.cache / (name+'.deb')
            if not archive.is_file():
                print('Fetching', name, flush=True)
                with tempfile.TemporaryDirectory(dir=args.cache) as work:
                    new = Path(work)/'archive.deb'
                    sp.run(['curl','--proto','=https','--fail','--location','--retry','2',
                            '--silent','--show-error','--max-time','180',
                            'https://deb.debian.org/debian/'+package['path'],'-o',new], check=True)
                    require(sha256(new) == package['sha256'], 'Download mismatch: '+name)
                    new.rename(archive)
            require(sha256(archive) == package['sha256'], 'Archive mismatch: '+name)
            extract(archive, package['files'], staging)
        hashes = runtime_files(staging)
        staging.rename(args.runtime)
    print(f'{len(hashes)} arm64 files extracted and verified')


if __name__ == '__main__':
    main()
