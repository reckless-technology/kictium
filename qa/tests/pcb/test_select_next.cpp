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
 * R20 (#521, #1095): Tab idle is Select Next, a stage a press in a cycle, as in Altium: the selected track's whole
 * routed connection, then the pads at its ends, then the selection the cycle began with. With no copper selected it
 * does nothing. The key is in test_routing_keys_profile.cpp.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <set>
#include <vector>

#include <board.h>
#include <footprint.h>
#include <lset.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_group.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <pcb_view.h>
#include <tool/tool_manager.h>
#include <tools/pcb_selection_tool.h>

namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/**
 * One net on the front copper, from pad A along a run of two segments to a junction, where a stub leaves and a segment
 * goes on to pad B, and on past pad B to pad C:
 *
 *     A ==run1== ==run2== J ==onward== B ==beyond== C
 *                         |
 *                        stub
 *
 * and a track of another net beside it. The tool has no frame: anything a press said on the status bar or an info
 * bar would fail the test.
 */
struct SELECT_NEXT_FIXTURE
{
    SELECT_NEXT_FIXTURE()
    {
        m_board.SetCopperLayerCount( 2 );
        m_manager.SetEnvironment( &m_board, &m_view, nullptr, nullptr, nullptr );
        m_tool = new PCB_SELECTION_TOOL;
        m_manager.RegisterTool( m_tool );

        m_net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( m_net );
        m_other = new NETINFO_ITEM( &m_board, wxT( "OTHER" ), 2 );
        m_board.Add( m_other );

        addPad( VECTOR2I( 0, 0 ) );
        addPad( VECTOR2I( mm( 20 ), 0 ) );
        addPad( VECTOR2I( mm( 30 ), 0 ) );

        m_run1 = addTrack( m_net, VECTOR2I( 0, 0 ), VECTOR2I( mm( 5 ), 0 ) );
        m_run2 = addTrack( m_net, VECTOR2I( mm( 5 ), 0 ), VECTOR2I( mm( 10 ), 0 ) );
        m_stub = addTrack( m_net, VECTOR2I( mm( 10 ), 0 ), VECTOR2I( mm( 10 ), mm( 10 ) ) );
        m_onward = addTrack( m_net, VECTOR2I( mm( 10 ), 0 ), VECTOR2I( mm( 20 ), 0 ) );
        m_beyond = addTrack( m_net, VECTOR2I( mm( 20 ), 0 ), VECTOR2I( mm( 30 ), 0 ) );
        m_neighbor = addTrack( m_other, VECTOR2I( 0, mm( -5 ) ), VECTOR2I( mm( 30 ), mm( -5 ) ) );

        m_board.BuildConnectivity();
    }

    void addPad( const VECTOR2I& aPosition )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, VECTOR2I( mm( 1 ), mm( 1 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( m_net );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        m_view.Add( footprint );
        m_pads.push_back( pad );
    }

    PCB_TRACK* addTrack( NETINFO_ITEM* aNet, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PCB_TRACK* track = new PCB_TRACK( &m_board );
        track->SetLayer( F_Cu );
        track->SetWidth( mm( 0.25 ) );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetNet( aNet );
        m_board.Add( track );
        m_view.Add( track );
        return track;
    }

    /// The tracks selected now
    std::set<PCB_TRACK*> selectedTracks()
    {
        std::set<PCB_TRACK*> tracks;

        for( PCB_TRACK* track : m_board.Tracks() )
        {
            if( track->IsSelected() )
                tracks.insert( track );
        }

        return tracks;
    }

    /// The pads selected now
    std::set<PAD*> selectedPads()
    {
        std::set<PAD*> pads;

        for( PAD* pad : m_pads )
        {
            if( pad->IsSelected() )
                pads.insert( pad );
        }

        return pads;
    }

    /// The connection from pad A to pad B through the junction, with the stub: what the first press selects
    std::set<PCB_TRACK*> connection() { return { m_run1, m_run2, m_stub, m_onward }; }

    // The view outlives the board, so the board's items leave a live view when it goes
    KIGFX::PCB_VIEW     m_view;
    BOARD               m_board;
    TOOL_MANAGER        m_manager;
    PCB_SELECTION_TOOL* m_tool = nullptr;
    NETINFO_ITEM*       m_net = nullptr;
    NETINFO_ITEM*       m_other = nullptr;
    PCB_TRACK*          m_run1 = nullptr;
    PCB_TRACK*          m_run2 = nullptr;
    PCB_TRACK*          m_stub = nullptr;
    PCB_TRACK*          m_onward = nullptr;
    PCB_TRACK*          m_beyond = nullptr;
    PCB_TRACK*          m_neighbor = nullptr;
    std::vector<PAD*>   m_pads; ///< A, B and C, in order
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( SelectNext, SELECT_NEXT_FIXTURE )


BOOST_AUTO_TEST_CASE( WithNothingSelectedItDoesNothing )
{
    BOOST_CHECK( !m_tool->SelectNextConnected() );
    BOOST_CHECK( m_tool->GetSelection().Empty() );
    BOOST_CHECK( selectedTracks().empty() );
}


BOOST_AUTO_TEST_CASE( WithOnlyAGraphicSelectedItDoesNothing )
{
    // Nothing is picked at the cursor and a graphic is not copper: the selection is left as it is
    PCB_SHAPE* line = new PCB_SHAPE( &m_board, SHAPE_T::SEGMENT );
    line->SetLayer( F_SilkS );
    line->SetStart( VECTOR2I( 0, mm( 20 ) ) );
    line->SetEnd( VECTOR2I( mm( 10 ), mm( 20 ) ) );
    m_board.Add( line );
    m_view.Add( line );

    m_tool->AddItemToSel( line, true );

    BOOST_CHECK( !m_tool->SelectNextConnected() );
    BOOST_CHECK_EQUAL( m_tool->GetSelection().GetSize(), 1 );
    BOOST_CHECK( line->IsSelected() );
    BOOST_CHECK( selectedTracks().empty() );
}


BOOST_AUTO_TEST_CASE( EachPressIsAStageAndTheThirdReturnsToTheStart )
{
    m_tool->AddItemToSel( m_run1, true );

    // First press: the whole routed connection, through the junction to the pads, none of them selected
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads().empty() );

    // Second: the pads at its ends are added; pad C, past pad B, is not
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads() == std::set<PAD*>( { m_pads[0], m_pads[1] } ) );

    // Third: back to the one segment it began with
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
    BOOST_CHECK( selectedPads().empty() );
    BOOST_CHECK_EQUAL( m_tool->GetSelection().GetSize(), 1 );

    // And round again
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );

    // Neither the track past pad B nor the other net is ever reached: the whole net is not a stage
    BOOST_CHECK( !m_beyond->IsSelected() );
    BOOST_CHECK( !m_neighbor->IsSelected() );
}


