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
 * @file test_drc_wrong_results.cpp
 *
 * Small boards on which the design rules check once missed an error, reported a false one or answered differently
 * from one run to the next (#1171).
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <cli/exit_codes.h>
#include <drc/drc_creepage_engine.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule_condition.h>
#include <footprint.h>
#include <footprint_utils.h>
#include <jobs/job_pcb_drc.h>
#include <ki_exception.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <pcbnew_jobs_handler.h>
#include <reporter.h>
#include <settings/settings_manager.h>
#include <zone.h>


namespace
{

int mm( double aValue )
{
    return pcbIUScale.mmToIU( aValue );
}


VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( mm( aX ), mm( aY ) );
}


struct FOUND
{
    int               code = 0;
    std::vector<KIID> ids;
    int               layer = 0;
    VECTOR2I          position;

    bool Names( const BOARD_ITEM* aItem ) const { return std::count( ids.begin(), ids.end(), aItem->m_Uuid ) > 0; }
};


/// A board built in code, checked against its board setup and the given custom rules
struct SMALL_BOARD
{
    explicit SMALL_BOARD( int aCopperLayers = 2 )
    {
        board = std::make_unique<BOARD>();
        board->SetCopperLayerCount( aCopperLayers );
        board->SetEnabledLayers( board->GetEnabledLayers() | LSET::AllCuMask( aCopperLayers ) );
    }

    NETINFO_ITEM* Net( const wxString& aName )
    {
        NETINFO_ITEM* net = new NETINFO_ITEM( board.get(), aName, static_cast<int>( board->GetNetCount() ) );
        board->Add( net );
        return net;
    }

    PCB_TRACK* Track( NETINFO_ITEM* aNet, const VECTOR2I& aStart, const VECTOR2I& aEnd, double aWidth,
                      PCB_LAYER_ID aLayer = F_Cu )
    {
        PCB_TRACK* track = new PCB_TRACK( board.get() );
        track->SetLayer( aLayer );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( mm( aWidth ) );
        track->SetNet( aNet );
        board->Add( track );
        return track;
    }

    PCB_VIA* Via( NETINFO_ITEM* aNet, const VECTOR2I& aPosition, double aWidth, double aDrill )
    {
        PCB_VIA* via = new PCB_VIA( board.get() );
        via->SetViaType( VIATYPE::THROUGH );
        via->SetPosition( aPosition );
        via->SetWidth( PADSTACK::ALL_LAYERS, mm( aWidth ) );
        via->SetDrill( mm( aDrill ) );
        via->SetNet( aNet );
        board->Add( via );
        return via;
    }

    FOOTPRINT* Footprint( const VECTOR2I& aPosition )
    {
        FOOTPRINT* footprint = new FOOTPRINT( board.get() );
        footprint->SetPosition( aPosition );
        board->Add( footprint );
        return footprint;
    }

    /// A round pad: through hole with a drill, on the front copper only without one
    PAD* Pad( NETINFO_ITEM* aNet, const VECTOR2I& aPosition, double aSize, double aDrill,
              const wxString& aNumber = wxS( "1" ) )
    {
        FOOTPRINT* footprint = Footprint( aPosition );
        PAD*       pad = new PAD( footprint );
        pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
        pad->SetNumber( aNumber );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, at( aSize, aSize ) );

        if( aDrill > 0 )
        {
            pad->SetAttribute( PAD_ATTRIB::PTH );
            pad->SetLayerSet( PAD::PTHMask() );
            pad->SetDrillSize( at( aDrill, aDrill ) );
        }
        else
        {
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetLayerSet( PAD::SMDMask() );
        }

        pad->SetPosition( aPosition );
        pad->SetNet( aNet );
        footprint->Add( pad );
        return pad;
    }

    /// Checks the board against the rules, the version line not included, and returns what it reports
    std::vector<FOUND> Check( const std::string& aRules = std::string() )
    {
        KI_TEST::SCOPED_TEMP_DIR    directory( "drc_wrong_results" );
        const std::filesystem::path path = directory.Path() / "rules.kicad_dru";

        std::ofstream( path ) << "(version 1)\n" << aRules << "\n";

        BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();

        if( !settings.m_DRCEngine )
            settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( board.get(), &settings );

        board->BuildConnectivity();

        settings.m_DRCEngine->InitEngine( wxFileName( KI_TEST::ToWxPath( path ) ) );

        std::vector<FOUND> found;

        settings.m_DRCEngine->SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                     const std::function<void( PCB_MARKER* )>& )
                {
                    found.push_back( { aItem->GetErrorCode(), aItem->GetIDs(), aLayer, aPosition } );
                } );

        settings.m_DRCEngine->RunTests( EDA_UNITS::MM, true, false );
        settings.m_DRCEngine->ClearViolationHandler();
        return found;
    }

    std::unique_ptr<BOARD> board;
};


