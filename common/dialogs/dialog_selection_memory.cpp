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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <dialogs/dialog_selection_memory.h>

#include <tool/selection_tool.h>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/gbsizer.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/utils.h>
#include <wx/intl.h>


DIALOG_SELECTION_MEMORY::DIALOG_SELECTION_MEMORY( wxWindow* aParent, SELECTION_TOOL& aTool ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Selection Memory" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxS( "DIALOG_SELECTION_MEMORY" ) ),
        m_tool( aTool )
{
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    wxFlexGridSizer* rows = new wxFlexGridSizer( 7, FromDIP( 6 ), FromDIP( 10 ) );
    rows->AddGrowableCol( 5 );

    for( int slot = 0; slot < SELECTION_MEMORY::SLOT_COUNT; ++slot )
    {
        wxButton* store = new wxButton( this, wxID_ANY, _( "Store" ) );
        wxButton* clear = new wxButton( this, wxID_ANY, _( "Clear" ) );
        wxButton* apply = new wxButton( this, wxID_ANY, _( "Apply" ) );
        wxButton* recall = new wxButton( this, wxID_ANY, _( "Recall" ) );

        store->SetName( wxString::Format( wxS( "MemoryStore%d" ), slot + 1 ) );
        clear->SetName( wxString::Format( wxS( "MemoryClear%d" ), slot + 1 ) );
        apply->SetName( wxString::Format( wxS( "MemoryApply%d" ), slot + 1 ) );
        recall->SetName( wxString::Format( wxS( "MemoryRecall%d" ), slot + 1 ) );

        store->SetToolTip( _( "Put the selection in this memory. Shift adds the selection to what it holds." ) );
        apply->SetToolTip( _( "Apply this memory as the options say, keeping the current selection." ) );
        recall->SetToolTip( _( "Select this memory's objects as the options say." ) );

        m_status[slot] = new wxStaticText( this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                           FromDIP( wxSize( 130, -1 ) ), wxST_NO_AUTORESIZE );
        m_status[slot]->SetName( wxString::Format( wxS( "MemoryStatus%d" ), slot + 1 ) );

        m_lock[slot] = new wxCheckBox( this, wxID_ANY, _( "Lock" ) );
        m_lock[slot]->SetName( wxString::Format( wxS( "MemoryLock%d" ), slot + 1 ) );
        m_lock[slot]->SetToolTip( _( "A locked memory cannot be stored into or cleared." ) );

        rows->Add( new wxStaticText( this, wxID_ANY, wxString::Format( wxS( "%d" ), slot + 1 ) ), 0,
                   wxALIGN_CENTER_VERTICAL );
        rows->Add( store );
        rows->Add( clear );
        rows->Add( apply );
        rows->Add( recall );
        rows->Add( m_status[slot], 1, wxALIGN_CENTER_VERTICAL | wxEXPAND );
        rows->Add( m_lock[slot], 0, wxALIGN_CENTER_VERTICAL );

        store->Bind( wxEVT_BUTTON,
                     [this, slot]( wxCommandEvent& )
                     {
                         m_tool.StoreMemory( slot, wxGetKeyState( WXK_SHIFT ) );
                         RefreshStatus();
                     } );

        clear->Bind( wxEVT_BUTTON,
                     [this, slot]( wxCommandEvent& )
                     {
                         m_tool.ClearMemory( slot );
                         RefreshStatus();
                     } );

        apply->Bind( wxEVT_BUTTON,
                     [this, slot]( wxCommandEvent& )
                     {
                         m_tool.RecallMemory( slot, m_tool.GetMemory().Options(), true );
                         RefreshStatus();
                     } );

        recall->Bind( wxEVT_BUTTON,
                      [this, slot]( wxCommandEvent& )
                      {
                          m_tool.RecallMemory( slot, m_tool.GetMemory().Options() );
                          RefreshStatus();
                      } );

        m_lock[slot]->Bind( wxEVT_CHECKBOX,
                            [this, slot]( wxCommandEvent& aEvent )
                            {
                                m_tool.GetMemory().SetLocked( slot, aEvent.IsChecked() );
                                RefreshStatus();
                            } );
    }

    sizer->Add( rows, 0, wxEXPAND | wxALL, FromDIP( 10 ) );

    wxStaticBoxSizer* optionsBox = new wxStaticBoxSizer( wxHORIZONTAL, this, _( "Options" ) );
    wxWindow*         box = optionsBox->GetStaticBox();

    m_mask = new wxCheckBox( box, wxID_ANY, _( "Mask" ) );
    m_select = new wxCheckBox( box, wxID_ANY, _( "Select" ) );
    m_zoom = new wxCheckBox( box, wxID_ANY, _( "Zoom" ) );
    m_clearExisting = new wxCheckBox( box, wxID_ANY, _( "Clear Existing" ) );

    m_mask->SetName( wxS( "MemoryMask" ) );
    m_select->SetName( wxS( "MemorySelect" ) );
    m_zoom->SetName( wxS( "MemoryZoom" ) );
    m_clearExisting->SetName( wxS( "MemoryClearExisting" ) );

    m_mask->SetToolTip( _( "Dim everything that is not in the memory." ) );

    for( wxCheckBox* option : { m_mask, m_select, m_zoom, m_clearExisting } )
    {
        optionsBox->Add( option, 0, wxALL, FromDIP( 6 ) );
        option->Bind( wxEVT_CHECKBOX, &DIALOG_SELECTION_MEMORY::onOptionChanged, this );
    }

    sizer->Add( optionsBox, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP( 10 ) );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   clearAll = new wxButton( this, wxID_ANY, _( "Clear All" ) );
    wxButton*   close = new wxButton( this, wxID_CANCEL, _( "Close" ) );

    clearAll->SetName( wxS( "MemoryClearAll" ) );
    clearAll->Bind( wxEVT_BUTTON,
                    [this]( wxCommandEvent& )
                    {
                        m_tool.GetMemory().ClearAll();
                        RefreshStatus();
                    } );

    buttons->Add( clearAll, 0, wxRIGHT, FromDIP( 10 ) );
    buttons->AddStretchSpacer();
    buttons->Add( close );
    sizer->Add( buttons, 0, wxEXPAND | wxALL, FromDIP( 10 ) );

    SetSizer( sizer );
    SetupStandardButtons();
    RefreshStatus();
    finishDialogSettings();

    Bind( wxEVT_IDLE, &DIALOG_SELECTION_MEMORY::onIdle, this );
}


void DIALOG_SELECTION_MEMORY::RefreshStatus()
{
    m_shownGeneration = m_tool.GetMemory().Generation();

    SELECTION_MEMORY& memory = m_tool.GetMemory();

    for( int slot = 0; slot < SELECTION_MEMORY::SLOT_COUNT; ++slot )
    {
        const wxString text = m_tool.MemoryStatusText( slot );

        if( m_status[slot]->GetLabel() != text )
            m_status[slot]->SetLabel( text );

        m_lock[slot]->SetValue( memory.IsLocked( slot ) );
    }

    const SELECTION_MEMORY::RECALL_OPTIONS& options = memory.Options();

    m_mask->SetValue( options.m_isMask );
    m_select->SetValue( options.m_isSelect );
    m_zoom->SetValue( options.m_isZoom );
    m_clearExisting->SetValue( options.m_isClearExisting );
}


void DIALOG_SELECTION_MEMORY::onIdle( wxIdleEvent& aEvent )
{
    // A key can store or clear a memory while the panel is open
    if( m_tool.GetMemory().Generation() != m_shownGeneration )
        RefreshStatus();

    aEvent.Skip();
}


void DIALOG_SELECTION_MEMORY::onOptionChanged( wxCommandEvent& )
{
    SELECTION_MEMORY::RECALL_OPTIONS& options = m_tool.GetMemory().Options();

    options.m_isMask = m_mask->GetValue();
    options.m_isSelect = m_select->GetValue();
    options.m_isZoom = m_zoom->GetValue();
    options.m_isClearExisting = m_clearExisting->GetValue();

    // Turning Mask off takes the dimming away at once; turning it on waits for a recall
    if( !options.m_isMask )
        m_tool.ClearMemoryMask();
}
