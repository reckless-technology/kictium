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
 * The router's track width, pair gap and via sizes follow the design rules of the layer, the net and the place it is
 * routing (#1140; KiCad's commit 286905e495, by Seneral, reworks the same in its own code).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <project/net_settings.h>
#include <zone.h>

#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_placement_algo.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>
#include <router/pns_via.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <memory>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// A four-layer board built here: a through-hole pad of the net "SIG" and a pair of them, "D_P" and "D_N", with the
/// default net class 0.25 mm wide, 0.6/0.3 mm vias and a 0.2 mm wide, 0.25 mm spaced pair
struct RULE_SIZES_FIXTURE
{
    RULE_SIZES_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 4 );

        BOARD_DESIGN_SETTINGS&    bds = m_board.GetDesignSettings();
        std::shared_ptr<NETCLASS> netClass = bds.m_NetSettings->GetDefaultNetclass();
        netClass->SetTrackWidth( mm( 0.25 ) );
        netClass->SetClearance( mm( 0.2 ) );
        netClass->SetViaDiameter( mm( 0.6 ) );
        netClass->SetViaDrill( mm( 0.3 ) );
        netClass->SetDiffPairWidth( mm( 0.2 ) );
        netClass->SetDiffPairGap( mm( 0.25 ) );

        m_signal = addNet( wxT( "SIG" ), 1 );
        m_positive = addNet( wxT( "D_P" ), 2 );
        m_negative = addNet( wxT( "D_N" ), 3 );

        m_signalPad = addPad( m_signal, { mm( 10 ), mm( 10 ) } );
        m_positivePad = addPad( m_positive, { mm( 10 ), mm( 20 ) } );
        m_negativePad = addPad( m_negative, { mm( 10 ), mm( 22 ) } );
    }

    NETINFO_ITEM* addNet( const wxString& aName, int aCode )
    {
        NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, aName, aCode );
        m_board.Add( net );
        net->SetNetClass( m_board.GetDesignSettings().m_NetSettings->GetDefaultNetclass() );
        return net;
    }

    PAD* addPad( NETINFO_ITEM* aNet, const VECTOR2I& aPosition )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::PTH );
        pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
        pad->SetSize( F_Cu, VECTOR2I( mm( 1.5 ), mm( 1.5 ) ) );
        pad->SetDrillSize( VECTOR2I( mm( 0.8 ), mm( 0.8 ) ) );
        pad->SetLayerSet( PAD::PTHMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        return pad;
    }

    /// Give the board the rules in @a aRules, on top of the net class's own, and start a router on it
    void load( const wxString& aRules, PNS::ROUTER_MODE aMode = PNS::PNS_MODE_ROUTE_SINGLE )
    {
        wxFileName path( wxFileName::CreateTempFileName( wxT( "kictium-1140-" ) ) );
        path.SetExt( wxT( "kicad_dru" ) );

        {
            wxFFile file( path.GetFullPath(), wxT( "w" ) );
            BOOST_REQUIRE( file.IsOpened() );
            file.Write( wxT( "(version 1)\n" ) + aRules );
        }

        BOARD_DESIGN_SETTINGS&      bds = m_board.GetDesignSettings();
        std::shared_ptr<DRC_ENGINE> engine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        engine->InitEngine( path );
        bds.m_DRCEngine = engine;
        wxRemoveFile( path.GetFullPath() );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.SetMode( aMode );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    /// A rule area named @a aName over the rectangle between two corners, on every copper layer
    void addArea( const wxString& aName, const VECTOR2I& aTopLeft, const VECTOR2I& aBottomRight )
    {
        ZONE* area = new ZONE( &m_board );
        area->SetIsRuleArea( true );
        area->SetZoneName( aName );
        area->SetLayerSet( LSET::AllCuMask( 4 ) );
        area->Outline()->NewOutline();
        area->Outline()->Append( aTopLeft );
        area->Outline()->Append( { aBottomRight.x, aTopLeft.y } );
        area->Outline()->Append( aBottomRight );
        area->Outline()->Append( { aTopLeft.x, aBottomRight.y } );
        m_board.Add( area );
    }

    int layer( PCB_LAYER_ID aLayer ) { return m_iface.GetPNSLayerFromBoardLayer( aLayer ); }

    PNS::ITEM* item( const PAD* aPad ) { return m_router.GetWorld()->FindItemByParent( aPad ); }

    /// The sizes a route takes when it starts, as the routing tool asks for them
    PNS::SIZES_SETTINGS startSizes( PNS::ITEM* aStartItem, PCB_LAYER_ID aLayer, const VECTOR2I& aPoint )
    {
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        m_iface.SetStartLayerFromPCBNew( aLayer );
        BOOST_REQUIRE( m_iface.ImportSizes( sizes, aStartItem, nullptr, aPoint ) );
        return sizes;
    }

    /// Start a route from @a aPad on the front layer, as the routing tool does
    void startRoute( const PAD* aPad )
    {
        PNS::ITEM* start = item( aPad );
        m_router.UpdateSizes( startSizes( start, F_Cu, aPad->GetPosition() ) );
        BOOST_REQUIRE_MESSAGE( m_router.StartRouting( aPad->GetPosition(), start, layer( F_Cu ) ),
                               m_router.FailureReason() );
    }

    /// The sizes the routing tool asks for when a width or via size is changed while routing
    PNS::SIZES_SETTINGS resize( PNS::ITEM* aStartItem )
    {
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        BOOST_REQUIRE( m_iface.ImportRouteSizes( m_router, sizes, aStartItem, m_router.Placer()->CurrentEnd() ) );
        return sizes;
    }

    PNS::ROUTING_SETTINGS m_settings;
    BOARD                 m_board;
    NETINFO_ITEM*         m_signal = nullptr;
    NETINFO_ITEM*         m_positive = nullptr;
    NETINFO_ITEM*         m_negative = nullptr;
    PAD*                  m_signalPad = nullptr;
    PAD*                  m_positivePad = nullptr;
    PAD*                  m_negativePad = nullptr;
    PNS_KICAD_IFACE_BASE  m_iface;
    PNS::ROUTER           m_router;
};


