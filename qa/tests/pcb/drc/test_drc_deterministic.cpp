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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * The same board and rules give the same violations, in the same order, on every run.  A code that has more violations
 * than its limit used to keep whichever its worker threads reached first, which changed from run to run.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <string>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <footprint.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <project/net_settings.h>


namespace
{

/// A grid of footprints, each with two pads 0.3 mm apart, which a 0.5 mm clearance rule makes a violation each
std::unique_ptr<BOARD> makeCrowdedBoard( int aColumns, int aRows )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    NETINFO_ITEM* netA = new NETINFO_ITEM( board.get(), wxS( "A" ), 1 );
    NETINFO_ITEM* netB = new NETINFO_ITEM( board.get(), wxS( "B" ), 2 );
    board->Add( netA );
    board->Add( netB );

    auto addPad = [&]( FOOTPRINT* aFootprint, const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        PAD* pad = new PAD( aFootprint );
        pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 0.4 ), pcbIUScale.mmToIU( 0.4 ) ) );
        pad->SetLayerSet( LSET( { F_Cu } ) );
        pad->SetPosition( aPosition );
        pad->SetNet( aNet );
        aFootprint->Add( pad );
    };

    for( int column = 0; column < aColumns; ++column )
    {
        for( int row = 0; row < aRows; ++row )
        {
            VECTOR2I   origin( pcbIUScale.mmToIU( 5.0 * column ), pcbIUScale.mmToIU( 5.0 * row ) );
            FOOTPRINT* footprint = new FOOTPRINT( board.get() );
            footprint->SetPosition( origin );
            board->Add( footprint );

            addPad( footprint, origin, netA );
            addPad( footprint, origin + VECTOR2I( pcbIUScale.mmToIU( 0.7 ), 0 ), netB );
        }
    }

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
    settings.m_MinClearance = pcbIUScale.mmToIU( 0.5 );
    settings.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( 0.5 ) );

    if( !settings.m_DRCEngine )
        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( board.get(), &settings );

    settings.m_DRCEngine->InitEngine( wxFileName() );

    for( int code = 0; code < DRCE_LAST; ++code )
        settings.m_DRCSeverities[code] = SEVERITY::RPT_SEVERITY_IGNORE;

    settings.m_DRCSeverities[DRCE_CLEARANCE] = SEVERITY::RPT_SEVERITY_ERROR;

    return board;
}


/// What one run reports, in the order it reports it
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


BOOST_AUTO_TEST_SUITE( DRCDeterministic )


// 144 violations against a limit of 30: which 30 are reported must not depend on the order the threads got there
BOOST_AUTO_TEST_CASE( LimitedRunsAreIdentical )
{
    std::unique_ptr<BOARD> board = makeCrowdedBoard( 12, 12 );
    DRC_ENGINE&            engine = *board->GetDesignSettings().m_DRCEngine;

    engine.SetViolationLimit( 30 );

    const std::vector<std::string> first = runOnce( *board );
    BOOST_REQUIRE_EQUAL( first.size(), 30u );

    for( int run = 1; run < 40; ++run )
        BOOST_REQUIRE_MESSAGE( runOnce( *board ) == first, "run " << run << " differs from the first" );
}


// The limited run is the head of the unlimited one, so the limit still keeps the first violations and drops the rest
BOOST_AUTO_TEST_CASE( LimitKeepsTheFirstViolations )
{
    std::unique_ptr<BOARD> board = makeCrowdedBoard( 12, 12 );
    DRC_ENGINE&            engine = *board->GetDesignSettings().m_DRCEngine;

    engine.SetViolationLimit( 1000 );
    const std::vector<std::string> all = runOnce( *board );
    BOOST_REQUIRE_EQUAL( all.size(), 144u );

    engine.SetViolationLimit( 30 );
    const std::vector<std::string> limited = runOnce( *board );
    BOOST_REQUIRE_EQUAL( limited.size(), 30u );

    BOOST_CHECK( std::equal( limited.begin(), limited.end(), all.begin() ) );
}


BOOST_AUTO_TEST_SUITE_END()
