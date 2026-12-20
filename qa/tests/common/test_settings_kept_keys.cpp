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
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <settings/app_settings.h>
#include <settings/common_settings.h>
#include <settings/json_settings.h>
#include <settings/parameters.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <optional>
#include <string>

// The flags that say a preset was applied once are saved under paths a user's settings file holds. They were named
// with "altium" until #899, which renamed them with a migration: on every load, before the schema migrations and the
// parameter load, a key under its earlier name moves to its present one, and a file with both keeps the present value
// (JSON_SETTINGS::registerRenamedKey). Each present path is written here as the literal string the file holds, so
// renaming it fails these cases unless the rename brings its own migration, or the preset or the theme would be
// applied again over the user's own choices.

namespace
{
/// A scratch settings directory, removed with everything in it
struct TEMP_DIRECTORY
{
    TEMP_DIRECTORY()
    {
        wxFileName fileName( wxFileName::CreateTempFileName( wxS( "settings_kept_keys" ) ) );
        wxRemoveFile( fileName.GetFullPath() );
        m_path = fileName.GetFullPath();
        wxFileName::Mkdir( m_path );
    }

    ~TEMP_DIRECTORY() { wxFileName::Rmdir( m_path, wxPATH_RMDIR_RECURSIVE ); }

    void write( const wxString& aName, const std::string& aText ) const
    {
        wxFFile file( wxFileName( m_path, aName ).GetFullPath(), wxS( "wb" ) );
        file.Write( aText.data(), aText.size() );
    }

    std::string read( const wxString& aName ) const
    {
        wxString text;
        wxFFile  file( wxFileName( m_path, aName ).GetFullPath(), wxS( "rb" ) );

        if( file.IsOpened() )
            file.ReadAll( &text );

        return text.ToStdString();
    }

    wxString m_path;
};


/// kicad_common.json at schema version \a aVersion holding \a aInput as its input object
std::string commonFile( int aVersion, const std::string& aInput )
{
    return "{ \"meta\": { \"filename\": \"kicad_common.json\", \"version\": " + std::to_string( aVersion )
           + " }, \"input\": { " + aInput + " } }";
}


/**
 * A settings file with keys renamed at the top level, inside an object, and into an object the file lacks. Its schema
 * migration from version 0 doubles group.present, so a file at version 0 shows whether the migration saw the key under
 * its present name, that is whether the rename ran first.
 */
class RENAMED_KEYS_SETTINGS : public JSON_SETTINGS
{
public:
    RENAMED_KEYS_SETTINGS() :
            JSON_SETTINGS( wxS( "renamed_keys_test" ), SETTINGS_LOC::NONE, 1 )
    {
        registerMigration( 0, 1,
                           [this]()
                           {
                               if( std::optional<int> value = Get<int>( "group.present" ) )
                                   Set( "group.present", *value * 2 );

                               return true;
                           } );
        m_params.emplace_back( new PARAM<int>( "top_present", &m_top, 0 ) );
        m_params.emplace_back( new PARAM<int>( "group.present", &m_grouped, 0 ) );
        m_params.emplace_back( new PARAM<int>( "elsewhere.present", &m_moved, 0 ) );
        registerRenamedKey( "top_earlier", "top_present" );
        registerRenamedKey( "group.earlier", "group.present" );
        registerRenamedKey( "group.moved", "elsewhere.present" );
    }

    int m_top = 0;
    int m_grouped = 0;
    int m_moved = 0;
};
} // namespace


BOOST_AUTO_TEST_SUITE( SettingsKeptKeys )


