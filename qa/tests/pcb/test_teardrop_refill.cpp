/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program. If not, see
 * <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * Teardrops come out the same from one fill, run or edit to the next: they are judged by the copper the board has,
 * never by the fill being replaced or by the order items were added in.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb_utils/board_test_utils.h>
#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_point.h>
#include <pcb_reference_image.h>
#include <pcb_track.h>
#include <reference_image.h>
#include <teardrop/teardrop.h>
#include <tool/tool_manager.h>
#include <tools/zone_filler_tool.h>
#include <drc/drc_item.h>
#include <trigo.h>
#include <zone.h>

#include <wx/image.h>

#include <map>


namespace
{

VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( pcbIUScale.mmToIU( aX ), pcbIUScale.mmToIU( aY ) );
}


/// A board with a design rule engine and the nets "A" (1) and "B" (2); positions are in millimeters
struct TEARDROP_BOARD
{
    TEARDROP_BOARD() :
            m_board( std::make_unique<BOARD>() )
    {
        BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( m_board.get(), &bds );
        bds.m_DRCEngine->InitEngine( wxFileName() );

        m_board->Add( new NETINFO_ITEM( m_board.get(), wxT( "A" ), 1 ) );
        m_board->Add( new NETINFO_ITEM( m_board.get(), wxT( "B" ), 2 ) );
        m_board->Add( new NETINFO_ITEM( m_board.get(), wxT( "C" ), 3 ) );

        m_toolMgr.SetEnvironment( m_board.get(), nullptr, nullptr, nullptr, nullptr );
        m_dummyTool = new KI_TEST::DUMMY_TOOL();
        m_toolMgr.RegisterTool( m_dummyTool );
        m_toolMgr.RegisterTool( new ZONE_FILLER_TOOL );
    }

    static KIID Id( int aNumber )
    {
        return KIID( wxString::Format( wxT( "00000000-0000-0000-0000-%012d" ), aNumber ) );
    }

    PAD* AddPad( int aNet, PAD_SHAPE aShape, const VECTOR2I& aPosition, double aWidth, double aHeight,
                 const EDA_ANGLE& aAngle = ANGLE_0, int aId = 0 )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        m_board->Add( footprint );

        PAD* pad = new PAD( footprint );

        if( aId )
            pad->SetUuidDirect( Id( aId ) );

        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetShape( PADSTACK::ALL_LAYERS, aShape );
        pad->SetSize( PADSTACK::ALL_LAYERS, at( aWidth, aHeight ) );
        pad->SetPosition( aPosition );
        pad->SetOrientation( aAngle );
        pad->GetTeardropParams().m_Enabled = true;
        footprint->Add( pad );
        pad->SetNetCode( aNet );
        return pad;
    }

    PCB_TRACK* AddTrack( int aNet, const VECTOR2I& aStart, const VECTOR2I& aEnd, double aWidth, int aId = 0 )
    {
        PCB_TRACK* track = new PCB_TRACK( m_board.get() );

        if( aId )
            track->SetUuidDirect( Id( aId ) );

        track->SetLayer( F_Cu );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( pcbIUScale.mmToIU( aWidth ) );
        m_board->Add( track );
        track->SetNetCode( aNet );
        return track;
    }

    static void AddRectangle( ZONE* aZone, double aLeft, double aTop, double aRight, double aBottom )
    {
        aZone->Outline()->NewOutline();

        for( const VECTOR2I& corner :
             { at( aLeft, aTop ), at( aRight, aTop ), at( aRight, aBottom ), at( aLeft, aBottom ) } )
        {
            aZone->Outline()->Append( corner );
        }
    }

    ZONE* AddZone( int aNet, double aLeft, double aTop, double aRight, double aBottom )
    {
        ZONE* zone = new ZONE( m_board.get() );

        zone->SetLayer( F_Cu );
        zone->SetNetCode( aNet );
        AddRectangle( zone, aLeft, aTop, aRight, aBottom );
        m_board->Add( zone );
        return zone;
    }

    /// Repour All, as the editor and the command line run it
    void FillAll()
    {
        m_board->BuildConnectivity();
        BOOST_REQUIRE( m_toolMgr.GetTool<ZONE_FILLER_TOOL>()->FillAllZones( nullptr, nullptr, true ) );
    }

    void UpdateTeardrops()
    {
        m_board->BuildConnectivity();

        BOARD_COMMIT     commit( m_dummyTool );
        TEARDROP_MANAGER manager( m_board.get(), &m_toolMgr );
        manager.UpdateTeardrops( commit, nullptr, nullptr, true );

        if( !commit.Empty() )
            commit.Push( wxT( "Add teardrops" ), SKIP_UNDO | SKIP_SET_DIRTY );
    }

    /// The outline of every copper teardrop, by its identifier
    std::map<KIID, std::vector<VECTOR2I>> Teardrops() const
    {
        std::map<KIID, std::vector<VECTOR2I>> teardrops;

        for( ZONE* zone : m_board->Zones() )
        {
            if( zone->IsTeardropArea() && zone->IsOnCopperLayer() )
                teardrops[zone->m_Uuid] = zone->Outline()->COutline( 0 ).CPoints();
        }

        return teardrops;
    }

    std::unique_ptr<BOARD> m_board;
    TOOL_MANAGER           m_toolMgr;
    KI_TEST::DUMMY_TOOL*   m_dummyTool = nullptr;
};


