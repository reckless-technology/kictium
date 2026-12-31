/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <reporter.h>
#include <sch_io/ltspice/sch_io_ltspice.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <schematic.h>
#include <settings/settings_manager.h>

#include <wx/utils.h>

#include <fstream>


BOOST_AUTO_TEST_SUITE( LtspiceRecursiveImport )


namespace
{

// A schematic and the block symbol which stands for it, placing the named blocks
void writeBlock( const std::filesystem::path& aDir, const std::string& aName, const std::string& aPlaced )
{
    std::ofstream asc( aDir / ( aName + ".asc" ) );

    asc << "Version 4\nSHEET 1 880 680\n";

    if( !aPlaced.empty() )
        asc << "SYMBOL " << aPlaced << " 160 160 R0\nSYMATTR InstName X1\n";

    std::ofstream( aDir / ( aName + ".asy" ) ) << "Version 4\nSymbolType BLOCK\nRECTANGLE Normal -32 -32 32 32\n";
}


// Import the schematic and return how many sheets the result holds
size_t importSheetCount( const std::filesystem::path& aDir, WX_STRING_REPORTER& aReporter )
{
    SETTINGS_MANAGER settingsManager;

    settingsManager.LoadProject( "" );

    SCHEMATIC schematic( &settingsManager.Prj() );
    schematic.Reset();

    wxSetEnv( wxS( "KICAD_LTSPICE_LIB" ), wxString( aDir.string() ) );

    SCH_IO_LTSPICE plugin;
    plugin.SetReporter( &aReporter );
    plugin.LoadSchematicFile( wxString( ( aDir / "top.asc" ).string() ), &schematic );

    wxUnsetEnv( wxS( "KICAD_LTSPICE_LIB" ) );

    return schematic.BuildSheetListSortedByPageNumbers().size();
}

} // namespace


BOOST_AUTO_TEST_CASE( BlockWhichHoldsItself )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "kicad_qa_ltspice_self" ) );
    WX_STRING_REPORTER       reporter;

    writeBlock( dir.Path(), "top", "top" );

    BOOST_CHECK_EQUAL( importSheetCount( dir.Path(), reporter ), 1 );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "not imported as a sheet" ) ), reporter.GetMessages() );
}


BOOST_AUTO_TEST_CASE( BlocksWhichHoldEachOther )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "kicad_qa_ltspice_mutual" ) );
    WX_STRING_REPORTER       reporter;

    writeBlock( dir.Path(), "top", "inner" );
    writeBlock( dir.Path(), "inner", "top" );

    BOOST_CHECK_EQUAL( importSheetCount( dir.Path(), reporter ), 2 );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "not imported as a sheet" ) ), reporter.GetMessages() );
}


BOOST_AUTO_TEST_SUITE_END()
