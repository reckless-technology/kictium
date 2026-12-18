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
 * @file test_zone_pour_order.cpp
 *
 * The Polygon Pour Manager's Auto Generate (#298): each layer's pours by outline area, smallest first, as the Altium
 * capture on #298 shows, with equal areas kept in their current order and no pour renamed.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <zone.h>
#include <zone_manager/zone_pour_order.h>
#include <zone_manager/zone_pour_rules.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>


namespace
{

int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// A square pour \a aSize mm across with its corner at ( aX, aY ) mm
ZONE* addPour( BOARD& aBoard, PCB_LAYER_ID aLayer, NETINFO_ITEM* aNet, const wxString& aName, double aX, double aY,
               double aSize, unsigned aPriority )
{
    ZONE* zone = new ZONE( &aBoard );
    zone->SetLayer( aLayer );
    zone->SetNet( aNet );
    zone->SetZoneName( aName );
    zone->SetAssignedPriority( aPriority );
    zone->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );
    zone->SetLocalClearance( mm( 0.2 ) );
    zone->AppendCorner( VECTOR2I( mm( aX ), mm( aY ) ), -1 );
    zone->AppendCorner( VECTOR2I( mm( aX + aSize ), mm( aY ) ), -1 );
    zone->AppendCorner( VECTOR2I( mm( aX + aSize ), mm( aY + aSize ) ), -1 );
    zone->AppendCorner( VECTOR2I( mm( aX ), mm( aY + aSize ) ), -1 );
    aBoard.Add( zone );
    return zone;
}


/// A footprint of \a aCount pads on \a aNet, so the net has that many pads
void addPads( BOARD& aBoard, NETINFO_ITEM* aNet, int aCount )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );

    for( int ii = 0; ii < aCount; ++ii )
    {
        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 0.5 ), mm( 0.5 ) ) );
        pad->SetPosition( VECTOR2I( mm( 50 + ii ), mm( 50 ) ) );
        pad->SetNet( aNet );
        footprint->Add( pad );
    }

    aBoard.Add( footprint );
}


bool isPoured( const ZONE* aZone, PCB_LAYER_ID aLayer, double aX, double aY )
{
    std::shared_ptr<SHAPE_POLY_SET> fill = aZone->GetFilledPolysList( aLayer );
    return fill && fill->Contains( VECTOR2I( mm( aX ), mm( aY ) ) );
}

} // namespace


BOOST_AUTO_TEST_SUITE( PourOrder )