BOOST_AUTO_TEST_CASE( ARenamedKeyMovesToItsPresentPathAndThePresentValueWins )
{
    // Earlier only: moved, at the top level, inside an object and into an object the file did not have
    RENAMED_KEYS_SETTINGS earlier;
    BOOST_REQUIRE( earlier.LoadFromBuffer( R"({ "meta": { "version": 1 }, "top_earlier": 3,
                                                "group": { "earlier": 4, "moved": 5, "kept": 6 } })" ) );
    BOOST_CHECK_EQUAL( earlier.m_top, 3 );
    BOOST_CHECK_EQUAL( earlier.m_grouped, 4 );
    BOOST_CHECK_EQUAL( earlier.m_moved, 5 );
    BOOST_CHECK( !earlier.Contains( "top_earlier" ) );
    BOOST_CHECK( !earlier.Contains( "group.earlier" ) );
    BOOST_CHECK( !earlier.Contains( "group.moved" ) );
    BOOST_CHECK( earlier.Contains( "group.kept" ) );

    // Present only: untouched
    RENAMED_KEYS_SETTINGS present;
    BOOST_REQUIRE( present.LoadFromBuffer( R"({ "meta": { "version": 1 }, "group": { "present": 7 } })" ) );
    BOOST_CHECK_EQUAL( present.m_grouped, 7 );

    // Both: the present value, and the earlier key gone
    RENAMED_KEYS_SETTINGS both;
    BOOST_REQUIRE( both.LoadFromBuffer( R"({ "meta": { "version": 1 }, "group": { "earlier": 8, "present": 9 } })" ) );
    BOOST_CHECK_EQUAL( both.m_grouped, 9 );
    BOOST_CHECK( !both.Contains( "group.earlier" ) );
}


BOOST_AUTO_TEST_CASE( TheRenameRunsBeforeTheSchemaMigrations )
{
    // At version 0 the schema migration doubles group.present: it finds the earlier key already renamed
    RENAMED_KEYS_SETTINGS settings;
    BOOST_REQUIRE( settings.LoadFromBuffer( R"({ "meta": { "version": 0 }, "group": { "earlier": 4 } })" ) );
    BOOST_CHECK_EQUAL( settings.m_grouped, 8 );
    BOOST_CHECK( !settings.Contains( "group.earlier" ) );
}


BOOST_AUTO_TEST_CASE( TheMousePresetFlagIsReadAndWrittenUnderItsPresentKey )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    settings.Set( "input.is_mouse_preset_applied", true );
    settings.Load();
    BOOST_CHECK( settings.m_Input.is_mouse_preset_applied );

    settings.m_Input.is_mouse_preset_applied = false;
    settings.Store();
    BOOST_CHECK( settings.Get<bool>( "input.is_mouse_preset_applied" ) == std::optional<bool>( false ) );
}


BOOST_AUTO_TEST_CASE( TheMousePresetFlagUnderItsEarlierKeyKeepsItsValue )
{
    const int version = 7;

    struct CASE
    {
        std::string input;
        bool        isApplied;
    };

    // Earlier only, present only, and both (the present value wins), each way round
    for( const CASE& migration :
         { CASE{ "\"altium_mouse_preset_applied\": true", true }, CASE{ "\"is_mouse_preset_applied\": true", true },
           CASE{ "\"altium_mouse_preset_applied\": true, \"is_mouse_preset_applied\": false", false },
           CASE{ "\"altium_mouse_preset_applied\": false, \"is_mouse_preset_applied\": true", true } } )
    {
        BOOST_TEST_CONTEXT( migration.input )
        {
            TEMP_DIRECTORY directory;
            directory.write( wxS( "kicad_common.json" ), commonFile( version, migration.input ) );

            COMMON_SETTINGS settings;
            settings.LoadFromFile( directory.m_path );
            BOOST_CHECK_EQUAL( settings.m_Input.is_mouse_preset_applied, migration.isApplied );

            // Saved, the file has the flag under its present key alone
            BOOST_REQUIRE( settings.SaveToFile( directory.m_path, true ) );
            const std::string saved = directory.read( wxS( "kicad_common.json" ) );
            BOOST_CHECK( saved.find( "altium_mouse_preset_applied" ) == std::string::npos );
            BOOST_CHECK( saved.find( std::string( "\"is_mouse_preset_applied\": " )
                                     + ( migration.isApplied ? "true" : "false" ) )
                         != std::string::npos );
        }
    }
}


