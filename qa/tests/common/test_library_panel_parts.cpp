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

#include <widgets/library_panel_parts.h>

// What the SCH and PCB Library panels do to follow the editor's target (#865): list another library, choose another
// item of the one shown, or nothing.

namespace
{
const char* stepName( LIBRARY_FOLLOW_STEP aStep )
{
    switch( aStep )
    {
    case LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY: return "SWITCH_LIBRARY";
    case LIBRARY_FOLLOW_STEP::SELECT_ITEM: return "SELECT_ITEM";
    case LIBRARY_FOLLOW_STEP::NONE: return "NONE";
    }

    return "?";
}


void checkStep( const wxString& aShownLibrary, const wxString& aChosenItem, const wxString& aTargetLibrary,
                const wxString& aTargetItem, LIBRARY_FOLLOW_STEP aExpected )
{
    LIBRARY_FOLLOW_STEP step = LibraryFollowStep( aShownLibrary, aChosenItem, aTargetLibrary, aTargetItem );

    BOOST_TEST_INFO( "shown " << aShownLibrary << "/" << aChosenItem << ", target " << aTargetLibrary << "/"
                              << aTargetItem );
    BOOST_CHECK_EQUAL( stepName( step ), stepName( aExpected ) );
}
} // namespace


BOOST_AUTO_TEST_SUITE( LibraryPanelParts )


BOOST_AUTO_TEST_CASE( ATargetInAnotherLibrarySwitchesTheList )
{
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Logic" ), wxS( "74HC125" ), LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY );

    // The item does not matter, nor whether there is one
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Logic" ), wxS( "R" ), LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY );
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Logic" ), wxEmptyString, LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY );

    // The first library the panel is shown, and a target with no library, which empties the panel
    checkStep( wxEmptyString, wxEmptyString, wxS( "Logic" ), wxS( "74HC125" ), LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY );
    checkStep( wxS( "Passives" ), wxS( "R" ), wxEmptyString, wxEmptyString, LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY );

    // Library names are compared exactly, as the library table's nicknames are
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "passives" ), wxS( "R" ), LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY );
}


BOOST_AUTO_TEST_CASE( AnotherItemOfTheLibraryShownIsChosen )
{
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Passives" ), wxS( "C" ), LIBRARY_FOLLOW_STEP::SELECT_ITEM );
    checkStep( wxS( "Passives" ), wxEmptyString, wxS( "Passives" ), wxS( "C" ), LIBRARY_FOLLOW_STEP::SELECT_ITEM );
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Passives" ), wxS( "r" ), LIBRARY_FOLLOW_STEP::SELECT_ITEM );
}


BOOST_AUTO_TEST_CASE( TheTargetShownOrALibraryAloneChangesNothing )
{
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Passives" ), wxS( "R" ), LIBRARY_FOLLOW_STEP::NONE );

    // The editor targets the library itself (its row in the tree): the item chosen in the panel stays chosen
    checkStep( wxS( "Passives" ), wxS( "R" ), wxS( "Passives" ), wxEmptyString, LIBRARY_FOLLOW_STEP::NONE );
    checkStep( wxS( "Passives" ), wxEmptyString, wxS( "Passives" ), wxEmptyString, LIBRARY_FOLLOW_STEP::NONE );
    checkStep( wxEmptyString, wxEmptyString, wxEmptyString, wxEmptyString, LIBRARY_FOLLOW_STEP::NONE );
}


BOOST_AUTO_TEST_SUITE_END()
