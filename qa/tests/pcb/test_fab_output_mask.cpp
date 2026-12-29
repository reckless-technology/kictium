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


/// A via with a 0.3 mm drill and 0.8 mm copper, open on both sides
static PCB_VIA* addOpenVia( BOARD& aBoard, int aColumn, NETINFO_ITEM* aNet )
{
    PCB_VIA* via = new PCB_VIA( &aBoard );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( aColumn ), pcbIUScale.mmToIU( 40 ) ) );
    via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 0.8 ) );
    via->SetDrill( pcbIUScale.mmToIU( 0.3 ) );
    via->SetFrontTentingMode( TENTING_MODE::NOT_TENTED );
    via->SetBackTentingMode( TENTING_MODE::NOT_TENTED );
    via->SetNet( aNet );
    aBoard.Add( via );
    return via;
}


BOOST_AUTO_TEST_CASE( ViaMaskOpeningFollowsTheExpansionRuleInEveryOutput )
{
    BOARD board;
    board.GetDesignSettings().m_SolderMaskExpansion = pcbIUScale.mmToIU( 0.05 );
    board.GetDesignSettings().m_SolderMaskMinWidth = 0;

    NETINFO_ITEM* wide = new NETINFO_ITEM( &board, wxT( "WIDE" ), 1 );
    NETINFO_ITEM* plain = new NETINFO_ITEM( &board, wxT( "PLAIN" ), 2 );
    board.Add( wide );
    board.Add( plain );

    addOpenVia( board, 10, wide );
    addOpenVia( board, 20, plain );

    FAB_TEST::LoadRules( board, "(rule wide_vias (condition \"A.NetName == 'WIDE'\") "
                                "(constraint solder_mask_expansion (opt 0.2mm)))\n" );

    const FAB_TEST::GERBER_CONTENT mask = FAB_TEST::ReadGerber( FAB_TEST::PlotGerber( board, F_Mask ) );
    std::vector<double>            sizes = mask.m_flashSizes;
    std::sort( sizes.begin(), sizes.end() );

    BOOST_REQUIRE_EQUAL( sizes.size(), 2 );
    BOOST_CHECK_CLOSE( sizes[0], 0.9, 1e-6 );
    BOOST_CHECK_CLOSE( sizes[1], 1.2, 1e-6 );

    // IPC-2581 names the openings by shape, so two different openings need two circle sizes
    wxString path = wxFileName::CreateTempFileName( wxT( "kicad_fab_ipc2581" ) );

    std::map<std::string, UTF8> properties = { { "units", "mm" }, { "version", "C" }, { "sigfig", "3" } };
    PCB_IO_IPC2581              exporter;
    exporter.SaveBoard( path, board, &properties );

    const std::string xml = FAB_TEST::ReadAndRemove( path );
    BOOST_CHECK( xml.find( "diameter=\"0.90\"" ) != std::string::npos );
    BOOST_CHECK( xml.find( "diameter=\"1.20\"" ) != std::string::npos );
}


BOOST_AUTO_TEST_CASE( MinimumMaskWidthPlotOpensATrackOnce )
{
    BOARD board;
    board.GetDesignSettings().m_SolderMaskExpansion = pcbIUScale.mmToIU( 0.05 );
    board.GetDesignSettings().m_SolderMaskMinWidth = pcbIUScale.mmToIU( 0.1 );

    addExposedTrack( board, 10 );

    const FAB_TEST::GERBER_CONTENT mask = FAB_TEST::ReadGerber( FAB_TEST::PlotGerber( board, F_Mask ) );

    // 0.6 mm of copper and 0.05 mm each side, to within the arc approximation
    BOOST_CHECK_SMALL( mask.RegionHeight() - 0.7, 0.011 );
    BOOST_CHECK_SMALL( mask.RegionWidth() - 10.7, 0.011 );
}


