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

#include "pcb_document_stackup.h"

#include "pcb_document_host.h"

#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/window.h>

#include <dialogs/panel_layer_stack_manager.h>
#include <pcb_edit_frame.h>


const wxString PCB_STACKUP_DOCUMENT::KEY = wxS( "stackup" );


PCB_STACKUP_DOCUMENT::PCB_STACKUP_DOCUMENT( PCB_EDIT_FRAME* aFrame, PCB_DOCUMENT_HOST* aHost ) :
        m_frame( aFrame ),
        m_host( aHost )
{
    m_panel = new PANEL_LAYER_STACK_MANAGER( aHost, aFrame );

    // The modified mark follows the edits
    m_panel->SetChangeHandler(
            [this]()
            {
                m_host->RefreshDocument( KEY );
            } );
}


PCB_STACKUP_DOCUMENT::~PCB_STACKUP_DOCUMENT()
{
    // A tab that closes frees its window; at the end of the editor the host's own children go first
    if( m_panel )
    {
        m_panel->SetChangeHandler( nullptr );
        m_panel->Destroy();
    }
}


wxString PCB_STACKUP_DOCUMENT::GetTitle() const
{
    return m_frame->GetBoardTabTitle() + wxS( " [" ) + _( "Stackup" ) + wxS( "]" );
}


bool PCB_STACKUP_DOCUMENT::IsModified() const
{
    return m_panel && m_panel->IsModified();
}


wxWindow* PCB_STACKUP_DOCUMENT::GetWindow()
{
    return m_panel;
}


PANEL_LAYER_STACK_MANAGER* PCB_STACKUP_DOCUMENT::GetPanel() const
{
    return m_panel;
}


void PCB_STACKUP_DOCUMENT::OnActivate()
{
    if( !m_panel )
        return;

    m_panel->FocusTable();

    // Board Setup, or the board tab, may have changed the stackup while this tab was hidden
    if( m_panel->GetStaleness() == STACKUP_STALENESS::CURRENT )
        return;

    m_frame->CallAfter(
            [this, key = KEY]()
            {
                // The tab may have closed before this ran
                if( m_host->FindDocument( key ) == this )
                    checkAgainstBoard();
            } );
}


void PCB_STACKUP_DOCUMENT::checkAgainstBoard()
{
    if( !m_panel || m_isAsking )
        return;

    switch( m_panel->GetStaleness() )
    {
    case STACKUP_STALENESS::CURRENT: return;

    case STACKUP_STALENESS::RELOAD:
        // Nothing here was edited, so the tab shows the board's stackup again without asking
        m_panel->Reload();
        break;

    case STACKUP_STALENESS::CONFLICT:
    {
        m_isAsking = true;

        wxMessageDialog dialog( m_panel, _( "The board's stackup changed after this tab was opened." ),
                                _( "Stackup Changed" ), wxYES_NO | wxYES_DEFAULT | wxICON_QUESTION | wxCENTER );
        dialog.SetExtendedMessage( _( "Keep your edits and write them over the board's stackup when you apply, or "
                                      "reload the tab from the board and lose them." ) );
        dialog.SetYesNoLabels( _( "&Keep My Edits" ), _( "&Reload" ) );
        dialog.SetEscapeId( wxID_YES );

        const int answer = dialog.ShowModal();

        m_isAsking = false;

        if( !m_panel )
            return;

        if( answer == wxID_NO )
            m_panel->Reload();
        else
            m_panel->KeepEditsOverBoard();

        break;
    }
    }

    m_host->RefreshDocument( KEY );
}


bool PCB_STACKUP_DOCUMENT::Apply()
{
    if( !m_panel )
        return true;

    if( !m_panel->Apply() )
        return false;

    m_frame->GetCanvas()->Refresh();
    m_host->RefreshDocument( KEY );
    return true;
}


bool PCB_STACKUP_DOCUMENT::ResolveEdits()
{
    if( !IsModified() )
        return true;

    wxMessageDialog dialog( m_panel, _( "Apply the changes to the layer stack before closing?" ), _( "Apply Changes?" ),
                            wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_WARNING | wxCENTER );
    dialog.SetExtendedMessage( _( "If you don't apply them, all your changes to the layer stack will be permanently "
                                  "lost." ) );
    dialog.SetYesNoCancelLabels( _( "&Apply" ), _( "&Discard Changes" ), _( "&Cancel" ) );

    switch( dialog.ShowModal() )
    {
    case wxID_YES: return Apply();
    case wxID_NO: return true;
    default: return false;
    }
}


bool PCB_STACKUP_DOCUMENT::RequestClose()
{
    return ResolveEdits();
}
