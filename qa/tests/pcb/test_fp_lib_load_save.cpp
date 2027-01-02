/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/data/test_case.hpp>

#include <board.h>
#include <kiid.h>
#include <footprint.h>
#include <pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb/pcb_io/pcb_io_mgr.h>
#include <qa_utils/file_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>
#include <settings/settings_manager.h>
#include <string_utils.h>

#include <filesystem>
#include <fstream>

namespace
{

struct FPLIB_LOAD_FP_TEST_CASE
{
    // The FP to load
    wxString m_libraryPath;
    wxString m_fpName;

    std::optional<unsigned> m_expectedFootprintVersion;

    // If set, the expected number of pads in the footprint
    std::optional<unsigned> m_expectedPadCount;

    // If set, the expected number of zones in the footprint
    std::optional<unsigned> m_expectedZoneCount;

    // For printing the test name
    friend std::ostream& operator<<( std::ostream& os, const FPLIB_LOAD_FP_TEST_CASE& aTestCase )
    {
        os << aTestCase.m_fpName;
        return os;
    }
};


const std::vector<FPLIB_LOAD_FP_TEST_CASE> FpLibLoadSave_testCases{
    {
            "plugins/kicad_sexpr/fp.pretty",
            "R_0201_0603Metric",
            20240108U,
            // 2 SMD pads, 2 paste pads
            4U,
            0U,
    },
    {
            "plugins/kicad_sexpr/Issue25447_FpHasZoneWithNetName",
            "zone_with_netname",
            20260831U,
            1U,
            1U,
    }
};

} // namespace

/**
 * Simple tests cases that run though the given FPs and checks some simple properties.
 *
 * This is not the same as FootprintLoadSave, as that tests the loading and saving of
 * _board files_ that contain footprints. This tests loading and saving of _footprint
 * files_, and includes at least some of the library IO code.
 */
BOOST_DATA_TEST_CASE( FpLibLoadSave, boost::unit_test::data::make( FpLibLoadSave_testCases ), testCase )
{
    const auto doFootprintTest = [&]( const FOOTPRINT& aBoard )
    {
        if( testCase.m_expectedPadCount )
        {
            BOOST_CHECK_EQUAL( aBoard.Pads().size(), *testCase.m_expectedPadCount );
        }
        if( testCase.m_expectedZoneCount )
        {
            BOOST_CHECK_EQUAL( aBoard.Zones().size(), *testCase.m_expectedZoneCount );
        }
    };

    KI_TEST::LoadAndTestFootprintFile( testCase.m_libraryPath, testCase.m_fpName, true, doFootprintTest,
                                       testCase.m_expectedFootprintVersion );
}


