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

/**
 * @file test_kictium_paths.cpp
 * The directories and names a build keeps its files in, and the import of an installed KiCad's settings.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <api/api_server.h>
#include <build_version.h>
#include <kiplatform/environment.h>
#include <paths.h>
#include <picosha2.h>
#include <settings/common_settings.h>
#include <settings/settings_manager.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>

namespace fs = std::filesystem;


namespace
{
const wxString EXPECTED_CONFIG_DIR = wxS( "kictium" );

#if defined( __WXMAC__ ) || defined( __WXMSW__ )
const wxString EXPECTED_PATH_STR = wxS( "Kictium" );
#else
const wxString EXPECTED_PATH_STR = wxS( "kictium" );
#endif


/// Sets or unsets an environment variable for the life of the object, then puts back what was there
class SCOPED_ENV
{
public:
    SCOPED_ENV( const wxString& aName, const std::optional<wxString>& aValue ) :
            m_name( aName )
    {
        wxString old;
        m_hadValue = wxGetEnv( aName, &old );
        m_oldValue = old;

        if( aValue )
            wxSetEnv( aName, *aValue );
        else
            wxUnsetEnv( aName );
    }

    ~SCOPED_ENV()
    {
        if( m_hadValue )
            wxSetEnv( m_name, m_oldValue );
        else
            wxUnsetEnv( m_name );
    }

private:
    wxString m_name;
    wxString m_oldValue;
    bool     m_hadValue;
};


struct SCRATCH_DIRECTORY
{
    SCRATCH_DIRECTORY( const char* aName ) :
            m_path( fs::temp_directory_path() / aName )
    {
        std::error_code ec;
        fs::remove_all( m_path, ec );
        fs::create_directories( m_path );
    }

    ~SCRATCH_DIRECTORY()
    {
        std::error_code ec;
        fs::remove_all( m_path, ec );
    }

    wxString Dir( const char* aRelative ) const { return wxString::FromUTF8( ( m_path / aRelative ).string() ); }

    void Write( const char* aRelative, const std::string& aContent ) const
    {
        fs::path file = m_path / aRelative;
        fs::create_directories( file.parent_path() );
        std::ofstream( file, std::ios::binary ) << aContent;
    }

    fs::path m_path;
};


/// A checksum of every file's name, size and content under a directory
std::map<std::string, std::string> checksumTree( const fs::path& aRoot )
{
    std::map<std::string, std::string> result;

    for( const fs::directory_entry& entry : fs::recursive_directory_iterator( aRoot ) )
    {
        std::string key = fs::relative( entry.path(), aRoot ).generic_string();

        if( entry.is_directory() )
        {
            result[key] = "dir";
            continue;
        }

        std::ifstream      in( entry.path(), std::ios::binary );
        std::ostringstream content;
        content << in.rdbuf();
        result[key] = picosha2::hash256_hex_string( content.str() );
    }

    return result;
}


wxString lastDirectory( const wxFileName& aPath )
{
    return aPath.GetDirs().Last();
}
} // namespace


BOOST_AUTO_TEST_SUITE( KictiumPaths )


BOOST_AUTO_TEST_CASE( ConfigDirectoryNameFollowsTheOption )
{
    BOOST_CHECK_EQUAL( PATHS::GetConfigDirectoryName(), EXPECTED_CONFIG_DIR );
}


BOOST_AUTO_TEST_CASE( ConfigPathUsesThePlatformRootAndTheVersion )
{
    // The base version, never Kictium's own: the settings are versioned by KiCad's schema
    wxFileName expected;
    expected.AssignDir( KIPLATFORM::ENV::GetUserConfigPath() );
    expected.AppendDir( EXPECTED_CONFIG_DIR );
    expected.AppendDir( GetMajorMinorVersion() );

    BOOST_CHECK_EQUAL( PATHS::CalculateUserSettingsPath( true, false ), expected.GetPath() );

    expected.RemoveLastDir();
    BOOST_CHECK_EQUAL( PATHS::CalculateUserSettingsPath( false, false ), expected.GetPath() );
}


BOOST_AUTO_TEST_CASE( OverridesRedirectConfigCacheAndDocuments )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_overrides" );

    SCOPED_ENV noKictiumConfig( wxS( "KICTIUM_CONFIG_HOME" ), std::nullopt );
    SCOPED_ENV noKictiumCache( wxS( "KICTIUM_CACHE_HOME" ), std::nullopt );
    SCOPED_ENV noKictiumDocuments( wxS( "KICTIUM_DOCUMENTS_HOME" ), std::nullopt );
    SCOPED_ENV config( wxS( "KICAD_CONFIG_HOME" ), scratch.Dir( "config" ) );
    SCOPED_ENV cache( wxS( "KICAD_CACHE_HOME" ), scratch.Dir( "cache" ) );
    SCOPED_ENV documents( wxS( "KICAD_DOCUMENTS_HOME" ), scratch.Dir( "documents" ) );

    const wxString version = GetMajorMinorVersion();

    // KiCad's own variables are read by both
    wxFileName expectedConfig;
    expectedConfig.AssignDir( scratch.Dir( "config" ) );
    expectedConfig.AppendDir( version );
    BOOST_CHECK_EQUAL( PATHS::CalculateUserSettingsPath(), expectedConfig.GetPath() );

    wxFileName expectedCache;
    expectedCache.AssignDir( scratch.Dir( "cache" ) );
    expectedCache.AppendDir( EXPECTED_PATH_STR );
    expectedCache.AppendDir( version );
    BOOST_CHECK_EQUAL( PATHS::GetUserCachePath(), expectedCache.GetPathWithSep() );

    wxFileName expectedScripting;
    expectedScripting.AssignDir( scratch.Dir( "documents" ) );
    expectedScripting.AppendDir( EXPECTED_PATH_STR );
    expectedScripting.AppendDir( version );
    expectedScripting.AppendDir( wxS( "scripting" ) );
    BOOST_CHECK_EQUAL( PATHS::GetUserScriptingPath(), expectedScripting.GetPath() );

    // The directory under the root is named for the program
    BOOST_CHECK_EQUAL( lastDirectory( wxFileName::DirName( PATHS::GetUserCachePath() ) ), version );
}


/**
 * A start makes nothing under the user's documents (#550): on macOS any access there asks the user for permission,
 * once for each program, before they have done anything there. Only the cache, which is not under the documents, is
 * made.
 */
