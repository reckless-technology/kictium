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

#include "document_rows_view.h"

#include <eda_base_frame.h>
#include <macros.h>
#include <widgets/row_choice_control.h>
#include <widgets/wx_grid.h>

#include <algorithm>
#include <optional>
#include <utility>

#include <wx/app.h>
#include <wx/intl.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/props.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


namespace
{
/// The grid name of a document row's category, which cannot collide with a row's key.
wxString documentCategoryName( const wxString& aGroup )
{
    return wxS( "category:" ) + aGroup;
}
} // namespace


DOCUMENT_ROWS_VIEW::DOCUMENT_ROWS_VIEW( wxWindow* aParent, wxSizer* aSizer, wxPropertyGrid* aGrid,
                                        EDA_BASE_FRAME* aFrame, REFRESH aRefresh, LAYOUT aLayout ) :
        m_parent( aParent ),
        m_grid( aGrid ),
        m_frame( aFrame ),
        m_refresh( std::move( aRefresh ) ),
        m_layout( std::move( aLayout ) )
{
    // The document's table, below its rows: shown only while documentTable() gives one
    m_tableCaption = new wxStaticText( m_parent, wxID_ANY, wxEmptyString );
    m_tableCaption->Hide();
    aSizer->Add( m_tableCaption, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, 5 );

    m_table = new WX_GRID( m_parent, wxID_ANY );
    m_table->CreateGrid( 0, 0 );
    m_table->EnableEditing( false );
    m_table->HideRowLabels();
    m_table->DisableDragRowSize();
    m_table->Hide();
    aSizer->Add( m_table, 0, wxALL | wxEXPAND, 5 );
}


bool DOCUMENT_ROWS_VIEW::HasSameShape( const DOCUMENT_PROPERTIES& aLeft, const DOCUMENT_PROPERTIES& aRight )
{
    if( aLeft.size() != aRight.size() )
        return false;

    for( size_t ii = 0; ii < aLeft.size(); ++ii )
    {
        const DOCUMENT_PROPERTY& left = aLeft[ii];
        const DOCUMENT_PROPERTY& right = aRight[ii];

        if( left.key != right.key || left.kind != right.kind || left.presentation != right.presentation
            || left.label != right.label || left.choices != right.choices || left.shortChoices != right.shortChoices
            || left.IsReadOnly() != right.IsReadOnly() )
        {
            return false;
        }
    }

    return true;
}


const DOCUMENT_PROPERTY* DOCUMENT_ROWS_VIEW::FindDocumentProperty( const wxString& aKey ) const
{
    for( const DOCUMENT_PROPERTY& row : m_documentRows )
    {
        if( row.key == aKey )
            return &row;
    }

    return nullptr;
}


ROW_CHOICE_CONTROL* DOCUMENT_ROWS_VIEW::FindRowControl( const wxString& aKey ) const
{
    for( const ROW_CONTROL& entry : m_rowControls )
    {
        if( entry.key == aKey )
            return entry.control;
    }

    return nullptr;
}