// Four pours on the top layer, whose order by area disagrees with their nets' pad counts, two of them of equal area,
// and two on the bottom layer, ordered on their own. A rule area takes no part.
BOOST_AUTO_TEST_CASE( AutoGenerateOrdersEachLayerByOutlineArea )
{
    BOARD board;

    std::map<wxString, NETINFO_ITEM*> nets;
    int                               netCode = 1;

    for( const wxString& name : { wxS( "MANY" ), wxS( "SOME" ), wxS( "FEW" ), wxS( "NONE" ) } )
    {
        nets[name] = new NETINFO_ITEM( &board, name, netCode++ );
        board.Add( nets[name] );
    }

    addPads( board, nets[wxS( "MANY" )], 6 );
    addPads( board, nets[wxS( "SOME" )], 3 );
    addPads( board, nets[wxS( "FEW" )], 1 );

    // By pad count, most first: Many, Some, Few, Twin. By area, smallest first: Twin and Few (25 mm² each, Twin the
    // higher now), Many (100), Some (400).
    ZONE* many = addPour( board, F_Cu, nets[wxS( "MANY" )], wxS( "Many" ), 0, 0, 10, 0 );
    ZONE* few = addPour( board, F_Cu, nets[wxS( "FEW" )], wxS( "Few" ), 2, 2, 5, 1 );
    ZONE* some = addPour( board, F_Cu, nets[wxS( "SOME" )], wxS( "Some" ), 0, 0, 20, 3 );
    ZONE* twin = addPour( board, F_Cu, nets[wxS( "NONE" )], wxS( "Twin" ), 4, 4, 5, 2 );

    // The bottom layer: the wide pour is higher now, the narrow one goes first
    ZONE* wide = addPour( board, B_Cu, nets[wxS( "MANY" )], wxS( "Wide" ), 0, 0, 30, 5 );
    ZONE* narrow = addPour( board, B_Cu, nets[wxS( "FEW" )], wxS( "Narrow" ), 1, 1, 2, 4 );

    ZONE* keepout = new ZONE( &board );
    keepout->SetIsRuleArea( true );
    keepout->SetLayer( F_Cu );
    keepout->SetZoneName( wxS( "Keepout" ) );
    keepout->AppendCorner( VECTOR2I( 0, 0 ), -1 );
    keepout->AppendCorner( VECTOR2I( mm( 1 ), 0 ), -1 );
    keepout->AppendCorner( VECTOR2I( mm( 1 ), mm( 1 ) ), -1 );
    board.Add( keepout );

    BOOST_CHECK_CLOSE( POLYGON_POURS::OutlineArea( *few ), static_cast<double>( mm( 5 ) ) * mm( 5 ), 1e-9 );

    std::vector<ZONE*> zones( board.Zones().begin(), board.Zones().end() );

    const std::vector<ZONE*> order = POLYGON_POURS::AutoGeneratedPourOrder( zones );
    const std::vector<ZONE*> expected = { narrow, twin, few, many, some, wide };

    BOOST_CHECK( order == expected );

    std::map<ZONE*, unsigned> priorities = POLYGON_POURS::AutoGeneratedPriorities( zones );

    BOOST_CHECK_EQUAL( priorities.size(), 6u );
    BOOST_CHECK( !priorities.contains( keepout ) );

    // The top layer, first poured first
    BOOST_CHECK_GT( priorities[twin], priorities[few] );
    BOOST_CHECK_GT( priorities[few], priorities[many] );
    BOOST_CHECK_GT( priorities[many], priorities[some] );

    // The bottom layer on its own
    BOOST_CHECK_GT( priorities[narrow], priorities[wide] );

    // Each pour its own priority, from 5 down to 0
    std::vector<unsigned> values;

    for( const auto& [zone, priority] : priorities )
        values.push_back( priority );

    std::sort( values.begin(), values.end() );
    BOOST_CHECK( values == std::vector<unsigned>( { 0, 1, 2, 3, 4, 5 } ) );

    // The tie the other way round: Few now higher than Twin, and so poured first
    twin->SetAssignedPriority( 0 );
    few->SetAssignedPriority( 9 );
    priorities = POLYGON_POURS::AutoGeneratedPriorities( zones );
    BOOST_CHECK_GT( priorities[few], priorities[twin] );

    // No pour is renamed
    for( const auto& [zone, name] : std::vector<std::pair<ZONE*, wxString>>{ { many, wxS( "Many" ) },
                                                                             { few, wxS( "Few" ) },
                                                                             { some, wxS( "Some" ) },
                                                                             { twin, wxS( "Twin" ) },
                                                                             { wide, wxS( "Wide" ) },
                                                                             { narrow, wxS( "Narrow" ) } } )
    {
        BOOST_CHECK_EQUAL( zone->GetZoneName(), name );
    }
}


