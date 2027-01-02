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
# Makes the folder the Windows installer packs complete, and checks that it is.  "cmake --install" leaves out every DLL
# vcpkg built: this copies them, each because a file of the folder imports it, and what is only loaded by name.
#
#   stage.py --stage <folder> --search <folder of DLLs>... [--add <file or folder>=<place in the folder>]...
#       [--require <place>]... [--check-only]
#
# A program or DLL may import only what is a part of Windows, or what stands beside the programs (bin/, which Windows
# searches) or beside itself.  Anything else fails: a machine without the build's own libraries would not start it.
"""Gathers the DLLs of the staged folder and fails when one is missing."""

import argparse
import pathlib
import shutil
import sys

import pe

# the file types which are programs or DLLs under another name
PROGRAMS = ('.exe', '.dll', '.kiface', '.pyd', '.cm')

# What Windows itself has (10 and later).  A name is added here only when it is a part of Windows: the Visual C++
# runtime (vcruntime140, msvcp140, concrt140, vcomp140) is not, and travels with the application.
WINDOWS = frozenset(name + '.dll' for name in (
    'advapi32 avrt bcrypt bcryptprimitives cfgmgr32 comctl32 comdlg32 credui crypt32 cryptbase cryptsp d2d1 d3d11 '
    'dbghelp dnsapi dsound dwmapi dwrite dxgi gdi32 gdiplus glu32 hid imm32 iphlpapi kernel32 kernelbase mpr msimg32 '
    'mswsock msvcrt ncrypt netapi32 normaliz ntdll odbc32 ole32 oleacc oleaut32 opengl32 powrprof propsys psapi '
    'rpcrt4 secur32 setupapi shcore shell32 shlwapi ucrtbase user32 userenv usp10 uxtheme version windowscodecs '
    'winhttp wininet winmm wintrust wldap32 ws2_32 wsock32 wtsapi32').split()) | {'winspool.drv'}


def is_of_windows(name):
    name = name.lower()
    # the API sets, which Windows resolves itself
    return name in WINDOWS or name.startswith(('api-ms-win-', 'ext-ms-'))


def programs(stage):
    return sorted(path for path in stage.rglob('*') if path.is_file() and path.suffix.lower() in PROGRAMS)


def named(folder):
    """{ lower-case name: path } of the files of a folder, since Windows does not mind the case."""
    if not folder.is_dir():
        return {}
    return {path.name.lower(): path for path in folder.iterdir() if path.is_file()}


def walk(stage, search, copy):
    """
    ( problems, names of the DLLs copied ).  Every import of every program of the stage is found beside it, in bin/ or
    in Windows; with copy, one found in a folder of search is put into bin/, and its own imports are looked at too.
    """
    binaries = stage / 'bin'
    sources = [named(folder) for folder in search]
    waiting, seen, found, copied = programs(stage), set(), [], []

    while waiting:
        path = waiting.pop(0)
        if path in seen:
            continue
        seen.add(path)
        where = path.relative_to(stage)

        try:
            machine, names = pe.read(path)
        except pe.NotPe as error:
            found.append(f'{where}: cannot be read: {error}')
            continue

        if machine != pe.AMD64:
            found.append(f'{where}: not an x64 image (machine {machine:#06x})')

        present = named(binaries) | named(path.parent)
        for name in names:
            if is_of_windows(name):
                continue
            if name.lower() in present:
                continue
            source = next((files[name.lower()] for files in sources if name.lower() in files), None)
            if source is None or not copy:
                found.append(f'{where}: needs {name}, which is neither in the folder nor a part of Windows')
                continue
            binaries.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, binaries / source.name)
            copied.append(source.name)
            waiting.append(binaries / source.name)
            present = named(binaries) | named(path.parent)

    return found, copied


def add(stage, pairs):
    """Copies what is loaded by name or read at run time; each source must exist."""
    found = []
    for pair in pairs:
        source_text, separator, place = pair.partition('=')
        source = pathlib.Path(source_text)
        if not separator or not place or not source.exists():
            found.append(f'--add {pair}: no such file or folder, or no place named')
        elif source.is_dir():
            shutil.copytree(source, stage / place, dirs_exist_ok=True)
        else:
            (stage / place).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, stage / place)
    return found


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=pathlib.Path, required=True)
    parser.add_argument('--search', type=pathlib.Path, action='append', default=[])
    parser.add_argument('--add', action='append', default=[])
    parser.add_argument('--require', action='append', default=[])
    parser.add_argument('--check-only', action='store_true')
    options = parser.parse_args(arguments)

    # what is added comes first, so that what it imports is gathered as well
    found = [] if options.check_only else add(options.stage, options.add)
    walked, copied = walk(options.stage, options.search, not options.check_only)
    found += walked
    found += [f'{place} is not in the folder' for place in options.require if not (options.stage / place).exists()]

    count = len(programs(options.stage))
    if not count:
        found.append(f'{options.stage} holds no program or DLL')

    for line in found:
        print(line)
    if copied:
        print(f'copied {len(copied)}: {" ".join(sorted(copied))}')
    print(f'{count} programs and DLLs, {len(found)} problems')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
