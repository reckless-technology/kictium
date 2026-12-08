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
 * The solder mask bridge check reports the same bridges, with the same positions and items, whatever the order the
 * items were added in (which decides their addresses and which side of a pair a worker reaches first) and on every
 * run (#468).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_shape.h>
#include <pcb_track.h>


namespace
{

/// Everything about one random board except the order its items are added in
struct BOARD_PLAN
{
    struct PAD_PLAN
    {
        VECTOR2I position;
        int      net; ///< 0 for none, a free pad's own net is made from its index
        bool     isFree;
        bool     isFront;
        bool     isThroughHole;
    };

    struct FOOTPRINT_PLAN
    {
        std::vector<PAD_PLAN> pads;
        bool                  doesAllowBridges;
        bool                  isNetTie;
    };

    struct TRACK_PLAN
    {
        VECTOR2I start;
        VECTOR2I end;
        int      net;
        bool     isFront;
    };

    struct APERTURE_PLAN
    {
        VECTOR2I position;
        int      halfSize;
        bool     isFront;
    };

    std::vector<FOOTPRINT_PLAN> footprints;
    std::vector<TRACK_PLAN>     tracks;
    std::vector<APERTURE_PLAN>  apertures;
};


BOARD_PLAN makePlan( unsigned aSeed )
{
    std::mt19937 random( aSeed );

    auto between = [&]( int aLow, int aHigh )
    {
        return std::uniform_int_distribution<int>( aLow, aHigh )( random );
    };

    auto mm = []( double aValue )
    {
        return pcbIUScale.mmToIU( aValue );
    };

    BOARD_PLAN plan;

    // A small crowded area, so many apertures sit within the minimum web width of each other
    auto randomPosition = [&]()
    {
        return VECTOR2I( mm( between( 0, 100 ) / 10.0 ), mm( between( 0, 100 ) / 10.0 ) );
    };

    for( int ii = 0; ii < 40; ++ii )
    {
        BOARD_PLAN::FOOTPRINT_PLAN footprint;
        int                        kind = between( 0, 99 );

        footprint.doesAllowBridges = kind < 20;
        footprint.isNetTie = kind >= 20 && kind < 35;

        VECTOR2I origin = randomPosition();
        bool     isFront = between( 0, 1 ) == 0;

        for( int jj = 0; jj < ( footprint.isNetTie ? 2 : between( 1, 2 ) ); ++jj )
        {
            BOARD_PLAN::PAD_PLAN pad;

            pad.position = origin + VECTOR2I( mm( 1.0 * jj ), 0 );
            pad.isFree = between( 0, 99 ) < 25;
            pad.net = pad.isFree ? 0 : between( 1, 3 );
            pad.isFront = isFront;
            pad.isThroughHole = between( 0, 99 ) < 15;
            footprint.pads.push_back( pad );
        }

        plan.footprints.push_back( footprint );
    }

    for( int ii = 0; ii < 15; ++ii )
        plan.tracks.push_back( { randomPosition(), randomPosition(), between( 1, 3 ), between( 0, 1 ) == 0 } );

    for( int ii = 0; ii < 8; ++ii )
        plan.apertures.push_back( { randomPosition(), mm( between( 3, 10 ) / 10.0 ), between( 0, 1 ) == 0 } );

    return plan;
}


KIID makeId( int aIndex )
{
    return KIID( wxString::Format( wxS( "00000000-0000-4000-8000-%012x" ), aIndex ) );
}


/// The board of a plan, its footprints, pads, tracks and apertures added in an order that depends on aOrderSeed
std::unique_ptr<BOARD> makeBoard( const BOARD_PLAN& aPlan, unsigned aOrderSeed )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    for( int code = 1; code <= 3; ++code )
        board->Add( new NETINFO_ITEM( board.get(), wxString::Format( wxS( "N%d" ), code ), code ) );

    auto mm = []( double aValue )
    {
        return pcbIUScale.mmToIU( aValue );
    };

    std::vector<BOARD_ITEM*> items;
    int                      nextId = 1;
    int                      nextFreeNet = 10;

    for( const BOARD_PLAN::FOOTPRINT_PLAN& plan : aPlan.footprints )
    {
        FOOTPRINT* footprint = new FOOTPRINT( board.get() );
        footprint->SetUuidDirect( makeId( nextId++ ) );
        footprint->SetPosition( plan.pads.front().position );
        footprint->SetAllowSolderMaskBridges( plan.doesAllowBridges );

        if( plan.isNetTie )
            footprint->AddNetTiePadGroup( wxS( "1,2" ) );

        int padNumber = 1;

        for( const BOARD_PLAN::PAD_PLAN& padPlan : plan.pads )
        {
            PAD* pad = new PAD( footprint );
            pad->SetUuidDirect( makeId( nextId++ ) );
            pad->SetNumber( wxString::Format( wxS( "%d" ), padNumber++ ) );
            pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
            pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 0.8 ), mm( 0.8 ) ) );
            pad->SetPosition( padPlan.position );

            if( padPlan.isThroughHole )
            {
                pad->SetAttribute( PAD_ATTRIB::PTH );
                pad->SetDrillSize( VECTOR2I( mm( 0.3 ), mm( 0.3 ) ) );
                pad->SetLayerSet( PAD::PTHMask() );
            }
            else
            {
                pad->SetAttribute( PAD_ATTRIB::SMD );
                pad->SetLayerSet( padPlan.isFront ? LSET( { F_Cu, F_Mask } ) : LSET( { B_Cu, B_Mask } ) );
            }

            if( padPlan.isFree )
            {
                NETINFO_ITEM* net = new NETINFO_ITEM(
                        board.get(), wxString::Format( wxS( "unconnected-(P%d)" ), nextFreeNet ), nextFreeNet );
                ++nextFreeNet;
                board->Add( net );
                pad->SetNet( net );
                pad->SetPinType( wxS( "free" ) );
            }
            else
            {
                pad->SetNet( board->FindNet( padPlan.net ) );
            }

            footprint->Add( pad );
        }

        items.push_back( footprint );
    }

    for( const BOARD_PLAN::TRACK_PLAN& plan : aPlan.tracks )
    {
        PCB_TRACK* track = new PCB_TRACK( board.get() );
        track->SetUuidDirect( makeId( nextId++ ) );
        track->SetStart( plan.start );
        track->SetEnd( plan.end );
        track->SetWidth( mm( 0.2 ) );
        track->SetLayer( plan.isFront ? F_Cu : B_Cu );
        track->SetNet( board->FindNet( plan.net ) );
        items.push_back( track );
    }

    for( const BOARD_PLAN::APERTURE_PLAN& plan : aPlan.apertures )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( board.get(), SHAPE_T::RECTANGLE );
        shape->SetUuidDirect( makeId( nextId++ ) );
        shape->SetStart( plan.position - VECTOR2I( plan.halfSize, plan.halfSize ) );
        shape->SetEnd( plan.position + VECTOR2I( plan.halfSize, plan.halfSize ) );
        shape->SetFilled( true );
        shape->SetWidth( 0 );
        shape->SetLayer( plan.isFront ? F_Mask : B_Mask );
        items.push_back( shape );
    }

    // The order decides the heap addresses and the order the check walks the items in
    if( aOrderSeed != 0 )
        std::shuffle( items.begin(), items.end(), std::mt19937( aOrderSeed ) );

    for( BOARD_ITEM* item : items )
        board->Add( item );

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
    settings.m_SolderMaskMinWidth = mm( 0.15 );

    if( !settings.m_DRCEngine )
        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( board.get(), &settings );

    settings.m_DRCEngine->InitEngine( wxFileName() );

    for( int code = 0; code < DRCE_LAST; ++code )
        settings.m_DRCSeverities[code] = SEVERITY::RPT_SEVERITY_IGNORE;

    settings.m_DRCSeverities[DRCE_SOLDERMASK_BRIDGE] = SEVERITY::RPT_SEVERITY_ERROR;

    return board;
}