int count( const std::vector<FOUND>& aFound, int aCode, const BOARD_ITEM* aItem, const BOARD_ITEM* aOther = nullptr )
{
    return static_cast<int>( std::count_if( aFound.begin(), aFound.end(),
                                            [&]( const FOUND& aViolation )
                                            {
                                                return aViolation.code == aCode && aViolation.Names( aItem )
                                                       && ( !aOther || aViolation.Names( aOther ) );
                                            } ) );
}

} // namespace


BOOST_AUTO_TEST_SUITE( DrcWrongResults )


BOOST_AUTO_TEST_CASE( ZoneFillNestedInAnotherNetsFill )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* ground = b.Net( wxS( "GND" ) );
    NETINFO_ITEM* power = b.Net( wxS( "PWR" ) );

    auto square = []( double aLow, double aHigh, SHAPE_POLY_SET& aPoly )
    {
        aPoly.NewOutline();
        aPoly.Append( at( aLow, aLow ) );
        aPoly.Append( at( aHigh, aLow ) );
        aPoly.Append( at( aHigh, aHigh ) );
        aPoly.Append( at( aLow, aHigh ) );
    };

    auto zone = [&]( NETINFO_ITEM* aNet, double aLow, double aHigh, const SHAPE_POLY_SET& aFill )
    {
        ZONE* added = new ZONE( b.board.get() );
        added->SetLayer( F_Cu );
        added->SetNet( aNet );
        std::vector<VECTOR2I> corners = { at( aLow, aLow ), at( aHigh, aLow ), at( aHigh, aHigh ), at( aLow, aHigh ) };
        added->AddPolygon( corners );
        added->SetFilledPolysList( F_Cu, aFill );
        added->SetIsFilled( true );
        added->SetNeedRefill( false );
        b.board->Add( added );
        return added;
    };

    // The outer fill has a hole, in which the third zone sits well clear of it
    SHAPE_POLY_SET outerFill;
    square( 0, 30, outerFill );
    outerFill.NewHole();

    for( const VECTOR2I& corner : { at( 16, 16 ), at( 26, 16 ), at( 26, 26 ), at( 16, 26 ) } )
        outerFill.Append( corner, 0, 0 );

    SHAPE_POLY_SET nestedFill;
    square( 4, 8, nestedFill );
    SHAPE_POLY_SET inHoleFill;
    square( 19, 23, inHoleFill );

    ZONE* outer = zone( ground, 0, 30, outerFill );
    ZONE* nested = zone( power, 4, 8, nestedFill );
    ZONE* inHole = zone( power, 19, 23, inHoleFill );

    const std::vector<FOUND> found = b.Check();

    BOOST_CHECK_EQUAL( count( found, DRCE_CLEARANCE, outer, nested ), 1 );
    BOOST_CHECK_EQUAL( count( found, DRCE_CLEARANCE, outer, inHole ), 0 );
}


BOOST_AUTO_TEST_CASE( AssertionForOneLayerLeavesOtherLayersAlone )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* net = b.Net( wxS( "A" ) );
    PCB_TRACK*    front = b.Track( net, at( 0, 0 ), at( 5, 0 ), 0.25, F_Cu );
    PCB_TRACK*    back = b.Track( net, at( 0, 5 ), at( 5, 5 ), 0.25, B_Cu );

    const std::vector<FOUND> found = b.Check( "(rule wide (layer F.Cu) (condition \"A.Type == 'Track'\")"
                                              " (constraint assertion \"A.Width > 1mm\"))" );

    BOOST_CHECK_EQUAL( count( found, DRCE_ASSERTION_FAILURE, front ), 1 );
    BOOST_CHECK_EQUAL( count( found, DRCE_ASSERTION_FAILURE, back ), 0 );
}


