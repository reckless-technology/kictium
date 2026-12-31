/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU
 * General Public License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even
 * the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not,
 * see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

// Equality and order of padstacks, pads and zones.  The exports merge what compares as equal and the board
// writer keeps its items in sorted sets, so an order which is not strict loses items or gives them the wrong shape

#include <functional>
#include <memory>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <footprint.h>
#include <lseq.h>
#include <pad.h>
#include <pcb_shape.h>
#include <zone.h>


namespace
{
constexpr int MILLIMETER = 1000000;


int sign( int aValue )
{
    return ( aValue > 0 ) - ( aValue < 0 );
}


// Every pair of distinct items has exactly one that sorts first, and the order is transitive
template <typename T>
void checkStrictOrder( const std::vector<T*>& aItems, const std::function<bool( const T*, const T* )>& aLess )
{
    for( size_t i = 0; i < aItems.size(); ++i )
    {
        BOOST_CHECK_MESSAGE( !aLess( aItems[i], aItems[i] ), "item " << i << " sorts before itself" );

        for( size_t j = 0; j < aItems.size(); ++j )
        {
            if( i == j )
                continue;

            BOOST_CHECK_MESSAGE( aLess( aItems[i], aItems[j] ) != aLess( aItems[j], aItems[i] ),
                                 "items " << i << " and " << j << " have no order" );

            for( size_t k = 0; k < aItems.size(); ++k )
            {
                if( aLess( aItems[i], aItems[j] ) && aLess( aItems[j], aItems[k] ) )
                    BOOST_CHECK_MESSAGE( aLess( aItems[i], aItems[k] ), "order " << i << ", " << j << ", " << k );
            }
        }
    }
}


struct PAD_VARIANTS
{
    BOARD                             board;
    FOOTPRINT                         footprint{ &board };
    std::vector<std::unique_ptr<PAD>> owned;
    std::vector<PAD*>                 pads;

    // A copy of the first pad with one property changed
    void add( const std::function<void( PAD& )>& aChange )
    {
        owned.push_back( std::make_unique<PAD>( *pads.front() ) );
        owned.back()->SetParent( &footprint );
        const_cast<KIID&>( owned.back()->m_Uuid ) = pads.front()->m_Uuid;
        aChange( *owned.back() );
        pads.push_back( owned.back().get() );
    }

    PAD_VARIANTS()
    {
        owned.push_back( std::make_unique<PAD>( &footprint ) );
        pads.push_back( owned.back().get() );

        PAD& base = *pads.front();
        base.SetNumber( wxS( "1" ) );
        base.SetAttribute( PAD_ATTRIB::PTH );
        base.SetLayerSet( PAD::PTHMask() );
        base.SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::RECTANGLE );
        base.SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( 2 * MILLIMETER, 3 * MILLIMETER ) );
        base.SetDrillSize( VECTOR2I( MILLIMETER, MILLIMETER ) );
    }

    void addCopperVariants()
    {
        add(
                []( PAD& aPad )
                {
                    aPad.SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( MILLIMETER, 3 * MILLIMETER ) );
                } );
        add(
                []( PAD& aPad )
                {
                    aPad.SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( 2 * MILLIMETER, MILLIMETER ) );
                } );
        add(
                []( PAD& aPad )
                {
                    aPad.SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::OVAL );
                } );
        add(
                []( PAD& aPad )
                {
                    aPad.SetLayerSet( LSET( { F_Cu, F_Mask } ) );
                } );
        add(
                []( PAD& aPad )
                {
                    aPad.SetLayerSet( LSET( { B_Cu, B_Mask } ) );
                } );
        add(
                []( PAD& aPad )
                {
                    aPad.SetLayerSet( LSET( { F_Cu, B_Cu, F_Mask } ) );
                } );
    }
};
} // namespace


BOOST_AUTO_TEST_SUITE( PadstackOrder )


