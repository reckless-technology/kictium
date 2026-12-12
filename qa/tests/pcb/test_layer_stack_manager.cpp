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
 * @file
 * The Layer Stack Manager's model: the totals, the symmetry, the edits it makes to a staged stackup, the colors of its
 * rows, the via types it lists, and an edit written through the shared commit path into the board and the saved file.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <filesystem>

#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/stackup_model.h>
#include <board_stackup_manager/stackup_predefined_prms.h>
#include <board_stackup_manager/stackup_validation.h>
#include <board_stackup_manager/via_types.h>
#include <pcb_track.h>
#include <pcb_utils/board_file_utils.h>
#include <settings/settings_manager.h>


namespace
{

/// A four-layer board with the default stackup (silk, paste and mask on both sides)
std::unique_ptr<BOARD> fourLayerBoard()
{
    auto board = std::make_unique<BOARD>();

    board->SetCopperLayerCount( 4 );
    return board;
}


const STACKUP_ROW* findRow( const std::vector<STACKUP_ROW>& aRows, const wxString& aName )
{
    for( const STACKUP_ROW& row : aRows )
    {
        if( row.m_name == aName )
            return &row;
    }

    return nullptr;
}

} // namespace


BOOST_AUTO_TEST_SUITE( LayerStackManager )


BOOST_AUTO_TEST_CASE( RowsAndTotals )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );

    std::vector<STACKUP_ROW> rows = model.Rows();

    // Silk, paste and mask each side, four copper layers and three dielectrics
    BOOST_REQUIRE_EQUAL( rows.size(), 13u );
    BOOST_CHECK( rows.front().m_kind == STACKUP_ROW_KIND::SILK );
    BOOST_CHECK( rows[3].m_kind == STACKUP_ROW_KIND::COPPER );
    BOOST_CHECK( rows[4].m_kind == STACKUP_ROW_KIND::DIELECTRIC );
    BOOST_CHECK( rows.back().m_kind == STACKUP_ROW_KIND::SILK );

    for( size_t index = 0; index < rows.size(); ++index )
        BOOST_CHECK_EQUAL( rows[index].m_number, static_cast<int>( index ) + 1 );

    STACKUP_TOTALS totals = model.Totals();

    BOOST_CHECK_EQUAL( totals.m_rows, 13 );
    BOOST_CHECK_EQUAL( totals.m_copperLayers, 4 );

    // The total is what the board's thickness is computed from, and the default stackup is built to the board's 1.6 mm
    BOOST_CHECK_EQUAL( totals.m_thickness, model.Stackup().BuildBoardThicknessFromStackup() );
    BOOST_CHECK_SMALL( std::abs( totals.m_thickness - pcbIUScale.mmToIU( 1.6 ) ), 4 );

    // Copper weight follows its thickness: 35 micrometers is a little over one ounce
    BOOST_CHECK_CLOSE( rows[3].m_weight, 1.0086, 0.1 );
    BOOST_CHECK_EQUAL( CopperThicknessFromWeight( 1.0 ), pcbIUScale.mmToIU( 0.0347 ) );
}


BOOST_AUTO_TEST_CASE( Symmetry )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );

    // The default four-layer stack mirrors about its middle
    BOOST_CHECK( model.Symmetry().m_symmetric );

    // Make the first dielectric thicker: the pair of the first and the last dielectric is the first that differs
    std::vector<STACKUP_ROW> rows = model.Rows();
    BOARD_STACKUP_ITEM*      first = rows[4].m_item;

    BOOST_REQUIRE( first->GetType() == BS_ITEM_TYPE_DIELECTRIC );
    first->SetThickness( first->GetThickness() + 1000 );

    STACKUP_SYMMETRY symmetry = model.Symmetry();

    BOOST_CHECK( !symmetry.m_symmetric );
    BOOST_CHECK_EQUAL( symmetry.m_firstRow, 5 );
    BOOST_CHECK_EQUAL( symmetry.m_secondRow, 9 );
    BOOST_CHECK( symmetry.m_difference == wxS( "thickness" ) );

    // A material that differs is found before the thickness is looked at
    first->SetThickness( rows[8].m_item->GetThickness() );
    first->SetMaterial( wxS( "Rogers 4350B" ) );

    symmetry = model.Symmetry();
    BOOST_CHECK( !symmetry.m_symmetric );
    BOOST_CHECK( symmetry.m_difference == wxS( "material" ) );

    // Silkscreen and paste on one side only do not make a stack asymmetric
    first->SetMaterial( rows[8].m_item->GetMaterial() );
    BOOST_CHECK( model.Symmetry().m_symmetric );

    for( BOARD_STACKUP_ITEM* item : model.Stackup().GetList() )
    {
        if( item->GetBrdLayerId() == B_SilkS || item->GetBrdLayerId() == B_Paste )
            item->SetEnabled( false );
    }

    BOOST_CHECK( model.Symmetry().m_symmetric );
    BOOST_CHECK_EQUAL( model.Totals().m_rows, 11 );
}


