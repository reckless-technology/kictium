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
 * Retrace Selected (R8, #522): ROUTER::RetraceSegments lays the given segments again at the width the rules give
 * them now, shoving neighbors, in one commit; what it cannot make legal it leaves, and lists.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <router/pns_conflict_mode.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_via.h>
#include <zone.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <utility>
#include <vector>


namespace
{

int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// The router's interface as the tests have it, counting its commits: one undo step is one commit
class COUNTING_IFACE : public PNS_KICAD_IFACE_BASE
{
public:
    void Commit() override { m_commits++; }

    int m_commits = 0;
};


/// What a segment of the router's world is: its ends, width, layer and net
using SEGMENT_STATE = std::tuple<VECTOR2I, VECTOR2I, int, int, int>;


struct RETRACE_FIXTURE
{
    RETRACE_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );
        bds.m_NetSettings->GetDefaultNetclass()->SetTrackWidth( mm( 0.4 ) );
        bds.m_TrackMinWidth = mm( 0.1 );

        m_net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( m_net );
        m_other = new NETINFO_ITEM( &m_board, wxT( "OTHER" ), 2 );
        m_board.Add( m_other );

        m_rulesFile = wxFileName( wxFileName::CreateTempFileName( wxS( "pns_retrace" ) ) );
        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
    }

    ~RETRACE_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    PCB_TRACK* addTrack( NETINFO_ITEM* aNet, const VECTOR2I& aStart, const VECTOR2I& aEnd, double aWidthMm,
                         PCB_LAYER_ID aLayer = F_Cu )
    {
        PCB_TRACK* track = new PCB_TRACK( &m_board );
        track->SetLayer( aLayer );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( mm( aWidthMm ) );
        track->SetNet( aNet );
        m_board.Add( track );
        return track;
    }

    /// Compile @a aRules (the body of a rules file), as the rules editor's OK does; empty for the netclasses alone
    void setRules( const wxString& aRules )
    {
        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) + aRules );
        }

        m_board.GetDesignSettings().m_DRCEngine->InitEngine( m_rulesFile );
    }

    void syncWorld()
    {
        if( !m_isRulesSet )
            setRules( wxEmptyString );

        m_board.BuildConnectivity();
        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        PNS::SetConflictMode( m_settings, PNS::CONFLICT_MODE::SHOVE );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    PNS::LINKED_ITEM* item( PCB_TRACK* aTrack )
    {
        PNS::ITEM* found = m_router.GetWorld()->FindItemByParent( aTrack );
        BOOST_REQUIRE( found );
        return static_cast<PNS::LINKED_ITEM*>( found );
    }

    PNS::RETRACE_RESULT retrace( const std::vector<PCB_TRACK*>& aTracks )
    {
        std::vector<PNS::LINKED_ITEM*> segments;

        for( PCB_TRACK* track : aTracks )
            segments.push_back( item( track ) );

        return m_router.RetraceSegments( segments );
    }

    /// Every segment in the router's world, so a refusal can be checked to have changed nothing
    std::multiset<SEGMENT_STATE> worldState()
    {
        std::multiset<SEGMENT_STATE> state;
        std::set<PNS::ITEM*>         items;

        for( NETINFO_ITEM* net : m_board.GetNetInfo() )
            m_router.GetWorld()->AllItemsInNet( net, items, PNS::ITEM::SEGMENT_T );

        for( PNS::ITEM* each : items )
        {
            const PNS::SEGMENT* segment = static_cast<const PNS::SEGMENT*>( each );
            state.insert( { segment->Seg().A, segment->Seg().B, segment->Width(), segment->Layer(),
                            static_cast<NETINFO_ITEM*>( segment->Net() )->GetNetCode() } );
        }

        return state;
    }

    /// The widths of the net's segments in the world, by the x of their start (the tests lay them left to right)
    std::map<int, int> widthsByStartX( NETINFO_ITEM* aNet )
    {
        std::map<int, int>   widths;
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( aNet, items, PNS::ITEM::SEGMENT_T );

        for( PNS::ITEM* each : items )
        {
            const PNS::SEGMENT* segment = static_cast<const PNS::SEGMENT*>( each );
            widths[std::min( segment->Seg().A.x, segment->Seg().B.x )] = segment->Width();
        }

        return widths;
    }

    /// Whether any segment in the world collides with another net's copper under the rules
    bool isAnyColliding()
    {
        std::set<PNS::ITEM*> items;

        for( NETINFO_ITEM* net : m_board.GetNetInfo() )
            m_router.GetWorld()->AllItemsInNet( net, items );

        for( PNS::ITEM* each : items )
        {
            if( m_router.GetWorld()->CheckColliding( each ) )
                return true;
        }

        return false;
    }

    /// The net's segment ends in the world that meet neither another of its segments nor one of its vias: a connected
    /// track has two, or one when it ends on a via
    int danglingEnds( NETINFO_ITEM* aNet )
    {
        std::map<std::pair<int, int>, int> ends;
        std::set<PNS::ITEM*>               items;
        m_router.GetWorld()->AllItemsInNet( aNet, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::VIA_T );

        for( PNS::ITEM* each : items )
        {
            if( each->OfKind( PNS::ITEM::VIA_T ) )
            {
                const VECTOR2I& at = static_cast<const PNS::VIA*>( each )->Pos();
                ends[{ at.x, at.y }] += 2; // a via joins whatever ends on it
                continue;
            }

            const SEG& seg = static_cast<const PNS::SEGMENT*>( each )->Seg();
            ends[{ seg.A.x, seg.A.y }]++;
            ends[{ seg.B.x, seg.B.y }]++;
        }

        return static_cast<int>( std::count_if( ends.begin(), ends.end(),
                                                []( const auto& aEnd )
                                                {
                                                    return aEnd.second == 1;
                                                } ) );
    }

    BOARD                 m_board;
    NETINFO_ITEM*         m_net = nullptr;
    NETINFO_ITEM*         m_other = nullptr;
    wxFileName            m_rulesFile;
    bool                  m_isRulesSet = false;
    COUNTING_IFACE        m_iface;
    PNS::ROUTER           m_router;
    PNS::ROUTING_SETTINGS m_settings;
};

} // namespace


