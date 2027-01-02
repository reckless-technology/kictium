#!/usr/bin/env python3
#
# This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
# Copyright Reckless Technology.
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-only
#
# Installs and removes the Windows installer and checks what that changes: the files, the registry, the Start menu.  It
# changes the machine it runs on, so it is for a machine or a Wine prefix which is thrown away, never one in use.
#
#   test_install.py --installer <setup.exe> --stage <the folder it packed, or a file listing its files>
#       [--older <setup.exe> --old-file <place>] [--running <place of a program which stays running>]
#       [--version-of <place of a program which prints its version>] [--wine]
#
# --older installs that one first and the installer over it; --old-file names a file only the older one has.  With
# --wine the installer runs under Wine on Linux; without it the script runs on Windows.
"""Tests what installing and uninstalling change."""

import argparse
import os
import pathlib
import subprocess
import sys
import tempfile
import time

PRODUCT = 'Kictium'
UNINSTALL = r'Software\Microsoft\Windows\CurrentVersion\Uninstall'
# the parts of the registry the installer writes in
KEYS = (r'Software\Classes', UNINSTALL, r'Software\RegisteredApplications', 'Software\\' + PRODUCT)
# another program's default for a type, which installing and uninstalling must leave
OTHERS_DEFAULT = (r'HKCU\Software\Classes\.kicad_pro', 'Another.Project')
SCOPES = {
    'user': {'switch': '/CurrentUser', 'hive': 'HKCU', 'folder': '%LOCALAPPDATA%\\Programs',
             'menu': '%APPDATA%\\Microsoft\\Windows\\Start Menu\\Programs'},
    'machine': {'switch': '/AllUsers', 'hive': 'HKLM', 'folder': '%ProgramW6432%',
                'menu': '%ProgramData%\\Microsoft\\Windows\\Start Menu\\Programs'},
}


class Failure(Exception):
    pass


class Machine:
    """Runs programs and reads paths of Windows, on Windows or in a Wine prefix."""

    def __init__(self, wine):
        self.wine = wine

    def run(self, command_line, check=True):
        """command_line is Windows's: NSIS wants _?= and /D= last and unquoted, which a list would not give."""
        if self.wine:
            program, _, rest = command_line[1:].partition('"')
            # Wine takes the words and joins them again, quoting those with spaces; NSIS's last switch is kept whole
            words = rest.split(' _?=') if ' _?=' in rest else rest.split(' /D=')
            switch = ' _?=' if ' _?=' in rest else ' /D='
            arguments = words[0].split()
            if len(words) > 1:
                arguments += (switch.strip() + words[1]).split(' ')
            command = ['wine', program] + arguments
        else:
            command = command_line
        # into a file, not a pipe: Wine's own processes inherit a pipe and hold it open long after the program ends
        with tempfile.TemporaryFile() as output:
            result = subprocess.run(command, stdout=output, stderr=subprocess.DEVNULL, timeout=900)
            output.seek(0)
            result.stdout = output.read()
        if check and result.returncode != 0:
            raise Failure('%s ended with %d' % (command_line, result.returncode))
        return result

    def expand(self, text):
        if not self.wine:
            return os.path.expandvars(text)
        output = subprocess.run(['wine', 'cmd', '/c', 'echo ' + text], capture_output=True, check=True).stdout
        return output.decode('utf-8', 'replace').strip()

    def path(self, windows):
        """The place of a Windows path in this system's files."""
        if not self.wine:
            return pathlib.Path(windows)
        output = subprocess.run(['winepath', '-u', windows], capture_output=True, check=True).stdout
        return pathlib.Path(output.decode().strip())

    def registry(self, hive):
        """{ (key, value name): data } of the parts the installer writes in."""
        values = {}
        for root in KEYS:
            key = None
            result = self.run('"reg" query %s\\%s /s /reg:64' % (hive, root), check=False)
            for line in result.stdout.decode('utf-8', 'replace').splitlines():
                if line.startswith('HKEY'):
                    key = line.strip()
                    values[(key, None)] = ''
                elif line.startswith('    ') and key:
                    parts = line.strip().split('    ', 2)
                    values[(key, parts[0])] = '    '.join(parts[1:])
        return values


def expect(condition, message):
    if not condition:
        raise Failure(message)


def files_under(folder):
    if not folder.is_dir():
        return set()
    return {path.relative_to(folder).as_posix() for path in folder.rglob('*') if path.is_file()}


def differences(before, after):
    return sorted('%s %s: %r -> %r' % (key, name, before.get((key, name)), after.get((key, name)))
                  for key, name in set(before) | set(after) if before.get((key, name)) != after.get((key, name)))


def packed_files(stage):
    path = pathlib.Path(stage)
    if path.is_file():
        return set(path.read_text(encoding='utf-8-sig').replace('\\', '/').splitlines()) - {''}
    return files_under(path)


def uninstall(machine, folder, scope, check=True):
    # _?= runs the uninstaller in place and waits for it, and then it cannot remove itself
    return machine.run('"%s\\uninstall.exe" %s /S _?=%s' % (folder, SCOPES[scope]['switch'], folder), check)


