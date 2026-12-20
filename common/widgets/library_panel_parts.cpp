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

#include <widgets/library_panel_parts.h>

#include <wx/button.h>
#include <wx/event.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>


LIBRARY_FOLLOW_STEP LibraryFollowStep( const wxString& aShownLibrary, const wxString& aChosenItem,
                                       const wxString& aTargetLibrary, const wxString& aTargetItem )
{
    if( aTargetLibrary != aShownLibrary )
        return LIBRARY_FOLLOW_STEP::SWITCH_LIBRARY;

    if( !aTargetItem.IsEmpty() && aTargetItem != aChosenItem )
        return LIBRARY_FOLLOW_STEP::SELECT_ITEM;

    return LIBRARY_FOLLOW_STEP::NONE;
}


namespace
{
wxButton* actionButton( wxWindow* aParent, const wxString& aLabel, const wxString& aName,
                        const LIBRARY_ACTION& aAction )
{
    wxButton* button = new wxButton( aParent, wxID_ANY, aLabel, wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    button->SetName( aName );
    button->SetToolTip( aAction.toolTip );

    button->Bind( wxEVT_BUTTON,
                  [run = aAction.run]( wxCommandEvent& )
                  {
                      run();
                  } );

    // The state comes from UpdateUI, which sees the panel's choice and the editors as they are
    button->Bind( wxEVT_UPDATE_UI,
                  [isEnabled = aAction.isEnabled]( wxUpdateUIEvent& aEvent )
                  {
                      aEvent.Enable( isEnabled() );
                  } );

    return button;
}
} // namespace


wxBoxSizer* BuildLibraryActionButtons( wxWindow* aParent, const LIBRARY_ACTIONS& aActions )
{
    wxBoxSizer* row = new wxBoxSizer( wxHORIZONTAL );

    wxButton* place = actionButton( aParent, _( "Place" ), aActions.namePrefix + wxS( "Place" ), aActions.placeAction );
    wxButton* add = actionButton( aParent, _( "Add" ), aActions.namePrefix + wxS( "Add" ), aActions.addAction );
    wxButton* remove =
            actionButton( aParent, _( "Delete" ), aActions.namePrefix + wxS( "Delete" ), aActions.deleteAction );
    wxButton* edit = actionButton( aParent, _( "Edit" ), aActions.namePrefix + wxS( "Edit" ), aActions.editAction );

    row->Add( place, 1, wxRIGHT, 4 );
    row->Add( add, 1, wxRIGHT, 4 );
    row->Add( remove, 1, wxRIGHT, 4 );
    row->Add( edit, 1 );

    return row;
}


void SelectListRow( wxListCtrl* aList, long aIndex )
{
    aList->SetItemState( aIndex, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                         wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED );
    aList->EnsureVisible( aIndex );
}


void ClearListSelection( wxListCtrl* aList )
{
    for( long item = aList->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED ); item >= 0;
         item = aList->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED ) )
    {
        aList->SetItemState( item, 0, wxLIST_STATE_SELECTED );
    }
}
