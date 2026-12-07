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
 * @file
 * Which keys a property grid keeps for itself (#480): with an editor open, every key; with the focus on the grid
 * itself, the plain keys and the clipboard chords it binds, but not Ctrl+Z, which undoes the document.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/ui_common.h>

#include <wx/defs.h>

BOOST_AUTO_TEST_SUITE( PropertyGridKeys )


BOOST_AUTO_TEST_CASE( AnEditorKeepsEveryKey )
{
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( true, 'Z', wxMOD_CONTROL ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( true, 'A', wxMOD_CONTROL ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( true, 'Z', wxMOD_CONTROL | wxMOD_SHIFT ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( true, 'E', wxMOD_NONE ) );
}


BOOST_AUTO_TEST_CASE( TheGridItselfPassesTheOtherCtrlChordsOn )
{
    BOOST_CHECK( !KIUI::DoesPropertyGridKeepKey( false, 'Z', wxMOD_CONTROL ) );
    BOOST_CHECK( !KIUI::DoesPropertyGridKeepKey( false, 'Z', wxMOD_CONTROL | wxMOD_SHIFT ) );
    BOOST_CHECK( !KIUI::DoesPropertyGridKeepKey( false, 'Y', wxMOD_CONTROL ) );
    BOOST_CHECK( !KIUI::DoesPropertyGridKeepKey( false, 'B', wxMOD_CONTROL ) );
    BOOST_CHECK( !KIUI::DoesPropertyGridKeepKey( false, 'S', wxMOD_CONTROL ) );
    BOOST_CHECK( !KIUI::DoesPropertyGridKeepKey( false, WXK_INSERT, wxMOD_CONTROL | wxMOD_SHIFT ) );
}


BOOST_AUTO_TEST_CASE( TheGridItselfKeepsItsClipboardChords )
{
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, 'C', wxMOD_CONTROL ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, 'V', wxMOD_CONTROL ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, WXK_INSERT, wxMOD_CONTROL ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, WXK_INSERT, wxMOD_SHIFT ) );
}


BOOST_AUTO_TEST_CASE( TheGridItselfKeepsItsPlainKeys )
{
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, 'E', wxMOD_NONE ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, WXK_DOWN, wxMOD_NONE ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, WXK_RETURN, wxMOD_NONE ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, 'A', wxMOD_SHIFT ) );
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, WXK_DOWN, wxMOD_ALT ) );
}


BOOST_AUTO_TEST_CASE( AnUnknownKeyIsTheGridsOwn )
{
    BOOST_CHECK( KIUI::DoesPropertyGridKeepKey( false, WXK_NONE, wxMOD_NONE ) );
}


BOOST_AUTO_TEST_SUITE_END()