BOOST_AUTO_TEST_CASE( DielectricEdits )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );
    const BOARD_STACKUP    original = model.Stackup();
    const int              thickness = model.Totals().m_thickness;

    // Rows that are not a dielectric cannot take a dielectric after them, and cannot lose one
    BOOST_CHECK( !model.AddDielectricAfter( 4 ) );
    BOOST_CHECK( !model.CanRemoveDielectric( 4 ) );
    BOOST_CHECK( !model.CanRemoveDielectric( 5 ) );

    // A sublayer is added with the values of the one it follows
    const int firstDielectric = model.Rows()[4].m_thickness;

    BOOST_REQUIRE( model.AddDielectricAfter( 5 ) );
    BOOST_CHECK_EQUAL( model.Rows().size(), 14u );
    BOOST_CHECK_EQUAL( model.Rows()[5].m_thickness, firstDielectric );
    BOOST_CHECK_EQUAL( model.Totals().m_thickness, thickness + firstDielectric );
    BOOST_CHECK( model.Rows()[4].m_name.EndsWith( wxS( "(1/2)" ) ) );
    BOOST_CHECK( model.Rows()[5].m_name.EndsWith( wxS( "(2/2)" ) ) );
    BOOST_CHECK( model.Rows()[5].m_type.IsEmpty() );

    // The added sublayer can go again, and the dielectric is as it was
    BOOST_CHECK( model.CanRemoveDielectric( 6 ) );
    BOOST_REQUIRE( model.RemoveDielectric( 6 ) );
    BOOST_CHECK( model.Stackup() == original );
}


BOOST_AUTO_TEST_CASE( CopperPairs )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );
    const BOARD_STACKUP    original = model.Stackup();

    BOOST_CHECK_EQUAL( model.CopperLayerCount(), 4 );
    BOOST_REQUIRE( model.AddCopperPair() );
    BOOST_CHECK_EQUAL( model.CopperLayerCount(), 6 );

    STACKUP_TOTALS totals = model.Totals();

    BOOST_CHECK_EQUAL( totals.m_copperLayers, 6 );
    BOOST_CHECK_EQUAL( totals.m_rows, 13 + 4 );

    // The new inner layers are In3 and In4, above the bottom copper, and a dielectric lies between every pair of
    // copper layers with the ids counted from the top
    std::vector<STACKUP_ROW> rows = model.Rows();

    BOOST_CHECK( findRow( rows, wxS( "In3.Cu" ) ) );
    BOOST_CHECK( findRow( rows, wxS( "In4.Cu" ) ) );

    int dielectrics = 0;

    for( const BOARD_STACKUP_ITEM* item : model.Stackup().GetList() )
    {
        if( item->GetType() == BS_ITEM_TYPE_DIELECTRIC )
            BOOST_CHECK_EQUAL( item->GetDielectricLayerId(), ++dielectrics );
    }

    BOOST_CHECK_EQUAL( dielectrics, 5 );

    // Core and prepreg alternate down the stack
    int ordinal = 0;

    for( const BOARD_STACKUP_ITEM* item : model.Stackup().GetList() )
    {
        if( item->GetType() == BS_ITEM_TYPE_DIELECTRIC )
            BOOST_CHECK( item->GetTypeName() == ( ( ordinal++ & 1 ) == 0 ? KEY_CORE : KEY_PREPREG ) );
    }

    BOOST_CHECK( model.Symmetry().m_symmetric );

    // Taking the pair away restores the stack exactly
    BOOST_CHECK( model.LayersOfLastCopperPair() == ( std::vector<PCB_LAYER_ID>{ In3_Cu, In4_Cu } ) );
    BOOST_REQUIRE( model.RemoveCopperPair() );
    BOOST_CHECK_EQUAL( model.CopperLayerCount(), 4 );
    BOOST_CHECK( model.Stackup() == original );

    // The count has its limits: two layers cannot lose a pair, thirty-two cannot gain one
    STACKUP_MODEL twoLayers( BOARD_STACKUP(), 2 );

    BOOST_CHECK( !twoLayers.CanRemoveCopperPair() );
    BOOST_CHECK( !STACKUP_MODEL( BOARD_STACKUP(), 32 ).CanAddCopperPair() );
}