/// Every copper fill of the zones that are not teardrops, in the order of the board's zones
std::vector<std::vector<VECTOR2I>> fills( const BOARD& aBoard )
{
    std::vector<std::vector<VECTOR2I>> result;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( zone->IsTeardropArea() )
            continue;

        const SHAPE_POLY_SET& polys = *zone->GetFilledPolysList( F_Cu );

        for( int ii = 0; ii < polys.OutlineCount(); ++ii )
            result.push_back( polys.COutline( ii ).CPoints() );
    }

    return result;
}

} // namespace


BOOST_AUTO_TEST_SUITE( TeardropRefill )


// A pad which its net's zone joins to the track wants no teardrop. The first fill must see that as the second does.
BOOST_AUTO_TEST_CASE( FirstFillGivesTheTeardropsOfTheSecond )
{
    TEARDROP_BOARD made;

    // In its net's zone
    made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 1.5, 1.5 );
    made.AddTrack( 1, at( 10, 10 ), at( 14, 10 ), 0.25 );
    made.AddZone( 1, 5, 5, 16, 15 );

    // Outside any zone: this one keeps its teardrop
    made.AddPad( 2, PAD_SHAPE::CIRCLE, at( 30, 10 ), 1.5, 1.5 );
    made.AddTrack( 2, at( 30, 10 ), at( 34, 10 ), 0.25 );

    made.FillAll();

    std::map<KIID, std::vector<VECTOR2I>> first = made.Teardrops();
    std::vector<std::vector<VECTOR2I>>    firstFills = fills( *made.m_board );

    made.FillAll();

    BOOST_CHECK_EQUAL( first.size(), 1 );
    BOOST_CHECK( first == made.Teardrops() );
    BOOST_CHECK( firstFills == fills( *made.m_board ) );
}


// An outline which only a teardrop joined to its net is isolated copper once that teardrop is dropped.
BOOST_AUTO_TEST_CASE( CopperReachedOnlyByADroppedTeardropIsRemoved )
{
    TEARDROP_BOARD made;

    made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 2, 2 );
    made.AddTrack( 1, at( 10, 10 ), at( 14, 10 ), 0.25 );

    // Joins the pad and the track from below
    made.AddZone( 1, 5, 10, 16, 15 );

    // Beside the track, under the teardrop's flank alone, and a second outline which a pad holds
    ZONE* flank = made.AddZone( 1, 11.05, 8.6, 12.4, 9.75 );
    flank->SetPadConnection( ZONE_CONNECTION::FULL );
    TEARDROP_BOARD::AddRectangle( flank, 20, 5, 24, 8 );
    made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 22, 6.5 ), 1, 1 );

    made.FillAll();

    BOOST_CHECK( !flank->GetFilledPolysList( F_Cu )->Collide( at( 11.2, 9.5 ) ) );
    BOOST_CHECK( flank->GetFilledPolysList( F_Cu )->Collide( at( 21, 6 ) ) );
}