BOOST_AUTO_TEST_CASE( LayerRulesReachThroughViasAndPads )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* net = b.Net( wxS( "A" ) );
    PCB_VIA*      via = b.Via( net, at( 0, 0 ), 0.6, 0.3 );
    PAD*          pad = b.Pad( net, at( 10, 0 ), 1.0, 0.6 );

    const std::vector<FOUND> found =
            b.Check( "(rule backRing (layer B.Cu) (constraint annular_width (min 0.3mm)))\n"
                     "(rule backSize (layer B.Cu) (condition \"A.Type == 'Via'\")"
                     " (constraint via_diameter (min 1mm)))\n"
                     "(rule backAssert (layer B.Cu) (constraint assertion \"A.Type != 'Via'\"))" );

    BOOST_CHECK_EQUAL( count( found, DRCE_ANNULAR_WIDTH, via ), 1 );
    BOOST_CHECK_EQUAL( count( found, DRCE_ANNULAR_WIDTH, pad ), 1 );
    BOOST_CHECK_EQUAL( count( found, DRCE_VIA_DIAMETER, via ), 1 );
    BOOST_REQUIRE_EQUAL( count( found, DRCE_ASSERTION_FAILURE, via ), 1 );

    for( const FOUND& violation : found )
    {
        if( violation.code == DRCE_ASSERTION_FAILURE || violation.code == DRCE_VIA_DIAMETER )
            BOOST_CHECK_EQUAL( violation.layer, static_cast<int>( B_Cu ) );
    }

    // A rule every layer passes is still one that reports nothing
    BOOST_CHECK( b.Check( "(rule backSize (layer B.Cu) (constraint via_diameter (min 0.5mm)))" ).empty()
                 || count( b.Check( "(rule backSize (layer B.Cu) (constraint via_diameter (min 0.5mm)))" ),
                           DRCE_VIA_DIAMETER, via )
                            == 0 );
}


BOOST_AUTO_TEST_CASE( EnclosedByAreaLooksAtTheLayerAsked )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* net = b.Net( wxS( "A" ) );
    PCB_VIA*      via = b.Via( net, at( 5, 5 ), 0.6, 0.3 );

    ZONE* area = new ZONE( b.board.get() );
    area->SetIsRuleArea( true );
    area->SetZoneName( wxS( "frontArea" ) );
    area->SetLayer( F_Cu );
    std::vector<VECTOR2I> corners = { at( 0, 0 ), at( 10, 0 ), at( 10, 10 ), at( 0, 10 ) };
    area->AddPolygon( corners );
    b.board->Add( area );

    DRC_RULE_CONDITION condition( wxS( "A.enclosedByArea('frontArea')" ) );

    BOOST_REQUIRE( condition.Compile( nullptr ) );
    BOOST_CHECK( condition.EvaluateFor( via, nullptr, 0, F_Cu ) );
    BOOST_CHECK( !condition.EvaluateFor( via, nullptr, 0, B_Cu ) );
}


BOOST_AUTO_TEST_CASE( BrokenRuleExpressionsDoNotCompile )
{
    for( const char* expression : { "A.isPlatd()", "A.intersectsArea('one', 'two') == 1", "A.isPlated('x')" } )
    {
        DRC_RULE_CONDITION condition( wxString::FromUTF8( expression ) );
        BOOST_CHECK_MESSAGE( !condition.Compile( nullptr ), expression << " compiled" );
    }

    // A number without units is only worth a warning
    DRC_RULE_CONDITION unitless( wxS( "A.Width > 0" ) );
    BOOST_CHECK( unitless.Compile( nullptr ) );

    SMALL_BOARD b;
    b.Track( b.Net( wxS( "A" ) ), at( 0, 0 ), at( 5, 0 ), 0.25 );

    // Its rules are refused, as for a condition with the same typo, and not reported as satisfied
    BOOST_CHECK_THROW( b.Check( "(rule typo (constraint assertion \"A.isPlatd()\"))" ), PARSE_ERROR );
}


BOOST_AUTO_TEST_CASE( AStrayArgumentListDoesNotCompile )
{
    for( const char* expression : { "1mm, 2mm", "A.Type == 'Via', 'Pad'", "(1mm, 2mm) == 1mm" } )
    {
        DRC_RULE_CONDITION condition( wxString::FromUTF8( expression ) );
        BOOST_CHECK_MESSAGE( !condition.Compile( nullptr ), expression << " compiled" );
    }
}