BOOST_AUTO_TEST_CASE( Validation )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );
    wxString               message;

    BOOST_CHECK( model.Validate( &message ) );
    BOOST_CHECK( message.IsEmpty() );

    BOARD_STACKUP_ITEM* dielectric = model.Rows()[4].m_item;

    dielectric->SetEpsilonR( -1.0 );
    dielectric->SetLossTangent( -0.1 );
    dielectric->SetThickness( -5 );

    BOOST_CHECK( !model.Validate( &message ) );
    BOOST_CHECK( message.Contains( wxS( "Epsilon R" ) ) );
    BOOST_CHECK( message.Contains( wxS( "Loss tg" ) ) );
    BOOST_CHECK( message.Contains( wxS( "thickness" ) ) );
}


BOOST_AUTO_TEST_CASE( MaterialLists )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );

    BOARD_STACKUP_ITEM* dielectric = model.Rows()[4].m_item;

    dielectric->SetMaterial( wxS( "Home Brew" ) );
    dielectric->SetEpsilonR( 3.3 );
    dielectric->SetLossTangent( 0.004 );

    DIELECTRIC_SUBSTRATE_LIST dielectrics = model.MaterialList( BS_ITEM_TYPE_DIELECTRIC );

    // A material in use that the list lacks is added, as Board Setup does
    BOOST_CHECK_GE( dielectrics.FindSubstrate( wxS( "Home Brew" ), 3.3, 0.004 ), 0 );
    BOOST_CHECK_GE( dielectrics.FindSubstrate( wxS( "FR4" ), 4.5, 0.02 ), 0 );

    // Choosing one fills the name, Epsilon R and the loss tangent, and the standard color that goes with the material
    DIELECTRIC_SUBSTRATE substrate;

    substrate.m_Name = wxS( "PTFE" );
    substrate.m_EpsilonR = 2.1;
    substrate.m_LossTangent = 0.0002;
    STACKUP_MODEL::ApplySubstrate( *dielectric, 0, substrate );

    BOOST_CHECK( dielectric->GetMaterial() == wxS( "PTFE" ) );
    BOOST_CHECK_EQUAL( dielectric->GetEpsilonR(), 2.1 );
    BOOST_CHECK_EQUAL( dielectric->GetLossTangent(), 0.0002 );
    BOOST_CHECK( dielectric->GetColor() == wxS( "PTFE natural" ) );

    // A color the person chose stays
    dielectric->SetColor( wxS( "#336699" ) );
    STACKUP_MODEL::ApplySubstrate( *dielectric, 0, substrate );
    BOOST_CHECK( dielectric->GetColor() == wxS( "#336699" ) );
}


BOOST_AUTO_TEST_CASE( RowColorsDifferInLuminance )
{
    const STACKUP_ROW_KIND kinds[] = { STACKUP_ROW_KIND::COPPER, STACKUP_ROW_KIND::DIELECTRIC, STACKUP_ROW_KIND::MASK,
                                       STACKUP_ROW_KIND::SILK, STACKUP_ROW_KIND::PASTE };

    for( STACKUP_ROW_KIND first : kinds )
    {
        const STACKUP_ROW_COLORS colors = StackupRowColors( first );
        const double             background = RelativeLuminance( colors.m_background );
        const double             text = RelativeLuminance( colors.m_text );

        // The text reads on its row at 4.5:1 or better
        const double lighter = std::max( background, text );
        const double darker = std::min( background, text );

        BOOST_CHECK_GE( ( lighter + 0.05 ) / ( darker + 0.05 ), 4.5 );

        for( STACKUP_ROW_KIND second : kinds )
        {
            if( first == second )
                continue;

            // Each kind differs from every other by luminance, not by hue alone
            BOOST_CHECK_GE( std::abs( background - RelativeLuminance( StackupRowColors( second ).m_background ) ),
                            0.1 );
        }
    }
}