void DOCUMENT_ROWS_VIEW::Build( DOCUMENT_PROPERTIES aRows )
{
    ClearRowControls();
    m_grid->Clear();
    m_documentRows = std::move( aRows );
    m_isShown = true;

    wxPGProperty* category = nullptr;
    wxString      currentGroup;

    for( const DOCUMENT_PROPERTY& row : m_documentRows )
    {
        if( !category || row.group != currentGroup )
        {
            currentGroup = row.group;
            category = new wxPropertyCategory( wxGetTranslation( row.group ), documentCategoryName( row.group ) );
            m_grid->Append( category );
        }

        wxPGProperty* pgProp = nullptr;

        if( row.IsFullWidth() )
        {
            // An empty, read-only cell, which the row's own control covers
            pgProp = new wxStringProperty( row.label, row.key, wxEmptyString );
            m_grid->AppendIn( category, pgProp );
            m_grid->SetPropertyReadOnly( pgProp );

            if( !row.IsShown() )
                pgProp->Hide( true );

            ROW_CHOICE_CONTROL* control =
                    new ROW_CHOICE_CONTROL( m_grid,
                                            row.presentation == DOCUMENT_PROPERTY::PRESENTATION::SEGMENTED
                                                    ? ROW_CHOICE_CONTROL::STYLE::SEGMENTED
                                                    : ROW_CHOICE_CONTROL::STYLE::DROP_DOWN,
                                            row.label, row.choices );
            control->SetShortChoices( row.shortChoices );
            control->SetSelection( row.getIndex() );
            control->Enable( !row.IsReadOnly() );
            control->Hide();

            control->SetLeaveHandler(
                    [this, key = row.key]( bool aIsDown )
                    {
                        leaveRowControl( key, aIsDown );
                    } );

            control->Bind( wxEVT_CHOICE,
                           [this, key = row.key]( wxCommandEvent& aEvent )
                           {
                               const DOCUMENT_PROPERTY* chosen = FindDocumentProperty( key );

                               if( !chosen || chosen->IsReadOnly() )
                                   return;

                               // Copy it: applying the choice may rebuild the rows the pointer is into
                               DOCUMENT_PROPERTY edited = *chosen;
                               edited.setIndex( aEvent.GetInt() );
                               m_refresh();
                           } );

            m_rowControls.push_back( ROW_CONTROL{ .key = row.key, .control = control } );
            continue;
        }

        switch( row.kind )
        {
        case DOCUMENT_PROPERTY::KIND::BOOL:
            pgProp = new wxBoolProperty( row.label, row.key, row.getBool() );
            pgProp->SetAttribute( wxPG_BOOL_USE_CHECKBOX, true );
            break;

        case DOCUMENT_PROPERTY::KIND::CHOICE:
        {
            wxPGChoices choices( row.choices );
            pgProp = new wxEnumProperty( row.label, row.key, choices, row.getIndex() );
            break;
        }

        case DOCUMENT_PROPERTY::KIND::LENGTH:
            pgProp = new wxStringProperty( row.label, row.key,
                                           m_frame->StringFromValue( static_cast<double>( row.getLength() ), true ) );
            break;

        case DOCUMENT_PROPERTY::KIND::TEXT:
        case DOCUMENT_PROPERTY::KIND::INFO: pgProp = new wxStringProperty( row.label, row.key, row.getText() ); break;
        }

        m_grid->AppendIn( category, pgProp );

        if( row.IsReadOnly() )
            m_grid->SetPropertyReadOnly( pgProp );

        if( !row.IsShown() )
            pgProp->Hide( true );
    }
}


bool DOCUMENT_ROWS_VIEW::Update( DOCUMENT_PROPERTIES aRows, bool aIncludeInfo )
{
    m_documentRows = std::move( aRows );

    // A row being typed into keeps what the user is typing; a check box or a choice that was just
    // set is not being typed into, and has to follow the setting like every other row
    wxPGProperty* typedInto = m_grid->IsEditorFocused() ? m_grid->GetSelection() : nullptr;
    bool          isShownChanged = false;

    for( const DOCUMENT_PROPERTY& row : m_documentRows )
    {
        wxPGProperty* pgProp = m_grid->GetPropertyByName( row.key );

        if( pgProp && pgProp->IsVisible() != row.IsShown() )
        {
            pgProp->Hide( !row.IsShown() );
            isShownChanged = true;
        }

        if( row.IsFullWidth() )
        {
            if( ROW_CHOICE_CONTROL* control = FindRowControl( row.key ) )
                control->SetSelection( row.getIndex() );

            continue;
        }

        if( !pgProp
            || ( pgProp == typedInto
                 && ( row.kind == DOCUMENT_PROPERTY::KIND::LENGTH || row.kind == DOCUMENT_PROPERTY::KIND::TEXT ) ) )
        {
            continue;
        }

        switch( row.kind )
        {
        case DOCUMENT_PROPERTY::KIND::BOOL:
            if( pgProp->GetValue().GetBool() != row.getBool() )
                pgProp->SetValue( row.getBool() );

            break;

        case DOCUMENT_PROPERTY::KIND::CHOICE:
            if( pgProp->GetValue().GetLong() != row.getIndex() )
                pgProp->SetValue( static_cast<long>( row.getIndex() ) );

            break;

        case DOCUMENT_PROPERTY::KIND::LENGTH:
        {
            wxString text = m_frame->StringFromValue( static_cast<double>( row.getLength() ), true );

            if( pgProp->GetValueAsString() != text )
                pgProp->SetValueFromString( text );

            break;
        }

        case DOCUMENT_PROPERTY::KIND::INFO:
            if( !aIncludeInfo )
                break;

            KI_FALLTHROUGH;

        case DOCUMENT_PROPERTY::KIND::TEXT:
        {
            wxString text = row.getText();

            if( pgProp->GetValueAsString() != text )
                pgProp->SetValueFromString( text );

            break;
        }
        }
    }

    return isShownChanged;
}


