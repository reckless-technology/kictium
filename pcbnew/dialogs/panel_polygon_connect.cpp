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

#include "panel_polygon_connect.h"

#include <widgets/unit_binder.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>


namespace
{

// The choice's entries: the first is a style the rule does not set
const wxChar* const STYLES[] = { DRC_POLYGON_CONNECT::STYLE_RELIEF, DRC_POLYGON_CONNECT::STYLE_SOLID,
                                 DRC_POLYGON_CONNECT::STYLE_NONE };

} // namespace


PANEL_POLYGON_CONNECT::PANEL_POLYGON_CONNECT( wxWindow* aParent, EDA_DRAW_FRAME* aFrame ) :
        wxPanel( aParent, wxID_ANY )
{
    wxFlexGridSizer* grid = new wxFlexGridSizer( 4, 3, 6, 6 );

    wxStaticText* styleLabel = new wxStaticText( this, wxID_ANY, _( "Connect Style" ) );

    m_style = new wxChoice( this, wxID_ANY );
    m_style->Append( _( "Not set" ) );
    m_style->Append( _( "Relief (thermal reliefs)" ) );
    m_style->Append( _( "Direct (solid)" ) );
    m_style->Append( _( "No Connect (none)" ) );
    m_style->SetSelection( 0 );
    grid->Add( styleLabel, 0, wxALIGN_CENTER_VERTICAL );
    grid->Add( m_style, 0, wxALIGN_CENTER_VERTICAL );
    grid->AddSpacer( 1 );

    wxStaticText* gapLabel = new wxStaticText( this, wxID_ANY, _( "Relief Gap" ) );

    m_gapCtrl = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 110, -1 ) );
    wxStaticText* gapUnits = new wxStaticText( this, wxID_ANY, wxEmptyString );

    grid->Add( gapLabel, 0, wxALIGN_CENTER_VERTICAL );
    grid->Add( m_gapCtrl, 0, wxALIGN_CENTER_VERTICAL );
    grid->Add( gapUnits, 0, wxALIGN_CENTER_VERTICAL );

    wxStaticText* widthLabel = new wxStaticText( this, wxID_ANY, _( "Spoke Width" ) );

    m_widthCtrl = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 110, -1 ) );
    wxStaticText* widthUnits = new wxStaticText( this, wxID_ANY, wxEmptyString );

    grid->Add( widthLabel, 0, wxALIGN_CENTER_VERTICAL );
    grid->Add( m_widthCtrl, 0, wxALIGN_CENTER_VERTICAL );
    grid->Add( widthUnits, 0, wxALIGN_CENTER_VERTICAL );

    wxStaticText* spokesLabel = new wxStaticText( this, wxID_ANY, _( "Minimum Spokes" ) );

    m_spokesCtrl = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 110, -1 ) );
    grid->Add( spokesLabel, 0, wxALIGN_CENTER_VERTICAL );
    grid->Add( m_spokesCtrl, 0, wxALIGN_CENTER_VERTICAL );
    grid->AddSpacer( 1 );

    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    top->Add( grid, 0, wxALL, 8 );
    SetSizer( top );

    m_gap = std::make_unique<UNIT_BINDER>( aFrame, gapLabel, m_gapCtrl, gapUnits );
    m_width = std::make_unique<UNIT_BINDER>( aFrame, widthLabel, m_widthCtrl, widthUnits );
    m_gap->SetNull();
    m_width->SetNull();

    m_style->Bind( wxEVT_CHOICE,
                   [this]( wxCommandEvent& aEvent )
                   {
                       onChange();
                       aEvent.Skip();
                   } );

    for( wxTextCtrl* ctrl : { m_gapCtrl, m_widthCtrl, m_spokesCtrl } )
    {
        ctrl->Bind( wxEVT_TEXT,
                    [this]( wxCommandEvent& aEvent )
                    {
                        onChange();
                        aEvent.Skip();
                    } );
    }
}


PANEL_POLYGON_CONNECT::~PANEL_POLYGON_CONNECT() = default;


void PANEL_POLYGON_CONNECT::onChange()
{
    if( !m_isSettingUp && m_changed )
        m_changed();
}


void PANEL_POLYGON_CONNECT::SetValues( const DRC_POLYGON_CONNECT& aValues )
{
    m_isSettingUp = true;

    int selection = 0;

    if( aValues.m_style )
    {
        for( int i = 0; i < 3; ++i )
        {
            if( *aValues.m_style == STYLES[i] )
                selection = i + 1;
        }
    }

    m_style->SetSelection( selection );

    if( aValues.m_reliefGap )
        m_gap->ChangeValue( *aValues.m_reliefGap );
    else
        m_gap->SetNull();

    if( aValues.m_spokeWidth )
        m_width->ChangeValue( *aValues.m_spokeWidth );
    else
        m_width->SetNull();

    m_spokesCtrl->ChangeValue( aValues.m_minimumSpokes ? wxString::Format( wxS( "%d" ), *aValues.m_minimumSpokes )
                                                       : wxString() );
    m_isSettingUp = false;
}


DRC_POLYGON_CONNECT PANEL_POLYGON_CONNECT::GetValues() const
{
    DRC_POLYGON_CONNECT values;
    int                 selection = m_style->GetSelection();

    if( selection > 0 && selection <= 3 )
        values.m_style = wxString( STYLES[selection - 1] );

    if( !m_gap->IsNull() )
        values.m_reliefGap = m_gap->GetIntValue();

    if( !m_width->IsNull() )
        values.m_spokeWidth = m_width->GetIntValue();

    long count = 0;

    if( m_spokesCtrl->GetValue().Trim().ToLong( &count ) && count >= 0 )
        values.m_minimumSpokes = (int) count;

    return values;
}
