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
 * R20 (#521, #1095, #1101): Tab idle is Select Next, a stage a press in a cycle, as in Altium: every track of the
 * selected track's route, through each pad and junction where a track continues; then its pads and the pours it
 * touches; then the pours dropped; then the selection the cycle began with. With no copper selected it does nothing.
 * The key is in test_routing_keys_profile.cpp.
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
#include <zone.h>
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
 * goes on to pad B, and on through pad B to pad C:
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

    /// A square pour of a net on the front copper, with its fill as the board has it after a refill
    ZONE* addPour( NETINFO_ITEM* aNet, const VECTOR2I& aCenter, int aSize )
    {
        ZONE* zone = new ZONE( &m_board );
        zone->SetLayer( F_Cu );
        zone->SetNet( aNet );

        const int      half = aSize / 2;
        SHAPE_POLY_SET fill;
        fill.NewOutline();

        for( const VECTOR2I& corner :
             { VECTOR2I( -half, -half ), VECTOR2I( half, -half ), VECTOR2I( half, half ), VECTOR2I( -half, half ) } )
        {
            zone->AppendCorner( aCenter + corner, -1 );
            fill.Append( aCenter + corner );
        }

        zone->SetFilledPolysList( F_Cu, fill );
        zone->SetIsFilled( true );
        m_board.Add( zone );
        m_view.Add( zone );
        m_zones.push_back( zone );
        m_board.BuildConnectivity();
        return zone;
    }

    /// The pours selected now
    std::set<ZONE*> selectedPours()
    {
        std::set<ZONE*> zones;

        for( ZONE* zone : m_zones )
        {
            if( zone->IsSelected() )
                zones.insert( zone );
        }

        return zones;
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

    /// The route from pad A through the junction and pad B to pad C, with the stub: what the first press selects
    std::set<PCB_TRACK*> connection() { return { m_run1, m_run2, m_stub, m_onward, m_beyond }; }

    std::set<PAD*> routePads() { return { m_pads[0], m_pads[1], m_pads[2] }; }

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
    std::vector<ZONE*>  m_zones;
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

    // First press: the whole route, through the junction and through pad B, no pad selected
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads().empty() );

    // Second: its pads are added
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads() == routePads() );

    // Third: back to the one segment it began with
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
    BOOST_CHECK( selectedPads().empty() );
    BOOST_CHECK_EQUAL( m_tool->GetSelection().GetSize(), 1 );

    // And round again
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );

    // The other net is never reached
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
    BOOST_CHECK( selectedPads() == routePads() );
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

    // The selection is not the one the last press left: a new cycle begins from it. Its route is itself, so the
    // first press adds the pads it still reaches, and the next returns to it, not to the track that is gone
    const std::set<PCB_TRACK*> remaining = { m_run2, m_stub, m_onward, m_beyond };

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == remaining );
    BOOST_CHECK( selectedPads() == std::set<PAD*>( { m_pads[1], m_pads[2] } ) );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == remaining );
    BOOST_CHECK( selectedPads().empty() );
}


BOOST_AUTO_TEST_CASE( APourTheRouteLeadsIntoIsAStageOfItsOwn )
{
    ZONE* pour = addPour( m_net, VECTOR2I( mm( 10 ), mm( 11 ) ), mm( 4 ) );

    m_tool->AddItemToSel( m_run1, true );

    // the tracks, ending at the pour
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads().empty() );
    BOOST_CHECK( selectedPours().empty() );

    // the pads and the pour
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads() == routePads() );
    BOOST_CHECK( selectedPours() == std::set<ZONE*>( { pour } ) );

    // the pour dropped
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
    BOOST_CHECK( selectedPads() == routePads() );
    BOOST_CHECK( selectedPours().empty() );

    // back
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
    BOOST_CHECK_EQUAL( m_tool->GetSelection().GetSize(), 1 );

    // and round again
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );
}