using REFUSAL = PNS::RETRACE_RESULT::REFUSAL;


BOOST_FIXTURE_TEST_SUITE( PnsRetrace, RETRACE_FIXTURE )


// The netclass gives 0.4 mm: a 0.2 mm track of two segments is laid again at 0.4 mm, in one commit
BOOST_AUTO_TEST_CASE( WidensToTheRuleWidthInOneCommit )
{
    PCB_TRACK* first = addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    PCB_TRACK* second = addTrack( m_net, { mm( 10 ), 0 }, { mm( 20 ), mm( 5 ) }, 0.2 );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { first, second } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 1 );
    BOOST_CHECK( result.refused.empty() );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );

    for( const auto& [x, width] : widthsByStartX( m_net ) )
        BOOST_CHECK_EQUAL( width, mm( 0.4 ) );
}


// A rule narrower than the track narrows it: "the width the rules give them now", either way
BOOST_AUTO_TEST_CASE( NarrowsToo )
{
    PCB_TRACK* track = addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.8 );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { track } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 1 );
    BOOST_CHECK_EQUAL( widthsByStartX( m_net ).at( 0 ), mm( 0.4 ) );
}


// A neighbor that the wider track would reach is shoved away, and nothing ends up colliding
BOOST_AUTO_TEST_CASE( ShovesANeighborItWouldReach )
{
    // Centers 0.45 mm apart: legal at 0.2 mm each with a 0.2 mm clearance, not with 0.4 mm
    PCB_TRACK* track = addTrack( m_net, { 0, 0 }, { mm( 20 ), 0 }, 0.2 );
    PCB_TRACK* neighbor = addTrack( m_other, { mm( 5 ), mm( 0.45 ) }, { mm( 15 ), mm( 0.45 ) }, 0.2 );
    syncWorld();
    BOOST_REQUIRE( !isAnyColliding() );

    PNS::RETRACE_RESULT result = retrace( { track } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 1 );
    BOOST_CHECK( result.refused.empty() );
    BOOST_CHECK_EQUAL( widthsByStartX( m_net ).at( 0 ), mm( 0.4 ) );
    BOOST_CHECK( !isAnyColliding() );

    // The neighbor moved: it is no longer the straight segment it was
    std::set<PNS::ITEM*> others;
    m_router.GetWorld()->AllItemsInNet( m_other, others, PNS::ITEM::SEGMENT_T );
    bool isWhereItWas = false;

    for( PNS::ITEM* each : others )
    {
        const SEG& seg = static_cast<PNS::SEGMENT*>( each )->Seg();
        isWhereItWas |= seg.A == neighbor->GetStart() && seg.B == neighbor->GetEnd();
    }

    BOOST_CHECK( !isWhereItWas );
}


