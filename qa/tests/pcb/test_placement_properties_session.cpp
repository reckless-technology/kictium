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

#include <widgets/placement_properties_session.h>

#include <stdexcept>
#include <utility>
#include <vector>

#include <wx/string.h>

// A paused placement's rows hold references into the placing tool's stack, so they must leave the panel on every
// path out of it (#810): PLACEMENT_PROPERTIES_SESSION, on a host that records what it was asked to show.

namespace
{
struct RECORDING_HOST : public PLACEMENT_PROPERTIES_HOST
{
    std::vector<wxString> calls;
    PLACEMENT_ROWS        rows;
    size_t                rowCount = 0;

    void ShowPlacementProperties( const wxString& aTitle, PLACEMENT_ROWS aRows, DOCUMENT_TABLE ) override
    {
        calls.push_back( wxS( "show " ) + aTitle );
        rows = std::move( aRows );
        refresh();
    }

    void HidePlacementProperties() override
    {
        calls.push_back( wxS( "hide" ) );
        rows = nullptr;
        rowCount = 0;
    }

    /// Build the rows again, as the panel does at each refresh
    void refresh() { rowCount = rows ? rows().size() : 0; }
};


DOCUMENT_PROPERTY nameRow()
{
    return DOCUMENT_PROPERTY::Info( wxS( "Polygon Pour" ), wxS( "pourName" ), wxS( "Name" ),
                                    []()
                                    {
                                        return wxString( wxS( "GND" ) );
                                    } );
}


PLACEMENT_ROWS oneRow()
{
    return []() -> DOCUMENT_PROPERTIES
    {
        return { nameRow() };
    };
}
} // namespace


BOOST_AUTO_TEST_SUITE( PlacementPropertiesSession )


BOOST_AUTO_TEST_CASE( LeavingScopeTakesTheRowsOffThePanel )
{
    RECORDING_HOST host;

    {
        PLACEMENT_PROPERTIES_SESSION session( &host );
        session.Show( wxS( "Polygon Pour" ), oneRow() );
        BOOST_CHECK( session.IsShown() );
        BOOST_CHECK_EQUAL( host.rowCount, 1u );
    }

    BOOST_CHECK_EQUAL( host.rowCount, 0u );
    BOOST_REQUIRE_EQUAL( host.calls.size(), 2u );
    BOOST_CHECK_EQUAL( host.calls[1], wxS( "hide" ) );
}


BOOST_AUTO_TEST_CASE( AnExceptionThroughTheToolStillTakesTheRowsOff )
{
    RECORDING_HOST host;

    try
    {
        PLACEMENT_PROPERTIES_SESSION session( &host );
        session.Show( wxS( "Polygon Pour" ), oneRow() );
        throw std::runtime_error( "out of the placement loop" );
    }
    catch( const std::runtime_error& )
    {
    }

    BOOST_CHECK_EQUAL( host.rowCount, 0u );
    BOOST_CHECK_EQUAL( host.calls.back(), wxS( "hide" ) );
}


BOOST_AUTO_TEST_CASE( AnExplicitHideIsNotRepeatedAndNothingShownIsNotHidden )
{
    RECORDING_HOST host;

    {
        PLACEMENT_PROPERTIES_SESSION session( &host );
        session.Hide(); // nothing shown: the panel is not touched
        BOOST_CHECK( host.calls.empty() );

        session.Show( wxS( "Polygon Pour" ), oneRow() );
        session.Hide(); // as resuming does
        BOOST_CHECK( !session.IsShown() );
        session.Hide();
    }

    // Show and one Hide: neither the second Hide nor the session's end asks the panel again
    BOOST_CHECK_EQUAL( host.calls.size(), 2u );
}


BOOST_AUTO_TEST_CASE( ASecondPauseShowsAgainAndIsTakenOffAtTheEnd )
{
    RECORDING_HOST host;

    {
        PLACEMENT_PROPERTIES_SESSION session( &host );
        session.Show( wxS( "Polygon Pour" ), oneRow() );
        session.Hide();
        session.Show( wxS( "Polygon Pour" ), oneRow() );
    }

    std::vector<wxString> expected = { wxS( "show Polygon Pour" ), wxS( "hide" ), wxS( "show Polygon Pour" ),
                                       wxS( "hide" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( host.calls.begin(), host.calls.end(), expected.begin(), expected.end() );
}


// The panel builds the rows again at each refresh, so they follow what they are built from: a paused pour's nets and
// layers, which another command may change while it is paused (#906)
BOOST_AUTO_TEST_CASE( TheRowsAreBuiltAgainAtEachRefresh )
{
    RECORDING_HOST host;
    size_t         rowsNow = 1;
    int            builds = 0;

    {
        PLACEMENT_PROPERTIES_SESSION session( &host );
        session.Show( wxS( "Polygon Pour" ),
                      [&]()
                      {
                          ++builds;
                          return DOCUMENT_PROPERTIES( rowsNow, nameRow() );
                      } );
        BOOST_CHECK_EQUAL( host.rowCount, 1u );

        rowsNow = 3;
        host.refresh();
        BOOST_CHECK_EQUAL( host.rowCount, 3u );
        BOOST_CHECK_EQUAL( builds, 2 );
    }

    // Off the panel, nothing builds them again
    host.refresh();
    BOOST_CHECK_EQUAL( host.rowCount, 0u );
    BOOST_CHECK_EQUAL( builds, 2 );
}


BOOST_AUTO_TEST_CASE( WithoutAPanelNothingIsShownOrHidden )
{
    PLACEMENT_PROPERTIES_SESSION session( nullptr );
    session.Show( wxS( "Polygon Pour" ), oneRow() );
    BOOST_CHECK( !session.IsShown() );
    session.Hide();
}


BOOST_AUTO_TEST_SUITE_END()
