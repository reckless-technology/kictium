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

#include "panel_pcb_library.h"

#include <algorithm>
#include <functional>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/event.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/tglbtn.h>
#include <wx/settings.h>

#include <board_item.h>
#include <footprint.h>
#include <tool/actions.h>
#include <tools/pcb_actions.h>
#include <widgets/footprint_preview_widget.h>
#include <widgets/library_panel_parts.h>

#include "pcb_library_panel_host.h"


/// A list of the footprints, drawn from the panel's rows as it scrolls, so a library of thousands costs no more to show
/// than a library of ten.
class PCB_LIBRARY_LIST : public wxListCtrl
{
public:
    using ROW_SOURCE = std::function<bool( long aIndex, PCB_LIBRARY_FOOTPRINT_ROW& aRow, bool& aMatches )>;

    PCB_LIBRARY_LIST( wxWindow* aParent, const ROW_SOURCE& aSource ) :
            wxListCtrl( aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                        wxLC_REPORT | wxLC_VIRTUAL | wxLC_SINGLE_SEL | wxBORDER_SUNKEN ),
            m_source( aSource )
    {
    }

    wxString OnGetItemText( long aItem, long aColumn ) const override
    {
        PCB_LIBRARY_FOOTPRINT_ROW row;
        bool                      matches = true;

        if( !m_source( aItem, row, matches ) )
            return wxEmptyString;

        switch( aColumn )
        {
        case 0: return row.m_name;
        case 1: return wxString::Format( wxS( "%d" ), row.m_padCount );
        case 2: return wxString::Format( wxS( "%d" ), row.m_primitiveCount );
        default: return wxEmptyString;
        }
    }

    wxItemAttr* OnGetItemAttr( long aItem ) const override
    {
        PCB_LIBRARY_FOOTPRINT_ROW row;
        bool                      matches = true;

        // A footprint the Mask does not match is greyed (a difference in lightness, not in hue)
        if( m_source( aItem, row, matches ) && !matches )
        {
            m_greyed.SetTextColour( wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );
            return &m_greyed;
        }

        return nullptr;
    }

private:
    ROW_SOURCE         m_source;
    mutable wxItemAttr m_greyed;
};


