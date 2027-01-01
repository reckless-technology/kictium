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
Tests for the Altium Designer export: `sch export altium`, `pcb export altium` and `project export altium`.

The round trip is read back through Kictium's own importer (`import` of the written .PrjPcb): the schematic's netlist
and the board's pad-to-net connectivity must be the same as the original's. Nothing here has been opened in Altium
Designer itself.
"""

import json
import os
import re
import shutil
import sys
from pathlib import Path

import pytest
import utils
from conftest import KiTestFixture


DEMO_DIRECTORY = Path( __file__ ).resolve().parents[3] / "demos" / "pic_programmer"


@pytest.fixture( autouse=True )
def private_demo_project( kitest: KiTestFixture, monkeypatch ):
    """Export from a copy of the demo project that only this test uses: kicad-cli locks the project it exports, and
    the parallel workers of the other tests here would race on the lock file in the shared source directory."""
    monkeypatch.setattr( sys.modules[__name__], "DEMO_DIRECTORY",
                         kitest.copy_project_of( DEMO_DIRECTORY / "pic_programmer.kicad_pro" ).parent )


def read_sexpr( text: str ):
    """A small s-expression reader: lists of strings and lists"""
    tokens = re.findall( r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()"]+', text )
    position = 0

    def parse():
        nonlocal position
        token = tokens[position]
        position += 1

        if token == "(":
            items = []

            while tokens[position] != ")":
                items.append( parse() )

            position += 1
            return items

        return token[1:-1] if token.startswith( '"' ) else token

    return parse()


def board_connectivity( board: Path ):
    """The sets of pads (reference, number) that share a net, for the nets of two or more pads"""
    nets = {}

    for footprint in read_sexpr( board.read_text() ):
        if not isinstance( footprint, list ) or footprint[0] != "footprint":
            continue

        reference = None

        for item in footprint:
            if isinstance( item, list ) and item[0] == "property" and item[1] == "Reference":
                reference = item[2]

        for item in footprint:
            if not isinstance( item, list ) or item[0] != "pad":
                continue

            for part in item:
                if isinstance( part, list ) and part[0] == "net":
                    name = part[-1]

                    if name:
                        nets.setdefault( name, set() ).add( ( reference, item[1] ) )

    return { frozenset( pads ) for pads in nets.values() if len( pads ) > 1 }


def netlist_connectivity( netlist: Path ):
    """The sets of pins (reference, number) that share a net, for the nets of two or more pins"""
    nets = {}
    name = None

    for line in netlist.read_text().splitlines():
        found = re.search( r'<net code="\d+" name="([^"]*)"', line )

        if found:
            name = found.group( 1 )
            nets[name] = set()

        found = re.search( r'<node ref="([^"]*)" pin="([^"]*)"', line )

        if found and name is not None:
            nets[name].add( ( found.group( 1 ), found.group( 2 ) ) )

    return { frozenset( pins ) for pins in nets.values() if len( pins ) > 1 }


def export_netlist( kitest: KiTestFixture, schematic: Path, output: Path ):
    command = [ utils.kicad_cli(), "sch", "export", "netlist", "--format", "kicadxml", "-o", str( output ),
                str( schematic ) ]
    _, stderr, return_code = utils.run_and_capture( command )
    assert return_code == 0, stderr
    return netlist_connectivity( output )


CLI_DATA_DIRECTORY = Path( __file__ ).resolve().parents[2] / "data" / "cli"
COMPOUND_FILE_MAGIC = bytes.fromhex( "D0CF11E0A1B11AE1" )


def warning_lines( stderr: str ):
    return sorted( line for line in stderr.splitlines() if line.startswith( "Warning:" ) )


class TestAltiumExportHelp:
    def test_help( self, kitest: KiTestFixture ):
        for scope in ( "sch", "pcb", "project", "sym", "fp" ):
            stdout, _, return_code = utils.run_and_capture( [ utils.kicad_cli(), scope, "export", "altium", "--help" ] )
            assert return_code == 0
            assert "Altium" in stdout


class TestAltiumExportErrors:
    def test_missing_input_is_an_error( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/missing/" )
        _, _, return_code = utils.run_and_capture( [ utils.kicad_cli(), "project", "export", "altium", "-o",
                                                     str( output ), "/nonexistent/none.kicad_pro" ] )
        assert return_code != 0


class TestAltiumExportRoundTrip:
    def test_project_round_trip( self, kitest: KiTestFixture ):
        """Export pic_programmer, import the .PrjPcb again, and compare the netlist and the board's connectivity"""
        output = kitest.get_output_path( "cli/altium_export/project/" )
        exported = output / "altium"
        imported = output / "imported" / "round_trip.kicad_pro"

        stdout, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "project", "export", "altium", "-o", str( exported ),
                  str( DEMO_DIRECTORY / "pic_programmer.kicad_pro" ) ] )
        assert return_code == 0, stderr

        for name in ( "pic_programmer.PrjPcb", "pic_programmer.SchDoc", "pic_programmer.PcbDoc",
                      "pic_programmer.SchLib", "pic_programmer.PcbLib" ):
            assert ( exported / name ).stat().st_size > 0, name

        # The project lists the documents and the libraries
        project_text = ( exported / "pic_programmer.PrjPcb" ).read_text()

        for name in ( "SchDoc", "PcbDoc", "SchLib", "PcbLib" ):
            assert "DocumentPath=pic_programmer." + name in project_text


        imported.parent.mkdir( parents = True, exist_ok = True )
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "import", "-o", str( imported ), str( exported / "pic_programmer.PrjPcb" ) ] )
        assert return_code == 0, stderr

        original_netlist = export_netlist( kitest, DEMO_DIRECTORY / "pic_programmer.kicad_sch", output / "original.xml" )
        imported_netlist = export_netlist( kitest, imported.with_suffix( ".kicad_sch" ), output / "imported.xml" )
        assert original_netlist, "the original has no nets?"
        assert imported_netlist == original_netlist

        original_board = board_connectivity( DEMO_DIRECTORY / "pic_programmer.kicad_pcb" )
        imported_board = board_connectivity( imported.with_suffix( ".kicad_pcb" ) )
        assert original_board, "the original board has no nets?"
        assert imported_board == original_board

        # Nothing to change between the imported board and its schematic, "VPP/MCLR" among them (#1237)
        report = output / "parity.json"
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "pcb", "drc", "--schematic-parity", "--format", "json", "-o", str( report ),
                  str( imported.with_suffix( ".kicad_pcb" ) ) ] )
        assert return_code == 0, stderr
        parity = json.loads( report.read_text() )["schematic_parity"]
        assert [entry["description"] for entry in parity if entry["type"] == "net_conflict"] == []

    def test_halves_are_listed_once( self, kitest: KiTestFixture ):
        """The schematic and the board exports of one directory share one project; running one again changes nothing"""
        output = kitest.get_output_path( "cli/altium_export/halves/" )

        def run( scope, extension ):
            _, stderr, return_code = utils.run_and_capture(
                    [ utils.kicad_cli(), scope, "export", "altium", "-o", str( output ),
                      str( DEMO_DIRECTORY / ( "pic_programmer." + extension ) ) ] )
            assert return_code == 0, stderr

        run( "sch", "kicad_sch" )
        run( "pcb", "kicad_pcb" )
        first = ( output / "pic_programmer.PrjPcb" ).read_text()
        run( "pcb", "kicad_pcb" )
        run( "sch", "kicad_sch" )
        second = ( output / "pic_programmer.PrjPcb" ).read_text()

        for text in ( first, second ):
            assert text.count( "DocumentPath=pic_programmer.PcbDoc" ) == 1
            assert text.count( "DocumentPath=pic_programmer.SchDoc" ) == 1

        assert sorted( re.findall( r"DocumentPath=(.*)", first ) ) == sorted( re.findall( r"DocumentPath=(.*)", second ) )


