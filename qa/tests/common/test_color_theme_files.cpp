/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

/**
 * @file
 * Color theme files which are not the user's to have rewritten.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <env_vars.h>
#include <pgm_base.h>
#include <settings/color_settings.h>
#include <settings/settings_manager.h>

#include <filesystem>
#include <fstream>
#include <iterator>

#include <wx/utils.h>

namespace fs = std::filesystem;


BOOST_AUTO_TEST_SUITE( ColorThemeFiles )


// A packaged theme of an older version is brought up to date in memory only
BOOST_AUTO_TEST_CASE( PackagedThemeIsNotRewritten )
{
    KI_TEST::SCOPED_TEMP_DIR temporary( wxS( "kicad-qa-color-theme" ) );
    const fs::path           file = temporary.Path() / "colors" / "old.json";
    const std::string        text = "{ \"meta\": { \"name\": \"Old\", \"version\": 0 } }\n";

    fs::create_directories( file.parent_path() );
    std::ofstream( file, std::ios::binary ) << text;

    SETTINGS_MANAGER& manager = Pgm().GetSettingsManager();
    ENV_VAR_MAP&      variables = Pgm().GetLocalEnvVariables();
    const wxString    name = ENV_VAR::GetVersionedEnvVarName( wxS( "3RD_PARTY" ) );
    const ENV_VAR_MAP saved = variables;

    variables[name] = ENV_VAR_ITEM( name, KI_TEST::ToWxPath( temporary.Path() ) );

    // The tests run with settings writes off; they are on here, with the user's own themes out of reach
    wxString       configHome;
    wxString       inhibit;
    const wxString configKey( wxS( "KICAD_CONFIG_HOME" ) );
    const wxString inhibitKey( wxS( "KICAD_INHIBIT_SETTINGS_WRITES" ) );
    const bool     hadConfigHome = wxGetEnv( configKey, &configHome );
    const bool     hadInhibit = wxGetEnv( inhibitKey, &inhibit );

    wxSetEnv( configKey, KI_TEST::ToWxPath( temporary.Path() / "config" ) );
    wxUnsetEnv( inhibitKey );
    manager.ReloadColorSettings();

    if( hadInhibit )
        wxSetEnv( inhibitKey, inhibit );

    if( hadConfigHome )
        wxSetEnv( configKey, configHome );
    else
        wxUnsetEnv( configKey );

    std::ifstream input( file, std::ios::binary );
    BOOST_CHECK_EQUAL( std::string( std::istreambuf_iterator<char>( input ), {} ), text );

    variables = saved;
    manager.ReloadColorSettings();
}


// A name no theme has must not add one, which would be saved over the user's own
BOOST_AUTO_TEST_CASE( MissingThemeDoesNotBecomeATheme )
{
    SETTINGS_MANAGER& manager = Pgm().GetSettingsManager();
    const size_t      count = manager.GetColorSettingsList().size();

    COLOR_SETTINGS* theme = manager.GetColorSettings( wxS( "qa-no-such-theme" ) );

    BOOST_REQUIRE( theme );
    BOOST_CHECK( theme->IsReadOnly() );
    BOOST_CHECK_EQUAL( manager.GetColorSettingsList().size(), count );
    BOOST_CHECK( manager.GetColorSettings( wxS( "qa-no-such-theme" ) ) == theme );
}


BOOST_AUTO_TEST_SUITE_END()
