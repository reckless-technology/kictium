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

#include <optional>

// The C++ names lost their "Altium" and "profile" (#819), but the JSON paths they are saved under did not: a user's
// settings file still carries the old keys, and must still be read, or the mouse preset and the color theme would be
// applied again over the user's own choices. Each path is written here as the literal string the file holds, so a
// renamed path fails these cases.

BOOST_AUTO_TEST_SUITE( SettingsKeptKeys )


BOOST_AUTO_TEST_CASE( TheMousePresetFlagIsReadAndWrittenUnderItsOldKey )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    settings.Set( "input.altium_mouse_preset_applied", true );
    settings.Load();
    BOOST_CHECK( settings.m_Input.is_mouse_preset_applied );

    settings.m_Input.is_mouse_preset_applied = false;
    settings.Store();
    BOOST_CHECK( settings.Get<bool>( "input.altium_mouse_preset_applied" ) == std::optional<bool>( false ) );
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


BOOST_AUTO_TEST_CASE( TheColorThemeFlagIsReadAndWrittenUnderItsOldKey )
{
    APP_SETTINGS_BASE settings( "settings_kept_keys_test", 0 );

    settings.Set( "appearance.altium_color_theme_applied", true );
    settings.Load();
    BOOST_CHECK( settings.m_IsColorThemeApplied );

    settings.m_IsColorThemeApplied = false;
    settings.Store();
    BOOST_CHECK( settings.Get<bool>( "appearance.altium_color_theme_applied" ) == std::optional<bool>( false ) );
}


BOOST_AUTO_TEST_SUITE_END()
