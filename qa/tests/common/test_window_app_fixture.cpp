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
#include <cstdint>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <wx/app.h>
#include <wx/event.h>

// The fixture a test that makes windows runs in (KI_TEST::WINDOW_APP_FIXTURE): nothing of the module's application may
// cross into the test's, or out again (#391, #760).

namespace
{
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}
} // namespace


BOOST_AUTO_TEST_SUITE( WindowAppFixture )


// A window an earlier test closed queued its events to the module's application, which lists it until it handles them.
// Deleted while another application was installed, it took itself off that one's list, not the module's, and the
// module's next pass over its list read the freed window: PDFUnicodePlot crashed after the RowChoiceControl suite on
// macOS (#760).
BOOST_AUTO_TEST_CASE( AHandlerDeletedInAWindowTestIsOffTheModulesListOfPendingEvents,
                      *boost::unit_test::precondition( canRunDisplayTests ) )
{
    wxAppConsole* moduleApp = wxApp::GetInstance();
    BOOST_REQUIRE( moduleApp );

    moduleApp->ProcessPendingEvents();
    BOOST_REQUIRE( !moduleApp->HasPendingEvents() );

    wxEvtHandler* handler = new wxEvtHandler;
    handler->QueueEvent( new wxCommandEvent( wxEVT_BUTTON ) );
    BOOST_REQUIRE( moduleApp->HasPendingEvents() );

    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>( handler );

    {
        KI_TEST::WINDOW_APP_FIXTURE windowApp;
        delete handler;
    }

    BOOST_CHECK( wxApp::GetInstance() == moduleApp );
    BOOST_CHECK( !moduleApp->HasPendingEvents() );

    // Where the check failed, the list holds the freed handler: take it off by its address alone, never reading it
    moduleApp->RemovePendingEventHandler( reinterpret_cast<wxEvtHandler*>( address ) );
}


BOOST_AUTO_TEST_SUITE_END()
