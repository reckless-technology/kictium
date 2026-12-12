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
 * WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file
 * The local history saves in rounds that only a frame arms (#619). Assign Netclass writes the project's net class
 * assignments and edits nothing else, so its OK has to arm the round itself, the same in both editors. The assignment
 * is tested apart from the window, which these tests cannot open (a window needs a display GTK keeps open, and the
 * test display is closed with each test); the dialog passes it a call that arms its frame's round.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialogs/dialog_assign_netclass.h>
#include <kiway.h>
#include <pgm_base.h>
#include <netclass.h>
#include <project/net_settings.h>
#include <settings/settings_manager.h>


BOOST_AUTO_TEST_SUITE( AssignNetclassAutosave )


BOOST_AUTO_TEST_CASE( AnAssignmentIsWrittenAndThenArmsARound )
{
    NET_SETTINGS settings( nullptr, "net_settings" );
    int          armedCount = 0;
    bool         isWrittenWhenArmed = false;

    AssignNetclassPattern( settings, wxS( "GND*" ), NETCLASS::Default,
                           [&]()
                           {
                               ++armedCount;
                               isWrittenWhenArmed = !settings.GetNetclassPatternAssignments().empty();
                           } );

    BOOST_CHECK_EQUAL( armedCount, 1 );
    BOOST_CHECK_MESSAGE( isWrittenWhenArmed, "the round was armed before the assignment was written" );
    BOOST_CHECK_EQUAL( settings.GetNetclassPatternAssignments().size(), 1u );
}


BOOST_AUTO_TEST_CASE( NothingTypedWritesNothingAndArmsNothing )
{
    NET_SETTINGS settings( nullptr, "net_settings" );
    int          armedCount = 0;

    AssignNetclassPattern( settings, wxEmptyString, NETCLASS::Default,
                           [&]()
                           {
                               ++armedCount;
                           } );

    BOOST_CHECK_EQUAL( armedCount, 0 );
    BOOST_CHECK( settings.GetNetclassPatternAssignments().empty() );
}


BOOST_AUTO_TEST_CASE( ARequestWithNoEditorOpenDoesNothing )
{
    // The API's changes arrive where no frame owns the document: with no editor open, as under the command line,
    // there is no timer to arm and the request must not fail
    KIWAY kiway( KFCTL_CPP_PROJECT_SUITE );

    BOOST_CHECK_NO_THROW( kiway.RequestAutoSave() );
    BOOST_CHECK_NO_THROW( Pgm().GetSettingsManager().RequestAutoSave() );
}


BOOST_AUTO_TEST_SUITE_END()
