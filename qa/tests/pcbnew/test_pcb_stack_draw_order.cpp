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

#include <algorithm>
#include <vector>

#include <pcb_stack_draw_order.h>
#include <pcbnew_settings.h>

#include <wx/utils.h>
#include <wx/dir.h>
#include <wx/filefn.h>
#include <wx/filename.h>

namespace
{
/// The position of a view layer in an order, or -1
int positionOf( const std::vector<int>& aOrder, int aViewLayer )
{
    const auto found = std::find( aOrder.begin(), aOrder.end(), aViewLayer );
    return found == aOrder.end() ? -1 : static_cast<int>( found - aOrder.begin() );
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbStackDrawOrder )


/// The layers every default order ends with: the drawing, comment and Eco layers and the numbered user layers
std::vector<PCB_LAYER_ID> userLayersTail()
{
    std::vector<PCB_LAYER_ID> tail = { Dwgs_User, Cmts_User, Eco1_User, Eco2_User };

    for( int i = 0; i < 45; ++i )
        tail.push_back( static_cast<PCB_LAYER_ID>( User_1 + 2 * i ) );

    return tail;
}


std::vector<PCB_LAYER_ID> concatenated( std::vector<PCB_LAYER_ID> aFirst, const std::vector<PCB_LAYER_ID>& aSecond )
{
    aFirst.insert( aFirst.end(), aSecond.begin(), aSecond.end() );
    return aFirst;
}


BOOST_AUTO_TEST_CASE( TwoLayerFromAboveWithFrontCopperActive )
{
    const std::vector<PCB_LAYER_ID> head = { F_SilkS,   B_SilkS, F_Cu,  B_Cu,    F_Paste, B_Paste, F_Mask,  B_Mask,
                                             Edge_Cuts, Margin,  F_Fab, F_CrtYd, F_Adhes, B_Fab,   B_CrtYd, B_Adhes };

    BOOST_CHECK( StackLayersNearestFirst( 2, F_Cu, false ) == concatenated( head, userLayersTail() ) );
}


BOOST_AUTO_TEST_CASE( FourLayerFromAboveWithAnInnerLayerActive )
{
    const std::vector<PCB_LAYER_ID> head = { F_SilkS, B_SilkS, In1_Cu,  F_Cu,   In2_Cu,    B_Cu,
                                             F_Paste, B_Paste, F_Mask,  B_Mask, Edge_Cuts, Margin,
                                             F_Fab,   F_CrtYd, F_Adhes, B_Fab,  B_CrtYd,   B_Adhes };

    BOOST_CHECK( StackLayersNearestFirst( 4, In1_Cu, false ) == concatenated( head, userLayersTail() ) );
}


BOOST_AUTO_TEST_CASE( SixLayerFlippedWithBackCopperActive )
{
    // Flipped, the back side is the viewing side and the copper runs from the bottom up
    const std::vector<PCB_LAYER_ID> head = { B_SilkS, F_SilkS, B_Cu,    In4_Cu, In3_Cu,  In2_Cu,    In1_Cu,
                                             F_Cu,    B_Paste, F_Paste, B_Mask, F_Mask,  Edge_Cuts, Margin,
                                             B_Fab,   B_CrtYd, B_Adhes, F_Fab,  F_CrtYd, F_Adhes };

    BOOST_CHECK( StackLayersNearestFirst( 6, B_Cu, true ) == concatenated( head, userLayersTail() ) );
}


BOOST_AUTO_TEST_CASE( AnActiveSilkscreenStaysAmongTheOverlays )
{
    const std::vector<PCB_LAYER_ID> order = StackLayersNearestFirst( 4, B_SilkS, false );

    BOOST_CHECK_EQUAL( order[0], F_SilkS );
    BOOST_CHECK_EQUAL( order[1], B_SilkS );
    BOOST_CHECK_EQUAL( order[2], F_Cu );
}


BOOST_AUTO_TEST_CASE( AnActiveNonCopperLayerLeadsTheCopper )
{
    for( PCB_LAYER_ID active : { F_Mask, B_Paste, F_Fab, Edge_Cuts, Dwgs_User, User_3 } )
    {
        const std::vector<PCB_LAYER_ID> order = StackLayersNearestFirst( 4, active, false );

        BOOST_CHECK_EQUAL( order[2], active );
        BOOST_CHECK_EQUAL( order[3], F_Cu );
        BOOST_CHECK_EQUAL( std::count( order.begin(), order.end(), active ), 1 );
    }
}


BOOST_AUTO_TEST_CASE( FlippedRunsTheCopperBottomUpAndSwapsTheSides )
{
    for( int copperLayerCount : { 2, 4, 6 } )
    {
        const std::vector<PCB_LAYER_ID> above = StackLayersNearestFirst( copperLayerCount, UNDEFINED_LAYER, false );
        const std::vector<PCB_LAYER_ID> flipped = StackLayersNearestFirst( copperLayerCount, UNDEFINED_LAYER, true );

        BOOST_CHECK_EQUAL( above.size(), flipped.size() );
        BOOST_CHECK_EQUAL( above.size(), static_cast<size_t>( 12 + copperLayerCount + 51 ) );

        BOOST_CHECK_EQUAL( above[0], F_SilkS );
        BOOST_CHECK_EQUAL( flipped[0], B_SilkS );

        const std::vector<PCB_LAYER_ID> aboveCopper( above.begin() + 2, above.begin() + 2 + copperLayerCount );
        std::vector<PCB_LAYER_ID>       flippedCopper( flipped.begin() + 2, flipped.begin() + 2 + copperLayerCount );

        std::reverse( flippedCopper.begin(), flippedCopper.end() );
        BOOST_CHECK( aboveCopper == flippedCopper );
        BOOST_CHECK_EQUAL( aboveCopper.front(), F_Cu );
        BOOST_CHECK_EQUAL( aboveCopper.back(), B_Cu );

        // Paste, then mask, the viewing side first, come after the copper
        const size_t afterCopper = 2 + copperLayerCount;

        BOOST_CHECK_EQUAL( above[afterCopper], F_Paste );
        BOOST_CHECK_EQUAL( above[afterCopper + 2], F_Mask );
        BOOST_CHECK_EQUAL( flipped[afterCopper], B_Paste );
        BOOST_CHECK_EQUAL( flipped[afterCopper + 2], B_Mask );
    }
}


BOOST_AUTO_TEST_CASE( OverlaysDrawOverTheActiveCopperLayerAndMaskAndPasteUnderIt )
{
    for( int copperLayerCount : { 2, 4, 6 } )
    {
        for( bool isFlipped : { false, true } )
        {
            for( PCB_LAYER_ID active : { F_Cu, B_Cu, In1_Cu } )
            {
                if( active == In1_Cu && copperLayerCount == 2 )
                    continue;

                const std::vector<int> order =
                        StackDrawOrder( copperLayerCount, active, isFlipped, STACK_DRAW_ORDER_ON );

                BOOST_TEST_CONTEXT( copperLayerCount << " layers, active " << active << ", flipped " << isFlipped )
                {
                    const int activePosition = positionOf( order, active );

                    for( PCB_LAYER_ID above : { F_SilkS, B_SilkS } )
                        BOOST_CHECK_LT( positionOf( order, above ), activePosition );

                    // The other copper, the paste, the mask and the documentation layers are behind it
                    for( PCB_LAYER_ID layer : { F_Cu, B_Cu, F_Paste, B_Paste, F_Mask, B_Mask, F_Fab, B_CrtYd } )
                    {
                        if( layer != active )
                            BOOST_CHECK_LT( activePosition, positionOf( order, layer ) );
                    }

                    // All the copper is over the paste and the mask
                    for( PCB_LAYER_ID copper : { F_Cu, B_Cu } )
                    {
                        BOOST_CHECK_LT( positionOf( order, copper ), positionOf( order, F_Paste ) );
                        BOOST_CHECK_LT( positionOf( order, copper ), positionOf( order, B_Mask ) );
                    }
                }
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheActiveGroupLeadsTheCopper )
{
    for( PCB_LAYER_ID active : { F_Cu, In2_Cu, B_Cu } )
    {
        const std::vector<int> order = StackDrawOrder( 4, active, false, STACK_DRAW_ORDER_ON );
        const std::vector<int> group = StackLayerGroup( active );
        const int              start = positionOf( order, group.front() );

        BOOST_REQUIRE_GE( start, 0 );
        BOOST_CHECK( std::equal( group.begin(), group.end(), order.begin() + start ) );

        // The two silkscreen layers, with a zone sub-layer each, come before it
        BOOST_CHECK_EQUAL( start, 4 );
    }
}


BOOST_AUTO_TEST_CASE( EveryLayerOfTheStackAppearsOnce )
{
    for( int copperLayerCount : { 2, 4, 6 } )
    {
        for( bool isFlipped : { false, true } )
        {
            const std::vector<int> order = StackDrawOrder( copperLayerCount, F_Cu, isFlipped, STACK_DRAW_ORDER_ON );

            size_t expectedSize = 0;

            for( PCB_LAYER_ID layer : StackLayersNearestFirst( copperLayerCount, F_Cu, isFlipped ) )
                expectedSize += StackLayerGroup( layer ).size();

            BOOST_CHECK_EQUAL( order.size(), expectedSize );

            std::vector<int> sorted = order;
            std::sort( sorted.begin(), sorted.end() );
            BOOST_CHECK( std::adjacent_find( sorted.begin(), sorted.end() ) == sorted.end() );
        }
    }
}


BOOST_AUTO_TEST_CASE( GroupsHoldEachLayersSublayers )
{
    const std::vector<int> technical = StackLayerGroup( F_SilkS );

    BOOST_CHECK( technical == ( std::vector<int>{ F_SilkS, ZONE_LAYER_FOR( F_SilkS ) } ) );

    const std::vector<int> inner = StackLayerGroup( In1_Cu );

    BOOST_CHECK_EQUAL( inner.size(), 7u );
    BOOST_CHECK( positionOf( inner, In1_Cu ) >= 0 );
    BOOST_CHECK( positionOf( inner, ZONE_LAYER_FOR( In1_Cu ) ) >= 0 );
    BOOST_CHECK( positionOf( inner, PAD_COPPER_LAYER_FOR( In1_Cu ) ) >= 0 );
    BOOST_CHECK( positionOf( inner, VIA_COPPER_LAYER_FOR( In1_Cu ) ) >= 0 );
    BOOST_CHECK( positionOf( inner, CLEARANCE_LAYER_FOR( In1_Cu ) ) >= 0 );

    // The outer layers carry their pad net names; the front point layer stays with the overlays
    BOOST_CHECK( positionOf( StackLayerGroup( F_Cu ), LAYER_PAD_FR_NETNAMES ) >= 0 );
    BOOST_CHECK( positionOf( StackLayerGroup( B_Cu ), LAYER_PAD_BK_NETNAMES ) >= 0 );
    BOOST_CHECK_EQUAL( positionOf( StackLayerGroup( F_Cu ), POINT_LAYER_FOR( F_Cu ) ), -1 );
}


BOOST_AUTO_TEST_CASE( DefaultClassOrderIsAltiumsSixteen )
{
    using C = LAYER_DRAWING_CLASS;

    const std::vector<LAYER_DRAWING_CLASS> expected = {
        C::MULTI_LAYER,           C::TOP_OVERLAY, C::BOTTOM_OVERLAY, C::CONNECT_LAYER,     C::CURRENT_LAYER,
        C::SIGNAL_LAYERS,         C::TOP_PASTE,   C::BOTTOM_PASTE,   C::TOP_SOLDER_MASK,   C::BOTTOM_SOLDER_MASK,
        C::INTERNAL_PLANE_LAYERS, C::DRILL_GUIDE, C::KEEP_OUT_LAYER, C::MECHANICAL_LAYERS, C::DRILL_DRAWING,
        C::VISIBLE_GRIDS
    };

    BOOST_CHECK( DefaultLayerDrawingOrder() == expected );
    BOOST_CHECK_EQUAL( expected.size(), 16u );

    // The labels are the ones the capture lists, and every class has its own key
    BOOST_CHECK_EQUAL( LayerDrawingClassLabel( C::INTERNAL_PLANE_LAYERS ), wxS( "Internal Plane Layers" ) );
    BOOST_CHECK_EQUAL( LayerDrawingClassLabel( C::KEEP_OUT_LAYER ), wxS( "Keep Out Layer" ) );

    std::vector<wxString> keys = LayerDrawingOrderToKeys( expected );
    std::sort( keys.begin(), keys.end() );
    BOOST_CHECK( std::adjacent_find( keys.begin(), keys.end() ) == keys.end() );
    BOOST_CHECK( keys.front() != wxEmptyString );
}


BOOST_AUTO_TEST_CASE( SavedOrderRoundTrips )
{
    std::vector<LAYER_DRAWING_CLASS> order = DefaultLayerDrawingOrder();

    PromoteLayerDrawingClass( order, 9 );
    DemoteLayerDrawingClass( order, 0 );
    std::swap( order.front(), order.back() );

    BOOST_CHECK( LayerDrawingOrderFromKeys( LayerDrawingOrderToKeys( order ) ) == order );
}


BOOST_AUTO_TEST_CASE( TheOrderIsSavedPerUserInThePcbEditorsSettings )
{
    // A fresh settings object has the default order and the default tab label settings
    PCBNEW_SETTINGS fresh;
    BOOST_CHECK( LayerDrawingOrderFromKeys( fresh.m_LayerDrawingOrder ) == DefaultLayerDrawingOrder() );
    BOOST_CHECK_EQUAL( fresh.m_LayerTabNameLength, 2 );
    BOOST_CHECK( !fresh.m_IsLayerTabNumberShown );

    std::vector<LAYER_DRAWING_CLASS> order = DefaultLayerDrawingOrder();
    PromoteLayerDrawingClass( order, 8 );
    PromoteLayerDrawingClass( order, 7 );

    wxFileName directory;
    directory.AssignDir( wxFileName::GetTempDir() );
    directory.AppendDir( wxString::Format( wxS( "kictium-order-%ld" ), wxGetProcessId() ) );
    BOOST_REQUIRE( directory.Mkdir( wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );

    {
        PCBNEW_SETTINGS saved;
        saved.m_LayerDrawingOrder = LayerDrawingOrderToKeys( order );
        saved.m_LayerTabNameLength = 0;
        saved.m_IsLayerTabNumberShown = true;
        BOOST_CHECK( saved.SaveToFile( directory.GetPath(), true ) );
    }

    {
        PCBNEW_SETTINGS loaded;
        BOOST_CHECK( loaded.LoadFromFile( directory.GetPath() ) );
        BOOST_CHECK( LayerDrawingOrderFromKeys( loaded.m_LayerDrawingOrder ) == order );
        BOOST_CHECK_EQUAL( loaded.m_LayerTabNameLength, 0 );
        BOOST_CHECK( loaded.m_IsLayerTabNumberShown );
    }

    wxFileName::Rmdir( directory.GetPath(), wxPATH_RMDIR_RECURSIVE );
}


BOOST_AUTO_TEST_CASE( AnEmptyOrDamagedSavedOrderReadsAsAWholeOne )
{
    using C = LAYER_DRAWING_CLASS;

    // Nothing saved is the default
    BOOST_CHECK( LayerDrawingOrderFromKeys( {} ) == DefaultLayerDrawingOrder() );

    // An unknown key and a repeat are dropped, and the classes left out come back beside their default neighbors
    const std::vector<LAYER_DRAWING_CLASS> order = LayerDrawingOrderFromKeys(
            { wxS( "top_paste" ), wxS( "nonsense" ), wxS( "top_overlay" ), wxS( "top_paste" ) } );

    BOOST_CHECK_EQUAL( order.size(), 16u );
    const auto where = [&]( LAYER_DRAWING_CLASS aClass )
    {
        return std::find( order.begin(), order.end(), aClass ) - order.begin();
    };

    // The order the file gave is kept, and a class it lacked sits before its default successor
    BOOST_CHECK_LT( where( C::TOP_PASTE ), where( C::TOP_OVERLAY ) );
    BOOST_CHECK_LT( where( C::MULTI_LAYER ), where( C::TOP_OVERLAY ) );
    BOOST_CHECK_LT( where( C::BOTTOM_OVERLAY ), where( C::TOP_PASTE ) );
    BOOST_CHECK( std::count( order.begin(), order.end(), C::TOP_PASTE ) == 1 );

    std::vector<LAYER_DRAWING_CLASS> sorted = order;
    std::sort( sorted.begin(), sorted.end() );
    BOOST_CHECK( std::adjacent_find( sorted.begin(), sorted.end() ) == sorted.end() );
}


BOOST_AUTO_TEST_CASE( PromoteAndDemoteMoveOnePlaceAndStopAtTheEnds )
{
    std::vector<LAYER_DRAWING_CLASS> order = DefaultLayerDrawingOrder();

    BOOST_CHECK_EQUAL( PromoteLayerDrawingClass( order, 0 ), 0u );
    BOOST_CHECK( order == DefaultLayerDrawingOrder() );

    BOOST_CHECK_EQUAL( DemoteLayerDrawingClass( order, 15 ), 15u );
    BOOST_CHECK( order == DefaultLayerDrawingOrder() );

    BOOST_CHECK_EQUAL( PromoteLayerDrawingClass( order, 6 ), 5u );
    BOOST_CHECK( order[5] == LAYER_DRAWING_CLASS::TOP_PASTE );
    BOOST_CHECK( order[6] == LAYER_DRAWING_CLASS::SIGNAL_LAYERS );

    BOOST_CHECK_EQUAL( DemoteLayerDrawingClass( order, 5 ), 6u );
    BOOST_CHECK( order == DefaultLayerDrawingOrder() );
}


BOOST_AUTO_TEST_CASE( PromotingAClassMovesItsLayersInTheDrawOrder )
{
    using C = LAYER_DRAWING_CLASS;

    // Promote the solder mask over the signal layers: three promotions of the top mask, from index 8 to 5
    std::vector<LAYER_DRAWING_CLASS> order = DefaultLayerDrawingOrder();
    size_t                           index = 8;

    for( int i = 0; i < 3; ++i )
        index = PromoteLayerDrawingClass( order, index );

    BOOST_REQUIRE( order[5] == C::TOP_SOLDER_MASK );

    const std::vector<PCB_LAYER_ID> maskOver = StackLayersNearestFirst( 2, UNDEFINED_LAYER, false, order );
    const auto                      position = [&]( PCB_LAYER_ID aLayer )
    {
        return std::find( maskOver.begin(), maskOver.end(), aLayer ) - maskOver.begin();
    };

    BOOST_CHECK_LT( position( F_Mask ), position( F_Cu ) );
    BOOST_CHECK_LT( position( F_SilkS ), position( F_Mask ) );
    BOOST_CHECK_LT( position( F_Cu ), position( F_Paste ) );

    // Default puts it back behind the copper
    const std::vector<PCB_LAYER_ID> back =
            StackLayersNearestFirst( 2, UNDEFINED_LAYER, false, DefaultLayerDrawingOrder() );
    BOOST_CHECK( back == StackLayersNearestFirst( 2, UNDEFINED_LAYER, false ) );
    BOOST_CHECK( std::find( back.begin(), back.end(), F_Cu ) < std::find( back.begin(), back.end(), F_Mask ) );
}


BOOST_AUTO_TEST_CASE( TopAndBottomMeanNearAndFarWhenFlipped )
{
    using C = LAYER_DRAWING_CLASS;

    // The bottom overlay promoted over the top one: the far side's silkscreen is first, seen from either side
    std::vector<LAYER_DRAWING_CLASS> order = DefaultLayerDrawingOrder();
    PromoteLayerDrawingClass( order, 2 );

    BOOST_REQUIRE( order[1] == C::BOTTOM_OVERLAY );
    BOOST_CHECK_EQUAL( StackLayersNearestFirst( 2, F_Cu, false, order ).front(), B_SilkS );
    BOOST_CHECK_EQUAL( StackLayersNearestFirst( 2, F_Cu, true, order ).front(), F_SilkS );
}


BOOST_AUTO_TEST_CASE( PlaneLayersFollowTheirOwnClass )
{
    using C = LAYER_DRAWING_CLASS;

    LSET planes;
    planes.set( In1_Cu );

    // In the default order the planes come after the mask, behind the signal layers and the paste
    std::vector<PCB_LAYER_ID> order = StackLayersNearestFirst( 4, F_Cu, false, {}, planes );
    BOOST_CHECK( std::find( order.begin(), order.end(), In1_Cu ) > std::find( order.begin(), order.end(), B_Mask ) );
    BOOST_CHECK( std::find( order.begin(), order.end(), B_Cu ) < std::find( order.begin(), order.end(), F_Paste ) );

    // Promoted over the signal layers, they lead the copper
    std::vector<LAYER_DRAWING_CLASS> classes = DefaultLayerDrawingOrder();
    size_t                           index = 10;

    while( index > 5 )
        index = PromoteLayerDrawingClass( classes, index );

    BOOST_REQUIRE( classes[5] == C::INTERNAL_PLANE_LAYERS );

    order = StackLayersNearestFirst( 4, F_Cu, false, classes, planes );
    BOOST_CHECK( std::find( order.begin(), order.end(), In1_Cu ) < std::find( order.begin(), order.end(), B_Cu ) );

    // Every layer still appears once
    std::vector<PCB_LAYER_ID> sorted = order;
    std::sort( sorted.begin(), sorted.end() );
    BOOST_CHECK( std::adjacent_find( sorted.begin(), sorted.end() ) == sorted.end() );
}


BOOST_AUTO_TEST_CASE( TheCurrentLayerClassSetsWhereTheActiveLayerGoes )
{
    using C = LAYER_DRAWING_CLASS;

    // Demote Current Layer under the signal layers: F.Cu active is then found by its own class, not ahead of B.Cu
    std::vector<LAYER_DRAWING_CLASS> classes = DefaultLayerDrawingOrder();
    DemoteLayerDrawingClass( classes, 4 );
    BOOST_REQUIRE( classes[5] == C::CURRENT_LAYER );

    // B.Cu active: the signal layers come first in stack order (F.Cu, B.Cu) either way, so use an inner layer
    const std::vector<PCB_LAYER_ID> order = StackLayersNearestFirst( 4, In2_Cu, false, classes );

    BOOST_CHECK( std::find( order.begin(), order.end(), In2_Cu ) > std::find( order.begin(), order.end(), In1_Cu ) );
    BOOST_CHECK( std::find( order.begin(), order.end(), F_Cu ) < std::find( order.begin(), order.end(), In1_Cu ) );
}


BOOST_AUTO_TEST_CASE( DefaultSettingIsOn )
{
    BOOST_CHECK( !StackDrawOrder( 4, F_Cu, false, STACK_DRAW_ORDER_DEFAULT ).empty() );
    BOOST_CHECK( !StackDrawOrder( 4, B_Cu, true, STACK_DRAW_ORDER_DEFAULT ).empty() );
}


BOOST_AUTO_TEST_CASE( SettingIsTriState )
{
    BOOST_CHECK( IsStackDrawOrderOn( STACK_DRAW_ORDER_DEFAULT ) );
    BOOST_CHECK( !IsStackDrawOrderOn( STACK_DRAW_ORDER_OFF ) );
    BOOST_CHECK( IsStackDrawOrderOn( STACK_DRAW_ORDER_ON ) );

    // A stored value that is none of the three counts as the default
    BOOST_CHECK( IsStackDrawOrderOn( 7 ) );

    BOOST_CHECK( StackDrawOrder( 4, F_Cu, false, STACK_DRAW_ORDER_OFF ).empty() );
}


BOOST_AUTO_TEST_SUITE_END()