BOOST_AUTO_TEST_CASE( APourOfTheNetWhichTheRouteDoesNotTouchIsLeftAlone )
{
    addPour( m_net, VECTOR2I( mm( 50 ), mm( 50 ) ), mm( 4 ) );
    addPour( m_other, VECTOR2I( mm( 15 ), mm( -5 ) ), mm( 4 ) );

    m_tool->AddItemToSel( m_run1, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedPads() == routePads() );
    BOOST_CHECK( selectedPours().empty() );

    // no empty stage: the next press goes back
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
    BOOST_CHECK( selectedPads().empty() );
}


BOOST_AUTO_TEST_CASE( APourWhichOnlyAPadOfTheRouteSitsInIsNotTaken )
{
    // touching pad C's far corner, clear of the track which ends at the pad's middle
    addPour( m_net, VECTOR2I( mm( 30.7 ), mm( 0.7 ) ), mm( 0.6 ) );

    m_tool->AddItemToSel( m_run1, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedPads() == routePads() );
    BOOST_CHECK( selectedPours().empty() );
}


BOOST_AUTO_TEST_CASE( APourSelectedAtTheStartStaysThroughTheCycle )
{
    ZONE* pour = addPour( m_net, VECTOR2I( mm( 10 ), mm( 11 ) ), mm( 4 ) );

    m_tool->AddItemToSel( m_run1, true );
    m_tool->AddItemToSel( pour, true );

    for( int press = 0; press < 2; ++press )
    {
        BOOST_CHECK( m_tool->SelectNextConnected() );
        BOOST_CHECK( selectedPours() == std::set<ZONE*>( { pour } ) );
    }

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
    BOOST_CHECK( selectedPours() == std::set<ZONE*>( { pour } ) );
}


BOOST_AUTO_TEST_CASE( ARouteBranchesAtAPad )
{
    PCB_TRACK* branch = addTrack( m_net, VECTOR2I( mm( 20 ), 0 ), VECTOR2I( mm( 20 ), mm( 8 ) ) );
    m_board.BuildConnectivity();

    m_tool->AddItemToSel( m_run1, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );

    std::set<PCB_TRACK*> expected = connection();
    expected.insert( branch );
    BOOST_CHECK( selectedTracks() == expected );
}


BOOST_AUTO_TEST_CASE( ATrackWhichEndsInsideAPadOffItsCentreContinuesThePadsRoute )
{
    // the track on from pad C begins inside it, off its centre
    PCB_TRACK* onFromC = addTrack( m_net, VECTOR2I( mm( 30.3 ), mm( 0.3 ) ), VECTOR2I( mm( 40 ), mm( 0.3 ) ) );
    m_board.BuildConnectivity();

    m_tool->AddItemToSel( m_run1, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( onFromC->IsSelected() );
}


BOOST_AUTO_TEST_CASE( PadsWhichTheFilterLeavesOutDoNotEndTheRoute )
{
    m_tool->GetFilter().pads = false;
    m_tool->AddItemToSel( m_run1, true );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == connection() );

    // with no pad to add and no pour, the next press goes back
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_run1 } ) );
}


BOOST_AUTO_TEST_CASE( ARouteWhichFormsALoopIsTakenOnce )
{
    // round from the stub's far end back to the start of the route
    PCB_TRACK* across = addTrack( m_net, VECTOR2I( mm( 10 ), mm( 10 ) ), VECTOR2I( 0, mm( 10 ) ) );
    PCB_TRACK* up = addTrack( m_net, VECTOR2I( 0, mm( 10 ) ), VECTOR2I( 0, 0 ) );
    m_board.BuildConnectivity();

    m_tool->AddItemToSel( m_stub, true );
    BOOST_CHECK( m_tool->SelectNextConnected() );

    std::set<PCB_TRACK*> expected = connection();
    expected.insert( across );
    expected.insert( up );
    BOOST_CHECK( selectedTracks() == expected );

    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( m_tool->SelectNextConnected() );
    BOOST_CHECK( selectedTracks() == std::set<PCB_TRACK*>( { m_stub } ) );
}


BOOST_AUTO_TEST_SUITE_END()
