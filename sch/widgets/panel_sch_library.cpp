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
#include <wx/combobox.h>
#include <wx/event.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <lib_id.h>
#include <lib_symbol.h>
#include <tool/actions.h>
#include <tools/sch_actions.h>
#include <widgets/library_panel_parts.h>

#include "sch_library_panel_host.h"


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

    /// No row has a picture.  The sort arrow gives the list an image list (on GTK), and a virtual list with one
    /// asserts unless this is overridden.
    int OnGetItemImage( long aItem [[maybe_unused]] ) const override { return -1; }

private:
    ROW_SOURCE m_source;
};


PANEL_SCH_LIBRARY::PANEL_SCH_LIBRARY( wxWindow* aParent, SCH_LIBRARY_PANEL_HOST& aHost ) :
        wxPanel( aParent ),
        m_host( &aHost ),
        m_sortColumn( SCH_LIBRARY_COLUMN::DESIGN_ITEM_ID ),
        m_isSortAscending( true ),
        m_maskBox( nullptr ),
        m_maskClearButton( nullptr ),
        m_symbolList( nullptr ),
        m_isSyncing( false )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    // The mask box across the top, as Altium's, with its "..." button, which lists every symbol again
    wxBoxSizer* maskRow = new wxBoxSizer( wxHORIZONTAL );
    m_maskBox = new wxComboBox( this, wxID_ANY, wxS( "*" ), wxDefaultPosition, wxDefaultSize, 0, nullptr,
                                wxTE_PROCESS_ENTER );
    m_maskBox->SetName( wxS( "SchLibraryMask" ) );
    m_maskBox->SetToolTip( _( "List the symbols whose names match: * and ? as wildcards, or any text in the name" ) );
    m_maskClearButton = new wxButton( this, wxID_ANY, wxS( "..." ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_maskClearButton->SetName( wxS( "SchLibraryMaskClear" ) );
    m_maskClearButton->SetToolTip( _( "List every symbol of the library" ) );
    maskRow->Add( m_maskBox, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4 );
    maskRow->Add( m_maskClearButton, 0, wxALIGN_CENTER_VERTICAL );
    outer->Add( maskRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4 );

    m_symbolList = new SCH_LIBRARY_LIST( this,
                                         [this]( long aIndex ) -> const SCH_LIBRARY_SYMBOL_ROW*
                                         {
                                             if( aIndex < 0 || aIndex >= static_cast<long>( m_rows.size() ) )
                                                 return nullptr;

                                             return &m_rows[aIndex];
                                         } );
    m_symbolList->SetName( wxS( "SchLibrarySymbols" ) );

    std::vector<wxString> columns = SchLibrarySymbolColumns();
    // The first column leaves room for its title and the sort arrow, which the header draws after the title
    int widths[] = { 135, 105 };

    for( size_t ii = 0; ii < columns.size(); ++ii )
        m_symbolList->InsertColumn( static_cast<long>( ii ), columns[ii], wxLIST_FORMAT_LEFT, FromDIP( widths[ii] ) );

    m_sortIndicator = std::make_unique<LIST_SORT_INDICATOR>( m_symbolList );
    m_sortIndicator->Show( static_cast<int>( m_sortColumn ), m_isSortAscending );
    m_symbolList->SetMinSize( wxSize( -1, FromDIP( 60 ) ) );
    outer->Add( m_symbolList, 1, wxEXPAND | wxALL, 4 );

    LIBRARY_ACTIONS actions;
    actions.namePrefix = wxS( "SchLibrary" );
    actions.placeAction = { _( "Place the symbol in the schematic editor" ),
                            [this]()
                            {
                                PlaceSelected();
                            },
                            [this]()
                            {
                                return canPlace();
                            } };
    actions.addAction = { _( "Add a new symbol to this library" ),
                          [this]()
                          {
                              AddSymbol();
                          },
                          [this]()
                          {
                              return !m_library.IsEmpty();
                          } };
    actions.deleteAction = { _( "Delete the symbol from this library" ),
                             [this]()
                             {
                                 DeleteSelected();
                             },
                             [this]()
                             {
                                 return hasSelection();
                             } };
    actions.editAction = { _( "Edit the properties of the symbol" ),
                           [this]()
                           {
                               EditSelected();
                           },
                           [this]()
                           {
                               return hasSelection();
                           } };
    wxBoxSizer* actionRow = BuildLibraryActionButtons( this, actions );
    outer->Add( actionRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    SetSizer( outer );

    m_symbolList->Bind( wxEVT_LIST_ITEM_SELECTED, &PANEL_SCH_LIBRARY::onSymbolSelected, this );
    m_symbolList->Bind( wxEVT_LIST_ITEM_ACTIVATED, &PANEL_SCH_LIBRARY::onSymbolActivated, this );
    m_symbolList->Bind( wxEVT_LIST_COL_CLICK, &PANEL_SCH_LIBRARY::onColumnClicked, this );
    m_maskBox->Bind( wxEVT_TEXT,
                     [this]( wxCommandEvent& )
                     {
                         applyMaskAndSort();
                     } );
    m_maskBox->Bind( wxEVT_COMBOBOX,
                     [this]( wxCommandEvent& )
                     {
                         applyMaskAndSort();
                     } );
    m_maskBox->Bind( wxEVT_TEXT_ENTER,
                     [this]( wxCommandEvent& )
                     {
                         rememberMask();
                         applyMaskAndSort();
                     } );
    m_maskClearButton->Bind( wxEVT_BUTTON,
                             [this]( wxCommandEvent& )
                             {
                                 SetMask( wxS( "*" ) );
                             } );

    updateButtons();
}


void PANEL_SCH_LIBRARY::ReloadLibrary()
{
    if( !m_host )
        return;

    std::vector<const LIB_SYMBOL*> symbols;

    m_libraryRevision.reset();

    if( !m_library.IsEmpty() && m_host->LibraryExists( m_library ) )
    {
        // Read before the symbols, so a change while they are read is found at the next follow, never missed
        m_libraryRevision = m_host->LibraryRevision( m_library );

        // The library manager's symbols include the ones edited and not yet saved
        symbols = m_host->LibrarySymbols( m_library );
    }

    m_libraryRows = SchLibrarySymbolRows( symbols );
    applyMaskAndSort();
}


void PANEL_SCH_LIBRARY::applyMaskAndSort()
{
    m_rows = FilterSchLibraryRows( m_libraryRows, m_maskBox->GetValue() );
    SortSchLibraryRows( m_rows, m_sortColumn, m_isSortAscending );
    rebuildList();
}


void PANEL_SCH_LIBRARY::SetMask( const wxString& aMask )
{
    m_maskBox->ChangeValue( aMask );
    applyMaskAndSort();
}


void PANEL_SCH_LIBRARY::rememberMask()
{
    static const unsigned MASKS_REMEMBERED = 10;

    wxString mask = m_maskBox->GetValue();
    mask.Trim().Trim( false );

    if( mask.IsEmpty() || mask == wxS( "*" ) )
        return;

    int existing = m_maskBox->FindString( mask, true );

    if( existing != wxNOT_FOUND )
        m_maskBox->Delete( static_cast<unsigned>( existing ) );

    m_maskBox->Insert( mask, 0 );

    while( m_maskBox->GetCount() > MASKS_REMEMBERED )
        m_maskBox->Delete( m_maskBox->GetCount() - 1 );

    m_maskBox->ChangeValue( mask );
}


void PANEL_SCH_LIBRARY::SortBy( SCH_LIBRARY_COLUMN aColumn, bool aIsAscending )
{
    m_sortColumn = aColumn;
    m_isSortAscending = aIsAscending;
    m_sortIndicator->Show( static_cast<int>( aColumn ), aIsAscending );
    applyMaskAndSort();
}


void PANEL_SCH_LIBRARY::onColumnClicked( wxListEvent& aEvent )
{
    SCH_LIBRARY_COLUMN column =
            aEvent.GetColumn() == 1 ? SCH_LIBRARY_COLUMN::DESCRIPTION : SCH_LIBRARY_COLUMN::DESIGN_ITEM_ID;

    // The same header again turns the order round; another starts it ascending
    SortBy( column, column == m_sortColumn ? !m_isSortAscending : true );
}


void PANEL_SCH_LIBRARY::rebuildList()
{
    m_symbolList->SetItemCount( static_cast<long>( m_rows.size() ) );
    m_symbolList->Refresh();

    // Keep the chosen symbol chosen when it is still listed
    m_isSyncing = true;

    ClearListSelection( m_symbolList );

    bool isListed = false;

    for( size_t ii = 0; ii < m_rows.size(); ++ii )
    {
        if( m_rows[ii].m_designItemId == m_selectedName )
        {
            SelectListRow( m_symbolList, static_cast<long>( ii ) );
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
            SelectListRow( m_symbolList, static_cast<long>( ii ) );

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
    // Detached, the list may still report a choice as it is cleared or destroyed
    if( m_isSyncing || !m_host )
        return;

    long index = aEvent.GetIndex();

    if( index < 0 || index >= static_cast<long>( m_rows.size() ) )
        return;

    m_selectedName = m_rows[index].m_designItemId;

    // The library tree follows, so the editor's own Delete, Properties and the like act on the same symbol
    m_isSyncing = true;
    m_host->SelectInLibraryTree( LIB_ID( m_library, m_selectedName ) );
    m_isSyncing = false;

    updateButtons();
}


void PANEL_SCH_LIBRARY::onSymbolActivated( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    if( index < 0 || index >= static_cast<long>( m_rows.size() ) )
        return;

    m_selectedName = m_rows[index].m_designItemId;
    ShowSelectedProperties();
}


void PANEL_SCH_LIBRARY::ShowSelectedProperties()
{
    // False when detached
    if( !loadSelected() )
        return;

    // With nothing selected on the canvas, the Properties panel shows the symbol itself
    m_host->RunAction( ACTIONS::selectionClear );
    m_host->ShowPropertiesPanel();
}


bool PANEL_SCH_LIBRARY::loadSelected()
{
    if( !m_host || m_selectedName.IsEmpty() || m_library.IsEmpty() )
        return false;

    LIB_ID wanted( m_library, m_selectedName );

    if( m_host->IsEditing( wanted ) )
        return true;

    return m_host->LoadSymbol( wanted );
}


void PANEL_SCH_LIBRARY::FollowEditor()
{
    if( !m_host )
        return;

    LIB_ID   target = m_host->TargetLibId();
    wxString nickname = target.GetLibNickname().wx_str();
    wxString name = target.GetLibItemName().wx_str();

    if( LibraryFollowStep( m_library, m_selectedName, nickname, name ) == LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY )
    {
        m_library = nickname;
        m_selectedName = name;
        ReloadLibrary(); // which brings the buttons up to date
        return;
    }

    // A symbol added, deleted, renamed or described anew, wherever it was done, changes the library's revision (#864)
    if( !m_library.IsEmpty() && m_host->LibraryExists( m_library )
        && m_host->LibraryRevision( m_library ) != m_libraryRevision )
    {
        ReloadLibrary();
    }

    // The reload may have dropped the chosen symbol, so the step is asked again
    if( LibraryFollowStep( m_library, m_selectedName, nickname, name ) == LIBRARY_FOLLOW_STEP::SELECT_ITEM )
    {
        m_isSyncing = true;
        SelectSymbol( name );
        m_isSyncing = false;
    }

    updateButtons();
}


bool PANEL_SCH_LIBRARY::canPlace() const
{
    // With no schematic editor open, Place opens one (openSchematicEditor)
    return hasSelection();
}


void PANEL_SCH_LIBRARY::updateButtons()
{
    UpdateWindowUI( wxUPDATE_UI_RECURSE );
}


void PANEL_SCH_LIBRARY::PlaceSelected()
{
    // Add Symbol to Schematic places the symbol on the canvas, in the unit and body style shown (loadSelected is
    // false when detached)
    if( loadSelected() && m_host->OpenSchematicEditor() )
        m_host->RunAction( SCH_ACTIONS::addSymbolToSchematic );
}


void PANEL_SCH_LIBRARY::AddSymbol()
{
    if( !m_host || m_library.IsEmpty() )
        return;

    // The new-symbol command makes it in the library the tree has selected
    m_host->SelectInLibraryTree( LIB_ID( m_library, wxEmptyString ) );
    m_host->RunAction( SCH_ACTIONS::newSymbol );
}


void PANEL_SCH_LIBRARY::DeleteSelected()
{
    if( !m_host || m_selectedName.IsEmpty() )
        return;

    // Altium's "Confirm" box, Yes and No
    if( !m_host->IsDeleteConfirmed( m_selectedName, m_library ) )
        return;

    // The editor's Delete Symbol acts on the tree's selection, and keeps the library unsaved until it is saved
    m_host->SelectInLibraryTree( LIB_ID( m_library, m_selectedName ) );
    m_host->RunAction( SCH_ACTIONS::deleteSymbol );
    ReloadLibrary();
}


void PANEL_SCH_LIBRARY::EditSelected()
{
    // False when detached
    if( loadSelected() )
        m_host->RunAction( SCH_ACTIONS::symbolProperties );
}