BOOST_AUTO_TEST_CASE( AScaleMarkerInsideANumberScalesIt )
{
    SMALL_BOARD b;
    PCB_TRACK*  track = b.Track( b.Net( wxS( "A" ) ), at( 0, 0 ), at( 5, 0 ), 0.25 );

    for( const char* expression : { "1k0 == 1000", "4k7 == 4700", "2R2 == 2.2", "1m5 == 0.0015" } )
    {
        DRC_RULE_CONDITION condition( wxString::FromUTF8( expression ) );

        BOOST_REQUIRE_MESSAGE( condition.Compile( nullptr ), expression );
        BOOST_CHECK_MESSAGE( condition.EvaluateFor( track, nullptr, 0, F_Cu ), expression << " is false" );
    }
}


/// Board outline well clear of the copper, for the creepage graph
static void addOutline( BOARD& aBoard, const VECTOR2I& aStart, const VECTOR2I& aEnd )
{
    PCB_SHAPE* outline = new PCB_SHAPE( &aBoard, SHAPE_T::RECTANGLE );
    outline->SetLayer( Edge_Cuts );
    outline->SetStart( aStart );
    outline->SetEnd( aEnd );
    aBoard.Add( outline );
}


BOOST_AUTO_TEST_CASE( CreepageReachesTheOuterEdgeOfAnArcTrack )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* first = b.Net( wxS( "A" ) );
    NETINFO_ITEM* second = b.Net( wxS( "B" ) );
    addOutline( *b.board, at( -20, -20 ), at( 20, 20 ) );

    // A wide arc of radius 5mm, and a via 1mm beyond its outer edge
    PCB_ARC* arc = new PCB_ARC( b.board.get() );
    arc->SetLayer( F_Cu );
    arc->SetStart( at( 3.535534, -3.535534 ) );
    arc->SetMid( at( 5, 0 ) );
    arc->SetEnd( at( 3.535534, 3.535534 ) );
    arc->SetWidth( mm( 4 ) );
    arc->SetNet( first );
    b.board->Add( arc );
    b.Via( second, at( 8.3, 0 ), 0.6, 0.3 );
    b.board->BuildConnectivity();

    CREEPAGE_ENGINE                engine( *b.board );
    std::optional<CREEPAGE_RESULT> result =
            engine.SolveNetPairWholeBoard( first->GetNetCode(), second->GetNetCode(), F_Cu, mm( 2 ) );

    BOOST_REQUIRE( result );
    BOOST_CHECK_CLOSE( static_cast<double>( result->m_distance ), static_cast<double>( mm( 1 ) ), 2.0 );
}


BOOST_AUTO_TEST_CASE( CreepageGoesAroundAnEllipticalSlot )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* first = b.Net( wxS( "A" ) );
    NETINFO_ITEM* second = b.Net( wxS( "B" ) );
    addOutline( *b.board, at( 110, 55 ), at( 145, 75 ) );

    auto edge = [&]( SHAPE_T aType )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( b.board.get(), aType );
        shape->SetLayer( Edge_Cuts );
        b.board->Add( shape );
        return shape;
    };

    // An elliptical arc closed by a chord, overlapping a rectangular slot, between the two tracks
    PCB_SHAPE* ellipse = edge( SHAPE_T::ELLIPSE_ARC );
    ellipse->SetEllipseCenter( at( 121.087612, 63.891353 ) );
    ellipse->SetEllipseMajorRadius( mm( 1.19 ) );
    ellipse->SetEllipseMinorRadius( mm( 0.325 ) );
    ellipse->SetEllipseStartAngle( EDA_ANGLE( 93.638, DEGREES_T ) );
    ellipse->SetEllipseEndAngle( EDA_ANGLE( 399.940, DEGREES_T ) );

    PCB_SHAPE* chord = edge( SHAPE_T::SEGMENT );
    chord->SetStart( at( 121.012103, 64.215698 ) );
    chord->SetEnd( at( 122, 64.1 ) );

    PCB_SHAPE* slot = edge( SHAPE_T::RECTANGLE );
    slot->SetStart( at( 121.68, 63.4 ) );
    slot->SetEnd( at( 139.25, 64.4 ) );

    b.Track( first, at( 121.42, 62.137349 ), at( 121.62, 62.137349 ), 0.2 );
    b.Track( second, at( 121.42, 65.637349 ), at( 121.62, 65.637349 ), 0.2 );
    b.board->BuildConnectivity();

    CREEPAGE_ENGINE                engine( *b.board );
    std::optional<CREEPAGE_RESULT> result =
            engine.SolveNetPairWholeBoard( first->GetNetCode(), second->GetNetCode(), F_Cu, mm( 20 ) );

    // Straight across is 3.3mm; around the end of the ellipse is over 4mm
    BOOST_REQUIRE( result );
    BOOST_CHECK_GT( result->m_distance, mm( 4 ) );
}


