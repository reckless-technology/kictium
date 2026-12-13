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
 * @file test_zone_filler_hatch_extras.cpp
 *
 * Altium's hatched pour options in the filler (#298): hatch lines one way only (Horizontal and Vertical), the ring that
 * joins a pad to the hatch made an octagon (Surround Pads With Octagons), and hatch pieces shorter than the Min Prim
 * Length left out. The pours are filled on a board built here.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_shape.h>
#include <zone.h>

#include <cmath>
#include <memory>


namespace
{

int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// A 20 mm square board with one net, GND, and a hatched GND pour: lines 0.5 mm wide, 1 mm apart
struct HATCH_BOARD
{
    std::unique_ptr<BOARD> m_board = std::make_unique<BOARD>();
    NETINFO_ITEM*          m_gnd = nullptr;
    ZONE*                  m_pour = nullptr;

    HATCH_BOARD()
    {
        PCB_SHAPE* edge = new PCB_SHAPE( m_board.get(), SHAPE_T::RECTANGLE );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( VECTOR2I( 0, 0 ) );
        edge->SetEnd( VECTOR2I( mm( 20 ), mm( 20 ) ) );
        m_board->Add( edge );

        m_gnd = new NETINFO_ITEM( m_board.get(), wxS( "GND" ), 1 );
        m_board->Add( m_gnd );

        BOARD_DESIGN_SETTINGS& settings = m_board->GetDesignSettings();
        auto                   engine = std::make_shared<DRC_ENGINE>( m_board.get(), &settings );
        engine->InitEngine( wxFileName() );
        settings.m_DRCEngine = engine;

        m_pour = new ZONE( m_board.get() );
        m_pour->SetLayer( F_Cu );
        m_pour->SetNet( m_gnd );
        m_pour->SetLocalClearance( mm( 0.2 ) );
        m_pour->SetMinThickness( mm( 0.25 ) );
        m_pour->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );
        m_pour->SetFillMode( ZONE_FILL_MODE::HATCH_PATTERN );
        m_pour->SetHatchThickness( mm( 0.5 ) );
        m_pour->SetHatchGap( mm( 1 ) );
        m_pour->SetHatchOrientation( ANGLE_0 );
        m_pour->AppendCorner( VECTOR2I( mm( 2 ), mm( 2 ) ), -1 );
        m_pour->AppendCorner( VECTOR2I( mm( 18 ), mm( 2 ) ), -1 );
        m_pour->AppendCorner( VECTOR2I( mm( 18 ), mm( 18 ) ), -1 );
        m_pour->AppendCorner( VECTOR2I( mm( 2 ), mm( 18 ) ), -1 );
        m_board->Add( m_pour );
    }

    void fill()
    {
        // The engine reads each zone's own clearances and thermal settings when it is set up
        m_board->GetDesignSettings().m_DRCEngine->InitEngine( wxFileName() );

        m_pour->UnFill();
        m_board->BuildConnectivity();
        KI_TEST::FillZones( m_board.get() );
    }

    bool isPoured( double aX, double aY ) const
    {
        std::shared_ptr<SHAPE_POLY_SET> fill = m_pour->GetFilledPolysList( F_Cu );
        return fill && fill->Contains( VECTOR2I( mm( aX ), mm( aY ) ) );
    }
};


/// Over the middle of the pour, every 0.1 mm: how many lines across it (rows, or columns) are copper all the way,
/// and how many have no copper at all
struct LINE_COUNTS
{
    int m_solidRows = 0;
    int m_emptyRows = 0;
    int m_solidColumns = 0;
    int m_emptyColumns = 0;
};


LINE_COUNTS countLines( const HATCH_BOARD& aBoard )
{
    LINE_COUNTS counts;

    for( int across = 0; across <= 120; ++across )
    {
        int rowPoured = 0;
        int columnPoured = 0;

        for( int along = 0; along <= 120; ++along )
        {
            rowPoured += aBoard.isPoured( 4 + along * 0.1, 4 + across * 0.1 ) ? 1 : 0;
            columnPoured += aBoard.isPoured( 4 + across * 0.1, 4 + along * 0.1 ) ? 1 : 0;
        }

        counts.m_solidRows += rowPoured == 121 ? 1 : 0;
        counts.m_emptyRows += rowPoured == 0 ? 1 : 0;
        counts.m_solidColumns += columnPoured == 121 ? 1 : 0;
        counts.m_emptyColumns += columnPoured == 0 ? 1 : 0;
    }

    return counts;
}

} // namespace


