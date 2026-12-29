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
 * @file
 * The via the routing line names (#1108): the via on the cursor while there is one; once that via is placed, toggled
 * off or left behind by the route's end, a through via with the sizes a through via takes and where they come from,
 * though the router's sizes keep the old via's type, diameter and drill.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <netclass.h>
#include <pcb_track_types.h>
#include <project/net_settings.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>
#include <router/via_type_choice.h>
#include <settings/settings_manager.h>
#include <widgets/pcb_heads_up_model.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <tuple>
#include <vector>

namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// The editor's router interface with nothing drawn and nothing committed to a view
class VIEWLESS_IFACE : public PNS_KICAD_IFACE
{
public:
    void EraseView() override {}
    bool IsAnyLayerVisible( const PNS_LAYER_RANGE& aLayer [[maybe_unused]] ) const override { return true; }
    bool IsItemVisible( const PNS::ITEM* aItem [[maybe_unused]] ) const override { return true; }
    void HideItem( PNS::ITEM* aItem [[maybe_unused]] ) override {}

    void DisplayItem( const PNS::ITEM* aItem [[maybe_unused]], int aClearance [[maybe_unused]],
                      bool aEdit [[maybe_unused]] = false, int aFlags [[maybe_unused]] = 0 ) override
    {
    }

    void DisplayPathLine( const SHAPE_LINE_CHAIN& aLine [[maybe_unused]], int aImportance [[maybe_unused]] ) override {}

    void DisplayRatline( const SHAPE_LINE_CHAIN& aRatline [[maybe_unused]],
                         PNS::NET_HANDLE         aNet [[maybe_unused]] ) override
    {
    }

    void      UpdateNet( PNS::NET_HANDLE aNet [[maybe_unused]] ) override {}
    EDA_UNITS GetUnits() const override { return EDA_UNITS::MM; }
    void      AddItem( PNS::ITEM* aItem [[maybe_unused]] ) override {}
    void      RemoveItem( PNS::ITEM* aItem [[maybe_unused]] ) override {}
    void      UpdateItem( PNS::ITEM* aItem [[maybe_unused]] ) override {}
    void      Commit() override {}
};


/// A four-layer board with one pad to route from, a through via and a micro via of different sizes in its net class,
/// and the router ready to route from the pad
struct VIA_TYPE_FIXTURE
{
    VIA_TYPE_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 4 );

        // A through via and a micro via of different sizes, both from the net class
        BOARD_DESIGN_SETTINGS&    bds = m_board.GetDesignSettings();
        std::shared_ptr<NETCLASS> netClass = bds.m_NetSettings->GetDefaultNetclass();
        netClass->SetViaDiameter( mm( 0.8 ) );
        netClass->SetViaDrill( mm( 0.4 ) );
        netClass->SetuViaDiameter( mm( 0.3 ) );
        netClass->SetuViaDrill( mm( 0.1 ) );
        loadNoRules();

        m_net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( m_net );
        NETINFO_ITEM* net = m_net;

        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        m_board.Add( footprint );

        m_pad = new PAD( footprint );
        m_pad->SetAttribute( PAD_ATTRIB::SMD );
        m_pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        m_pad->SetSize( F_Cu, VECTOR2I( mm( 2 ), mm( 2 ) ) );
        m_pad->SetLayerSet( PAD::SMDMask() );
        m_pad->SetNet( net );
        m_pad->SetPosition( footprint->GetPosition() );
        footprint->Add( m_pad );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    /// Give the board a rules engine with only the net class's implicit rules, as a project with no rules file has
    void loadNoRules()
    {
        wxFileName path( wxFileName::CreateTempFileName( wxT( "kictium-1108-" ) ) );
        path.SetExt( wxT( "kicad_dru" ) );

        {
            wxFFile file( path.GetFullPath(), wxT( "w" ) );
            BOOST_REQUIRE( file.IsOpened() );
            file.Write( wxT( "(version 1)\n" ) );
        }

        BOARD_DESIGN_SETTINGS&      settings = m_board.GetDesignSettings();
        std::shared_ptr<DRC_ENGINE> engine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
        engine->InitEngine( path );
        settings.m_DRCEngine = engine;
        wxRemoveFile( path.GetFullPath() );
    }

    void startRoute()
    {
        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( m_pad );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        m_iface.SetStartLayerFromPCBNew( F_Cu );
        BOOST_REQUIRE( m_iface.ImportSizes( sizes, start, nullptr, m_pad->GetPosition() ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE( m_router.StartRouting( m_pad->GetPosition(), start, layer( F_Cu ) ) );
    }

    /// Put a via of @a aType from the outer layer to the first inner one on the cursor, with the sizes that type takes,
    /// as the via commands do
    void putViaOnCursor( VIATYPE aType )
    {
        const VIA_SIZES     viaSizes = ViaSizesForType( m_board, aType, change(), m_net );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.SetViaDiameter( viaSizes.diameter );
        sizes.SetViaDrill( viaSizes.drill );
        sizes.SetViaType( aType );
        sizes.ClearLayerPairs();
        sizes.AddLayerPair( layer( F_Cu ), layer( In1_Cu ) );
        m_router.UpdateSizes( sizes );

        if( !m_router.IsPlacingVia() )
            m_router.ToggleViaPlacement();

        BOOST_REQUIRE( m_router.Move( VECTOR2I( mm( 15 ), mm( 10 ) ), nullptr ) );
        BOOST_REQUIRE( m_router.IsPlacingVia() );
    }

    void putBlindViaOnCursor() { putViaOnCursor( VIATYPE::BLIND ); }

    /// The layers the routing line shows: the route's layer and the first inner one
    VIA_LAYER_CHANGE change() const { return VIA_LAYER_CHANGE{ F_Cu, F_Cu, In1_Cu }; }

    int layer( PCB_LAYER_ID aLayer ) { return m_iface.GetPNSLayerFromBoardLayer( aLayer ); }

    /// The type the routing line names now
    VIATYPE shownType() { return HeadsUpViaType( m_router.Sizes().ViaType(), m_router.IsPlacingVia(), m_nextType ); }

    /// The routing line, built as the routing tool builds it
    HEADS_UP_ROUTE line()
    {
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );

        HeadsUpShowNextVia( sizes, m_router.IsPlacingVia(), m_nextType,
                            [&]( VIATYPE aType )
                            {
                                const VIA_SIZES next = m_viaSizes.Get( m_board, aType, change(), m_net );
                                return std::pair<int, int>( next.diameter, next.drill );
                            } );

        const BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        return HeadsUpRouteFromRouter(
                m_settings, sizes, false, HEADS_UP_WIDTH_SOURCE::USER,
                HeadsUpViaSizeSource( sizes.ViaType(), bds.UseCustomTrackViaSize(), bds.UseNetClassVia() ),
                wxT( "F.Cu" ), wxT( "In1.Cu" ), wxT( "SIG" ), 0, HEADS_UP_ROUTE_LENGTHS(), true );
    }

    HEADS_UP_VIA_TYPE lineViaType() { return line().viaType; }

    /// Use the size list's own via size, not the net class's
    void chooseListedViaSize()
    {
        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        // The list's first entry stands for the net class's size, as a board's always does
        if( bds.m_ViasDimensionsList.empty() )
            bds.m_ViasDimensionsList.emplace_back();

        bds.m_ViasDimensionsList.emplace_back( mm( 1.0 ), mm( 0.5 ) );
        bds.SetViaSizeIndex( static_cast<int>( bds.m_ViasDimensionsList.size() ) - 1 );
    }

    SETTINGS_MANAGER      m_settingsManager;
    BOARD                 m_board;
    PNS::ROUTING_SETTINGS m_settings;
    VIEWLESS_IFACE        m_iface;
    PNS::ROUTER           m_router;
    VIA_SIZES_CACHE       m_viaSizes;
    VIATYPE               m_nextType = VIATYPE::THROUGH; ///< what the next layer change would give
    NETINFO_ITEM*         m_net = nullptr;
    PAD*                  m_pad = nullptr;
};
} // namespace