// A via which drops its pad where nothing connects is flashed by the zone around it only once that has filled. The
// teardrop fitted beside it must leave room for the pad from the first fill on.
BOOST_AUTO_TEST_CASE( TeardropKeepsClearOfAViaPadTheFillWillFlash )
{
    TEARDROP_BOARD made;

    made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 2, 2 );
    made.AddTrack( 1, at( 10, 10 ), at( 14, 10 ), 0.25 );

    PCB_VIA* via = new PCB_VIA( made.m_board.get() );
    via->SetPosition( at( 11.6, 11.0 ) );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetDrill( pcbIUScale.mmToIU( 0.2 ) );
    via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 1.2 ) );
    via->Padstack().SetUnconnectedLayerMode( UNCONNECTED_LAYER_MODE::REMOVE_ALL );
    made.m_board->Add( via );
    via->SetNetCode( 2 );

    made.AddZone( 2, 11.4, 10.8, 13.5, 12.5 );

    made.FillAll();

    std::map<KIID, std::vector<VECTOR2I>> first = made.Teardrops();
    BOOST_REQUIRE_EQUAL( first.size(), 1 );
    BOOST_REQUIRE( via->FlashLayer( F_Cu ) );

    SHAPE_LINE_CHAIN teardrop( first.begin()->second, true );
    BOOST_CHECK( !via->GetEffectiveShape( F_Cu )->Collide( &teardrop, pcbIUScale.mmToIU( 0.19 ) ) );

    made.FillAll();
    BOOST_CHECK( first == made.Teardrops() );
}


// Teardrops of two nets shrink to fit beside each other; which goes first must not depend on which track the board
// happens to hold first.
BOOST_AUTO_TEST_CASE( TeardropsDoNotDependOnTheOrderOfTracks )
{
    for( double spacing = 2.2; spacing < 2.75; spacing += 0.05 )
    {
        std::map<KIID, std::vector<VECTOR2I>> results[2];

        for( int order = 0; order < 2; ++order )
        {
            TEARDROP_BOARD made;

            made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 2, 2, ANGLE_0, 11 );
            made.AddPad( 2, PAD_SHAPE::CIRCLE, at( 10, 10 + spacing ), 2, 2, ANGLE_0, 12 );

            for( int ii : { order, 1 - order } )
            {
                double y = 10 + ii * spacing;
                double toward = ii ? -1.0 : 1.0;

                made.AddTrack( ii + 1, at( 10, y ), at( 13, y + toward * 0.8 ), 0.25, 21 + ii );
            }

            made.UpdateTeardrops();
            results[order] = made.Teardrops();
        }

        BOOST_CHECK_MESSAGE( results[0] == results[1], "the order of the tracks shows at spacing " << spacing );
        BOOST_CHECK( !results[0].empty() );
    }
}


// Copper with no net has nothing to tell its conductors apart, so two joints of equal widths compete for the space
// between them.
BOOST_AUTO_TEST_CASE( TrackJointTeardropsDoNotDependOnTheOrderOfTracks )
{
    for( double spacing = 0.7; spacing < 1.45; spacing += 0.05 )
    {
        std::map<KIID, std::vector<VECTOR2I>> results[2];

        for( int order = 0; order < 2; ++order )
        {
            TEARDROP_BOARD made;

            made.m_board->GetDesignSettings().GetTeadropParamsList()->GetParameters( TARGET_TRACK )->m_Enabled = true;

            for( int ii : { order, 1 - order } )
            {
                double y = 10 + ii * spacing;
                double direction = ii ? -1.0 : 1.0;
                double x = ii ? 11.0 : 10.0;

                made.AddTrack( 0, at( x, y ), at( x + direction * 3, y ), 0.2, 21 + ii );
                made.AddTrack( 0, at( x - direction * 3, y ), at( x, y ), 1.0, 31 + ii );
            }

            made.UpdateTeardrops();
            results[order] = made.Teardrops();
        }

        BOOST_CHECK_MESSAGE( results[0] == results[1], "the order of the tracks shows at spacing " << spacing );
    }
}