class TestAltiumExportHarnesses:
    def test_bus_alias_is_expanded( self, kitest: KiTestFixture ):
        """A group bus that names a bus alias is written as a harness of the alias's members"""
        output = kitest.get_output_path( "cli/altium_export/alias/" )
        project = output / "alias.kicad_pro"
        project.write_text( '{ "meta": { "version": 3 }, '
                            '"schematic": { "bus_aliases": { "I2C": [ "SCL", "SDA" ] } } }' )

        # a bus with a port on it
        schematic = output / "alias.kicad_sch"
        schematic.write_text(
                '(kicad_sch (version 20250114) (generator "eeschema") '
                '(uuid "0f5c1f6e-1d0a-4f3e-9a59-2b9f5b1c7a10") (paper "A4") (lib_symbols)\n'
                '(bus (pts (xy 50.8 50.8) (xy 76.2 50.8)) (uuid "5d1c6a52-6f0e-4b0b-8f55-6a1c1b9f3a11"))\n'
                '(hierarchical_label "CAM{I2C}" (shape input) (at 50.8 50.8 180) '
                '(effects (font (size 1.27 1.27)) (justify right)) (uuid "9a2f2f43-3a53-4b7d-a0d8-5a3f3a0f6b12"))\n'
                ')\n' )

        exported = output / "altium"
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "project", "export", "altium", "-o", str( exported ), str( project ) ] )
        assert return_code == 0, stderr
        assert ( exported / "alias.Harness" ).read_text().splitlines() == [ "I2C=SCL,SDA" ]


