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
 * The drilled hole checks report the same violations, with the same positions and items, whatever the order the holes
 * were added in, which decides which hole of a pair is reached first (#468).
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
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
#include <pcb_track.h>


namespace
{

KIID makeId( int aIndex )
{
    return KIID( wxString::Format( wxS( "00000000-0000-4000-8000-%012x" ), aIndex ) );
}


/// Drilled pads and vias of different sizes packed so that many pairs of holes are closer than the minimum web
std::unique_ptr<BOARD> makeBoard( unsigned aPlanSeed, unsigned aOrderSeed, const wxFileName& aRules,
                                  const std::vector<int>& aErrorCodes )
{
    auto mm = []( double aValue )
    {
        return pcbIUScale.mmToIU( aValue );
    };

    std::mt19937 random( aPlanSeed );

    auto between = [&]( int aLow, int aHigh )
    {
        return std::uniform_int_distribution<int>( aLow, aHigh )( random );
    };

    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    std::vector<BOARD_ITEM*> items;
    int                      nextId = 1;

    for( int ii = 0; ii < 40; ++ii )
    {
        VECTOR2I position( mm( between( 0, 80 ) / 10.0 ), mm( between( 0, 80 ) / 10.0 ) );
        double   drill = between( 3, 8 ) / 10.0;

        // Some holes sit exactly where another one does
        if( between( 0, 99 ) < 10 && !items.empty() )
            position = items.back()->GetPosition();

        if( between( 0, 1 ) == 0 )
        {
            FOOTPRINT* footprint = new FOOTPRINT( board.get() );
            footprint->SetUuidDirect( makeId( nextId++ ) );
            footprint->SetPosition( position );

            PAD* pad = new PAD( footprint );
            pad->SetUuidDirect( makeId( nextId++ ) );
            pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
            pad->SetAttribute( PAD_ATTRIB::PTH );
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
            pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( drill + 0.4 ), mm( drill + 0.4 ) ) );
            pad->SetDrillSize( VECTOR2I( mm( drill ), mm( drill ) ) );
            pad->SetLayerSet( PAD::PTHMask() );
            pad->SetPosition( position );
            footprint->Add( pad );
            items.push_back( footprint );
        }
        else
        {
            PCB_VIA* via = new PCB_VIA( board.get() );
            via->SetUuidDirect( makeId( nextId++ ) );
            via->SetViaType( VIATYPE::THROUGH );
            via->SetPosition( position );
            via->SetWidth( PADSTACK::ALL_LAYERS, mm( drill + 0.3 ) );
            via->SetDrill( mm( drill ) );
            items.push_back( via );
        }
    }

    if( aOrderSeed != 0 )
        std::shuffle( items.begin(), items.end(), std::mt19937( aOrderSeed ) );

    for( BOARD_ITEM* item : items )
        board->Add( item );

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
    settings.m_HoleToHoleMin = mm( 0.5 );

    if( !settings.m_DRCEngine )
        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( board.get(), &settings );

    settings.m_DRCEngine->InitEngine( aRules );

    for( int code = 0; code < DRCE_LAST; ++code )
        settings.m_DRCSeverities[code] = SEVERITY::RPT_SEVERITY_IGNORE;

    for( int code : aErrorCodes )
        settings.m_DRCSeverities[code] = SEVERITY::RPT_SEVERITY_ERROR;

    return board;
}


/// What one run reports, in the order it reports it: code, layer, position, message and every item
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

/// Runs six plans, each added in six orders, and counts the runs that differ from the plan added in its own order
int countDisagreeingRuns( const wxFileName& aRules, const std::vector<int>& aErrorCodes )
{
    int disagreeingRuns = 0;
    int totalRuns = 0;
    int totalViolations = 0;

    for( unsigned planSeed = 1; planSeed <= 6; ++planSeed )
    {
        std::unique_ptr<BOARD>   reference = makeBoard( planSeed, 0, aRules, aErrorCodes );
        std::vector<std::string> expected = runOnce( *reference );

        totalViolations += static_cast<int>( expected.size() );
        BOOST_REQUIRE_MESSAGE( expected.size() > 3, "plan " << planSeed << " has too few violations to mean anything" );

        for( unsigned orderSeed = 1; orderSeed <= 6; ++orderSeed )
        {
            std::unique_ptr<BOARD>   board = makeBoard( planSeed, orderSeed, aRules, aErrorCodes );
            std::vector<std::string> actual = runOnce( *board );

            ++totalRuns;

            if( actual != expected )
            {
                ++disagreeingRuns;
                BOOST_TEST_MESSAGE( "plan " << planSeed << " order " << orderSeed << ": " << actual.size()
                                            << " violations against " << expected.size() );
            }
        }
    }

    BOOST_TEST_MESSAGE( totalRuns << " runs with " << totalViolations << " reference violations, " << disagreeingRuns
                                  << " disagreed" );
    return disagreeingRuns;
}

} // namespace


BOOST_AUTO_TEST_SUITE( DRCHolePairSymmetric )


// The same holes added in a different order are the same board: hole to hole reports the same violations
BOOST_AUTO_TEST_CASE( HoleToHoleIgnoresItemOrder )
{
    BOOST_CHECK_EQUAL(
            countDisagreeingRuns( wxFileName(), { DRCE_DRILLED_HOLES_TOO_CLOSE, DRCE_DRILLED_HOLES_COLOCATED } ), 0 );
}


// Physical hole clearance, which a rule asks for, with the physical clearance of the same pairs left to its default
BOOST_AUTO_TEST_CASE( PhysicalHoleClearanceIgnoresItemOrder )
{
    KI_TEST::SCOPED_TEMP_DIR tmpDir( wxS( "hole_pair_symmetric" ) );
    std::filesystem::path    rulesPath = tmpDir.Path() / "holes.kicad_dru";

    {
        std::ofstream rules( rulesPath );
        rules << "(version 1)\n(rule \"holes\"\n  (constraint physical_hole_clearance (min 0.5mm)))\n";
    }

    BOOST_CHECK_EQUAL( countDisagreeingRuns( wxFileName( rulesPath.string() ), { DRCE_HOLE_CLEARANCE } ), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
