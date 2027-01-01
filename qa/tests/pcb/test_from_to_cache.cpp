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
 * The items a from-to length rule measures (#1251).  A piece of track shorter than it is wide leaves its two
 * neighbors touching, and a path which took that step left the piece out of the length, or not, from run to run.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <connectivity/connectivity_data.h>
#include <connectivity/from_to_cache.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>


BOOST_AUTO_TEST_SUITE( FromToCache )


BOOST_AUTO_TEST_CASE( PathFollowsTheTrackThroughEveryShortPiece )
{
    auto mm = []( double aMillimeters )
    {
        return pcbIUScale.mmToIU( aMillimeters );
    };

    BOARD         board;
    NETINFO_ITEM* net = new NETINFO_ITEM( &board, wxS( "A" ) );
    board.Add( net );

    auto addPad = [&]( const wxString& aReference, double aX )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetReference( aReference );
        PAD* pad = new PAD( footprint );
        pad->SetNumber( wxS( "1" ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 0.4 ), mm( 0.4 ) ) );
        footprint->Add( pad );
        pad->SetPosition( VECTOR2I( mm( aX ), 0 ) );
        pad->SetNet( net );
        board.Add( footprint );
        return pad;
    };

    auto addTrack = [&]( double aStartX, double aStartY, double aEndX, double aEndY )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( mm( aStartX ), mm( aStartY ) ) );
        track->SetEnd( VECTOR2I( mm( aEndX ), mm( aEndY ) ) );
        track->SetWidth( mm( 0.2 ) );
        track->SetLayer( F_Cu );
        track->SetNet( net );
        board.Add( track );
        return track;
    };

    PAD* from = addPad( wxS( "U1" ), 0 );
    PAD* to = addPad( wxS( "U2" ), 10 );

    // A run with pieces 0.05 mm long in it, and a stub which is no part of the way
    std::vector<PCB_TRACK*> run = { addTrack( 0, 0, 3, 0 ), addTrack( 3, 0, 3.05, 0 ), addTrack( 3.05, 0, 7, 0 ),
                                    addTrack( 7, 0, 7.05, 0 ), addTrack( 7.05, 0, 10, 0 ) };
    PCB_TRACK*              stub = addTrack( 7, 0, 7, 3 );

    board.BuildConnectivity();

    std::shared_ptr<FROM_TO_CACHE> cache = board.GetConnectivity()->GetFromToCache();
    cache->Rebuild( &board );

    for( PCB_TRACK* piece : run )
    {
        BOOST_TEST_CONTEXT( "piece from " << piece->GetStart().x << " to " << piece->GetEnd().x )
        {
            BOOST_CHECK( cache->IsOnFromToPath( piece, wxS( "U1-1" ), wxS( "U2-1" ) ) );
        }
    }

    BOOST_CHECK( cache->IsOnFromToPath( from, wxS( "U1-1" ), wxS( "U2-1" ) ) );
    BOOST_CHECK( cache->IsOnFromToPath( to, wxS( "U1-1" ), wxS( "U2-1" ) ) );
    BOOST_CHECK( !cache->IsOnFromToPath( stub, wxS( "U1-1" ), wxS( "U2-1" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()