def check_installed(machine, options, folder, scope):
    held = files_under(machine.path(folder))
    packed = packed_files(options.stage)
    expect(held == packed | {'uninstall.exe'},
           'installed differs from packed: missing %s, extra %s'
           % (sorted(packed - held)[:10], sorted(held - packed - {'uninstall.exe'})[:10]))
    values = machine.registry(SCOPES[scope]['hive'])
    text = '\n'.join('%s|%s|%s' % (key, name, data) for (key, name), data in values.items())
    for wanted in ('Uninstall\\' + PRODUCT, 'Kictium.Project', '.kicad_pro\\OpenWithProgids', 'RegisteredApplications'):
        expect(wanted in text, 'the registry lacks ' + wanted)
    menu = machine.path(machine.expand(SCOPES[scope]['menu'])) / PRODUCT
    expect((menu / (PRODUCT + '.lnk')).is_file(), 'no shortcut in the Start menu')

    if options.version_of:
        # with none of the build's folders to find a library in
        path = machine.expand('%SystemRoot%\\System32')
        result = subprocess.run([folder + '\\' + options.version_of, 'version'], capture_output=True, timeout=300,
                                env=dict(os.environ, PATH=path))
        expect(result.returncode == 0, '%s ended with %d' % (options.version_of, result.returncode))


def check_one(machine, options, scope, folder, is_chosen):
    settings = SCOPES[scope]
    switch = settings['switch'] + (' /S /D=' + folder if is_chosen else ' /S')
    menu = machine.path(machine.expand(settings['menu'])) / PRODUCT
    before = machine.registry(settings['hive'])

    if options.older:
        machine.run('"%s" %s' % (options.older, switch))
        expect((machine.path(folder) / options.old_file).is_file(), 'the older installer left no ' + options.old_file)

    # over the older one without /D: the folder is found from what it left
    machine.run('"%s" %s' % (options.installer, settings['switch'] + ' /S' if options.older else switch))
    if options.older:
        expect(not (machine.path(folder) / options.old_file).exists(), 'the older version\'s file is still there')
    check_installed(machine, options, folder, scope)

    if options.running:
        program = '%s\\%s' % (folder, options.running)
        process = subprocess.Popen(['wine', program] if machine.wine else [program])
        try:
            time.sleep(5)
            held = files_under(machine.path(folder))
            expect(uninstall(machine, folder, scope, check=False).returncode == 2,
                   'the uninstaller did not refuse while %s ran' % options.running)
            result = machine.run('"%s" %s /S' % (options.installer, settings['switch']), check=False)
            expect(result.returncode == 2, 'the installer did not refuse while %s ran' % options.running)
            expect(files_under(machine.path(folder)) == held, 'files went while the program ran')
        finally:
            if machine.wine:
                subprocess.run(['wine', 'taskkill', '/f', '/im', os.path.basename(program.replace('\\', '/'))],
                               capture_output=True)
            process.kill()
            process.wait()
            time.sleep(2)

    # what a user made in the folder is not the installer's to remove
    own = machine.path(folder) / 'share' / 'made by a user.txt'
    own.write_text('mine')
    uninstall(machine, folder, scope)
    left = files_under(machine.path(folder))
    expect(left == {'uninstall.exe', 'share/made by a user.txt'}, 'left behind: %s' % sorted(left)[:10])
    own.unlink()
    (machine.path(folder) / 'uninstall.exe').unlink()
    expect(not menu.exists(), 'the Start menu folder is still there')
    changed = differences(before, machine.registry(settings['hive']))
    expect(not changed, 'the registry is not as it was:\n  ' + '\n  '.join(changed[:20]))
    print('%s, %s folder: installed and removed' % (scope, 'a chosen' if is_chosen else 'the default'))


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--installer', required=True)
    parser.add_argument('--stage', required=True)
    parser.add_argument('--older')
    parser.add_argument('--old-file')
    parser.add_argument('--running')
    parser.add_argument('--version-of')
    parser.add_argument('--wine', action='store_true')
    options = parser.parse_args(arguments)
    machine = Machine(options.wine)

    key, value = OTHERS_DEFAULT
    machine.run('"reg" add %s /ve /d %s /f' % (key, value))
    try:
        for scope, settings in SCOPES.items():
            default = machine.expand(settings['folder']) + '\\' + PRODUCT
            check_one(machine, options, scope, default, is_chosen=False)
        check_one(machine, options, 'user', machine.expand('%TEMP%') + '\\chosen folder', is_chosen=True)
        shown = machine.run('"reg" query %s /ve' % key).stdout.decode('utf-8', 'replace')
        expect(value in shown, 'another program\'s default was changed')
    except Failure as failure:
        print('test_install.py: %s' % failure, file=sys.stderr)
        return 1
    finally:
        machine.run('"reg" delete %s /ve /f' % key, check=False)
    return 0


if __name__ == '__main__':
    sys.exit(main())
