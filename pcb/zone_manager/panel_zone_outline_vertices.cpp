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

#include "panel_zone_outline_vertices.h"

#include <bitmaps.h>
#include <origin_transforms.h>
#include <pcb_base_frame.h>
#include <widgets/std_bitmap_button.h>
#include <widgets/wx_grid.h>
#include <zone.h>
#include <zone_pour_state.h>

#include <wx/anybutton.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


namespace
{
enum COLUMN
{
    X_COLUMN,
    Y_COLUMN,
    ARC_ANGLE_COLUMN,

    COLUMN_COUNT
};
} // namespace


PANEL_ZONE_OUTLINE_VERTICES::PANEL_ZONE_OUTLINE_VERTICES( wxWindow* aParent, PCB_BASE_FRAME* aFrame ) :
        wxPanel( aParent, wxID_ANY ),
        m_frame( aFrame )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    mainSizer->Add( new wxStaticText( this, wxID_ANY, _( "Outline Vertices" ) ), 0, wxBOTTOM, 3 );

    m_grid = new WX_GRID( this, wxID_ANY );
    m_grid->CreateGrid( 0, COLUMN_COUNT );
    m_grid->SetColLabelValue( X_COLUMN, _( "X" ) );
    m_grid->SetColLabelValue( Y_COLUMN, _( "Y" ) );
    m_grid->SetColLabelValue( ARC_ANGLE_COLUMN, _( "Arc Angle" ) );
    m_grid->SetRowLabelSize( FromDIP( 72 ) );
    m_grid->SetColLabelSize( FromDIP( 22 ) );
    m_grid->SetSelectionMode( wxGrid::wxGridSelectRows );

    for( int column : { X_COLUMN, Y_COLUMN, ARC_ANGLE_COLUMN } )
        m_grid->SetColSize( column, FromDIP( 100 ) );

    // Wide enough for the columns and a vertical scroll bar beside them, so a long outline's bar takes no width from
    // the columns and brings no horizontal bar with it
    m_grid->InvalidateBestSize();
    m_grid->SetMinSize( wxSize( m_grid->GetBestSize().x + wxSystemSettings::GetMetric( wxSYS_VSCROLL_X, m_grid ),
                                FromDIP( 130 ) ) );

    mainSizer->Add( m_grid, 1, wxEXPAND | wxBOTTOM, 3 );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );

    m_addButton =
            new STD_BITMAP_BUTTON( this, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW );
    m_addButton->SetBitmap( KiBitmapBundle( BITMAPS::small_plus ) );
    m_addButton->SetToolTip( _( "Add a vertex halfway along the edge after the selected one" ) );
    m_deleteButton =
            new STD_BITMAP_BUTTON( this, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW );
    m_deleteButton->SetBitmap( KiBitmapBundle( BITMAPS::small_trash ) );
    m_deleteButton->SetToolTip( _( "Delete the selected vertex; an outline or a hole keeps at least three" ) );

    buttons->Add( m_addButton, 0, wxRIGHT, 5 );
    buttons->AddStretchSpacer();
    buttons->Add( m_deleteButton, 0, 0, 0 );
    mainSizer->Add( buttons, 0, wxEXPAND, 0 );

    SetSizer( mainSizer );

    m_grid->Bind( wxEVT_GRID_CELL_CHANGED, &PANEL_ZONE_OUTLINE_VERTICES::onCellChanged, this );
    m_addButton->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           onAdd();
                       } );
    m_deleteButton->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              onDelete();
                          } );

    SetZone( nullptr );
}


void PANEL_ZONE_OUTLINE_VERTICES::SetZone( ZONE* aZone )
{
    m_zone = aZone;
    fillRows();

    m_grid->Enable( m_zone != nullptr );
    m_addButton->Enable( m_zone != nullptr );
    m_deleteButton->Enable( m_zone != nullptr );
}