// A custom padstack which inherits an inner layer differs from one which overrides it, asked either way round
BOOST_AUTO_TEST_CASE( CustomModeComparesInheritedLayers )
{
    BOARD     board;
    FOOTPRINT footprint( &board );
    PAD       inherits( &footprint );

    inherits.SetAttribute( PAD_ATTRIB::PTH );
    inherits.SetLayerSet( PAD::PTHMask() );
    inherits.SetShape( F_Cu, PAD_SHAPE::CIRCLE );
    inherits.SetSize( F_Cu, VECTOR2I( 2 * MILLIMETER, 2 * MILLIMETER ) );
    inherits.Padstack().SetMode( PADSTACK::MODE::CUSTOM );

    PAD overrides( inherits );
    overrides.SetSize( In1_Cu, VECTOR2I( MILLIMETER, MILLIMETER ) );

    BOOST_REQUIRE_EQUAL( inherits.GetSize( In1_Cu ).x, 2 * MILLIMETER );
    BOOST_REQUIRE_EQUAL( overrides.GetSize( In1_Cu ).x, MILLIMETER );

    BOOST_CHECK( inherits.Padstack() != overrides.Padstack() );
    BOOST_CHECK( overrides.Padstack() != inherits.Padstack() );

    const int forward = PADSTACK::Compare( &inherits.Padstack(), &overrides.Padstack() );
    const int backward = PADSTACK::Compare( &overrides.Padstack(), &inherits.Padstack() );

    BOOST_CHECK_NE( forward, 0 );
    BOOST_CHECK_EQUAL( sign( forward ), -sign( backward ) );
}


// A spoke template differs from the same segment drawn in copper, since the template shapes thermal spokes
BOOST_AUTO_TEST_CASE( SpokeTemplateDiffersFromCopper )
{
    BOARD     board;
    FOOTPRINT footprint( &board );
    PAD       copper( &footprint );
    PAD       spoke( &footprint );

    for( PAD* pad : { &copper, &spoke } )
    {
        PCB_SHAPE* segment = new PCB_SHAPE( nullptr, SHAPE_T::SEGMENT );
        segment->SetStart( VECTOR2I( 0, 0 ) );
        segment->SetEnd( VECTOR2I( MILLIMETER, 0 ) );
        segment->SetIsProxyItem( pad == &spoke );
        segment->SetWidth( MILLIMETER / 5 );

        pad->SetShape( F_Cu, PAD_SHAPE::CUSTOM );
        pad->AddPrimitive( F_Cu, segment );
    }

    BOOST_CHECK( copper.Padstack() != spoke.Padstack() );
}


// Padstacks which differ in one property, the layers they are on among them, are never equal and have one order
BOOST_AUTO_TEST_CASE( PadstackCompareIsAStrictOrder )
{
    PAD_VARIANTS variants;
    variants.addCopperVariants();
    variants.add(
            []( PAD& aPad )
            {
                aPad.SetOrientation( ANGLE_90 );
            } );
    variants.add(
            []( PAD& aPad )
            {
                aPad.SetDrillSize( VECTOR2I( MILLIMETER / 2, MILLIMETER / 2 ) );
            } );
    variants.add(
            []( PAD& aPad )
            {
                aPad.SetLocalSolderMaskMargin( MILLIMETER / 10 );
            } );
    variants.add(
            []( PAD& aPad )
            {
                aPad.Padstack().SetMode( PADSTACK::MODE::FRONT_INNER_BACK );
            } );

    for( size_t i = 0; i < variants.pads.size(); ++i )
    {
        for( size_t j = 0; j < variants.pads.size(); ++j )
        {
            const int forward = PAD::Compare( variants.pads[i], variants.pads[j] );
            const int backward = PAD::Compare( variants.pads[j], variants.pads[i] );

            BOOST_CHECK_MESSAGE( sign( forward ) == -sign( backward ) && ( forward == 0 ) == ( i == j ),
                                 "pads " << i << " and " << j << ": " << forward << " and " << backward );
        }
    }

    checkStrictOrder<PAD>( variants.pads,
                           []( const PAD* a, const PAD* b )
                           {
                               return PAD::Compare( a, b ) < 0;
                           } );
}


