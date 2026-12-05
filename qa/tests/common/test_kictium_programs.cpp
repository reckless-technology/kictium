/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file test_kictium_programs.cpp
 * The names of the programs and of the kiface modules they load.  Every program is named kictium-*, so that a Kictium
 * package and a KiCad package can be installed side by side (docs/reckless/kictium-release.md, decision 2).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <config.h>
#include <executable_names.h>
#include <paths.h>
#include <pgm_base.h>

#include <wx/filename.h>

#include <cstring>


namespace
{
/// The program names carry ".exe" on Windows, as KiCad's do
std::string withoutExecutableSuffix( const wxString& aProgramName )
{
    wxString name = aProgramName;

    if( name.EndsWith( wxS( ".exe" ) ) )
        name.RemoveLast( 4 );

    return name.ToStdString();
}
} // namespace


BOOST_AUTO_TEST_SUITE( KictiumPrograms )


BOOST_AUTO_TEST_CASE( ProgramNames )
{
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( KICAD_EXE ), "kictium" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( KICAD_CLI_EXE ), "kictium-cli" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( EESCHEMA_EXE ), "kictium-sch" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( PCBNEW_EXE ), "kictium-pcb" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( GERBVIEW_EXE ), "kictium-gbr" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( PL_EDITOR_EXE ), "kictium-dws" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( PCB_CALCULATOR_EXE ), "kictium-calc" );
    BOOST_CHECK_EQUAL( withoutExecutableSuffix( CVPCB_EXE ), "kictium-fp" );
}


BOOST_AUTO_TEST_CASE( KifaceModulesAreNamedForTheProduct )
{
    // A kiface's file name is KIFACE_PREFIX and the short name of its program, and lives beside the programs
    BOOST_CHECK_EQUAL( std::string( KIFACE_PREFIX ), "_kictium-" );
}


BOOST_AUTO_TEST_CASE( ExecutableNamesCarryTheProgramPrefix )
{
    // Every editor starts with the prefix, and only the project manager is the bare product name
    for( const wxString* name :
         { &CVPCB_EXE, &PCBNEW_EXE, &EESCHEMA_EXE, &GERBVIEW_EXE, &PCB_CALCULATOR_EXE, &PL_EDITOR_EXE } )
    {
        BOOST_CHECK_MESSAGE( name->StartsWith( wxString::FromAscii( KICAD_PROGRAM_PREFIX ) ), *name );
    }
}


BOOST_AUTO_TEST_CASE( StockNamesFromProgramNames )
{
    // The code that decides what a program is goes by the stock names, whatever this build calls the program
    BOOST_CHECK_EQUAL( GetStockProgramName( KICAD_EXE ).ToStdString(), "kicad" );
    BOOST_CHECK_EQUAL( GetStockProgramName( KICAD_CLI_EXE ).ToStdString(), "kicad-cli" );
    BOOST_CHECK_EQUAL( GetStockProgramName( EESCHEMA_EXE ).ToStdString(), "eeschema" );
    BOOST_CHECK_EQUAL( GetStockProgramName( PCBNEW_EXE ).ToStdString(), "pcbnew" );
    BOOST_CHECK_EQUAL( GetStockProgramName( PCB_CALCULATOR_EXE ).ToStdString(), "pcb_calculator" );
    BOOST_CHECK_EQUAL( GetStockProgramName( PL_EDITOR_EXE ).ToStdString(), "pl_editor" );
    BOOST_CHECK_EQUAL( GetStockProgramName( GERBVIEW_EXE ).ToStdString(), "gerbview" );
    BOOST_CHECK_EQUAL( GetStockProgramName( CVPCB_EXE ).ToStdString(), "cvpcb" );

    // The case does not matter, and a name that is not a program of this build comes back as it is
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "Something-Else" ) ).ToStdString(), "something-else" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "pythonw" ) ).ToStdString(), "pythonw" );

    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "KICTIUM-Pcb" ) ).ToStdString(), "pcbnew" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "kictium" ) ).ToStdString(), "kicad" );

    // The Windows names end in .exe, which is not part of the stock name either
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "kictium.exe" ) ).ToStdString(), "kicad" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "kictium-cli.exe" ) ).ToStdString(), "kicad-cli" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "Kictium-Pcb.EXE" ) ).ToStdString(), "pcbnew" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "pythonw.exe" ) ).ToStdString(), "pythonw" );
}


BOOST_AUTO_TEST_CASE( InstallDirectoryName )
{
    // The directory a package installs its data under (share/<name>), which two packages must not share
    BOOST_CHECK_EQUAL( wxString( KICAD_INSTALL_DIR_NAME ).ToStdString(), "kictium" );
    BOOST_CHECK_EQUAL( wxString( KICAD_BUNDLE_NAME_STR ).ToStdString(), "Kictium" );

#ifdef __WXMAC__
    // On macOS the data goes inside the application bundle, so the bundle's name is what keeps a Kictium package
    // apart from a KiCad one.  The documentation and demonstration paths are relative to the .dmg image, and
    // KICAD_LIBRARY_DATA is not set for this platform at all (the APPLE branch of CMakeLists.txt), so none of the
    // three ends in the install directory name.
    const wxString bundle = wxString( KICAD_BUNDLE_NAME_STR ) + wxS( ".app" );

    BOOST_CHECK_MESSAGE( wxString::FromUTF8( KICAD_DATA ).Contains( bundle ), KICAD_DATA );
#else
    // and the data, documentation and plug-in directories the build was configured with end in it
    for( const char* path : { KICAD_DATA, KICAD_DOCS, KICAD_LIBRARY_DATA } )
    {
        BOOST_CHECK_MESSAGE( wxString::FromUTF8( path ).EndsWith( KICAD_INSTALL_DIR_NAME ), path );
    }
#endif
}


BOOST_AUTO_TEST_CASE( DesktopIdsFollowTheProgramNames )
{
#if defined( __WXGTK__ ) && defined( KICAD_DESKTOP_APP_NAME )
    // Whatever the program is called in this build, its launcher id is the one of its stock name
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( EESCHEMA_EXE ),
                       PGM_BASE::DesktopAppIdForProgram( wxS( "eeschema" ) ) );
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ),
                       PGM_BASE::DesktopAppIdForProgram( wxS( "kicad" ) ) );
    BOOST_CHECK( !PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ).IsEmpty() );
    BOOST_CHECK( PGM_BASE::DesktopAppIdForProgram( KICAD_CLI_EXE ).IsEmpty() );

    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ), wxS( "com.recklesstechnology.kictium" ) );
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( PCBNEW_EXE ), wxS( "com.recklesstechnology.kictium.pcb" ) );
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( PCB_CALCULATOR_EXE ),
                       wxS( "com.recklesstechnology.kictium.calc" ) );
#endif
}


BOOST_AUTO_TEST_SUITE_END()