void PANEL_ZONE_OUTLINE_VERTICES::fillRows()
{
    if( m_grid->GetNumberRows() > 0 )
        m_grid->DeleteRows( 0, m_grid->GetNumberRows() );

    if( !m_zone )
        return;

    const std::vector<POLYGON_POURS::OUTLINE_VERTEX> vertices = POLYGON_POURS::OutlineVertices( *m_zone );
    const bool         isOneContour = m_zone->Outline()->OutlineCount() == 1 && m_zone->Outline()->HoleCount( 0 ) == 0;
    ORIGIN_TRANSFORMS& origin = m_frame->GetOriginTransforms();

    m_grid->AppendRows( static_cast<int>( vertices.size() ) );

    for( size_t ii = 0; ii < vertices.size(); ++ii )
    {
        const POLYGON_POURS::OUTLINE_VERTEX& vertex = vertices[ii];
        const int                            row = static_cast<int>( ii );
        const VECTOR2I                       shown = origin.ToDisplayAbs( vertex.m_position );

        // A pour drawn as one shape numbers its corners from 1, as Altium does; others say which outline or hole
        wxString label = wxString::Format( wxS( "%d" ), vertex.m_index + 1 );

        if( !isOneContour && vertex.m_hole < 0 )
            label = wxString::Format( _( "O%d: %d" ), vertex.m_outline + 1, vertex.m_index + 1 );
        else if( !isOneContour )
            label = wxString::Format( _( "O%d H%d: %d" ), vertex.m_outline + 1, vertex.m_hole + 1, vertex.m_index + 1 );

        m_grid->SetRowLabelValue( row, label );
        m_grid->SetCellValue( row, X_COLUMN, m_frame->MessageTextFromValue( shown.x ) );
        m_grid->SetCellValue( row, Y_COLUMN, m_frame->MessageTextFromValue( shown.y ) );
        m_grid->SetCellValue( row, ARC_ANGLE_COLUMN, m_frame->MessageTextFromValue( ANGLE_0 ) );
        m_grid->SetReadOnly( row, ARC_ANGLE_COLUMN );
    }
}


int PANEL_ZONE_OUTLINE_VERTICES::selectedRow() const
{
    const int row = m_grid->GetGridCursorRow();

    return row >= 0 && row < m_grid->GetNumberRows() ? row : -1;
}


void PANEL_ZONE_OUTLINE_VERTICES::changed( int aRow )
{
    if( m_onChanged )
        m_onChanged( m_zone );

    fillRows();

    if( aRow >= 0 && aRow < m_grid->GetNumberRows() )
    {
        m_grid->SetGridCursor( aRow, X_COLUMN );
        m_grid->SelectRow( aRow );
    }
}


void PANEL_ZONE_OUTLINE_VERTICES::onCellChanged( wxGridEvent& aEvent )
{
    const int row = aEvent.GetRow();
    const int column = aEvent.GetCol();

    if( !m_zone || ( column != X_COLUMN && column != Y_COLUMN ) )
        return;

    const std::vector<POLYGON_POURS::OUTLINE_VERTEX> vertices = POLYGON_POURS::OutlineVertices( *m_zone );

    if( row < 0 || row >= static_cast<int>( vertices.size() ) )
        return;

    // The cell is read in the user's units and from the user origin, as it is shown
    ORIGIN_TRANSFORMS& origin = m_frame->GetOriginTransforms();
    VECTOR2I           shown = origin.ToDisplayAbs( vertices[row].m_position );
    const int          value = m_frame->ValueFromString( m_grid->GetCellValue( row, column ) );

    if( column == X_COLUMN )
        shown.x = value;
    else
        shown.y = value;

    POLYGON_POURS::MoveOutlineVertex( *m_zone, row, origin.FromDisplayAbs( shown ) );

    // Shown again in the units' own format, whatever was typed
    CallAfter(
            [this, row]()
            {
                changed( row );
            } );
}


void PANEL_ZONE_OUTLINE_VERTICES::onAdd()
{
    const int row = selectedRow();

    if( !m_zone || row < 0 || !m_grid->CommitPendingChanges() )
        return;

    if( POLYGON_POURS::InsertOutlineVertex( *m_zone, row ) )
        changed( row + 1 );
}


void PANEL_ZONE_OUTLINE_VERTICES::onDelete()
{
    const int row = selectedRow();

    if( !m_zone || row < 0 || !m_grid->CommitPendingChanges() )
        return;

    if( POLYGON_POURS::RemoveOutlineVertex( *m_zone, row ) )
        changed( std::min( row, m_grid->GetNumberRows() - 2 ) );
    else
        wxBell();
}