bool DOCUMENT_ROWS_VIEW::ApplyEdit( wxPropertyGridEvent& aEvent )
{
    if( !m_isShown )
        return false;

    const DOCUMENT_PROPERTY* row = FindDocumentProperty( aEvent.GetPropertyName() );

    if( !row || row->IsReadOnly() )
        return true;

    wxVariant value = aEvent.GetPropertyValue();

    // Copy it: applying the edit may rebuild the rows the pointer is into
    DOCUMENT_PROPERTY edited = *row;

    switch( edited.kind )
    {
    case DOCUMENT_PROPERTY::KIND::BOOL: edited.setBool( value.GetBool() ); break;

    case DOCUMENT_PROPERTY::KIND::CHOICE: edited.setIndex( static_cast<int>( value.GetLong() ) ); break;

    case DOCUMENT_PROPERTY::KIND::LENGTH:
    {
        std::optional<long long> parsed = DocumentLengthFromString(
                m_frame->GetIuScale(), m_frame->GetUnitsFromType( EDA_DATA_TYPE::DISTANCE ), value.GetString() );

        if( parsed )
            edited.setLength( *parsed );
        else
            m_frame->ShowInfoBarError( _( "Invalid length." ) );

        break;
    }

    case DOCUMENT_PROPERTY::KIND::TEXT:
        if( edited.isTextValid && !edited.isTextValid( value.GetString() ) )
            m_frame->ShowInfoBarError( edited.invalidTextMessage );
        else
            edited.setText( value.GetString() );

        break;

    case DOCUMENT_PROPERTY::KIND::INFO: break;
    }

    // The setting may have normalized what was typed, or moved other rows (the All switch of a filter)
    m_refresh();
    return true;
}


void DOCUMENT_ROWS_VIEW::OnRowSelected( wxPGProperty* aRow )
{
    // The keys that move through the grid's rows land on a full-width row's control, which then has the keys
    if( aRow && m_isShown && FindRowControl( aRow->GetName() ) )
    {
        m_parent->CallAfter(
                [this, key = aRow->GetName()]()
                {
                    if( ROW_CHOICE_CONTROL* control = FindRowControl( key ); control && control->IsShown() )
                        control->SetFocus();
                } );
    }
}