BOOST_AUTO_TEST_CASE( APadInTwoNetTieGroupsIsReported )
{
    FOOTPRINT footprint( nullptr );

    for( const char* number : { "1", "2", "3" } )
    {
        PAD* pad = new PAD( &footprint );
        pad->SetNumber( wxString::FromUTF8( number ) );
        footprint.Add( pad );
    }

    auto errors = [&]()
    {
        std::vector<wxString> messages;

        FOOTPRINT_UTILS::CheckNetTiePadGroups( footprint,
                                               [&]( const wxString& aMessage )
                                               {
                                                   messages.push_back( aMessage );
                                               } );
        return messages;
    };

    footprint.AddNetTiePadGroup( wxS( "1, 2, 2" ) );
    BOOST_CHECK_EQUAL( errors().size(), 0 );

    footprint.AddNetTiePadGroup( wxS( "2, 3" ) );
    BOOST_REQUIRE_EQUAL( errors().size(), 1 );
    BOOST_CHECK( errors().front().Contains( wxS( "more than one" ) ) );

    footprint.AddNetTiePadGroup( wxS( "4" ) );
    BOOST_CHECK_EQUAL( errors().size(), 2 );
}


BOOST_AUTO_TEST_CASE( CourtyardAnswerDependsOnTheLayerNotOnWhoAskedFirst )
{
    SMALL_BOARD b( 4 );
    FOOTPRINT*  footprint = b.Footprint( at( 0, 0 ) );
    footprint->SetReference( wxS( "U1" ) );

    PCB_SHAPE* courtyard = new PCB_SHAPE( footprint, SHAPE_T::RECTANGLE );
    courtyard->SetLayer( F_CrtYd );
    courtyard->SetStart( at( -1, -1 ) );
    courtyard->SetEnd( at( 1, 1 ) );
    courtyard->SetWidth( mm( 0.05 ) );
    footprint->Add( courtyard );
    footprint->BuildCourtyardCaches();

    // The ring reaches into the courtyard and the hole does not; the inner layers have no ring
    PCB_VIA* via = b.Via( b.Net( wxS( "A" ) ), at( 1.4, 0 ), 1.2, 0.2 );
    via->Padstack().SetUnconnectedLayerMode( UNCONNECTED_LAYER_MODE::REMOVE_EXCEPT_START_AND_END );
    b.board->BuildConnectivity();

    DRC_RULE_CONDITION condition( wxS( "A.intersectsCourtyard('U1')" ) );
    BOOST_REQUIRE( condition.Compile( nullptr ) );

    BOOST_CHECK( condition.EvaluateFor( via, nullptr, 0, F_Cu ) );
    BOOST_CHECK( !condition.EvaluateFor( via, nullptr, 0, In1_Cu ) );
}


BOOST_AUTO_TEST_CASE( MirroredTextOnAHiddenLayerIsReported )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "incorrect_text_mirroring_drc", board );

    // Which layers the editor shows must not change what the check finds
    board->SetVisibleLayers( LSET() );

    DRC_ENGINE& engine = *board->GetDesignSettings().m_DRCEngine;
    int         found = 0;

    engine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I&, int,
                 const std::function<void( PCB_MARKER* )>& )
            {
                if( aItem->GetErrorCode() == DRCE_MIRRORED_TEXT_ON_FRONT_LAYER
                    || aItem->GetErrorCode() == DRCE_UNMIRRORED_TEXT_ON_BACK_LAYER )
                {
                    found++;
                }
            } );

    engine.RunTests( EDA_UNITS::MM, true, false );
    engine.ClearViolationHandler();

    BOOST_CHECK_EQUAL( found, 8 );
}


