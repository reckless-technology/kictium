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

"""`sch upgrade` saves every sheet of the hierarchy, as the editor's Save does (#1316)."""

import json
import os
import re
import stat
from pathlib import Path

import pytest

import utils
from conftest import KiTestFixture

# Older than the format this program writes, and new enough to hold instance data in the sheets themselves
OLD_VERSION = "20250114"

# The last format which keeps the references of every sheet in the root file
ROOT_INSTANCE_VERSION = "20220101"

ROOT_UUID = "11111111-1111-1111-1111-111111111111"
FIRST_UUID = "22222222-2222-2222-2222-222222222222"
SECOND_UUID = "33333333-3333-3333-3333-333333333333"
DEEP_UUID = "44444444-4444-4444-4444-444444444444"
SYMBOL_UUID = "55555555-5555-5555-5555-555555555555"


def sheet( uuid: str, name: str, file: str, at: int ) -> str:
    return f'''  (sheet (at {at} 20) (size 20 20) (uuid "{uuid}")
    (property "Sheetname" "{name}" (at {at} 19 0))
    (property "Sheetfile" "{file}" (at {at} 41 0)))
'''


def schematic( version: str, uuid: str, body: str ) -> str:
    return f'(kicad_sch (version {version}) (generator "eeschema") (uuid "{uuid}") (paper "A4")\n{body})\n'


def symbol( instances: str ) -> str:
    return f'''  (lib_symbols
    (symbol "Device:R" (property "Reference" "R" (id 0) (at 0 0 0)) (property "Value" "R" (id 1) (at 0 0 0))
      (symbol "R_1_1"
        (pin passive line (at 0 3.81 270) (length 1.27) (name "~") (number "1")))))
  (symbol (lib_id "Device:R") (at 50 50 0) (unit 1) (uuid "{SYMBOL_UUID}")
    (property "Reference" "R?" (id 0) (at 50 48 0))
    (property "Value" "R" (id 1) (at 50 52 0))
{instances}  )
'''


def instances() -> str:
    paths = "".join( f'''      (path "/{ROOT_UUID}/{uuid}" (reference "{reference}") (unit 1))\n'''
                     for uuid, reference in ( ( FIRST_UUID, "R11" ), ( SECOND_UUID, "R22" ) ) )
    return f'    (instances (project "top"\n{paths}    ))\n'


def make_project( folder: Path, root_version: str = OLD_VERSION, child_version: str = OLD_VERSION ) -> dict:
    """A root using one sheet file twice, that file using another in a folder of its own."""
    files = { "root": folder / "top.kicad_sch", "child": folder / "sheets" / "child.kicad_sch",
              "deep": folder / "sheets" / "deeper" / "deep.kicad_sch" }
    files["deep"].parent.mkdir( parents=True )
    ( folder / "top.kicad_pro" ).write_text( "{}\n", encoding="utf-8" )

    root_body = ( sheet( FIRST_UUID, "first", "sheets/child.kicad_sch", 20 )
                  + sheet( SECOND_UUID, "second", "sheets/child.kicad_sch", 60 ) )
    child_body = symbol( instances() ) + sheet( DEEP_UUID, "deep", "deeper/deep.kicad_sch", 80 )

    files["root"].write_text( schematic( root_version, ROOT_UUID, root_body ), encoding="utf-8" )
    files["child"].write_text( schematic( child_version, "66666666-6666-6666-6666-666666666666", child_body ),
                               encoding="utf-8" )
    files["deep"].write_text( schematic( child_version, "77777777-7777-7777-7777-777777777777", "" ),
                              encoding="utf-8" )
    return files


def upgrade( path: Path, *arguments: str ):
    return utils.run_and_capture( [utils.kicad_cli(), "sch", "upgrade", *arguments, str( path )] )


def version_of( path: Path ) -> str:
    return re.search( r"\(version (\d+)\)", path.read_text( encoding="utf-8" ) ).group( 1 )


def contents( files: dict ) -> dict:
    return { name: path.read_bytes() if path.exists() else None for name, path in files.items() }


def current_version( folder: Path ) -> str:
    path = folder / "blank.kicad_sch"
    path.write_text( schematic( OLD_VERSION, ROOT_UUID, "" ), encoding="utf-8" )
    assert upgrade( path )[2] == 0
    assert version_of( path ) != OLD_VERSION
    return version_of( path )


