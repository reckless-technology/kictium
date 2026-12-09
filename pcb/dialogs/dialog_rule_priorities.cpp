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

#include "dialog_rule_priorities.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/grid.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_view.h>


namespace
{
enum COLUMN
{
    COLUMN_PRIORITY,
    COLUMN_ENABLED,
    COLUMN_NAME,
    COLUMN_SCOPE,
    COLUMN_ATTRIBUTES,
    COLUMN_COUNT
};
} // namespace


DIALOG_RULE_PRIORITIES::DIALOG_RULE_PRIORITIES( wxWindow* aParent, DRC_RULE_DOCUMENT* aDocument, DRC_RULE_VIEW* aView,
                                                DRC_RULE_KIND_ID aInitialKind ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Edit Rule Priorities" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_RULE_PRIORITIES" ) ),
        m_document( aDocument ),
        m_view( aView )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* typeSizer = new wxBoxSizer( wxHORIZONTAL );

    typeSizer->Add( new wxStaticText( this, wxID_ANY, _( "Rule Type" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8 );

    // Every kind, alphabetically (the scoped forms of a kind show with it)
    std::vector<const DRC_RULE_KIND*> kinds;

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        if( !kind.IsVariant() )
            kinds.push_back( &kind );
    }

    std::sort( kinds.begin(), kinds.end(),
               []( const DRC_RULE_KIND* aFirst, const DRC_RULE_KIND* aSecond )
               {
                   return aFirst->GetName().CmpNoCase( aSecond->GetName() ) < 0;
               } );

    m_kindChoice = new wxChoice( this, wxID_ANY );
    int initialIndex = 0;

    for( const DRC_RULE_KIND* kind : kinds )
    {
        if( kind->m_id == aInitialKind )
            initialIndex = (int) m_kinds.size();

        m_kinds.push_back( kind->m_id );
        m_kindChoice->Append( kind->GetName() );
    }

    m_kindChoice->SetSelection( initialIndex );
    typeSizer->Add( m_kindChoice, 1, wxEXPAND );
    mainSizer->Add( typeSizer, 0, wxEXPAND | wxALL, 8 );

    m_grid = new wxGrid( this, wxID_ANY );
    m_grid->CreateGrid( 0, COLUMN_COUNT );
    m_grid->EnableEditing( false );
    m_grid->EnableDragGridSize( false );
    m_grid->DisableDragRowSize();
    m_grid->SetRowLabelSize( 0 );
    m_grid->SetSelectionMode( wxGrid::wxGridSelectRows );
    m_grid->SetColLabelValue( COLUMN_PRIORITY, _( "Priority" ) );
    m_grid->SetColLabelValue( COLUMN_ENABLED, _( "Enabled" ) );
    m_grid->SetColLabelValue( COLUMN_NAME, _( "Name" ) );
    m_grid->SetColLabelValue( COLUMN_SCOPE, _( "Scope" ) );
    m_grid->SetColLabelValue( COLUMN_ATTRIBUTES, _( "Attributes" ) );
    m_grid->SetColSize( COLUMN_PRIORITY, 60 );
    m_grid->SetColSize( COLUMN_ENABLED, 60 );
    m_grid->SetColSize( COLUMN_NAME, 150 );
    m_grid->SetColSize( COLUMN_SCOPE, 220 );
    m_grid->SetColSize( COLUMN_ATTRIBUTES, 220 );
    m_grid->SetMinSize( wxSize( 740, 260 ) );
    mainSizer->Add( m_grid, 1, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    wxBoxSizer* buttonSizer = new wxBoxSizer( wxHORIZONTAL );

    m_increaseButton = new wxButton( this, wxID_ANY, _( "Increase Priority" ) );
    m_decreaseButton = new wxButton( this, wxID_ANY, _( "Decrease Priority" ) );
    buttonSizer->Add( m_increaseButton, 0, wxRIGHT, 6 );
    buttonSizer->Add( m_decreaseButton, 0 );
    buttonSizer->AddStretchSpacer( 1 );
    buttonSizer->Add( new wxButton( this, wxID_CANCEL, _( "Close" ) ), 0 );
    mainSizer->Add( buttonSizer, 0, wxEXPAND | wxALL, 8 );

    SetSizer( mainSizer );
    SetEscapeId( wxID_CANCEL );
    SetAffirmativeId( wxID_CANCEL );

    m_kindChoice->Bind( wxEVT_CHOICE, &DIALOG_RULE_PRIORITIES::onKindChoice, this );
    m_grid->Bind( wxEVT_GRID_SELECT_CELL, &DIALOG_RULE_PRIORITIES::onSelection, this );
    m_increaseButton->Bind( wxEVT_BUTTON, &DIALOG_RULE_PRIORITIES::onIncrease, this );
    m_decreaseButton->Bind( wxEVT_BUTTON, &DIALOG_RULE_PRIORITIES::onDecrease, this );

    fillTable();
    Layout();
    mainSizer->SetSizeHints( this );
    Centre();
}


void DIALOG_RULE_PRIORITIES::fillTable( int aSelectDocumentIndex )
{
    if( m_grid->GetNumberRows() > 0 )
        m_grid->DeleteRows( 0, m_grid->GetNumberRows() );

    m_tableRows.clear();

    DRC_RULE_KIND_ID kind = m_kinds[m_kindChoice->GetSelection()];
    int              selectRow = -1;

    for( int viewRow : m_view->RowsOfKind( kind ) )
    {
        const DRC_RULE_ROW& row = m_view->Rows()[viewRow];

        m_grid->AppendRows( 1 );
        int gridRow = m_grid->GetNumberRows() - 1;

        bool isEnabled = true;

        if( row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && row.m_documentIndex >= 0
            && row.m_documentIndex < (int) m_document->Entries().size() )
        {
            isEnabled = m_document->Entries()[row.m_documentIndex].enabled;
        }

        wxString scope = row.m_firstScopeText;

        if( !row.m_secondScopeText.IsEmpty() )
            scope += wxS( " - " ) + row.m_secondScopeText;

        m_grid->SetCellValue( gridRow, COLUMN_PRIORITY, wxString::Format( wxS( "%d" ), row.m_priority ) );
        m_grid->SetCellValue( gridRow, COLUMN_ENABLED, isEnabled ? wxS( "1" ) : wxEmptyString );
        m_grid->SetCellValue( gridRow, COLUMN_NAME, row.m_name );
        m_grid->SetCellValue( gridRow, COLUMN_SCOPE, scope );
        m_grid->SetCellValue( gridRow, COLUMN_ATTRIBUTES, row.m_attributeSummary );
        m_grid->SetCellRenderer( gridRow, COLUMN_ENABLED, new wxGridCellBoolRenderer );
        m_grid->SetCellAlignment( gridRow, COLUMN_ENABLED, wxALIGN_CENTER, wxALIGN_CENTER );
        m_grid->SetCellAlignment( gridRow, COLUMN_PRIORITY, wxALIGN_CENTER, wxALIGN_CENTER );

        for( int column = 0; column < COLUMN_COUNT; ++column )
            m_grid->SetReadOnly( gridRow, column, true );

        m_tableRows.push_back( viewRow );

        if( aSelectDocumentIndex >= 0 && row.m_documentIndex == aSelectDocumentIndex )
            selectRow = gridRow;
    }

    if( selectRow >= 0 )
    {
        m_grid->SelectRow( selectRow );
        m_grid->SetGridCursor( selectRow, COLUMN_NAME );
    }

    updateButtons();
}


int DIALOG_RULE_PRIORITIES::selectedViewRow() const
{
    wxArrayInt rows = m_grid->GetSelectedRows();

    if( rows.GetCount() != 1 || rows[0] < 0 || rows[0] >= (int) m_tableRows.size() )
        return -1;

    return m_tableRows[rows[0]];
}


void DIALOG_RULE_PRIORITIES::updateButtons()
{
    bool canIncrease = false;
    bool canDecrease = false;
    int  viewRow = selectedViewRow();

    // A net class or default row has no place to move to; a rule cannot pass the ends of its kind's rules
    if( viewRow >= 0 && m_view->Rows()[viewRow].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
    {
        int priority = m_view->Rows()[viewRow].m_priority;
        int ruleCount = 0;

        for( int candidate : m_view->RowsOfKind( m_view->Rows()[viewRow].m_kind ) )
        {
            if( m_view->Rows()[candidate].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
                ++ruleCount;
        }

        canIncrease = priority > 1;
        canDecrease = priority < ruleCount;
    }

    m_increaseButton->Enable( canIncrease );
    m_decreaseButton->Enable( canDecrease );
}


void DIALOG_RULE_PRIORITIES::moveSelected( bool aIncrease )
{
    int viewRow = selectedViewRow();

    if( viewRow < 0 )
        return;

    const DRC_RULE_ROW& row = m_view->Rows()[viewRow];

    if( row.m_source != DRC_RULE_ROW_SOURCE::DOCUMENT_RULE || row.m_documentIndex < 0 )
        return;

    int                                          index = row.m_documentIndex;
    std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data = m_document->Entries()[index].constraintData;
    DRC_RULE_EDITOR_CONSTRAINT_NAME              panel = m_document->Entries()[index].panelType;
    DRC_RULE_KIND_ID                             kind = row.m_kind;
    int                                          before = row.m_priority;

    // Priority 1 is the last in the file, so a better priority is a step down the file. Rules of other kinds may sit
    // between two of this one, so step until the number has changed.
    for( int guard = 0; guard < 1000; ++guard )
    {
        if( !m_document->Move( index, aIncrease ? 1 : -1, panel ) )
            break;

        index = -1;

        for( size_t i = 0; i < m_document->Entries().size(); ++i )
        {
            if( m_document->Entries()[i].constraintData == data )
                index = (int) i;
        }

        m_view->Rebuild();

        int now = 0;

        for( const DRC_RULE_ROW& candidate : m_view->Rows() )
        {
            if( candidate.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && candidate.m_documentIndex == index
                && candidate.m_kind == kind )
                now = candidate.m_priority;
        }

        if( index < 0 || now == 0 || now != before )
            break;
    }

    fillTable( index );
}


void DIALOG_RULE_PRIORITIES::onKindChoice( wxCommandEvent& aEvent [[maybe_unused]] )
{
    fillTable();
}


void DIALOG_RULE_PRIORITIES::onSelection( wxGridEvent& aEvent )
{
    m_grid->SelectRow( aEvent.GetRow() );
    CallAfter(
            [this]()
            {
                updateButtons();
            } );
    aEvent.Skip();
}


void DIALOG_RULE_PRIORITIES::onIncrease( wxCommandEvent& aEvent [[maybe_unused]] )
{
    moveSelected( true );
}


void DIALOG_RULE_PRIORITIES::onDecrease( wxCommandEvent& aEvent [[maybe_unused]] )
{
    moveSelected( false );
}