BOOST_AUTO_TEST_SUITE( HeadsUpNextVia )


BOOST_AUTO_TEST_CASE( TheViaOnTheCursorIsNamedByItsTypeAndNoViaByTheNextOne )
{
    for( VIATYPE type : { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::BURIED, VIATYPE::MICROVIA } )
    {
        BOOST_TEST_INFO( "type " << static_cast<int>( type ) );
        for( VIATYPE next : { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::BURIED, VIATYPE::MICROVIA } )
        {
            BOOST_CHECK( HeadsUpViaType( type, true, next ) == type );
            BOOST_CHECK( HeadsUpViaType( type, false, next ) == next );
        }
    }
}


BOOST_FIXTURE_TEST_CASE( ABlindViaOnTheCursorIsNamedBlind, VIA_TYPE_FIXTURE )
{
    startRoute();
    putBlindViaOnCursor();

    BOOST_CHECK( shownType() == VIATYPE::BLIND );
    BOOST_CHECK( lineViaType() == HEADS_UP_VIA_TYPE::BLIND );
}


BOOST_FIXTURE_TEST_CASE( OnceTheBlindViaIsPlacedTheLineNamesThrough, VIA_TYPE_FIXTURE )
{
    startRoute();
    putBlindViaOnCursor();
    m_router.FixRoute( VECTOR2I( mm( 15 ), mm( 10 ) ), nullptr, false, false );

    // The router's sizes still hold the placed via's type: the line must not read it
    BOOST_REQUIRE( !m_router.IsPlacingVia() );
    BOOST_CHECK( m_router.Sizes().ViaType() == VIATYPE::BLIND );
    BOOST_CHECK( shownType() == VIATYPE::THROUGH );
    BOOST_CHECK( lineViaType() == HEADS_UP_VIA_TYPE::THROUGH );
}


