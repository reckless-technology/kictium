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

#include <dialogs/panel_navigation_settings.h>

#include <pgm_base.h>
#include <settings/common_settings.h>
#include <wx/checkbox.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/statbox.h>
#include <wx/stattext.h>


PANEL_NAVIGATION_SETTINGS::PANEL_NAVIGATION_SETTINGS( wxWindow* aParent ) :
        RESETTABLE_PANEL( aParent )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    // Highlight Methods
    wxStaticBoxSizer* highlightSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Highlight Methods" ) );
    wxWindow*         highlightBox = highlightSizer->GetStaticBox();

    highlightSizer->Add( new wxStaticText( highlightBox, wxID_ANY,
                                           _( "Used to highlight objects when navigating from one editor to the "
                                              "other with Cross Probe." ) ),
                         0, wxALL, 5 );

    m_highlightZoom = new wxCheckBox( highlightBox, wxID_ANY, _( "Zooming" ) );
    m_highlightZoom->SetToolTip( _( "Zoom the other editor in on the object" ) );
    highlightSizer->Add( m_highlightZoom, 0, wxLEFT | wxRIGHT | wxTOP, 5 );

    m_zoomLevel = new wxSlider( highlightBox, wxID_ANY, 100, 0, 100, wxDefaultPosition, wxSize( 260, -1 ) );
    m_zoomLevel->SetToolTip( _( "From Far, which shows a wide area around the object, to Close" ) );

    wxBoxSizer* zoomRow = new wxBoxSizer( wxHORIZONTAL );
    zoomRow->Add( new wxStaticText( highlightBox, wxID_ANY, _( "Far" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5 );
    zoomRow->Add( m_zoomLevel, 0, wxALIGN_CENTER_VERTICAL );
    zoomRow->Add( new wxStaticText( highlightBox, wxID_ANY, _( "Close" ) ), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5 );
    highlightSizer->Add( zoomRow, 0, wxLEFT | wxBOTTOM, 25 );

    m_highlightDim = new wxCheckBox( highlightBox, wxID_ANY, _( "Dimming" ) );
    m_highlightDim->SetToolTip( _( "Dim everything but the object in the other editor, until Clear Filter (Shift+C)" ) );
    highlightSizer->Add( m_highlightDim, 0, wxLEFT | wxRIGHT | wxTOP, 5 );

    m_dimPercent = new wxSlider( highlightBox, wxID_ANY, 80, 0, 100, wxDefaultPosition, wxSize( 260, -1 ),
                                 wxSL_HORIZONTAL | wxSL_LABELS );
    m_dimPercent->SetToolTip( _( "How far the rest is dimmed, from None to Invisible, in percent" ) );

    wxBoxSizer* dimRow = new wxBoxSizer( wxHORIZONTAL );
    dimRow->Add( new wxStaticText( highlightBox, wxID_ANY, _( "None" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5 );
    dimRow->Add( m_dimPercent, 0, wxALIGN_CENTER_VERTICAL );
    dimRow->Add( new wxStaticText( highlightBox, wxID_ANY, _( "Invisible" ) ), 0, wxALIGN_CENTER_VERTICAL | wxLEFT,
                 5 );
    highlightSizer->Add( dimRow, 0, wxLEFT | wxBOTTOM, 25 );

    mainSizer->Add( highlightSizer, 0, wxEXPAND | wxALL, 5 );

    // Cross Select Mode
    wxStaticBoxSizer* crossSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Cross Select Mode" ) );
    wxWindow*         crossBox = crossSizer->GetStaticBox();

    m_crossSelect = new wxCheckBox( crossBox, wxID_ANY, _( "Cross Selection" ) );
    m_crossSelect->SetToolTip( _( "Select the same objects in the other editor as you select (Shift+Ctrl+X)" ) );
    crossSizer->Add( m_crossSelect, 0, wxALL, 5 );

    m_crossSelectDimming = new wxCheckBox( crossBox, wxID_ANY, _( "Dimming" ) );
    m_crossSelectZooming = new wxCheckBox( crossBox, wxID_ANY, _( "Zooming" ) );
    m_crossSelectReposition = new wxCheckBox( crossBox, wxID_ANY,
                                              _( "Reposition selected component in PCB (Hotkey: Ctrl+Shift+Y)" ) );
    m_crossSelectFocus = new wxCheckBox( crossBox, wxID_ANY, _( "Focus document containing selection if visible" ) );

    for( wxCheckBox* option : { m_crossSelectDimming, m_crossSelectZooming, m_crossSelectReposition,
                                m_crossSelectFocus } )
    {
        crossSizer->Add( option, 0, wxLEFT | wxBOTTOM, 25 );
    }

    crossSizer->Add( new wxStaticText( crossBox, wxID_ANY, _( "Objects for cross selection" ) ), 0,
                     wxLEFT | wxTOP, 5 );

    m_kindComponents = new wxCheckBox( crossBox, wxID_ANY, _( "Components" ) );
    m_kindNets = new wxCheckBox( crossBox, wxID_ANY, _( "Nets" ) );
    m_kindPins = new wxCheckBox( crossBox, wxID_ANY, _( "Pins" ) );

    for( wxCheckBox* kind : { m_kindComponents, m_kindNets, m_kindPins } )
        crossSizer->Add( kind, 0, wxLEFT | wxTOP, 25 );

    crossSizer->AddSpacer( 5 );

    mainSizer->Add( crossSizer, 0, wxEXPAND | wxALL, 5 );

    SetSizer( mainSizer );
    Layout();

    Bind( wxEVT_CHECKBOX,
          [this]( wxCommandEvent& )
          {
              updateEnabledState();
          } );
}


bool PANEL_NAVIGATION_SETTINGS::TransferDataToWindow()
{
    applySettingsToPanel( *Pgm().GetCommonSettings() );
    return true;
}


bool PANEL_NAVIGATION_SETTINGS::TransferDataFromWindow()
{
    COMMON_SETTINGS::NAVIGATION& navigation = Pgm().GetCommonSettings()->m_Navigation;

    navigation.highlight_zoom = m_highlightZoom->GetValue();
    navigation.highlight_zoom_level = m_zoomLevel->GetValue();
    navigation.highlight_dim = m_highlightDim->GetValue();
    navigation.highlight_dim_percent = m_dimPercent->GetValue();

    navigation.cross_select.enabled = m_crossSelect->GetValue();
    navigation.cross_select.dimming = m_crossSelectDimming->GetValue();
    navigation.cross_select.zooming = m_crossSelectZooming->GetValue();
    navigation.cross_select.reposition = m_crossSelectReposition->GetValue();
    navigation.cross_select.focus_document = m_crossSelectFocus->GetValue();
    navigation.cross_select.kinds.components = m_kindComponents->GetValue();
    navigation.cross_select.kinds.nets = m_kindNets->GetValue();
    navigation.cross_select.kinds.pins = m_kindPins->GetValue();

    return true;
}


void PANEL_NAVIGATION_SETTINGS::ResetPanel()
{
    COMMON_SETTINGS defaultSettings;

    defaultSettings.ResetToDefaults();

    applySettingsToPanel( defaultSettings );
}


void PANEL_NAVIGATION_SETTINGS::applySettingsToPanel( const COMMON_SETTINGS& aSettings )
{
    const COMMON_SETTINGS::NAVIGATION& navigation = aSettings.m_Navigation;

    m_highlightZoom->SetValue( navigation.highlight_zoom );
    m_zoomLevel->SetValue( navigation.highlight_zoom_level );
    m_highlightDim->SetValue( navigation.highlight_dim );
    m_dimPercent->SetValue( navigation.highlight_dim_percent );

    m_crossSelect->SetValue( navigation.cross_select.enabled );
    m_crossSelectDimming->SetValue( navigation.cross_select.dimming );
    m_crossSelectZooming->SetValue( navigation.cross_select.zooming );
    m_crossSelectReposition->SetValue( navigation.cross_select.reposition );
    m_crossSelectFocus->SetValue( navigation.cross_select.focus_document );
    m_kindComponents->SetValue( navigation.cross_select.kinds.components );
    m_kindNets->SetValue( navigation.cross_select.kinds.nets );
    m_kindPins->SetValue( navigation.cross_select.kinds.pins );

    updateEnabledState();
}


void PANEL_NAVIGATION_SETTINGS::updateEnabledState()
{
    m_zoomLevel->Enable( m_highlightZoom->GetValue() );
    m_dimPercent->Enable( m_highlightDim->GetValue() );

    const bool isCrossSelectOn = m_crossSelect->GetValue();

    for( wxCheckBox* option : { m_crossSelectDimming, m_crossSelectZooming, m_crossSelectReposition,
                                m_crossSelectFocus, m_kindComponents, m_kindNets, m_kindPins } )
    {
        option->Enable( isCrossSelectOn );
    }
}