/// What one run reports, in the order it reports it: layer, position, message and every item
std::vector<std::string> runOnce( BOARD& aBoard )
{
    std::vector<std::string> reported;
    DRC_ENGINE&              engine = *aBoard.GetDesignSettings().m_DRCEngine;

    engine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                 const std::function<void( PCB_MARKER* )>& )
            {
                std::string line = std::to_string( aItem->GetErrorCode() ) + " layer " + std::to_string( aLayer )
                                   + " at " + std::to_string( aPosition.x ) + "," + std::to_string( aPosition.y ) + " "
                                   + aItem->GetErrorMessage( false ).ToStdString();

                for( const KIID& id : aItem->GetIDs() )
                    line += " " + id.AsStdString();

                reported.push_back( line );
            } );

    engine.RunTests( EDA_UNITS::MM, true, false );
    engine.ClearViolationHandler();
    return reported;
}

} // namespace


BOOST_AUTO_TEST_SUITE( DRCSolderMaskSymmetric )


// The same board with its items added in a different order is the same board: it reports the same bridges
BOOST_AUTO_TEST_CASE( ItemOrderDoesNotChangeTheBridges )
{
    int disagreeingBoards = 0;
    int totalRuns = 0;
    int totalBridges = 0;

    for( unsigned planSeed = 1; planSeed <= 6; ++planSeed )
    {
        BOARD_PLAN plan = makePlan( planSeed );

        std::unique_ptr<BOARD>   reference = makeBoard( plan, 0 );
        std::vector<std::string> expected = runOnce( *reference );

        totalBridges += static_cast<int>( expected.size() );
        BOOST_REQUIRE_MESSAGE( expected.size() > 3, "plan " << planSeed << " has too few bridges to mean anything" );

        bool doesDisagree = false;

        for( unsigned orderSeed = 1; orderSeed <= 6; ++orderSeed )
        {
            std::unique_ptr<BOARD>   board = makeBoard( plan, orderSeed );
            std::vector<std::string> actual = runOnce( *board );

            ++totalRuns;

            if( actual != expected )
            {
                doesDisagree = true;
                BOOST_TEST_MESSAGE( "plan " << planSeed << " order " << orderSeed << ": " << actual.size()
                                            << " bridges against " << expected.size() );
            }
        }

        if( doesDisagree )
            ++disagreeingBoards;
    }

    BOOST_TEST_MESSAGE( totalRuns << " runs on 6 boards with " << totalBridges << " bridges, " << disagreeingBoards
                                  << " boards disagreed" );
    BOOST_CHECK_EQUAL( disagreeingBoards, 0 );
}


// One board run again and again reports the same bridges every time
BOOST_AUTO_TEST_CASE( RepeatedRunsAreIdentical )
{
    BOARD_PLAN             plan = makePlan( 3 );
    std::unique_ptr<BOARD> board = makeBoard( plan, 5 );

    const std::vector<std::string> first = runOnce( *board );
    BOOST_REQUIRE_GT( first.size(), 3u );

    int differing = 0;

    for( int run = 1; run < 40; ++run )
    {
        if( runOnce( *board ) != first )
            ++differing;
    }

    BOOST_TEST_MESSAGE( "40 runs, " << differing << " differing from the first" );
    BOOST_CHECK_EQUAL( differing, 0 );
}


BOOST_AUTO_TEST_SUITE_END()