@pytest.mark.parametrize( "arguments", [ [], ["--force"] ] )
def test_sch_upgrade_saves_every_sheet( kitest: KiTestFixture, tmp_path: Path, arguments: list ):
    files = make_project( tmp_path / "project" )
    current = current_version( tmp_path )
    project = ( tmp_path / "project" / "top.kicad_pro" ).read_bytes()

    stdout, stderr, exitcode = upgrade( files["root"], *arguments )

    assert exitcode == 0, stdout + stderr
    assert { name: version_of( path ) for name, path in files.items() } == dict.fromkeys( files, current )

    # Nothing moved into the project file, so it is not rewritten
    assert ( tmp_path / "project" / "top.kicad_pro" ).read_bytes() == project

    # Both uses of the sheet file keep their references
    child = files["child"].read_text( encoding="utf-8" )
    assert '"R11"' in child and '"R22"' in child


def test_sch_upgrade_old_sub_sheet_is_a_reason_to_save( kitest: KiTestFixture, tmp_path: Path ):
    current = current_version( tmp_path )
    files = make_project( tmp_path / "project", root_version=current )

    stdout, stderr, exitcode = upgrade( files["root"] )

    assert exitcode == 0, stdout + stderr
    assert { name: version_of( path ) for name, path in files.items() } == dict.fromkeys( files, current )


def test_sch_upgrade_leaves_a_current_hierarchy_alone( kitest: KiTestFixture, tmp_path: Path ):
    files = make_project( tmp_path / "project" )
    assert upgrade( files["root"] )[2] == 0
    before = contents( files )
    times = [path.stat().st_mtime_ns for path in files.values()]

    stdout, stderr, exitcode = upgrade( files["root"] )

    assert exitcode == 0
    assert "not updated" in stdout + stderr
    assert contents( files ) == before
    assert [path.stat().st_mtime_ns for path in files.values()] == times


@pytest.mark.parametrize( "broken", ["missing", "unreadable"] )
def test_sch_upgrade_saves_nothing_if_a_sheet_does_not_load( kitest: KiTestFixture, tmp_path: Path, broken: str ):
    files = make_project( tmp_path / "project" )

    if broken == "missing":
        files["deep"].unlink()
    else:
        files["deep"].write_text( "(kicad_sch (version 20250114) (", encoding="utf-8" )

    before = contents( files )

    stdout, stderr, exitcode = upgrade( files["root"] )

    assert exitcode != 0
    assert "deep.kicad_sch" in stdout + stderr
    assert contents( files ) == before


@pytest.mark.skipif( hasattr( os, "geteuid" ) and os.geteuid() == 0, reason="root may write a read-only file" )
def test_sch_upgrade_saves_nothing_if_a_sheet_is_read_only( kitest: KiTestFixture, tmp_path: Path ):
    files = make_project( tmp_path / "project" )
    before = contents( files )
    files["deep"].chmod( stat.S_IREAD )

    try:
        stdout, stderr, exitcode = upgrade( files["root"] )
    finally:
        files["deep"].chmod( stat.S_IREAD | stat.S_IWRITE )

    assert exitcode != 0
    assert "deep.kicad_sch" in stdout + stderr
    assert contents( files ) == before


def test_sch_upgrade_of_a_sub_sheet_saves_it_and_those_below( kitest: KiTestFixture, tmp_path: Path ):
    files = make_project( tmp_path / "project" )
    current = current_version( tmp_path )
    root = files["root"].read_bytes()

    stdout, stderr, exitcode = upgrade( files["child"] )

    assert exitcode == 0, stdout + stderr
    assert files["root"].read_bytes() == root
    assert version_of( files["child"] ) == current
    assert version_of( files["deep"] ) == current

    # The references the project above it gave it are still there
    child = files["child"].read_text( encoding="utf-8" )
    assert '"R11"' in child and '"R22"' in child


