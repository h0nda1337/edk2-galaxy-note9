# SPDX-License-Identifier: BSD-2-Clause-Patent
"""ADB helpers pinned to one authorized, unprivileged Note9 FWC1 transport."""
import os
import subprocess as sp

from prepare_qemu import require, sha256


def adb_path(path, adb):
    arg = str(path.resolve())
    if os.name == 'posix' and adb.lower().endswith('.exe'):
        return sp.check_output(['wslpath','-w',arg],text=True).strip()
    return arg


class Phone:
    def __init__(self, adb, transport, minimum_kib=800000):
        self.adb = adb
        self.prefix = [adb,'-t',str(transport)]
        identity = self.shell('getprop ro.product.model; getprop ro.product.device; '
                              'getprop ro.board.platform; getprop ro.build.PDA; uname -m; id -u')
        require(identity.split() == ['SM-N9600','crownqltechn','sdm845','N9600ZHU9FWC1','aarch64','2000'],
                'Use the ordinary ADB shell on an SM-N9600 running FWC1')
        available = int(self.shell('grep MemAvailable /proc/meminfo').split()[1])
        require(available > minimum_kib, 'Not enough free memory for this test')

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