BOOST_AUTO_TEST_CASE( RuleEditorWritesMaskAndPasteExpansionThatApplies )
{
    DRC_RE_SOLDERMASK_EXPANSION_CONSTRAINT_DATA mask( 1, -0.05, wxT( "shrink" ) );
    mask.SetConstraintCode( wxT( "solder_mask_expansion" ) );
    DRC_RE_SOLDERPASTE_EXPANSION_CONSTRAINT_DATA paste( 2, -0.1, wxT( "less_paste" ) );
    paste.SetConstraintCode( wxT( "solder_paste_abs_margin" ) );

    BOOST_CHECK( mask.Validate().isValid );
    BOOST_CHECK( paste.Validate().isValid );

    RULE_GENERATION_CONTEXT context;
    context.ruleName = wxT( "shrink" );
    context.constraintCode = mask.GetConstraintCode();
    const wxString maskRule = mask.GenerateRule( context );
    context.ruleName = wxT( "less_paste" );
    context.constraintCode = paste.GetConstraintCode();
    const wxString pasteRule = paste.GenerateRule( context );

    // Pads read the "opt" value of these two; a "min" is ignored and leaves no opening margin at all
    BOOST_CHECK_MESSAGE( maskRule.Contains( wxT( "(opt -0.05mm)" ) ), maskRule );
    BOOST_CHECK_MESSAGE( pasteRule.Contains( wxT( "(opt -0.1mm)" ) ), pasteRule );

    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    board.Add( footprint );
    PAD* pad = new PAD( footprint );
    pad->SetAttribute( PAD_ATTRIB::SMD );
    pad->SetLayerSet( LSET( { F_Cu, F_Mask, F_Paste } ) );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
    footprint->Add( pad );

    FAB_TEST::LoadRules( board, ( maskRule + pasteRule ).ToStdString() );

    BOOST_CHECK_EQUAL( pad->GetSolderMaskExpansion( F_Mask ), pcbIUScale.mmToIU( -0.05 ) );
    BOOST_CHECK_EQUAL( pad->GetSolderPasteMargin( F_Paste ).x, pcbIUScale.mmToIU( -0.1 ) );

    // The editor reads its own rule back with its sign, and leaves an older "min" rule as written
    DRC_RULE_LOADER loader;
    const auto      own = loader.LoadFromString( wxT( "(version 1)\n" ) + maskRule );
    BOOST_REQUIRE_EQUAL( own.size(), 1 );
    const auto data = std::dynamic_pointer_cast<DRC_RE_NUMERIC_INPUT_CONSTRAINT_DATA>( own[0].constraintData );
    BOOST_REQUIRE( data );
    BOOST_CHECK_CLOSE( data->GetNumericInputValue(), -0.05, 1e-6 );

    const auto old =
            loader.LoadFromString( wxT( "(version 1)\n(rule old (constraint solder_mask_expansion (min 0.1mm)))\n" ) );
    BOOST_REQUIRE_EQUAL( old.size(), 1 );
    BOOST_CHECK_EQUAL( old[0].panelType, CUSTOM_RULE );
}


BOOST_AUTO_TEST_CASE( RemovingAMaskLayerClosesItsOpeningsOnCopper )
{
    BOARD board;
    board.GetDesignSettings().m_SolderMaskMinWidth = 0;

    PCB_TRACK* track = addExposedTrack( board, 10 );

    PCB_SHAPE* line = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
    line->SetStart( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 20 ) ) );
    line->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 20 ), pcbIUScale.mmToIU( 20 ) ) );
    line->SetWidth( pcbIUScale.mmToIU( 0.4 ) );
    line->SetLayer( F_Cu );
    line->SetHasSolderMask( true );
    board.Add( line );

    board.RemoveAllItemsOnLayer( F_Mask );

    BOOST_CHECK( !track->HasSolderMask() );
    BOOST_CHECK( !line->HasSolderMask() );
    BOOST_CHECK( track->GetLayerSet() == LSET( { F_Cu } ) );
    BOOST_CHECK( line->GetLayerSet() == LSET( { F_Cu } ) );
}


BOOST_AUTO_TEST_SUITE_END()