PANEL_PCB_LIBRARY::PANEL_PCB_LIBRARY( wxWindow* aParent, PCB_LIBRARY_PANEL_HOST& aHost ) :
        wxPanel( aParent ),
        m_host( &aHost ),
        m_maskMode( MASK_MODE::NORMAL ),
        m_maskBox( nullptr ),
        m_modeChoice( nullptr ),
        m_selectBox( nullptr ),
        m_zoomBox( nullptr ),
        m_clearExistingBox( nullptr ),
        m_magnifyButton( nullptr ),
        m_footprintList( nullptr ),
        m_primitiveList( nullptr ),
        m_preview( nullptr ),
        m_isSyncing( false )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    // Mask, then Apply, Clear and Magnify
    wxBoxSizer* maskRow = new wxBoxSizer( wxHORIZONTAL );
    maskRow->Add( new wxStaticText( this, wxID_ANY, _( "Mask" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4 );
    m_maskBox = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER );
    m_maskBox->SetName( wxS( "PcbLibraryMask" ) );
    m_maskBox->SetToolTip( _( "List only the footprints whose name matches. * stands for any run of characters and ? "
                              "for one." ) );
    maskRow->Add( m_maskBox, 1, wxALIGN_CENTER_VERTICAL );
    outer->Add( maskRow, 0, wxEXPAND | wxALL, 4 );

    wxBoxSizer* buttonRow = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   applyButton =
            new wxButton( this, wxID_ANY, _( "Apply" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    wxButton* clearButton =
            new wxButton( this, wxID_ANY, _( "Clear" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_magnifyButton =
            new wxToggleButton( this, wxID_ANY, _( "Magnify" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_magnifyButton->SetToolTip( _( "Show the preview at twice its height" ) );
    applyButton->SetName( wxS( "PcbLibraryApply" ) );
    clearButton->SetName( wxS( "PcbLibraryClear" ) );
    m_magnifyButton->SetName( wxS( "PcbLibraryMagnify" ) );
    buttonRow->Add( applyButton, 1, wxRIGHT, 4 );
    buttonRow->Add( clearButton, 1, wxRIGHT, 4 );
    buttonRow->Add( m_magnifyButton, 1 );
    outer->Add( buttonRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    // The mode, then Select, Zoom and Clear Existing
    wxWrapSizer* modeRow = new wxWrapSizer( wxHORIZONTAL );
    wxString     modes[] = { _( "Normal" ), _( "Mask" ) };
    m_modeChoice = new wxChoice( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 2, modes );
    m_modeChoice->SetSelection( 0 );
    m_modeChoice->SetName( wxS( "PcbLibraryMode" ) );
    m_modeChoice->SetToolTip( _( "Normal lists only the footprints that match the mask; Mask lists them all and greys "
                                 "the others." ) );
    modeRow->Add( m_modeChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4 );
    m_selectBox = new wxCheckBox( this, wxID_ANY, _( "Select" ) );
    m_zoomBox = new wxCheckBox( this, wxID_ANY, _( "Zoom" ) );
    m_clearExistingBox = new wxCheckBox( this, wxID_ANY, _( "Clear Existing" ) );
    m_selectBox->SetValue( true );
    m_clearExistingBox->SetValue( true );
    m_selectBox->SetToolTip( _( "Choosing a primitive selects it on the canvas" ) );
    m_zoomBox->SetToolTip( _( "Choosing a primitive zooms the canvas to it" ) );
    m_clearExistingBox->SetToolTip( _( "Choosing a primitive first clears the selection" ) );
    m_selectBox->SetName( wxS( "PcbLibrarySelect" ) );
    m_zoomBox->SetName( wxS( "PcbLibraryZoom" ) );
    m_clearExistingBox->SetName( wxS( "PcbLibraryClearExisting" ) );
    modeRow->Add( m_selectBox, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4 );
    modeRow->Add( m_zoomBox, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4 );
    modeRow->Add( m_clearExistingBox, 0, wxALIGN_CENTER_VERTICAL | wxBOTTOM, 4 );
    outer->Add( modeRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    // Footprints
    outer->Add( new wxStaticText( this, wxID_ANY, _( "Footprints" ) ), 0, wxLEFT | wxRIGHT, 4 );

    m_footprintList = new PCB_LIBRARY_LIST( this,
                                            [this]( long aIndex, PCB_LIBRARY_FOOTPRINT_ROW& aRow, bool& aMatches )
                                            {
                                                if( aIndex < 0 || aIndex >= static_cast<long>( m_shown.size() ) )
                                                    return false;

                                                aRow = m_allRows[m_shown[aIndex]];
                                                aMatches = PcbLibraryMaskMatches( m_mask, aRow.m_name );
                                                return true;
                                            } );
    m_footprintList->SetName( wxS( "PcbLibraryFootprints" ) );

    std::vector<wxString> columns = PcbLibraryFootprintColumns();
    int                   widths[] = { 105, 45, 80 };

    for( size_t ii = 0; ii < columns.size(); ++ii )
        m_footprintList->InsertColumn( static_cast<long>( ii ), columns[ii], wxLIST_FORMAT_LEFT, widths[ii] );

    m_footprintList->SetMinSize( wxSize( -1, FromDIP( 60 ) ) );
    outer->Add( m_footprintList, 3, wxEXPAND | wxALL, 4 );

    // Place also needs the board editor open, which nothing tells the panel, so the states come from UpdateUI
    LIBRARY_ACTIONS actions;
    actions.namePrefix = wxS( "PcbLibrary" );
    actions.placeAction = { _( "Place the footprint in the board editor" ),
                            [this]()
                            {
                                PlaceSelected();
                            },
                            [this]()
                            {
                                return canPlace();
                            } };
    actions.addAction = { _( "Add a new, empty footprint to this library" ),
                          [this]()
                          {
                              AddFootprint();
                          },
                          [this]()
                          {
                              return !m_library.IsEmpty();
                          } };
    actions.deleteAction = { _( "Delete the footprint from this library" ),
                             [this]()
                             {
                                 DeleteSelected();
                             },
                             [this]()
                             {
                                 return hasSelection();
                             } };
    actions.editAction = { _( "Edit the properties of the footprint" ),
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

    // Footprint Primitives
    outer->Add( new wxStaticText( this, wxID_ANY, _( "Footprint Primitives" ) ), 0, wxLEFT | wxRIGHT, 4 );

    m_primitiveList = new wxListCtrl( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                      wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SUNKEN );
    m_primitiveList->SetName( wxS( "PcbLibraryPrimitives" ) );

    std::vector<wxString> primitiveColumns = PcbLibraryPrimitiveColumns();
    int                   primitiveWidths[] = { 55, 45, 65, 65, 80 };

    for( size_t ii = 0; ii < primitiveColumns.size(); ++ii )
    {
        m_primitiveList->InsertColumn( static_cast<long>( ii ), primitiveColumns[ii], wxLIST_FORMAT_LEFT,
                                       primitiveWidths[ii] );
    }

    m_primitiveList->SetMinSize( wxSize( -1, FromDIP( 60 ) ) );
    outer->Add( m_primitiveList, 2, wxEXPAND | wxALL, 4 );

    // The preview
    m_preview = m_host->CreatePreview( this );

    if( m_preview )
    {
        m_preview->SetMinSize( wxSize( -1, FromDIP( 90 ) ) );
        outer->Add( m_preview, 2, wxEXPAND | wxALL, 4 );
    }

    SetSizer( outer );

    applyButton->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           applyMask();
                       } );
    clearButton->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           m_maskBox->Clear();
                           applyMask();
                       } );
    m_maskBox->Bind( wxEVT_TEXT_ENTER,
                     [this]( wxCommandEvent& )
                     {
                         applyMask();
                     } );
    m_modeChoice->Bind( wxEVT_CHOICE,
                        [this]( wxCommandEvent& )
                        {
                            applyMask();
                        } );
    m_magnifyButton->Bind( wxEVT_TOGGLEBUTTON, &PANEL_PCB_LIBRARY::onMagnify, this );
    m_footprintList->Bind( wxEVT_LIST_ITEM_SELECTED, &PANEL_PCB_LIBRARY::onFootprintSelected, this );
    m_footprintList->Bind( wxEVT_LIST_ITEM_ACTIVATED, &PANEL_PCB_LIBRARY::onFootprintActivated, this );
    m_primitiveList->Bind( wxEVT_LIST_ITEM_SELECTED, &PANEL_PCB_LIBRARY::onPrimitiveSelected, this );

    updateButtons();
}


std::vector<PCB_LIBRARY_FOOTPRINT_ROW> PANEL_PCB_LIBRARY::GetShownFootprints() const
{
    std::vector<PCB_LIBRARY_FOOTPRINT_ROW> rows;

    for( int index : m_shown )
        rows.push_back( m_allRows[index] );

    return rows;
}


wxString PANEL_PCB_LIBRARY::GetSelectedFootprintName() const
{
    return m_selectedName;
}


void PANEL_PCB_LIBRARY::SetMask( const wxString& aMask, MASK_MODE aMode )
{
    m_maskBox->ChangeValue( aMask );
    m_modeChoice->SetSelection( static_cast<int>( aMode ) );
    applyMask();
}


void PANEL_PCB_LIBRARY::applyMask()
{
    m_mask = m_maskBox->GetValue();
    m_maskMode = static_cast<MASK_MODE>( m_modeChoice->GetSelection() );

    rebuildFootprintList();
}


void PANEL_PCB_LIBRARY::ReloadLibrary()
{
    if( !m_host )
        return;

    m_allRows.clear();
    m_libraryRevision.reset();

    if( !m_library.IsEmpty() )
    {
        // Read before the footprints, so a change while they are read is found at the next follow, never missed
        m_libraryRevision = m_host->LibraryRevision( m_library );

        // The host gives none for a library it cannot read
        for( const FOOTPRINT* footprint : m_host->LibraryFootprints( m_library ) )
        {
            if( footprint )
                m_allRows.push_back( PcbLibraryFootprintRow( *footprint ) );
        }
    }

    std::sort( m_allRows.begin(), m_allRows.end(),
               []( const PCB_LIBRARY_FOOTPRINT_ROW& aLeft, const PCB_LIBRARY_FOOTPRINT_ROW& aRight )
               {
                   return aLeft.m_name.CmpNoCase( aRight.m_name ) < 0;
               } );

    rebuildFootprintList();
}


void PANEL_PCB_LIBRARY::rebuildFootprintList()
{
    m_shown.clear();

    for( size_t ii = 0; ii < m_allRows.size(); ++ii )
    {
        if( m_maskMode == MASK_MODE::MASK || PcbLibraryMaskMatches( m_mask, m_allRows[ii].m_name ) )
            m_shown.push_back( static_cast<int>( ii ) );
    }

    m_footprintList->SetItemCount( static_cast<long>( m_shown.size() ) );
    m_footprintList->Refresh();

    // Keep the chosen footprint chosen when it is still listed
    m_isSyncing = true;

    ClearListSelection( m_footprintList );

    bool isListed = false;

    for( size_t ii = 0; ii < m_shown.size(); ++ii )
    {
        if( m_allRows[m_shown[ii]].m_name == m_selectedName )
        {
            SelectListRow( m_footprintList, static_cast<long>( ii ) );
            isListed = true;
        }
    }

    // A footprint the Mask hides is no longer chosen, so Place, Delete and Edit never act on one the list does not
    // show (#863). In Mask mode every footprint is listed, the unmatched ones grayed, so the choice stays.
    if( !isListed )
        m_selectedName.clear();

    m_isSyncing = false;

    rebuildPrimitiveList();
    updateButtons();
}


std::vector<PCB_LIBRARY_PRIMITIVE_ROW> PANEL_PCB_LIBRARY::currentPrimitiveRows() const
{
    if( !m_host || m_selectedName.IsEmpty() || m_library.IsEmpty() )
        return {};

    // The footprint the editor has open is listed as it stands, with edits not yet saved
    if( const FOOTPRINT* loaded = m_host->EditedFootprint() )
    {
        LIB_ID loadedId = m_host->EditedFootprintId();

        if( loadedId.GetLibNickname().wx_str() == m_library && loadedId.GetLibItemName().wx_str() == m_selectedName )
            return PcbLibraryPrimitiveRows( *loaded );
    }

    // The host gives none for a footprint it cannot read
    if( std::unique_ptr<FOOTPRINT> footprint = m_host->LoadLibraryFootprint( m_library, m_selectedName ) )
        return PcbLibraryPrimitiveRows( *footprint );

    return {};
}


static bool samePrimitiveRows( const std::vector<PCB_LIBRARY_PRIMITIVE_ROW>& aLeft,
                               const std::vector<PCB_LIBRARY_PRIMITIVE_ROW>& aRight )
{
    if( aLeft.size() != aRight.size() )
        return false;

    for( size_t ii = 0; ii < aLeft.size(); ++ii )
    {
        if( aLeft[ii].m_uuid != aRight[ii].m_uuid || aLeft[ii].m_type != aRight[ii].m_type
            || aLeft[ii].m_name != aRight[ii].m_name || aLeft[ii].m_xSize != aRight[ii].m_xSize
            || aLeft[ii].m_ySize != aRight[ii].m_ySize || aLeft[ii].m_layer != aRight[ii].m_layer )
        {
            return false;
        }
    }

    return true;
}


void PANEL_PCB_LIBRARY::rebuildPrimitiveList()
{
    m_primitiveRows = currentPrimitiveRows();

    m_primitiveList->Freeze();
    m_primitiveList->DeleteAllItems();

    for( size_t ii = 0; ii < m_primitiveRows.size(); ++ii )
    {
        const PCB_LIBRARY_PRIMITIVE_ROW& row = m_primitiveRows[ii];
        long                             item = m_primitiveList->InsertItem( static_cast<long>( ii ), row.m_type );

        m_primitiveList->SetItem( item, 1, row.m_name );
        m_primitiveList->SetItem( item, 2, m_host->LengthText( row.m_xSize ) );
        m_primitiveList->SetItem( item, 3, m_host->LengthText( row.m_ySize ) );
        m_primitiveList->SetItem( item, 4, row.m_layer );
    }

    m_primitiveList->Thaw();

    showPreview();
}


void PANEL_PCB_LIBRARY::showPreview()
{
    if( !m_preview || !m_preview->IsInitialized() )
        return;

    if( m_selectedName.IsEmpty() || m_library.IsEmpty() )
    {
        m_preview->ClearStatus();
        return;
    }

    m_preview->DisplayFootprint( LIB_ID( m_library, m_selectedName ) );
}


bool PANEL_PCB_LIBRARY::SelectFootprint( const wxString& aName )
{
    for( size_t ii = 0; ii < m_shown.size(); ++ii )
    {
        if( m_allRows[m_shown[ii]].m_name == aName )
        {
            SelectListRow( m_footprintList, static_cast<long>( ii ) );

            // The list reports a selection it did not make itself as an event; if none came, take it here
            if( m_selectedName != aName )
            {
                m_selectedName = aName;
                rebuildPrimitiveList();
                updateButtons();
            }

            return true;
        }
    }

    return false;
}


void PANEL_PCB_LIBRARY::onFootprintSelected( wxListEvent& aEvent )
{
    // Detached, the list may still report a choice as it is cleared or destroyed
    if( m_isSyncing || !m_host )
        return;

    long index = aEvent.GetIndex();

    if( index < 0 || index >= static_cast<long>( m_shown.size() ) )
        return;

    m_selectedName = m_allRows[m_shown[index]].m_name;

    // The library tree follows, so the editor's own Delete, Properties and the like act on the same footprint
    m_isSyncing = true;
    m_host->SelectInLibraryTree( LIB_ID( m_library, m_selectedName ) );
    m_isSyncing = false;

    rebuildPrimitiveList();
    updateButtons();
}


void PANEL_PCB_LIBRARY::onFootprintActivated( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    if( !m_host || index < 0 || index >= static_cast<long>( m_shown.size() ) )
        return;

    m_host->LoadFootprint( LIB_ID( m_library, m_allRows[m_shown[index]].m_name ) );
}


void PANEL_PCB_LIBRARY::onPrimitiveSelected( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    if( m_isSyncing || !m_host || index < 0 || index >= static_cast<long>( m_primitiveRows.size() ) )
        return;

    if( !m_selectBox->GetValue() && !m_zoomBox->GetValue() )
        return;

    // The canvas has the footprint being edited: open the chosen one there first
    LIB_ID wanted( m_library, m_selectedName );

    if( m_host->EditedFootprintId() != wanted )
        m_host->LoadFootprint( wanted );

    BOARD_ITEM* item = m_host->ResolveEditedItem( m_primitiveRows[index].m_uuid );

    if( !item )
        return;

    if( m_clearExistingBox->GetValue() )
        m_host->RunAction( ACTIONS::selectionClear );

    if( m_selectBox->GetValue() )
        m_host->RunActionOnItem( ACTIONS::selectItem, item );

    if( m_zoomBox->GetValue() )
    {
        if( !m_selectBox->GetValue() )
            m_host->RunActionOnItem( ACTIONS::selectItem, item );

        m_host->RunAction( ACTIONS::zoomFitSelection );
    }
}


void PANEL_PCB_LIBRARY::onMagnify( wxCommandEvent& aEvent )
{
    // A host may give no preview (a test's), and then Magnify has nothing to enlarge
    if( !m_preview )
        return;

    m_preview->SetMinSize( wxSize( -1, FromDIP( aEvent.IsChecked() ? 180 : 90 ) ) );
    Layout();
}


void PANEL_PCB_LIBRARY::FollowEditor()
{
    if( !m_host )
        return;

    LIB_ID              target = m_host->TargetFootprintId();
    wxString            nickname = target.GetLibNickname().wx_str();
    wxString            name = target.GetLibItemName().wx_str();
    LIBRARY_FOLLOW_STEP step = LibraryFollowStep( m_library, m_selectedName, nickname, name );

    if( step == LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY )
    {
        m_library = nickname;
        m_selectedName = name;
        ReloadLibrary();

        if( !m_selectedName.IsEmpty() )
            SelectFootprint( m_selectedName );

        updateButtons();
        return;
    }

    // A footprint saved, added, deleted or renamed, or the library changed on disk, wherever it was done, changes the
    // library's revision (#864). The reload may drop the chosen footprint, so the step is asked again
    if( !m_library.IsEmpty() && m_host->LibraryRevision( m_library ) != m_libraryRevision )
    {
        ReloadLibrary();
        step = LibraryFollowStep( m_library, m_selectedName, nickname, name );
    }

    if( step == LIBRARY_FOLLOW_STEP::SELECT_ITEM )
    {
        m_isSyncing = true;
        SelectFootprint( name );
        m_isSyncing = false;
    }
    else if( !m_selectedName.IsEmpty() )
    {
        // An edit to the footprint that is open shows in its list at once
        std::vector<PCB_LIBRARY_PRIMITIVE_ROW> rows = currentPrimitiveRows();

        if( !samePrimitiveRows( rows, m_primitiveRows ) )
            rebuildPrimitiveList();
    }

    updateButtons();
}


bool PANEL_PCB_LIBRARY::canPlace() const
{
    return m_host && hasSelection() && m_host->IsBoardEditorOpen();
}


void PANEL_PCB_LIBRARY::updateButtons()
{
    UpdateWindowUI( wxUPDATE_UI_RECURSE );
}


void PANEL_PCB_LIBRARY::PlaceSelected()
{
    if( !m_host || m_selectedName.IsEmpty() )
        return;

    m_host->LoadFootprint( LIB_ID( m_library, m_selectedName ) );
    m_host->RunAction( PCB_ACTIONS::saveFpToBoard );
}


void PANEL_PCB_LIBRARY::AddFootprint()
{
    if( !m_host || m_library.IsEmpty() )
        return;

    // The new-footprint command makes it in the library the tree has selected
    m_host->SelectInLibraryTree( LIB_ID( m_library, wxEmptyString ) );
    m_host->RunAction( PCB_ACTIONS::newFootprint );
}


void PANEL_PCB_LIBRARY::DeleteSelected()
{
    if( !m_host || m_selectedName.IsEmpty() )
        return;

    LIB_ID id( m_library, m_selectedName );

    // The host asks the user first
    if( m_host->DeleteFromLibrary( id ) )
    {
        m_host->CloseFootprintTab( id );
        m_selectedName.clear();
        m_host->SyncLibraryTree();
        ReloadLibrary();
    }
}


void PANEL_PCB_LIBRARY::EditSelected()
{
    if( !m_host || m_selectedName.IsEmpty() )
        return;

    LIB_ID id( m_library, m_selectedName );

    if( m_host->EditedFootprintId() != id )
        m_host->LoadFootprint( id );

    m_host->RunAction( PCB_ACTIONS::footprintProperties );
}