// A snap point or a reference image carries no copper: putting one beside a teardrop must leave that teardrop be.
BOOST_AUTO_TEST_CASE( ItemsWithoutCopperDoNotRebuildTeardrops )
{
    TEARDROP_BOARD made;

    made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 1.5, 1.5 );
    made.AddTrack( 1, at( 10, 10 ), at( 14, 10 ), 0.25 );
    made.UpdateTeardrops();

    auto teardrop = [&]() -> ZONE*
    {
        for( ZONE* zone : made.m_board->Zones() )
        {
            if( zone->IsTeardropArea() && zone->IsOnCopperLayer() )
                return zone;
        }

        return nullptr;
    };

    ZONE* before = teardrop();
    BOOST_REQUIRE( before );

    PCB_POINT* point = new PCB_POINT( made.m_board.get() );
    point->SetLayer( F_Cu );
    point->SetPosition( at( 11, 10.3 ) );

    PCB_REFERENCE_IMAGE* image = new PCB_REFERENCE_IMAGE( made.m_board.get(), at( 11, 10 ), F_Cu );
    BOOST_REQUIRE( image->GetReferenceImage().SetImage( wxImage( 100, 100 ) ) );

    for( BOARD_ITEM* item : std::initializer_list<BOARD_ITEM*>{
                 new PCB_MARKER( DRC_ITEM::Create( DRCE_CLEARANCE ), at( 11, 10 ), F_Cu ), point, image } )
    {
        BOARD_COMMIT commit( &made.m_toolMgr, true, false );
        commit.Add( item );
        commit.Push( wxT( "Add" ), SKIP_UNDO | SKIP_SET_DIRTY );

        BOOST_CHECK_MESSAGE( teardrop() == before, "rebuilt after adding " << item->GetClass() );
    }
}


// A reference image and a point are never manufactured, so neither is in a teardrop's way.
BOOST_AUTO_TEST_CASE( ImagesAndPointsAreNotTeardropObstacles )
{
    for( bool inFootprint : { false, true } )
    {
        TEARDROP_BOARD made;

        PAD* pad = made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 1.5, 1.5 );
        made.AddTrack( 1, at( 10, 10 ), at( 14, 10 ), 0.25 );

        if( inFootprint )
        {
            PCB_POINT* point = new PCB_POINT( pad->GetParentFootprint() );
            point->SetLayer( F_Cu );
            point->SetPosition( at( 11, 10.3 ) );
            pad->GetParentFootprint()->Add( point );
        }
        else
        {
            PCB_REFERENCE_IMAGE* image = new PCB_REFERENCE_IMAGE( made.m_board.get(), at( 11, 10 ), F_Cu );
            BOOST_REQUIRE( image->GetReferenceImage().SetImage( wxImage( 100, 100 ) ) );
            made.m_board->Add( image );
        }

        made.UpdateTeardrops();

        BOOST_CHECK_MESSAGE( made.Teardrops().size() == 1, "in a footprint: " << inFootprint );
    }
}