BOOST_AUTO_TEST_CASE( AStartMakesNoFolderUnderTheDocuments )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_start" );

    SCOPED_ENV noKictiumCache( wxS( "KICTIUM_CACHE_HOME" ), std::nullopt );
    SCOPED_ENV noKictiumDocuments( wxS( "KICTIUM_DOCUMENTS_HOME" ), std::nullopt );
    SCOPED_ENV cache( wxS( "KICAD_CACHE_HOME" ), scratch.Dir( "cache" ) );
    SCOPED_ENV documents( wxS( "KICAD_DOCUMENTS_HOME" ), scratch.Dir( "documents" ) );
    fs::create_directories( scratch.m_path / "documents" );

    PATHS::EnsureStartupPathsExist();

    BOOST_CHECK( fs::is_empty( scratch.m_path / "documents" ) );
    BOOST_CHECK( wxFileName::DirExists( PATHS::GetUserCachePath() ) );
}


/** A user folder is made at its first use, and only that one: a save dialog's projects folder is there to open in. */
BOOST_AUTO_TEST_CASE( AUserFolderIsMadeAtItsFirstUse )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_first_use" );

    SCOPED_ENV noKictiumDocuments( wxS( "KICTIUM_DOCUMENTS_HOME" ), std::nullopt );
    SCOPED_ENV documents( wxS( "KICAD_DOCUMENTS_HOME" ), scratch.Dir( "documents" ) );

    const wxString projects = PATHS::GetDefaultUserProjectsPath();
    BOOST_REQUIRE( !wxFileName::DirExists( projects ) );

    BOOST_CHECK_EQUAL( PATHS::MadeIfMissing( projects ), projects );
    BOOST_CHECK( wxFileName::DirExists( projects ) );
    BOOST_CHECK( !wxFileName::DirExists( PATHS::GetUserPluginsPath() ) );
    BOOST_CHECK( !wxFileName::DirExists( PATHS::GetUserTemplatesPath() ) );

    // Again, with the folder there: nothing changes
    BOOST_CHECK_EQUAL( PATHS::MadeIfMissing( projects ), projects );
}


/**
 * The PCM's packages are data the program manages: on macOS their default folder is under Application Support, which
 * asks no permission to read, never under the documents (#550); elsewhere it stays under the documents.
 */
