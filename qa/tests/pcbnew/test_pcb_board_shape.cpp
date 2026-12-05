/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <boost/test/unit_test.hpp>
#include <pcbnew_utils/board_test_utils.h>

#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <pcb_shape.h>
#include <tool/tool_manager.h>
#include <tools/pcb_board_shape.h>


BOOST_AUTO_TEST_SUITE( PcbBoardShape )

namespace
{
constexpr int MM = 1000000;

struct SHAPE_FIXTURE
{
    SHAPE_FIXTURE()
    {
        mgr.SetEnvironment( &board, nullptr, nullptr, nullptr, nullptr );
        dummyTool = new KI_TEST::DUMMY_TOOL();
        mgr.RegisterTool( dummyTool );
    }

    PCB_SHAPE* add( SHAPE_T aType, PCB_LAYER_ID aLayer, VECTOR2I aStart, VECTOR2I aEnd )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( &board, aType );
        shape->SetLayer( aLayer );
        shape->SetStart( aStart );
        shape->SetEnd( aEnd );
        shape->SetWidth( 100000 );
        board.Add( shape );
        return shape;
    }

    PCB_SHAPE* addRectangle( PCB_LAYER_ID aLayer, int aX0, int aY0, int aX1, int aY1 )
    {
        return add( SHAPE_T::RECTANGLE, aLayer, VECTOR2I( aX0 * MM, aY0 * MM ), VECTOR2I( aX1 * MM, aY1 * MM ) );
    }

    int countOn( PCB_LAYER_ID aLayer )
    {
        int count = 0;

        for( BOARD_ITEM* item : board.Drawings() )
            count += item->GetLayer() == aLayer ? 1 : 0;

        return count;
    }

    BOARD                board;
    TOOL_MANAGER         mgr;
    KI_TEST::DUMMY_TOOL* dummyTool = nullptr;
};
} // namespace


