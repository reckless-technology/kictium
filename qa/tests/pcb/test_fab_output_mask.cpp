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
 * The solder mask openings that reach the fabrication files.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <drc/rule_editor/drc_re_numeric_constraint_types.h>
#include <drc/rule_editor/drc_re_rule_loader.h>
#include <drc/rule_editor/drc_rule_editor_enums.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <pcb/pcb_io/ipc2581/pcb_io_ipc2581.h>

#include "fab_output_test_utils.h"

BOOST_AUTO_TEST_SUITE( FabOutputMask )


static PCB_TRACK* addExposedTrack( BOARD& aBoard, int aRow )
{
    PCB_TRACK* track = new PCB_TRACK( &aBoard );
    track->SetStart( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( aRow ) ) );
    track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 20 ), pcbIUScale.mmToIU( aRow ) ) );
    track->SetWidth( pcbIUScale.mmToIU( 0.6 ) );
    track->SetLayer( F_Cu );
    track->SetHasSolderMask( true );
    aBoard.Add( track );
    return track;
}


BOOST_AUTO_TEST_CASE( RuleForPadsKeepsBoardExpansionOnTracksAndShapes )
{
    BOARD board;
    board.GetDesignSettings().m_SolderMaskExpansion = pcbIUScale.mmToIU( 0.05 );
    board.GetDesignSettings().m_SolderMaskMinWidth = 0;

    addExposedTrack( board, 10 );

    PCB_SHAPE* line = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
    line->SetStart( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 20 ) ) );
    line->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 20 ), pcbIUScale.mmToIU( 20 ) ) );
    line->SetWidth( pcbIUScale.mmToIU( 0.4 ) );
    line->SetLayer( F_Cu );
    line->SetHasSolderMask( true );
    board.Add( line );

    FAB_TEST::LoadRules( board, "(rule pads (condition \"A.Type == 'Pad'\") "
                                "(constraint solder_mask_expansion (opt 0.2mm)))\n" );

    const FAB_TEST::GERBER_CONTENT mask = FAB_TEST::ReadGerber( FAB_TEST::PlotGerber( board, F_Mask ) );

    std::vector<double> widths = mask.m_strokeWidths;
    std::sort( widths.begin(), widths.end() );

    BOOST_REQUIRE_EQUAL( widths.size(), 2 );
    BOOST_CHECK_CLOSE( widths[0], 0.5, 1e-6 );
    BOOST_CHECK_CLOSE( widths[1], 0.7, 1e-6 );
}


BOOST_AUTO_TEST_SUITE_END()