BOOST_AUTO_TEST_CASE( ViasAndPadsTooCloseAreReportedOnce )
{
    SMALL_BOARD   b( 4 );
    NETINFO_ITEM* first = b.Net( wxS( "A" ) );
    NETINFO_ITEM* second = b.Net( wxS( "B" ) );
    PCB_VIA*      via = b.Via( first, at( 0, 0 ), 0.6, 0.3 );
    PCB_VIA*      nearVia = b.Via( second, at( 0.7, 0 ), 0.6, 0.3 );
    PAD*          pad = b.Pad( first, at( 10, 0 ), 1.0, 0.6 );
    PAD*          nearPad = b.Pad( second, at( 11.1, 0 ), 1.0, 0.6 );

    const std::vector<FOUND> found = b.Check();

    BOOST_CHECK_EQUAL( count( found, DRCE_CLEARANCE, via, nearVia ), 1 );
    BOOST_CHECK_EQUAL( count( found, DRCE_CLEARANCE, pad, nearPad ), 1 );

    // A rule for an inner layer alone is still checked there
    const std::vector<FOUND> inner = b.Check( "(rule inner (layer In1.Cu) (constraint clearance (min 1mm)))" );

    BOOST_CHECK_EQUAL( count( inner, DRCE_CLEARANCE, via, nearVia ), 2 );
}


BOOST_AUTO_TEST_CASE( AViaHoleTooCloseToAPadIsReportedOnce )
{
    SMALL_BOARD b;
    PAD*        pad = b.Pad( b.Net( wxS( "A" ) ), at( 0, 0 ), 1.0, 0 );
    PCB_VIA*    via = b.Via( b.Net( wxS( "B" ) ), at( 1.1, 0 ), 0.6, 0.3 );

    const std::vector<FOUND> found = b.Check( "(rule holes (constraint hole_clearance (min 0.8mm)))" );

    BOOST_CHECK_EQUAL( count( found, DRCE_HOLE_CLEARANCE, pad, via ), 1 );
}


BOOST_AUTO_TEST_CASE( FreePadTakesOneNetForTheWholeNet )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* none = b.Net( wxS( "unconnected-(U1-Pad1)" ) );
    NETINFO_ITEM* mine = b.Net( wxS( "A" ) );
    NETINFO_ITEM* other = b.Net( wxS( "B" ) );
    PAD*          pad = b.Pad( none, at( 0, 0 ), 1.0, 0 );
    pad->SetPinType( wxS( "free" ) );
    BOOST_REQUIRE( pad->IsFreePad() );

    // The first track runs into the pad, the second passes it closer than the clearance without touching
    b.Track( mine, at( -3, 0 ), at( 0, 0 ), 0.25 );
    PCB_TRACK* passing = b.Track( mine, at( -3, 0.7 ), at( 3, 0.7 ), 0.25 );
    PCB_TRACK* stranger = b.Track( other, at( -3, -0.7 ), at( 3, -0.7 ), 0.25 );

    const std::vector<FOUND> found = b.Check();

    BOOST_CHECK_EQUAL( count( found, DRCE_CLEARANCE, pad, passing ), 0 );
    BOOST_CHECK_EQUAL( count( found, DRCE_CLEARANCE, pad, stranger ), 1 );
}


