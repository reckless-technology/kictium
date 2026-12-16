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
#include "dialog_destination_library.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/treelist.h>


namespace
{
/// The index of a library row is kept as the item's data, one more than it so that the root's null data reads as none
class LIBRARY_INDEX : public wxClientData
{
public:
    explicit LIBRARY_INDEX( size_t aIndex ) :
            m_index( aIndex )
    {
    }

    size_t m_index;
};
} // namespace


DIALOG_DESTINATION_LIBRARY::DIALOG_DESTINATION_LIBRARY( wxWindow*                               aParent,
                                                        const std::vector<DESTINATION_LIBRARY>& aLibraries ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Destination Library" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_libraries( aLibraries ),
        m_tree( nullptr ),
        m_okButton( nullptr )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    m_tree = new wxTreeListCtrl( this, wxID_ANY, wxDefaultPosition, FromDIP( wxSize( 620, 300 ) ),
                                 wxTL_SINGLE | wxTL_DEFAULT_STYLE );
    m_tree->SetName( wxS( "DestinationLibraryTree" ) );

    // The name column holds its heading row whole, with the room the expander and the indent take; a fixed width
    // when that is enough, so the path column starts in the same place from run to run
    wxString heading = _( "Schematic Library Documents" );
    int      nameWidth = std::max( FromDIP( 260 ), m_tree->GetTextExtent( heading ).x + FromDIP( 56 ) );
    m_tree->AppendColumn( _( "Document Name" ), nameWidth );
    m_tree->AppendColumn( _( "Document Path" ), FromDIP( 340 ) );

    wxTreeListItem documents = m_tree->AppendItem( m_tree->GetRootItem(), heading );

    for( size_t ii = 0; ii < m_libraries.size(); ++ii )
    {
        wxTreeListItem item = m_tree->AppendItem( documents, m_libraries[ii].m_name, -1, -1, new LIBRARY_INDEX( ii ) );
        m_tree->SetItemText( item, 1, m_libraries[ii].m_path );
    }

    m_tree->Expand( documents );
    outer->Add( m_tree, 1, wxEXPAND | wxALL, 10 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    m_okButton = new wxButton( this, wxID_OK );
    buttons->AddButton( m_okButton );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    outer->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    // OK waits for a library, as Altium's
    m_okButton->Enable( false );

    m_tree->Bind( wxEVT_TREELIST_SELECTION_CHANGED, &DIALOG_DESTINATION_LIBRARY::onSelectionChanged, this );
    m_tree->Bind( wxEVT_TREELIST_ITEM_ACTIVATED, &DIALOG_DESTINATION_LIBRARY::onItemActivated, this );

    SetSizerAndFit( outer );
    SetupStandardButtons();
    finishDialogSettings();
}


wxString DIALOG_DESTINATION_LIBRARY::GetDestination() const
{
    wxTreeListItem selected = m_tree->GetSelection();

    if( !selected.IsOk() )
        return wxEmptyString;

    const LIBRARY_INDEX* index = static_cast<const LIBRARY_INDEX*>( m_tree->GetItemData( selected ) );

    if( !index || index->m_index >= m_libraries.size() )
        return wxEmptyString;

    return m_libraries[index->m_index].m_name;
}


void DIALOG_DESTINATION_LIBRARY::onSelectionChanged( wxTreeListEvent& aEvent )
{
    m_okButton->Enable( !GetDestination().IsEmpty() );
    aEvent.Skip();
}


void DIALOG_DESTINATION_LIBRARY::onItemActivated( wxTreeListEvent& aEvent )
{
    // A double-click on a library is OK
    if( !GetDestination().IsEmpty() )
        EndModal( wxID_OK );
    else
        aEvent.Skip();
}