BOOST_FIXTURE_TEST_CASE( RectangleBecomesTheBoardShape, SHAPE_FIXTURE )
{
    PCB_SHAPE* oldOutline = addRectangle( Edge_Cuts, 0, 0, 10, 10 );
    PCB_SHAPE* drawn = addRectangle( Dwgs_User, 0, 0, 50, 30 );
    drawn->SetFilled( true );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, { drawn }, BOARD_SHAPE_MODE::REPLACE_OUTLINE, commit );
    commit.Push( wxT( "Define" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( result.m_changed, 1 );
    BOOST_CHECK_EQUAL( result.m_removed, 1 );
    BOOST_CHECK_EQUAL( drawn->GetLayer(), Edge_Cuts );
    BOOST_CHECK( drawn->GetFillMode() == FILL_T::NO_FILL );
    BOOST_CHECK_EQUAL( drawn->GetWidth(), board.GetDesignSettings().GetLineThickness( Edge_Cuts ) );
    BOOST_CHECK_EQUAL( countOn( Edge_Cuts ), 1 );
    BOOST_CHECK( oldOutline != nullptr );
}


BOOST_FIXTURE_TEST_CASE( CircleBecomesTheBoardShape, SHAPE_FIXTURE )
{
    PCB_SHAPE* circle = add( SHAPE_T::CIRCLE, Cmts_User, VECTOR2I( 20 * MM, 20 * MM ), VECTOR2I( 30 * MM, 20 * MM ) );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, { circle }, BOARD_SHAPE_MODE::REPLACE_OUTLINE, commit );
    commit.Push( wxT( "Define" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( circle->GetLayer(), Edge_Cuts );
    BOOST_CHECK_EQUAL( result.m_removed, 0 );
}


BOOST_FIXTURE_TEST_CASE( PolygonBecomesTheBoardShape, SHAPE_FIXTURE )
{
    PCB_SHAPE* polygon = new PCB_SHAPE( &board, SHAPE_T::POLY );
    polygon->SetLayer( Eco1_User );
    polygon->SetPolyPoints( { VECTOR2I( 0, 0 ), VECTOR2I( 40 * MM, 0 ), VECTOR2I( 40 * MM, 20 * MM ),
                              VECTOR2I( 20 * MM, 30 * MM ), VECTOR2I( 0, 20 * MM ) } );
    polygon->SetFilled( true );
    board.Add( polygon );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, { polygon }, BOARD_SHAPE_MODE::REPLACE_OUTLINE, commit );
    commit.Push( wxT( "Define" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( polygon->GetLayer(), Edge_Cuts );
    BOOST_CHECK( polygon->GetFillMode() == FILL_T::NO_FILL );
}


BOOST_FIXTURE_TEST_CASE( ChainedLinesBecomeTheBoardShape, SHAPE_FIXTURE )
{
    const VECTOR2I          corner[4] = { VECTOR2I( 0, 0 ), VECTOR2I( 30 * MM, 0 ), VECTOR2I( 30 * MM, 20 * MM ),
                                          VECTOR2I( 0, 20 * MM ) };
    std::vector<PCB_SHAPE*> lines;

    for( int i = 0; i < 4; ++i )
        lines.push_back( add( SHAPE_T::SEGMENT, User_1, corner[i], corner[( i + 1 ) % 4] ) );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, lines, BOARD_SHAPE_MODE::REPLACE_OUTLINE, commit );
    commit.Push( wxT( "Define" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( result.m_changed, 4 );
    BOOST_CHECK_EQUAL( countOn( Edge_Cuts ), 4 );
    BOOST_CHECK_EQUAL( countOn( User_1 ), 0 );
}


BOOST_FIXTURE_TEST_CASE( OpenLinesAreRefusedAndNothingChanges, SHAPE_FIXTURE )
{
    PCB_SHAPE* outline = addRectangle( Edge_Cuts, 0, 0, 10, 10 );
    PCB_SHAPE* a = add( SHAPE_T::SEGMENT, User_1, VECTOR2I( 0, 0 ), VECTOR2I( 30 * MM, 0 ) );
    PCB_SHAPE* b = add( SHAPE_T::SEGMENT, User_1, VECTOR2I( 30 * MM, 0 ), VECTOR2I( 30 * MM, 20 * MM ) );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, { a, b }, BOARD_SHAPE_MODE::REPLACE_OUTLINE, commit );

    BOOST_CHECK( !result.IsOk() );
    BOOST_CHECK_EQUAL( result.m_changed, 0 );
    BOOST_CHECK_EQUAL( a->GetLayer(), User_1 );
    BOOST_CHECK_EQUAL( outline->GetLayer(), Edge_Cuts );
    BOOST_CHECK_EQUAL( countOn( Edge_Cuts ), 1 );
}


BOOST_FIXTURE_TEST_CASE( NothingSelectedIsRefused, SHAPE_FIXTURE )
{
    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, {}, BOARD_SHAPE_MODE::REPLACE_OUTLINE, commit );

    BOOST_CHECK( !result.IsOk() );
}


BOOST_FIXTURE_TEST_CASE( CutoutKeepsTheOutline, SHAPE_FIXTURE )
{
    addRectangle( Edge_Cuts, 0, 0, 50, 40 );
    PCB_SHAPE* hole = add( SHAPE_T::CIRCLE, Dwgs_User, VECTOR2I( 25 * MM, 20 * MM ), VECTOR2I( 30 * MM, 20 * MM ) );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = DefineBoardShape( board, { hole }, BOARD_SHAPE_MODE::ADD_CUTOUT, commit );
    commit.Push( wxT( "Cutout" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( result.m_removed, 0 );
    BOOST_CHECK_EQUAL( countOn( Edge_Cuts ), 2 );

    // The board polygon has the circle as a hole
    SHAPE_POLY_SET outline;
    BOOST_REQUIRE( board.GetBoardPolygonOutlines( outline, false ) );
    BOOST_CHECK_EQUAL( outline.OutlineCount(), 1 );
    BOOST_CHECK_EQUAL( outline.HoleCount( 0 ), 1 );
}


BOOST_FIXTURE_TEST_CASE( PrimitivesCopyTheOutline, SHAPE_FIXTURE )
{
    addRectangle( Edge_Cuts, 0, 0, 50, 40 );
    add( SHAPE_T::CIRCLE, Edge_Cuts, VECTOR2I( 25 * MM, 20 * MM ), VECTOR2I( 30 * MM, 20 * MM ) );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = CreatePrimitivesFromBoardShape( board, Dwgs_User, commit );
    commit.Push( wxT( "Primitives" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( result.m_changed, 2 );
    BOOST_CHECK_EQUAL( countOn( Edge_Cuts ), 2 );
    BOOST_CHECK_EQUAL( countOn( Dwgs_User ), 2 );

    BOARD_COMMIT again( dummyTool );
    BOOST_CHECK( !CreatePrimitivesFromBoardShape( board, Edge_Cuts, again ).IsOk() );
}


BOOST_FIXTURE_TEST_CASE( PrimitivesTargetLayerFollowsTheActiveUserLayer, SHAPE_FIXTURE )
{
    BOOST_CHECK_EQUAL( PrimitivesTargetLayer( User_3 ), User_3 );
    BOOST_CHECK_EQUAL( PrimitivesTargetLayer( Eco2_User ), Eco2_User );
    BOOST_CHECK_EQUAL( PrimitivesTargetLayer( Edge_Cuts ), Dwgs_User );
    BOOST_CHECK_EQUAL( PrimitivesTargetLayer( F_Cu ), Dwgs_User );
}

BOOST_FIXTURE_TEST_CASE( RedefineReplacesEveryShapeOnEdgeCuts, SHAPE_FIXTURE )
{
    addRectangle( Edge_Cuts, 0, 0, 10, 10 );
    add( SHAPE_T::CIRCLE, Edge_Cuts, VECTOR2I( 5 * MM, 5 * MM ), VECTOR2I( 6 * MM, 5 * MM ) );
    PCB_SHAPE* other = addRectangle( Dwgs_User, 0, 0, 3, 3 );

    PCB_SHAPE* outline = new PCB_SHAPE( &board, SHAPE_T::POLY );
    outline->SetLayer( Edge_Cuts );
    outline->SetPolyPoints( { VECTOR2I( 0, 0 ), VECTOR2I( 40 * MM, 0 ), VECTOR2I( 40 * MM, 20 * MM ),
                              VECTOR2I( 20 * MM, 30 * MM ), VECTOR2I( 0, 20 * MM ) } );

    BOARD_COMMIT       commit( dummyTool );
    BOARD_SHAPE_RESULT result = RedefineBoardShape( board, outline, commit );
    commit.Push( wxT( "Redefine" ) );

    BOOST_CHECK( result.IsOk() );
    BOOST_CHECK_EQUAL( result.m_removed, 2 );
    BOOST_CHECK_EQUAL( result.m_changed, 1 );

    // The new outline is the whole board shape; the drawing on another layer is untouched
    const std::vector<PCB_SHAPE*> shape = BoardShapeItems( board );

    BOOST_REQUIRE_EQUAL( shape.size(), 1u );
    BOOST_CHECK( shape[0] == outline );
    BOOST_CHECK( other->GetParent() == &board );
    BOOST_CHECK_EQUAL( countOn( Dwgs_User ), 1 );
}


BOOST_FIXTURE_TEST_CASE( RedefineStagesItsChangesOnTheCommit, SHAPE_FIXTURE )
{
    addRectangle( Edge_Cuts, 0, 0, 10, 10 );

    PCB_SHAPE* outline = new PCB_SHAPE( &board, SHAPE_T::RECTANGLE );
    outline->SetLayer( Edge_Cuts );
    outline->SetStart( VECTOR2I( 0, 0 ) );
    outline->SetEnd( VECTOR2I( 30 * MM, 20 * MM ) );

    BOARD_COMMIT commit( dummyTool );
    RedefineBoardShape( board, outline, commit );

    // Staged, not yet pushed: the board still has its old shape until the caller pushes
    BOOST_CHECK_EQUAL( BoardShapeItems( board ).size(), 1u );
    BOOST_CHECK( BoardShapeItems( board )[0] != outline );
}


BOOST_FIXTURE_TEST_CASE( RedefineRefusesAShapeThatIsNotClosedOrNotOnEdgeCuts, SHAPE_FIXTURE )
{
    PCB_SHAPE* oldOutline = addRectangle( Edge_Cuts, 0, 0, 10, 10 );

    PCB_SHAPE* line = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
    line->SetLayer( Edge_Cuts );
    line->SetStart( VECTOR2I( 0, 0 ) );
    line->SetEnd( VECTOR2I( 10 * MM, 0 ) );

    PCB_SHAPE* wrongLayer = new PCB_SHAPE( &board, SHAPE_T::RECTANGLE );
    wrongLayer->SetLayer( Dwgs_User );
    wrongLayer->SetStart( VECTOR2I( 0, 0 ) );
    wrongLayer->SetEnd( VECTOR2I( 10 * MM, 10 * MM ) );

    BOARD_COMMIT commit( dummyTool );

    BOOST_CHECK( !RedefineBoardShape( board, line, commit ).IsOk() );
    BOOST_CHECK( !RedefineBoardShape( board, wrongLayer, commit ).IsOk() );
    BOOST_CHECK( !RedefineBoardShape( board, nullptr, commit ).IsOk() );
    BOOST_CHECK( commit.Empty() );
    BOOST_CHECK( BoardShapeItems( board ).size() == 1 && BoardShapeItems( board )[0] == oldOutline );

    delete line;
    delete wrongLayer;
}


BOOST_FIXTURE_TEST_CASE( BoardShapeItemsAreTheEdgeCutsShapesOfTheBoard, SHAPE_FIXTURE )
{
    BOOST_CHECK( BoardShapeItems( board ).empty() );

    PCB_SHAPE* first = addRectangle( Edge_Cuts, 0, 0, 10, 10 );
    PCB_SHAPE* second = add( SHAPE_T::SEGMENT, Edge_Cuts, VECTOR2I( 0, 0 ), VECTOR2I( MM, 0 ) );
    addRectangle( Dwgs_User, 0, 0, 3, 3 );
    addRectangle( F_SilkS, 0, 0, 3, 3 );

    const std::vector<PCB_SHAPE*> shape = BoardShapeItems( board );

    BOOST_REQUIRE_EQUAL( shape.size(), 2u );
    BOOST_CHECK( ( shape[0] == first && shape[1] == second ) || ( shape[0] == second && shape[1] == first ) );
}


BOOST_AUTO_TEST_SUITE_END()