BOOST_AUTO_TEST_CASE( ASelectionChangedBetweenPressesBeginsANewCycle )
{
    m_tool->AddItemToSel( m_run1, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );

    // The selection is changed by hand: the cycle begins again from it, and its third press returns to it
    m_tool->ClearSelection( true );
    m_tool->AddItemToSel( m_stub, true );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_stub } ) );
}


BOOST_AUTO_TEST_CASE( AStageThatChangesNothingIsPassedOver )
{
    // The whole connection selected already: the first press goes on to the pads
    for( PCB_TRACK* track : connection() )
        m_tool->AddItemToSel( track, true );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads() == std::set<PAD*>( { m_pads[0], m_pads[1] } ) );
}


BOOST_AUTO_TEST_CASE( AGraphicSelectedWithTheCopperStaysThroughTheCycle )
{
    PCB_SHAPE* line = new PCB_SHAPE( &m_board, SHAPE_T::SEGMENT );
    line->SetLayer( F_SilkS );
    line->SetStart( VECTOR2I( 0, mm( 20 ) ) );
    line->SetEnd( VECTOR2I( mm( 10 ), mm( 20 ) ) );
    m_board.Add( line );
    m_view.Add( line );

    m_tool->AddItemToSel( m_stub, true );
    m_tool->AddItemToSel( line, true );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( line->IsSelected() );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_stub } ) );
    BOOST_CHECK( line->IsSelected() );
    BOOST_CHECK_EQUAL( m_tool->GetSelection().GetSize(), 2 );
}


BOOST_AUTO_TEST_CASE( AnEnteredGroupStaysEnteredThroughTheCycle )
{
    // Only the run to the junction is grouped: inside the entered group the connection is that run, its pads are not
    // members, so the second press has nothing to add and the cycle returns; the group stays entered throughout
    PCB_GROUP* group = new PCB_GROUP( &m_board );
    group->AddItem( m_run1 );
    group->AddItem( m_run2 );
    m_board.Add( group );
    m_view.Add( group );

    m_tool->AddItemToSel( group, true );
    m_tool->EnterGroup();
    BOOST_REQUIRE_EQUAL( m_tool->GetEnteredGroup(), group );
    m_tool->AddItemToSel( m_run1, true );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1, m_run2 } ) );
    BOOST_CHECK_EQUAL( m_tool->GetEnteredGroup(), group );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
    BOOST_CHECK( selectedPads().empty() );
    BOOST_CHECK_EQUAL( m_tool->GetEnteredGroup(), group );
}


BOOST_AUTO_TEST_CASE( APressAfterTheStartingTrackIsRemovedBeginsANewCycle )
{
    m_tool->AddItemToSel( m_run1, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_REQUIRE( selectedTracks() == connection() );

    // An undo takes away the track the cycle began with, and with it its place in the selection
    m_tool->RemoveItemFromSel( m_run1, true );
    m_view.Remove( m_run1 );
    m_board.Remove( m_run1 );
    delete m_run1;
    m_run1 = nullptr;
    m_board.BuildConnectivity();

    // The selection is not the one the last press left: a new cycle begins from it. Its connection is itself, so the
    // first press adds pad B, the one pad it still reaches, and the next returns to it, not to the track that is gone
    const std::set<PCB_TRACK*> remaining = { m_run2, m_stub, m_onward };

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == remaining );
    BOOST_CHECK( selectedPads() == std::set<PAD*>( { m_pads[1] } ) );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == remaining );
    BOOST_CHECK( selectedPads().empty() );
}


BOOST_AUTO_TEST_SUITE_END()
