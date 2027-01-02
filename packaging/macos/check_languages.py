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
# wxWidgets' catalog too where wxWidgets has the language; and runs of the command line program with a language set say
# what that language's catalogs say.
#
#   check_languages.py --linguas <file> --catalogs <the application's internat folder> --language <code> --output <file>
#       --wx-output <file>
"""Fails when the application lacks a catalog, or when a translated run printed something else."""

import argparse
import gettext
import pathlib
import re
import sys

# what every ERC and DRC report of the command line program ends with, as the programs' sources have it
MESSAGE = 'Found %d violations\n'
# one of wxWidgets' own, which it prints when a folder for a report cannot be made
WX_MESSAGE = "Directory '%s' couldn't be created"

# the languages of LINGUAS for which wxWidgets has no catalog (es_MX is served by es), and where it looks for one under
# another name
WITHOUT_WX = ('bg', 'en', 'es_MX', 'et', 'he', 'lo', 'te', 'th')
WX_FOLDERS = {'no': 'nb'}
WX_CATALOG = 'wxstd-3.2.mo'


def languages(linguas):
    """The language codes of a LINGUAS file."""
    lines = linguas.read_text(encoding='utf-8').splitlines()
    return [code for line in lines if not line.startswith('#') for code in line.split()]


def run_problems(catalog, message, output):
    """What is wrong with a run which should have printed the catalog's translation of message."""
    if not catalog.is_file():
        return [f'no {catalog.name} to judge the run by']

    with catalog.open('rb') as stream:
        translated = gettext.GNUTranslations(stream).gettext(message)
    if translated == message:
        return [f'{catalog.name} does not translate {message!r}']

    # whatever the program put in stands where %d or %s does
    pattern = '.+?'.join(re.escape(part) for part in re.split('%[ds]', translated.strip()))
    if not re.search(pattern, output.read_text(encoding='utf-8', errors='replace')):
        return [f'the run did not print {translated.strip()!r}']
    return []


def problems(linguas, catalogs, language, output, wx_output):
    """What is wrong, as lines of text."""
    wanted = languages(linguas)
    found = [f'no catalog for {code}' for code in wanted if not (catalogs / code / 'kicad.mo').is_file()]
    found += [f'no catalog of wxWidgets for {code}' for code in wanted
              if code not in WITHOUT_WX and not (catalogs / WX_FOLDERS.get(code, code) / WX_CATALOG).is_file()]
    if not wanted:
        found.append(f'{linguas} names no language')

    found += run_problems(catalogs / language / 'kicad.mo', MESSAGE, output)
    found += run_problems(catalogs / language / WX_CATALOG, WX_MESSAGE, wx_output)
    return found


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('--linguas', '--catalogs', '--output', '--wx-output'):
        parser.add_argument(name, type=pathlib.Path, required=True)
    parser.add_argument('--language', required=True)
    options = parser.parse_args(arguments)

    found = problems(options.linguas, options.catalogs, options.language, options.output, options.wx_output)
    for line in found:
        print(line)
    print(f'{len(languages(options.linguas))} languages, {len(found)} problems')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