const wxChar* const LAYER_WIDTHS = wxT( "(rule front (layer F.Cu) (constraint track_width (opt 0.3mm)))\n"
                                        "(rule back (layer B.Cu) (constraint track_width (opt 0.4mm)))\n" );

const wxChar* const LAYER_PAIRS =
        wxT( "(rule front (layer F.Cu) (constraint track_width (opt 0.21mm)) (constraint diff_pair_gap (opt 0.26mm))"
             " (condition \"A.inDiffPair('*')\"))\n"
             "(rule back (layer B.Cu) (constraint track_width (opt 0.35mm)) (constraint diff_pair_gap (opt 0.4mm))"
             " (condition \"A.inDiffPair('*')\"))\n" );
} // namespace


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesWidthOfTheLayerBeingRouted, RULE_SIZES_FIXTURE )
{
    load( LAYER_WIDTHS );
    startRoute( m_signalPad );
    BOOST_CHECK_EQUAL( m_router.Sizes().TrackWidth(), mm( 0.3 ) );

    BOOST_REQUIRE( m_router.SwitchLayer( layer( B_Cu ) ) );
    BOOST_CHECK_EQUAL( resize( item( m_signalPad ) ).TrackWidth(), mm( 0.4 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesPairOfTheLayerBeingRouted, RULE_SIZES_FIXTURE )
{
    load( LAYER_PAIRS, PNS::PNS_MODE_ROUTE_DIFF_PAIR );
    startRoute( m_positivePad );
    BOOST_CHECK_EQUAL( m_router.Sizes().DiffPairWidth(), mm( 0.21 ) );
    BOOST_CHECK_EQUAL( m_router.Sizes().DiffPairGap(), mm( 0.26 ) );

    // A pair changes layer only at vias: put them down, which fixes the first segment, and go on from the back
    PNS::SIZES_SETTINGS viaSizes( m_router.Sizes() );
    viaSizes.ClearLayerPairs();
    viaSizes.AddLayerPair( layer( F_Cu ), layer( B_Cu ) );
    m_router.UpdateSizes( viaSizes );
    m_router.ToggleViaPlacement();

    const VECTOR2I corner( mm( 20 ), mm( 20 ) );
    BOOST_REQUIRE( m_router.Move( corner, nullptr ) );
    m_router.FixRoute( corner, nullptr, false, false );
    BOOST_REQUIRE( m_router.RoutingInProgress() );
    BOOST_REQUIRE( m_router.SwitchLayer( layer( B_Cu ) ) );

    const PNS::SIZES_SETTINGS sizes = resize( nullptr );
    BOOST_CHECK_EQUAL( sizes.DiffPairWidth(), mm( 0.35 ) );
    BOOST_CHECK_EQUAL( sizes.DiffPairGap(), mm( 0.4 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesFromEmptySpace, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule back (layer B.Cu) (constraint track_width (opt 0.4mm)) (constraint via_diameter (opt 0.9mm))"
               " (constraint hole_size (opt 0.5mm)) (constraint clearance (min 0.3mm)))\n" ) );

    const PNS::SIZES_SETTINGS sizes = startSizes( nullptr, B_Cu, { mm( 30 ), mm( 10 ) } );
    BOOST_CHECK_EQUAL( sizes.TrackWidth(), mm( 0.4 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDiameter(), mm( 0.9 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDrill(), mm( 0.5 ) );
    BOOST_CHECK_EQUAL( sizes.Clearance(), mm( 0.3 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesFromEmptySpaceInARuleArea, RULE_SIZES_FIXTURE )
{
    addArea( wxT( "dense" ), { mm( 28 ), mm( 8 ) }, { mm( 32 ), mm( 12 ) } );
    load( wxT( "(rule dense (constraint track_width (opt 0.22mm)) (constraint via_diameter (opt 0.55mm))"
               " (condition \"A.intersectsArea('dense')\"))\n" ) );

    const PNS::SIZES_SETTINGS inside = startSizes( nullptr, F_Cu, { mm( 30 ), mm( 10 ) } );
    BOOST_CHECK_EQUAL( inside.TrackWidth(), mm( 0.22 ) );
    BOOST_CHECK_EQUAL( inside.ViaDiameter(), mm( 0.55 ) );

    const PNS::SIZES_SETTINGS outside = startSizes( nullptr, F_Cu, { mm( 40 ), mm( 10 ) } );
    BOOST_CHECK_EQUAL( outside.TrackWidth(), mm( 0.25 ) );
    BOOST_CHECK_EQUAL( outside.ViaDiameter(), mm( 0.6 ) );
}


// Without rules of the board's own, a route started in empty space keeps the default net class's sizes
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesFromEmptySpaceWithoutRules, RULE_SIZES_FIXTURE )
{
    load( wxEmptyString );

    const PNS::SIZES_SETTINGS sizes = startSizes( nullptr, B_Cu, { mm( 30 ), mm( 10 ) } );
    BOOST_CHECK_EQUAL( sizes.TrackWidth(), mm( 0.25 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDiameter(), mm( 0.6 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDrill(), mm( 0.3 ) );
    BOOST_CHECK_EQUAL( sizes.Clearance(), mm( 0.2 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesAfterTheFirstSegment, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule signal (constraint track_width (opt 0.5mm)) (constraint via_diameter (opt 0.9mm))"
               " (constraint hole_size (opt 0.5mm)) (condition \"A.NetName == 'SIG'\"))\n" ) );
    startRoute( m_signalPad );

    const VECTOR2I corner( mm( 15 ), mm( 10 ) );
    BOOST_REQUIRE( m_router.Move( corner, nullptr ) );
    m_router.FixRoute( corner, nullptr, false, false );
    BOOST_REQUIRE( m_router.RoutingInProgress() );

    // The tool forgets the start item once a segment is fixed
    const PNS::SIZES_SETTINGS sizes = resize( nullptr );
    BOOST_CHECK_EQUAL( sizes.TrackWidth(), mm( 0.5 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDiameter(), mm( 0.9 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDrill(), mm( 0.5 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaGapFollowsClearance, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule vias (layer F.Cu) (constraint clearance (min 0.55mm))"
               " (condition \"A.Type == 'Via' && B.Type == 'Via'\"))\n" ),
          PNS::PNS_MODE_ROUTE_DIFF_PAIR );

    const PNS::SIZES_SETTINGS front = startSizes( item( m_positivePad ), F_Cu, m_positivePad->GetPosition() );
    BOOST_CHECK_EQUAL( front.DiffPairViaGap(), mm( 0.55 ) );
    BOOST_CHECK_EQUAL( front.DiffPairGap(), mm( 0.25 ) );
}


// Without rules of the board's own, the pair's vias stand apart by the net class's gap
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaGapWithoutRules, RULE_SIZES_FIXTURE )
{
    load( wxEmptyString, PNS::PNS_MODE_ROUTE_DIFF_PAIR );

    const PNS::SIZES_SETTINGS sizes = startSizes( item( m_positivePad ), F_Cu, m_positivePad->GetPosition() );
    BOOST_CHECK_EQUAL( sizes.DiffPairViaGap(), mm( 0.25 ) );
}


// A through via of the pair crosses every copper layer, so a rule of any of them holds between the two vias, not only
// a rule of the layer being routed
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaGapOfAnInnerLayer, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule vias (layer In2.Cu) (constraint clearance (min 0.55mm))"
               " (condition \"A.Type == 'Via' && B.Type == 'Via'\"))\n" ),
          PNS::PNS_MODE_ROUTE_DIFF_PAIR );

    const PNS::SIZES_SETTINGS sizes = startSizes( item( m_positivePad ), F_Cu, m_positivePad->GetPosition() );
    BOOST_CHECK_EQUAL( sizes.EffectiveDiffPairViaGap(), mm( 0.55 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaGapOfTheFarSide, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule vias (layer B.Cu) (constraint clearance (min 0.6mm))"
               " (condition \"A.Type == 'Via' && B.Type == 'Via'\"))\n" ),
          PNS::PNS_MODE_ROUTE_DIFF_PAIR );

    const PNS::SIZES_SETTINGS sizes = startSizes( item( m_positivePad ), F_Cu, m_positivePad->GetPosition() );
    BOOST_CHECK_EQUAL( sizes.EffectiveDiffPairViaGap(), mm( 0.6 ) );
}


// The gap follows the via on the cursor: a blind via that stops above the rule's layer does not take the rule
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaGapOfTheViaOnTheCursor, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule vias (layer In2.Cu) (constraint clearance (min 0.55mm))"
               " (condition \"A.Type == 'Via' && B.Type == 'Via'\"))\n" ),
          PNS::PNS_MODE_ROUTE_DIFF_PAIR );
    startRoute( m_positivePad );

    auto gapWithVia = [&]( VIATYPE aType, PCB_LAYER_ID aBottom )
    {
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.ClearLayerPairs();
        sizes.AddLayerPair( layer( F_Cu ), layer( aBottom ) );
        sizes.SetViaType( aType );
        m_router.UpdateSizes( sizes );
        return m_router.Sizes().EffectiveDiffPairViaGap();
    };

    BOOST_CHECK_EQUAL( gapWithVia( VIATYPE::BLIND, In1_Cu ), mm( 0.25 ) );
    BOOST_CHECK_EQUAL( gapWithVia( VIATYPE::BLIND, In2_Cu ), mm( 0.55 ) );
    BOOST_CHECK_EQUAL( gapWithVia( VIATYPE::BLIND, In1_Cu ), mm( 0.25 ) );
    BOOST_CHECK_EQUAL( gapWithVia( VIATYPE::THROUGH, B_Cu ), mm( 0.55 ) );
}


// The vias the router puts down stand as far apart as the rule asks, so the design rules check has nothing to report
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesRoutedPairViasKeepTheClearance, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule vias (layer In2.Cu) (constraint clearance (min 0.55mm))"
               " (condition \"A.Type == 'Via' && B.Type == 'Via'\"))\n" ),
          PNS::PNS_MODE_ROUTE_DIFF_PAIR );
    startRoute( m_positivePad );

    PNS::SIZES_SETTINGS viaSizes( m_router.Sizes() );
    viaSizes.ClearLayerPairs();
    viaSizes.AddLayerPair( layer( F_Cu ), layer( B_Cu ) );
    m_router.UpdateSizes( viaSizes );
    m_router.ToggleViaPlacement();
    BOOST_REQUIRE( m_router.Move( { mm( 20 ), mm( 21 ) }, nullptr ) );

    const PNS::ITEM_SET traces = m_router.Placer()->Traces();
    BOOST_REQUIRE_EQUAL( traces.Size(), 2 );

    const PNS::LINE* positive = static_cast<const PNS::LINE*>( traces[0] );
    const PNS::LINE* negative = static_cast<const PNS::LINE*>( traces[1] );
    BOOST_REQUIRE( positive->EndsWithVia() );
    BOOST_REQUIRE( negative->EndsWithVia() );

    const double between = ( positive->Via().Pos() - negative->Via().Pos() ).EuclideanNorm() - mm( 0.6 );

    // Within the rounding of two via positions
    BOOST_CHECK_GE( between, mm( 0.55 ) - 2 );
}