// A clearance rule that names GND Top keeps it 1 mm from a SIG track. Auto Generate puts a smaller pour ahead of it
// and renames neither, so the rule still names it and the fill still keeps 1 mm.
BOOST_AUTO_TEST_CASE( ARuleThatNamesAPourStillHoldsAfterAutoGenerate )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();

    PCB_SHAPE* edge = new PCB_SHAPE( board.get(), SHAPE_T::RECTANGLE );
    edge->SetLayer( Edge_Cuts );
    edge->SetStart( VECTOR2I( 0, 0 ) );
    edge->SetEnd( VECTOR2I( mm( 20 ), mm( 20 ) ) );
    board->Add( edge );

    NETINFO_ITEM* gnd = new NETINFO_ITEM( board.get(), wxS( "GND" ), 1 );
    board->Add( gnd );
    NETINFO_ITEM* signal = new NETINFO_ITEM( board.get(), wxS( "SIG" ), 2 );
    board->Add( signal );

    ZONE* top = addPour( *board, F_Cu, gnd, wxS( "GND Top" ), 2, 2, 16, 1 );
    ZONE* small = addPour( *board, F_Cu, signal, wxS( "SIG Corner" ), 14, 14, 3, 0 );

    PCB_TRACK* track = new PCB_TRACK( board.get() );
    track->SetLayer( F_Cu );
    track->SetNet( signal );
    track->SetWidth( mm( 0.25 ) );
    track->SetStart( VECTOR2I( mm( 4 ), mm( 10 ) ) );
    track->SetEnd( VECTOR2I( mm( 12 ), mm( 10 ) ) );
    board->Add( track );

    DRC_RULE_DOCUMENT document( board.get() );
    DRC_RULE_VIEW     view( board.get(), &document );

    BOOST_REQUIRE_GE(
            POLYGON_POURS::AddPourClearanceRule( document, view, *top, POLYGON_POURS::RULE_SCOPE::THIS_POUR, mm( 1 ) ),
            0 );

    std::vector<ZONE*> zones( board->Zones().begin(), board->Zones().end() );

    for( const auto& [zone, priority] : POLYGON_POURS::AutoGeneratedPriorities( zones ) )
        zone->SetAssignedPriority( priority );

    BOOST_CHECK_GT( small->GetAssignedPriority(), top->GetAssignedPriority() );
    BOOST_CHECK_EQUAL( top->GetZoneName(), wxS( "GND Top" ) );

    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_pour_order";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );

    const std::filesystem::path rulesPath = directory / "board.kicad_dru";
    wxFFile                     file( wxString( rulesPath.string() ), wxS( "w" ) );

    BOOST_REQUIRE( file.IsOpened() );
    BOOST_REQUIRE( file.Write( document.GetText() ) );
    file.Close();

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
    auto                   engine = std::make_shared<DRC_ENGINE>( board.get(), &settings );

    BOOST_REQUIRE_NO_THROW( engine->InitEngine( wxFileName( wxString( rulesPath.string() ) ) ) );
    settings.m_DRCEngine = engine;
    board->BuildConnectivity();
    KI_TEST::FillZones( board.get() );

    BOOST_CHECK( !isPoured( top, F_Cu, 8, 10.6 ) );
    BOOST_CHECK( !isPoured( top, F_Cu, 8, 11.0 ) );
    BOOST_CHECK( isPoured( top, F_Cu, 8, 11.4 ) );

    // The smaller pour, now first, is poured, and GND Top keeps clear of it
    BOOST_CHECK( isPoured( small, F_Cu, 15.5, 15.5 ) );
    BOOST_CHECK( !isPoured( top, F_Cu, 15.5, 15.5 ) );

    std::filesystem::remove_all( directory );
}