// A library file may name its footprint with characters no file name can have, which the footprint is then not read
// under: its file's name is its name (#1362)
BOOST_AUTO_TEST_CASE( FpLibReadsANameNoFileCanHaveInsideAFile )
{
    for( const wxUniChar c : GetIllegalFileNameWxChars() )
    {
        KI_TEST::SCOPED_TEMP_DIR    tmp( "kicad_qa_fp_lib_inside" );
        const std::filesystem::path lib = tmp.CreateChildDir( "Inside.pretty" );
        const wxString              escaped = c == '"' || c == '\\' ? wxString( wxS( "\\" ) ) + c : wxString( c );

        std::ofstream( lib / "File.kicad_mod" )
                << "(footprint \"A" << escaped.utf8_str().data() << "B\" (version 20240108) (layer \"F.Cu\"))\n";

        PCB_IO_KICAD_SEXPR plugin;
        wxArrayString      names;

        BOOST_TEST_CONTEXT( "character " << static_cast<int>( c.GetValue() ) )
        {
            BOOST_CHECK_NO_THROW( plugin.FootprintEnumerate( names, tmp.ChildPathStr( "Inside.pretty" ), false ) );
            BOOST_REQUIRE_EQUAL( names.size(), 1 );
            BOOST_CHECK_EQUAL( names[0], wxString( wxS( "File" ) ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( FpLibIsWritableWithUnreadableFootprint )
{
    KI_TEST::SCOPED_TEMP_DIR    tmp( "kicad_qa_fp_lib_writable" );
    const std::filesystem::path lib = tmp.CreateChildDir( "Broken.pretty" );

    std::ofstream( lib / "Bad.kicad_mod" ) << "(footprint \"Bad\"\n";

    // Priming the cache first would hide the fault, as the editor's plugin has none
    PCB_IO_KICAD_SEXPR plugin;
    bool               writable = false;

    BOOST_CHECK_NO_THROW( writable = plugin.IsLibraryWritable( tmp.ChildPathStr( "Broken.pretty" ) ) );
    BOOST_CHECK_MESSAGE( writable, "a writable library directory reported as read-only" );

    // createNewLibrary() takes this throw as "no such library"
    BOOST_CHECK_THROW( plugin.IsLibraryWritable( tmp.ChildPathStr( "Absent.pretty" ) ), IO_ERROR );
}


// Save a footprint of aName into the library, with aValue to tell it apart afterwards
static void saveNamedFootprint( PCB_IO_KICAD_SEXPR& aPlugin, const wxString& aLibrary, const wxString& aName,
                                const wxString& aValue )
{
    FOOTPRINT footprint( nullptr );
    footprint.SetFPID( LIB_ID( wxEmptyString, aName ) );
    footprint.SetValue( aValue );

    aPlugin.FootprintSave( aLibrary, &footprint );
}


// The value of each footprint of the library by its name, as a program started afterwards reads it
static std::map<wxString, wxString> footprintValues( const wxString& aLibrary )
{
    PCB_IO_KICAD_SEXPR           plugin;
    wxArrayString                names;
    std::map<wxString, wxString> values;

    plugin.FootprintEnumerate( names, aLibrary, false );

    for( const wxString& name : names )
    {
        std::unique_ptr<FOOTPRINT> footprint = plugin.FootprintLoad( aLibrary, name );
        BOOST_REQUIRE( footprint );
        values[name] = footprint->GetValue();
    }

    return values;
}


// No file can have "/", "?" or "*" in its name, so such names are written with "_", which must not put one footprint
// over another (#1362)
BOOST_AUTO_TEST_CASE( FpLibNamesNoFileCanHaveDoNotOverwrite )
{
    KI_TEST::SCOPED_TEMP_DIR tmp( "kicad_qa_fp_lib_names" );
    const wxString           library = tmp.PathStr() + wxS( "/names.pretty" );

    PCB_IO_KICAD_SEXPR plugin;
    plugin.CreateLibrary( library );

    saveNamedFootprint( plugin, library, wxS( "A_B" ), wxS( "underscore" ) );
    saveNamedFootprint( plugin, library, wxS( "A/B" ), wxS( "slash" ) );
    saveNamedFootprint( plugin, library, wxS( "A?B" ), wxS( "question" ) );

    const std::map<wxString, wxString> expected{ { wxS( "A_B" ), wxS( "underscore" ) },
                                                 { wxS( "A_B_1" ), wxS( "slash" ) },
                                                 { wxS( "A_B_2" ), wxS( "question" ) } };

    BOOST_CHECK( footprintValues( library ) == expected );
}


// The same where the footprint of the file's name was written before the program started
BOOST_AUTO_TEST_CASE( FpLibNameNoFileCanHaveKeepsTheFileThere )
{
    KI_TEST::SCOPED_TEMP_DIR tmp( "kicad_qa_fp_lib_names" );
    const wxString           library = tmp.PathStr() + wxS( "/names.pretty" );

    {
        PCB_IO_KICAD_SEXPR plugin;
        plugin.CreateLibrary( library );
        saveNamedFootprint( plugin, library, wxS( "A_B" ), wxS( "underscore" ) );
    }

    PCB_IO_KICAD_SEXPR plugin;
    saveNamedFootprint( plugin, library, wxS( "A*B" ), wxS( "star" ) );

    const std::map<wxString, wxString> expected{ { wxS( "A_B" ), wxS( "underscore" ) },
                                                 { wxS( "A_B_1" ), wxS( "star" ) } };

    BOOST_CHECK( footprintValues( library ) == expected );
}


// A path to one footprint's file is the footprint's name, whatever the footprint is called (#1362)
BOOST_AUTO_TEST_CASE( FpLibNameForASingleFileIsTheFiles )
{
    KI_TEST::SCOPED_TEMP_DIR tmp( "kicad_qa_fp_lib_names" );
    const wxString           file = tmp.PathStr() + wxS( "/one.kicad_mod" );

    PCB_IO_KICAD_SEXPR plugin;
    wxString           name;

    BOOST_CHECK_NO_THROW( name = plugin.FootprintSaveName( file, wxS( "A/B" ) ) );
    BOOST_CHECK_EQUAL( name, wxString( wxS( "one" ) ) );
}


#ifndef __WXMSW__

// A file which has such a name, which this system allows, stays the footprint's file (#1362)
BOOST_AUTO_TEST_CASE( FpLibFootprintKeepsItsOwnFile )
{
    KI_TEST::SCOPED_TEMP_DIR tmp( "kicad_qa_fp_lib_names" );
    const wxString           library = tmp.PathStr() + wxS( "/names.pretty" );

    {
        PCB_IO_KICAD_SEXPR plugin;
        plugin.CreateLibrary( library );
        saveNamedFootprint( plugin, library, wxS( "A_B" ), wxS( "underscore" ) );
        saveNamedFootprint( plugin, library, wxS( "Q" ), wxS( "question" ) );
    }

    std::filesystem::rename( ( library + wxS( "/Q.kicad_mod" ) ).ToStdString(),
                             ( library + wxS( "/A?B.kicad_mod" ) ).ToStdString() );

    PCB_IO_KICAD_SEXPR plugin;
    BOOST_CHECK_EQUAL( plugin.FootprintSaveName( library, wxS( "A?B" ) ), wxString( wxS( "A?B" ) ) );
    saveNamedFootprint( plugin, library, wxS( "A?B" ), wxS( "changed" ) );

    const std::map<wxString, wxString> expected{ { wxS( "A_B" ), wxS( "underscore" ) },
                                                 { wxS( "A?B" ), wxS( "changed" ) } };

    BOOST_CHECK( footprintValues( library ) == expected );
}


// Converting a library, a changed name does not take the name another of its footprints has (#1362)
BOOST_AUTO_TEST_CASE( FpLibConversionKeepsTheNamesAFileCanHave )
{
    KI_TEST::SCOPED_TEMP_DIR tmp( "kicad_qa_fp_lib_names" );
    const wxString           source = tmp.PathStr() + wxS( "/source.pretty" );
    const wxString           converted = tmp.PathStr() + wxS( "/converted.pretty" );

    {
        PCB_IO_KICAD_SEXPR plugin;
        plugin.CreateLibrary( source );
        saveNamedFootprint( plugin, source, wxS( "A_B" ), wxS( "underscore" ) );
        saveNamedFootprint( plugin, source, wxS( "Q" ), wxS( "question" ) );
    }

    std::filesystem::rename( ( source + wxS( "/Q.kicad_mod" ) ).ToStdString(),
                             ( source + wxS( "/A?B.kicad_mod" ) ).ToStdString() );

    BOOST_REQUIRE( PCB_IO_MGR::ConvertLibrary( {}, source, converted, nullptr ) );

    const std::map<wxString, wxString> expected{ { wxS( "A_B" ), wxS( "underscore" ) },
                                                 { wxS( "A_B_1" ), wxS( "question" ) } };

    BOOST_CHECK( footprintValues( converted ) == expected );
}

#endif