// A locked neighbor is never pushed: the run is refused and listed, and nothing on the board changes
BOOST_AUTO_TEST_CASE( ALockedNeighborIsNeverPushed )
{
    PCB_TRACK* track = addTrack( m_net, { 0, 0 }, { mm( 20 ), 0 }, 0.2 );
    PCB_TRACK* neighbor = addTrack( m_other, { mm( 5 ), mm( 0.45 ) }, { mm( 15 ), mm( 0.45 ) }, 0.2 );
    neighbor->SetLocked( true );
    syncWorld();

    const std::multiset<SEGMENT_STATE> before = worldState();
    PNS::RETRACE_RESULT                result = retrace( { track } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 0 );
    BOOST_REQUIRE_EQUAL( result.refused.size(), 1u );
    BOOST_CHECK( result.refused.front() == std::make_pair( static_cast<BOARD_ITEM*>( track ), REFUSAL::NO_ROOM ) );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
    BOOST_CHECK( worldState() == before );
}


// A refusal after another run was kept: the kept run is committed, and the refused one leaves no trace, not even a
// shove that got part of the way
BOOST_AUTO_TEST_CASE( ARefusalLeavesEverythingElseAsTheKeptRunsMadeIt )
{
    PCB_TRACK* free = addTrack( m_net, { 0, mm( 10 ) }, { mm( 20 ), mm( 10 ) }, 0.2 );
    PCB_TRACK* blocked = addTrack( m_net, { 0, 0 }, { mm( 20 ), 0 }, 0.2 );

    // Between the blocked track and a locked track on the other side, a neighbor that a shove could push only part
    // of the way: widened to 0.4 mm, the track needs it at 0.5 mm or more, and the wall holds it at 0.4 mm or less
    PCB_TRACK* between = addTrack( m_other, { mm( 5 ), mm( 0.4 ) }, { mm( 15 ), mm( 0.4 ) }, 0.2 );
    // The wall is on a net of its own: copper of one net needs no clearance, so a shove could lay the neighbor on it
    NETINFO_ITEM* wallNet = new NETINFO_ITEM( &m_board, wxT( "WALL" ), 3 );
    m_board.Add( wallNet );
    PCB_TRACK* wall = addTrack( wallNet, { 0, mm( 0.8 ) }, { mm( 20 ), mm( 0.8 ) }, 0.2 );
    wall->SetLocked( true );
    syncWorld();
    BOOST_REQUIRE( !isAnyColliding() );

    PNS::RETRACE_RESULT result = retrace( { free, blocked } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 1 );
    BOOST_REQUIRE_EQUAL( result.refused.size(), 1u );
    BOOST_CHECK( result.refused.front() == std::make_pair( static_cast<BOARD_ITEM*>( blocked ), REFUSAL::NO_ROOM ) );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );

    // Everything but the free track is as it was: the blocked track, the neighbor between and the wall
    std::multiset<SEGMENT_STATE> expected;
    expected.insert( { blocked->GetStart(), blocked->GetEnd(), mm( 0.2 ), item( blocked )->Layer(), 1 } );
    expected.insert( { between->GetStart(), between->GetEnd(), mm( 0.2 ), item( blocked )->Layer(), 2 } );
    expected.insert( { wall->GetStart(), wall->GetEnd(), mm( 0.2 ), item( blocked )->Layer(), 3 } );
    expected.insert( { free->GetStart(), free->GetEnd(), mm( 0.4 ), item( blocked )->Layer(), 1 } );
    BOOST_CHECK( worldState() == expected );
}


// A locked track given to it is refused and listed, and left as it is
BOOST_AUTO_TEST_CASE( ALockedTrackIsRefused )
{
    PCB_TRACK* track = addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    track->SetLocked( true );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { track } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 0 );
    BOOST_REQUIRE_EQUAL( result.refused.size(), 1u );
    BOOST_CHECK( result.refused.front() == std::make_pair( static_cast<BOARD_ITEM*>( track ), REFUSAL::LOCKED ) );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
    BOOST_CHECK_EQUAL( widthsByStartX( m_net ).at( 0 ), mm( 0.2 ) );
}


