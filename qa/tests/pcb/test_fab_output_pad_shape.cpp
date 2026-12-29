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
 * You should have received a copy of the GNU General Public License along with this program.
 * If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * Pad shapes as the fabrication files give them.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <convert_basic_shapes_to_polygon.h>
#include <exporters/export_d356.h>
#include <footprint.h>
#include <geometry/shape_poly_set.h>
#include <pad.h>

#include "fab_output_test_utils.h"

BOOST_AUTO_TEST_SUITE( FabOutputPadShape )


/// A 1 mm square front pad whose top left chamfer runs the whole side, which leaves a triangle
static PAD* addTrianglePad( BOARD& aBoard )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    aBoard.Add( footprint );

    PAD* pad = new PAD( footprint );
    pad->SetAttribute( PAD_ATTRIB::SMD );
    pad->SetLayerSet( PAD::SMDMask() );
    pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CHAMFERED_RECT );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
    pad->SetRoundRectRadiusRatio( PADSTACK::ALL_LAYERS, 0.0 );
    pad->SetChamferRectRatio( PADSTACK::ALL_LAYERS, 1.0 );
    pad->SetChamferPositions( PADSTACK::ALL_LAYERS, RECT_CHAMFER_TOP_LEFT );
    pad->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 10 ) ) );
    footprint->Add( pad );
    return pad;
}


BOOST_AUTO_TEST_CASE( OvalPadWithEqualSidesIsRoundInTheNetlist )
{
    BOARD board;
    PAD*  pad = addTrianglePad( board );
    pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::OVAL );
    pad->SetNumber( wxT( "1" ) );

    const wxString path = wxFileName::CreateTempFileName( wxT( "kicad_fab_d356" ) );
    IPC356D_WRITER writer( &board );
    BOOST_REQUIRE( writer.Write( path ) );
    const std::string netlist = FAB_TEST::ReadAndRemove( path );

    // IPC-D-356A gives a round land a Y size of zero; 1 mm is 394 ten-thousandths of an inch
    BOOST_CHECK_MESSAGE( netlist.find( "X0394Y0000" ) != std::string::npos, netlist );
}


BOOST_AUTO_TEST_CASE( TrianglePadIsFlashedInTheGerber )
{
    BOARD board;
    addTrianglePad( board );

    const std::string gerber = FAB_TEST::PlotGerber( board, F_Cu, true );

    // The three corners about the pad's center, then the rotation
    BOOST_CHECK_MESSAGE( gerber.find( "%AMOutline3P*" ) != std::string::npos, gerber );
    BOOST_CHECK_MESSAGE( gerber.find( "Outline3P,-0.500000X-0.500000X0.500000X0.500000X0.500000X-0.500000X0.000000" )
                                 != std::string::npos,
                         gerber );
    BOOST_CHECK( gerber.find( "X10000000Y-10000000D03*" ) != std::string::npos );

    // A chamfered pad that is no triangle does not bring the triangle's macro with it
    BOARD chamfered;
    addTrianglePad( chamfered )->SetChamferRectRatio( PADSTACK::ALL_LAYERS, 0.25 );
    BOOST_CHECK( FAB_TEST::PlotGerber( chamfered, F_Cu, true ).find( "Outline3P" ) == std::string::npos );
}


BOOST_AUTO_TEST_CASE( ClearanceReachesEveryTipOfAFullyChamferedPad )
{
    BOARD board;
    PAD*  pad = addTrianglePad( board );

    SHAPE_POLY_SET outline;
    pad->TransformShapeToPolygon( outline, F_Cu, pcbIUScale.mmToIU( 0.2 ), pcbIUScale.mmToIU( 0.001 ), ERROR_OUTSIDE );

    // 0.15 mm beyond each tip is within 0.2 mm of the copper
    const VECTOR2I center = pad->GetPosition();
    const int      half = pcbIUScale.mmToIU( 0.5 );
    const int      step = pcbIUScale.mmToIU( 0.15 );

    BOOST_CHECK( outline.Collide( center + VECTOR2I( half + step, -half ) ) );
    BOOST_CHECK( outline.Collide( center + VECTOR2I( half, -half - step ) ) );
    BOOST_CHECK( outline.Collide( center + VECTOR2I( -half - step, half ) ) );
    BOOST_CHECK( outline.Collide( center + VECTOR2I( -half, half + step ) ) );
}


BOOST_AUTO_TEST_SUITE_END()
