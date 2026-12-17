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
#include "dialog_model_manager.h"

#include <algorithm>
#include <list>
#include <utility>

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <lib_id.h>
#include <lib_symbol.h>
#include <lib_symbol_library_manager.h>
#include <symbol_edit_frame.h>
#include <widgets/panel_symbol_models.h>


DIALOG_MODEL_MANAGER::DIALOG_MODEL_MANAGER( SYMBOL_EDIT_FRAME* aFrame ) :
        DIALOG_SHIM( aFrame, wxID_ANY, _( "Model Manager" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_frame( aFrame ),
        m_libraryHash( -1 ),
        m_isSyncing( false ),
        m_maskBox( nullptr ),
        m_symbolList( nullptr ),
        m_models( nullptr )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* columns = new wxBoxSizer( wxHORIZONTAL );

    // At the left, the Mask and the library's symbols
    wxBoxSizer* symbolsColumn = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* maskRow = new wxBoxSizer( wxHORIZONTAL );
    maskRow->Add( new wxStaticText( this, wxID_ANY, _( "Mask" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_maskBox = new wxTextCtrl( this, wxID_ANY, wxS( "*" ) );
    m_maskBox->SetName( wxS( "ModelManagerMask" ) );
    m_maskBox->SetToolTip( _( "List the symbols whose names match: * and ? as wildcards, or any text in the name" ) );
    maskRow->Add( m_maskBox, 1, wxALIGN_CENTER_VERTICAL );
    symbolsColumn->Add( maskRow, 0, wxEXPAND | wxBOTTOM, 4 );

    m_symbolList = new wxListView( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                   wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SUNKEN );
    m_symbolList->SetName( wxS( "ModelManagerComponents" ) );
    m_symbolList->InsertColumn( 0, _( "Component" ), wxLIST_FORMAT_LEFT, FromDIP( 150 ) );
    m_symbolList->InsertColumn( 1, _( "Description" ), wxLIST_FORMAT_LEFT, FromDIP( 180 ) );
    symbolsColumn->Add( m_symbolList, 1, wxEXPAND );
    columns->Add( symbolsColumn, 2, wxEXPAND | wxALL, 6 );

    // At the right, the chosen symbol's models with the preview under them: the Editor pane's panel
    m_models = new PANEL_SYMBOL_MODELS( m_frame, this, true );
    columns->Add( m_models, 3, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, 2 );
    outer->Add( columns, 1, wxEXPAND );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   closeButton = new wxButton( this, wxID_CLOSE, _( "Close" ) );
    buttons->AddStretchSpacer();
    buttons->Add( closeButton, 0 );
    outer->Add( buttons, 0, wxEXPAND | wxALL, 8 );

    closeButton->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           EndModal( wxID_CLOSE );
                       } );
    m_maskBox->Bind( wxEVT_TEXT,
                     [this]( wxCommandEvent& )
                     {
                         rebuildList();
                     } );
    m_symbolList->Bind( wxEVT_LIST_ITEM_SELECTED, &DIALOG_MODEL_MANAGER::onSymbolSelected, this );

    SetSizer( outer );
    SetEscapeId( wxID_CLOSE );
    SetAffirmativeId( wxID_CLOSE );
    finishDialogSettings();

    // After finishDialogSettings, whose SetSizeHints fits the window to its sizers' minimum
    SetSize( FromDIP( wxSize( 980, 620 ) ) );
    Layout();

    m_frame->AddPanelsFollower( this,
                                [this]()
                                {
                                    followEditor();
                                } );
    followEditor();
}


DIALOG_MODEL_MANAGER::~DIALOG_MODEL_MANAGER()
{
    m_frame->RemovePanelsFollower( this );

    // The preview's canvases stop before their windows go
    m_models->ShutdownCanvas();
}


void DIALOG_MODEL_MANAGER::followEditor()
{
    LIB_SYMBOL_LIBRARY_MANAGER& libraryManager = m_frame->GetLibManager();
    wxString                    library = m_frame->GetTargetLibId().GetLibNickname().wx_str();
    int hash = !library.IsEmpty() && libraryManager.LibraryExists( library ) ? libraryManager.GetLibraryHash( library )
                                                                             : -1;

    if( library != m_library || hash != m_libraryHash )
    {
        m_library = library;
        m_libraryHash = hash;

        std::vector<const LIB_SYMBOL*> symbols;

        if( hash != -1 )
        {
            // The library manager's symbols include the ones edited and not yet saved
            for( LIB_SYMBOL* symbol : libraryManager.EnumerateSymbols( m_library ) )
                symbols.push_back( symbol );
        }

        m_libraryRows = SchLibrarySymbolRows( symbols );
    }

    rebuildList();
    m_models->FollowEditor();
}


void DIALOG_MODEL_MANAGER::rebuildList()
{
    std::vector<SCH_LIBRARY_SYMBOL_ROW> rows = FilterSchLibraryRows( m_libraryRows, m_maskBox->GetValue() );

    auto isSameRow = []( const SCH_LIBRARY_SYMBOL_ROW& aLeft, const SCH_LIBRARY_SYMBOL_ROW& aRight )
    {
        return aLeft.m_designItemId == aRight.m_designItemId && aLeft.m_description == aRight.m_description;
    };

    bool isSameList = rows.size() == m_rows.size() && std::equal( rows.begin(), rows.end(), m_rows.begin(), isSameRow );

    LIB_SYMBOL* current = m_frame->GetCurSymbol();
    wxString    currentName =
            current && current->GetLibId().GetLibNickname().wx_str() == m_library ? current->GetName() : wxString();

    m_isSyncing = true;

    // The same rows are kept as they are, so a follow only moves the choice and never makes the list flicker
    if( !isSameList )
    {
        m_rows = std::move( rows );
        m_symbolList->DeleteAllItems();

        for( size_t ii = 0; ii < m_rows.size(); ++ii )
        {
            long item = m_symbolList->InsertItem( static_cast<long>( ii ), m_rows[ii].m_designItemId );
            m_symbolList->SetItem( item, 1, m_rows[ii].m_description );
        }
    }

    for( size_t ii = 0; ii < m_rows.size(); ++ii )
    {
        long item = static_cast<long>( ii );
        bool isCurrent = m_rows[ii].m_designItemId == currentName;

        if( m_symbolList->IsSelected( item ) != isCurrent )
            m_symbolList->Select( item, isCurrent );

        if( isCurrent )
        {
            m_symbolList->Focus( item );
            m_symbolList->EnsureVisible( item );
        }
    }

    m_isSyncing = false;
}


void DIALOG_MODEL_MANAGER::onSymbolSelected( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    if( m_isSyncing || index < 0 || index >= static_cast<long>( m_rows.size() ) )
        return;

    // The models shown and edited are those of the symbol on the canvas, so the symbol chosen is opened there. Not from
    // inside the list's own selection event: the load's follow rebuilds this list, so it runs once the event is done
    LIB_ID wanted( m_library, m_rows[index].m_designItemId );

    CallAfter(
            [this, wanted]()
            {
                LIB_SYMBOL* current = m_frame->GetCurSymbol();

                if( !current || current->GetLibId() != wanted || m_frame->IsSymbolFromSchematic() )
                    m_frame->LoadSymbol( wanted, 1, 1 );

                m_models->FollowEditor();

                // The keys stay with the list, so the next Up or Down chooses the next symbol
                m_symbolList->SetFocus();
            } );
}
