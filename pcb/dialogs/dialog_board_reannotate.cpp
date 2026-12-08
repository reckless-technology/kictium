/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */


#include "dialog_board_reannotate.h"

#include <algorithm>
#include <optional>
#include <cmath>
#include <set>

#include <wx/button.h>
#include <widgets/processing_order_picture.h>
#include <wx/checkbox.h>
#include <wx/dcmemory.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/valtext.h>

#include <board_commit.h>
#include <confirm.h>
#include <eda_units.h>
#include <footprint.h>
#include <frame_type.h>
#include <kiway.h>
#include <mail_type.h>
#include <pcb_edit_frame.h>
#include <pcb_group.h>
#include <pcbnew_settings.h>
#include <project/project_file.h>
#include <ref_suffix_split.h>
#include <tool/tool_manager.h>
#include <tools/pcb_selection_tool.h>
#include <wx/datetime.h>
#include <wx/filename.h>


namespace
{
const int PICTURE_SIZE = PROCESSING_ORDER_PICTURE_SIZE;

/// The five processing orders as the dialog lists them
struct ORDER_ROW
{
    POSITIONAL_ORDER order;
    const wxChar*    label;
};

const ORDER_ROW ORDER_ROWS[] = {
    { POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING, wxT( "Ascending X Then Ascending Y" ) },
    { POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING, wxT( "Ascending X Then Descending Y" ) },
    { POSITIONAL_ORDER::Y_ASCENDING_THEN_X_ASCENDING, wxT( "Ascending Y Then Ascending X" ) },
    { POSITIONAL_ORDER::Y_DESCENDING_THEN_X_ASCENDING, wxT( "Descending Y Then Ascending X" ) },
    { POSITIONAL_ORDER::NAME_FROM_POSITION, wxT( "Name From Position" ) }
};


/// The picture of a direction order. Columns: X ascending is left to right, and Y ascending is up the board, so an
/// arrow up the board is one that starts low on the picture. Rows: the first row is the lowest when Y ascends.
wxBitmap orderPicture( wxWindow* aWindow, POSITIONAL_ORDER aOrder )
{
    bool isColumns = aOrder == POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING
                     || aOrder == POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING;
    bool isArrowTowardsHigh = aOrder == POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING; // columns: downwards
    bool isFirstLineLow = aOrder == POSITIONAL_ORDER::Y_ASCENDING_THEN_X_ASCENDING;      // rows: from the bottom up

    return isColumns ? MakeProcessingOrderPicture( aWindow, true, true, isArrowTowardsHigh )
                     : MakeProcessingOrderPicture( aWindow, false, !isFirstLineLow, true );
}


/// The picture of Name from Position: a grid of 100 mil steps with the axes, a part on it and its name. Drawn here
/// because it has no counterpart among the direction pictures, in the color the text has so that it suits any theme.
wxBitmap drawNameFromPositionPicture( wxWindow* aWindow )
{
    wxBitmap   bitmap( PICTURE_SIZE, PICTURE_SIZE );
    wxMemoryDC dc( bitmap );
    wxColour   ink = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOWTEXT );
    wxColour   paper = aWindow->GetBackgroundColour();

    dc.SetBackground( wxBrush( paper ) );
    dc.Clear();

    // The grid, light, and the axes from the lower left corner, heavy
    dc.SetPen( wxPen( wxColour( ( ink.Red() + paper.Red() * 3 ) / 4, ( ink.Green() + paper.Green() * 3 ) / 4,
                                ( ink.Blue() + paper.Blue() * 3 ) / 4 ) ) );

    for( int line = 8; line < PICTURE_SIZE - 4; line += 8 )
    {
        dc.DrawLine( line, 4, line, PICTURE_SIZE - 8 );
        dc.DrawLine( 8, PICTURE_SIZE - line, PICTURE_SIZE - 4, PICTURE_SIZE - line );
    }

    dc.SetPen( wxPen( ink, 2 ) );
    dc.DrawLine( 8, PICTURE_SIZE - 8, 8, 4 );
    dc.DrawLine( 8, PICTURE_SIZE - 8, PICTURE_SIZE - 4, PICTURE_SIZE - 8 );
    dc.DrawLine( 8, 4, 5, 8 );
    dc.DrawLine( 8, 4, 11, 8 );
    dc.DrawLine( PICTURE_SIZE - 4, PICTURE_SIZE - 8, PICTURE_SIZE - 8, PICTURE_SIZE - 11 );
    dc.DrawLine( PICTURE_SIZE - 4, PICTURE_SIZE - 8, PICTURE_SIZE - 8, PICTURE_SIZE - 5 );

