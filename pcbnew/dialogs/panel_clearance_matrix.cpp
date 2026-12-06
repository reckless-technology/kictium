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


#include "panel_clearance_matrix.h"

#include <limits>

#include <base_units.h>

#include <wx/grid.h>
#include <wx/radiobut.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


PANEL_CLEARANCE_MATRIX::PANEL_CLEARANCE_MATRIX( wxWindow* aParent, EDA_UNITS aUnits ) :
        wxPanel( aParent, wxID_ANY ),
        m_units( aUnits )
{
    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* modes = new wxBoxSizer( wxHORIZONTAL );

    m_simple = new wxRadioButton( this, wxID_ANY, _( "Simple" ), wxDefaultPosition, wxDefaultSize, wxRB_GROUP );
    m_simple->SetToolTip( _( "One clearance for every pair of objects" ) );
    m_advanced = new wxRadioButton( this, wxID_ANY, _( "Advanced" ) );
    m_advanced->SetToolTip( _( "A clearance for each pair of kinds of object" ) );

    modes->Add( m_simple, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16 );
    modes->Add( m_advanced, 0, wxALIGN_CENTER_VERTICAL );
    top->Add( modes, 0, wxTOP | wxBOTTOM, 4 );

    const int count = DRC_CLEARANCE_MATRIX::OBJECT_COUNT;

    m_grid = new wxGrid( this, wxID_ANY );
    m_grid->CreateGrid( count, count );
    m_grid->EnableGridLines( true );
    m_grid->SetColLabelSize( m_grid->GetDefaultRowSize() + 4 );
    m_grid->SetRowLabelSize( 80 );
    m_grid->SetDefaultColSize( 86 );
    m_grid->DisableDragGridSize();
    m_grid->DisableDragColSize();
    m_grid->DisableDragRowSize();
    m_grid->SetCellHighlightPenWidth( 0 );
    m_grid->SetToolTip( _( "The clearance between each pair of kinds of object. A cell that differs from the rule's "
                           "own value is written as a rule of its own." ) );

    for( int i = 0; i < count; ++i )
    {
        wxString name = DRC_CLEARANCE_MATRIX::ObjectName( static_cast<DRC_MATRIX_OBJECT>( i ) );

        m_grid->SetColLabelValue( i, name );
        m_grid->SetRowLabelValue( i, name );
    }

    int width = m_grid->GetRowLabelSize() + count * m_grid->GetDefaultColSize() + 4;
    int height = m_grid->GetColLabelSize() + count * m_grid->GetDefaultRowSize() + 4;

    m_grid->SetMinSize( wxSize( width, height ) );
    m_grid->SetMaxSize( wxSize( width, height ) );
    top->Add( m_grid, 0, wxBOTTOM, 4 );

    SetSizer( top );

    m_simple->SetValue( true );
    showCells();
    showMode();

    m_simple->Bind( wxEVT_RADIOBUTTON, &PANEL_CLEARANCE_MATRIX::onMode, this );
    m_advanced->Bind( wxEVT_RADIOBUTTON, &PANEL_CLEARANCE_MATRIX::onMode, this );
    m_grid->Bind( wxEVT_GRID_CELL_CHANGED, &PANEL_CLEARANCE_MATRIX::onCellChanged, this );
}


bool PANEL_CLEARANCE_MATRIX::IsAdvanced() const
{
    return m_advanced->GetValue();
}


void PANEL_CLEARANCE_MATRIX::SetMatrix( const DRC_CLEARANCE_MATRIX& aMatrix, bool aIsAdvanced )
{
    m_isSettingUp = true;
    m_matrix = aMatrix;
    m_simple->SetValue( !aIsAdvanced );
    m_advanced->SetValue( aIsAdvanced );
    showCells();
    showMode();
    m_isSettingUp = false;
}


void PANEL_CLEARANCE_MATRIX::SetRuleValue( int aValue )
{
    m_matrix.Fill( aValue );
    showCells();
}


void PANEL_CLEARANCE_MATRIX::showMode()
{
    m_grid->Show( m_advanced->GetValue() );

    // The matrix sits in a scrolled page: it makes room for the grid, or gives it back
    Layout();

    if( GetContainingSizer() )
        GetContainingSizer()->Layout();

    if( wxWindow* page = GetParent() )
    {
        page->Layout();
        page->FitInside();
    }
}


/// Lower triangle: a row holds the pairs it has with the kinds before it and itself. The rest is blank and gray.
void PANEL_CLEARANCE_MATRIX::showCells()
{
    const int count = DRC_CLEARANCE_MATRIX::OBJECT_COUNT;

    for( int row = 0; row < count; ++row )
    {
        for( int column = 0; column < count; ++column )
        {
            if( column > row )
            {
                m_grid->SetReadOnly( row, column, true );
                m_grid->SetCellValue( row, column, wxEmptyString );
                m_grid->SetCellBackgroundColour( row, column, wxSystemSettings::GetColour( wxSYS_COLOUR_BTNFACE ) );
                continue;
            }

            int value = m_matrix.Get( static_cast<DRC_MATRIX_OBJECT>( row ), static_cast<DRC_MATRIX_OBJECT>( column ) );

            m_grid->SetReadOnly( row, column, false );
            m_grid->SetCellBackgroundColour( row, column, wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOW ) );
            m_grid->SetCellAlignment( row, column, wxALIGN_RIGHT, wxALIGN_CENTER_VERTICAL );
            m_grid->SetCellValue( row, column,
                                  EDA_UNIT_UTILS::UI::StringFromValue( pcbIUScale, m_units, value, true ) );
        }
    }

    m_grid->ForceRefresh();
}


void PANEL_CLEARANCE_MATRIX::onMode( wxCommandEvent& aEvent )
{
    showMode();

    if( m_changed && !m_isSettingUp )
        m_changed();

    aEvent.Skip();
}


void PANEL_CLEARANCE_MATRIX::onCellChanged( wxGridEvent& aEvent )
{
    int row = aEvent.GetRow();
    int column = aEvent.GetCol();

    if( row < 0 || column < 0 || column > row || row >= DRC_CLEARANCE_MATRIX::OBJECT_COUNT )
    {
        aEvent.Veto();
        return;
    }

    DRC_MATRIX_OBJECT first = static_cast<DRC_MATRIX_OBJECT>( row );
    DRC_MATRIX_OBJECT second = static_cast<DRC_MATRIX_OBJECT>( column );

    long long value = EDA_UNIT_UTILS::UI::ValueFromString( pcbIUScale, m_units, m_grid->GetCellValue( row, column ) );

    // A clearance of nothing or less is not a rule: the cell goes back to what it was
    if( value > 0 && value < std::numeric_limits<int>::max() )
        m_matrix.Set( first, second, (int) value );

    m_grid->SetCellValue(
            row, column,
            EDA_UNIT_UTILS::UI::StringFromValue( pcbIUScale, m_units, m_matrix.Get( first, second ), true ) );

    if( m_changed && !m_isSettingUp )
        m_changed();
}
