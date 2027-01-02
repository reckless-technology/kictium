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
# The application's translations: every language of translation/pofiles/LINGUAS has its catalog in the application, and
# a run of the command line program with a language set says what that language's catalog says.
#
#   check_languages.py --linguas <file> --catalogs <the application's internat folder> --language <code> --output <file>
"""Fails when the application lacks a catalog, or when a translated run printed something else."""

import argparse
import gettext
import pathlib
import re
import sys

# what every ERC and DRC report of the command line program ends with, as the programs' sources have it
MESSAGE = 'Found %d violations\n'


def languages(linguas):
    """The language codes of a LINGUAS file."""
    lines = linguas.read_text(encoding='utf-8').splitlines()
    return [code for line in lines if not line.startswith('#') for code in line.split()]


def problems(linguas, catalogs, language, output):
    """What is wrong, as lines of text."""
    wanted = languages(linguas)
    found = [f'no catalog for {code}' for code in wanted if not (catalogs / code / 'kicad.mo').is_file()]
    if not wanted:
        found.append(f'{linguas} names no language')

    catalog = catalogs / language / 'kicad.mo'
    if not catalog.is_file():
        return found + [f'no catalog to judge the {language} run by']

    with catalog.open('rb') as stream:
        translated = gettext.GNUTranslations(stream).gettext(MESSAGE)
    if translated == MESSAGE:
        return found + [f'the {language} catalog does not translate {MESSAGE!r}']

    # the count stands where %d does
    pattern = r'\d+'.join(re.escape(part) for part in translated.strip().split('%d'))
    if not re.search(pattern, output.read_text(encoding='utf-8', errors='replace')):
        found.append(f'the run did not print {translated.strip()!r}')
    return found


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('--linguas', '--catalogs', '--output'):
        parser.add_argument(name, type=pathlib.Path, required=True)
    parser.add_argument('--language', required=True)
    options = parser.parse_args(arguments)

    found = problems(options.linguas, options.catalogs, options.language, options.output)
    for line in found:
        print(line)
    print(f'{len(languages(options.linguas))} languages, {len(found)} problems')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