    // A part three steps over and two up
    dc.SetBrush( wxBrush( ink ) );
    dc.DrawRectangle( 8 + 3 * 8 - 3, PICTURE_SIZE - 8 - 2 * 8 - 3, 7, 7 );

    dc.SelectObject( wxNullBitmap );
    return bitmap;
}


/// The footprints that are selected, those inside selected groups included
std::set<const FOOTPRINT*> selectedFootprints( PCB_EDIT_FRAME* aFrame )
{
    std::set<const FOOTPRINT*> footprints;
    PCB_SELECTION_TOOL*        selectionTool = aFrame->GetToolManager()->GetTool<PCB_SELECTION_TOOL>();

    if( !selectionTool )
        return footprints;

    for( EDA_ITEM* item : selectionTool->GetSelection() )
    {
        if( item->Type() == PCB_FOOTPRINT_T )
        {
            footprints.insert( static_cast<FOOTPRINT*>( item ) );
        }
        else if( item->Type() == PCB_GROUP_T )
        {
            static_cast<PCB_GROUP*>( item )->RunOnChildren(
                    [&]( BOARD_ITEM* aChild )
                    {
                        if( aChild->Type() == PCB_FOOTPRINT_T )
                            footprints.insert( static_cast<FOOTPRINT*>( aChild ) );
                    },
                    RECURSE_MODE::RECURSE );
        }
    }

    return footprints;
}
} // namespace


