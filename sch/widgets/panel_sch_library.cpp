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
#include "panel_sch_library.h"

#include <functional>
#include <list>

#include <wx/button.h>
#include <wx/event.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <confirm.h>
#include <frame_type.h>
#include <kiway.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <lib_symbol_library_manager.h>
#include <symbol_edit_frame.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/sch_actions.h>
#include <widgets/lib_tree.h>


/// A list of the symbols, drawn from the panel's rows as it scrolls, so a library of thousands costs no more to show
/// than a library of ten.
class SCH_LIBRARY_LIST : public wxListCtrl
{
public:
    using ROW_SOURCE = std::function<const SCH_LIBRARY_SYMBOL_ROW*( long aIndex )>;

    SCH_LIBRARY_LIST( wxWindow* aParent, const ROW_SOURCE& aSource ) :
            wxListCtrl( aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                        wxLC_REPORT | wxLC_VIRTUAL | wxLC_SINGLE_SEL | wxBORDER_SUNKEN ),
            m_source( aSource )
    {
    }

    wxString OnGetItemText( long aItem, long aColumn ) const override
    {
        const SCH_LIBRARY_SYMBOL_ROW* row = m_source( aItem );

        if( !row )
            return wxEmptyString;

        switch( aColumn )
        {
        case 0: return row->m_designItemId;
        case 1: return row->m_description;
        default: return wxEmptyString;
        }
    }

private:
    ROW_SOURCE m_source;
};


