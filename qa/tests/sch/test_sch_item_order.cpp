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
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <kiid.h>
#include <lib_symbol.h>
#include <sch_shape.h>

#include <memory>
#include <vector>

// The order of a library symbol's drawings (SCH_ITEM::operator<) does not fall to the items' UUIDs where they differ
// in unit or body style: a library item gets a new random UUID at each load, so an order that fell to them changed
// from run to run, and so did every file written in it, such as the Altium export (#846).

namespace
{
/// The same triangle, in \a aUnit, with the UUID \a aUuid
SCH_SHAPE* triangle( int aUnit, const char* aUuid )
{
    SCH_SHAPE* shape = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
    shape->AddPoint( VECTOR2I( 0, 0 ) );
    shape->AddPoint( VECTOR2I( 2540, 1270 ) );
    shape->AddPoint( VECTOR2I( 0, 2540 ) );
    shape->AddPoint( VECTOR2I( 0, 0 ) );
    shape->SetUnit( aUnit );
    const_cast<KIID&>( shape->m_Uuid ) = KIID( aUuid );
    return shape;
}


// UUIDs in the opposite order to the units: the lowest UUID on the highest unit
const char* const UUIDS[] = { "00000000-0000-0000-0000-000000000004", "00000000-0000-0000-0000-000000000003",
                              "00000000-0000-0000-0000-000000000002", "00000000-0000-0000-0000-000000000001" };
} // namespace


BOOST_AUTO_TEST_SUITE( SchItemOrder )


BOOST_AUTO_TEST_CASE( ShapesAlikeButForTheUnitAreInUnitOrderWhateverTheirUuids )
{
    std::unique_ptr<SCH_SHAPE> unitOne( triangle( 1, UUIDS[0] ) );
    std::unique_ptr<SCH_SHAPE> unitTwo( triangle( 2, UUIDS[3] ) ); // the lower UUID

    BOOST_CHECK( *unitOne < *unitTwo );
    BOOST_CHECK( !( *unitTwo < *unitOne ) );

    // The UUIDs the other way round: the same order
    const_cast<KIID&>( unitOne->m_Uuid ) = KIID( UUIDS[3] );
    const_cast<KIID&>( unitTwo->m_Uuid ) = KIID( UUIDS[0] );
    BOOST_CHECK( *unitOne < *unitTwo );
    BOOST_CHECK( !( *unitTwo < *unitOne ) );

    // The same unit and the same shape: the UUID still decides, so the order stays strict
    std::unique_ptr<SCH_SHAPE> alsoUnitOne( triangle( 1, UUIDS[0] ) );
    BOOST_CHECK( *unitOne < *alsoUnitOne );
    BOOST_CHECK( !( *alsoUnitOne < *unitOne ) );
    BOOST_CHECK( !( *unitOne < *unitOne ) );
}


BOOST_AUTO_TEST_CASE( ShapesThatDifferAreInTheirOwnOrderAsBefore )
{
    // A shape that differs in what it is comes in its own order, whatever its unit or UUID
    std::unique_ptr<SCH_SHAPE> small( triangle( 2, UUIDS[0] ) );
    std::unique_ptr<SCH_SHAPE> large( triangle( 1, UUIDS[3] ) );
    large->SetPolyPoints( { VECTOR2I( 0, 0 ), VECTOR2I( 5080, 1270 ), VECTOR2I( 0, 2540 ), VECTOR2I( 0, 0 ) } );

    const bool isSmallFirst = *small < *large;
    BOOST_CHECK_NE( isSmallFirst, *large < *small );

    // Swapping their units and UUIDs does not change it
    small->SetUnit( 1 );
    large->SetUnit( 2 );
    const_cast<KIID&>( small->m_Uuid ) = KIID( UUIDS[3] );
    const_cast<KIID&>( large->m_Uuid ) = KIID( UUIDS[0] );
    BOOST_CHECK_EQUAL( *small < *large, isSmallFirst );
}


BOOST_AUTO_TEST_CASE( ALibrarySymbolsDrawingsSortIntoUnitOrder )
{
    LIB_SYMBOL symbol( wxS( "QuadGate" ) );
    symbol.SetUnitCount( 4, true );

    // Added in reverse unit order, the UUIDs in the opposite order to the units: unit 4 has the lowest
    for( int unit = 4; unit >= 1; --unit )
        symbol.AddDrawItem( triangle( unit, UUIDS[unit - 1] ), false );

    symbol.GetDrawItems().sort();

    std::vector<int> units;

    for( const SCH_ITEM& item : symbol.GetDrawItems()[SCH_SHAPE_T] )
        units.push_back( item.GetUnit() );

    const std::vector<int> expected = { 1, 2, 3, 4 };
    BOOST_CHECK_EQUAL_COLLECTIONS( units.begin(), units.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_SUITE_END()