def test_sch_upgrade_keeps_references_the_root_holds( kitest: KiTestFixture, tmp_path: Path ):
    """Before 20221002 the references of a sheet used twice are in the root file, not in the sheet."""
    files = make_project( tmp_path / "project", ROOT_INSTANCE_VERSION, ROOT_INSTANCE_VERSION )
    files["child"].write_text( schematic( ROOT_INSTANCE_VERSION, "66666666-6666-6666-6666-666666666666",
                                          symbol( "" ) + sheet( DEEP_UUID, "deep", "deeper/deep.kicad_sch", 80 ) ),
                               encoding="utf-8" )
    symbol_instances = "".join(
            f'    (path "/{uuid}/{SYMBOL_UUID}" (reference "{reference}") (unit 1) (value "R") (footprint ""))\n'
            for uuid, reference in ( ( FIRST_UUID, "R11" ), ( SECOND_UUID, "R22" ) ) )
    text = files["root"].read_text( encoding="utf-8" ).rstrip()[:-1]
    files["root"].write_text( f'{text}  (symbol_instances\n{symbol_instances}  ))\n', encoding="utf-8" )

    stdout, stderr, exitcode = upgrade( files["root"] )

    assert exitcode == 0, stdout + stderr
    child = files["child"].read_text( encoding="utf-8" )
    assert '"R11"' in child and '"R22"' in child


def make_flat_project( folder: Path ) -> dict:
    """Two top-level sheets, which only the project file knows of."""
    folder.mkdir()
    files = { name: folder / f"{name}.kicad_sch" for name in ( "top", "other" ) }
    entries = []

    for uuid, ( name, path ) in zip( ( ROOT_UUID, FIRST_UUID ), files.items() ):
        path.write_text( schematic( OLD_VERSION, uuid, "" ), encoding="utf-8" )
        entries.append( { "uuid": uuid, "name": name, "filename": path.name } )

    ( folder / "top.kicad_pro" ).write_text( json.dumps( { "schematic": { "top_level_sheets": entries } } ),
                                             encoding="utf-8" )
    return files


def test_sch_upgrade_saves_every_top_level_sheet( kitest: KiTestFixture, tmp_path: Path ):
    files = make_flat_project( tmp_path / "project" )
    current = current_version( tmp_path )

    stdout, stderr, exitcode = upgrade( files["top"] )

    assert exitcode == 0, stdout + stderr
    assert { name: version_of( path ) for name, path in files.items() } == dict.fromkeys( files, current )


def test_sch_upgrade_saves_nothing_if_a_top_level_sheet_is_missing( kitest: KiTestFixture, tmp_path: Path ):
    files = make_flat_project( tmp_path / "project" )
    files["other"].unlink()
    before = contents( files )

    stdout, stderr, exitcode = upgrade( files["top"] )

    assert exitcode != 0
    assert "other.kicad_sch" in stdout + stderr
    assert contents( files ) == before


def add_bus_alias( path: Path, name: str, member: str ):
    text = path.read_text( encoding="utf-8" ).rstrip()[:-1]
    path.write_text( f'{text}  (bus_alias "{name}" (members "{member}"))\n)\n', encoding="utf-8" )


def test_sch_upgrade_moves_bus_aliases_to_the_project( kitest: KiTestFixture, tmp_path: Path ):
    """The current format has no place in a sheet for a bus alias: saving the sheets alone would lose them."""
    files = make_project( tmp_path / "project" )
    add_bus_alias( files["root"], "above", "A" )
    add_bus_alias( files["deep"], "below", "B" )
    project = tmp_path / "project" / "top.kicad_pro"

    stdout, stderr, exitcode = upgrade( files["root"] )

    assert exitcode == 0, stdout + stderr
    assert json.loads( project.read_text( encoding="utf-8" ) )["schematic"]["bus_aliases"] == { "above": ["A"],
                                                                                              "below": ["B"] }


@pytest.mark.parametrize( "target", ["child", "root"] )
def test_sch_upgrade_keeps_bus_aliases_without_a_project( kitest: KiTestFixture, tmp_path: Path, target: str ):
    files = make_project( tmp_path / "project" )
    add_bus_alias( files["deep"], "below", "B" )
    ( tmp_path / "project" / "top.kicad_pro" ).unlink()
    before = contents( files )

    stdout, stderr, exitcode = upgrade( files[target] )

    assert exitcode != 0
    assert "bus aliases" in stdout + stderr
    assert contents( files ) == before
