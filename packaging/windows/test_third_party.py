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
"""Tests of the Windows third-party list on a made-up folder and build."""

import pathlib
import tempfile
import unittest
from unittest import mock

import third_party


class ThirdParty(unittest.TestCase):

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = pathlib.Path(folder.name).resolve()
        self.stage, self.build = root / 'stage', root / 'build'
        # inside the build tree, as the job has it
        self.installed = self.build / 'vcpkg_installed'
        self.triplet = self.installed / 'x64-windows'
        self.listing = self.stage / 'doc' / 'THIRD-PARTY-LICENSES.txt'
        for path in (self.stage / 'bin' / 'program.exe', self.stage / 'bin' / 'Zlib1.dll',
                     self.stage / 'bin' / 'vcruntime140.dll', self.build / 'program.exe', self.listing,
                     self.triplet / 'share' / 'zlib' / 'copyright', self.triplet / 'share' / 'glm' / 'copyright'):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text('thirdparty/fmt\n' if path == self.listing else 'x')
        info = self.installed / 'vcpkg' / 'info'
        info.mkdir(parents=True)
        (info / 'zlib_1.3_x64-windows.list').write_text('x64-windows/bin/zlib1.dll\n')
        (info / 'glm_0.9_x64-windows.list').write_text('x64-windows/include/glm.hpp\n')
        self.system = {str(self.triplet / 'include' / 'glm.hpp'), '/x/Microsoft Visual Studio/include/vector'}

    def run_list(self):
        arguments = ['--stage', str(self.stage), '--build', str(self.build), '--source', str(self.build.parent / 's'),
                     '--installed', str(self.installed), '--triplet', 'x64-windows', '--list', str(self.listing)]
        with mock.patch.object(third_party.linked_components, 'compiled_inputs',
                               return_value=(self.system, ['fmt'])):
            return third_party.main(arguments)

    def test_names_everything(self):
        self.assertEqual(self.run_list(), 0)
        text = self.listing.read_text()
        self.assertIn('Zlib1.dll: zlib 1.3', text)
        self.assertIn('vcruntime140.dll: Microsoft Visual C++ runtime', text)
        self.assertIn('glm 0.9', text)
        self.assertTrue((self.stage / 'doc' / 'third-party' / 'zlib' / 'copyright').is_file())
        # a second time would write the sections twice
        self.assertEqual(self.run_list(), 1)

    def test_unnamed_file_fails(self):
        (self.stage / 'bin' / 'stranger.dll').write_text('x')
        self.assertEqual(self.run_list(), 1)

    def install_port(self, port, path):
        (self.installed / 'vcpkg' / 'info' / ('%s_1.0_x64-windows.list' % port)).write_text('x64-windows/%s\n' % path)
        for file in (self.triplet / path, self.triplet / 'share' / port / 'copyright', self.stage / path):
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text('x')

    def test_names_a_port_program_outside_bin(self):
        self.install_port('ngspice', 'lib/ngspice/analog.cm')
        self.assertEqual(self.run_list(), 0)
        self.assertIn('analog.cm: ngspice 1.0', self.listing.read_text())
        self.assertTrue((self.stage / 'doc' / 'third-party' / 'ngspice' / 'copyright').is_file())

    def test_a_file_among_the_ports_is_not_of_the_build(self):
        for folder in (self.triplet / 'lib', self.stage / 'bin'):
            folder.mkdir(parents=True, exist_ok=True)
            (folder / 'unrecorded.dll').write_text('x')
        self.assertEqual(self.run_list(), 1)

    def test_unnamed_header_fails(self):
        self.system.add('/opt/elsewhere/header.h')
        self.assertEqual(self.run_list(), 1)

    def test_part_of_thirdparty_without_an_entry_fails(self):
        self.listing.write_text('nothing\n')
        self.assertEqual(self.run_list(), 1)


if __name__ == '__main__':
    unittest.main()