// The order the writer keeps a footprint's pads in
BOOST_AUTO_TEST_CASE( FootprintPadOrderIsStrict )
{
    PAD_VARIANTS variants;
    variants.addCopperVariants();
    variants.add(
            []( PAD& aPad )
            {
                aPad.SetNumber( wxS( "01" ) );
            } );
    variants.add(
            []( PAD& aPad )
            {
                aPad.SetNumber( wxS( "2" ) );
            } );
    variants.add(
            []( PAD& aPad )
            {
                aPad.SetFPRelativePosition( VECTOR2I( MILLIMETER, 0 ) );
            } );

    // The same layers held in a longer bit set: told apart by nothing but the last resort
    variants.add(
            []( PAD& aPad )
            {
                BASE_SET longer( PCB_LAYER_ID_COUNT + 64 );

                for( PCB_LAYER_ID layer : aPad.GetLayerSet() )
                    longer.set( layer );

                aPad.SetLayerSet( LSET( longer ) );
            } );

    FOOTPRINT::cmp_pads less;

    checkStrictOrder<PAD>( variants.pads, less );
}


// Coincident custom pads whose differences sit on layers only some of them store
BOOST_AUTO_TEST_CASE( CustomPadOrderIsStrict )
{
    PAD_VARIANTS variants;
    PAD&         base = *variants.pads.front();

    base.Padstack().SetMode( PADSTACK::MODE::CUSTOM );

    auto resize = []( PAD& aPad, PCB_LAYER_ID aLayer, int aSize )
    {
        aPad.SetSize( aLayer, VECTOR2I( aSize * MILLIMETER, aSize * MILLIMETER ) );
    };

    variants.add(
            [&]( PAD& aPad )
            {
                resize( aPad, F_Cu, 1 );
                resize( aPad, In1_Cu, 3 );
            } );
    variants.add(
            [&]( PAD& aPad )
            {
                resize( aPad, F_Cu, 3 );
                resize( aPad, In1_Cu, 1 );
            } );
    variants.add(
            [&]( PAD& aPad )
            {
                resize( aPad, F_Cu, 4 );
                resize( aPad, In1_Cu, 4 );
                resize( aPad, In2_Cu, 2 );
            } );
    variants.add(
            [&]( PAD& aPad )
            {
                resize( aPad, In2_Cu, 1 );
            } );
    variants.add(
            [&]( PAD& aPad )
            {
                resize( aPad, In3_Cu, 1 );
            } );

    FOOTPRINT::cmp_pads less;

    checkStrictOrder<PAD>( variants.pads, less );
}


// A copy of a zone whose layers are held in a longer bit set is still another zone to the writer's sets
BOOST_AUTO_TEST_CASE( ZoneWithALongerLayerSetStaysInTheSets )
{
    BOARD     board;
    FOOTPRINT footprint( &board );
    ZONE      zone( &footprint );

    zone.SetLayer( F_Cu );
    zone.AppendCorner( VECTOR2I( 0, 0 ), -1 );
    zone.AppendCorner( VECTOR2I( MILLIMETER, 0 ), -1 );
    zone.AppendCorner( VECTOR2I( MILLIMETER, MILLIMETER ), -1 );

    BASE_SET longer( PCB_LAYER_ID_COUNT + 64 );
    longer.set( F_Cu );

    ZONE copy( zone );
    copy.SetParent( &footprint );
    copy.SetLayerSet( LSET( longer ) );
    const_cast<KIID&>( copy.m_Uuid ) = KIID();

    std::vector<ZONE*> zones = { &zone, &copy };

    checkStrictOrder<ZONE>( zones, FOOTPRINT::cmp_zones() );
    checkStrictOrder<ZONE>( zones,
                            []( const ZONE* a, const ZONE* b )
                            {
                                return BOARD_ITEM::ptr_cmp()( a, b );
                            } );
}


BOOST_AUTO_TEST_SUITE_END()