// A locked segment inside a given line is refused, and the rest of the line is retraced without it
BOOST_AUTO_TEST_CASE( ALockedSegmentInALineIsRefusedAndTheRestRetraced )
{
    PCB_TRACK* free = addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    PCB_TRACK* locked = addTrack( m_net, { mm( 10 ), 0 }, { mm( 20 ), mm( 5 ) }, 0.2 );
    locked->SetLocked( true );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { free, locked } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 1 );
    BOOST_REQUIRE_EQUAL( result.refused.size(), 1u );
    BOOST_CHECK( result.refused.front() == std::make_pair( static_cast<BOARD_ITEM*>( locked ), REFUSAL::LOCKED ) );

    const std::map<int, int> widths = widthsByStartX( m_net );
    BOOST_CHECK_EQUAL( widths.at( 0 ), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( widths.at( mm( 10 ) ), mm( 0.2 ) );
}


// A differential pair's member is refused: its gap is the pair's, and laying one member alone would break it
BOOST_AUTO_TEST_CASE( APairMemberIsRefused )
{
    NETINFO_ITEM* positive = new NETINFO_ITEM( &m_board, wxT( "D_P" ), 4 );
    NETINFO_ITEM* negative = new NETINFO_ITEM( &m_board, wxT( "D_N" ), 5 );
    m_board.Add( positive );
    m_board.Add( negative );

    PCB_TRACK* member = addTrack( positive, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    addTrack( negative, { 0, mm( 0.4 ) }, { mm( 10 ), mm( 0.4 ) }, 0.2 );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { member } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 0 );
    BOOST_REQUIRE_EQUAL( result.refused.size(), 1u );
    BOOST_CHECK( result.refused.front() == std::make_pair( static_cast<BOARD_ITEM*>( member ), REFUSAL::PAIR_MEMBER ) );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
}