BOOST_AUTO_TEST_SUITE( ZoneFillHatchExtras )


// A grid has lines both ways, so no row or column of the middle is without copper; Horizontal leaves rows with no
// copper and no column copper all the way; Vertical the other way round.
BOOST_AUTO_TEST_CASE( OneWayHatchLeavesLinesOneWayOnly )
{
    for( HATCH_FILL_LINES lines : { HATCH_FILL_LINES::GRID, HATCH_FILL_LINES::HORIZONTAL, HATCH_FILL_LINES::VERTICAL } )
    {
        HATCH_BOARD board;
        board.m_pour->SetHatchFillLines( lines );
        board.fill();

        const LINE_COUNTS counts = countLines( board );

        BOOST_TEST_CONTEXT( "lines " << static_cast<int>( lines ) << ": solid rows " << counts.m_solidRows
                                     << ", empty rows " << counts.m_emptyRows << ", solid columns "
                                     << counts.m_solidColumns << ", empty columns " << counts.m_emptyColumns )
        {
            switch( lines )
            {
            case HATCH_FILL_LINES::GRID:
                BOOST_CHECK_GT( counts.m_solidRows, 0 );
                BOOST_CHECK_GT( counts.m_solidColumns, 0 );
                BOOST_CHECK_EQUAL( counts.m_emptyRows, 0 );
                BOOST_CHECK_EQUAL( counts.m_emptyColumns, 0 );
                break;

            case HATCH_FILL_LINES::HORIZONTAL:
                BOOST_CHECK_GT( counts.m_solidRows, 0 );
                BOOST_CHECK_GT( counts.m_emptyRows, 0 );
                BOOST_CHECK_EQUAL( counts.m_solidColumns, 0 );
                BOOST_CHECK_EQUAL( counts.m_emptyColumns, 0 );
                break;

            case HATCH_FILL_LINES::VERTICAL:
                BOOST_CHECK_GT( counts.m_solidColumns, 0 );
                BOOST_CHECK_GT( counts.m_emptyColumns, 0 );
                BOOST_CHECK_EQUAL( counts.m_solidRows, 0 );
                BOOST_CHECK_EQUAL( counts.m_emptyRows, 0 );
                break;
            }
        }
    }
}


// The ring joining a round pad to the hatch: round, or an octagon with its flats on the axes and diagonals
BOOST_AUTO_TEST_CASE( APadIsSurroundedByAnOctagonOrARing )
{
    for( bool isOctagons : { false, true } )
    {
        HATCH_BOARD board;
        board.m_pour->SetSurroundingPadsWithOctagons( isOctagons );
        board.m_pour->SetPadConnection( ZONE_CONNECTION::THERMAL );
        board.m_pour->SetThermalReliefGap( mm( 0.5 ) );
        board.m_pour->SetThermalReliefSpokeWidth( mm( 0.5 ) );

        // Lines thin and far apart, so most of the ring lies over the holes, where it shows
        board.m_pour->SetHatchThickness( mm( 0.3 ) );
        board.m_pour->SetHatchGap( mm( 2.4 ) );

        FOOTPRINT* footprint = new FOOTPRINT( board.m_board.get() );
        PAD*       pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::PTH );
        pad->SetLayerSet( PAD::PTHMask() );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 1 ), mm( 1 ) ) );
        pad->SetDrillSize( VECTOR2I( mm( 0.5 ), mm( 0.5 ) ) );
        pad->SetNumber( wxS( "1" ) );
        pad->SetNet( board.m_gnd );
        footprint->Add( pad );
        footprint->SetPosition( VECTOR2I( mm( 10 ), mm( 10 ) ) );
        board.m_board->Add( footprint );

        board.fill();


        // The ring, shrunk by half the minimum width as the filler keeps it, runs from 1.125 to 1.375 mm from the pad's
        // middle. Its octagon's flats are 1.375 mm out, on the axes and the diagonals, and its corners, 22.5 degrees
        // off them, 1.375 / cos 22.5 = 1.49 mm out.
        for( int sector = 0; sector < 8; ++sector )
        {
            const double corner = M_PI / 8 + sector * M_PI / 4;
            const double flat = sector * M_PI / 4;

            auto isPouredAt = [&]( double aAngle, double aRadius )
            {
                return board.isPoured( 10 + aRadius * std::cos( aAngle ), 10 + aRadius * std::sin( aAngle ) );
            };

            BOOST_TEST_CONTEXT( "octagons " << isOctagons << ", sector " << sector )
            {
                BOOST_CHECK( isPouredAt( corner, 1.3 ) );
                BOOST_CHECK( isPouredAt( flat, 1.3 ) );
                BOOST_CHECK_EQUAL( isPouredAt( corner, 1.43 ), isOctagons );
                BOOST_CHECK( !isPouredAt( flat, 1.43 ) );
                BOOST_CHECK( !isPouredAt( corner, 1.58 ) );
            }
        }
    }
}


