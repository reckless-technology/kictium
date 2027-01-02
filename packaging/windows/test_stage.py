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
# Tests of pe.py and stage.py on programs made here, byte by byte, so that they run where nothing builds for Windows.
"""Tests of the Windows staging and its import check."""

import contextlib
import io
import pathlib
import struct
import tempfile
import unittest

import pe
import stage

BASE = 0x140000000


def image(imports=(), delayed=(), machine=pe.AMD64):
    """The bytes of a PE32+ file with one section at address 0x1000, file offset 0x200, that names these DLLs."""
    body = bytearray()
    names = {}
    for name in (*imports, *delayed):
        names[name] = 0x1000 + len(body)
        body += name.encode() + b'\0'

    import_table = 0x1000 + len(body)
    for name in imports:
        body += struct.pack('<IIIII', 0, 0, 0, names[name], 1)
    body += bytes(20)
    delay_table = 0x1000 + len(body)
    for name in delayed:
        body += struct.pack('<IIIIIIII', 1, names[name], 0, 0, 0, 0, 0, 0)
    body += bytes(32)

    optional = bytearray(240)
    struct.pack_into('<H', optional, 0, 0x20b)
    struct.pack_into('<Q', optional, 24, BASE)
    struct.pack_into('<I', optional, 108, 16)
    struct.pack_into('<II', optional, 112 + 8, import_table if imports else 0, 0)
    struct.pack_into('<II', optional, 112 + 8 * 13, delay_table if delayed else 0, 0)
    section = struct.pack('<8sIIIIIIHHI', b'.rdata', len(body), 0x1000, len(body), 0x200, 0, 0, 0, 0, 0)
    head = bytearray(b'MZ' + bytes(62))
    struct.pack_into('<I', head, 0x3c, 64)
    head += b'PE\0\0' + struct.pack('<HHIIIHH', machine, 1, 0, 0, 0, len(optional), 0) + optional + section
    return bytes(head + bytes(0x200 - len(head)) + body)


class Staging(unittest.TestCase):

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.stage = pathlib.Path(folder.name) / 'stage'
        self.search = pathlib.Path(folder.name) / 'search'
        self.put(self.stage / 'bin' / 'program.exe', image(['outer.dll', 'KERNEL32.dll', 'api-ms-win-crt-x.dll']))
        self.put(self.search / 'outer.dll', image(['inner.dll']))
        self.put(self.search / 'Inner.dll', image(['msvcrt.dll']))

    def put(self, path, data):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def run_stage(self, *arguments):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            status = stage.main(['--stage', str(self.stage), *arguments])
        return status, output.getvalue()

    def test_reads_both_tables(self):
        self.put(self.stage / 'a.dll', image(['one.dll'], ['two.dll']))
        self.assertEqual(pe.read(self.stage / 'a.dll'), (pe.AMD64, ['one.dll', 'two.dll']))

    def test_missing_dll_fails(self):
        status, output = self.run_stage('--check-only')
        self.assertEqual(status, 1)
        self.assertIn('needs outer.dll', output)

    def test_gathers_what_the_gathered_need(self):
        status, output = self.run_stage('--search', str(self.search))
        self.assertEqual(status, 0, output)
        self.assertEqual(sorted(path.name for path in (self.stage / 'bin').iterdir()),
                         ['Inner.dll', 'outer.dll', 'program.exe'])
        (self.stage / 'bin' / 'Inner.dll').unlink()
        status, output = self.run_stage('--check-only')
        self.assertEqual(status, 1)
        self.assertIn('needs inner.dll', output)

    def test_delayed_import_is_needed_too(self):
        self.put(self.stage / 'bin' / 'program.exe', image(delayed=['lazy.dll']))
        status, output = self.run_stage('--check-only')
        self.assertEqual(status, 1)
        self.assertIn('needs lazy.dll', output)

    def test_runtime_of_the_compiler_is_not_part_of_windows(self):
        self.put(self.stage / 'bin' / 'program.exe', image(['VCRUNTIME140.dll']))
        status, output = self.run_stage('--check-only')
        self.assertEqual(status, 1)
        self.assertIn('VCRUNTIME140.dll', output)

    def test_dll_beside_a_plugin_serves_the_plugin_alone(self):
        self.put(self.stage / 'bin' / 'program.exe', image())
        self.put(self.stage / 'lib' / 'plugin' / 'plugin.dll', image(['beside.dll']))
        self.put(self.stage / 'lib' / 'plugin' / 'beside.dll', image())
        self.assertEqual(self.run_stage('--check-only')[0], 0)
        self.put(self.stage / 'bin' / 'program.exe', image(['beside.dll']))
        self.assertEqual(self.run_stage('--check-only')[0], 1)

    def test_wrong_machine_and_not_a_program_fail(self):
        self.put(self.stage / 'bin' / 'program.exe', image(machine=0x14c))
        self.put(self.stage / 'bin' / 'broken.dll', b'MZ')
        status, output = self.run_stage('--check-only')
        self.assertEqual(status, 1)
        self.assertIn('not an x64 image', output)
        self.assertIn('cannot be read', output)

    def test_added_and_required(self):
        self.put(self.stage / 'bin' / 'program.exe', image())
        self.put(self.search / 'loader.dll', image())
        status, output = self.run_stage('--add', f'{self.search / "loader.dll"}=bin/loader.dll',
                                        '--require', 'bin/loader.dll', '--require', 'etc/fonts')
        self.assertEqual(status, 1)
        self.assertIn('etc/fonts is not in the folder', output)
        self.assertNotIn('bin/loader.dll is not', output)
        status, output = self.run_stage('--add', f'{self.search / "nothing"}=bin/nothing')
        self.assertEqual(status, 1)

    def test_empty_folder_fails(self):
        (self.stage / 'bin' / 'program.exe').unlink()
        self.assertEqual(self.run_stage('--check-only')[0], 1)


if __name__ == '__main__':
    unittest.main()