PANEL_SCH_LIBRARY::PANEL_SCH_LIBRARY( SYMBOL_EDIT_FRAME* aFrame ) :
        wxPanel( aFrame ),
        m_frame( aFrame ),
        m_libraryHash( -1 ),
        m_symbolList( nullptr ),
        m_placeButton( nullptr ),
        m_addButton( nullptr ),
        m_deleteButton( nullptr ),
        m_editButton( nullptr ),
        m_isSyncing( false )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    m_symbolList = new SCH_LIBRARY_LIST( this,
                                         [this]( long aIndex ) -> const SCH_LIBRARY_SYMBOL_ROW*
                                         {
                                             if( aIndex < 0 || aIndex >= static_cast<long>( m_rows.size() ) )
                                                 return nullptr;

                                             return &m_rows[aIndex];
                                         } );
    m_symbolList->SetName( wxS( "SchLibrarySymbols" ) );

    std::vector<wxString> columns = SchLibrarySymbolColumns();
    int                   widths[] = { 110, 130 };

    for( size_t ii = 0; ii < columns.size(); ++ii )
        m_symbolList->InsertColumn( static_cast<long>( ii ), columns[ii], wxLIST_FORMAT_LEFT, FromDIP( widths[ii] ) );

    m_symbolList->SetMinSize( wxSize( -1, FromDIP( 60 ) ) );
    outer->Add( m_symbolList, 1, wxEXPAND | wxALL, 4 );

    wxBoxSizer* actionRow = new wxBoxSizer( wxHORIZONTAL );
    m_placeButton = new wxButton( this, wxID_ANY, _( "Place" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_addButton = new wxButton( this, wxID_ANY, _( "Add" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_deleteButton = new wxButton( this, wxID_ANY, _( "Delete" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_editButton = new wxButton( this, wxID_ANY, _( "Edit" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_placeButton->SetName( wxS( "SchLibraryPlace" ) );
    m_addButton->SetName( wxS( "SchLibraryAdd" ) );
    m_deleteButton->SetName( wxS( "SchLibraryDelete" ) );
    m_editButton->SetName( wxS( "SchLibraryEdit" ) );
    m_placeButton->SetToolTip( _( "Place the symbol in the schematic editor" ) );
    m_addButton->SetToolTip( _( "Add a new symbol to this library" ) );
    m_deleteButton->SetToolTip( _( "Delete the symbol from this library" ) );
    m_editButton->SetToolTip( _( "Edit the properties of the symbol" ) );
    actionRow->Add( m_placeButton, 1, wxRIGHT, 4 );
    actionRow->Add( m_addButton, 1, wxRIGHT, 4 );
    actionRow->Add( m_deleteButton, 1, wxRIGHT, 4 );
    actionRow->Add( m_editButton, 1 );
    outer->Add( actionRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    SetSizer( outer );

    m_placeButton->Bind( wxEVT_BUTTON,
                         [this]( wxCommandEvent& )
                         {
                             PlaceSelected();
                         } );
    m_addButton->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           AddSymbol();
                       } );
    m_deleteButton->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              DeleteSelected();
                          } );
    m_editButton->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            EditSelected();
                        } );
    m_symbolList->Bind( wxEVT_LIST_ITEM_SELECTED, &PANEL_SCH_LIBRARY::onSymbolSelected, this );
    m_symbolList->Bind( wxEVT_LIST_ITEM_ACTIVATED, &PANEL_SCH_LIBRARY::onSymbolActivated, this );

    // Place also needs the schematic editor open, which nothing tells the panel, so the states come from UpdateUI
    m_placeButton->Bind( wxEVT_UPDATE_UI,
                         [this]( wxUpdateUIEvent& aEvent )
                         {
                             aEvent.Enable( canPlace() );
                         } );
    m_addButton->Bind( wxEVT_UPDATE_UI,
                       [this]( wxUpdateUIEvent& aEvent )
                       {
                           aEvent.Enable( !m_library.IsEmpty() );
                       } );
    m_deleteButton->Bind( wxEVT_UPDATE_UI,
                          [this]( wxUpdateUIEvent& aEvent )
                          {
                              aEvent.Enable( hasSelection() );
                          } );
    m_editButton->Bind( wxEVT_UPDATE_UI,
                        [this]( wxUpdateUIEvent& aEvent )
                        {
                            aEvent.Enable( hasSelection() );
                        } );

    updateButtons();
}


void PANEL_SCH_LIBRARY::ReloadLibrary()
{
    std::vector<const LIB_SYMBOL*> symbols;
    LIB_SYMBOL_LIBRARY_MANAGER&    libraryManager = m_frame->GetLibManager();

    m_libraryHash = -1;

    if( !m_library.IsEmpty() && libraryManager.LibraryExists( m_library ) )
    {
        m_libraryHash = libraryManager.GetLibraryHash( m_library );

        // The library manager's symbols include the ones edited and not yet saved
        for( LIB_SYMBOL* symbol : libraryManager.EnumerateSymbols( m_library ) )
            symbols.push_back( symbol );
    }

    m_rows = SchLibrarySymbolRows( symbols );
    rebuildList();
}


void PANEL_SCH_LIBRARY::rebuildList()
{
    m_symbolList->SetItemCount( static_cast<long>( m_rows.size() ) );
    m_symbolList->Refresh();

    // Keep the chosen symbol chosen when it is still listed
    m_isSyncing = true;

    for( long item = m_symbolList->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED ); item >= 0;
         item = m_symbolList->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED ) )
    {
        m_symbolList->SetItemState( item, 0, wxLIST_STATE_SELECTED );
    }

    bool isListed = false;

    for( size_t ii = 0; ii < m_rows.size(); ++ii )
    {
        if( m_rows[ii].m_designItemId == m_selectedName )
        {
            m_symbolList->SetItemState( static_cast<long>( ii ), wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                                        wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED );
            m_symbolList->EnsureVisible( static_cast<long>( ii ) );
            isListed = true;
        }
    }

    if( !isListed )
        m_selectedName.clear();

    m_isSyncing = false;

    updateButtons();
}


bool PANEL_SCH_LIBRARY::SelectSymbol( const wxString& aName )
{
    for( size_t ii = 0; ii < m_rows.size(); ++ii )
    {
        if( m_rows[ii].m_designItemId == aName )
        {
            m_symbolList->SetItemState( static_cast<long>( ii ), wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                                        wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED );
            m_symbolList->EnsureVisible( static_cast<long>( ii ) );

            // The list reports a selection it did not make itself as an event; if none came, take it here
            m_selectedName = aName;
            updateButtons();
            return true;
        }
    }

    return false;
}


