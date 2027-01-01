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

// The silkscreen clearance test leaves out silkscreen which lies wholly off the board, and checks every part of any
// other (#1192): it used to leave out each part of what it met which lay off the board, so an overlap there went
// unreported.

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <footprint.h>
#include <pcb_shape.h>
#include <widgets/report_severity.h>

namespace
{
struct SILK_OFF_BOARD
{
    SILK_OFF_BOARD()
    {
        addRectangle( Edge_Cuts, 0, 0, 20, 20 );

        footprint = new FOOTPRINT( &board );
        footprint->SetReference( wxS( "J1" ) );
        footprint->Reference().SetVisible( false );
        footprint->Value().SetVisible( false );
        board.Add( footprint );
    }

    ~SILK_OFF_BOARD() { board.GetDesignSettings().m_DRCEngine.reset(); }

    /// A shape of the board's own, or of a footprint when it is silkscreen: two graphics of one owner are not compared
    PCB_SHAPE* addShape( SHAPE_T aShape, PCB_LAYER_ID aLayer, double aX1, double aY1, double aX2, double aY2 )
    {
        BOARD_ITEM_CONTAINER* owner = aLayer == F_SilkS ? static_cast<BOARD_ITEM_CONTAINER*>( footprint ) : &board;
        PCB_SHAPE*            shape = new PCB_SHAPE( owner, aShape );
        shape->SetLayer( aLayer );
        shape->SetStart( VECTOR2I( pcbIUScale.mmToIU( aX1 ), pcbIUScale.mmToIU( aY1 ) ) );
        shape->SetEnd( VECTOR2I( pcbIUScale.mmToIU( aX2 ), pcbIUScale.mmToIU( aY2 ) ) );
        shape->SetWidth( pcbIUScale.mmToIU( 0.1 ) );
        owner->Add( shape );
        return shape;
    }

    PCB_SHAPE* addRectangle( PCB_LAYER_ID aLayer, double aX1, double aY1, double aX2, double aY2 )
    {
        return addShape( SHAPE_T::RECTANGLE, aLayer, aX1, aY1, aX2, aY2 );
    }

    /// The number of reports that silkscreen is clipped by a mask opening or overlaps other silkscreen
    int silkViolations()
    {
        BOARD_DESIGN_SETTINGS& settings = board.GetDesignSettings();

        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( &board, &settings );
        settings.m_DRCEngine->InitEngine( wxFileName() );

        for( int code = 0; code < DRCE_LAST; ++code )
            settings.m_DRCSeverities[code] = RPT_SEVERITY_IGNORE;

        settings.m_DRCSeverities[DRCE_SILK_CLEARANCE] = RPT_SEVERITY_ERROR;
        settings.m_DRCSeverities[DRCE_SILK_MASK_CLEARANCE] = RPT_SEVERITY_ERROR;

        int count = 0;

        settings.m_DRCEngine->SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I&, int,
                     const std::function<void( PCB_MARKER* )>& )
                {
                    if( aItem->GetErrorCode() == DRCE_SILK_CLEARANCE
                        || aItem->GetErrorCode() == DRCE_SILK_MASK_CLEARANCE )
                    {
                        ++count;
                    }
                } );

        board.BuildConnectivity();
        settings.m_DRCEngine->RunTests( EDA_UNITS::MM, true, false );
        settings.m_DRCEngine->ClearViolationHandler();

        return count;
    }

    BOARD      board;
    FOOTPRINT* footprint = nullptr;
};
} // namespace


BOOST_AUTO_TEST_SUITE( DRCSilkOffBoard )


BOOST_FIXTURE_TEST_CASE( APartOffTheBoardOfAnItemOnItIsChecked, SILK_OFF_BOARD )
{
    // A mask opening drawn as an outline across the board's right edge, and a silk line which crosses only the side of
    // it that lies off the board
    addRectangle( F_Mask, 15, 5, 25, 10 );
    addShape( SHAPE_T::SEGMENT, F_SilkS, 17, 7, 27, 7 );

    BOOST_CHECK_EQUAL( silkViolations(), 1 );
}


BOOST_FIXTURE_TEST_CASE( AnItemWhollyOffTheBoardIsLeftOut, SILK_OFF_BOARD )
{
    // Silk parked beside the board, over a mask opening parked there too
    addRectangle( F_Mask, 30, 5, 35, 10 );
    addShape( SHAPE_T::SEGMENT, F_SilkS, 28, 7, 40, 7 );

    BOOST_CHECK_EQUAL( silkViolations(), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
