/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include "dialog_board_report.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/intl.h>
#include <wx/sizer.h>

#include <board.h>
#include <pcb_edit_frame.h>
#include <tool/tool_manager.h>
#include <tools/pcb_selection_tool.h>

#include "dialog_rule_text.h"


DIALOG_BOARD_REPORT::DIALOG_BOARD_REPORT( PCB_EDIT_FRAME* aFrame ) :
        DIALOG_SHIM( aFrame, wxID_ANY, _( "Board Report" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_frame( aFrame )
{
    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    wxArrayString names;

    for( BOARD_REPORT_ITEM item : AllBoardReportItems() )
        names.Add( BoardReportItemName( item ) );

    m_checklist = new wxCheckListBox( this, wxID_ANY, wxDefaultPosition, wxSize( 360, 290 ), names );
    top->Add( m_checklist, 1, wxEXPAND | wxALL, 10 );

    wxBoxSizer* allRow = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   allOn = new wxButton( this, wxID_ANY, _( "All On" ) );
    wxButton*   allOff = new wxButton( this, wxID_ANY, _( "All Off" ) );

    allRow->Add( allOn, 0, wxRIGHT, 6 );
    allRow->Add( allOff, 0 );
    top->Add( allRow, 0, wxLEFT | wxRIGHT, 10 );

    m_isSelectedOnly = new wxCheckBox( this, wxID_ANY, _( "Selected objects only" ) );
    top->Add( m_isSelectedOnly, 0, wxALL, 10 );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );

    m_report = new wxButton( this, wxID_ANY, _( "Report" ) );
    m_report->Enable( false );
    wxButton* close = new wxButton( this, wxID_CANCEL, _( "Close" ) );

    buttons->AddStretchSpacer( 1 );
    buttons->Add( m_report, 0, wxRIGHT, 6 );
    buttons->Add( close, 0 );
    top->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    // Every item is off each time the dialog opens, whatever it was left at
    OptOut( m_checklist );
    OptOut( m_isSelectedOnly );

    SetSizer( top );
    SetupStandardButtons();
    finishDialogSettings();
    Centre();

    allOn->Bind( wxEVT_BUTTON,
                 [this]( wxCommandEvent& )
                 {
                     setAll( true );
                 } );
    allOff->Bind( wxEVT_BUTTON,
                  [this]( wxCommandEvent& )
                  {
                      setAll( false );
                  } );
    m_checklist->Bind( wxEVT_CHECKLISTBOX,
                       [this]( wxCommandEvent& )
                       {
                           updateReportButton();
                       } );
    m_report->Bind( wxEVT_BUTTON,
                    [this]( wxCommandEvent& )
                    {
                        onReport();
                    } );
}


BOARD_REPORT_OPTIONS DIALOG_BOARD_REPORT::GetOptions() const
{
    BOARD_REPORT_OPTIONS options;
    const auto&          items = AllBoardReportItems();

    for( unsigned row = 0; row < items.size(); ++row )
    {
        if( m_checklist->IsChecked( row ) )
            options.items.insert( items[row] );
    }

    options.units = m_frame->GetUserUnits();
    options.isSelectedOnly = m_isSelectedOnly->IsChecked();

    if( options.isSelectedOnly )
    {
        for( EDA_ITEM* item : m_frame->GetToolManager()->GetTool<PCB_SELECTION_TOOL>()->GetSelection() )
        {
            if( BOARD_ITEM* boardItem = dynamic_cast<BOARD_ITEM*>( item ) )
                options.selection.insert( boardItem );
        }
    }

    return options;
}


void DIALOG_BOARD_REPORT::setAll( bool aIsChecked )
{
    for( unsigned row = 0; row < m_checklist->GetCount(); ++row )
        m_checklist->Check( row, aIsChecked );

    updateReportButton();
}


void DIALOG_BOARD_REPORT::updateReportButton()
{
    bool isAnyChecked = false;

    for( unsigned row = 0; row < m_checklist->GetCount(); ++row )
        isAnyChecked |= m_checklist->IsChecked( row );

    m_report->Enable( isAnyChecked );
}


void DIALOG_BOARD_REPORT::onReport()
{
    DIALOG_RULE_REPORT report( this, _( "Board Information Report" ),
                               BuildBoardReport( *m_frame->GetBoard(), GetOptions() ) );
    report.ShowModal();
}
