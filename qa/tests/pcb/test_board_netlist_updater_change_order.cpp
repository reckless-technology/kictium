/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/gpl-3.0.html
 * or you may search the http://www.gnu.org website for the version 3 license,
 * or you may write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA
 */

#include <board.h>
#include <eco/eco_change_order.h>
#include <footprint.h>
#include <lib_id.h>
#include <netlist_reader/board_netlist_updater.h>
#include <netlist_reader/pcb_netlist.h>
#include <project.h>
#include <settings/settings_manager.h>
#include <tool/tool_manager.h>
#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>


// The netlist updater, run with a change order: a dry run lists what it would change, and the real run makes the
// enabled rows and no others.

namespace
{

LIB_ID makeFpid( const wxString& aFull )
{
    LIB_ID id;
    BOOST_REQUIRE_EQUAL( id.Parse( aFull ), -1 );
    return id;
}

KIID_PATH pathOf( const KIID& aUuid )
{
    KIID_PATH path;
    path.push_back( aUuid );
    return path;
}

struct CHANGE_ORDER_FIXTURE
{
    CHANGE_ORDER_FIXTURE()
    {
        m_settingsManager.LoadProject( "" );
        m_board = std::make_unique<BOARD>();
        m_board->SetProject( &m_settingsManager.Prj() );

        m_toolMgr.SetEnvironment( m_board.get(), nullptr, nullptr, nullptr, nullptr );
        m_toolMgr.RegisterTool( new KI_TEST::DUMMY_TOOL() );
    }

    FOOTPRINT* addBoardFootprint( const wxString& aRef, const wxString& aValue, const KIID& aUuid )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        footprint->SetReference( aRef );
        footprint->SetValue( aValue );
        footprint->SetFPID( makeFpid( wxS( "TestLib:R_0603" ) ) );
        footprint->SetPath( pathOf( aUuid ) );
        m_board->Add( footprint );
        return footprint;
    }

    /// The netlist of one resistor: the footprint of the board's, the reference and value given.
    void addComponent( NETLIST& aNetlist, const wxString& aRef, const wxString& aValue, const KIID& aUuid )
    {
        aNetlist.AddComponent( new COMPONENT( makeFpid( wxS( "TestLib:R_0603" ) ), aRef, aValue, KIID_PATH(),
                                              std::vector<KIID>{ aUuid } ) );
    }

    void run( NETLIST& aNetlist, ECO_CHANGE_ORDER& aOrder, bool aIsDryRun )
    {
        BOARD_NETLIST_UPDATER updater( &m_toolMgr, m_board.get() );
        updater.SetIsDryRun( aIsDryRun );
        updater.SetWillDrag( false );
        updater.SetLookupByTimestamp( true );
        updater.SetReplaceFootprints( false );
        updater.SetDeleteUnusedFootprints( false );
        updater.SetChangeOrder( &aOrder );

        BOOST_REQUIRE( updater.UpdateNetlist( aNetlist ) );
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    TOOL_MANAGER           m_toolMgr;
};

} // namespace


BOOST_AUTO_TEST_SUITE( BoardNetlistUpdaterChangeOrder )


BOOST_FIXTURE_TEST_CASE( DryRunListsTheChangesAndChangesNothing, CHANGE_ORDER_FIXTURE )
{
    KIID kiid1;
    KIID kiid2;

    FOOTPRINT* first = addBoardFootprint( wxS( "R1" ), wxS( "10k" ), kiid1 );
    FOOTPRINT* second = addBoardFootprint( wxS( "R2" ), wxS( "1k" ), kiid2 );

    NETLIST netlist;
    addComponent( netlist, wxS( "R7" ), wxS( "10k" ), kiid1 ); // renumbered
    addComponent( netlist, wxS( "R2" ), wxS( "4k7" ), kiid2 ); // another value

    ECO_CHANGE_ORDER order;
    run( netlist, order, true );

    BOOST_CHECK_EQUAL( order.GetCount( ECO_KIND::CHANGE_DESIGNATOR ), 1 );
    BOOST_CHECK_EQUAL( order.GetCount( ECO_KIND::CHANGE_VALUE ), 1 );

    std::vector<size_t> designators = order.GetIndexes( ECO_KIND::CHANGE_DESIGNATOR );
    BOOST_REQUIRE_EQUAL( designators.size(), 1u );
    BOOST_CHECK_EQUAL( order.GetChanges()[designators[0]].m_affectedObject, wxS( "R1 -> R7" ) );
    BOOST_CHECK_EQUAL( ECO_CHANGE_ORDER::FormatLogLine( order.GetChanges()[designators[0]] ),
                       wxS( "Change Component Designator: OldDesignator=R1 NewDesignator=R7" ) );

    // a dry run changes nothing
    BOOST_CHECK_EQUAL( first->GetReference(), wxS( "R1" ) );
    BOOST_CHECK_EQUAL( second->GetValue(), wxS( "1k" ) );
}