BOOST_FIXTURE_TEST_CASE( OnceTheBlindViaIsToggledOffTheLineNamesThrough, VIA_TYPE_FIXTURE )
{
    startRoute();
    putBlindViaOnCursor();
    m_router.ToggleViaPlacement();

    BOOST_REQUIRE( !m_router.IsPlacingVia() );
    BOOST_CHECK( m_router.Sizes().ViaType() == VIATYPE::BLIND );
    BOOST_CHECK( shownType() == VIATYPE::THROUGH );
    BOOST_CHECK( lineViaType() == HEADS_UP_VIA_TYPE::THROUGH );
}


BOOST_FIXTURE_TEST_CASE( WhenTheRouteEndsWithoutItsViaTheNextRouteNamesThrough, VIA_TYPE_FIXTURE )
{
    startRoute();
    putBlindViaOnCursor();
    m_router.StopRouting();

    // The next route starts from the sizes the last one left, as the routing tool's next route does
    PNS::ITEM* start = m_router.GetWorld()->FindItemByParent( m_pad );
    BOOST_REQUIRE( m_router.StartRouting( m_pad->GetPosition(), start, layer( F_Cu ) ) );

    BOOST_REQUIRE( !m_router.IsPlacingVia() );
    BOOST_CHECK( m_router.Sizes().ViaType() == VIATYPE::BLIND );
    BOOST_CHECK( shownType() == VIATYPE::THROUGH );
    BOOST_CHECK( lineViaType() == HEADS_UP_VIA_TYPE::THROUGH );
}


BOOST_AUTO_TEST_CASE( AMicroViaTakesItsSizesFromTheRulesAndAnyOtherAsATrackItsWidth )
{
    for( VIATYPE type : { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::BURIED } )
    {
        BOOST_TEST_INFO( "type " << static_cast<int>( type ) );
        BOOST_CHECK( HeadsUpViaSizeSource( type, true, false ) == HEADS_UP_WIDTH_SOURCE::CUSTOM );
        BOOST_CHECK( HeadsUpViaSizeSource( type, false, true ) == HEADS_UP_WIDTH_SOURCE::NET_CLASS );
        BOOST_CHECK( HeadsUpViaSizeSource( type, false, false ) == HEADS_UP_WIDTH_SOURCE::USER );
    }

    for( bool isCustom : { false, true } )
    {
        for( bool isNetClass : { false, true } )
        {
            BOOST_CHECK( HeadsUpViaSizeSource( VIATYPE::MICROVIA, isCustom, isNetClass )
                         == HEADS_UP_WIDTH_SOURCE::NET_CLASS );
        }
    }
}


BOOST_FIXTURE_TEST_CASE( AMicroViaOnTheCursorShowsItsOwnSizesAndTheRulesAsTheirSource, VIA_TYPE_FIXTURE )
{
    chooseListedViaSize();
    startRoute();
    putViaOnCursor( VIATYPE::MICROVIA );

    const HEADS_UP_ROUTE shown = line();
    BOOST_CHECK( shown.viaType == HEADS_UP_VIA_TYPE::MICRO );
    BOOST_CHECK_EQUAL( shown.viaDiameter, mm( 0.3 ) );
    BOOST_CHECK_EQUAL( shown.viaDrill, mm( 0.1 ) );
    BOOST_CHECK( shown.viaSizeSource == HEADS_UP_WIDTH_SOURCE::NET_CLASS );
}


BOOST_FIXTURE_TEST_CASE( AfterAMicroViaTheLineShowsAThroughViasSizesAndTheirSource, VIA_TYPE_FIXTURE )
{
    chooseListedViaSize();
    startRoute();
    putViaOnCursor( VIATYPE::MICROVIA );
    m_router.FixRoute( VECTOR2I( mm( 15 ), mm( 10 ) ), nullptr, false, false );

    // The router still holds the micro via's sizes
    BOOST_REQUIRE( !m_router.IsPlacingVia() );
    BOOST_CHECK_EQUAL( m_router.Sizes().ViaDiameter(), mm( 0.3 ) );

    const HEADS_UP_ROUTE shown = line();
    BOOST_CHECK( shown.viaType == HEADS_UP_VIA_TYPE::THROUGH );
    BOOST_CHECK_EQUAL( shown.viaDiameter, mm( 1.0 ) );
    BOOST_CHECK_EQUAL( shown.viaDrill, mm( 0.5 ) );
    BOOST_CHECK( shown.viaSizeSource == HEADS_UP_WIDTH_SOURCE::USER );
}


