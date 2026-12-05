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
 * @file test_renamed_settings.cpp
 * Tests that a program's settings file, renamed for its short name (issue #450), is found under its earlier name.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <settings/json_settings.h>
#include <settings/parameters.h>
#include <settings/settings_manager.h>

#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <fstream>
#include <sstream>


namespace
{
/// A settings file in a scratch directory, named for a program
class PROGRAM_SETTINGS : public JSON_SETTINGS
{
public:
    explicit PROGRAM_SETTINGS( const wxString& aName ) :
            JSON_SETTINGS( aName, SETTINGS_LOC::NONE, 0, true, true, true ),
            m_value( 0 )
    {
        m_params.emplace_back( new PARAM<int>( "value", &m_value, 0 ) );
        SetManager( reinterpret_cast<SETTINGS_MANAGER*>( 1 ) );
    }

    int m_value;
};


struct RENAMED_SETTINGS_FIXTURE
{
    RENAMED_SETTINGS_FIXTURE() :
            m_directory( wxStandardPaths::Get().GetTempDir(), wxEmptyString )
    {
        m_directory.AppendDir( wxString::Format( wxS( "kicad_qa_renamed_settings_%ld" ), wxGetProcessId() ) );
        BOOST_REQUIRE( wxFileName::Mkdir( m_directory.GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );
    }

    ~RENAMED_SETTINGS_FIXTURE() { wxDir::Remove( m_directory.GetPath(), wxPATH_RMDIR_RECURSIVE ); }

    wxString path( const wxString& aName ) const { return wxFileName( m_directory.GetPath(), aName ).GetFullPath(); }

    std::string read( const wxString& aName ) const
    {
        std::ifstream      file( path( aName ).fn_str() );
        std::ostringstream contents;
        contents << file.rdbuf();
        return contents.str();
    }

    /// A settings file's contents: the metadata every settings file has, and one value
    static std::string contents( const std::string& aFileName, int aValue )
    {
        return "{\n  \"meta\": { \"filename\": \"" + aFileName
               + "\", \"version\": 0 },\n  \"value\": " + std::to_string( aValue ) + "\n}\n";
    }

    void write( const wxString& aName, const std::string& aContents ) const
    {
        std::ofstream( path( aName ).fn_str() ) << aContents;
    }

    wxFileName m_directory;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( RenamedSettings, RENAMED_SETTINGS_FIXTURE )


BOOST_AUTO_TEST_CASE( OldNamedFileIsPickedUpAndWrittenUnderTheNewName )
{
    const std::string oldContents =
            "{\n  \"meta\": { \"filename\": \"pcbnew.json\", \"version\": 0 },\n  \"value\": 42\n}\n";

    write( wxS( "pcbnew.json" ), oldContents );

    PROGRAM_SETTINGS settings( wxS( "pcb" ) );
    BOOST_CHECK( settings.LoadFromFile( m_directory.GetPath() ) );
    BOOST_CHECK_EQUAL( settings.m_value, 42 );

    // The new file is there, and has what the old one had
    BOOST_CHECK( wxFileName::FileExists( path( wxS( "pcb.json" ) ) ) );

    // The settings are written under the new name from now on, and the old file is left as it was
    settings.m_value = 7;
    BOOST_CHECK( settings.SaveToFile( m_directory.GetPath(), true ) );
    BOOST_CHECK( read( wxS( "pcb.json" ) ).find( "\"value\": 7" ) != std::string::npos );
    BOOST_CHECK_EQUAL( read( wxS( "pcbnew.json" ) ), oldContents );

    PROGRAM_SETTINGS reloaded( wxS( "pcb" ) );
    BOOST_CHECK( reloaded.LoadFromFile( m_directory.GetPath() ) );
    BOOST_CHECK_EQUAL( reloaded.m_value, 7 );
}


BOOST_AUTO_TEST_CASE( NewNamedFileIsNeverOverwrittenByTheOldOne )
{
    write( wxS( "eeschema.json" ), contents( "eeschema.json", 1 ) );
    write( wxS( "sch.json" ), contents( "sch.json", 2 ) );

    PROGRAM_SETTINGS settings( wxS( "sch" ) );
    BOOST_CHECK( settings.LoadFromFile( m_directory.GetPath() ) );
    BOOST_CHECK_EQUAL( settings.m_value, 2 );
    BOOST_CHECK_EQUAL( read( wxS( "eeschema.json" ) ), contents( "eeschema.json", 1 ) );
}


BOOST_AUTO_TEST_CASE( EveryProgramsOldFileIsFound )
{
    const std::pair<const char*, const char*> renamed[] = {
        { "pcb", "pcbnew" },           { "sch", "eeschema" },
        { "gbr", "gerbview" },         { "dws", "pl_editor" },
        { "calc", "pcb_calculator" },  { "fp", "cvpcb" },
        { "img", "bitmap2component" }, { "sch_symbol", "symbol_editor" },
        { "pcb_footprint", "fpedit" },
    };

    for( const auto& [newName, oldName] : renamed )
    {
        write( wxString( oldName ) + wxS( ".json" ), contents( std::string( oldName ) + ".json", 5 ) );

        PROGRAM_SETTINGS settings( wxString::FromUTF8( newName ) );
        BOOST_CHECK_MESSAGE( settings.LoadFromFile( m_directory.GetPath() ), newName );
        BOOST_CHECK_MESSAGE( settings.m_value == 5, newName );
        BOOST_CHECK_MESSAGE( wxFileName::FileExists( path( wxString::FromUTF8( newName ) + wxS( ".json" ) ) ),
                             newName );
    }
}


BOOST_AUTO_TEST_CASE( NothingToCopyWhenNeitherFileExists )
{
    PROGRAM_SETTINGS settings( wxS( "gbr" ) );
    BOOST_CHECK( !settings.LoadFromFile( m_directory.GetPath() ) );
    BOOST_CHECK( !wxFileName::FileExists( path( wxS( "gbr.json" ) ) ) );
}


BOOST_AUTO_TEST_SUITE_END()