BOOST_AUTO_TEST_CASE( TheEarlierKeyIsRenamedBeforeTheSchemaMigrations )
{
    // A file from before the last schema migration, with the flag under its earlier key: the rename comes first, so
    // the schema migrations and the parameter load see the present key, and the value is kept
    TEMP_DIRECTORY directory;
    directory.write( wxS( "kicad_common.json" ), commonFile( 6, "\"altium_mouse_preset_applied\": true" ) );

    COMMON_SETTINGS settings;
    settings.LoadFromFile( directory.m_path );
    BOOST_CHECK( settings.m_Input.is_mouse_preset_applied );
    BOOST_CHECK( !settings.Contains( "input.altium_mouse_preset_applied" ) );

    BOOST_REQUIRE( settings.SaveToFile( directory.m_path, true ) );
    const std::string saved = directory.read( wxS( "kicad_common.json" ) );
    BOOST_CHECK( saved.find( "altium_mouse_preset_applied" ) == std::string::npos );
    BOOST_CHECK( saved.find( "\"is_mouse_preset_applied\": true" ) != std::string::npos );
}


BOOST_AUTO_TEST_CASE( TheTransparentLookIsReadAndWrittenUnderItsOldKeyWithTheLegacyValue )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    // 1 on, 0 off, and -1, which files from when there was an interaction profile hold, read back as written
    for( int value : { 0, -1, 1 } )
    {
        settings.Set( "project_defaults.board_opacity.profile_look", value );
        settings.Load();
        BOOST_CHECK_EQUAL( settings.m_BoardOpacityTransparentLook, value );
    }

    BOOST_CHECK( settings.DoesProjectOpenTransparent() );
    settings.Set( "project_defaults.board_opacity.profile_look", -1 );
    settings.Load();
    BOOST_CHECK( settings.DoesProjectOpenTransparent() );

    settings.m_BoardOpacityTransparentLook = 0;
    settings.Store();
    BOOST_CHECK( settings.Get<int>( "project_defaults.board_opacity.profile_look" ) == std::optional<int>( 0 ) );
}


BOOST_AUTO_TEST_CASE( TheColorThemeFlagIsReadAndWrittenUnderItsPresentKey )
{
    APP_SETTINGS_BASE settings( "settings_kept_keys_test", 0 );

    settings.Set( "appearance.is_color_theme_applied", true );
    settings.Load();
    BOOST_CHECK( settings.m_IsColorThemeApplied );

    settings.m_IsColorThemeApplied = false;
    settings.Store();
    BOOST_CHECK( settings.Get<bool>( "appearance.is_color_theme_applied" ) == std::optional<bool>( false ) );
}


BOOST_AUTO_TEST_CASE( TheColorThemeFlagUnderItsEarlierKeyKeepsItsValue )
{
    struct CASE
    {
        std::string appearance;
        bool        isApplied;
    };

    for( const CASE& migration :
         { CASE{ "\"altium_color_theme_applied\": true", true }, CASE{ "\"is_color_theme_applied\": true", true },
           CASE{ "\"altium_color_theme_applied\": true, \"is_color_theme_applied\": false", false } } )
    {
        BOOST_TEST_CONTEXT( migration.appearance )
        {
            APP_SETTINGS_BASE settings( "settings_kept_keys_test", 0 );
            BOOST_REQUIRE( settings.LoadFromBuffer( "{ \"meta\": { \"version\": 0 }, \"appearance\": { "
                                                    + migration.appearance + " } }" ) );
            BOOST_CHECK_EQUAL( settings.m_IsColorThemeApplied, migration.isApplied );
            BOOST_CHECK( !settings.Contains( "appearance.altium_color_theme_applied" ) );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
