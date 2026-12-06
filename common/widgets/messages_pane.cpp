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

#include <widgets/messages_pane.h>

#include <wx/bitmap.h>
#include <wx/button.h>
#include <wx/dcmemory.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

#include <widgets/ui_common.h>


namespace
{
constexpr int SQUARE_SIZE = 12;

enum IMAGE_INDEX
{
    IMAGE_ERROR = 0,
    IMAGE_WARNING,
    IMAGE_INFORMATION
};


/// A square: filled for an error, hollow for a warning, a small dot for information. The drawing uses the text color
/// so that it is legible on any theme, and never a hue.
wxBitmap makeSquare( const wxWindow* aWindow, MESSAGES_ROW::LEVEL aLevel )
{
    wxBitmap bitmap( SQUARE_SIZE, SQUARE_SIZE, 24 );
    wxColour ink = aWindow->GetForegroundColour();
    wxColour paper = aWindow->GetBackgroundColour();

    wxMemoryDC dc( bitmap );
    dc.SetBackground( wxBrush( paper ) );
    dc.Clear();
    dc.SetPen( wxPen( ink, 2 ) );

    switch( aLevel )
    {
    case MESSAGES_ROW::LEVEL::ERROR_LEVEL:
        dc.SetBrush( wxBrush( ink ) );
        dc.DrawRectangle( 1, 1, SQUARE_SIZE - 2, SQUARE_SIZE - 2 );
        break;
    case MESSAGES_ROW::LEVEL::WARNING_LEVEL:
        dc.SetBrush( *wxTRANSPARENT_BRUSH );
        dc.DrawRectangle( 1, 1, SQUARE_SIZE - 2, SQUARE_SIZE - 2 );
        break;
    case MESSAGES_ROW::LEVEL::INFORMATION_LEVEL:
        dc.SetBrush( wxBrush( ink ) );
        dc.DrawRectangle( 4, 4, SQUARE_SIZE - 8, SQUARE_SIZE - 8 );
        break;
    }

    dc.SelectObject( wxNullBitmap );
    return bitmap;
}
} // namespace


MESSAGES_PANE::MESSAGES_PANE( wxWindow* aParent ) :
        wxPanel( aParent, wxID_ANY ),
        m_images( SQUARE_SIZE, SQUARE_SIZE, true )
{
    SetName( wxS( "MessagesPane" ) );

    m_list = new wxListCtrl( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                             wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_NONE );
    m_list->SetName( wxS( "MessagesList" ) );

    m_images.Add( makeSquare( this, MESSAGES_ROW::LEVEL::ERROR_LEVEL ) );
    m_images.Add( makeSquare( this, MESSAGES_ROW::LEVEL::WARNING_LEVEL ) );
    m_images.Add( makeSquare( this, MESSAGES_ROW::LEVEL::INFORMATION_LEVEL ) );
    m_list->SetImageList( &m_images, wxIMAGE_LIST_SMALL );

    m_list->AppendColumn( _( "Class" ), wxLIST_FORMAT_LEFT, FromDIP( 260 ) );
    m_list->AppendColumn( _( "Document" ), wxLIST_FORMAT_LEFT, FromDIP( 110 ) );
    m_list->AppendColumn( _( "Source" ), wxLIST_FORMAT_LEFT, FromDIP( 60 ) );
    m_list->AppendColumn( _( "Message" ), wxLIST_FORMAT_LEFT, FromDIP( 520 ) );
    m_list->AppendColumn( _( "Time" ), wxLIST_FORMAT_LEFT, FromDIP( 70 ) );
    m_list->AppendColumn( _( "Date" ), wxLIST_FORMAT_LEFT, FromDIP( 80 ) );
    m_list->AppendColumn( _( "No." ), wxLIST_FORMAT_RIGHT, FromDIP( 40 ) );

    m_detail = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                               wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE );
    m_detail->SetName( wxS( "MessagesDetail" ) );
    m_detail->SetMinSize( wxSize( -1, FromDIP( 72 ) ) );

    m_actionSizer = new wxBoxSizer( wxHORIZONTAL );

    wxBoxSizer* detailSizer = new wxBoxSizer( wxVERTICAL );
    detailSizer->Add( m_detail, 0, wxEXPAND );
    detailSizer->Add( m_actionSizer, 0, wxEXPAND | wxALL, FromDIP( 2 ) );

    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );
    sizer->Add( m_list, 1, wxEXPAND );
    sizer->Add( detailSizer, 0, wxEXPAND );
    SetSizer( sizer );

    m_list->Bind( wxEVT_LIST_ITEM_SELECTED, &MESSAGES_PANE::onItemSelected, this );
    m_list->Bind( wxEVT_LIST_ITEM_DESELECTED, &MESSAGES_PANE::onItemDeselected, this );
    m_list->Bind( wxEVT_LIST_ITEM_ACTIVATED, &MESSAGES_PANE::onItemActivated, this );
}