BOOST_FIXTURE_TEST_CASE( ExecuteMakesTheEnabledRowsOnly, CHANGE_ORDER_FIXTURE )
{
    KIID kiid1;
    KIID kiid2;

    FOOTPRINT* first = addBoardFootprint( wxS( "R1" ), wxS( "10k" ), kiid1 );
    FOOTPRINT* second = addBoardFootprint( wxS( "R2" ), wxS( "1k" ), kiid2 );

    NETLIST netlist;
    addComponent( netlist, wxS( "R7" ), wxS( "10k" ), kiid1 );
    addComponent( netlist, wxS( "R2" ), wxS( "4k7" ), kiid2 );

    ECO_CHANGE_ORDER order;
    run( netlist, order, true );

    // switch the designator change off, and keep the value change
    order.SetKindEnabled( ECO_KIND::CHANGE_DESIGNATOR, false );

    order.Execute(
            [&]()
            {
                run( netlist, order, false );
            } );

    BOOST_CHECK_EQUAL( first->GetReference(), wxS( "R1" ) ); // not renamed
    BOOST_CHECK_EQUAL( second->GetValue(), wxS( "4k7" ) );   // changed

    for( const ECO_CHANGE& change : order.GetChanges() )
    {
        if( change.m_kind == ECO_KIND::CHANGE_VALUE )
            BOOST_CHECK( change.m_done == ECO_STATUS::OK );
        else
            BOOST_CHECK( change.m_done == ECO_STATUS::NOT_RUN );
    }

    BOOST_CHECK_EQUAL( order.GetErrorCount(), 0 );

    std::vector<wxString> lines = order.GetLogLines();
    BOOST_REQUIRE_EQUAL( lines.size(), 1u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Change Component Value: Designator=R2 OldValue=1k NewValue=4k7" ) );
}


BOOST_FIXTURE_TEST_CASE( ExecuteWithEverythingEnabledMatchesAnUnguidedRun, CHANGE_ORDER_FIXTURE )
{
    KIID kiid1;
    KIID kiid2;

    FOOTPRINT* first = addBoardFootprint( wxS( "R1" ), wxS( "10k" ), kiid1 );
    FOOTPRINT* second = addBoardFootprint( wxS( "R2" ), wxS( "1k" ), kiid2 );

    NETLIST netlist;
    addComponent( netlist, wxS( "R7" ), wxS( "10k" ), kiid1 );
    addComponent( netlist, wxS( "R2" ), wxS( "4k7" ), kiid2 );

    ECO_CHANGE_ORDER order;
    run( netlist, order, true );

    order.Execute(
            [&]()
            {
                run( netlist, order, false );
            } );

    BOOST_CHECK_EQUAL( first->GetReference(), wxS( "R7" ) );
    BOOST_CHECK_EQUAL( second->GetValue(), wxS( "4k7" ) );
    BOOST_CHECK_EQUAL( order.GetLogLines().size(), 2u );
    BOOST_CHECK_EQUAL( order.GetErrorCount(), 0 );
}


BOOST_FIXTURE_TEST_CASE( ANewComponentWithNoFootprintIsListedAsUnmatched, CHANGE_ORDER_FIXTURE )
{
    NETLIST netlist;
    netlist.AddComponent(
            new COMPONENT( LIB_ID(), wxS( "R9" ), wxS( "1k" ), KIID_PATH(), std::vector<KIID>{ KIID() } ) );

    ECO_CHANGE_ORDER order;
    run( netlist, order, true );

    BOOST_REQUIRE_EQUAL( order.GetCount( ECO_KIND::UNMATCHED ), 1 );
    BOOST_CHECK_EQUAL( order.GetChanges().front().m_affectedObject, wxS( "R9" ) );
    BOOST_CHECK_EQUAL( order.GetResolvableCount(), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