// A teardrop on a rotated pad is the teardrop of the upright pad, rotated.
BOOST_AUTO_TEST_CASE( TeardropOfARotatedPadHasTheSameShape )
{
    for( PAD_SHAPE shape : { PAD_SHAPE::ROUNDRECT, PAD_SHAPE::OVAL } )
    {
        std::vector<VECTOR2I> upright;

        for( double degrees : { 0.0, 90.0, 30.0 } )
        {
            TEARDROP_BOARD  made;
            const VECTOR2I  center = at( 10, 10 );
            const EDA_ANGLE angle( degrees, DEGREES_T );
            VECTOR2I        end = at( 3, 1.5 );

            RotatePoint( end, angle );

            PAD* pad = made.AddPad( 1, shape, center, 2.0, 1.4, angle );
            pad->SetRoundRectRadiusRatio( PADSTACK::ALL_LAYERS, 0.5 );
            pad->GetTeardropParams().m_CurvedEdges = true;
            made.AddTrack( 1, center, center + end, 0.25 );

            made.UpdateTeardrops();

            BOOST_REQUIRE_EQUAL( made.Teardrops().size(), 1 );
            std::vector<VECTOR2I> points = made.Teardrops().begin()->second;

            for( VECTOR2I& point : points )
            {
                point -= center;
                RotatePoint( point, -angle );
            }

            if( upright.empty() )
            {
                upright = points;
                continue;
            }

            SHAPE_LINE_CHAIN expected( upright, true );
            int              worst = 0;

            for( const VECTOR2I& point : points )
                worst = std::max( worst,
                                  static_cast<int>( ( expected.NearestPoint( point ) - point ).EuclideanNorm() ) );

            BOOST_CHECK_MESSAGE( worst < pcbIUScale.mmToIU( 0.02 ), "shape " << static_cast<int>( shape ) << " at "
                                                                             << degrees << " degrees is off by "
                                                                             << pcbIUScale.IUTomm( worst ) << " mm" );
        }
    }
}


// The fill remembers which of its outlines are copper with no connection; deleting others must not move that note.
BOOST_AUTO_TEST_CASE( IslandNotesStayOnTheirOutlines )
{
    // The fill's outlines come in an order of their own, so strips are tried both ways across, the pad at either end
    for( bool upright : { false, true } )
    {
        for( bool padFirst : { false, true } )
        {
            TEARDROP_BOARD made;

            auto place = [&]( double aAlong, double aAcross )
            {
                return upright ? at( aAcross, aAlong ) : at( aAlong, aAcross );
            };

            ZONE* zone = upright ? made.AddZone( 1, 0, 0, 4, 40 ) : made.AddZone( 1, 0, 0, 40, 4 );
            zone->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::AREA );
            zone->SetMinIslandArea( static_cast<long long>( pcbIUScale.mmToIU( 3 ) ) * pcbIUScale.mmToIU( 3 ) );

            // Tracks of the other net cut the zone into strips, alternately narrow (removed) and wide (kept)
            for( double cut : { 7.0, 9.0, 14.0, 16.0, 21.0, 23.0, 28.0, 30.0, 35.0, 37.0 } )
            {
                double along = padFirst ? cut - 3 : cut;

                made.AddTrack( 2, place( along, -1 ), place( along, 5 ), 0.2 );
            }

            PAD* pad = made.AddPad( 1, PAD_SHAPE::CIRCLE, place( padFirst ? 2 : 38.5, 2 ), 1, 1 );

            made.FillAll();

            const SHAPE_POLY_SET& polys = *zone->GetFilledPolysList( F_Cu );
            int                   wrong = 0;

            BOOST_REQUIRE_GT( polys.OutlineCount(), 1 );

            for( int ii = 0; ii < polys.OutlineCount(); ++ii )
            {
                BOX2I box = polys.COutline( ii ).BBox();

                box.Inflate( pcbIUScale.mmToIU( 1 ) );
                wrong += zone->IsIsland( F_Cu, ii ) == box.Contains( pad->GetPosition() );
            }

            BOOST_CHECK_MESSAGE( wrong == 0,
                                 wrong << " wrong notes, upright " << upright << ", pad first " << padFirst );
        }
    }
}


