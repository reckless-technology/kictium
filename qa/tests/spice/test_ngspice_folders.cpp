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


// Folders given to ngspice, with spaces, quotes, letters beyond ASCII and characters its command line reads (#1307)

#include <filesystem>
#include <string>
#include <vector>

#include <qa_utils/wx_utils/latin1_locale.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <locale_io.h>
#include <reporter.h>
#include <sim/ngspice.h>

namespace
{

/// A folder of its own, removed again.  Each is another one: on Windows a code model in the last stays loaded, and its
/// file can be neither removed nor replaced
struct SCOPED_FOLDER
{
    explicit SCOPED_FOLDER( const wxString& aName )
    {
        static int count = 0;
        base = std::filesystem::temp_directory_path()
               / ( "qa_spice_folders-" + std::to_string( wxGetProcessId() ) + "-" + std::to_string( ++count ) );
        const std::string name = aName.utf8_string();
        path = base / std::filesystem::path( std::u8string( name.begin(), name.end() ) );
        std::filesystem::create_directories( path );

        const std::u8string full = path.u8string();
        wxPath = wxString::FromUTF8( std::string( full.begin(), full.end() ) );
    }

    ~SCOPED_FOLDER()
    {
        std::error_code error;
        std::filesystem::remove_all( base, error );
    }

    std::filesystem::path base;
    std::filesystem::path path;
    wxString              wxPath;
};


// Quotes, a brace, a dollar and a semicolon are each read by ngspice's command line; a double quote cannot be a file's
// name on Windows
const wxString ODD_NAME = wxString::FromUTF8( "a 'b' {c} $d;e \xc3\xa9\xce\xa9" );


/// The folder of the code models of ngspice, or nothing; @p aSearched says where it was looked for
wxString codeModelFolder( std::string& aSearched )
{
    std::vector<wxString> folders;

#ifdef __WINDOWS__
    // Where the build copies them to
    folders.push_back( wxFileName( wxStandardPaths::Get().GetExecutablePath() ).GetPath() + wxS( "/ngspice" ) );
#endif

    folders.push_back( wxString::FromUTF8( QA_NGSPICE_CM_DIR ) );

    for( const wxString& folder : folders )
    {
        if( wxFileName::FileExists( folder + wxS( "/analog.cm" ) ) )
            return folder;

        aSearched += " '" + folder.utf8_string() + "'";
    }

    return wxString();
}


struct NGSPICE_FOLDER_FIXTURE
{
    NGSPICE_FOLDER_FIXTURE() :
            simulator( SPICE_SIMULATOR::CreateInstance( "ngspice" ) )
    {
        ngspice = static_cast<NGSPICE*>( simulator.get() );
        ngspice->Clean();
        ngspice->SetReporter( &reporter );
    }

    ~NGSPICE_FOLDER_FIXTURE() { ngspice->SetReporter( nullptr ); }

    bool hasOpenError() const
    {
        return reporter.GetMessages().Contains( wxS( "Error" ) )
               || reporter.GetMessages().Contains( wxS( "cannot open" ) );
    }

    std::shared_ptr<SPICE_SIMULATOR> simulator;
    NGSPICE*                         ngspice;
    WX_STRING_REPORTER               reporter;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( NgspiceFolders, NGSPICE_FOLDER_FIXTURE )


/// A code model reads a file of the project's folder by a relative path
BOOST_AUTO_TEST_CASE( ProjectFolder )
{
    LOCALE_IO     dummy;
    SCOPED_FOLDER folder( ODD_NAME );

    wxFFile data( folder.wxPath + wxS( "/relative_data.m" ), wxS( "wb" ) );
    BOOST_REQUIRE( data.IsOpened() );
    data.Write( wxS( "0 3\n1 3\n" ) );
    data.Close();

    // What the character set of a program which has set none, as macOS's, can hold
    const std::string previous = setlocale( LC_CTYPE, nullptr );
    setlocale( LC_CTYPE, "C" );

    ngspice->Attach( nullptr, wxEmptyString, 0, folder.wxPath, reporter );

    const bool isLoaded = ngspice->LoadNetlist( ".title folders\n"
                                                "a1 %v[out] source\n"
                                                ".model source filesource(file=\"relative_data.m\" "
                                                "amploffset=[0] amplscale=[1])\n"
                                                "r1 out 0 1k\n"
                                                ".tran 0.1 1\n"
                                                ".end\n" );
    setlocale( LC_CTYPE, previous.c_str() );

    BOOST_REQUIRE( isLoaded );
    ngspice->Command( "run" );

    const std::vector<double> out = ngspice->GetRealVector( "out" );

    BOOST_TEST_INFO( reporter.GetMessages() );
    BOOST_REQUIRE( !out.empty() );
    BOOST_CHECK_CLOSE( out.back(), 3.0, 0.1 );
}


/// The code models, loaded where no start-up script is found
BOOST_AUTO_TEST_CASE( CodeModelFolder )
{
    std::string    searched;
    const wxString models = codeModelFolder( searched );
    BOOST_REQUIRE_MESSAGE( !models.IsEmpty(), "no analog.cm in" << searched );

    SCOPED_FOLDER folder( ODD_NAME );
    BOOST_REQUIRE( wxCopyFile( models + wxS( "/analog.cm" ), folder.wxPath + wxS( "/analog.cm" ) ) );

    const wxString cwd = wxGetCwd();
    BOOST_CHECK( ngspice->loadCodemodels( folder.wxPath ) );
    BOOST_CHECK_EQUAL( wxGetCwd(), cwd );
    BOOST_CHECK_MESSAGE( !hasOpenError(), reporter.GetMessages() );
}


/// The code models, loaded by a start-up script which names their folder by a variable
BOOST_AUTO_TEST_CASE( CodeModelFolderOfStartUpScript )
{
    std::string    searched;
    const wxString models = codeModelFolder( searched );
    BOOST_REQUIRE_MESSAGE( !models.IsEmpty(), "no analog.cm in" << searched );

    SCOPED_FOLDER folder( ODD_NAME );
    BOOST_REQUIRE( wxCopyFile( models + wxS( "/analog.cm" ), folder.wxPath + wxS( "/analog.cm" ) ) );

    const wxString script = folder.wxPath + wxS( "/spiceinit" );
    wxFFile        file( script, wxS( "wb" ) );
    BOOST_REQUIRE( file.IsOpened() );
    file.Write( wxS( "codemodel $__CMPATH/analog.cm\n* end\n" ) );
    file.Close();

    const wxString cwd = wxGetCwd();
    BOOST_CHECK( ngspice->loadSpinit( script, folder.wxPath ) );
    BOOST_CHECK_EQUAL( wxGetCwd(), cwd );
    BOOST_CHECK_MESSAGE( !hasOpenError(), reporter.GetMessages() );
}


BOOST_AUTO_TEST_SUITE_END()
