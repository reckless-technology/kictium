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

"""`sch downgrade` keeps what an old root file holds for the sheets below it (#1333)."""

import re
from pathlib import Path

import pytest

import utils
from conftest import KiTestFixture

# The last format which keeps the references, values, footprints, units and page numbers in the root file
ROOT_INSTANCE_VERSION = "20220101"

TWICE_UUIDS = ( "22222222-2222-2222-2222-222222222222", "33333333-3333-3333-3333-333333333333" )
ONCE_UUID = "44444444-4444-4444-4444-444444444444"
SHARED_SYMBOL = "55555555-5555-5555-5555-555555555555"
SINGLE_SYMBOL = "66666666-6666-6666-6666-666666666666"
ROOT_SYMBOL = "77777777-7777-7777-7777-777777777777"


def schematic( uuid: str, body: str ) -> str:
    return ( f'(kicad_sch (version {ROOT_INSTANCE_VERSION}) (generator "eeschema") (uuid "{uuid}") (paper "A4")\n'
             f'{body})\n' )


def symbol( uuid: str ) -> str:
    """A two-unit part as its sheet knows it: no reference, value or footprint of its own yet."""
    return f'''  (lib_symbols
    (symbol "Device:R" (property "Reference" "R" (id 0) (at 0 0 0)) (property "Value" "R" (id 1) (at 0 0 0))
      (symbol "R_1_1"
        (pin passive line (at 0 3.81 270) (length 1.27) (name "~") (number "1")))
      (symbol "R_2_1"
        (pin passive line (at 0 3.81 270) (length 1.27) (name "~") (number "2")))))
  (symbol (lib_id "Device:R") (at 50 50 0) (unit 1) (uuid "{uuid}")
    (property "Reference" "R?" (id 0) (at 50 48 0))
    (property "Value" "unset" (id 1) (at 50 52 0))
    (property "Footprint" "" (id 2) (at 50 54 0)))
'''


def sheet( uuid: str, name: str, file: str, at: int ) -> str:
    return f'''  (sheet (at {at} 20) (size 20 20) (uuid "{uuid}")
    (property "Sheet name" "{name}" (id 0) (at {at} 19 0))
    (property "Sheet file" "{file}" (id 1) (at {at} 41 0)))
'''


def instance( path: str, reference: str, unit: int, value: str, footprint: str ) -> str:
    return ( f'    (path "{path}" (reference "{reference}") (unit {unit}) (value "{value}")'
             f' (footprint "{footprint}"))\n' )


def make_project( folder: Path ) -> Path:
    """A root with a part of its own, a sheet used twice and a sheet used once."""
    ( folder / "sheets" ).mkdir( parents=True )
    ( folder / "top.kicad_pro" ).write_text( "{}\n", encoding="utf-8" )
    ( folder / "sheets" / "twice.kicad_sch" ).write_text(
            schematic( "88888888-8888-8888-8888-888888888888", symbol( SHARED_SYMBOL ) ), encoding="utf-8" )
    ( folder / "sheets" / "once.kicad_sch" ).write_text(
            schematic( "99999999-9999-9999-9999-999999999999", symbol( SINGLE_SYMBOL ) ), encoding="utf-8" )

    pages = "".join( f'    (path "/{path}" (page "{page}"))\n'
                     for path, page in ( ( "", "1" ), ( TWICE_UUIDS[0], "7" ), ( TWICE_UUIDS[1], "8" ),
                                         ( ONCE_UUID, "9" ) ) )
    instances = ( instance( f"/{ROOT_SYMBOL}", "R1", 2, "1k", "Lib:Root" )
                  + instance( f"/{TWICE_UUIDS[0]}/{SHARED_SYMBOL}", "R11", 1, "11k", "Lib:First" )
                  + instance( f"/{TWICE_UUIDS[1]}/{SHARED_SYMBOL}", "R22", 2, "11k", "Lib:First" )
                  + instance( f"/{ONCE_UUID}/{SINGLE_SYMBOL}", "R33", 2, "33k", "Lib:Once" ) )

    root = folder / "top.kicad_sch"
    root.write_text( schematic( "11111111-1111-1111-1111-111111111111",
                                symbol( ROOT_SYMBOL )
                                + sheet( TWICE_UUIDS[0], "first", "sheets/twice.kicad_sch", 20 )
                                + sheet( TWICE_UUIDS[1], "second", "sheets/twice.kicad_sch", 60 )
                                + sheet( ONCE_UUID, "once", "sheets/once.kicad_sch", 100 )
                                + f'  (sheet_instances\n{pages}  )\n  (symbol_instances\n{instances}  )\n' ),
                     encoding="utf-8" )
    return root


def references( text: str ) -> dict:
    """The instances of a sheet file in the current layout: {reference: unit}."""
    return { found[0]: int( found[1] )
             for found in re.findall( r'\(reference "([^"]+)"\)\s*\(unit (\d+)\)', text ) }


def field( text: str, name: str ) -> str:
    """A field of the placed symbol, which follows the library symbols in the file."""
    placed = text[text.index( "(lib_id" ):]
    return re.search( rf'\(property "{name}" "([^"]*)"', placed ).group( 1 )


@pytest.mark.parametrize( "target", ["10.0", "9.0"] )
def test_sch_downgrade_keeps_what_the_old_root_holds( kitest: KiTestFixture, tmp_path: Path, target: str ):
    root = make_project( tmp_path / "project" )
    output = tmp_path / "output"

    stdout, stderr, exitcode = utils.run_and_capture(
            [utils.kicad_cli(), "sch", "downgrade", "--target", target, "--force", "--output", str( output ),
             str( root )] )

    assert exitcode == 0, stdout + stderr
    texts = { name: ( output / name ).read_text( encoding="utf-8" )
              for name in ( "top.kicad_sch", "sheets/twice.kicad_sch", "sheets/once.kicad_sch" ) }

    assert references( texts["sheets/twice.kicad_sch"] ) == { "R11": 1, "R22": 2 }
    assert references( texts["sheets/once.kicad_sch"] ) == { "R33": 2 }
    assert references( texts["top.kicad_sch"] ) == { "R1": 2 }

    for name, value, footprint in ( ( "top.kicad_sch", "1k", "Lib:Root" ),
                                    ( "sheets/twice.kicad_sch", "11k", "Lib:First" ),
                                    ( "sheets/once.kicad_sch", "33k", "Lib:Once" ) ):
        assert field( texts[name], "Value" ) == value
        assert field( texts[name], "Footprint" ) == footprint

    assert set( re.findall( r'\(page "(\d+)"\)', texts["top.kicad_sch"] ) ) >= { "1", "7", "8", "9" }