BOOST_AUTO_TEST_CASE( MovingAPourNeverChangesTheOrderAgainstAPourOnAnotherLayer )
{
    using POLYGON_POURS::MovePourInLayer;
    using POLYGON_POURS::POUR_MOVE;

    BOARD board;

    // two layers interleaved by priority, highest first: A1 B1 A2 B2 A3
    ZONE* a1 = addPour( board, F_Cu, nullptr, wxT( "A1" ), 0, 0, 10, 9 );
    ZONE* b1 = addPour( board, B_Cu, nullptr, wxT( "B1" ), 0, 20, 10, 8 );
    ZONE* a2 = addPour( board, F_Cu, nullptr, wxT( "A2" ), 20, 0, 10, 7 );
    ZONE* b2 = addPour( board, B_Cu, nullptr, wxT( "B2" ), 20, 20, 10, 6 );
    ZONE* a3 = addPour( board, F_Cu, nullptr, wxT( "A3" ), 40, 0, 10, 5 );

    std::map<ZONE*, unsigned> priority;

    for( ZONE* zone : { a1, b1, a2, b2, a3 } )
        priority[zone] = zone->GetAssignedPriority();

    auto swapPriorities = [&]( ZONE* aFirst, ZONE* aSecond )
    {
        std::swap( priority[aFirst], priority[aSecond] );
    };

    std::vector<ZONE*> rows = { a1, b1, a2, b2, a3 };

    // Move Up on A2 trades with A1, over B1, which keeps its place and its priority
    std::optional<unsigned> moved = MovePourInLayer( rows, 2, POUR_MOVE::UP, swapPriorities );
    BOOST_REQUIRE( moved.has_value() );
    BOOST_CHECK_EQUAL( *moved, 0u );
    BOOST_CHECK( ( rows == std::vector<ZONE*>{ a2, b1, a1, b2, a3 } ) );
    BOOST_CHECK_EQUAL( priority[a2], 9u );
    BOOST_CHECK_EQUAL( priority[a1], 7u );
    BOOST_CHECK_EQUAL( priority[b1], 8u );
    BOOST_CHECK_EQUAL( priority[b2], 6u );
    BOOST_CHECK_EQUAL( priority[a3], 5u );

    // the top pour of a layer has no neighbor above it: nothing moves, nothing is traded
    BOOST_CHECK( !MovePourInLayer( rows, 0, POUR_MOVE::UP, swapPriorities ).has_value() );
    BOOST_CHECK( !MovePourInLayer( rows, 1, POUR_MOVE::UP, swapPriorities ).has_value() );
    BOOST_CHECK_EQUAL( priority[b1], 8u );
    BOOST_CHECK_EQUAL( priority[b2], 6u );

    // Move Down on B1 trades with B2, over A1
    moved = MovePourInLayer( rows, 1, POUR_MOVE::DOWN, swapPriorities );
    BOOST_REQUIRE( moved.has_value() );
    BOOST_CHECK_EQUAL( *moved, 3u );
    BOOST_CHECK_EQUAL( priority[b1], 6u );
    BOOST_CHECK_EQUAL( priority[b2], 8u );
    BOOST_CHECK_EQUAL( priority[a2], 9u );
    BOOST_CHECK_EQUAL( priority[a1], 7u );
    BOOST_CHECK_EQUAL( priority[a3], 5u );

    // Move To Bottom on the first F.Cu pour passes the other F.Cu pours and none of the B.Cu pours
    rows = { a2, b2, a1, b1, a3 };
    moved = MovePourInLayer( rows, 0, POUR_MOVE::TO_BOTTOM, swapPriorities );
    BOOST_REQUIRE( moved.has_value() );
    BOOST_CHECK_EQUAL( *moved, 4u );
    BOOST_CHECK_EQUAL( priority[b1], 6u );
    BOOST_CHECK_EQUAL( priority[b2], 8u );
}