BOOST_AUTO_TEST_CASE( ThirdPartyDefaultIsOutsideTheDocumentsOnMacOS )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_3rdparty" );

    SCOPED_ENV noKictiumDocuments( wxS( "KICTIUM_DOCUMENTS_HOME" ), std::nullopt );
    SCOPED_ENV documents( wxS( "KICAD_DOCUMENTS_HOME" ), scratch.Dir( "documents" ) );

    const wxString thirdParty = wxFileName::DirName( PATHS::GetDefault3rdPartyPath() ).GetPath();
    const wxString documentsPath = wxFileName::DirName( scratch.Dir( "documents" ) ).GetPath();

    BOOST_CHECK_EQUAL( lastDirectory( wxFileName::DirName( thirdParty ) ), wxS( "3rdparty" ) );

#ifdef __WXMAC__
    wxFileName expected;
    expected.AssignDir( wxGetHomeDir() );
    expected.AppendDir( wxS( "Library" ) );
    expected.AppendDir( wxS( "Application Support" ) );
    expected.AppendDir( EXPECTED_CONFIG_DIR );
    expected.AppendDir( GetMajorMinorVersion() );
    expected.AppendDir( wxS( "3rdparty" ) );
    BOOST_CHECK_EQUAL( thirdParty, expected.GetPath() );
    BOOST_CHECK( !thirdParty.StartsWith( documentsPath ) );
#else
    BOOST_CHECK( thirdParty.StartsWith( documentsPath ) );
#endif
}


BOOST_AUTO_TEST_CASE( LocationOverrideOrder )
{
    SCOPED_ENV kictium( wxS( "KICTIUM_CONFIG_HOME" ), wxString( wxS( "/kictium-config" ) ) );
    SCOPED_ENV kicad( wxS( "KICAD_CONFIG_HOME" ), wxString( wxS( "/kicad-config" ) ) );

    wxString value;
    BOOST_REQUIRE( PATHS::GetLocationOverride( wxS( "KICAD_CONFIG_HOME" ), &value ) );

    // Kictium's own variable first, so one program can be moved without the other
    BOOST_CHECK_EQUAL( value, wxString( wxS( "/kictium-config" ) ) );

    SCOPED_ENV noKictium( wxS( "KICTIUM_CONFIG_HOME" ), std::nullopt );
    BOOST_REQUIRE( PATHS::GetLocationOverride( wxS( "KICAD_CONFIG_HOME" ), &value ) );
    BOOST_CHECK_EQUAL( value, wxString( wxS( "/kicad-config" ) ) );

    SCOPED_ENV noKicad( wxS( "KICAD_CONFIG_HOME" ), std::nullopt );
    BOOST_CHECK( !PATHS::GetLocationOverride( wxS( "KICAD_CONFIG_HOME" ), &value ) );
}


BOOST_AUTO_TEST_CASE( ApiSocketHasItsOwnDirectory )
{
    // Beside the socket is its lock file, in the same directory, so both are Kictium's
    wxFileName socket = KICAD_API_SERVER::StandardSocketPath();

    BOOST_CHECK_EQUAL( lastDirectory( socket ), EXPECTED_CONFIG_DIR );
    BOOST_CHECK_EQUAL( socket.GetFullName(), wxString( wxS( "api.sock" ) ) );
}


BOOST_AUTO_TEST_CASE( KiCadImportOffersOnlyWithTheOption )
{
    std::vector<wxFileName> importBases = SETTINGS_MANAGER::GetKiCadImportBasePaths();

    BOOST_REQUIRE( !importBases.empty() );

    // KiCad's own directory, at the platform root and not under ours
    BOOST_CHECK_EQUAL( wxFileName::DirName( importBases.front().GetFullPath() ).GetPath(),
                       PATHS::CalculateKiCadSettingsPath( KIPLATFORM::ENV::GetUserConfigPath(), false ) );
    BOOST_CHECK( SETTINGS_MANAGER::IsKiCadSettingsPath(
            PATHS::CalculateKiCadSettingsPath( KIPLATFORM::ENV::GetUserConfigPath(), true ) ) );
    BOOST_CHECK( !SETTINGS_MANAGER::IsKiCadSettingsPath( PATHS::CalculateUserSettingsPath( true, false ) ) );
}


