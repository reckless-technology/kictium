#
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright (C) 2023 Roberto Fernandez Bautista <roberto.fer.bau@gmail.com>
# Copyright (C) 2023 KiCad Developers
#
#  This program is free software; you can redistribute it and/or modify
#  it under the terms of the GNU General Public License as published by
#  the Free Software Foundation; either version 2 of the License, or
#  (at your option) any later version.
#
#  This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#  You should have received a copy of the GNU General Public License
#  along with this program.  If not, see <https://www.gnu.org/licenses/>.
#

import pytest
import utils
import os
from pathlib import Path

@pytest.mark.parametrize("image1,image2,expected",
                          [
                            ("3px_base.png", "3px_mid_blk.png",         False),
                            ("3px_base.png", "3px_mid_1px_lines.png",   True), # Allow 1 px margin of error
                            ("3px_base.png", "3px_mid_transparent.png", False),
                            ("3px_base.png", "3px_offBy1_blk.png",      False),
                            ("3px_base.png", "3px_offBy1_wht.png",      False),
                            ("square_base.png", "square_blk.png",              False),
                            ("square_base.png", "square_transparent.png",      False),
                            ("square_base.png", "square_1px_bigger.png",       True), # Allow 1 px margin of error
                            ("irregular_base.png", "irregular_1px_eroded.png", True), # Allow 1 px margin of error
                            ("irregular_base.png", "irregular_2px_eroded.png", False), # 2 px error is too much
                          ]
                        )
def test_images_are_equal(image1: str, image2: str, expected: bool):
    resources_path = os.path.dirname( __file__ )
    resources_path = os.path.join( resources_path, "resources" )
    image1 = os.path.join( resources_path, image1 )
    image2 = os.path.join( resources_path, image2 )
    assert utils.images_are_equal( image2, image1 ) == expected
    assert utils.images_are_equal( image1, image2 ) == expected


def test_project_files_come_from_a_private_copy( kitest, tmp_path ):
    """kicad-cli locks the project of a file it exports, so parallel workers must not share a source project."""
    schematic = kitest.get_data_file_path( "cli/basic_test/basic_test.kicad_sch" )
    board = kitest.get_data_file_path( "cli/basic_test/basic_test.kicad_pcb" )
    shared = Path( __file__ ).resolve().parents[2] / "data" / "cli" / "basic_test" / "basic_test.kicad_sch"

    assert tmp_path in schematic.parents
    assert schematic.parent == board.parent
    assert ( schematic.parent / "basic_test.kicad_pro" ).is_file()
    assert schematic != shared

    # A flat directory shared by many projects is copied by name, not whole
    flat = kitest.get_data_file_path( "pcb/issue5830.kicad_pcb" )
    assert tmp_path in flat.parents
    # Exactly the files named like it, whatever a local tree holds beside the tracked ones (a .kicad_prl an editor
    # wrote, say), and none of the other projects' files
    source = Path( __file__ ).resolve().parents[2] / "data" / "pcb"
    assert sorted( path.name for path in flat.parent.iterdir() ) == sorted(
            path.name for path in source.glob( "issue5830.*" ) if path.is_file() )
    assert "issue5830.kicad_pro" in { path.name for path in flat.parent.iterdir() }

    # A file with no project of its own is used where it is
    assert tmp_path not in kitest.get_data_file_path( "cli/basic_test/basic_test.netlist.pads" ).parents


def test_project_copy_leaves_out_a_lock( kitest, tmp_path ):
    """Another test holding the source project open leaves its lock there; the copy must not take it (#857)."""
    source = tmp_path / "locked-source" / "locked"
    source.mkdir( parents=True )

    for name in ( "locked.kicad_pro", "locked.kicad_sch", "~locked.kicad_pro.lck" ):
        ( source / name ).write_text( "" )

    copy = kitest.copy_project_of( source / "locked.kicad_sch" )

    assert copy.parent != source
    assert sorted( path.name for path in copy.parent.iterdir() ) == [ "locked.kicad_pro", "locked.kicad_sch" ]


def test_a_bare_board_comes_from_a_private_copy( kitest, tmp_path ):
    """kicad-cli opens a board with no project file as a new project and writes its local settings beside it as it
    exits (#922), so a test must not hand it the one in qa/data (#914)."""
    source = Path( __file__ ).resolve().parents[2] / "data" / "cli" / "artwork_generation_regressions"

    for name in ( "ZoneFill-4.0.7.kicad_pcb", "ZoneFill-Legacy.brd" ):
        board = kitest.get_data_file_path( "cli/artwork_generation_regressions/" + name )

        assert tmp_path in board.parents, name
        assert board.is_file(), name
        # Copied by name, as in a directory shared by many projects: the gerbers beside it are not its own
        stem = Path( name ).stem
        assert sorted( path.name for path in board.parent.iterdir() if path.name.startswith( stem + "." ) ) == sorted(
                path.name for path in source.glob( stem + ".*" ) if path.is_file() ), name
        assert not any( path.suffix == ".gbr" for path in board.parent.iterdir() ), name


def test_a_bare_board_and_the_project_owning_its_directory_are_copied_apart( kitest, tmp_path ):
    """A bare board's copy is by name; the copy of a project that owns the directory is the whole directory."""
    source = tmp_path / "mixed-source" / "mixed"
    source.mkdir( parents=True )

    for name in ( "owner.kicad_pro", "owner.kicad_sch", "bare.kicad_pcb", "notes.txt" ):
        ( source / name ).write_text( "" )

    bare = kitest.copy_project_of( source / "bare.kicad_pcb" )
    owner = kitest.copy_project_of( source / "owner.kicad_sch" )

    assert sorted( path.name for path in bare.parent.iterdir() ) == [ "bare.kicad_pcb" ]
    assert bare.parent != owner.parent
    assert sorted( path.name for path in owner.parent.iterdir() ) == sorted( path.name for path in source.iterdir() )
