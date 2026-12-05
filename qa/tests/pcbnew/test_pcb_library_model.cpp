/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <footprint.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <widgets/pcb_library_model.h>

// What the PCB Library panel of the footprint editor lists (Altium-style note, 5.11): the Footprints list's pad and
// primitive counts, the Footprint Primitives table, and the Mask.

namespace
{
/// A footprint like a small two-pad part: two pads, four lines, a circle, a string and a rule area.
std::unique_ptr<FOOTPRINT> makeFootprint( const wxString& aName )
{
    auto footprint = std::make_unique<FOOTPRINT>( nullptr );

    footprint->SetFPID( LIB_ID( wxS( "lib" ), aName ) );

    for( int number = 1; number <= 2; ++number )
    {
        PAD* pad = new PAD( footprint.get() );

        pad->SetNumber( wxString::Format( wxS( "%d" ), number ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetSize( F_Cu, VECTOR2I( 1000000, 1500000 ) );
        pad->SetPosition( VECTOR2I( ( number - 1 ) * 2000000, 0 ) );
        footprint->Add( pad, ADD_MODE::APPEND );
    }

    for( int ii = 0; ii < 4; ++ii )
    {
        PCB_SHAPE* line = new PCB_SHAPE( footprint.get(), SHAPE_T::SEGMENT );

        line->SetLayer( F_SilkS );
        line->SetWidth( 100000 );
        line->SetStart( VECTOR2I( 0, ii * 1000000 ) );
        line->SetEnd( VECTOR2I( 3000000, ii * 1000000 ) );
        footprint->Add( line, ADD_MODE::APPEND );
    }

    PCB_SHAPE* circle = new PCB_SHAPE( footprint.get(), SHAPE_T::CIRCLE );

    circle->SetLayer( F_Fab );
    circle->SetStart( VECTOR2I( 0, 0 ) );
    circle->SetEnd( VECTOR2I( 500000, 0 ) );
    footprint->Add( circle, ADD_MODE::APPEND );

    PCB_TEXT* text = new PCB_TEXT( footprint.get() );

    text->SetLayer( F_SilkS );
    text->SetText( wxS( "LABEL" ) );
    footprint->Add( text, ADD_MODE::APPEND );

    return footprint;
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbLibraryModel )


BOOST_AUTO_TEST_CASE( TheFootprintsListCountsPadsAndEveryPrimitive )
{
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "TWO_PAD" ) );

    PCB_LIBRARY_FOOTPRINT_ROW row = PcbLibraryFootprintRow( *footprint );

    BOOST_CHECK_EQUAL( row.m_name, wxS( "TWO_PAD" ) );
    BOOST_CHECK_EQUAL( row.m_padCount, 2 );

    // two pads, four lines, a circle and a string; the reference and value fields are not primitives
    BOOST_CHECK_EQUAL( row.m_primitiveCount, 8 );
}


BOOST_AUTO_TEST_CASE( AFootprintWithNoPadsStillCountsItsDrawing )
{
    FOOTPRINT footprint( nullptr );

    footprint.SetFPID( LIB_ID( wxS( "lib" ), wxS( "FUSE" ) ) );

    for( int ii = 0; ii < 2; ++ii )
    {
        PCB_SHAPE* line = new PCB_SHAPE( &footprint, SHAPE_T::SEGMENT );
        line->SetLayer( F_SilkS );
        footprint.Add( line );
    }

    PCB_LIBRARY_FOOTPRINT_ROW row = PcbLibraryFootprintRow( footprint );

    BOOST_CHECK_EQUAL( row.m_padCount, 0 );
    BOOST_CHECK_EQUAL( row.m_primitiveCount, 2 );
}


BOOST_AUTO_TEST_CASE( TheCountOfRowsIsTheCountOfPrimitives )
{
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "TWO_PAD" ) );

    BOOST_CHECK_EQUAL( static_cast<int>( PcbLibraryPrimitiveRows( *footprint ).size() ),
                       PcbLibraryPrimitiveCount( *footprint ) );
}


BOOST_AUTO_TEST_CASE( ThePrimitivesTableNamesTypeNameSizeAndLayer )
{
    std::unique_ptr<FOOTPRINT>             footprint = makeFootprint( wxS( "TWO_PAD" ) );
    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> rows = PcbLibraryPrimitiveRows( *footprint );

    BOOST_REQUIRE_EQUAL( rows.size(), 8u );

    // the pads come first, with their number as the name and their own size
    BOOST_CHECK_EQUAL( rows[0].m_type, wxS( "Pad" ) );
    BOOST_CHECK_EQUAL( rows[0].m_name, wxS( "1" ) );
    BOOST_CHECK_EQUAL( rows[0].m_xSize, 1000000 );
    BOOST_CHECK_EQUAL( rows[0].m_ySize, 1500000 );
    BOOST_CHECK_EQUAL( rows[0].m_layer, wxS( "F.Cu" ) );
    BOOST_CHECK_EQUAL( rows[1].m_name, wxS( "2" ) );

    // a line is a Track, sized by its bounding box (its 0.1 mm stroke included)
    BOOST_CHECK_EQUAL( rows[2].m_type, wxS( "Track" ) );
    BOOST_CHECK_EQUAL( rows[2].m_xSize, 3100000 );
    BOOST_CHECK_EQUAL( rows[2].m_layer, wxS( "F.Silkscreen" ) );

    // a full circle is an Arc, as Altium names it
    BOOST_CHECK_EQUAL( rows[6].m_type, wxS( "Arc" ) );
    BOOST_CHECK_EQUAL( rows[6].m_layer, wxS( "F.Fab" ) );

    BOOST_CHECK_EQUAL( rows[7].m_type, wxS( "String" ) );
    BOOST_CHECK_EQUAL( rows[7].m_name, wxS( "LABEL" ) );
}


