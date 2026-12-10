/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org website for the version 2 license,
 * or you may write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb_utils/board_test_utils.h>
#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <connectivity/connectivity_data.h>
#include <core/kicad_algo.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>
#include <zone.h>
#include <settings/settings_manager.h>
#include <geometry/shape_poly_set.h>
#include <teardrop/teardrop.h>
#include <tool/tool_manager.h>

#include <algorithm>
#include <map>
#include <vector>


/**
 * The U2 corner of demos/royalblue54L_feather.  The QFN's 3.6 mm exposed pad is held by the GND
 * pour through thermal spokes so it wants no teardrop, but its centre falls in the thermal gap
 * punched for the via underneath it, where the fill reads as absent.
 */
BOOST_AUTO_TEST_CASE( NoTeardropOnZoneConnectedThermalPad )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "teardrop_qfn_thermal_pad_zone", board );
    KI_TEST::FillZones( board.get() );
    board->BuildConnectivity();

    TOOL_MANAGER toolMgr;
    toolMgr.SetEnvironment( board.get(), nullptr, nullptr, nullptr, nullptr );

    KI_TEST::DUMMY_TOOL* dummyTool = new KI_TEST::DUMMY_TOOL();
    toolMgr.RegisterTool( dummyTool );

    BOARD_COMMIT     commit( dummyTool );
    TEARDROP_MANAGER teardropMgr( board.get(), &toolMgr );

    teardropMgr.UpdateTeardrops( commit, nullptr, nullptr, true );

    if( !commit.Empty() )
        commit.Push( wxT( "Add teardrops" ), SKIP_UNDO | SKIP_SET_DIRTY );

    PAD* exposedPad = nullptr;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            // The footprint splits the exposed pad into eleven sub-pads all numbered 33.
            if( footprint->GetReference() == wxT( "U2" ) && pad->GetNumber() == wxT( "33" )
                && pad->GetSize( F_Cu ).x > pcbIUScale.mmToIU( 3.0 ) )
            {
                exposedPad = pad;
            }
        }
    }

    BOOST_REQUIRE( exposedPad );

    SHAPE_POLY_SET padPoly;
    int            teardropsOnPad = 0;

    exposedPad->TransformShapeToPolygon( padPoly, F_Cu, 0, board->GetDesignSettings().m_MaxError, ERROR_INSIDE );

    for( ZONE* zone : board->Zones() )
    {
        if( !zone->IsTeardropArea() || zone->GetFirstLayer() != F_Cu )
            continue;

        SHAPE_POLY_SET overlap = *zone->Outline();
        overlap.BooleanIntersection( padPoly );

        if( !overlap.IsEmpty() )
            teardropsOnPad++;
    }

    BOOST_CHECK_EQUAL( teardropsOnPad, 0 );
}


/**
 * A track lying across a pad of another net is a short.  The teardrop builder pairs a track with every pad
 * connectivity finds it touching, the foreign one included, while the pass that retires stale teardrops asks the
 * teardrop what it is connected to, and a zone connects only to its own net.  A teardrop built across the nets was
 * therefore never retired: each commit that changed the foreign pad added another with the same UUID (#577).  No
 * teardrop may join a track to a pad of another net, and no two zones may share a UUID.
 */