BOOST_AUTO_TEST_CASE( FreePadTakesTheSameNetInAnyOrder )
{
    for( bool isStrangerFirst : { false, true } )
    {
        SMALL_BOARD   b;
        NETINFO_ITEM* none = b.Net( wxS( "unconnected-(U1-Pad1)" ) );
        NETINFO_ITEM* mine = b.Net( wxS( "A" ) );
        NETINFO_ITEM* other = b.Net( wxS( "B" ) );
        PAD*          pad = b.Pad( none, at( 0, 0 ), 1.0, 0 );
        pad->SetPinType( wxS( "free" ) );

        // Two tracks of two nets run into the pad: it takes the net of the one with the lower identifier
        auto add = [&]( NETINFO_ITEM* aNet, double aEndX, const char* aId )
        {
            PCB_TRACK* track = b.Track( aNet, at( aEndX, 0 ), at( 0, 0 ), 0.25 );
            track->SetUuidDirect( KIID( wxString::FromUTF8( aId ) ) );
            return track;
        };

        const char* lower = "00000000-0000-4000-8000-000000000001";
        const char* higher = "00000000-0000-4000-8000-000000000002";
        PCB_TRACK*  stranger = isStrangerFirst ? add( other, 3, higher ) : nullptr;
        PCB_TRACK*  own = add( mine, -3, lower );

        if( !stranger )
            stranger = add( other, 3, higher );

        // A pad at the far end of each track keeps the connectivity from giving them one net
        b.Pad( mine, at( -3, 0 ), 0.5, 0 );
        b.Pad( other, at( 3, 0 ), 0.5, 0 );

        const std::vector<FOUND> found = b.Check();

        BOOST_CHECK_EQUAL( count( found, DRCE_SHORTING_ITEMS, pad, own ), 0 );
        BOOST_CHECK_EQUAL( count( found, DRCE_SHORTING_ITEMS, pad, stranger ), 1 );
    }
}


BOOST_AUTO_TEST_CASE( AZeroLengthTrackCrossesNothing )
{
    SMALL_BOARD   b;
    NETINFO_ITEM* first = b.Net( wxS( "A" ) );
    NETINFO_ITEM* second = b.Net( wxS( "B" ) );
    PCB_TRACK*    track = b.Track( first, at( 0, 0 ), at( 5, 0 ), 0.25 );
    PCB_TRACK*    dot = b.Track( second, at( 2, 0 ), at( 2, 0 ), 0.25 );

    // A pad on each net keeps the connectivity from giving the touching tracks one net
    b.Pad( first, at( 0, 0 ), 0.5, 0 );
    b.Pad( second, at( 2, 3 ), 0.5, 0 );
    b.Track( second, at( 2, 0 ), at( 2, 3 ), 0.25 );

    const std::vector<FOUND> found = b.Check();

    BOOST_CHECK_EQUAL( count( found, DRCE_TRACKS_CROSSING, track, dot ), 0 );

    // It still shorts the two nets
    BOOST_CHECK_EQUAL( count( found, DRCE_SHORTING_ITEMS, track, dot ), 1 );
}


BOOST_AUTO_TEST_CASE( ASecondDrcJobSeesTheRulesAsTheyAreThen )
{
    KI_TEST::SCOPED_TEMP_DIR    directory( "drc_job_rules" );
    const std::filesystem::path boardPath = directory.Path() / "small.kicad_pcb";
    const std::filesystem::path rulesPath = directory.Path() / "small.kicad_dru";

    {
        SMALL_BOARD b;
        b.Track( b.Net( wxS( "A" ) ), at( 100, 100 ), at( 105, 100 ), 0.25 );
        KI_TEST::DumpBoardToFile( *b.board, boardPath.string() );
    }

    // One handler, as a job set has: it keeps the board it loaded
    PCBNEW_JOBS_HANDLER handler( nullptr );
    handler.SetReporter( &NULL_REPORTER::GetInstance() );

    auto runJob = [&]( const char* aReport )
    {
        const std::filesystem::path reportPath = directory.Path() / aReport;
        JOB_PCB_DRC                 job;

        job.m_filename = KI_TEST::ToWxPath( boardPath );
        job.m_parity = false;
        job.m_exitCodeViolations = false;
        job.m_format = JOB_PCB_DRC::OUTPUT_FORMAT::JSON;
        job.SetConfiguredOutputPath( KI_TEST::ToWxPath( reportPath ) );

        BOOST_REQUIRE_EQUAL( handler.JobExportDrc( &job ), CLI::EXIT_CODES::OK );

        std::ifstream report( reportPath );
        return std::string( std::istreambuf_iterator<char>( report ), std::istreambuf_iterator<char>() );
    };

    BOOST_CHECK( runJob( "first.json" ).find( "track_width" ) == std::string::npos );

    std::ofstream( rulesPath ) << "(version 1)\n(rule wide (constraint track_width (min 1mm)))\n";

    BOOST_CHECK( runJob( "second.json" ).find( "track_width" ) != std::string::npos );
}


BOOST_AUTO_TEST_SUITE_END()
