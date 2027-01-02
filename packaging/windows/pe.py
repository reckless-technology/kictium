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
# What a Windows program or DLL says it needs: its machine and the DLLs of its import and delay-load import tables,
# read from the file with nothing but Python, so that the check runs where there is no Windows.
"""Reads the import tables of a PE file."""

import struct

AMD64 = 0x8664


class NotPe(Exception):
    """The file is not a PE file, or is one which cannot be read."""


def _string(data, offset):
    end = data.find(b'\0', offset)
    if offset < 0 or offset >= len(data) or end < 0:
        raise NotPe('a name lies outside the file')
    return data[offset:end].decode('ascii', errors='replace')


def read(path):
    """( machine, [names of the DLLs needed, as the file spells them] ) of the PE file at path."""
    with open(path, 'rb') as stream:
        data = stream.read()

    try:
        if data[:2] != b'MZ':
            raise NotPe('no MZ header')
        header = struct.unpack_from('<I', data, 0x3c)[0]
        if data[header:header + 4] != b'PE\0\0':
            raise NotPe('no PE header')
        machine, section_count = struct.unpack_from('<HH', data, header + 4)
        optional_size = struct.unpack_from('<H', data, header + 20)[0]
        optional = header + 24
        magic = struct.unpack_from('<H', data, optional)[0]
        if magic not in (0x10b, 0x20b):
            raise NotPe('not a 32-bit or 64-bit image')
        wide = magic == 0x20b
        image_base = struct.unpack_from('<Q' if wide else '<I', data, optional + (24 if wide else 28))[0]
        directories = optional + (112 if wide else 96)
        directory_count = struct.unpack_from('<I', data, directories - 4)[0]

        sections = []
        for number in range(section_count):
            entry = optional + optional_size + 40 * number
            virtual_size, address, raw_size, raw = struct.unpack_from('<IIII', data, entry + 8)
            sections.append((address, max(virtual_size, raw_size), raw))

        def offset(address):
            for start, size, raw in sections:
                if start <= address < start + size:
                    return raw + address - start
            raise NotPe('an address lies in no section')

        def table(index):
            if index >= directory_count:
                return 0
            return struct.unpack_from('<I', data, directories + 8 * index)[0]

        names = []
        # the import table: 20 bytes an entry, the DLL's name in the fourth word, ended by an empty entry
        if table(1):
            entry = offset(table(1))
            while True:
                words = struct.unpack_from('<IIIII', data, entry)
                if not any(words):
                    break
                names.append(_string(data, offset(words[3])))
                entry += 20
        # the delay-load table: 32 bytes an entry, its addresses relative to the image unless its first word says else
        if table(13):
            entry = offset(table(13))
            while True:
                words = struct.unpack_from('<IIIIIIII', data, entry)
                if not words[1]:
                    break
                address = words[1] if words[0] & 1 else words[1] - image_base
                names.append(_string(data, offset(address)))
                entry += 32
    except struct.error as error:
        raise NotPe('the file ends too soon') from error

    return machine, names
