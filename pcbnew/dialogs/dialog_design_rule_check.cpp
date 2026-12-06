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

#include "dialog_design_rule_check.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/treectrl.h>

#include <board.h>
#include <board_design_settings.h>
#include <eda_units.h>
#include <kiface_base.h>
#include <pcb_edit_frame.h>
#include <pcbnew_settings.h>
#include <tool/tool_manager.h>
#include <tools/drc_tool.h>
#include <widgets/wx_grid.h>


namespace
{

/// What a tree node stands for: the options page (page -1) or one of the Rules To Check pages
class PAGE_DATA : public wxTreeItemData
{
public:
    explicit PAGE_DATA( int aPage ) :
            m_page( aPage )
    {
    }

    int m_page;
};

const int OPTIONS_PAGE = -1;

} // namespace


wxString DIALOG_DESIGN_RULE_CHECK::TitleFor( EDA_UNITS aUnits )
{
    wxString unit;

    switch( aUnits )
    {
    case EDA_UNITS::MILS: unit = wxS( "mil" ); break;
    case EDA_UNITS::INCH: unit = wxS( "in" ); break;
    default: unit = wxS( "mm" ); break;
    }

    return _( "Design Rule Checker" ) + wxS( " [" ) + unit + wxS( "]" );
}


DIALOG_DESIGN_RULE_CHECK::DIALOG_DESIGN_RULE_CHECK( PCB_EDIT_FRAME* aParentFrame ) :
        DIALOG_SHIM( aParentFrame, wxID_ANY, TitleFor( aParentFrame->GetUserUnits() ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_DESIGN_RULE_CHECK" ) ),
        m_frame( aParentFrame ),
        m_page( DRC_CHECK_PAGE::ELECTRICAL ),
        m_hasEdits( false )
{
    const BOARD_DESIGN_SETTINGS& settings = m_frame->GetBoard()->GetDesignSettings();
    DRC_BATCH_OPTIONS            options = DRC_BATCH_OPTIONS::FromSettings( m_frame->GetPcbNewSettings() );

    m_rows = DRC_CHECK_SETTINGS::BuildRows( settings );

    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxSplitterWindow* splitter =
            new wxSplitterWindow( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3DSASH );
    splitter->SetMinimumPaneSize( 150 );

    // Left: Report Options, and Rules To Check with a page for each category
    m_tree = new wxTreeCtrl( splitter, wxID_ANY, wxDefaultPosition, wxSize( 190, 300 ),
                             wxTR_HAS_BUTTONS | wxTR_SINGLE | wxTR_HIDE_ROOT | wxTR_LINES_AT_ROOT );

    wxTreeItemId root = m_tree->AddRoot( wxEmptyString );
    wxTreeItemId optionsNode = m_tree->AppendItem( root, _( "Report Options" ), -1, -1, new PAGE_DATA( OPTIONS_PAGE ) );
    wxTreeItemId rulesNode =
            m_tree->AppendItem( root, _( "Rules To Check" ), -1, -1, new PAGE_DATA( OPTIONS_PAGE - 1 ) );

    for( DRC_CHECK_PAGE page : DRC_CHECK_SETTINGS::Pages() )
    {
        m_tree->AppendItem( rulesNode, DRC_CHECK_SETTINGS::PageName( page ), -1, -1,
                            new PAGE_DATA( static_cast<int>( page ) ) );
    }

    m_tree->Expand( rulesNode );

    // Right: the options, or the table of one page
    wxPanel* rightPanel = new wxPanel( splitter );
    m_rightSizer = new wxBoxSizer( wxVERTICAL );

    m_optionsPanel = new wxPanel( rightPanel );
    wxBoxSizer* optionsSizer = new wxBoxSizer( wxVERTICAL );

    m_createReportFile = new wxCheckBox( m_optionsPanel, wxID_ANY, _( "Create Report File" ) );
    m_createReportFile->SetToolTip( _( "Write the text report beside the project after the run" ) );
    m_createViolations = new wxCheckBox( m_optionsPanel, wxID_ANY, _( "Create Violations" ) );
    m_createViolations->SetToolTip( _( "Off: report only, leave no markers on the board" ) );

    m_violationLimit = new wxSpinCtrl( m_optionsPanel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 90, -1 ),
                                       wxSP_ARROW_KEYS, 1, 100000, options.m_violationLimit );
    wxBoxSizer* limitSizer = new wxBoxSizer( wxHORIZONTAL );
    limitSizer->Add( new wxStaticText( m_optionsPanel, wxID_ANY, _( "Stop when" ) ), 0,
                     wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    limitSizer->Add( m_violationLimit, 0, wxRIGHT, 6 );
    limitSizer->Add( new wxStaticText( m_optionsPanel, wxID_ANY, _( "violations of a kind are found" ) ), 0,
                     wxALIGN_CENTER_VERTICAL );

    m_minimumSpokes = new wxSpinCtrl( m_optionsPanel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 70, -1 ),
                                      wxSP_ARROW_KEYS, 0, 99, settings.m_MinResolvedSpokes );
    wxBoxSizer* spokeSizer = new wxBoxSizer( wxHORIZONTAL );
    spokeSizer->Add( new wxStaticText( m_optionsPanel, wxID_ANY, _( "Report Starved Thermals with less than" ) ), 0,
                     wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    spokeSizer->Add( m_minimumSpokes, 0, wxRIGHT, 6 );
    spokeSizer->Add( new wxStaticText( m_optionsPanel, wxID_ANY, _( "spokes" ) ), 0, wxALIGN_CENTER_VERTICAL );

    m_refillZones = new wxCheckBox( m_optionsPanel, wxID_ANY, _( "Refill all pours before checking" ) );
    m_reportAllTrackErrors = new wxCheckBox( m_optionsPanel, wxID_ANY, _( "Report all errors for each track" ) );
    m_testParity = new wxCheckBox( m_optionsPanel, wxID_ANY, _( "Test for parity between board and schematic" ) );

    m_createReportFile->SetValue( options.m_createReportFile );
    m_createViolations->SetValue( options.m_createViolations );
    m_refillZones->SetValue( options.m_refillZones );
    m_reportAllTrackErrors->SetValue( options.m_reportAllTrackErrors );
    m_testParity->SetValue( options.m_testParity );

    if( Kiface().IsSingle() )
        m_testParity->Hide();

    for( wxWindow* control :
         { static_cast<wxWindow*>( m_createReportFile ), static_cast<wxWindow*>( m_createViolations ) } )
        optionsSizer->Add( control, 0, wxALL, 6 );

    optionsSizer->Add( limitSizer, 0, wxALL, 6 );
    optionsSizer->Add( spokeSizer, 0, wxALL, 6 );

    for( wxWindow* control :
         { static_cast<wxWindow*>( m_refillZones ), static_cast<wxWindow*>( m_reportAllTrackErrors ),
           static_cast<wxWindow*>( m_testParity ) } )
        optionsSizer->Add( control, 0, wxALL, 6 );

    m_optionsPanel->SetSizer( optionsSizer );

    m_grid = new WX_GRID( rightPanel, wxID_ANY );
    m_grid->CreateGrid( 0, COLUMN_COUNT );
    m_grid->EnableEditing( true );
    m_grid->EnableDragGridSize( false );
    m_grid->DisableDragRowSize();
    m_grid->SetRowLabelSize( 0 );
    m_grid->SetSelectionMode( wxGrid::wxGridSelectRows );
    m_grid->SetColLabelValue( COLUMN_RULE, _( "Rule" ) );
    m_grid->SetColLabelValue( COLUMN_CATEGORY, _( "Category" ) );
    m_grid->SetColLabelValue( COLUMN_ONLINE, _( "Online" ) );
    m_grid->SetColLabelValue( COLUMN_BATCH, _( "Batch" ) );
    m_grid->SetColLabelValue( COLUMN_SEVERITY, _( "Severity" ) );
    m_grid->SetColSize( COLUMN_RULE, 280 );
    m_grid->SetColSize( COLUMN_CATEGORY, 140 );
    m_grid->SetColSize( COLUMN_ONLINE, 70 );
    m_grid->SetColSize( COLUMN_BATCH, 70 );
    m_grid->SetColSize( COLUMN_SEVERITY, 100 );
    m_grid->SetColLabelAlignment( wxALIGN_LEFT, wxALIGN_CENTER );
    m_grid->SetMinSize( wxSize( 640, 300 ) );
    m_grid->SetMaxSize( wxSize( -1, -1 ) );

    m_rightSizer->Add( m_optionsPanel, 1, wxEXPAND );
    m_rightSizer->Add( m_grid, 1, wxEXPAND );
    rightPanel->SetSizer( m_rightSizer );

    splitter->SplitVertically( m_tree, rightPanel, 200 );
    splitter->SetMinSize( wxSize( 860, 340 ) );
    mainSizer->Add( splitter, 1, wxEXPAND | wxALL, 8 );

    // Bottom: Run Design Rule Check... on the left, OK and Cancel on the right
    wxBoxSizer* bottom = new wxBoxSizer( wxHORIZONTAL );

    m_runButton = new wxButton( this, wxID_ANY, _( "Run Design Rule Check..." ) );
    m_runButton->SetToolTip( _( "Keep these settings, close this window and run the check" ) );
    bottom->Add( m_runButton, 0, wxALIGN_CENTER_VERTICAL );
    bottom->AddStretchSpacer( 1 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    bottom->Add( buttons, 0, wxALIGN_CENTER_VERTICAL );
    mainSizer->Add( bottom, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( mainSizer );
    SetupStandardButtons();
    finishDialogSettings();

    SetMinSize( wxSize( 900, 480 ) );
    SetSize( wxSize( 1000, 560 ) );
    Centre();

    m_tree->Bind( wxEVT_TREE_SEL_CHANGED, &DIALOG_DESIGN_RULE_CHECK::onTreeSelection, this );
    m_grid->Bind( wxEVT_GRID_CELL_LEFT_CLICK, &DIALOG_DESIGN_RULE_CHECK::onCellLeftClick, this );
    m_grid->Bind( wxEVT_GRID_CELL_CHANGED, &DIALOG_DESIGN_RULE_CHECK::onCellChanged, this );
    m_runButton->Bind( wxEVT_BUTTON, &DIALOG_DESIGN_RULE_CHECK::onRun, this );

    showOptions();
    m_tree->SelectItem( optionsNode );

    CallAfter(
            [this]()
            {
                m_tree->SetFocus();
            } );
}


DIALOG_DESIGN_RULE_CHECK::~DIALOG_DESIGN_RULE_CHECK() = default;


DRC_BATCH_OPTIONS DIALOG_DESIGN_RULE_CHECK::GetOptions() const
{
    DRC_BATCH_OPTIONS options;

    options.m_refillZones = m_refillZones->GetValue();
    options.m_testParity = m_testParity->GetValue();
    options.m_reportAllTrackErrors = m_reportAllTrackErrors->GetValue();
    options.m_createViolations = m_createViolations->GetValue();
    options.m_createReportFile = m_createReportFile->GetValue();
    options.m_violationLimit = m_violationLimit->GetValue();

    return options;
}


void DIALOG_DESIGN_RULE_CHECK::showOptions()
{
    m_grid->Hide();
    m_optionsPanel->Show();
    m_rightSizer->Layout();
}


void DIALOG_DESIGN_RULE_CHECK::showPage( DRC_CHECK_PAGE aPage )
{
    m_page = aPage;

    fillGrid();
    m_optionsPanel->Hide();
    m_grid->Show( true );
    m_rightSizer->Layout();
}


void DIALOG_DESIGN_RULE_CHECK::fillGrid()
{
    if( m_grid->GetNumberRows() > 0 )
        m_grid->DeleteRows( 0, m_grid->GetNumberRows() );

    m_gridRows.clear();

    for( size_t index = 0; index < m_rows.size(); ++index )
    {
        if( m_rows[index].m_page == m_page )
            m_gridRows.push_back( index );
    }

    m_grid->AppendRows( static_cast<int>( m_gridRows.size() ) );

    for( int gridRow = 0; gridRow < static_cast<int>( m_gridRows.size() ); ++gridRow )
        formatRow( gridRow );
}


void DIALOG_DESIGN_RULE_CHECK::formatRow( int aGridRow )
{
    const DRC_CHECK_ROW_STATE& row = m_rows[m_gridRows[aGridRow]];

    m_grid->SetCellValue( aGridRow, COLUMN_RULE, row.m_name );
    m_grid->SetCellValue( aGridRow, COLUMN_CATEGORY, DRC_CHECK_SETTINGS::PageName( row.m_page ) );
    m_grid->SetCellValue( aGridRow, COLUMN_BATCH, row.m_isBatch ? wxString( wxS( "1" ) ) : wxString() );
    m_grid->SetCellValue( aGridRow, COLUMN_SEVERITY,
                          row.m_severity == RPT_SEVERITY_WARNING ? _( "Warning" ) : _( "Error" ) );

    m_grid->SetCellRenderer( aGridRow, COLUMN_BATCH, new wxGridCellBoolRenderer );
    m_grid->SetCellAlignment( aGridRow, COLUMN_BATCH, wxALIGN_CENTER, wxALIGN_CENTER );

    if( row.m_canRunOnline )
    {
        m_grid->SetCellValue( aGridRow, COLUMN_ONLINE, row.m_isOnline ? wxString( wxS( "1" ) ) : wxString() );
        m_grid->SetCellRenderer( aGridRow, COLUMN_ONLINE, new wxGridCellBoolRenderer );
    }
    else
    {
        // Drawn unavailable: a dash where the box would be, not a color
        m_grid->SetCellValue( aGridRow, COLUMN_ONLINE, wxS( "-" ) );
        m_grid->SetCellTextColour( aGridRow, COLUMN_ONLINE, wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );
    }

    m_grid->SetCellAlignment( aGridRow, COLUMN_ONLINE, wxALIGN_CENTER, wxALIGN_CENTER );

    for( int column = 0; column < COLUMN_COUNT; ++column )
        m_grid->SetReadOnly( aGridRow, column, column != COLUMN_SEVERITY );

    wxArrayString choices;

    choices.Add( _( "Error" ) );
    choices.Add( _( "Warning" ) );
    m_grid->SetCellEditor( aGridRow, COLUMN_SEVERITY, new wxGridCellChoiceEditor( choices ) );
}


void DIALOG_DESIGN_RULE_CHECK::onTreeSelection( wxTreeEvent& aEvent )
{
    PAGE_DATA* data = dynamic_cast<PAGE_DATA*>( m_tree->GetItemData( aEvent.GetItem() ) );

    if( !data )
        return;

    if( data->m_page == OPTIONS_PAGE )
        showOptions();
    else
        showPage( data->m_page >= 0 ? static_cast<DRC_CHECK_PAGE>( data->m_page ) : DRC_CHECK_PAGE::ELECTRICAL );
}


void DIALOG_DESIGN_RULE_CHECK::onCellLeftClick( wxGridEvent& aEvent )
{
    int gridRow = aEvent.GetRow();
    int column = aEvent.GetCol();

    if( ( column != COLUMN_ONLINE && column != COLUMN_BATCH ) || gridRow < 0
        || gridRow >= static_cast<int>( m_gridRows.size() ) )
    {
        aEvent.Skip();
        return;
    }

    DRC_CHECK_ROW_STATE& row = m_rows[m_gridRows[gridRow]];

    m_grid->SelectRow( gridRow );

    if( column == COLUMN_ONLINE )
    {
        if( !row.m_canRunOnline )
            return;

        row.m_isOnline = !row.m_isOnline;
        m_grid->SetCellValue( gridRow, COLUMN_ONLINE, row.m_isOnline ? wxString( wxS( "1" ) ) : wxString() );
    }
    else
    {
        row.m_isBatch = !row.m_isBatch;
        m_grid->SetCellValue( gridRow, COLUMN_BATCH, row.m_isBatch ? wxString( wxS( "1" ) ) : wxString() );
    }

    m_hasEdits = true;
    m_grid->ForceRefresh();
}


void DIALOG_DESIGN_RULE_CHECK::onCellChanged( wxGridEvent& aEvent )
{
    int gridRow = aEvent.GetRow();

    if( aEvent.GetCol() != COLUMN_SEVERITY || gridRow < 0 || gridRow >= static_cast<int>( m_gridRows.size() ) )
    {
        aEvent.Skip();
        return;
    }

    DRC_CHECK_ROW_STATE& row = m_rows[m_gridRows[gridRow]];

    row.m_severity = m_grid->GetCellValue( gridRow, COLUMN_SEVERITY ) == _( "Warning" ) ? RPT_SEVERITY_WARNING
                                                                                        : RPT_SEVERITY_ERROR;
    m_hasEdits = true;
}


bool DIALOG_DESIGN_RULE_CHECK::TransferDataFromWindow()
{
    // A cell being edited is not in the rows yet
    if( m_grid->IsCellEditControlEnabled() )
        m_grid->CommitPendingChanges();

    BOARD_DESIGN_SETTINGS& settings = m_frame->GetBoard()->GetDesignSettings();

    DRC_CHECK_SETTINGS::Apply( m_rows, settings );

    if( settings.m_MinResolvedSpokes != m_minimumSpokes->GetValue() )
    {
        settings.m_MinResolvedSpokes = m_minimumSpokes->GetValue();
        m_hasEdits = true;
    }

    GetOptions().ToSettings( m_frame->GetPcbNewSettings() );

    // The severities and the on-line flags are in the project, which is saved with the board
    if( m_hasEdits )
    {
        m_frame->OnModify();

        // The on-line check's copy reads which kinds are on-line from its own settings
        if( DRC_TOOL* drcTool = m_frame->GetToolManager()->GetTool<DRC_TOOL>() )
            drcTool->NoteOnlineSettingsChanged( false );
    }

    return true;
}


void DIALOG_DESIGN_RULE_CHECK::onRun( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( TransferDataFromWindow() )
        EndQuasiModal( RUN_CHECK );
}
