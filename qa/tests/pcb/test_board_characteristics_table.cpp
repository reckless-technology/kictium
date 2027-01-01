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
 * The board characteristics table shows a minimum the board has nothing to measure as unknown, not as the number the
 * search started from (#1221).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_table.h>
#include <pcb_tablecell.h>
#include <pcb_track.h>

PCB_TABLE* Build_Board_Characteristics_Table( BOARD* aBoard, EDA_UNITS aDisplayUnits );

namespace
{

wxString cellAfter( const PCB_TABLE& aTable, const wxString& aLabel )
{
    const std::vector<PCB_TABLECELL*> cells = aTable.GetCells();

    for( size_t i = 0; i + 1 < cells.size(); ++i )
    {
        if( cells[i]->GetText() == aLabel )
            return cells[i + 1]->GetText();
    }

    return wxS( "no such cell" );
}

} // namespace

BOOST_AUTO_TEST_SUITE( BoardCharacteristicsTable )

BOOST_AUTO_TEST_CASE( NothingToMeasureShowsUnknown )
{
    BOARD                      board;
    std::unique_ptr<PCB_TABLE> table( Build_Board_Characteristics_Table( &board, EDA_UNITS::MM ) );

    BOOST_CHECK_EQUAL( cellAfter( *table, wxS( "Min track/spacing: " ) ), wxS( "unknown / unknown" ) );
    BOOST_CHECK_EQUAL( cellAfter( *table, wxS( "Min hole diameter: " ) ), wxS( "unknown" ) );
}

BOOST_AUTO_TEST_CASE( MeasuredMinimumsKeepTheirNumbers )
{
    BOARD board;

    for( int row : { 0, 1 } )
    {
        // Spacing is measured between different nets only
        NETINFO_ITEM* net = new NETINFO_ITEM( &board, row ? wxS( "B" ) : wxS( "A" ), row + 1 );
        board.Add( net );

        PCB_TRACK* track = new PCB_TRACK( &board );
        track->SetStart( { 0, pcbIUScale.mmToIU( row ) } );
        track->SetEnd( { pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( row ) } );
        track->SetWidth( pcbIUScale.mmToIU( 0.25 ) );
        track->SetLayer( F_Cu );
        track->SetNet( net );
        board.Add( track );
    }

    FOOTPRINT* footprint = new FOOTPRINT( &board );
    PAD*       pad = new PAD( footprint );
    pad->SetAttribute( PAD_ATTRIB::NPTH );
    pad->SetDrillSize( { pcbIUScale.mmToIU( 0.8 ), pcbIUScale.mmToIU( 0.8 ) } );
    pad->SetPosition( { pcbIUScale.mmToIU( 20 ), 0 } );
    footprint->Add( pad );
    board.Add( footprint );

    std::unique_ptr<PCB_TABLE> table( Build_Board_Characteristics_Table( &board, EDA_UNITS::MM ) );

    BOOST_CHECK_EQUAL( cellAfter( *table, wxS( "Min track/spacing: " ) ), wxS( "0.2500 mm / 0.7500 mm" ) );
    BOOST_CHECK_EQUAL( cellAfter( *table, wxS( "Min hole diameter: " ) ), wxS( "0.8000 mm" ) );
}

BOOST_AUTO_TEST_SUITE_END()