BOOST_AUTO_TEST_CASE( ViaTypes )
{
    // A two-layer board has only the through via, and no microvia
    std::vector<VIA_TYPE_ROW> two = BuildViaTypes( CopperStackOf( 2 ) );

    BOOST_REQUIRE_EQUAL( two.size(), 1u );
    BOOST_CHECK( two[0].m_name == wxS( "Thru 1:2" ) );
    BOOST_CHECK( !two[0].m_microvia );
    BOOST_CHECK( two[0].m_mirrorName.IsEmpty() );

    // Four layers: the through via, four blind vias and one buried
    std::vector<VIA_TYPE_ROW> four = BuildViaTypes( CopperStackOf( 4 ) );

    BOOST_REQUIRE_EQUAL( four.size(), 6u );
    BOOST_CHECK( four[0].m_type == VIATYPE::THROUGH );
    BOOST_CHECK( four[0].m_firstLayer == F_Cu && four[0].m_lastLayer == B_Cu );

    int blind = 0;
    int buried = 0;
    int micro = 0;

    for( const VIA_TYPE_ROW& row : four )
    {
        blind += row.m_type == VIATYPE::BLIND;
        buried += row.m_type == VIATYPE::BURIED;
        micro += row.m_microvia;
    }

    BOOST_CHECK_EQUAL( blind, 4 );
    BOOST_CHECK_EQUAL( buried, 1 );
    BOOST_CHECK_EQUAL( micro, 2 ); // 1:2 and 3:4

    for( const VIA_TYPE_ROW& row : four )
    {
        if( row.m_name == wxS( "Blind 1:3" ) )
        {
            BOOST_CHECK( row.m_mirrorName == wxS( "Blind 2:4" ) );
            BOOST_CHECK( row.m_lastLayer == In2_Cu );
        }
        else if( row.m_name == wxS( "Buried 2:3" ) )
        {
            BOOST_CHECK( row.m_mirrorName.IsEmpty() );
            BOOST_CHECK( row.m_firstLayer == In1_Cu && row.m_lastLayer == In2_Cu );
        }
    }

    // Thirty-two layers: every pair of layers, 32 over 2
    BOOST_CHECK_EQUAL( BuildViaTypes( CopperStackOf( 32 ) ).size(), 496u );

    // The vias on a board are counted by their span
    BOARD board;

    board.SetCopperLayerCount( 4 );

    for( auto [first, last] : { std::pair( F_Cu, B_Cu ), std::pair( F_Cu, B_Cu ), std::pair( F_Cu, In1_Cu ) } )
    {
        PCB_VIA* via = new PCB_VIA( &board );

        via->SetViaType( last == B_Cu ? VIATYPE::THROUGH : VIATYPE::BLIND );
        via->SetLayerPair( first, last );
        board.Add( via );
    }

    BOOST_CHECK_EQUAL( CountViasOnSpan( board, F_Cu, B_Cu ), 2 );
    BOOST_CHECK_EQUAL( CountViasOnSpan( board, F_Cu, In1_Cu ), 1 );
    BOOST_CHECK_EQUAL( CountViasOnSpan( board, In1_Cu, In2_Cu ), 0 );
}