// A change of layer leaves the gap of the net class where no rule asks for more
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaGapOfALayerWithoutARule, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule inner (layer In1.Cu) (constraint clearance (min 0.55mm))"
               " (condition \"A.Type == 'Track' && B.Type == 'Via'\"))\n" ),
          PNS::PNS_MODE_ROUTE_DIFF_PAIR );

    const PNS::SIZES_SETTINGS sizes = startSizes( item( m_positivePad ), F_Cu, m_positivePad->GetPosition() );
    BOOST_CHECK_EQUAL( sizes.EffectiveDiffPairViaGap(), mm( 0.25 ) );
}


BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaRuleOfTheViaType, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule blind (constraint via_diameter (opt 1.1mm)) (constraint hole_size (opt 0.55mm))"
               " (condition \"A.Via_Type == 'Blind'\"))\n" ) );

    PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
    sizes.SetViaType( VIATYPE::BLIND );
    m_iface.SetStartLayerFromPCBNew( F_Cu );
    BOOST_REQUIRE( m_iface.ImportSizes( sizes, item( m_signalPad ), nullptr, m_signalPad->GetPosition() ) );
    BOOST_CHECK_EQUAL( sizes.ViaDiameter(), mm( 1.1 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDrill(), mm( 0.55 ) );
}