def annotation_entries( path: Path ):
    """The entries of an .Annotation file, each a dictionary of its keys without their numbers"""
    entries = {}

    for line in path.read_text().splitlines():
        found = re.match( r"([A-Za-z]+)(\d+)=(.*)", line )

        if found:
            entries.setdefault( int( found.group( 2 ) ), {} )[found.group( 1 )] = found.group( 3 )

    return [ entries[number] for number in sorted( entries ) ]


def symbol_references( netlist: Path ):
    return sorted( re.findall( r'<comp ref="([^"]*)"', netlist.read_text() ) )


def component_ids( board: Path ) -> dict:
    """The SOURCEUNIQUEID each component of a PcbDoc has, by its designator"""
    return { designator.decode(): unique_id.decode() for designator, unique_id in re.findall(
            rb"\|SOURCEDESIGNATOR=([^|\0]+)\|SOURCEUNIQUEID=([^|\0]+)", board.read_bytes() ) }


class TestAltiumExportLinks:
    def test_copies_of_a_sheet_keep_their_designators_and_ids( self, kitest: KiTestFixture ):
        """A demo with a sheet used twice: the exported schematic and board name the same parts by the same ids, each
        copy has its own designators, and the import reads them back"""
        source = Path( __file__ ).resolve().parents[3] / "demos" / "complex_hierarchy" / "complex_hierarchy.kicad_pro"
        project = kitest.copy_project_of( source ).parent
        output = kitest.get_output_path( "cli/altium_export/links/" )
        exported = output / "altium"

        def export( directory ):
            _, stderr, return_code = utils.run_and_capture(
                    [ utils.kicad_cli(), "project", "export", "altium", "-o", str( directory ),
                      str( project / "complex_hierarchy.kicad_pro" ) ] )
            assert return_code == 0, stderr

        # 2020-09-13 12:26:40 UTC, the date the exported files are to carry
        os.utime( project / "complex_hierarchy.kicad_pcb", ( 1_600_000_000, 1_600_000_000 ) )
        export( exported )

        assert "DocumentPath=complex_hierarchy.Annotation" in ( exported / "complex_hierarchy.PrjPcb" ).read_text()
        entries = annotation_entries( exported / "complex_hierarchy.Annotation" )
        ids = { entry["PhysicalDesignator"]: entry["UniqueID"] for entry in entries }

        original_netlist = output / "original.xml"
        original = export_netlist( kitest, project / "complex_hierarchy.kicad_sch", original_netlist )
        assert { entry["ChannelName"] for entry in entries } == { "ampli_ht_vertical", "ampli_ht_horizontal" }
        assert { entry["DocumentName"] for entry in entries } == { "ampli_ht.SchDoc" }
        assert set( ids ) <= set( symbol_references( original_netlist ) )

        for unique_id in ids.values():
            assert re.fullmatch( r"\\[A-Z]{8}\\[A-Z]{8}", unique_id ), unique_id

        # the board names each part by the ids of the sheet symbols down to it and its own
        board = ( exported / "complex_hierarchy.PcbDoc" ).read_bytes()
        assert b"|DATE=13/9/2020|TIME=12:26:40|" in board
        components = component_ids( exported / "complex_hierarchy.PcbDoc" )
        assert set( components ) == set( symbol_references( original_netlist ) )

        # and says of each what the schematic does, with three groups of parameters for each
        for key in ( b"|SOURCECOMPONENTLIBRARY=", b"|SOURCELIBREFERENCE=" ):
            assert board.count( key ) == len( components ), key

        assert board.count( b"|ID=Component#" ) == 3 * len( components )

        for designator, unique_id in ids.items():
            if designator in components:
                assert components[designator] == unique_id, designator

        imported = output / "imported" / "round_trip.kicad_pro"
        imported.parent.mkdir( parents = True, exist_ok = True )
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "import", "-o", str( imported ), str( exported / "complex_hierarchy.PrjPcb" ) ] )
        assert return_code == 0, stderr

        imported_netlist = output / "imported.xml"
        assert export_netlist( kitest, imported.with_suffix( ".kicad_sch" ), imported_netlist ) == original
        assert symbol_references( imported_netlist ) == symbol_references( original_netlist )

        # what was imported is exported with the same ids again
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "project", "export", "altium", "-o", str( output / "back" ), str( imported ) ] )
        assert return_code == 0, stderr
        assert component_ids( output / "back" / "round_trip.PcbDoc" ) == components

        # and the same design gives the same bytes
        again = output / "again"
        export( again )

        for written in sorted( exported.iterdir() ):
            assert ( again / written.name ).read_bytes() == written.read_bytes(), written.name


    def test_sheet_entries_drawn_for_altium_give_the_same_bytes_again( self, kitest: KiTestFixture ):
        """Global labels across sheets get entries and ports of the export's own, as repeatable as the rest"""
        project = Path( kitest.get_data_file_path( "sch/altium_global_links/global_links.kicad_sch" ) )
        output = kitest.get_output_path( "cli/altium_export_links_twice/" )

        def export( directory ):
            _, stderr, return_code = utils.run_and_capture(
                    [ utils.kicad_cli(), "sch", "export", "altium", "-o", str( directory ), str( project ) ] )
            assert return_code == 0, stderr

        export( output / "first" )
        export( output / "again" )
        written = sorted( ( output / "first" ).iterdir() )

        # an entry the design has not: its sheet symbols have none
        assert b"|RECORD=16|" in ( output / "first" / "global_links.SchDoc" ).read_bytes()

        for file in written:
            assert ( output / "again" / file.name ).read_bytes() == file.read_bytes(), file.name


