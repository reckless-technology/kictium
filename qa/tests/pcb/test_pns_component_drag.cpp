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
 * @file test_pns_component_drag.cpp
 *
 * A component drag (PNS::COMPONENT_DRAGGER) keeps every one of the component's own tracks. A row of evenly spaced
 * pads joined pad to pad on one net, dragged along the row by a whole number of pitches, puts each moved track where
 * another one still sits; none may be taken for a redundant copy and dropped.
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
#include <router/pns_arc.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <array>
#include <memory>
#include <set>
#include <vector>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


constexpr int    PADS = 6;
constexpr double PITCH = 2.0;


/// A track's copper: its two ends in a fixed order, then the middle of an arc (the middle of a segment's chord)
using TRACK_SHAPE = std::array<long long, 6>;


TRACK_SHAPE shapeOf( VECTOR2I aStart, const VECTOR2I& aMid, VECTOR2I aEnd )
{
    if( aEnd.x < aStart.x || ( aEnd.x == aStart.x && aEnd.y < aStart.y ) )
        std::swap( aStart, aEnd );

    return { aStart.x, aStart.y, aEnd.x, aEnd.y, aMid.x, aMid.y };
}


/**
 * One footprint with a row of #PADS pads along x, #PITCH apart, all on one net, each joined to the next by a track:
 * a straight one, or an arc bulging up.
 */
struct COMPONENT_DRAG_FIXTURE
{
    explicit COMPONENT_DRAG_FIXTURE( bool aArcs ) :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_component_drag.kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) );
        }

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( m_rulesFile );

        m_net = new NETINFO_ITEM( &m_board, wxS( "A" ), 1 );
        m_board.Add( m_net );

        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( padPosition( 0 ) );
        m_board.Add( footprint );

        for( int ii = 0; ii < PADS; ii++ )
        {
            PAD* pad = new PAD( footprint );
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
            pad->SetSize( F_Cu, VECTOR2I( mm( 0.6 ), mm( 0.6 ) ) );
            pad->SetLayerSet( PAD::SMDMask() );
            pad->SetNet( m_net );
            pad->SetPosition( padPosition( ii ) );
            footprint->Add( pad );
            m_pads.push_back( pad );
        }

        for( int ii = 0; ii + 1 < PADS; ii++ )
        {
            const VECTOR2I start = padPosition( ii );
            const VECTOR2I end = padPosition( ii + 1 );
            PCB_TRACK*     track = nullptr;

            if( aArcs )
            {
                PCB_ARC* arc = new PCB_ARC( &m_board );
                arc->SetMid( ( start + end ) / 2 + VECTOR2I( 0, -mm( PITCH / 4 ) ) );
                track = arc;
            }
            else
            {
                track = new PCB_TRACK( &m_board );
            }

            track->SetStart( start );
            track->SetEnd( end );
            track->SetWidth( mm( 0.25 ) );
            track->SetLayer( F_Cu );
            track->SetNet( m_net );
            m_board.Add( track );
        }

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    ~COMPONENT_DRAG_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    static VECTOR2I padPosition( int aIndex ) { return VECTOR2I( mm( 10 + PITCH * aIndex ), mm( 20 ) ); }

    /// The tracks in the router's world, segments and arcs, in a fixed order
    std::vector<TRACK_SHAPE> tracks() const
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( m_net, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
        std::vector<TRACK_SHAPE> shapes;

        for( const PNS::ITEM* item : items )
        {
            if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
            {
                shapes.push_back( shapeOf( segment->Seg().A, segment->Seg().Center(), segment->Seg().B ) );
            }
            else if( const PNS::ARC* arc = dynamic_cast<const PNS::ARC*>( item ) )
            {
                shapes.push_back( shapeOf( arc->CArc().GetP0(), arc->CArc().GetArcMid(), arc->CArc().GetP1() ) );
            }
        }

        std::sort( shapes.begin(), shapes.end() );
        return shapes;
    }

    /**
     * Drag the whole component by its first pad through each of @a aOffsets in turn, and put it down at the last.
     *
     * @return whether the drag started and was put down
     */
    bool drag( const std::vector<VECTOR2I>& aOffsets )
    {
        PNS::ITEM_SET items;

        for( PAD* pad : m_pads )
            items.Add( m_router.GetWorld()->FindItemByParent( pad ) );

        const VECTOR2I grab = padPosition( 0 );

        if( !m_router.StartDragging( grab, items, PNS::DM_ANY ) )
            return false;

        for( const VECTOR2I& offset : aOffsets )
            m_router.Move( grab + offset, nullptr );

        const bool isPutDown = m_router.FixRoute( grab + aOffsets.back(), nullptr, false, false );

        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        return isPutDown;
    }

    SETTINGS_MANAGER      m_settingsManager;
    BOARD                 m_board;
    wxFileName            m_rulesFile;
    PNS_KICAD_IFACE_BASE  m_iface;
    PNS::ROUTING_SETTINGS m_settings;
    PNS::ROUTER           m_router;
    NETINFO_ITEM*         m_net = nullptr;
    std::vector<PAD*>     m_pads;
};


/**
 * Drag a fresh component through each list of offsets and compare the tracks left with the ones it had, moved by the
 * last offset.
 */
void checkDrags( bool aArcs )
{
    const VECTOR2I pitch( mm( PITCH ), 0 );

    const struct
    {
        std::vector<VECTOR2I> offsets;
        const char*           name;
    } drags[] = {
        { { pitch }, "one pitch right" },
        { { -pitch }, "one pitch left" },
        { { pitch * 2 }, "two pitches right" },
        { { -pitch * 2 }, "two pitches left" },
        { { pitch / 2, VECTOR2I( mm( 0.3 ), mm( 1 ) ), pitch }, "one pitch right in three steps" },
        { { -pitch / 2, VECTOR2I( -mm( 0.3 ), mm( 1 ) ), -pitch }, "one pitch left in three steps" },
        { { pitch / 2 }, "half a pitch, where no track lands on another" },
    };

    for( const auto& drag : drags )
    {
        BOOST_TEST_CONTEXT( ( aArcs ? "arcs, " : "straight tracks, " ) << drag.name )
        {
            COMPONENT_DRAG_FIXTURE         fixture( aArcs );
            const std::vector<TRACK_SHAPE> before = fixture.tracks();
            BOOST_REQUIRE_EQUAL( before.size(), static_cast<size_t>( PADS - 1 ) );

            std::vector<TRACK_SHAPE> expected = before;

            for( TRACK_SHAPE& shape : expected )
            {
                for( size_t ii = 0; ii < shape.size(); ii += 2 )
                {
                    shape[ii] += drag.offsets.back().x;
                    shape[ii + 1] += drag.offsets.back().y;
                }
            }

            BOOST_CHECK( fixture.drag( drag.offsets ) );

            const std::vector<TRACK_SHAPE> after = fixture.tracks();

            BOOST_CHECK_EQUAL( after.size(), expected.size() );
            BOOST_CHECK_MESSAGE( after == expected, "the tracks are not the component's own, moved" );
        }
    }
}
} // namespace


BOOST_AUTO_TEST_SUITE( PnsComponentDrag )


BOOST_AUTO_TEST_CASE( ADragByAPitchKeepsEveryStraightTrack )
{
    checkDrags( false );
}


BOOST_AUTO_TEST_CASE( ADragByAPitchKeepsEveryArc )
{
    checkDrags( true );
}


BOOST_AUTO_TEST_SUITE_END()