BOOST_FIXTURE_TEST_CASE( AfterAMicroViaUnderTheNetClassTheLineShowsTheNetClassThroughVia, VIA_TYPE_FIXTURE )
{
    startRoute();
    putViaOnCursor( VIATYPE::MICROVIA );
    m_router.ToggleViaPlacement();

    const HEADS_UP_ROUTE shown = line();
    BOOST_CHECK( shown.viaType == HEADS_UP_VIA_TYPE::THROUGH );
    BOOST_CHECK_EQUAL( shown.viaDiameter, mm( 0.8 ) );
    BOOST_CHECK_EQUAL( shown.viaDrill, mm( 0.4 ) );
    BOOST_CHECK( shown.viaSizeSource == HEADS_UP_WIDTH_SOURCE::NET_CLASS );
}


BOOST_FIXTURE_TEST_CASE( BetweenViasTheLineShowsTheNextViasTypeAndItsSizes, VIA_TYPE_FIXTURE )
{
    chooseListedViaSize();
    startRoute();

    // The sizes of each type between the layers shown: a micro via's from the rules, any other's from the list here
    const std::vector<std::tuple<VIATYPE, HEADS_UP_VIA_TYPE, int, int>> expected = {
        { VIATYPE::THROUGH, HEADS_UP_VIA_TYPE::THROUGH, mm( 1.0 ), mm( 0.5 ) },
        { VIATYPE::BLIND, HEADS_UP_VIA_TYPE::BLIND, mm( 1.0 ), mm( 0.5 ) },
        { VIATYPE::BURIED, HEADS_UP_VIA_TYPE::BURIED, mm( 1.0 ), mm( 0.5 ) },
        { VIATYPE::MICROVIA, HEADS_UP_VIA_TYPE::MICRO, mm( 0.3 ), mm( 0.1 ) }
    };

    for( const auto& [type, name, diameter, drill] : expected )
    {
        BOOST_TEST_INFO( "type " << static_cast<int>( type ) );
        m_nextType = type;

        const HEADS_UP_ROUTE shown = line();
        BOOST_CHECK( shown.viaType == name );
        BOOST_CHECK_EQUAL( shown.viaDiameter, diameter );
        BOOST_CHECK_EQUAL( shown.viaDrill, drill );
    }
}


BOOST_FIXTURE_TEST_CASE( TheNextViasSizesAreWorkedOutOnlyWhenWhatTheyDependOnChanges, VIA_TYPE_FIXTURE )
{
    VIA_SIZES_CACHE        cache;
    const VIA_LAYER_CHANGE outerToInner{ F_Cu, F_Cu, In1_Cu };
    const VIA_LAYER_CHANGE innerToInner{ In1_Cu, In1_Cu, In2_Cu };

    // Many cursor moves, one evaluation
    for( int move = 0; move < 100; move++ )
        BOOST_CHECK_EQUAL( cache.Get( m_board, VIATYPE::THROUGH, outerToInner, m_net ).diameter, mm( 0.8 ) );

    BOOST_CHECK_EQUAL( cache.Evaluations(), 1 );

    BOOST_CHECK_EQUAL( cache.Get( m_board, VIATYPE::MICROVIA, outerToInner, m_net ).diameter, mm( 0.3 ) );
    BOOST_CHECK_EQUAL( cache.Evaluations(), 2 );

    cache.Get( m_board, VIATYPE::MICROVIA, innerToInner, m_net );
    BOOST_CHECK_EQUAL( cache.Evaluations(), 3 );

    cache.Get( m_board, VIATYPE::MICROVIA, innerToInner, nullptr );
    BOOST_CHECK_EQUAL( cache.Evaluations(), 4 );

    // A size picked from the list is a change too
    cache.Get( m_board, VIATYPE::THROUGH, outerToInner, m_net );
    BOOST_CHECK_EQUAL( cache.Evaluations(), 5 );
    chooseListedViaSize();
    BOOST_CHECK_EQUAL( cache.Get( m_board, VIATYPE::THROUGH, outerToInner, m_net ).diameter, mm( 1.0 ) );
    BOOST_CHECK_EQUAL( cache.Evaluations(), 6 );

    // and the rules may have changed under a cleared cache
    cache.Clear();
    cache.Get( m_board, VIATYPE::THROUGH, outerToInner, m_net );
    BOOST_CHECK_EQUAL( cache.Evaluations(), 7 );
}


BOOST_AUTO_TEST_SUITE_END()