class TestAltiumExportParts:
    def test_parameters_reach_the_board_and_parts_naming_no_footprint_are_counted( self, kitest: KiTestFixture ):
        """The board's component has the symbol's own fields, and as Altium takes a component with no footprint for
        none of the board's, the export says how many there are"""
        source = Path( __file__ ).resolve().parents[3] / "demos" / "ecc83" / "ecc83-pp.kicad_pro"
        project = kitest.copy_project_of( source ).parent
        schematic = project / "ecc83-pp.kicad_sch"

        # blank the footprint of three symbols placed on the sheet, not of the library's
        library, placed = schematic.read_text().split( "\n\t(symbol\n", 1 )
        placed, count = re.subn( r'(\(property "Footprint" )"[^"]+"', r'\1""', placed, count=3 )
        assert count == 3
        placed = placed.replace( '(property "Footprint" ',
                                 '(property "Note" "checked" (at 0 0 0))\n\t\t(property "Footprint" ', 1 )
        schematic.write_text( library + "\n\t(symbol\n" + placed )

        output = kitest.get_output_path( "cli/altium_export/parts/" )
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "project", "export", "altium", "-o", str( output ),
                  str( project / "ecc83-pp.kicad_pro" ) ] )
        assert return_code == 0, stderr
        assert any( line.startswith( "Warning: 3 not kept: SchDoc: parts that name no footprint" )
                    for line in warning_lines( stderr ) ), stderr
        assert b"|NAME=Note|VALUE=checked|ISIMPORTED=TRUE" in ( output / "ecc83-pp.PcbDoc" ).read_bytes()


