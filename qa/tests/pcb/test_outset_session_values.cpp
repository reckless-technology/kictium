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
#include <pcb_utils/board_test_utils.h>

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <layer_ids.h>
#include <settings/settings_manager.h>
#include <tools/outset_session_values.h>

#include <memory>
#include <optional>
#include <vector>

// The Outset dialog's parameters are remembered from one outset to the next on one board and start again from their
// defaults when a board not seen before is loaded (#833, the rule of #831). The line width is the board's own for
// the layer: before #833 it was read once, from the first board opened, and offered for every board after it.

namespace
{
const char* const FIRST_BOARD = "issue18";
const char* const SECOND_BOARD = "vme-wren";

const int FIRST_EDGE_WIDTH = pcbIUScale.mmToIU( 0.05 );
const int FIRST_COURTYARD_WIDTH = pcbIUScale.mmToIU( 0.04 );
const int SECOND_EDGE_WIDTH = pcbIUScale.mmToIU( 0.15 );
const int SECOND_COURTYARD_WIDTH = pcbIUScale.mmToIU( 0.07 );


struct BOARDS
{
    /// \a aRelPath loaded into a board of its own, with a settings manager of its own, its edge and courtyard line
    /// widths set to \a aEdgeWidth and \a aCourtyardWidth so that each board's differ from the other's
    std::unique_ptr<BOARD> Load( const char* aRelPath, int aEdgeWidth, int aCourtyardWidth )
    {
        m_settingsManagers.push_back( std::make_unique<SETTINGS_MANAGER>() );
        std::unique_ptr<BOARD> board;
        KI_TEST::LoadBoard( *m_settingsManagers.back(), aRelPath, board );
        BOOST_REQUIRE( board );

        BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
        settings.m_LineThickness[LAYER_CLASS_EDGES] = aEdgeWidth;
        settings.m_LineThickness[LAYER_CLASS_COURTYARD] = aCourtyardWidth;
        BOOST_REQUIRE_EQUAL( settings.GetLineThickness( Edge_Cuts ), aEdgeWidth );
        BOOST_REQUIRE_EQUAL( settings.GetLineThickness( F_CrtYd ), aCourtyardWidth );
        return board;
    }

    std::unique_ptr<BOARD> LoadFirst() { return Load( FIRST_BOARD, FIRST_EDGE_WIDTH, FIRST_COURTYARD_WIDTH ); }
    std::unique_ptr<BOARD> LoadSecond() { return Load( SECOND_BOARD, SECOND_EDGE_WIDTH, SECOND_COURTYARD_WIDTH ); }

    std::vector<std::unique_ptr<SETTINGS_MANAGER>> m_settingsManagers;
};


/// Every parameter changed from what either editor's defaults hold
void ChangeEveryParameter( OUTSET_ROUTINE::PARAMETERS& aParameters )
{
    aParameters.outsetDistance = pcbIUScale.mmToIU( 0.6 );
    aParameters.roundCorners = !aParameters.roundCorners;
    aParameters.useSourceLayers = !aParameters.useSourceLayers;
    aParameters.useSourceWidths = !aParameters.useSourceWidths;
    aParameters.layer = B_SilkS;
    aParameters.lineWidth = pcbIUScale.mmToIU( 0.33 );
    aParameters.gridRounding = pcbIUScale.mmToIU( 0.2 );
    aParameters.deleteSourceItems = !aParameters.deleteSourceItems;
}


void CheckEqual( const OUTSET_ROUTINE::PARAMETERS& aActual, const OUTSET_ROUTINE::PARAMETERS& aExpected )
{
    BOOST_CHECK_EQUAL( aActual.outsetDistance, aExpected.outsetDistance );
    BOOST_CHECK_EQUAL( aActual.roundCorners, aExpected.roundCorners );
    BOOST_CHECK_EQUAL( aActual.useSourceLayers, aExpected.useSourceLayers );
    BOOST_CHECK_EQUAL( aActual.useSourceWidths, aExpected.useSourceWidths );
    BOOST_CHECK_EQUAL( aActual.layer, aExpected.layer );
    BOOST_CHECK_EQUAL( aActual.lineWidth, aExpected.lineWidth );
    BOOST_CHECK( aActual.gridRounding == aExpected.gridRounding );
    BOOST_CHECK_EQUAL( aActual.deleteSourceItems, aExpected.deleteSourceItems );
}


/// Kept on a board seen before, back to the defaults on a new one, kept again on a return to the first board
void CheckFollowsBoards( bool aIsFootprintEditor, BOARD& aFirst, BOARD& aSecond )
{
    OUTSET_SESSION_VALUES values;
    values.FollowBoard( &aFirst, aIsFootprintEditor );
    CheckEqual( values.parameters, OUTSET_SESSION_VALUES::Defaults( aIsFootprintEditor, aFirst ) );

    ChangeEveryParameter( values.parameters );
    const OUTSET_ROUTINE::PARAMETERS chosen = values.parameters;

    // The same board, as a rules-only reload or the next outset sees it: every parameter kept
    values.FollowBoard( &aFirst, aIsFootprintEditor );
    CheckEqual( values.parameters, chosen );

    // The next board: every parameter back to its default, with the next board's own line width
    values.FollowBoard( &aSecond, aIsFootprintEditor );
    CheckEqual( values.parameters, OUTSET_SESSION_VALUES::Defaults( aIsFootprintEditor, aSecond ) );

    // Back to the first board's tab, still open: the parameters stay as they are now
    ChangeEveryParameter( values.parameters );
    const OUTSET_ROUTINE::PARAMETERS chosenOnSecond = values.parameters;
    values.FollowBoard( &aFirst, aIsFootprintEditor );
    CheckEqual( values.parameters, chosenOnSecond );

    // No board: nothing happens
    values.FollowBoard( nullptr, aIsFootprintEditor );
    CheckEqual( values.parameters, chosenOnSecond );
}
} // namespace


