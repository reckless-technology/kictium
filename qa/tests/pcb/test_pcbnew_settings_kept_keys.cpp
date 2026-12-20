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

#include <pcbnew_settings.h>

#include <optional>
#include <string>

// PCBNEW_SETTINGS::m_IsMousePresetApplied is saved under editing.is_mouse_preset_applied, and the color theme flag
// every program's file holds under appearance.is_color_theme_applied. Both were named with "altium" until #899, which
// renamed them with a migration on load (JSON_SETTINGS::registerRenamedKey). The present paths are the literal strings
// the file holds, so renaming them fails here unless the rename brings its own migration, or the board editor's mouse
// preset or the theme would be applied again over the user's own choices.

namespace
{
/// pcbnew.json at its present schema version, holding \a aObjects
std::string pcbnewFile( const std::string& aObjects )
{
    return "{ \"meta\": { \"filename\": \"pcbnew.json\", \"version\": 5 }, " + aObjects + " }";
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbnewSettingsKeptKeys )


BOOST_AUTO_TEST_CASE( TheBoardEditorsMousePresetFlagIsReadAndWrittenUnderItsPresentKey )
{
    PCBNEW_SETTINGS settings;

    settings.Set( "editing.is_mouse_preset_applied", true );
    settings.Load();
    BOOST_CHECK( settings.m_IsMousePresetApplied );

    settings.m_IsMousePresetApplied = false;
    settings.Store();
    BOOST_CHECK( settings.Get<bool>( "editing.is_mouse_preset_applied" ) == std::optional<bool>( false ) );
}


BOOST_AUTO_TEST_CASE( TheFlagsUnderTheirEarlierKeysKeepTheirValues )
{
    struct CASE
    {
        std::string editing;
        std::string appearance;
        bool        isApplied;
    };

    // Earlier only, present only, and both (the present value wins), for both flags
    for( const CASE& migration :
         { CASE{ "\"altium_mouse_preset_applied\": true", "\"altium_color_theme_applied\": true", true },
           CASE{ "\"is_mouse_preset_applied\": true", "\"is_color_theme_applied\": true", true },
           CASE{ "\"altium_mouse_preset_applied\": true, \"is_mouse_preset_applied\": false",
                 "\"altium_color_theme_applied\": true, \"is_color_theme_applied\": false", false } } )
    {
        BOOST_TEST_CONTEXT( migration.editing )
        {
            PCBNEW_SETTINGS settings;
            BOOST_REQUIRE(
                    settings.LoadFromBuffer( pcbnewFile( "\"editing\": { " + migration.editing
                                                         + " }, \"appearance\": { " + migration.appearance + " }" ) ) );
            BOOST_CHECK_EQUAL( settings.m_IsMousePresetApplied, migration.isApplied );
            BOOST_CHECK_EQUAL( settings.m_IsColorThemeApplied, migration.isApplied );
            BOOST_CHECK( !settings.Contains( "editing.altium_mouse_preset_applied" ) );
            BOOST_CHECK( !settings.Contains( "appearance.altium_color_theme_applied" ) );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
