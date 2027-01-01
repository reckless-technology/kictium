/*
 * This file is part of Kictium, a fork of KiCad.
 *
 * Copyright (C) 2027 Jonny Reckless <jonny@recklesstechnology.com>
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

// A pad has one solder mask margin and one paste margin for both its sides, as the board file has (#1169)

#include <boost/test/unit_test.hpp>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <api/board/board_types.pb.h>
#include <board.h>
#include <board_commit.h>
#include <footprint.h>
#include <google/protobuf/any.pb.h>
#include <pad.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_plot_params.h>
#include <pcbplot.h>
#include <plotters/plotter.h>
#include <tool/tool_manager.h>
#include <update_from_libraries_apply.h>

#include <wx/ffile.h>
#include <wx/tokenzr.h>


namespace
{

struct MARGINS
{
    int    m_mask;
    int    m_paste;
    double m_ratio;
};

const MARGINS FRONT_MARGINS = { pcbIUScale.mmToIU( 0.05 ), pcbIUScale.mmToIU( -0.02 ), -0.01 };
const MARGINS BACK_MARGINS = { pcbIUScale.mmToIU( 0.3 ), pcbIUScale.mmToIU( -0.1 ), -0.2 };


PAD* addPad( FOOTPRINT& aFootprint, PAD_ATTRIB aAttribute, const LSET& aLayers )
{
    PAD* pad = new PAD( &aFootprint );

    pad->SetNumber( wxS( "1" ) );
    pad->SetAttribute( aAttribute );
    pad->SetLayerSet( aLayers );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 2 ), pcbIUScale.mmToIU( 2 ) ) );

    if( aAttribute == PAD_ATTRIB::PTH )
        pad->SetDrillSize( VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );

    aFootprint.Add( pad );
    return pad;
}


/// Give the pad through the API margins of its own for each side, or none for the front
void setThroughApi( PAD& aPad, const std::optional<MARGINS>& aFront, const std::optional<MARGINS>& aBack )
{
    google::protobuf::Any    any;
    kiapi::board::types::Pad message;

    aPad.Serialize( any );
    BOOST_REQUIRE( any.UnpackTo( &message ) );

    auto set = []( kiapi::board::types::PadStackOuterLayer& aSide, const std::optional<MARGINS>& aMargins )
    {
        aSide.clear_solder_mask_settings();
        aSide.clear_solder_paste_settings();

        if( !aMargins )
            return;

        aSide.mutable_solder_mask_settings()->mutable_solder_mask_margin()->set_value_nm( aMargins->m_mask );
        aSide.mutable_solder_paste_settings()->mutable_solder_paste_margin()->set_value_nm( aMargins->m_paste );
        aSide.mutable_solder_paste_settings()->mutable_solder_paste_margin_ratio()->set_value( aMargins->m_ratio );
    };

    set( *message.mutable_pad_stack()->mutable_front_outer_layers(), aFront );
    set( *message.mutable_pad_stack()->mutable_back_outer_layers(), aBack );

    BOOST_REQUIRE( any.PackFrom( message ) );
    BOOST_REQUIRE( aPad.Deserialize( any ) );
}


void checkBothSides( const PAD& aPad, const MARGINS& aMargins )
{
    const PADSTACK& stack = aPad.Padstack();

    for( const PADSTACK::MASK_LAYER_PROPS* side : { &stack.FrontOuterLayers(), &stack.BackOuterLayers() } )
    {
        BOOST_TEST_CONTEXT( ( side == &stack.FrontOuterLayers() ? "front" : "back" ) )
        {
            BOOST_CHECK_EQUAL( side->solder_mask_margin.value_or( 0 ), aMargins.m_mask );
            BOOST_CHECK_EQUAL( side->solder_paste_margin.value_or( 0 ), aMargins.m_paste );
            BOOST_CHECK_CLOSE( side->solder_paste_margin_ratio.value_or( 0 ), aMargins.m_ratio, 1e-6 );
        }
    }
}


/// The back mask Gerber without the lines which say when, by what and from which file it was written
wxString backMaskGerber( BOARD& aBoard, const wxString& aPath )
{
    PCB_PLOT_PARAMS params;
    params.SetFormat( PLOT_FORMAT::GERBER );

    std::unique_ptr<PLOTTER> plotter(
            StartPlotBoard( &aBoard, &params, B_Mask, wxS( "B.Mask" ), aPath, wxEmptyString, wxEmptyString ) );

    BOOST_REQUIRE( plotter );
    PlotBoardLayers( &aBoard, plotter.get(), { B_Mask }, params );
    plotter->EndPlot();

    wxString text;
    wxFFile  file( aPath, wxS( "rb" ) );

    BOOST_REQUIRE( file.ReadAll( &text ) );

    wxString kept;

    for( const wxString& line : wxSplit( text, '\n', '\0' ) )
    {
        if( !line.Contains( wxS( "CreationDate" ) ) && !line.Contains( wxS( "Created by" ) )
            && !line.Contains( wxS( "GenerationSoftware" ) ) && !line.Contains( wxS( "ProjectId" ) ) )
        {
            kept << line << '\n';
        }
    }

    return kept;
}

} // namespace


BOOST_AUTO_TEST_SUITE( PadOneMarginForBothSides )


BOOST_AUTO_TEST_CASE( ApiTakesTheMarginsOfTheSideTheCopperIsOn )
{
    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    board.Add( footprint );

    PAD* front = addPad( *footprint, PAD_ATTRIB::SMD, PAD::SMDMask() );
    PAD* back = addPad( *footprint, PAD_ATTRIB::SMD, PAD::SMDMask().FlipStandardLayers() );
    PAD* through = addPad( *footprint, PAD_ATTRIB::PTH, PAD::PTHMask() );

    setThroughApi( *front, FRONT_MARGINS, BACK_MARGINS );
    setThroughApi( *back, FRONT_MARGINS, BACK_MARGINS );
    setThroughApi( *through, FRONT_MARGINS, BACK_MARGINS );

    checkBothSides( *front, FRONT_MARGINS );
    checkBothSides( *back, BACK_MARGINS );
    checkBothSides( *through, FRONT_MARGINS );

    // What one side alone gives is taken, whichever it is
    setThroughApi( *through, std::nullopt, BACK_MARGINS );
    checkBothSides( *through, BACK_MARGINS );
}


BOOST_AUTO_TEST_CASE( BackMaskIsTheSameAfterASave )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_pad_margins" ) );
    const auto               pathOf = [&]( const char* aName )
    {
        return wxString::FromUTF8( ( dir.Path() / aName ).string() );
    };

    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    board.Add( footprint );

    PAD* pad = addPad( *footprint, PAD_ATTRIB::SMD, PAD::SMDMask().FlipStandardLayers() );
    setThroughApi( *pad, FRONT_MARGINS, BACK_MARGINS );

    const wxString before = backMaskGerber( board, pathOf( "before.gbr" ) );

    PCB_IO_KICAD_SEXPR io;
    io.SaveBoard( pathOf( "margins.kicad_pcb" ), board );

    const std::unique_ptr<BOARD> loaded( io.LoadBoard( pathOf( "margins.kicad_pcb" ) ) );
    BOOST_REQUIRE( loaded && loaded->Footprints().size() == 1 );

    BOOST_CHECK_EQUAL( backMaskGerber( *loaded, pathOf( "after.gbr" ) ), before );
    checkBothSides( *loaded->Footprints().front()->Pads().front(), BACK_MARGINS );
}


// Update Footprint keeping the overrides, and Update From PCB Libraries keeping the board's expansions
BOOST_AUTO_TEST_CASE( BothUpdatesCarryTheMarginsOver )
{
    for( bool isFromLibraries : { false, true } )
    {
        BOOST_TEST_CONTEXT( ( isFromLibraries ? "Update From PCB Libraries" : "Update Footprint" ) )
        {
            BOARD        board;
            TOOL_MANAGER manager;
            manager.SetEnvironment( &board, nullptr, nullptr, nullptr, nullptr );
            KI_TEST::DUMMY_TOOL* tool = new KI_TEST::DUMMY_TOOL();
            manager.RegisterTool( tool );

            auto makeFootprint = [&]()
            {
                FOOTPRINT* footprint = new FOOTPRINT( &board );
                footprint->SetFPID( LIB_ID( wxS( "parts" ), wxS( "part" ) ) );
                addPad( *footprint, PAD_ATTRIB::SMD, PAD::SMDMask().FlipStandardLayers() );
                return footprint;
            };

            FOOTPRINT* existing = makeFootprint();
            board.Add( existing );
            board.BuildConnectivity();
            setThroughApi( *existing->Pads().front(), FRONT_MARGINS, BACK_MARGINS );

            FOOTPRINT*   fresh = makeFootprint();
            BOARD_COMMIT commit( tool );

            if( isFromLibraries )
            {
                FOOTPRINT_UPDATE_OPTIONS options;
                options.m_isSolderMaskExpansionUpdated = false;
                options.m_isPasteMaskExpansionUpdated = false;
                UpdateFootprintFromLibrary( board, existing, fresh, commit, FLIP_DIRECTION::TOP_BOTTOM, options );
            }
            else
            {
                board.ExchangeFootprint( existing, fresh, commit, FLIP_DIRECTION::TOP_BOTTOM, true, true, true, true,
                                         true, true, true, false, true, false );
            }

            commit.Push( wxS( "Update" ) );

            BOOST_REQUIRE_EQUAL( fresh->Pads().size(), 1u );
            checkBothSides( *fresh->Pads().front(), BACK_MARGINS );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
