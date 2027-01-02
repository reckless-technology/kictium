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
"""Tests of the installer's file lists on a made-up folder."""

import pathlib
import tempfile
import unittest

import installer_files


class InstallerFiles(unittest.TestCase):

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name).resolve()
        self.stage = self.root / 'stage'
        for name in ('bin/kictium.exe', 'bin/a.dll', 'share/kictium/demos/one/one $1.kicad_pro', 'top.txt'):
            path = self.stage / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text('x' * 2048)
        self.components = {'Demos': 'share/kictium/demos'}

    def test_lists(self):
        text = installer_files.script(self.stage, self.components)
        core = text[text.index('!macro InstallCore'):text.index('!macroend')]
        self.assertIn('SetOutPath "$INSTDIR\\bin"', core)
        self.assertIn('top.txt', core)
        self.assertNotIn('demos', core)
        self.assertIn('!define SIZE_DEMOS 2', text)
        # the compiler takes a file's name as it stands; the installer reads "$$" as one "$"
        self.assertIn('File "%s"' % (self.stage / 'share/kictium/demos/one/one $1.kicad_pro'), text)
        self.assertIn('Delete "$INSTDIR\\share\\kictium\\demos\\one\\one $$1.kicad_pro"', text)
        self.assertIn('!insertmacro CheckProgram "$INSTDIR\\bin\\kictium.exe"', text)
        self.assertNotIn('CheckProgram "$INSTDIR\\bin\\a.dll"', text)
        # a folder goes after what is in it
        self.assertLess(text.index('RMDir "$INSTDIR\\share\\kictium\\demos\\one"'),
                        text.index('RMDir "$INSTDIR\\share"'))
        self.assertNotIn('RMDir /r', text)

    def test_a_component_with_nothing_fails(self):
        with self.assertRaises(ValueError):
            installer_files.script(self.stage, {'Models': 'share/kictium/3dmodels'})

    def test_license_page_says_it_is_utf8(self):
        (self.root / 'license').write_text('\u00a9\n', encoding='utf-8')
        arguments = ['--stage', str(self.stage), '--out', str(self.root / 'files.nsh'),
                     '--license', str(self.root / 'license'), '--license-out', str(self.root / 'page')]
        self.assertEqual(installer_files.main(arguments), 0)
        self.assertEqual((self.root / 'page').read_bytes(), b'\xef\xbb\xbf\xc2\xa9\r\n')


if __name__ == '__main__':
    unittest.main()