// Singles and a pair's member selected together: the singles are retraced in one commit, the member is listed
BOOST_AUTO_TEST_CASE( SinglesAreRetracedBesideARefusedPairMember )
{
    NETINFO_ITEM* positive = new NETINFO_ITEM( &m_board, wxT( "D_P" ), 4 );
    NETINFO_ITEM* negative = new NETINFO_ITEM( &m_board, wxT( "D_N" ), 5 );
    m_board.Add( positive );
    m_board.Add( negative );

    PCB_TRACK* first = addTrack( m_net, { 0, mm( 10 ) }, { mm( 10 ), mm( 10 ) }, 0.2 );
    PCB_TRACK* second = addTrack( m_other, { 0, mm( 20 ) }, { mm( 10 ), mm( 20 ) }, 0.2 );
    PCB_TRACK* member = addTrack( positive, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    addTrack( negative, { 0, mm( 0.4 ) }, { mm( 10 ), mm( 0.4 ) }, 0.2 );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { first, member, second } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 2 );
    BOOST_REQUIRE_EQUAL( result.refused.size(), 1u );
    BOOST_CHECK( result.refused.front() == std::make_pair( static_cast<BOARD_ITEM*>( member ), REFUSAL::PAIR_MEMBER ) );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );
    BOOST_CHECK_EQUAL( item( first )->Width(), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( item( second )->Width(), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( item( member )->Width(), mm( 0.2 ) );
}


// Only the given segments change: the middle of three is widened, the two either side keep their width
BOOST_AUTO_TEST_CASE( OnlyTheGivenSegmentsChange )
{
    addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    PCB_TRACK* middle = addTrack( m_net, { mm( 10 ), 0 }, { mm( 20 ), mm( 5 ) }, 0.2 );
    addTrack( m_net, { mm( 20 ), mm( 5 ) }, { mm( 30 ), mm( 5 ) }, 0.2 );
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { middle } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 1 );

    const std::map<int, int> widths = widthsByStartX( m_net );
    BOOST_CHECK_EQUAL( widths.at( 0 ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( widths.at( mm( 10 ) ), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( widths.at( mm( 20 ) ), mm( 0.2 ) );
}


// A rule area along one line gives its part another width: each part gets its own
BOOST_AUTO_TEST_CASE( EachPartOfALineTakesItsAreasWidth )
{
    ZONE* area = new ZONE( &m_board );
    area->SetIsRuleArea( true );
    area->SetZoneName( wxS( "WIDE" ) );

    // An area for a rule only: it keeps nothing out
    area->SetDoNotAllowZoneFills( false );
    area->SetDoNotAllowVias( false );
    area->SetDoNotAllowTracks( false );
    area->SetDoNotAllowPads( false );
    area->SetDoNotAllowFootprints( false );
    area->SetLayerSet( LSET( { F_Cu } ) );
    area->AppendCorner( { mm( 9 ), mm( -2 ) }, -1 );
    area->AppendCorner( { mm( 21 ), mm( -2 ) }, -1 );
    area->AppendCorner( { mm( 21 ), mm( 2 ) }, -1 );
    area->AppendCorner( { mm( 9 ), mm( 2 ) }, -1 );
    m_board.Add( area );

    PCB_TRACK* left = addTrack( m_net, { 0, 0 }, { mm( 8 ), 0 }, 0.2 );
    PCB_TRACK* middle = addTrack( m_net, { mm( 8 ), 0 }, { mm( 22 ), 0 }, 0.2 );
    PCB_TRACK* right = addTrack( m_net, { mm( 22 ), 0 }, { mm( 30 ), 0 }, 0.2 );
    setRules( wxS( "(rule wide (condition \"A.intersectsArea('WIDE')\") (constraint track_width (opt 0.6mm)))\n" ) );
    m_isRulesSet = true;
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { left, middle, right } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 3 );

    const std::map<int, int> widths = widthsByStartX( m_net );
    BOOST_CHECK_EQUAL( widths.at( 0 ), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( widths.at( mm( 8 ) ), mm( 0.6 ) );
    BOOST_CHECK_EQUAL( widths.at( mm( 22 ) ), mm( 0.4 ) );
}


// A layer rule: the same selection on two layers takes each layer's width
BOOST_AUTO_TEST_CASE( EachLayerTakesItsWidth )
{
    PCB_TRACK* top = addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.2, F_Cu );
    PCB_TRACK* bottom = addTrack( m_net, { 0, mm( 5 ) }, { mm( 10 ), mm( 5 ) }, 0.2, B_Cu );
    setRules( wxS( "(rule bottom (layer B.Cu) (constraint track_width (opt 0.5mm)))\n" ) );
    m_isRulesSet = true;
    syncWorld();

    PNS::RETRACE_RESULT result = retrace( { top, bottom } );

    BOOST_CHECK_EQUAL( result.retracedRuns, 2 );
    BOOST_CHECK_EQUAL( item( top )->Width(), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( item( bottom )->Width(), mm( 0.5 ) );
}


// At the rule width already, nothing is committed; and a second retrace after a first makes no commit
BOOST_AUTO_TEST_CASE( AtTheWidthAlreadyNothingIsCommitted )
{
    PCB_TRACK* track = addTrack( m_net, { 0, 0 }, { mm( 10 ), 0 }, 0.2 );
    syncWorld();

    retrace( { track } );
    BOOST_REQUIRE_EQUAL( m_iface.m_commits, 1 );

    // The retraced segment is a new router item with the same board item
    PNS::RETRACE_RESULT again = retrace( { track } );

    BOOST_CHECK_EQUAL( again.retracedRuns, 0 );
    BOOST_CHECK_EQUAL( again.unchangedRuns, 1 );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );
}


// Two runs of one line, the second moved by the first's shove: a U of SIG, its base not selected, with an OTHER track
// between its legs. Widening the left leg pushes OTHER into the right leg, which OTHER pushes in turn, so the right
// leg is not where it was when the line was read. Whatever is kept, the track stays one connected track and nothing
// collides; the moved leg is refused as moved, not laid again where it used to be.
BOOST_AUTO_TEST_CASE( ARunMovedByAnEarlierRunOfItsLineIsRefused )
{
    PCB_TRACK* leftLeg = addTrack( m_net, { 0, 0 }, { 0, mm( 10 ) }, 0.2 );
    addTrack( m_net, { 0, mm( 10 ) }, { mm( 1 ), mm( 10 ) }, 0.2 );
    PCB_TRACK* rightLeg = addTrack( m_net, { mm( 1 ), mm( 10 ) }, { mm( 1 ), 0 }, 0.2 );
    addTrack( m_other, { mm( 0.45 ), mm( 2 ) }, { mm( 0.45 ), mm( 8 ) }, 0.2 );
    setRules( wxS( "(rule wide (condition \"A.NetName == 'SIG'\") (constraint track_width (opt 1.0mm)))\n" ) );
    m_isRulesSet = true;
    syncWorld();
    BOOST_REQUIRE( !isAnyColliding() );
    BOOST_REQUIRE_EQUAL( danglingEnds( m_net ), 2 );

    PNS::RETRACE_RESULT result = retrace( { leftLeg, rightLeg } );

    BOOST_TEST_MESSAGE( "retraced runs " << result.retracedRuns << ", refused " << result.refused.size() );

    for( const auto& [boardItem, why] : result.refused )
    {
        BOOST_TEST_MESSAGE( "  refused " << ( boardItem == rightLeg ? "the right leg" : "the left leg" ) << ", reason "
                                         << static_cast<int>( why ) );
    }

    std::set<PNS::ITEM*> laid;
    m_router.GetWorld()->AllItemsInNet( m_net, laid, PNS::ITEM::SEGMENT_T );

    for( PNS::ITEM* each : laid )
    {
        const PNS::SEGMENT* segment = static_cast<const PNS::SEGMENT*>( each );
        BOOST_TEST_MESSAGE( "  SIG " << segment->Seg().A << " to " << segment->Seg().B << ", width "
                                     << segment->Width() );
    }

    BOOST_CHECK_MESSAGE( danglingEnds( m_net ) == 2, "the track is cut: " << danglingEnds( m_net ) << " free ends" );
    BOOST_CHECK( !isAnyColliding() );

    const bool isRightLegMovedRefused =
            std::any_of( result.refused.begin(), result.refused.end(),
                         [&]( const auto& aRefusal )
                         {
                             return aRefusal.first == rightLeg && aRefusal.second == REFUSAL::MOVED;
                         } );

    BOOST_CHECK_MESSAGE( result.retracedRuns == 1 && isRightLegMovedRefused,
                         "the left leg retraced and the right leg refused as moved" );
}


// A run ending on a via of its own net, its widening pushing a neighbor toward that via, which is larger than the
// widened track: whatever the shove does with the via, the run is kept joined to it or refused, and nothing collides.
// The check that a kept run still meets what it met at each end guards this; no case is known that reaches it, since
// the shove keeps a pushed line's ends where they were (ARunMovedByAnEarlierRunOfItsLineIsRefused).
BOOST_AUTO_TEST_CASE( ARunEndingOnAViaStaysJoinedToIt )
{
    PCB_TRACK* track = addTrack( m_net, { 0, 0 }, { 0, mm( 10 ) }, 0.2 );

    PCB_VIA* via = new PCB_VIA( &m_board );
    via->SetPosition( { 0, mm( 10 ) } );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetWidth( PADSTACK::ALL_LAYERS, mm( 2.0 ) );
    via->SetDrill( mm( 1.0 ) );
    via->SetNet( m_net );
    m_board.Add( via );

    addTrack( m_other, { mm( 0.45 ), mm( 2 ) }, { mm( 0.45 ), mm( 8.6 ) }, 0.2 );
    setRules( wxS( "(rule wide (condition \"A.NetName == 'SIG'\") (constraint track_width (opt 1.0mm)))\n" ) );
    m_isRulesSet = true;
    syncWorld();
    BOOST_REQUIRE( !isAnyColliding() );
    BOOST_REQUIRE_EQUAL( danglingEnds( m_net ), 1 );

    PNS::RETRACE_RESULT result = retrace( { track } );

    std::set<PNS::ITEM*> after;
    m_router.GetWorld()->AllItemsInNet( m_net, after, PNS::ITEM::SEGMENT_T | PNS::ITEM::VIA_T );

    BOOST_TEST_MESSAGE( "retraced runs " << result.retracedRuns << ", refused " << result.refused.size() );

    for( const auto& [boardItem, why] : result.refused )
        BOOST_TEST_MESSAGE( "  refused, reason " << static_cast<int>( why ) );

    for( PNS::ITEM* each : after )
    {
        if( each->OfKind( PNS::ITEM::VIA_T ) )
        {
            BOOST_TEST_MESSAGE( "  SIG via at " << static_cast<const PNS::VIA*>( each )->Pos() );
        }
        else
        {
            const PNS::SEGMENT* segment = static_cast<const PNS::SEGMENT*>( each );
            BOOST_TEST_MESSAGE( "  SIG " << segment->Seg().A << " to " << segment->Seg().B << ", width "
                                         << segment->Width() );
        }
    }

    BOOST_CHECK_MESSAGE( danglingEnds( m_net ) == 1, "the track is cut: " << danglingEnds( m_net ) << " free ends" );
    BOOST_CHECK( !isAnyColliding() );
    BOOST_CHECK_EQUAL( result.retracedRuns + static_cast<int>( result.refused.size() ), 1 );
}

BOOST_AUTO_TEST_SUITE_END()