BOOST_FIXTURE_TEST_SUITE( OutsetSessionValues, BOARDS )


// The defaults are what the two function statics held before #833, apart from the line width
BOOST_AUTO_TEST_CASE( TheFootprintEditorDefaultsSuitACourtyard )
{
    std::unique_ptr<BOARD> board = LoadFirst();

    const OUTSET_ROUTINE::PARAMETERS defaults = OUTSET_SESSION_VALUES::Defaults( true, *board );

    BOOST_CHECK_EQUAL( defaults.outsetDistance, pcbIUScale.mmToIU( 0.25 ) );
    BOOST_CHECK( !defaults.roundCorners );
    BOOST_CHECK( !defaults.useSourceLayers );
    BOOST_CHECK( defaults.useSourceWidths );
    BOOST_CHECK_EQUAL( defaults.layer, F_CrtYd );
    BOOST_CHECK_EQUAL( defaults.lineWidth, FIRST_COURTYARD_WIDTH );
    BOOST_REQUIRE( defaults.gridRounding.has_value() );
    BOOST_CHECK_EQUAL( *defaults.gridRounding, pcbIUScale.mmToIU( 0.01 ) );
    BOOST_CHECK( !defaults.deleteSourceItems );
}


BOOST_AUTO_TEST_CASE( TheBoardEditorDefaultsSuitASlotInTheEdge )
{
    std::unique_ptr<BOARD> board = LoadFirst();

    const OUTSET_ROUTINE::PARAMETERS defaults = OUTSET_SESSION_VALUES::Defaults( false, *board );

    BOOST_CHECK_EQUAL( defaults.outsetDistance, pcbIUScale.mmToIU( 1 ) );
    BOOST_CHECK( defaults.roundCorners );
    BOOST_CHECK( defaults.useSourceLayers );
    BOOST_CHECK( defaults.useSourceWidths );
    BOOST_CHECK_EQUAL( defaults.layer, Edge_Cuts );
    BOOST_CHECK_EQUAL( defaults.lineWidth, FIRST_EDGE_WIDTH );
    BOOST_CHECK( !defaults.gridRounding.has_value() );
    BOOST_CHECK( !defaults.deleteSourceItems );
}


// The fix of #833's second finding: a board whose line width differs from the first board's is offered its own
BOOST_AUTO_TEST_CASE( TheLineWidthIsEachBoardsOwn )
{
    std::unique_ptr<BOARD> first = LoadFirst();
    std::unique_ptr<BOARD> second = LoadSecond();

    OUTSET_SESSION_VALUES boardEditor;
    boardEditor.FollowBoard( first.get(), false );
    BOOST_CHECK_EQUAL( boardEditor.parameters.lineWidth, FIRST_EDGE_WIDTH );
    boardEditor.FollowBoard( second.get(), false );
    BOOST_CHECK_EQUAL( boardEditor.parameters.lineWidth, SECOND_EDGE_WIDTH );

    OUTSET_SESSION_VALUES footprintEditor;
    footprintEditor.FollowBoard( first.get(), true );
    BOOST_CHECK_EQUAL( footprintEditor.parameters.lineWidth, FIRST_COURTYARD_WIDTH );
    footprintEditor.FollowBoard( second.get(), true );
    BOOST_CHECK_EQUAL( footprintEditor.parameters.lineWidth, SECOND_COURTYARD_WIDTH );
}


BOOST_AUTO_TEST_CASE( TheFootprintEditorParametersFollowTheBoard )
{
    std::unique_ptr<BOARD> first = LoadFirst();
    std::unique_ptr<BOARD> second = LoadSecond();
    CheckFollowsBoards( true, *first, *second );
}


BOOST_AUTO_TEST_CASE( TheBoardEditorParametersFollowTheBoard )
{
    std::unique_ptr<BOARD> first = LoadFirst();
    std::unique_ptr<BOARD> second = LoadSecond();
    CheckFollowsBoards( false, *first, *second );
}


BOOST_AUTO_TEST_SUITE_END()
