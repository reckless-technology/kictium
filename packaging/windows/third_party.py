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
"""
Adds to the staged Windows folder's THIRD-PARTY-LICENSES.txt what the folder holds and what the build read:

  - every program and DLL is the build's own, a file of a vcpkg port, or of the Visual C++ runtime;
  - every port whose headers or static libraries the build read, which no file shows;
  - every part of thirdparty/ that was compiled, each of which must already have an entry in the list.

Anything nothing names fails.  The way is packaging/macos/third_party.py's; the parts are shared with it.

Usage: third_party.py --stage <folder> --build <build tree> --source <source tree> --installed <vcpkg's installed>
           --triplet <triplet> --list <THIRD-PARTY-LICENSES.txt in the folder>
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[0:0] = [HERE, os.path.join(HERE, '..', '..', 'tools', 'reckless')]

import linked_components
import stage
from vcpkg_ports import vcpkg_ports

MARKER = 'Libraries inside this application'
RUNTIME = 'Microsoft Visual C++ runtime'
RUNTIME_FILES = re.compile(r'(api-ms-win-.*|ucrtbase|concrt140.*|msvcp140.*|vcruntime140.*|vcomp140|vccorlib140)\.dll')
# where the compiler, the Windows SDK and their headers are
TOOLCHAIN = ('microsoft visual studio', 'windows kits')


def owners_of(shipped_files, system, build_names, ports, triplet_directory):
    """( { file: component }, components only the build read, what nothing names )."""
    # a port's programs wherever it has them, since the folder may take one from anywhere (ngspice's code models lie in
    # lib/); where two ports have a name, the one in bin/ is the one whose file the folder takes
    port_files = {}
    for path, port in sorted(ports.items(), key=lambda item: item[0].startswith('bin/')):
        if path.lower().endswith(stage.PROGRAMS):
            port_files[os.path.basename(path).lower()] = port

    shipped, read, unknown = {}, set(), []
    for path in shipped_files:
        name = os.path.basename(path)
        if name.lower() in port_files:
            shipped[name] = port_files[name.lower()]
        elif RUNTIME_FILES.fullmatch(name.lower()):
            shipped[name] = RUNTIME
        elif name.lower() not in build_names:
            unknown.append(path)

    inside = os.path.normcase(triplet_directory) + os.sep
    by_name = {os.path.normcase(os.path.normpath(path)): port for path, port in ports.items()}
    for path in sorted(system):
        normal = os.path.normcase(path)
        if normal.startswith(inside) and normal[len(inside):] in by_name:
            read.add(by_name[normal[len(inside):]])
        elif not any(part in path.lower() for part in TOOLCHAIN):
            unknown.append(path)

    return shipped, read - set(shipped.values()), unknown


def built_names(build, installed):
    """The names of the files the build made.  vcpkg's folder, which lies inside its tree, is not of its making."""
    names = set()
    for folder, subfolders, files in os.walk(build):
        subfolders[:] = [name for name in subfolders
                         if os.path.normcase(os.path.join(folder, name)) != os.path.normcase(installed)]
        names.update(name.lower() for name in files)
    return names


def section(title, lines):
    return [title, '-' * len(title), ''] + lines + ['']


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('stage', 'build', 'source', 'installed', 'triplet', 'list'):
        parser.add_argument('--' + name, required=True)
    options = parser.parse_args(arguments)
    build = os.path.realpath(options.build)
    source = os.path.realpath(options.source)
    installed = os.path.realpath(options.installed)
    triplet_directory = os.path.join(installed, options.triplet)

    with open(options.list, encoding='utf-8') as handle:
        text = handle.read()
    if MARKER in text:
        print('third_party.py: %s already has the sections' % options.list, file=sys.stderr)
        return 1

    shipped_files = [str(path) for path in stage.programs(stage.pathlib.Path(options.stage))]
    system, thirdparty = linked_components.compiled_inputs(build, source)
    if not shipped_files or not system or not thirdparty:
        print('third_party.py: found %d programs, %d files read and %d parts of thirdparty/: too little to be '
              'believed' % (len(shipped_files), len(system), len(thirdparty)), file=sys.stderr)
        return 1

    ports, versions = vcpkg_ports(installed, options.triplet)
    shipped, read, unknown = owners_of(shipped_files, {os.path.realpath(path) for path in system},
                                       built_names(build, installed), ports,
                                       triplet_directory)
    if unknown:
        print('third_party.py: nothing says what these are, or under what license:\n  %s' % '\n  '.join(unknown[:40]),
              file=sys.stderr)
        return 1

    unlisted = [name for name in thirdparty if not re.search(r'third-?party/%s\b' % re.escape(name), text)]
    if unlisted:
        print('third_party.py: compiled in, but without an entry in the third-party list: %s' % ', '.join(unlisted),
              file=sys.stderr)
        return 1

    notices = os.path.dirname(os.path.abspath(options.list))
    for component in sorted((set(shipped.values()) | read) - {RUNTIME}):
        license_file = os.path.join(triplet_directory, 'share', component, 'copyright')
        if not os.path.isfile(license_file):
            print('third_party.py: no license text for %s at %s' % (component, license_file), file=sys.stderr)
            return 1
        os.makedirs(os.path.join(notices, 'third-party', component), exist_ok=True)
        shutil.copyfile(license_file, os.path.join(notices, 'third-party', component, 'copyright'))

    def described(component):
        if component == RUNTIME:
            return '%s (redistributed under the terms of the Visual Studio license)' % component
        version = ' ' + versions[component] if component in versions else ''
        return '%s%s (license: third-party/%s/copyright)' % (component, version, component)

    lines = section(MARKER, ['    %s: %s' % (name, described(shipped[name])) for name in sorted(shipped)])
    lines += section('Libraries whose headers or static libraries the build read, and which add no file',
                     ['    ' + described(component) for component in sorted(read)])
    lines += ['Parts of thirdparty/ built into these programs: %s' % ', '.join(thirdparty), '']

    with open(options.list, 'a', encoding='utf-8') as handle:
        handle.write('\n' + '\n'.join(lines))

    print('third-party list: %d libraries in the folder, %d more read by the build, %d parts of thirdparty/'
          % (len(shipped), len(read), len(thirdparty)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