BOOST_AUTO_TEST_CASE( EditRoundTripsIntoTheBoardAndTheSavedFile )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );

    BOOST_CHECK( !board->GetDesignSettings().m_HasStackup );

    // Edit through the model: a dielectric's material, thickness, Dk and Df, a second sublayer, and a copper weight
    std::vector<STACKUP_ROW> rows = model.Rows();
    BOARD_STACKUP_ITEM*      core = rows[4].m_item;

    core->SetMaterial( wxS( "Rogers 4350B" ) );
    core->SetThickness( pcbIUScale.mmToIU( 0.2 ) );
    core->SetEpsilonR( 3.66 );
    core->SetLossTangent( 0.0037 );
    BOOST_REQUIRE( model.AddDielectricAfter( 5 ) );
    rows = model.Rows();
    rows[5].m_item->SetThickness( pcbIUScale.mmToIU( 0.1 ), rows[5].m_sublayer );
    rows[3].m_item->SetThickness( CopperThicknessFromWeight( 2.0 ) );

    const int expectedThickness = model.Totals().m_thickness;

    // The same commit Board Setup's page makes
    BOOST_CHECK( CommitStackupToBoard( board.get(), model.Stackup() ) );
    BOOST_CHECK( !CommitStackupToBoard( board.get(), model.Stackup() ) ); // nothing changed the second time

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();

    BOOST_CHECK( settings.m_HasStackup );
    BOOST_CHECK_EQUAL( settings.GetBoardThickness(), expectedThickness );
    BOOST_CHECK( settings.GetStackupDescriptor() == model.Stackup() );

    // Save the board, and read it back
    const std::filesystem::path path =
            std::filesystem::temp_directory_path() / "layer_stack_manager_roundtrip.kicad_pcb";

    KI_TEST::DumpBoardToFile( *board, path.string() );

    std::unique_ptr<BOARD> loaded = KI_TEST::ReadBoardFromFile( path );

    BOOST_REQUIRE( loaded );
    BOOST_CHECK( loaded->GetDesignSettings().m_HasStackup );
    BOOST_CHECK_EQUAL( loaded->GetDesignSettings().GetBoardThickness(), expectedThickness );

    STACKUP_MODEL            reloaded( *loaded );
    std::vector<STACKUP_ROW> loadedRows = reloaded.Rows();

    BOOST_REQUIRE_EQUAL( loadedRows.size(), model.Rows().size() );
    BOOST_CHECK( loadedRows[4].m_material == wxS( "Rogers 4350B" ) );
    BOOST_CHECK_EQUAL( loadedRows[4].m_thickness, pcbIUScale.mmToIU( 0.2 ) );
    BOOST_CHECK_EQUAL( loadedRows[4].m_epsilonR, 3.66 );
    BOOST_CHECK_EQUAL( loadedRows[4].m_lossTangent, 0.0037 );
    BOOST_CHECK_EQUAL( loadedRows[5].m_thickness, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK_CLOSE( loadedRows[3].m_weight, 2.0, 0.5 );
    BOOST_CHECK_EQUAL( reloaded.Totals().m_thickness, expectedThickness );

    std::filesystem::remove( path );
}


BOOST_AUTO_TEST_CASE( CopperPairRoundTripsIntoTheBoardAndTheSavedFile )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board = fourLayerBoard();
    STACKUP_MODEL          model( *board );

    BOOST_REQUIRE( model.AddCopperPair() );

    // The commit order of the dialog: the layer count first, then the stackup
    BOOST_CHECK( SetBoardCopperLayerCount( board.get(), model.CopperLayerCount() ) );
    BOOST_CHECK( !SetBoardCopperLayerCount( board.get(), model.CopperLayerCount() ) );
    BOOST_CHECK( CommitStackupToBoard( board.get(), model.Stackup() ) );

    BOOST_CHECK_EQUAL( board->GetCopperLayerCount(), 6 );
    BOOST_CHECK( board->GetEnabledLayers().Contains( In4_Cu ) );

    const std::filesystem::path path = std::filesystem::temp_directory_path() / "layer_stack_manager_pair.kicad_pcb";

    KI_TEST::DumpBoardToFile( *board, path.string() );

    std::unique_ptr<BOARD> loaded = KI_TEST::ReadBoardFromFile( path );

    BOOST_REQUIRE( loaded );
    BOOST_CHECK_EQUAL( loaded->GetCopperLayerCount(), 6 );

    STACKUP_MODEL reloaded( *loaded );

    BOOST_CHECK_EQUAL( reloaded.Totals().m_copperLayers, 6 );
    BOOST_CHECK( findRow( reloaded.Rows(), wxS( "In4.Cu" ) ) );
    BOOST_CHECK( reloaded.Symmetry().m_symmetric );

    // Taking the pair away again goes the same way: the board is a four-layer board again
    STACKUP_MODEL fewer( *loaded );

    BOOST_REQUIRE( fewer.RemoveCopperPair() );
    BOOST_CHECK( SetBoardCopperLayerCount( loaded.get(), fewer.CopperLayerCount() ) );
    BOOST_CHECK( CommitStackupToBoard( loaded.get(), fewer.Stackup() ) );
    BOOST_CHECK_EQUAL( loaded->GetCopperLayerCount(), 4 );
    BOOST_CHECK( !loaded->GetEnabledLayers().Contains( In3_Cu ) );

    std::filesystem::remove( path );
}