class TestAltiumExportFailures:
    """A library that cannot be written is reported and fails the export, as it does for a single document"""

    def test_project_reports_a_failed_library( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/failed_pcblib/" )
        shutil.rmtree( output, ignore_errors = True )
        single = output / "single"
        project = output / "project"

        # The reference: the losses the board export alone reports
        _, single_stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "pcb", "export", "altium", "-o", str( single ),
                  str( DEMO_DIRECTORY / "pic_programmer.kicad_pcb" ) ] )
        assert return_code == 0, single_stderr
        losses = [ line for line in warning_lines( single_stderr ) if "PcbDoc" in line ]
        assert losses, "the board has no losses to compare with?"

        # A directory where the .PcbLib belongs: that write cannot succeed
        project.mkdir( parents = True, exist_ok = True )
        ( project / "pic_programmer.PcbLib" ).mkdir()

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "project", "export", "altium", "-o", str( project ),
                  str( DEMO_DIRECTORY / "pic_programmer.kicad_pro" ) ] )

        assert return_code != 0
        assert "PcbLib" in stderr

        for line in losses:
            assert line in stderr

        # The rest is written
        for name in ( "pic_programmer.PrjPcb", "pic_programmer.SchDoc", "pic_programmer.PcbDoc",
                      "pic_programmer.SchLib" ):
            assert ( project / name ).stat().st_size > 0, name

    def test_pcb_export_fails_on_a_failed_library( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/failed_pcb_alone/" )
        shutil.rmtree( output, ignore_errors = True )
        output.mkdir( parents = True, exist_ok = True )
        ( output / "pic_programmer.PcbLib" ).mkdir()

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "pcb", "export", "altium", "-o", str( output ),
                  str( DEMO_DIRECTORY / "pic_programmer.kicad_pcb" ) ] )
        assert return_code != 0
        assert "PcbLib" in stderr

    def test_sch_export_fails_on_a_failed_library( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/failed_schlib/" )
        shutil.rmtree( output, ignore_errors = True )
        output.mkdir( parents = True, exist_ok = True )
        ( output / "pic_programmer.SchLib" ).mkdir()

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "sch", "export", "altium", "-o", str( output ),
                  str( DEMO_DIRECTORY / "pic_programmer.kicad_sch" ) ] )
        assert return_code != 0
        assert "SchLib" in stderr
        assert ( output / "pic_programmer.SchDoc" ).stat().st_size > 0


class TestAltiumExportTopLevelSheets:
    def test_every_top_level_sheet_is_exported( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/top_level/" )
        shutil.rmtree( output, ignore_errors = True )

        # A private copy: kicad-cli writes the project's local settings beside it (#914, #922)
        schematic = kitest.get_data_file_path( "sch/issue25198/SVG-Test.kicad_sch" )

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "sch", "export", "altium", "-o", str( output ), str( schematic ) ] )
        assert return_code == 0, stderr

        for name in ( "Toplevel1", "Toplevel2", "Toplevel3" ):
            assert ( output / ( name + ".SchDoc" ) ).stat().st_size > 0, name

        project_text = ( output / "SVG-Test.PrjPcb" ).read_text()

        for name in ( "Toplevel1", "Toplevel2", "Toplevel3" ):
            assert project_text.count( "DocumentPath=" + name + ".SchDoc" ) == 1, name

        # No project file of another top-level sheet is left beside it
        assert sorted( path.name for path in output.glob( "*.PrjPcb" ) ) == [ "SVG-Test.PrjPcb" ]


