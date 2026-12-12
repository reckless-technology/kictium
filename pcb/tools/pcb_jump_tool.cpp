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

#include "pcb_jump_tool.h"

#include <board.h>
#include <dialog_shim.h>
#include <dialogs/dialog_text_entry.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_base_edit_frame.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <view/view_controls.h>

#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>
#include <wx/intl.h>

#include "pcb_jump_targets.h"


namespace
{
/// Altium's "Components Placed": every part as "R40 (220k)", a live wildcard filter above, a double-click to jump.
class JUMP_COMPONENTS_DIALOG : public DIALOG_SHIM
{
public:
    JUMP_COMPONENTS_DIALOG( wxWindow* aParent, const BOARD& aBoard ) :
            DIALOG_SHIM( aParent, wxID_ANY, _( "Components Placed" ), wxDefaultPosition, wxDefaultSize,
                         wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
            m_board( aBoard )
    {
        wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

        m_filter =
                new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER );
        m_list = new wxListBox( this, wxID_ANY, wxDefaultPosition, FromDIP( wxSize( 300, 360 ) ) );

        sizer->Add( m_filter, 0, wxEXPAND | wxALL, 8 );
        sizer->Add( m_list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

        wxStdDialogButtonSizer* buttons = CreateStdDialogButtonSizer( wxOK | wxCANCEL );
        sizer->Add( buttons, 0, wxEXPAND | wxALL, 8 );

        SetSizerAndFit( sizer );

        m_filter->Bind( wxEVT_TEXT,
                        [this]( wxCommandEvent& )
                        {
                            refill();
                        } );
        m_filter->Bind( wxEVT_TEXT_ENTER,
                        [this]( wxCommandEvent& )
                        {
                            accept();
                        } );
        m_list->Bind( wxEVT_LISTBOX_DCLICK,
                      [this]( wxCommandEvent& )
                      {
                          accept();
                      } );

        refill();
        m_filter->SetFocus();
    }

    bool TransferDataFromWindow() override
    {
        const int selected = m_list->GetSelection();

        if( selected != wxNOT_FOUND && selected < static_cast<int>( m_rows.size() ) )
            m_chosen = m_rows[selected].m_footprint;

        return m_chosen != nullptr;
    }

    FOOTPRINT* GetChosen() const { return m_chosen; }

private:
    void refill()
    {
        m_rows = ComponentRows( m_board, m_filter->GetValue() );

        m_list->Clear();

        for( const JUMP_COMPONENT_ROW& row : m_rows )
            m_list->Append( row.m_text );

        if( !m_rows.empty() )
            m_list->SetSelection( 0 );
    }

    void accept()
    {
        if( TransferDataFromWindow() )
            EndModal( wxID_OK );
    }

    const BOARD&                    m_board;
    wxTextCtrl*                     m_filter = nullptr;
    wxListBox*                      m_list = nullptr;
    std::vector<JUMP_COMPONENT_ROW> m_rows;
    FOOTPRINT*                      m_chosen = nullptr;
};
} // namespace


PCB_JUMP_TOOL::PCB_JUMP_TOOL() :
        PCB_TOOL_BASE( "pcb.Jump" )
{
}


void PCB_JUMP_TOOL::jumpTo( const VECTOR2I& aPosition )
{
    // With the view warp on, the view pans to centre the point when it is off screen and stays put when it is not
    getViewControls()->WarpMouseCursor( aPosition, true, true );
    getViewControls()->SetCursorPosition( aPosition, false );
}


FOOTPRINT* PCB_JUMP_TOOL::chooseComponent()
{
    JUMP_COMPONENTS_DIALOG dialog( frame(), *board() );

    if( dialog.ShowModal() != wxID_OK )
        return nullptr;

    return dialog.GetChosen();
}


int PCB_JUMP_TOOL::JumpToComponent( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    WX_TEXT_ENTRY_DIALOG dialog( frame(), _( "Component Designator" ), _( "Component Designator" ) );

    if( dialog.ShowModal() != wxID_OK )
        return 0;

    const wxString designator = dialog.GetValue().Strip( wxString::both );
    FOOTPRINT*     footprint = nullptr;

    if( designator.IsEmpty() )
        footprint = chooseComponent();
    else
        footprint = FindFootprintByDesignator( *board(), designator );

    if( footprint )
        jumpTo( footprint->GetPosition() );
    else if( !designator.IsEmpty() )
        frame()->ShowInfoBarError( wxString::Format( _( "There is no component %s." ), designator ) );

    return 0;
}


int PCB_JUMP_TOOL::JumpToNet( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    WX_TEXT_ENTRY_DIALOG dialog( frame(), _( "Net Name" ), _( "Net Name" ) );

    if( dialog.ShowModal() != wxID_OK )
        return 0;

    const wxString netName = dialog.GetValue().Strip( wxString::both );

    if( netName.IsEmpty() )
        return 0;

    if( PAD* pad = FindPadOnNet( *board(), netName ) )
        jumpTo( pad->GetPosition() );
    else
        frame()->ShowInfoBarError( wxString::Format( _( "There is no pad on a net called %s." ), netName ) );

    return 0;
}


int PCB_JUMP_TOOL::JumpToPad( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    WX_TEXT_ENTRY_DIALOG dialog( frame(), _( "Pad (designator-pad, for example C31-1)" ), _( "Pad" ) );

    if( dialog.ShowModal() != wxID_OK )
        return 0;

    const wxString text = dialog.GetValue().Strip( wxString::both );

    if( text.IsEmpty() )
        return 0;

    if( PAD* pad = FindPadByReference( *board(), text ) )
        jumpTo( pad->GetPosition() );
    else
        frame()->ShowInfoBarError( wxString::Format( _( "There is no pad %s." ), text ) );

    return 0;
}


int PCB_JUMP_TOOL::JumpToString( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    // The box offers the last text, so Enter at once steps to its next match
    WX_TEXT_ENTRY_DIALOG dialog( frame(), _( "String" ), _( "Jump To String" ), m_lastString );

    if( dialog.ShowModal() != wxID_OK )
        return 0;

    const wxString                 text = dialog.GetValue().Strip( wxString::both );
    const std::vector<JUMP_STRING> found = FindJumpStrings( *board(), text );

    if( text.IsEmpty() )
        return 0;

    if( found.empty() )
    {
        m_lastString = text;
        m_lastStringIndex.reset();
        frame()->ShowInfoBarError( wxString::Format( _( "There is no text showing %s." ), text ) );
        return 0;
    }

    const size_t index = NextJumpStringIndex( found.size(), text == m_lastString ? m_lastStringIndex : std::nullopt );

    m_lastString = text;
    m_lastStringIndex = index;

    jumpTo( found[index].m_anchor );

    m_toolMgr->RunAction( ACTIONS::selectionClear );
    m_toolMgr->RunAction<EDA_ITEM*>( ACTIONS::selectItem, found[index].m_item );

    frame()->SetStatusText(
            wxString::Format( _( "String %d of %d" ), static_cast<int>( index + 1 ), static_cast<int>( found.size() ) ),
            0 );
    return 0;
}


int PCB_JUMP_TOOL::JumpToAbsoluteOrigin( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    jumpTo( VECTOR2I( 0, 0 ) );
    return 0;
}


int PCB_JUMP_TOOL::JumpToCurrentOrigin( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    jumpTo( frame()->GetGridOrigin() );
    return 0;
}


void PCB_JUMP_TOOL::setTransitions()
{
    Go( &PCB_JUMP_TOOL::JumpToComponent, PCB_ACTIONS::jumpToComponent.MakeEvent() );
    Go( &PCB_JUMP_TOOL::JumpToNet, PCB_ACTIONS::jumpToNet.MakeEvent() );
    Go( &PCB_JUMP_TOOL::JumpToPad, PCB_ACTIONS::jumpToPad.MakeEvent() );
    Go( &PCB_JUMP_TOOL::JumpToString, PCB_ACTIONS::jumpToString.MakeEvent() );
    Go( &PCB_JUMP_TOOL::JumpToAbsoluteOrigin, PCB_ACTIONS::jumpToAbsoluteOrigin.MakeEvent() );
    Go( &PCB_JUMP_TOOL::JumpToCurrentOrigin, PCB_ACTIONS::jumpToCurrentOrigin.MakeEvent() );
}