BOOST_AUTO_TEST_CASE( ImportListsKiCadVersionsUpToOurBase )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_import_list" );

    scratch.Write( "config/kicad/10.99/kicad_common.json", "{}" );
    scratch.Write( "config/kicad/9.0/kicad_common.json", "{}" );
    scratch.Write( "config/kicad/11.0/kicad_common.json", "{}" );    // newer than our base: refused
    scratch.Write( "config/kicad/8.0/empty.txt", "x" );              // no settings in it
    scratch.Write( "config/kictium/10.99/kicad_common.json", "{}" ); // ourselves: skipped

    const std::vector<wxFileName> own = { wxFileName( scratch.Dir( "config/kictium" ), wxS( "" ) ) };
    const std::vector<wxFileName> kicad = { wxFileName( scratch.Dir( "config/kicad" ), wxS( "" ) ) };

    std::vector<wxString> paths;
    BOOST_REQUIRE( SETTINGS_MANAGER::GetPreviousVersionPaths( own, kicad, "10.99", &paths ) );

    BOOST_REQUIRE_EQUAL( paths.size(), 2u );
    BOOST_CHECK( wxFileName::DirName( paths[0] ).GetDirs().Last() == wxS( "10.99" ) );
    BOOST_CHECK( wxFileName::DirName( paths[1] ).GetDirs().Last() == wxS( "9.0" ) );

    for( const wxString& path : paths )
        BOOST_CHECK( wxFileName::DirName( path ).GetDirs().Index( wxS( "kicad" ) ) != wxNOT_FOUND );

    // Our own earlier version is still found in our own directory, and the same directory twice is listed once
    scratch.Write( "config/kictium/9.0/kicad_common.json", "{}" );

    const std::vector<wxFileName> ownTwice = { own[0], own[0] };
    BOOST_REQUIRE( SETTINGS_MANAGER::GetPreviousVersionPaths( ownTwice, {}, "10.99", &paths ) );
    BOOST_REQUIRE_EQUAL( paths.size(), 1u );
    BOOST_CHECK( wxFileName::DirName( paths[0] ).GetDirs().Index( wxS( "kictium" ) ) != wxNOT_FOUND );
}


BOOST_AUTO_TEST_CASE( ImportCopiesTheSettingAndLeavesKiCadUntouched )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_import_copy" );

    // A setting that is not the default, so its arrival means something
    COMMON_SETTINGS source;
    source.m_Appearance.show_scrollbars = !source.m_Appearance.show_scrollbars;
    const bool importedValue = source.m_Appearance.show_scrollbars;

    fs::create_directories( scratch.m_path / "config" / "kicad" / "10.99" );
    BOOST_REQUIRE( source.SaveToFile( scratch.Dir( "config/kicad/10.99" ), true ) );
    scratch.Write( "config/kicad/10.99/sym-lib-table", "(sym_lib_table)" );

    const std::map<std::string, std::string> before = checksumTree( scratch.m_path / "config" / "kicad" );

    fs::create_directories( scratch.m_path / "config" / "kictium" / "10.99" );

    SETTINGS_MANAGER manager;
    BOOST_REQUIRE( manager.MigrateFromPreviousVersion( scratch.Dir( "config/kicad/10.99" ),
                                                       scratch.Dir( "config/kictium/10.99" ) ) );

    // The setting arrived
    COMMON_SETTINGS arrived;
    BOOST_REQUIRE( arrived.LoadFromFile( scratch.Dir( "config/kictium/10.99" ) ) );
    BOOST_CHECK_EQUAL( arrived.m_Appearance.show_scrollbars, importedValue );
    BOOST_CHECK( fs::exists( scratch.m_path / "config" / "kictium" / "10.99" / "sym-lib-table" ) );

    // And KiCad's directory is the same, file for file and byte for byte, and nothing was added to it
    BOOST_CHECK( checksumTree( scratch.m_path / "config" / "kicad" ) == before );
}