void MESSAGES_PANE::SetRows( std::vector<MESSAGES_ROW> aRows )
{
    int selected = GetSelectedRow();

    m_rows = std::move( aRows );

    m_list->Freeze();
    m_list->DeleteAllItems();

    for( size_t i = 0; i < m_rows.size(); ++i )
    {
        const MESSAGES_ROW& row = m_rows[i];
        int                 image = row.m_level == MESSAGES_ROW::LEVEL::ERROR_LEVEL     ? IMAGE_ERROR
                                    : row.m_level == MESSAGES_ROW::LEVEL::WARNING_LEVEL ? IMAGE_WARNING
                                                                                        : IMAGE_INFORMATION;

        long index = m_list->InsertItem( static_cast<long>( i ), row.m_class, image );
        m_list->SetItem( index, COLUMN_DOCUMENT, row.m_document );
        m_list->SetItem( index, COLUMN_SOURCE, row.m_source );
        m_list->SetItem( index, COLUMN_MESSAGE, row.m_message );
        m_list->SetItem( index, COLUMN_TIME, row.m_time );
        m_list->SetItem( index, COLUMN_DATE, row.m_date );
        m_list->SetItem( index, COLUMN_NUMBER, wxString::Format( wxS( "%zu" ), i + 1 ) );
    }

    m_list->Thaw();

    if( selected >= 0 && selected < GetRowCount() )
        SelectRow( selected );
    else
        showDetail( -1 );
}


int MESSAGES_PANE::GetSelectedRow() const
{
    return static_cast<int>( m_list->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED ) );
}


void MESSAGES_PANE::SelectRow( int aRow )
{
    int current = GetSelectedRow();

    if( current >= 0 && current != aRow )
        m_list->SetItemState( current, 0, wxLIST_STATE_SELECTED );

    if( aRow >= 0 && aRow < GetRowCount() )
    {
        m_list->SetItemState( aRow, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                              wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED );
        m_list->EnsureVisible( aRow );
    }

    showDetail( aRow >= 0 && aRow < GetRowCount() ? aRow : -1 );
}


void MESSAGES_PANE::ActivateRow( int aRow )
{
    if( aRow < 0 || aRow >= GetRowCount() )
        return;

    // The callback can make the source rebuild the rows, so copy it before calling
    std::function<void()> activate = m_rows[aRow].m_activate;

    if( activate )
        activate();
}


wxString MESSAGES_PANE::GetDetailText() const
{
    return m_detail->GetValue();
}


void MESSAGES_PANE::RunAction( int aIndex )
{
    int row = GetSelectedRow();

    if( row < 0 || aIndex < 0 || aIndex >= static_cast<int>( m_rows[row].m_actions.size() ) )
        return;

    std::function<void()> run = m_rows[row].m_actions[aIndex].m_run;

    if( run )
        run();
}


void MESSAGES_PANE::onItemSelected( wxListEvent& aEvent )
{
    showDetail( static_cast<int>( aEvent.GetIndex() ) );
}


void MESSAGES_PANE::onItemDeselected( wxListEvent& )
{
    showDetail( GetSelectedRow() );
}


void MESSAGES_PANE::onItemActivated( wxListEvent& aEvent )
{
    ActivateRow( static_cast<int>( aEvent.GetIndex() ) );
}


void MESSAGES_PANE::showDetail( int aRow )
{
    wxString text;

    for( wxButton* button : m_actionButtons )
        button->Destroy();

    m_actionButtons.clear();
    m_actionSizer->Clear();

    if( aRow >= 0 && aRow < GetRowCount() )
    {
        for( const wxString& line : m_rows[aRow].m_detailLines )
            text += ( text.IsEmpty() ? wxString() : wxString( wxS( "\n" ) ) ) + line;

        for( size_t i = 0; i < m_rows[aRow].m_actions.size(); ++i )
        {
            wxButton* button = new wxButton( this, wxID_ANY, m_rows[aRow].m_actions[i].m_label );
            button->Bind( wxEVT_BUTTON,
                          [this, i]( wxCommandEvent& )
                          {
                              RunAction( static_cast<int>( i ) );
                          } );
            m_actionSizer->Add( button, 0, wxRIGHT, FromDIP( 4 ) );
            m_actionButtons.push_back( button );
        }
    }

    m_detail->ChangeValue( text );
    Layout();
}