BOOST_AUTO_TEST_CASE( AThroughHolePadIsOnTheMultiLayer )
{
    FOOTPRINT footprint( nullptr );
    PAD*      pad = new PAD( &footprint );

    pad->SetNumber( wxS( "1" ) );
    pad->SetAttribute( PAD_ATTRIB::PTH );
    pad->SetLayerSet( PAD::PTHMask() );
    pad->SetSize( F_Cu, VECTOR2I( 1600000, 1600000 ) );
    footprint.Add( pad );

    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> rows = PcbLibraryPrimitiveRows( footprint );

    BOOST_REQUIRE_EQUAL( rows.size(), 1u );
    BOOST_CHECK_EQUAL( rows[0].m_layer, wxS( "MultiLayer" ) );
}


BOOST_AUTO_TEST_CASE( EveryRowCarriesTheItemToSelectOnTheCanvas )
{
    std::unique_ptr<FOOTPRINT>             footprint = makeFootprint( wxS( "TWO_PAD" ) );
    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> rows = PcbLibraryPrimitiveRows( *footprint );

    for( const PCB_LIBRARY_PRIMITIVE_ROW& row : rows )
    {
        bool found = false;

        footprint->RunOnChildren(
                [&]( BOARD_ITEM* aItem )
                {
                    found = found || aItem->m_Uuid == row.m_uuid;
                },
                RECURSE_MODE::NO_RECURSE );

        BOOST_CHECK_MESSAGE( found, "no item of the footprint has the uuid of the row " << row.m_type );
    }
}


BOOST_AUTO_TEST_CASE( TheColumnsAreAltiums )
{
    std::vector<wxString> footprints = PcbLibraryFootprintColumns();
    std::vector<wxString> primitives = PcbLibraryPrimitiveColumns();

    BOOST_REQUIRE_EQUAL( footprints.size(), 3u );
    BOOST_CHECK_EQUAL( footprints[0], wxS( "Name" ) );
    BOOST_CHECK_EQUAL( footprints[1], wxS( "Pads" ) );
    BOOST_CHECK_EQUAL( footprints[2], wxS( "Primitives" ) );

    BOOST_REQUIRE_EQUAL( primitives.size(), 5u );
    BOOST_CHECK_EQUAL( primitives[0], wxS( "Type" ) );
    BOOST_CHECK_EQUAL( primitives[1], wxS( "Name" ) );
    BOOST_CHECK_EQUAL( primitives[2], wxS( "X-Size" ) );
    BOOST_CHECK_EQUAL( primitives[3], wxS( "Y-Size" ) );
    BOOST_CHECK_EQUAL( primitives[4], wxS( "Layer" ) );
}


BOOST_AUTO_TEST_CASE( TheMaskMatchesWithWildcardsIgnoringCase )
{
    BOOST_CHECK( PcbLibraryMaskMatches( wxEmptyString, wxS( "anything" ) ) );
    BOOST_CHECK( PcbLibraryMaskMatches( wxS( "R_0603*" ), wxS( "R_0603_1608Metric" ) ) );
    BOOST_CHECK( PcbLibraryMaskMatches( wxS( "r_0603*" ), wxS( "R_0603_1608Metric" ) ) );
    BOOST_CHECK( !PcbLibraryMaskMatches( wxS( "R_0402*" ), wxS( "R_0603_1608Metric" ) ) );
    BOOST_CHECK( PcbLibraryMaskMatches( wxS( "*Metric" ), wxS( "R_0603_1608Metric" ) ) );
    BOOST_CHECK( PcbLibraryMaskMatches( wxS( "R_0?03*" ), wxS( "R_0603_1608Metric" ) ) );
    BOOST_CHECK( !PcbLibraryMaskMatches( wxS( "R_0?3*" ), wxS( "R_0603_1608Metric" ) ) );

    // no wildcard: the text anywhere in the name
    BOOST_CHECK( PcbLibraryMaskMatches( wxS( "0603" ), wxS( "R_0603_1608Metric" ) ) );
    BOOST_CHECK( !PcbLibraryMaskMatches( wxS( "0805" ), wxS( "R_0603_1608Metric" ) ) );

    // a pattern with a wildcard matches the whole name, not a part of it
    BOOST_CHECK( !PcbLibraryMaskMatches( wxS( "0603*" ), wxS( "R_0603_1608Metric" ) ) );
}


BOOST_AUTO_TEST_CASE( TheMaskKeepsTheOrderOfTheNames )
{
    const std::vector<wxString> names = { wxS( "C_0603" ), wxS( "R_0603" ), wxS( "R_0805" ), wxS( "LED_0603" ) };

    std::vector<int> indexes = PcbLibraryMaskedIndexes( wxS( "*0603" ), names );

    BOOST_REQUIRE_EQUAL( indexes.size(), 3u );
    BOOST_CHECK_EQUAL( indexes[0], 0 );
    BOOST_CHECK_EQUAL( indexes[1], 1 );
    BOOST_CHECK_EQUAL( indexes[2], 3 );

    BOOST_CHECK_EQUAL( PcbLibraryMaskedIndexes( wxEmptyString, names ).size(), names.size() );
}

BOOST_AUTO_TEST_SUITE_END()