void DOCUMENT_ROWS_VIEW::ShowTable( DOCUMENT_TABLE aTable )
{
    DOCUMENT_TABLE table = std::move( aTable );
    bool           wasShown = m_table->IsShown();

    if( table.IsEmpty() )
    {
        m_documentTable = {};

        if( wasShown )
        {
            m_tableCaption->Hide();
            m_table->Hide();
            m_layout();
        }

        return;
    }

    std::vector<std::vector<wxString>> rows = table.getRows ? table.getRows() : std::vector<std::vector<wxString>>();
    const int                          columnCount = static_cast<int>( table.columns.size() );
    const int                          rowCount = static_cast<int>( rows.size() );
    bool isSameShape = wasShown && m_table->GetNumberCols() == columnCount && m_table->GetNumberRows() == rowCount
                       && m_documentTable.title == table.title && m_documentTable.columns == table.columns;

    if( !isSameShape )
    {
        m_table->ClearGrid();

        if( int cols = m_table->GetNumberCols(); cols > columnCount )
            m_table->DeleteCols( 0, cols - columnCount );
        else if( cols < columnCount )
            m_table->AppendCols( columnCount - cols );

        if( int count = m_table->GetNumberRows(); count > rowCount )
            m_table->DeleteRows( 0, count - rowCount );
        else if( count < rowCount )
            m_table->AppendRows( rowCount - count );

        for( int col = 0; col < columnCount; ++col )
            m_table->SetColLabelValue( col, table.columns[col] );
    }

    for( int row = 0; row < rowCount; ++row )
    {
        for( int col = 0; col < columnCount; ++col )
        {
            wxString cell = col < static_cast<int>( rows[row].size() ) ? rows[row][col] : wxString();

            if( m_table->GetCellValue( row, col ) != cell )
                m_table->SetCellValue( row, col, cell );
        }
    }

    m_documentTable = std::move( table );

    if( isSameShape )
        return;

    m_table->SetName( m_documentTable.key );
    m_table->AutoSizeColumns( false );

    // Up to eight rows show at once; more scroll inside the table
    const int shownRows = std::clamp( rowCount, 1, 8 );
    m_table->SetMinSize( wxSize( -1, m_table->GetColLabelSize() + shownRows * m_table->GetDefaultRowSize() + 2 ) );

    m_tableCaption->SetLabel( m_documentTable.title );
    m_tableCaption->Show();
    m_table->Show( true ); // wx 3.3's wxGrid overrides Show( bool ) without the default, hiding Show()
    m_layout();
}


void DOCUMENT_ROWS_VIEW::HideTable()
{
    if( m_table->IsShown() )
    {
        m_documentTable = {};
        m_tableCaption->Hide();
        m_table->Hide();
        m_layout();
    }
}


void DOCUMENT_ROWS_VIEW::Leave()
{
    m_isShown = false;
    m_documentRows.clear();
}


void DOCUMENT_ROWS_VIEW::PositionRowControls()
{
    const int clientWidth = m_grid->GetClientSize().x;
    const int clientHeight = m_grid->GetClientSize().y;
    const int rowHeight = m_grid->GetRowHeight();
    const int left = m_grid->GetMarginWidth();

    for( ROW_CONTROL& entry : m_rowControls )
    {
        wxPGProperty* row = m_grid->GetPropertyByName( entry.key );
        bool          isVisible = m_isShown && row && row->IsVisible();
        int           rowY = 0;

        if( isVisible )
        {
            rowY = m_grid->CalcScrolledPosition( wxPoint( 0, row->GetY() ) ).y;
            isVisible = rowY + rowHeight > 0 && rowY < clientHeight;
        }

        if( !isVisible )
        {
            entry.control->Hide();
            continue;
        }

        // Inside the row's grid lines, so the rows above and below keep theirs
        entry.control->SetBackgroundColour( m_grid->GetCellBackgroundColour() );
        entry.control->SetForegroundColour( m_grid->GetCellTextColour() );
        entry.control->SetFont( m_grid->GetFont() );
        entry.control->SetSize( left + 1, rowY + 1, std::max( 0, clientWidth - left - 2 ),
                                std::max( 0, rowHeight - 2 ) );

        if( !entry.control->IsShown() )
            entry.control->Show();

        entry.control->Raise();
        entry.control->Refresh();
    }
}


void DOCUMENT_ROWS_VIEW::ClearRowControls()
{
    // Not deleted now: the control whose choice caused the rebuild may still be in its own event handler
    for( ROW_CONTROL& entry : m_rowControls )
    {
        entry.control->Hide();
        wxTheApp->ScheduleForDestruction( entry.control );
    }

    m_rowControls.clear();
}


void DOCUMENT_ROWS_VIEW::leaveRowControl( const wxString& aKey, bool aIsDown )
{
    wxPGProperty* from = m_grid->GetPropertyByName( aKey );

    if( !from )
        return;

    wxPropertyGridIterator it = m_grid->GetIterator( wxPG_ITERATE_VISIBLE, from );

    if( aIsDown )
        it.Next();
    else
        it.Prev();

    if( it.AtEnd() )
        return;

    m_grid->SetFocus();
    m_grid->SelectProperty( it.GetProperty(), true );
}