BOOST_AUTO_TEST_CASE( ImportFindsTheDestinationWhateverTheSeparatorsOfTheSource )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_import_separators" );

    fs::create_directories( scratch.m_path / "config" / "kicad" / "10.99" / "colors" );
    scratch.Write( "config/kicad/10.99/colors/mine.json", "{}" );
    scratch.Write( "config/kicad/10.99/sym-lib-table", "(sym_lib_table)" );
    fs::create_directories( scratch.m_path / "config" / "kictium" / "10.99" );

    // The source as a person or a dialog may give it: a doubled separator and a trailing one, which the paths the
    // traversal reports do not have (on Windows the same happens with a mix of / and \\)
    const wxString source = scratch.Dir( "config" ) + wxS( "//kicad//10.99/" );

    SETTINGS_MANAGER manager;
    BOOST_REQUIRE( manager.MigrateFromPreviousVersion( source, scratch.Dir( "config/kictium/10.99" ) ) );

    BOOST_CHECK( fs::exists( scratch.m_path / "config" / "kictium" / "10.99" / "sym-lib-table" ) );
    BOOST_CHECK( fs::exists( scratch.m_path / "config" / "kictium" / "10.99" / "colors" / "mine.json" ) );

    // Nothing was written below KiCad's directory
    BOOST_CHECK( !fs::exists( scratch.m_path / "config" / "kicad" / "10.99" / "kictium" ) );
}


BOOST_AUTO_TEST_CASE( ImportDropsVariablesThatNameKiCadsDocuments )
{
    SCRATCH_DIRECTORY scratch( "kictium_paths_import_variables" );

    fs::create_directories( scratch.m_path / "settings" );

    COMMON_SETTINGS common;
    common.m_Env.vars[wxS( "KICAD10_3RD_PARTY" )] =
            ENV_VAR_ITEM( wxS( "KICAD10_3RD_PARTY" ), scratch.Dir( "documents/kicad/10.99/3rdparty" ) );
    common.m_Env.vars[wxS( "MY_LIBS" )] = ENV_VAR_ITEM( wxS( "MY_LIBS" ), scratch.Dir( "elsewhere/libs" ) );
    BOOST_REQUIRE( common.SaveToFile( scratch.Dir( "settings" ), true ) );

    BOOST_CHECK(
            SETTINGS_MANAGER::RemoveVariablesWithin( scratch.Dir( "settings" ), scratch.Dir( "documents/kicad" ) ) );

    COMMON_SETTINGS after;
    BOOST_REQUIRE( after.LoadFromFile( scratch.Dir( "settings" ) ) );
    BOOST_CHECK( after.m_Env.vars.count( wxS( "KICAD10_3RD_PARTY" ) ) == 0 );
    BOOST_CHECK( after.m_Env.vars.count( wxS( "MY_LIBS" ) ) == 1 );

    // A directory with a similar name is not inside it
    BOOST_CHECK(
            !SETTINGS_MANAGER::RemoveVariablesWithin( scratch.Dir( "settings" ), scratch.Dir( "elsewhere/lib" ) ) );
}


BOOST_AUTO_TEST_CASE( QaConfigHomeIsACopyOfTheCommittedSettings )
{
    wxString configHome;

    if( !wxGetEnv( wxS( "KICAD_CONFIG_HOME_IS_QA" ), nullptr ) || !wxGetEnv( wxS( "KICAD_CONFIG_HOME" ), &configHome ) )
        return; // The caller chose the configuration home, so the suite did not make a copy

    const std::filesystem::path committed = std::filesystem::path( KI_TEST::GetTestDataRootDir() ) / "config";
    const std::filesystem::path home = std::filesystem::path( configHome.ToStdString() );

    BOOST_REQUIRE( std::filesystem::is_directory( committed ) );
    BOOST_CHECK( !std::filesystem::equivalent( committed, home ) );

    // Reads see the committed values; a write lands in the copy and leaves the tracked file alone
    const std::filesystem::path file = std::filesystem::path( "10.99" ) / "pcb.json";
    BOOST_REQUIRE( std::filesystem::exists( home / file ) );

    auto contents = []( const std::filesystem::path& aPath )
    {
        std::ifstream stream( aPath, std::ios::binary );
        return std::string( std::istreambuf_iterator<char>( stream ), std::istreambuf_iterator<char>() );
    };

    const std::string original = contents( committed / file );
    BOOST_CHECK( contents( home / file ) == original );

    std::ofstream( home / file, std::ios::binary | std::ios::app ) << " ";
    BOOST_CHECK( contents( committed / file ) == original );

    std::ofstream( home / file, std::ios::binary | std::ios::trunc ) << original;
}


BOOST_AUTO_TEST_SUITE_END()
