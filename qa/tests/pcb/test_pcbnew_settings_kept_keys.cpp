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

// PCBNEW_SETTINGS::m_IsMousePresetApplied lost its "Altium" (#819), but the JSON path it is saved under did not: a
// user's settings file still carries the old key, and must still be read, or the board editor's mouse preset would be
// applied again over the user's own choices. The path is the literal string the file holds, so renaming it fails here.

BOOST_AUTO_TEST_SUITE( PcbnewSettingsKeptKeys )


BOOST_AUTO_TEST_CASE( TheBoardEditorsMousePresetFlagIsReadAndWrittenUnderItsOldKey )
{
    PCBNEW_SETTINGS settings;

    settings.Set( "editing.altium_mouse_preset_applied", true );
    settings.Load();
    BOOST_CHECK( settings.m_IsMousePresetApplied );

    settings.m_IsMousePresetApplied = false;
    settings.Store();
    BOOST_CHECK( settings.Get<bool>( "editing.altium_mouse_preset_applied" ) == std::optional<bool>( false ) );
}


BOOST_AUTO_TEST_SUITE_END()