DIALOG_BOARD_REANNOTATE::DIALOG_BOARD_REANNOTATE( PCB_EDIT_FRAME* aParentFrame ) :
        DIALOG_SHIM( aParentFrame, wxID_ANY,
                     wxString::Format( _( "Positional Re-Annotate (%s)" ),
                                       EDA_UNIT_UTILS::GetLabel( aParentFrame->GetUserUnits() ) ),
                     wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER,
                     wxT( "DIALOG_BOARD_REANNOTATE" ) ),
        m_frame( aParentFrame )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    // The processing order, one picture each
    wxStaticBoxSizer* orderSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Processing Order of Locations" ) );
    wxStaticBox*      orderBox = orderSizer->GetStaticBox();
    wxFlexGridSizer*  orderGrid = new wxFlexGridSizer( 0, 2, 4, 12 );

    orderGrid->AddGrowableCol( 0 );

    for( int row = 0; row < ORDER_COUNT; ++row )
    {
        wxString label = wxGetTranslation( ORDER_ROWS[row].label );

        m_orderButtons[row] = new wxRadioButton( orderBox, wxID_ANY, label, wxDefaultPosition, wxDefaultSize,
                                                 row == 0 ? wxRB_GROUP : 0 );

        wxStaticBitmap* picture = new wxStaticBitmap( orderBox, wxID_ANY, wxNullBitmap );

        if( ORDER_ROWS[row].order == POSITIONAL_ORDER::NAME_FROM_POSITION )
            picture->SetBitmap( drawNameFromPositionPicture( orderBox ) );
        else
            picture->SetBitmap( orderPicture( orderBox, ORDER_ROWS[row].order ) );

        orderGrid->Add( m_orderButtons[row], 1, wxALIGN_CENTER_VERTICAL );
        orderGrid->Add( picture, 0, wxALIGN_CENTER_VERTICAL );
    }

    m_orderButtons[4]->SetToolTip( _( "Name each footprint for its place: the prefix, then X and Y in 100 mil "
                                      "steps from the lower left corner of the board outline, as R003_012." ) );
    orderSizer->Add( orderGrid, 1, wxEXPAND | wxALL, 5 );
    mainSizer->Add( orderSizer, 0, wxEXPAND | wxALL, 8 );

    // The scope
    wxStaticBoxSizer* scopeSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Scope" ) );
    wxStaticBox*      scopeBox = scopeSizer->GetStaticBox();
    const wxString    scopeLabels[SCOPE_COUNT] = { _( "Top Side Then Bottom Side" ), _( "Top Side Only" ),
                                                   _( "Bottom Side Only" ), _( "Selected Components Only" ) };

    for( int scope = 0; scope < SCOPE_COUNT; ++scope )
    {
        m_scopeButtons[scope] = new wxRadioButton( scopeBox, wxID_ANY, scopeLabels[scope], wxDefaultPosition,
                                                   wxDefaultSize, scope == 0 ? wxRB_GROUP : 0 );
        scopeSizer->Add( m_scopeButtons[scope], 0, wxALL, 4 );
    }

    m_scopeButtons[2]->SetToolTip( _( "The bottom side is numbered as seen from below, with X mirrored." ) );
    mainSizer->Add( scopeSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    // The options
    wxStaticBoxSizer* optionsSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Options" ) );
    wxStaticBox*      optionsBox = optionsSizer->GetStaticBox();

    m_protectLocked = new wxCheckBox( optionsBox, wxID_ANY, _( "Protect Locked Designators" ) );
    m_protectLocked->SetToolTip( _( "A locked footprint keeps its designator, and no other footprint takes it." ) );
    optionsSizer->Add( m_protectLocked, 0, wxALL, 4 );

    wxFlexGridSizer* valueGrid = new wxFlexGridSizer( 0, 3, 4, 6 );

    m_thresholdLabel = new wxStaticText( optionsBox, wxID_ANY, _( "Comparison threshold:" ) );
    m_thresholdCtrl = new wxTextCtrl( optionsBox, wxID_ANY );
    m_thresholdCtrl->SetToolTip( _( "Footprints whose positions differ by no more than this along the first axis "
                                    "are in the same row or column." ) );
    m_thresholdUnits = new wxStaticText( optionsBox, wxID_ANY, wxEmptyString );
    valueGrid->Add( m_thresholdLabel, 0, wxALIGN_CENTER_VERTICAL );
    valueGrid->Add( m_thresholdCtrl, 1, wxEXPAND );
    valueGrid->Add( m_thresholdUnits, 0, wxALIGN_CENTER_VERTICAL );

    m_startLabel = new wxStaticText( optionsBox, wxID_ANY, _( "Start index per prefix:" ) );
    m_startCtrl = new wxTextCtrl( optionsBox, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0,
                                  wxTextValidator( wxFILTER_DIGITS ) );
    valueGrid->Add( m_startLabel, 0, wxALIGN_CENTER_VERTICAL );
    valueGrid->Add( m_startCtrl, 1, wxEXPAND );
    valueGrid->AddSpacer( 0 );
    valueGrid->AddGrowableCol( 1 );

    optionsSizer->Add( valueGrid, 0, wxEXPAND | wxALL, 4 );
    mainSizer->Add( optionsSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    m_threshold = std::make_unique<UNIT_BINDER>( m_frame, m_thresholdLabel, m_thresholdCtrl, m_thresholdUnits );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    mainSizer->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( mainSizer );
    SetupStandardButtons( { { wxID_OK, _( "Re-Annotate" ) }, { wxID_CANCEL, _( "Cancel" ) } } );
    finishDialogSettings();
}


DIALOG_BOARD_REANNOTATE::~DIALOG_BOARD_REANNOTATE() = default;


bool DIALOG_BOARD_REANNOTATE::TransferDataToWindow()
{
    const PCBNEW_SETTINGS::DIALOG_POSITIONAL_REANNOTATE& remembered =
            m_frame->GetPcbNewSettings()->m_PositionalReannotate;

    m_orderButtons[std::clamp( remembered.order, 0, ORDER_COUNT - 1 )]->SetValue( true );
    m_scopeButtons[std::clamp( remembered.scope, 0, SCOPE_COUNT - 1 )]->SetValue( true );

    // Selected parts are what a person who selected some most likely means
    if( !selectedFootprints( m_frame ).empty() )
        m_scopeButtons[static_cast<int>( POSITIONAL_SCOPE::SELECTED_ONLY )]->SetValue( true );

    m_protectLocked->SetValue( remembered.is_protecting_locked );
    m_threshold->SetValue( remembered.comparison_threshold );
    m_startCtrl->ChangeValue( wxString::Format( wxT( "%d" ), remembered.start_index ) );
    return true;
}


POSITIONAL_REANNOTATE_OPTIONS DIALOG_BOARD_REANNOTATE::readOptions() const
{
    POSITIONAL_REANNOTATE_OPTIONS options;

    for( int row = 0; row < ORDER_COUNT; ++row )
    {
        if( m_orderButtons[row]->GetValue() )
            options.order = ORDER_ROWS[row].order;
    }

    for( int scope = 0; scope < SCOPE_COUNT; ++scope )
    {
        if( m_scopeButtons[scope]->GetValue() )
            options.scope = static_cast<POSITIONAL_SCOPE>( scope );
    }

    long startIndex = 1;

    m_startCtrl->GetValue().ToLong( &startIndex );

    options.isProtectingLocked = m_protectLocked->GetValue();
    options.comparisonThreshold = std::max( 0, m_threshold->GetIntValue() );
    options.startIndex = static_cast<int>( std::max( 0L, startIndex ) );
    options.nameStep = m_frame->GetBoard() ? pcbIUScale.MilsToIU( 100 ) : 0;
    return options;
}


bool DIALOG_BOARD_REANNOTATE::TransferDataFromWindow()
{
    POSITIONAL_REANNOTATE_OPTIONS options = readOptions();

    // Remember the choices whether or not the run changes anything
    PCBNEW_SETTINGS::DIALOG_POSITIONAL_REANNOTATE& remembered = m_frame->GetPcbNewSettings()->m_PositionalReannotate;

    remembered.order = static_cast<int>( options.order );
    remembered.scope = static_cast<int>( options.scope );
    remembered.is_protecting_locked = options.isProtectingLocked;
    remembered.comparison_threshold = options.comparisonThreshold;
    remembered.start_index = options.startIndex;

    return reannotate( options );
}


bool DIALOG_BOARD_REANNOTATE::reannotate( const POSITIONAL_REANNOTATE_OPTIONS& aOptions )
{
    BOARD* board = m_frame->GetBoard();

    POSITIONAL_REANNOTATE_OPTIONS options = aOptions;

    options.lowerLeft = PositionalReannotateLowerLeft( *board );

    // Copies on reused sheets keep their sheet suffix and share a number. A standalone board has no schematic to
    // name the suffixes, so suffixed designators stay as they are.
    std::optional<SHEET_REF_SUFFIXES> suffixes;

    if( m_frame->Kiway().Player( FRAME_SCH, false ) )
    {
        std::string payload;
        m_frame->Kiway().ExpressMail( FRAME_SCH, MAIL_SCH_GET_REF_SUFFIXES, payload, this );
        suffixes = ParseRefSuffixes( payload );
    }

    // Mirrors SCHEMATIC_SETTINGS::m_AnnotateReusedSheetSuffixes, which pcbnew cannot reach
    const bool isSuffixMode =
            m_frame->Prj().GetProjectFile().Get<bool>( "schematic.annotation.reused_sheet_suffixes" ).value_or( false );
    std::map<KIID, FOOTPRINT_REF_SPLIT> splits =
            SplitRefSuffixes( board->Footprints(), suffixes ? &*suffixes : nullptr, isSuffixMode );

    std::vector<POSITIONAL_PART>   parts = CollectPositionalParts( *board, selectedFootprints( m_frame ), splits );
    std::vector<POSITIONAL_CHANGE> changes = ComputePositionalReannotation( parts, options );

    int unknownSuffixes = (int) std::count_if( parts.begin(), parts.end(),
                                               []( const POSITIONAL_PART& aPart )
                                               {
                                                   return aPart.hasUnknownSuffix;
                                               } );

    wxString unknownNote;

    if( unknownSuffixes > 0 )
    {
        unknownNote = wxT( "\n\n" )
                      + wxString::Format( _( "%d footprints keep their designators because their sheet suffixes "
                                             "could not be determined. Open the schematic editor and update the PCB "
                                             "from it if needed before renumbering them." ),
                                          unknownSuffixes );
    }

    if( changes.empty() )
    {
        DisplayInfoMessage( m_frame, _( "No designators needed to change." ) + unknownNote );
        return true;
    }

    // One commit, so one undo reverts the whole run
    BOARD_COMMIT commit( m_frame );

    ApplyPositionalReannotation( *board, changes, commit );
    commit.Push( _( "Positional Re-Annotate" ) );

    m_frame->GetCanvas()->Refresh();

    // The record goes beside the board, or in the project when the board has no file yet
    wxFileName boardFile( board->GetFileName() );
    wxString   directory = boardFile.GetPath();
    wxString   boardName = boardFile.GetName();

    if( directory.IsEmpty() )
    {
        directory = m_frame->Prj().GetProjectPath();
        boardName = m_frame->Prj().GetProjectName();
    }

    wxString record = WritePositionalReannotateRecord( directory, boardName, wxDateTime::Now(), changes );
    wxString message = wxString::Format( _( "%zu designators changed." ), changes.size() );

    if( record.IsEmpty() )
        message += wxT( "\n\n" ) + _( "The record of the changes could not be written." );
    else
        message += wxT( "\n\n" )
                   + wxString::Format( _( "The old and new designators are recorded in %s." ),
                                       wxFileName( record ).GetFullName() );

    // Back annotation keeps KiCad's existing route for now: the schematic takes the new designators from
    // Update Schematic from PCB
    message += wxT( "\n\n" ) + _( "Send the new designators to the schematic with \"Update Schematic from PCB\"." );

    DisplayInfoMessage( m_frame, message + unknownNote );
    return true;
}