BOOST_AUTO_TEST_CASE( StagedStackupStaleness )
{
    std::unique_ptr<BOARD> board = fourLayerBoard();

    // Staged from stack A, the board still A: nothing to report, edited or not
    STACKUP_MODEL staged( *board );

    BOOST_CHECK( staged == STACKUP_MODEL( *board ) );
    BOOST_CHECK( StackupStaleness( staged, STACKUP_MODEL( *board ), false ) == STACKUP_STALENESS::CURRENT );
    BOOST_CHECK( StackupStaleness( staged, STACKUP_MODEL( *board ), true ) == STACKUP_STALENESS::CURRENT );

    // The board changes to B (a copper pair more): a clean tab reloads, an edited one reports the conflict
    STACKUP_MODEL changed( *board );

    BOOST_REQUIRE( changed.AddCopperPair() );
    BOOST_REQUIRE( SetBoardCopperLayerCount( board.get(), changed.CopperLayerCount() ) );
    BOOST_REQUIRE( CommitStackupToBoard( board.get(), changed.Stackup() ) );

    BOOST_CHECK( staged != STACKUP_MODEL( *board ) );
    BOOST_CHECK( StackupStaleness( staged, STACKUP_MODEL( *board ), false ) == STACKUP_STALENESS::RELOAD );
    BOOST_CHECK( StackupStaleness( staged, STACKUP_MODEL( *board ), true ) == STACKUP_STALENESS::CONFLICT );

    // A change that keeps the layer count and moves only a thickness is a change as well
    STACKUP_MODEL thicker( *board );

    for( BOARD_STACKUP_ITEM* item : thicker.Stackup().GetList() )
    {
        if( item->GetType() == BS_ITEM_TYPE_DIELECTRIC )
        {
            item->SetThickness( item->GetThickness() + 1000 );
            break;
        }
    }

    BOOST_CHECK( StackupStaleness( STACKUP_MODEL( *board ), thicker, false ) == STACKUP_STALENESS::RELOAD );

    // Once the board is staged again, the two are equal
    BOOST_CHECK( StackupStaleness( STACKUP_MODEL( *board ), STACKUP_MODEL( *board ), true )
                 == STACKUP_STALENESS::CURRENT );
}


BOOST_AUTO_TEST_CASE( OneRuleAndOneTextForEveryStackupValue )
{
    // Board Setup's page, the Stackup tab and its Modify Layer dialog all take these (#247)
    for( STACKUP_VALUE kind : { STACKUP_VALUE::EPSILON_R, STACKUP_VALUE::LOSS_TANGENT,
                                STACKUP_VALUE::SPECIFIED_FREQUENCY, STACKUP_VALUE::THICKNESS } )
    {
        BOOST_CHECK( IsValidStackupValue( kind, 0.0 ) ); // 0 stands for "not used"
        BOOST_CHECK( IsValidStackupValue( kind, 4.5 ) );
        BOOST_CHECK( !IsValidStackupValue( kind, -0.001 ) );
        BOOST_CHECK( !StackupValueError( kind ).IsEmpty() );
    }

    // The texts Board Setup has always shown, which the model's Validate() now shows too
    BOOST_CHECK_EQUAL( StackupValueError( STACKUP_VALUE::THICKNESS ),
                       wxString( wxS( "A layer thickness is < 0. Fix it" ) ) );
    BOOST_CHECK( StackupValueError( STACKUP_VALUE::EPSILON_R ).StartsWith( wxS( "Incorrect value for Epsilon R" ) ) );
    BOOST_CHECK( StackupValueError( STACKUP_VALUE::LOSS_TANGENT ).StartsWith( wxS( "Incorrect value for Loss tg" ) ) );

    // A number in the C form is read whatever the locale; text is not a number
    double value = 0.0;
    BOOST_CHECK( ParseStackupNumber( wxS( "4.5" ), &value ) );
    BOOST_CHECK_CLOSE( value, 4.5, 1e-9 );
    BOOST_CHECK( !ParseStackupNumber( wxS( "four" ), &value ) );
    BOOST_CHECK( !ParseStackupNumber( wxEmptyString, &value ) );
}


BOOST_AUTO_TEST_SUITE_END()
