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
Writes what the installer script includes about one staged folder: the files to pack for each component, the files
and folders the uninstaller removes (the folder is never removed wholesale), and the programs which must not be running.
Also writes the license page's text with the byte order mark NSIS needs to read it as UTF-8.

Usage: installer_files.py --stage <folder> --out <files.nsh> --license <text> --license-out <file>
           [--component <name>=<folder of the stage>]...
"""

import argparse
import pathlib
import sys


def source(text):
    """A file the compiler reads: it is taken as it stands, between quotes."""
    if '"' in text or '${' in text:
        raise ValueError('a name the installer script cannot hold: %s' % text)
    return text


def installed(path):
    """A place on the user's machine, which the installer reads as it runs: "$" starts a variable there."""
    return '$INSTDIR\\' + source('\\'.join(path.parts)).replace('$', '$$')


def script(stage, components):
    """The text to include.  Components maps a name to the folder of the stage which it holds; the rest is Core."""
    files = sorted(path.relative_to(stage) for path in stage.rglob('*') if path.is_file())
    parts = {name: [] for name in ['Core'] + list(components)}
    for path in files:
        posix = path.as_posix()
        name = next((name for name, folder in components.items() if posix.startswith(folder + '/')), 'Core')
        parts[name].append(path)

    empty = [name for name, held in parts.items() if not held]
    if empty:
        raise ValueError('nothing in the folder for: %s' % ', '.join(empty))

    lines = []
    for name, held in parts.items():
        size = sum((stage / path).stat().st_size for path in held)
        lines += ['!define SIZE_%s %d' % (name.upper(), size // 1024), '!macro Install%s' % name]
        folder = None
        for path in held:
            if path.parent != folder:
                folder = path.parent
                lines.append('  SetOutPath "%s"' % (installed(folder) if folder.parts else '$INSTDIR'))
            lines.append('  File "%s"' % source(str(stage / path)))
        lines.append('!macroend')

    folders = {parent for path in files for parent in path.parents if parent.parts}
    lines.append('!macro RemoveFiles')
    lines += ['  Delete "%s"' % installed(path) for path in files]
    # the deepest first; RMDir without /r leaves a folder which holds anything else
    lines += ['  RMDir "%s"' % installed(path) for path in sorted(folders, key=lambda path: (-len(path.parts), path))]
    lines.append('!macroend')

    lines.append('!macro CheckPrograms')
    lines += ['  !insertmacro CheckProgram "%s"' % installed(path) for path in files if path.suffix.lower() == '.exe']
    lines.append('!macroend')
    return '\n'.join(lines) + '\n'


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('stage', 'out', 'license', 'license-out'):
        parser.add_argument('--' + name, required=True)
    parser.add_argument('--component', action='append', default=[])
    options = parser.parse_args(arguments)

    try:
        components = dict(item.split('=', 1) for item in options.component)
        text = script(pathlib.Path(options.stage).resolve(), components)
    except ValueError as error:
        print('installer_files.py: %s' % error, file=sys.stderr)
        return 1

    pathlib.Path(options.out).write_text(text, encoding='utf-8-sig')
    page = pathlib.Path(options.license).read_text(encoding='utf-8')
    pathlib.Path(options.license_out).write_text(page, encoding='utf-8-sig', newline='\r\n')
    return 0


if __name__ == '__main__':
    sys.exit(main())