// Plot and the other outputs check the zones by filling them again with the teardrops as they stand. A teardrop which
// was dropped must have left no trace in a pour of another net, or every check finds a board just poured out of date.
BOOST_AUTO_TEST_CASE( ADroppedTeardropLeavesNoNotchInAPourOfAnotherNet )
{
    std::vector<std::vector<VECTOR2I>> without;

    for( bool teardrops : { false, true } )
    {
        TEARDROP_BOARD made;

        PAD* pad = made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 2, 2 );
        pad->GetTeardropParams().m_Enabled = teardrops;
        pad->GetTeardropParams().m_BestLengthRatio = 1.0;
        pad->GetTeardropParams().m_TdMaxLen = pcbIUScale.mmToIU( 3 );
        made.AddTrack( 1, at( 10, 10 ), at( 15, 10 ), 0.25 );

        // The pad's net joins it from below; the other net's pour, which outranks it, comes up to the track
        made.AddZone( 1, 5, 10, 17, 15 );
        made.AddZone( 2, 5, 5, 17, 9.8 )->SetAssignedPriority( 1 );
        made.AddPad( 2, PAD_SHAPE::CIRCLE, at( 6, 6 ), 1, 1 )->GetTeardropParams().m_Enabled = false;

        made.FillAll();

        BOOST_REQUIRE_EQUAL( made.Teardrops().size(), 0 );

        std::vector<std::vector<VECTOR2I>> poured = fills( *made.m_board );

        KI_TEST::FillZones( made.m_board.get() );
        BOOST_CHECK_MESSAGE( poured == fills( *made.m_board ), "a second fill gives other copper" );

        if( !teardrops )
            without = poured;
        else
            BOOST_CHECK_MESSAGE( poured == without, "the dropped teardrop shows in the fill" );
    }
}


// Here the notch would part the pour: its far end would be taken as an island, and a lower pour would fill the place
BOOST_AUTO_TEST_CASE( APourWhichADroppedTeardropPartedIsFilledAgain )
{
    std::vector<std::vector<VECTOR2I>> without;

    for( bool teardrops : { false, true } )
    {
        TEARDROP_BOARD made;

        PAD* pad = made.AddPad( 1, PAD_SHAPE::CIRCLE, at( 10, 10 ), 2, 2 );
        pad->GetTeardropParams().m_Enabled = teardrops;
        pad->GetTeardropParams().m_BestLengthRatio = 1.0;
        pad->GetTeardropParams().m_TdMaxLen = pcbIUScale.mmToIU( 3 );
        made.AddTrack( 1, at( 10, 10 ), at( 15, 10 ), 0.25 );
        made.AddZone( 1, 5, 10, 24, 15 );

        // A strip along the track, reached from its pad only past the pad which has the teardrop
        ZONE* strip = made.AddZone( 2, 11.2, 5, 12, 9.8 );
        strip->SetAssignedPriority( 2 );
        strip->SetPadConnection( ZONE_CONNECTION::FULL );
        strip->Outline()->RemoveAllContours();
        strip->Outline()->NewOutline();

        for( const VECTOR2I& corner :
             { at( 11.2, 5 ), at( 12, 5 ), at( 12, 9 ), at( 22, 9 ), at( 22, 9.8 ), at( 11.2, 9.8 ) } )
        {
            strip->Outline()->Append( corner );
        }

        made.AddPad( 2, PAD_SHAPE::CIRCLE, at( 11.6, 6 ), 0.5, 0.5 )->GetTeardropParams().m_Enabled = false;

        made.AddZone( 3, 15, 5, 22, 9.8 )->SetAssignedPriority( 1 );
        made.AddPad( 3, PAD_SHAPE::CIRCLE, at( 21, 6 ), 0.5, 0.5 )->GetTeardropParams().m_Enabled = false;

        made.FillAll();

        BOOST_REQUIRE_EQUAL( made.Teardrops().size(), 0 );

        std::vector<std::vector<VECTOR2I>> poured = fills( *made.m_board );

        KI_TEST::FillZones( made.m_board.get() );
        BOOST_CHECK_MESSAGE( poured == fills( *made.m_board ), "a second fill gives other copper" );

        if( !teardrops )
            without = poured;
        else
            BOOST_CHECK_MESSAGE( poured == without, "the dropped teardrop shows in the fill" );
    }
}


BOOST_AUTO_TEST_SUITE_END()