BOOST_AUTO_TEST_CASE( NoTeardropAcrossNets )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "../../../demos/complex_hierarchy/complex_hierarchy", board );
    board->BuildConnectivity();

    TOOL_MANAGER toolMgr;
    toolMgr.SetEnvironment( board.get(), nullptr, nullptr, nullptr, nullptr );

    // The short and its teardrops on the back; the pad's own track on the front, so that what changes the pad moves no
    // copper on the back near the teardrops, as in the edits that found this
    const PCB_LAYER_ID shortLayer = B_Cu;
    const PCB_LAYER_ID ownLayer = F_Cu;

    auto teardropsOfNet = [&]( int aNetCode )
    {
        int count = 0;

        for( ZONE* zone : board->Zones() )
            count += zone->IsTeardropArea() && zone->IsOnLayer( shortLayer ) && zone->GetNetCode() == aNetCode;

        return count;
    };

    auto addTrack = [&]( PAD* aPad, const VECTOR2I& aDirection, NETINFO_ITEM* aNet, int aWidth )
    {
        int        reach = std::max( aPad->GetSize( shortLayer ).x, aPad->GetSize( shortLayer ).y ) * 2;
        PCB_TRACK* track = new PCB_TRACK( board.get() );

        track->SetLayer( shortLayer );
        track->SetNet( aNet );
        track->SetWidth( aWidth );
        track->SetStart( aPad->GetPosition() - aDirection * reach );
        track->SetEnd( aPad->GetPosition() + aDirection * reach );

        BOARD_COMMIT commit( &toolMgr, true, false );
        commit.Add( track );
        commit.Push( wxT( "Add a track" ), SKIP_UNDO | SKIP_SET_DIRTY );
        return track;
    };

    auto removeTrack = [&]( PCB_TRACK* aTrack )
    {
        BOARD_COMMIT commit( &toolMgr, true, false );
        commit.Remove( aTrack );
        commit.Push( wxT( "Remove a track" ), SKIP_UNDO | SKIP_SET_DIRTY );
    };

    // The pad's own net's tracks and pours near it would be foreign copper to a teardrop of another net, and stop
    // one being built: the short needs a pad standing alone on the front
    auto hasOwnCopperNear = [&]( PAD* aPad )
    {
        BOX2I searchArea = aPad->GetBoundingBox();
        searchArea.Inflate( std::max( aPad->GetSize( shortLayer ).x, aPad->GetSize( shortLayer ).y ) * 3 );

        for( PCB_TRACK* track : board->Tracks() )
        {
            if( track->GetNetCode() == aPad->GetNetCode() && track->IsOnLayer( shortLayer )
                && searchArea.Intersects( track->GetBoundingBox() ) )
            {
                return true;
            }
        }

        for( ZONE* zone : board->Zones() )
        {
            if( zone->GetNetCode() == aPad->GetNetCode() && zone->IsOnLayer( shortLayer )
                && searchArea.Intersects( zone->GetBoundingBox() ) )
            {
                return true;
            }
        }

        return false;
    };

    // A width any pad with teardrops can take one at
    int width = pcbIUScale.mmToIU( 0.25 );

    // A pad and a direction where a track of the pad's own net earns a teardrop: there is room for one there
    PAD*     foreignPad = nullptr;
    VECTOR2I direction;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            if( foreignPad || !pad->GetTeardropParams().m_Enabled || pad->GetNetCode() <= 0
                || pad->GetAttribute() != PAD_ATTRIB::PTH || !pad->IsOnLayer( shortLayer )
                || !pad->IsOnLayer( ownLayer ) || hasOwnCopperNear( pad ) )
            {
                continue;
            }

            for( const VECTOR2I& candidate :
                 { VECTOR2I( 1, 0 ), VECTOR2I( 0, 1 ), VECTOR2I( -1, 0 ), VECTOR2I( 0, -1 ) } )
            {
                int        before = teardropsOfNet( pad->GetNetCode() );
                PCB_TRACK* own = addTrack( pad, candidate, pad->GetNet(), width );
                bool       isBuilt = teardropsOfNet( pad->GetNetCode() ) > before;

                removeTrack( own );

                if( isBuilt )
                {
                    foreignPad = pad;
                    direction = candidate;
                    break;
                }
            }
        }
    }

    BOOST_REQUIRE_MESSAGE( foreignPad, "no pad on the board has room for a teardrop" );

    // A net of another track on the front, for the short
    NETINFO_ITEM* otherNet = nullptr;

    for( PCB_TRACK* track : board->Tracks() )
    {
        if( !otherNet && track->GetNetCode() > 0 && track->GetNetCode() != foreignPad->GetNetCode() )
            otherNet = track->GetNet();
    }

    BOOST_REQUIRE( otherNet );

    auto check = [&]( const char* aWhen )
    {
        std::map<KIID, int> uuids;

        for( ZONE* zone : board->Zones() )
            ++uuids[zone->m_Uuid];

        for( const auto& [uuid, count] : uuids )
            BOOST_CHECK_MESSAGE( count == 1, aWhen << ": " << count << " zones share the UUID " << uuid.AsString() );

        SHAPE_POLY_SET padPoly;
        foreignPad->TransformShapeToPolygon( padPoly, shortLayer, 0, board->GetDesignSettings().m_MaxError,
                                             ERROR_INSIDE );

        for( ZONE* zone : board->Zones() )
        {
            if( !zone->IsTeardropArea() || zone->GetFirstLayer() != shortLayer
                || zone->GetNetCode() == foreignPad->GetNetCode() )
            {
                continue;
            }

            SHAPE_POLY_SET overlap = *zone->Outline();
            overlap.BooleanIntersection( padPoly );

            BOOST_CHECK_MESSAGE( overlap.IsEmpty(), aWhen << ": a teardrop of net " << zone->GetNetname()
                                                          << " reaches into a pad of net "
                                                          << foreignPad->GetNetname() );
        }
    };

    // The pad's own track, on the other side, as the pad had in the edits that found this
    auto addOwnTrack = [&]()
    {
        VECTOR2I   across( -direction.y, direction.x );
        PCB_TRACK* track = new PCB_TRACK( board.get() );

        track->SetLayer( ownLayer );
        track->SetNet( foreignPad->GetNet() );
        track->SetWidth( width );
        track->SetStart( foreignPad->GetPosition() );
        track->SetEnd( foreignPad->GetPosition()
                       + across * std::max( foreignPad->GetSize( ownLayer ).x, foreignPad->GetSize( ownLayer ).y )
                                 * 2 );

        BOARD_COMMIT commit( &toolMgr, true, false );
        commit.Add( track );
        commit.Push( wxT( "Add the pad's own track" ), SKIP_UNDO | SKIP_SET_DIRTY );
        return track;
    };

    PCB_TRACK* own = addOwnTrack();

    // The short: the same track, of the other net
    PCB_TRACK* shorting = addTrack( foreignPad, direction, otherNet, width );

    std::vector<PAD*>     connectedPads;
    std::vector<PCB_VIA*> connectedVias;
    board->GetConnectivity()->GetConnectedPadsAndVias( shorting, &connectedPads, &connectedVias );

    // The case in point: connectivity puts the foreign pad among the track's
    BOOST_REQUIRE( alg::contains( connectedPads, foreignPad ) );

    check( "after the short" );

    // Change the foreign pad, as deleting its own track does (connectivity marks it stale), then once more with the
    // track back and deleted again
    removeTrack( own );
    check( "after the pad lost its own track" );

    own = addOwnTrack();
    removeTrack( own );
    check( "after the pad lost its own track again" );
}