void PANEL_SCH_LIBRARY::onSymbolSelected( wxListEvent& aEvent )
{
    if( m_isSyncing )
        return;

    long index = aEvent.GetIndex();

    if( index < 0 || index >= static_cast<long>( m_rows.size() ) )
        return;

    m_selectedName = m_rows[index].m_designItemId;

    // The library tree follows, so the editor's own Delete, Properties and the like act on the same symbol
    m_isSyncing = true;
    m_frame->GetLibTree()->SelectLibId( LIB_ID( m_library, m_selectedName ) );
    m_isSyncing = false;

    updateButtons();
}


void PANEL_SCH_LIBRARY::onSymbolActivated( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    if( index < 0 || index >= static_cast<long>( m_rows.size() ) )
        return;

    m_selectedName = m_rows[index].m_designItemId;
    loadSelected();
}


bool PANEL_SCH_LIBRARY::loadSelected()
{
    if( m_selectedName.IsEmpty() || m_library.IsEmpty() )
        return false;

    LIB_ID      wanted( m_library, m_selectedName );
    LIB_SYMBOL* current = m_frame->GetCurSymbol();

    if( current && current->GetLibId() == wanted && !m_frame->IsSymbolFromSchematic() )
        return true;

    return m_frame->LoadSymbol( wanted, 1, 1 );
}


void PANEL_SCH_LIBRARY::FollowEditor()
{
    LIB_ID   target = m_frame->GetTargetLibId();
    wxString nickname = target.GetLibNickname().wx_str();

    if( nickname != m_library )
    {
        m_library = nickname;
        m_selectedName = target.GetLibItemName().wx_str();
        ReloadLibrary(); // which brings the buttons up to date
        return;
    }

    // A symbol added, deleted, renamed or described anew changes the library's hash
    if( !m_library.IsEmpty() && m_frame->GetLibManager().LibraryExists( m_library )
        && m_frame->GetLibManager().GetLibraryHash( m_library ) != m_libraryHash )
    {
        ReloadLibrary();
    }

    wxString name = target.GetLibItemName().wx_str();

    if( !name.IsEmpty() && name != m_selectedName )
    {
        m_isSyncing = true;
        SelectSymbol( name );
        m_isSyncing = false;
    }

    updateButtons();
}


bool PANEL_SCH_LIBRARY::canPlace() const
{
    return hasSelection() && m_frame->Kiway().Player( FRAME_SCH, false ) != nullptr;
}


void PANEL_SCH_LIBRARY::updateButtons()
{
    UpdateWindowUI( wxUPDATE_UI_RECURSE );
}


void PANEL_SCH_LIBRARY::PlaceSelected()
{
    // Add Symbol to Schematic places the symbol on the canvas, in the unit and body style shown
    if( loadSelected() )
        m_frame->GetToolManager()->RunAction( SCH_ACTIONS::addSymbolToSchematic );
}


void PANEL_SCH_LIBRARY::AddSymbol()
{
    if( m_library.IsEmpty() )
        return;

    // The new-symbol command makes it in the library the tree has selected
    m_frame->GetLibTree()->SelectLibId( LIB_ID( m_library, wxEmptyString ) );
    m_frame->GetToolManager()->RunAction( SCH_ACTIONS::newSymbol );
}


void PANEL_SCH_LIBRARY::DeleteSelected()
{
    if( m_selectedName.IsEmpty() )
        return;

    if( !IsOK( m_frame,
               wxString::Format( _( "Delete the symbol '%s' from the library '%s'?" ), m_selectedName, m_library ) ) )
    {
        return;
    }

    // The editor's Delete Symbol acts on the tree's selection, and keeps the library unsaved until it is saved
    m_frame->GetLibTree()->SelectLibId( LIB_ID( m_library, m_selectedName ) );
    m_frame->GetToolManager()->RunAction( SCH_ACTIONS::deleteSymbol );
    ReloadLibrary();
}


void PANEL_SCH_LIBRARY::EditSelected()
{
    if( loadSelected() )
        m_frame->GetToolManager()->RunAction( SCH_ACTIONS::symbolProperties );
}
