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
#include "dialog_component_update_options.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>


DIALOG_COMPONENT_UPDATE_OPTIONS::DIALOG_COMPONENT_UPDATE_OPTIONS( wxWindow* aParent ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Component(s) Update Options" ) )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* heading = new wxStaticText( this, wxID_ANY, _( "Primitives / Attributes to Update" ) );
    heading->SetFont( heading->GetFont().Bold() );
    outer->Add( heading, 0, wxALL, 10 );

    auto group = [&]( const wxString& aTitle, std::initializer_list<std::pair<wxCheckBox**, wxString>> aBoxes )
    {
        wxStaticBoxSizer* box = new wxStaticBoxSizer( wxVERTICAL, this, aTitle );

        for( const std::pair<wxCheckBox**, wxString>& entry : aBoxes )
        {
            *entry.first = new wxCheckBox( box->GetStaticBox(), wxID_ANY, entry.second );
            ( *entry.first )->SetValue( true );
            box->Add( *entry.first, 0, wxALL, 4 );
        }

        outer->Add( box, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );
    };

    group( _( "Text" ), { { &m_text, _( "On Any Layer" ) } } );
    group( _( "Other" ), { { &m_silkscreen, _( "On SilkScreen Layers" ) },
                           { &m_mechanical, _( "On Mechanical Layers" ) },
                           { &m_otherLayers, _( "On Other Layers" ) } } );
    group( _( "Pad(s) Attributes" ), { { &m_solderMask, _( "Solder Mask Expansion" ) },
                                       { &m_pasteMask, _( "Paste Mask Expansion" ) },
                                       { &m_thermalRelief, _( "Thermal Relief Overrides" ) } } );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    outer->Add( buttons, 0, wxEXPAND | wxALL, 10 );

    SetSizerAndFit( outer );
    SetupStandardButtons();
    finishDialogSettings();
}


FOOTPRINT_UPDATE_OPTIONS DIALOG_COMPONENT_UPDATE_OPTIONS::GetOptions() const
{
    FOOTPRINT_UPDATE_OPTIONS options;
    options.m_isTextUpdated = m_text->GetValue();
    options.m_isSilkscreenUpdated = m_silkscreen->GetValue();
    options.m_isMechanicalUpdated = m_mechanical->GetValue();
    options.m_isOtherLayersUpdated = m_otherLayers->GetValue();
    options.m_isSolderMaskExpansionUpdated = m_solderMask->GetValue();
    options.m_isPasteMaskExpansionUpdated = m_pasteMask->GetValue();
    options.m_isThermalReliefUpdated = m_thermalRelief->GetValue();
    return options;
}