// A piece of hatch shorter than the Min Prim Length is left out, and the rest stays: here a 0.8 mm square outline of
// the pour, apart from the main one
BOOST_AUTO_TEST_CASE( HatchPiecesShorterThanTheMinPrimLengthAreLeftOut )
{
    for( int minLength : { 0, mm( 1 ) } )
    {
        HATCH_BOARD     board;
        SHAPE_POLY_SET* outline = board.m_pour->Outline();
        outline->NewOutline();
        outline->Append( mm( 15 ), mm( 0.6 ), -1, -1 );
        outline->Append( mm( 15.8 ), mm( 0.6 ), -1, -1 );
        outline->Append( mm( 15.8 ), mm( 1.4 ), -1, -1 );
        outline->Append( mm( 15 ), mm( 1.4 ), -1, -1 );

        board.m_pour->SetMinPrimitiveLength( minLength );
        board.fill();

        BOOST_TEST_CONTEXT( "min prim length " << minLength )
        {
            BOOST_CHECK( board.isPoured( 2.2, 10 ) );
            BOOST_CHECK_EQUAL( board.isPoured( 15.4, 1 ), minLength == 0 );
        }
    }
}


// The three are saved in the board file as custom properties, absent for KiCad's own hatch
BOOST_AUTO_TEST_CASE( TheHatchOptionsAreCustomPropertiesAbsentByDefault )
{
    HATCH_BOARD board;
    wxString    value;

    for( const wxString& key :
         { wxS( "kictium_hatch_lines" ), wxS( "kictium_pad_surround" ), wxS( "kictium_min_prim_length" ) } )
    {
        BOOST_CHECK( !board.m_pour->GetCustomProperty( key, value ) );
    }

    board.m_pour->SetHatchFillLines( HATCH_FILL_LINES::VERTICAL );
    board.m_pour->SetSurroundingPadsWithOctagons( true );
    board.m_pour->SetMinPrimitiveLength( mm( 0.076 ) );

    BOOST_CHECK( board.m_pour->GetHatchFillLines() == HATCH_FILL_LINES::VERTICAL );
    BOOST_CHECK( board.m_pour->IsSurroundingPadsWithOctagons() );
    BOOST_CHECK_EQUAL( board.m_pour->GetMinPrimitiveLength(), mm( 0.076 ) );
    BOOST_CHECK( board.m_pour->NeedRefill() );

    for( const PROPERTY_BASE* property : board.m_pour->GetDynamicProperties() )
        BOOST_CHECK( !property->Name().Lower().StartsWith( wxS( "kictium_" ) ) );

    board.m_pour->SetHatchFillLines( HATCH_FILL_LINES::GRID );
    board.m_pour->SetSurroundingPadsWithOctagons( false );
    board.m_pour->SetMinPrimitiveLength( 0 );

    for( const wxString& key :
         { wxS( "kictium_hatch_lines" ), wxS( "kictium_pad_surround" ), wxS( "kictium_min_prim_length" ) } )
    {
        BOOST_CHECK( !board.m_pour->GetCustomProperty( key, value ) );
    }
}


BOOST_AUTO_TEST_SUITE_END()