BOOST_AUTO_TEST_CASE( APourOnSeveralLayersCountsAsOnEachOfThem )
{
    using POLYGON_POURS::MovePourInLayer;
    using POLYGON_POURS::POUR_MOVE;
    using POLYGON_POURS::SharesCopperLayer;

    BOARD board;

    ZONE* top = addPour( board, F_Cu, nullptr, wxT( "Top" ), 0, 0, 10, 9 );
    ZONE* both = addPour( board, F_Cu, nullptr, wxT( "Both" ), 20, 0, 10, 8 );
    ZONE* bottom = addPour( board, B_Cu, nullptr, wxT( "Bottom" ), 40, 0, 10, 7 );

    both->SetLayerSet( LSET( { F_Cu, B_Cu } ) );

    BOOST_CHECK( SharesCopperLayer( *top, *both ) );
    BOOST_CHECK( SharesCopperLayer( *both, *bottom ) );
    BOOST_CHECK( !SharesCopperLayer( *top, *bottom ) );

    std::map<ZONE*, unsigned> priority = { { top, 9 }, { both, 8 }, { bottom, 7 } };
    auto                      swapPriorities = [&]( ZONE* aFirst, ZONE* aSecond )
    {
        std::swap( priority[aFirst], priority[aSecond] );
    };

    // Move Down on Top trades with Both, which shares F.Cu with it
    std::vector<ZONE*>      rows = { top, both, bottom };
    std::optional<unsigned> moved = MovePourInLayer( rows, 0, POUR_MOVE::DOWN, swapPriorities );
    BOOST_REQUIRE( moved.has_value() );
    BOOST_CHECK_EQUAL( *moved, 1u );

    // Move Up on Bottom trades with Both, which shares B.Cu with it
    rows = { top, both, bottom };
    moved = MovePourInLayer( rows, 2, POUR_MOVE::UP, swapPriorities );
    BOOST_REQUIRE( moved.has_value() );
    BOOST_CHECK_EQUAL( *moved, 1u );

    // With Top between Both and Bottom, Top sharing F.Cu with Both, trading would reorder Both against Top: no move
    rows = { both, top, bottom };
    priority = { { both, 9 }, { top, 8 }, { bottom, 7 } };
    BOOST_CHECK( !MovePourInLayer( rows, 2, POUR_MOVE::UP, swapPriorities ).has_value() );
    BOOST_CHECK_EQUAL( priority[both], 9u );
    BOOST_CHECK_EQUAL( priority[bottom], 7u );
}


BOOST_AUTO_TEST_CASE( AnimatePourOrderShowsEachRowInTurnAndEndsOnTheLast )
{
    using POLYGON_POURS::POUR_ORDER_ANIMATION;

    POUR_ORDER_ANIMATION animation;
    BOOST_CHECK( !animation.IsRunning() );
    BOOST_CHECK_EQUAL( animation.Row(), -1 );

    // Four pours, as Altium's capture: the first at once, then each in turn, ending on the last
    BOOST_CHECK_EQUAL( animation.Start( 4 ), 0 );
    BOOST_CHECK( animation.IsRunning() );
    BOOST_CHECK_EQUAL( animation.RowCount(), 4 );
    BOOST_CHECK( animation.Next() == std::optional<int>( 1 ) );
    BOOST_CHECK( animation.Next() == std::optional<int>( 2 ) );
    BOOST_CHECK( animation.Next() == std::optional<int>( 3 ) );
    BOOST_CHECK( !animation.Next() );
    BOOST_CHECK( !animation.IsRunning() );
    BOOST_CHECK_EQUAL( animation.Row(), 3 ); // left on the last row
    BOOST_CHECK( !animation.Next() );

    // Stopped part way, it stays on the row it was showing
    animation.Start( 3 );
    animation.Next();
    animation.Stop();
    BOOST_CHECK( !animation.IsRunning() );
    BOOST_CHECK_EQUAL( animation.Row(), 1 );
    BOOST_CHECK( !animation.Next() );

    // One pour: shown, and the next step ends it; none: nothing starts
    BOOST_CHECK_EQUAL( animation.Start( 1 ), 0 );
    BOOST_CHECK( !animation.Next() );
    BOOST_CHECK_EQUAL( animation.Start( 0 ), -1 );
    BOOST_CHECK( !animation.IsRunning() );
}


BOOST_AUTO_TEST_CASE( AnimatePourOrderStepIsHalfASecondUnlessSetShorter )
{
    using POLYGON_POURS::PourOrderAnimationStep;

    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxEmptyString ), 500 );
    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxS( "50" ) ), 50 );
    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxS( "60000" ) ), 60000 );
    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxS( "0" ) ), 500 );
    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxS( "-5" ) ), 500 );
    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxS( "60001" ) ), 500 );
    BOOST_CHECK_EQUAL( PourOrderAnimationStep( wxS( "fast" ) ), 500 );
}


BOOST_AUTO_TEST_SUITE_END()