class TestAltiumLibraryExport:
    def test_symbol_library( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/sym/" ) / "amplifier.SchLib"
        library = CLI_DATA_DIRECTORY / "sym_lib_test" / "Amplifier_Video.v9.kicad_sym"

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "sym", "export", "altium", "-o", str( output ), str( library ) ] )
        assert return_code == 0, stderr
        assert output.read_bytes()[:8] == COMPOUND_FILE_MAGIC

        # The library's first symbol is named in the written file
        first_symbol = re.search( r'^\s*\(symbol "([^"]+)"', library.read_text(), re.MULTILINE ).group( 1 )
        assert first_symbol.encode() in output.read_bytes()

    def test_footprint_library( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/fp/" ) / "audio.PcbLib"
        library = CLI_DATA_DIRECTORY / "fp_lib_test" / "Audio_Module.v9.pretty"

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "fp", "export", "altium", "-o", str( output ), str( library ) ] )
        assert return_code == 0, stderr
        assert output.read_bytes()[:8] == COMPOUND_FILE_MAGIC

    def test_output_name_without_an_extension_gets_the_library_extension( self, kitest: KiTestFixture ):
        """`-o name` writes `name.PcbLib` or `name.SchLib`, and an extension the user gave is kept"""
        output = kitest.get_output_path( "cli/altium_export/extension/" )
        shutil.rmtree( output, ignore_errors = True )
        output.mkdir( parents = True )

        symbols = CLI_DATA_DIRECTORY / "sym_lib_test" / "Amplifier_Video.v9.kicad_sym"
        footprints = CLI_DATA_DIRECTORY / "fp_lib_test" / "Audio_Module.v9.pretty"

        for scope, library, default_extension in ( ( "sym", symbols, ".SchLib" ), ( "fp", footprints, ".PcbLib" ) ):
            for given, expected in ( ( "bare", "bare" + default_extension ),
                                     ( "kept.lib", "kept.lib" ),
                                     ( "given" + default_extension, "given" + default_extension ) ):
                _, stderr, return_code = utils.run_and_capture(
                        [ utils.kicad_cli(), scope, "export", "altium", "-o", str( output / scope / given ),
                          str( library ) ] )
                assert return_code == 0, stderr

        for scope, default_extension in ( ( "sym", ".SchLib" ), ( "fp", ".PcbLib" ) ):
            written = sorted( path.name for path in ( output / scope ).iterdir() )
            assert written == sorted( [ "bare" + default_extension, "kept.lib", "given" + default_extension ] ), \
                    ( output / scope ).as_posix()

            for name in written:
                assert ( output / scope / name ).read_bytes()[:8] == COMPOUND_FILE_MAGIC, \
                        ( output / scope / name ).as_posix()

    def test_missing_library_is_an_error( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/missing_lib/" )

        for scope, name in ( ( "sym", "none.kicad_sym" ), ( "fp", "none.pretty" ) ):
            _, _, return_code = utils.run_and_capture(
                    [ utils.kicad_cli(), scope, "export", "altium", "-o", str( output / "x" ),
                      str( output / name ) ] )
            assert return_code != 0

    def test_failed_library_write_is_an_error( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/failed_lib/" )
        shutil.rmtree( output, ignore_errors = True )
        ( output / "blocked.SchLib" ).mkdir( parents = True, exist_ok = True )
        ( output / "blocked.PcbLib" ).mkdir( parents = True, exist_ok = True )

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "sym", "export", "altium", "-o", str( output / "blocked.SchLib" ),
                  str( CLI_DATA_DIRECTORY / "sym_lib_test" / "Amplifier_Video.v9.kicad_sym" ) ] )
        assert return_code != 0, stderr

        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "fp", "export", "altium", "-o", str( output / "blocked.PcbLib" ),
                  str( CLI_DATA_DIRECTORY / "fp_lib_test" / "Audio_Module.v9.pretty" ) ] )
        assert return_code != 0, stderr
