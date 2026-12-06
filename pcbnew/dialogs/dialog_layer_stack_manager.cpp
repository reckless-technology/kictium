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

#include "dialog_layer_stack_manager.h"

#include <wx/button.h>
#include <wx/sizer.h>

#include <i18n_utility.h>
#include <pcb_edit_frame.h>

#include "panel_layer_stack_manager.h"


namespace
{
constexpr int MINIMUM_WIDTH = 1020;
constexpr int MINIMUM_HEIGHT = 560;
} // namespace


wxString DIALOG_LAYER_STACK_MANAGER::TitleText()
{
    return _( "Layer Stack Manager" );
}


DIALOG_LAYER_STACK_MANAGER::DIALOG_LAYER_STACK_MANAGER( PCB_EDIT_FRAME* aFrame, wxWindow* aParent ) :
        DIALOG_SHIM( aParent ? aParent : static_cast<wxWindow*>( aFrame ), wxID_ANY, TitleText(), wxDefaultPosition,
                     wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_LAYER_STACK_MANAGER" ) ),
        m_panel( nullptr )
{
    wxBoxSizer* main = new wxBoxSizer( wxVERTICAL );

    m_panel = new PANEL_LAYER_STACK_MANAGER( this, aFrame );
    main->Add( m_panel, 1, wxEXPAND | wxALL, 8 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->AddButton( new wxButton( this, wxID_APPLY ) );
    buttons->Realize();
    main->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( main );
    SetupStandardButtons();
    finishDialogSettings();

    SetMinSize( wxSize( MINIMUM_WIDTH, MINIMUM_HEIGHT ) );
    SetSize( wxSize( MINIMUM_WIDTH, 640 ) );
    Centre();

    if( wxWindow* apply = FindWindow( wxID_APPLY ) )
        apply->Bind( wxEVT_BUTTON, &DIALOG_LAYER_STACK_MANAGER::onApply, this );
}


DIALOG_LAYER_STACK_MANAGER::~DIALOG_LAYER_STACK_MANAGER() = default;


STACKUP_MODEL& DIALOG_LAYER_STACK_MANAGER::GetModel()
{
    return m_panel->GetModel();
}


bool DIALOG_LAYER_STACK_MANAGER::Apply()
{
    return m_panel->Apply();
}


void DIALOG_LAYER_STACK_MANAGER::onApply( wxCommandEvent& )
{
    Apply();
}


bool DIALOG_LAYER_STACK_MANAGER::TransferDataFromWindow()
{
    return Apply();
}