// The clearance of a via the router is placing, which has no board item yet, is its own type's
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesViaClearanceOfTheViaType, RULE_SIZES_FIXTURE )
{
    load( wxT( "(rule blind (constraint clearance (min 0.6mm)) (condition \"A.Via_Type == 'Blind'\"))\n" ) );

    PNS::SEGMENT track;
    track.SetNet( m_positive );
    track.SetLayer( layer( F_Cu ) );
    track.SetWidth( mm( 0.2 ) );
    track.SetEnds( { mm( 30 ), mm( 10 ) }, { mm( 35 ), mm( 10 ) } );

    for( VIATYPE type : { VIATYPE::BLIND, VIATYPE::THROUGH, VIATYPE::BLIND } )
    {
        PNS::VIA via( { mm( 30 ), mm( 11 ) }, PNS_LAYER_RANGE( layer( F_Cu ), layer( In1_Cu ) ), mm( 0.6 ), mm( 0.3 ),
                      m_signal, type );

        BOOST_CHECK_EQUAL( m_router.GetRuleResolver()->Clearance( &via, &track, false ),
                           type == VIATYPE::BLIND ? mm( 0.6 ) : mm( 0.2 ) );
    }
}


// A width, a via or a pair chosen by hand wins over a rule's preferred value
BOOST_FIXTURE_TEST_CASE( PNSRuleSizesChosenByHandWin, RULE_SIZES_FIXTURE )
{
    BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();
    bds.m_TrackWidthList = { 0, mm( 0.45 ) };
    bds.m_ViasDimensionsList = { VIA_DIMENSION( 0, 0 ), VIA_DIMENSION( mm( 1.0 ), mm( 0.45 ) ) };
    bds.m_DiffPairDimensionsList = { DIFF_PAIR_DIMENSION( 0, 0, 0 ),
                                     DIFF_PAIR_DIMENSION( mm( 0.3 ), mm( 0.3 ), mm( 0.32 ) ) };
    bds.SetTrackWidthIndex( 1 );
    bds.SetViaSizeIndex( 1 );
    bds.SetDiffPairIndex( 1 );

    load( wxT( "(rule all (constraint track_width (opt 0.5mm)) (constraint via_diameter (opt 0.9mm))"
               " (constraint hole_size (opt 0.5mm)) (constraint diff_pair_gap (opt 0.4mm))"
               " (constraint clearance (min 0.6mm)) )\n" ) );

    startRoute( m_signalPad );
    const VECTOR2I corner( mm( 15 ), mm( 10 ) );
    BOOST_REQUIRE( m_router.Move( corner, nullptr ) );
    m_router.FixRoute( corner, nullptr, false, false );
    BOOST_REQUIRE( m_router.RoutingInProgress() );

    const PNS::SIZES_SETTINGS sizes = resize( nullptr );
    BOOST_CHECK_EQUAL( sizes.TrackWidth(), mm( 0.45 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDiameter(), mm( 1.0 ) );
    BOOST_CHECK_EQUAL( sizes.ViaDrill(), mm( 0.45 ) );
    BOOST_CHECK_EQUAL( sizes.DiffPairWidth(), mm( 0.3 ) );
    BOOST_CHECK_EQUAL( sizes.DiffPairGap(), mm( 0.3 ) );
    BOOST_CHECK_EQUAL( sizes.DiffPairViaGap(), mm( 0.32 ) );
}
