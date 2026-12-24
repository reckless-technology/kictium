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
 * @file test_pns_multi_drag_connectivity.cpp
 *
 * Two tracks of different nets dragged together (PNS::MULTI_DRAGGER) never lose copper: whatever a click puts down
 * connects the same pads as before the drag, or nothing is put down. The pair is laid at four spacings (overlapping,
 * closer than the clearance, closer only at one end, clear of it), dragged by the middle of its segments (both ends
 * on pads) and by its free ends (a corner drag), in each router mode, to many places.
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
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <sstream>
#include <utility>
#include <vector>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// How the pair is dragged: by the middle of its segments, or by its free ends
enum class GRAB
{
    MIDDLE,
    FREE_ENDS
};


/**
 * Two tracks of nets A and B along x from 5 to 35 mm, @a aSpacing apart center to center at the start and
 * @a aEndSpacing at the end, 0.25 mm wide, with a 0.2 mm clearance. Each starts on a pad; for a drag by the middle
 * each ends on a pad as well, and for a drag by the free ends it ends in free space.
 */
struct MULTI_DRAG_FIXTURE
{
    MULTI_DRAG_FIXTURE( double aSpacing, double aEndSpacing, GRAB aGrab ) :
            m_settings( nullptr, "" ),
            m_grab( aGrab )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_multi_drag_connectivity.kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) );
        }

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( m_rulesFile );

        for( int side = 0; side < 2; side++ )
        {
            NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, side ? wxS( "B" ) : wxS( "A" ), side + 1 );
            m_board.Add( net );

            const int y = mm( 20 + aSpacing * side );
            const int endY = mm( 20 + aEndSpacing * side );
            m_pads.push_back( { VECTOR2I( mm( 5 ), y ) } );
            addPad( VECTOR2I( mm( 5 ), y ), net );

            if( aGrab == GRAB::MIDDLE )
            {
                m_pads.back().push_back( VECTOR2I( mm( 35 ), endY ) );
                addPad( VECTOR2I( mm( 35 ), endY ), net );
            }

            PCB_TRACK* track = new PCB_TRACK( &m_board );
            track->SetStart( VECTOR2I( mm( 5 ), y ) );
            track->SetEnd( VECTOR2I( mm( 35 ), endY ) );
            track->SetWidth( mm( 0.25 ) );
            track->SetLayer( F_Cu );
            track->SetNet( net );
            m_board.Add( track );
            m_tracks.push_back( track );
            m_nets.push_back( net );
        }

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
    }

    ~MULTI_DRAG_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    void addPad( const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
        pad->SetSize( F_Cu, VECTOR2I( mm( 0.3 ), mm( 0.3 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
    }

    /// Where the drag takes hold: the middle of the first track, or its free end
    VECTOR2I grabPoint() const
    {
        return m_grab == GRAB::MIDDLE ? VECTOR2I( mm( 20 ), mm( 20 ) ) : VECTOR2I( mm( 35 ), mm( 20 ) );
    }

    /// The net's copper in the router's world: its tracks as segments between their end points
    std::vector<SEG> copperOf( NETINFO_ITEM* aNet ) const
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( aNet, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
        std::vector<SEG> copper;

        for( const PNS::ITEM* item : items )
        {
            if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
                copper.push_back( segment->Seg() );
            else if( const PNS::ARC* arc = dynamic_cast<const PNS::ARC*>( item ) )
                copper.push_back( SEG( arc->Anchor( 0 ), arc->Anchor( 1 ) ) );
        }

        return copper;
    }

    /**
     * Whether the net's copper joins its pads: every pad is an end of a track, and all of them are one piece of copper
     * (tracks joined end to end).
     */
    bool joinsItsPads( int aSide ) const
    {
        const std::vector<SEG>                         copper = copperOf( m_nets[aSide] );
        std::map<std::pair<long long, long long>, int> component;

        auto key = []( const VECTOR2I& aPoint )
        {
            return std::make_pair( static_cast<long long>( aPoint.x ), static_cast<long long>( aPoint.y ) );
        };

        // Union of track ends: a plain relabeling, which a handful of segments makes cheap
        for( size_t ii = 0; ii < copper.size(); ii++ )
        {
            const int a = component.count( key( copper[ii].A ) ) ? component[key( copper[ii].A )] : -1;
            const int b = component.count( key( copper[ii].B ) ) ? component[key( copper[ii].B )] : -1;
            const int id = a >= 0 ? a : ( b >= 0 ? b : static_cast<int>( ii ) );

            for( auto& [point, label] : component )
            {
                if( label == a || label == b )
                    label = id;
            }

            component[key( copper[ii].A )] = id;
            component[key( copper[ii].B )] = id;
        }

        std::set<int> pieces;

        for( const VECTOR2I& pad : m_pads[aSide] )
        {
            if( !component.count( key( pad ) ) )
                return false;

            pieces.insert( component[key( pad )] );
        }

        return pieces.size() == 1;
    }

    long long lengthOf( int aSide ) const
    {
        long long length = 0;

        for( const SEG& seg : copperOf( m_nets[aSide] ) )
            length += seg.Length();

        return length;
    }

    SETTINGS_MANAGER                   m_settingsManager;
    BOARD                              m_board;
    wxFileName                         m_rulesFile;
    PNS_KICAD_IFACE_BASE               m_iface;
    PNS::ROUTING_SETTINGS              m_settings;
    PNS::ROUTER                        m_router;
    GRAB                               m_grab;
    std::vector<PCB_TRACK*>            m_tracks;
    std::vector<NETINFO_ITEM*>         m_nets;
    std::vector<std::vector<VECTOR2I>> m_pads;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PnsMultiDragConnectivity )


/**
 * Whatever a click puts down connects the same pads as before the drag, or nothing is put down; and nothing put down
 * leaves a net with less copper than a dragged track's own length.
 */
BOOST_AUTO_TEST_CASE( ADragOfTwoTracksPutsDownConnectedCopperOrNothing )
{
    const struct
    {
        PNS::PNS_MODE mode;
        bool          areViolationsAllowed;
        const char*   name;
    } modes[] = { { PNS::RM_MarkObstacles, false, "highlight" },
                  { PNS::RM_MarkObstacles, true, "highlight, violations allowed" },
                  { PNS::RM_Shove, false, "shove" },
                  { PNS::RM_Walkaround, false, "walk around" } };

    const struct
    {
        double      spacing;
        double      endSpacing;
        const char* name;
    } spacings[] = { { 0.2, 0.2, "overlapping" },
                     { 0.35, 0.35, "closer than the clearance" },
                     { 1.0, 0.35, "closer than the clearance at the end only" },
                     { 1.0, 1.0, "clear" } };

    std::ostringstream summary;

    for( GRAB grab : { GRAB::MIDDLE, GRAB::FREE_ENDS } )
    {
        for( const auto& spacing : spacings )
        {
            for( const auto& mode : modes )
            {
                int drags = 0, putDown = 0, broken = 0;

                for( int dx : { -3, 0, 2 } )
                {
                    for( int dy : { -4, -1, 1, 3, 6 } )
                    {
                        MULTI_DRAG_FIXTURE fixture( spacing.spacing, spacing.endSpacing, grab );
                        fixture.m_settings.SetMode( mode.mode );
                        fixture.m_settings.SetAllowDRCViolations( mode.areViolationsAllowed );
                        fixture.m_router.ClearWorld();
                        fixture.m_router.SyncWorld();

                        PNS::ITEM_SET items;

                        for( PCB_TRACK* track : fixture.m_tracks )
                            items.Add( fixture.m_router.GetWorld()->FindItemByParent( track ) );

                        const long long before[2] = { fixture.lengthOf( 0 ), fixture.lengthOf( 1 ) };
                        const bool      wasJoined = fixture.joinsItsPads( 0 ) && fixture.joinsItsPads( 1 );

                        // A drag that does not start proves nothing, so it fails here
                        if( !fixture.m_router.StartDragging( fixture.grabPoint(), items, PNS::DM_ANY ) )
                        {
                            BOOST_ERROR( "the drag did not start" );
                            continue;
                        }

                        const VECTOR2I point = fixture.grabPoint() + VECTOR2I( mm( dx ), mm( dy ) );
                        fixture.m_router.Move( point, nullptr );

                        const bool isPutDown = fixture.m_router.FixRoute( point, nullptr, false, false );

                        if( fixture.m_router.RoutingInProgress() )
                            fixture.m_router.StopRouting();

                        drags++;
                        putDown += isPutDown;

                        const long long after[2] = { fixture.lengthOf( 0 ), fixture.lengthOf( 1 ) };
                        const bool      isJoined = fixture.joinsItsPads( 0 ) && fixture.joinsItsPads( 1 );

                        // A free end may be trimmed; the copper from the pad on stays, and never goes to nothing
                        const bool isWhole =
                                grab == GRAB::MIDDLE ? isJoined : ( isJoined && after[0] > 0 && after[1] > 0 );

                        BOOST_TEST_CONTEXT( "dragged by " << ( grab == GRAB::MIDDLE ? "the middle" : "the free ends" )
                                                          << ", " << spacing.name << ", " << mode.name << ", moved "
                                                          << dx << "," << dy << " mm: put down " << isPutDown
                                                          << ", lengths " << before[0] << "," << before[1] << " -> "
                                                          << after[0] << "," << after[1] )
                        {
                            BOOST_CHECK( wasJoined );
                            BOOST_CHECK( isWhole );
                        }

                        broken += !isWhole;
                    }
                }

                const std::string row = std::string( grab == GRAB::MIDDLE ? "middle" : "free ends" ) + ", "
                                        + spacing.name + ", " + mode.name;

                summary << row << ": " << drags << " drags, " << putDown << " put down, " << broken << " lost copper\n";

                // Every place was dragged, and a pair that may go down does at every place, so that a dragger
                // refusing everything could not pass
                BOOST_CHECK_MESSAGE( drags == 15, row << ": " << drags << " of 15 drags ran" );

                const bool isClear = spacing.spacing == spacing.endSpacing && spacing.spacing >= 1.0;

                if( isClear || mode.areViolationsAllowed )
                    BOOST_CHECK_MESSAGE( putDown == drags, row << ": " << putDown << " of " << drags << " put down" );
            }
        }
    }

    BOOST_TEST_MESSAGE( summary.str() );
}


BOOST_AUTO_TEST_SUITE_END()
