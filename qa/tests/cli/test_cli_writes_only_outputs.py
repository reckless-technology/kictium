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
kicad-cli writes only the outputs it is asked for (#922). Each case copies a small project, or one file of it, into a
folder of its own, runs one command with its outputs in another, and compares every file under the two folders before
and after, dot-folders included: nothing new beside the outputs, and nothing that was there changed. A .kicad_prl that
was there before (the GUI's view state) must be left byte-identical, and none may appear where there was none.

kicad-cli saved every loaded project's local settings at exit, before it unloaded its projects unsaved; it now unloads
them first. The user locations (configuration, cache, documents) are already the conftest's scratch folders, so these
cases check the project's folder and the output folder only.
"""

import hashlib
import shutil
from pathlib import Path

import pytest

import utils
from conftest import KiTestFixture

PROJECT = "sch/issue23403"
NAME = "issue23403"
SHEETS = ( "issue23403.kicad_sch", "shared1.kicad_sch", "top_level_sheet_1.kicad_sch" )

# A project's local settings as the GUI leaves them: any valid file, which a run must leave as it is
LOCAL_SETTINGS = ( b'{\n  "board": {\n    "active_layer": 0\n  },\n'
                   b'  "meta": {\n    "filename": "issue23403.kicad_prl",\n    "version": 5\n  }\n}\n' )


def files_under( aRoot: Path ) -> dict:
    """Every file under aRoot, hidden ones included, by its path relative to aRoot with forward slashes on every
    platform (so "out/" matches on Windows too): its content's digest"""
    return { path.relative_to( aRoot ).as_posix(): hashlib.sha256( path.read_bytes() ).hexdigest()
             for path in sorted( aRoot.rglob( "*" ) ) if path.is_file() }


def make_project( kitest: KiTestFixture, aFolder: Path, aFiles, aWithLocalSettings: bool ) -> Path:
    """Copy aFiles of the project into aFolder, with a .kicad_prl if asked; nothing is read from qa/data again"""
    source = Path( kitest.get_data_file_path( PROJECT ) )
    aFolder.mkdir( parents=True )

    for name in aFiles:
        shutil.copy2( source / name, aFolder / name )

    if aWithLocalSettings:
        ( aFolder / f"{NAME}.kicad_prl" ).write_bytes( LOCAL_SETTINGS )

    return aFolder


def check_only_outputs( kitest: KiTestFixture, tmp_path: Path, aFiles, aWithLocalSettings: bool, aCommand ):
    """Run aCommand( project folder, output folder ) and check that it wrote its outputs and nothing else"""
    project = make_project( kitest, tmp_path / "project", aFiles, aWithLocalSettings )
    outputs = tmp_path / "out"
    outputs.mkdir()

    before = files_under( tmp_path )
    _, stderr, return_code = utils.run_and_capture( aCommand( project, outputs ) )
    after = files_under( tmp_path )

    assert return_code == 0, stderr

    new = sorted( set( after ) - set( before ) )
    changed = sorted( name for name in before if after.get( name ) != before[name] )

    assert [ name for name in new if not name.startswith( "out/" ) ] == [], "written beside the outputs"
    assert changed == [], "changed by the run"
    assert [ name for name in new if name.startswith( "out/" ) ], "no output was written"

    if not aWithLocalSettings:
        assert not ( project / f"{NAME}.kicad_prl" ).exists()


BOARD = ( f"{NAME}.kicad_pcb", )
BOARD_PROJECT = ( f"{NAME}.kicad_pro", f"{NAME}.kicad_pcb" )
SCHEMATIC = SHEETS
SCHEMATIC_PROJECT = ( f"{NAME}.kicad_pro", ) + SHEETS


def pcb_export_svg( aProject: Path, aOutputs: Path ):
    return [ utils.kicad_cli(), "pcb", "export", "svg", "--layers", "F.Cu", "-o", str( aOutputs / "board.svg" ),
             str( aProject / f"{NAME}.kicad_pcb" ) ]


def sch_export_svg( aProject: Path, aOutputs: Path ):
    return [ utils.kicad_cli(), "sch", "export", "svg", "-o", str( aOutputs ), str( aProject / f"{NAME}.kicad_sch" ) ]


def pcb_export_altium( aProject: Path, aOutputs: Path ):
    return [ utils.kicad_cli(), "pcb", "export", "altium", "-o", str( aOutputs ),
             str( aProject / f"{NAME}.kicad_pcb" ) ]


def sch_erc( aProject: Path, aOutputs: Path ):
    return [ utils.kicad_cli(), "sch", "erc", "-o", str( aOutputs / "erc.rpt" ), str( aProject / f"{NAME}.kicad_sch" ) ]


@pytest.mark.parametrize( "aFiles,aWithLocalSettings,aCommand", [
    pytest.param( BOARD, False, pcb_export_svg, id="bare board, pcb export svg" ),
    pytest.param( BOARD_PROJECT, True, pcb_export_svg, id="board in its project with a .kicad_prl, pcb export svg" ),
    pytest.param( SCHEMATIC, False, sch_export_svg, id="bare schematic, sch export svg" ),
    pytest.param( SCHEMATIC_PROJECT, True, sch_export_svg, id="schematic in its project with a .kicad_prl, svg" ),
    pytest.param( BOARD_PROJECT, True, pcb_export_altium, id="board in its project with a .kicad_prl, altium" ),
    pytest.param( SCHEMATIC_PROJECT, True, sch_erc, id="schematic in its project with a .kicad_prl, sch erc" ),
] )
def test_a_command_writes_only_its_outputs( kitest: KiTestFixture, tmp_path: Path, aFiles, aWithLocalSettings,
                                            aCommand ):
    check_only_outputs( kitest, tmp_path, aFiles, aWithLocalSettings, aCommand )
