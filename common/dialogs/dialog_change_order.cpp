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

#include <dialogs/dialog_change_order.h>

#include <algorithm>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/ffile.h>
#include <wx/filedlg.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <confirm.h>
#include <i18n_utility.h>
#include <wx/intl.h>

namespace
{
enum MENU_ID
{
    ID_ENABLE_ALL = wxID_HIGHEST + 100,
    ID_DISABLE_ALL,
    ID_ENABLE_SELECTED,
    ID_DISABLE_SELECTED,
    ID_ENABLE_KIND,
    ID_DISABLE_KIND,
    ID_INVERT_SELECTION,
    ID_EXPAND_ALL,
    ID_COLLAPSE_ALL,
    ID_CROSS_PROBE,
    ID_CREATE_REPORT
};


/// What a tree row stands for: one change, or the group of a kind.
class ROW_DATA : public wxClientData
{
public:
    ROW_DATA( ECO_KIND aKind, long aIndex ) :
            m_kind( aKind ),
            m_index( aIndex )
    {
    }

    ECO_KIND m_kind;
    long     m_index; ///< into the list, or -1 for a group
};


wxString actionText( ECO_ACTION aAction )
{
    switch( aAction )
    {
    case ECO_ACTION::ADD: return _( "Add" );
    case ECO_ACTION::REMOVE: return _( "Remove" );
    default: return _( "Modify" );
    }
}


wxString statusText( ECO_STATUS aStatus )
{
    switch( aStatus )
    {
    case ECO_STATUS::OK: return wxString::FromUTF8( "\xE2\x9C\x93" );
    case ECO_STATUS::FAILED: return wxString::FromUTF8( "\xE2\x9C\x97" );
    default: return wxEmptyString;
    }
}
} // namespace


DIALOG_CHANGE_ORDER::DIALOG_CHANGE_ORDER( wxWindow* aParent, const wxString& aTitle, const ECO_CHANGE_ORDER& aOrder,
                                          const CALLBACKS& aCallbacks ) :
        DIALOG_SHIM( aParent, wxID_ANY, aTitle, wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_order( aOrder ),
        m_actions( aCallbacks )
{
    SetName( wxS( "EngineeringChangeOrderDialog" ) );
    buildUi();
    rebuildTree();
    updateButtons();
    SetSize( FromDIP( wxSize( 1300, 620 ) ) );
    Layout();
    stretchMessageColumn();
    Centre();
}


void DIALOG_CHANGE_ORDER::stretchMessageColumn()
{
    // The column widths are those buildUi() gave the other columns: the tree does not report them before it is shown
    const int otherColumnsWidth = FromDIP( 270 + 100 + 240 + 60 + 230 + 60 + 60 );

    // Leave room for a vertical scroll bar and the padding of the columns
    const int available = m_tree->GetClientSize().GetWidth() - otherColumnsWidth - FromDIP( 40 );

    m_tree->SetColumnWidth( m_tree->GetColumnCount() - 1, std::max( available, FromDIP( 120 ) ) );
}


void DIALOG_CHANGE_ORDER::buildUi()
{
    m_tree = new wxTreeListCtrl( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                 wxTL_MULTIPLE | wxTL_CHECKBOX | wxTL_3STATE );
    m_tree->SetName( wxS( "EngineeringChangeOrderTree" ) );

    const int width = FromDIP( 100 );
    m_tree->AppendColumn( _( "Enable" ), FromDIP( 270 ) );
    m_tree->AppendColumn( _( "Action" ), width );
    m_tree->AppendColumn( _( "Affected Object" ), FromDIP( 270 ) );
    m_tree->AppendColumn( _( "In/To" ), FromDIP( 60 ) );
    m_tree->AppendColumn( _( "Affected Document" ), FromDIP( 230 ) );
    m_tree->AppendColumn( _( "Check" ), FromDIP( 60 ), wxALIGN_CENTER );
    m_tree->AppendColumn( _( "Done" ), FromDIP( 60 ), wxALIGN_CENTER );
    m_tree->AppendColumn( _( "Message" ), FromDIP( 300 ) );

    // The last column takes what the others leave, so there is no horizontal scroll bar at any width
    m_tree->Bind( wxEVT_SIZE,
                  [this]( wxSizeEvent& aEvent )
                  {
                      aEvent.Skip();
                      stretchMessageColumn();
                  } );

    m_summary = new wxStaticText( this, wxID_ANY, wxEmptyString );

    m_validateButton = new wxButton( this, wxID_ANY, _( "Validate Changes" ) );
    m_executeButton = new wxButton( this, wxID_ANY, _( "Execute Changes" ) );
    wxButton* reportButton = new wxButton( this, wxID_ANY, _( "Report Changes..." ) );
    m_onlyErrors = new wxCheckBox( this, wxID_ANY, _( "Only Show Errors" ) );
    wxButton* closeButton = new wxButton( this, wxID_CANCEL, _( "Close" ) );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
    buttons->Add( m_validateButton, 0, wxRIGHT, 5 );
    buttons->Add( m_executeButton, 0, wxRIGHT, 5 );
    buttons->Add( reportButton, 0, wxRIGHT, 10 );
    buttons->Add( m_onlyErrors, 0, wxALIGN_CENTER_VERTICAL );
    buttons->AddStretchSpacer();
    buttons->Add( closeButton, 0 );

    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );
    top->Add( m_tree, 1, wxEXPAND | wxALL, 5 );
    top->Add( m_summary, 0, wxLEFT | wxRIGHT, 8 );
    top->Add( buttons, 0, wxEXPAND | wxALL, 5 );
    SetSizer( top );

    m_tree->Bind( wxEVT_TREELIST_ITEM_CHECKED, &DIALOG_CHANGE_ORDER::onItemChecked, this );
    m_tree->Bind( wxEVT_TREELIST_ITEM_CONTEXT_MENU, &DIALOG_CHANGE_ORDER::onContextMenu, this );
    m_tree->Bind( wxEVT_TREELIST_ITEM_ACTIVATED, &DIALOG_CHANGE_ORDER::onItemActivated, this );
    m_validateButton->Bind( wxEVT_BUTTON, &DIALOG_CHANGE_ORDER::onValidate, this );
    m_executeButton->Bind( wxEVT_BUTTON, &DIALOG_CHANGE_ORDER::onExecute, this );
    reportButton->Bind( wxEVT_BUTTON, &DIALOG_CHANGE_ORDER::onReport, this );
    m_onlyErrors->Bind( wxEVT_CHECKBOX, &DIALOG_CHANGE_ORDER::onOnlyErrors, this );
    Bind( wxEVT_MENU, &DIALOG_CHANGE_ORDER::onMenuCommand, this );

    m_validateButton->SetName( wxS( "ValidateChanges" ) );
    m_executeButton->SetName( wxS( "ExecuteChanges" ) );
}


void DIALOG_CHANGE_ORDER::rebuildTree()
{
    m_isRebuilding = true;
    m_tree->DeleteAllItems();

    const bool isOnlyErrors = m_onlyErrors->GetValue();

    for( ECO_KIND kind : m_order.GetKinds() )
    {
        std::vector<size_t> indexes = m_order.GetIndexes( kind );

        if( isOnlyErrors )
        {
            indexes.erase( std::remove_if( indexes.begin(), indexes.end(),
                                           [this]( size_t aIndex )
                                           {
                                               const ECO_CHANGE& change = m_order.GetChanges()[aIndex];
                                               return change.m_check != ECO_STATUS::FAILED
                                                      && change.m_done != ECO_STATUS::FAILED;
                                           } ),
                           indexes.end() );

            if( indexes.empty() )
                continue;
        }

        wxTreeListItem group =
                m_tree->AppendItem( m_tree->GetRootItem(), m_order.GetGroupTitle( kind ), wxTreeListCtrl::NO_IMAGE,
                                    wxTreeListCtrl::NO_IMAGE, new ROW_DATA( kind, -1 ) );
        int enabledCount = 0;

        for( size_t index : indexes )
        {
            const ECO_CHANGE& change = m_order.GetChanges()[index];

            wxTreeListItem item =
                    m_tree->AppendItem( group, wxEmptyString, wxTreeListCtrl::NO_IMAGE, wxTreeListCtrl::NO_IMAGE,
                                        new ROW_DATA( kind, static_cast<long>( index ) ) );
            m_tree->SetItemText( item, 1, actionText( change.m_action ) );
            m_tree->SetItemText( item, 2, change.m_affectedObject );
            m_tree->SetItemText( item, 3, change.m_isIn ? _( "In" ) : _( "To" ) );
            m_tree->SetItemText( item, 4, change.m_affectedDocument );
            m_tree->SetItemText( item, 5, statusText( change.m_check ) );
            m_tree->SetItemText( item, 6, statusText( change.m_done ) );
            m_tree->SetItemText( item, 7, change.m_message );
            m_tree->CheckItem( item, change.m_isEnabled ? wxCHK_CHECKED : wxCHK_UNCHECKED );

            if( change.m_isEnabled )
                ++enabledCount;
        }

        m_tree->CheckItem( group, enabledCount == 0                                    ? wxCHK_UNCHECKED
                                  : enabledCount == static_cast<int>( indexes.size() ) ? wxCHK_CHECKED
                                                                                       : wxCHK_UNDETERMINED );

        if( !m_collapsedKinds.count( static_cast<int>( kind ) ) )
            m_tree->Expand( group );
    }

    m_isRebuilding = false;

    m_summary->SetLabel( wxString::Format( _( "%d changes, %d enabled, %d errors" ), (int) m_order.GetChanges().size(),
                                           m_order.GetEnabledCount(), m_order.GetErrorCount() ) );
}


void DIALOG_CHANGE_ORDER::updateButtons()
{
    m_executeButton->Enable( !m_order.HasExecuted() && m_order.GetEnabledCount() > 0 );
}


void DIALOG_CHANGE_ORDER::ValidateChanges()
{
    if( m_actions.m_rebuild )
        m_order.ApplyValidation( m_actions.m_rebuild() );

    rebuildTree();
}


void DIALOG_CHANGE_ORDER::ExecuteChanges()
{
    if( m_order.HasExecuted() )
        return;

    if( m_actions.m_beforeExecute && !m_actions.m_beforeExecute() )
        return;

    m_order.Execute(
            [this]()
            {
                if( m_actions.m_apply )
                    m_actions.m_apply( m_order );
            } );

    if( !m_actions.m_logPath.IsEmpty() )
    {
        std::vector<wxString> lines = m_order.GetLogLines();

        if( !lines.empty() && !ECO_CHANGE_ORDER::AppendToLog( m_actions.m_logPath, lines ) )
            DisplayErrorMessage( this, wxString::Format( _( "Cannot write the log '%s'." ), m_actions.m_logPath ) );
    }

    rebuildTree();
    updateButtons();
}


bool DIALOG_CHANGE_ORDER::WriteReport( const wxString& aPath ) const
{
    wxFFile file( aPath, wxS( "wb" ) );

    return file.IsOpened() && file.Write( m_order.FormatReport( GetTitle(), m_onlyErrors->GetValue() ), wxConvUTF8 )
           && file.Close();
}


std::vector<size_t> DIALOG_CHANGE_ORDER::getSelectedIndexes() const
{
    std::vector<size_t> indexes;
    wxTreeListItems     selections;
    m_tree->GetSelections( selections );

    for( const wxTreeListItem& item : selections )
    {
        const ROW_DATA* data = static_cast<const ROW_DATA*>( m_tree->GetItemData( item ) );

        if( !data )
            continue;

        if( data->m_index >= 0 )
        {
            indexes.push_back( static_cast<size_t>( data->m_index ) );
        }
        else
        {
            for( wxTreeListItem child = m_tree->GetFirstChild( item ); child.IsOk();
                 child = m_tree->GetNextSibling( child ) )
            {
                const ROW_DATA* childData = static_cast<const ROW_DATA*>( m_tree->GetItemData( child ) );

                if( childData )
                    indexes.push_back( static_cast<size_t>( childData->m_index ) );
            }
        }
    }

    std::sort( indexes.begin(), indexes.end() );
    indexes.erase( std::unique( indexes.begin(), indexes.end() ), indexes.end() );
    return indexes;
}


void DIALOG_CHANGE_ORDER::onItemChecked( wxTreeListEvent& aEvent )
{
    if( m_isRebuilding )
        return;

    const ROW_DATA* data = static_cast<const ROW_DATA*>( m_tree->GetItemData( aEvent.GetItem() ) );

    if( !data )
        return;

    const bool isEnabled = m_tree->GetCheckedState( aEvent.GetItem() ) == wxCHK_CHECKED;

    if( data->m_index >= 0 )
        m_order.SetEnabled( { static_cast<size_t>( data->m_index ) }, isEnabled );
    else
        m_order.SetKindEnabled( data->m_kind, isEnabled );

    // The group heading shows the state of its rows, and an unmatched row cannot be enabled
    CallAfter(
            [this]()
            {
                rebuildTree();
                updateButtons();
            } );
}


void DIALOG_CHANGE_ORDER::onContextMenu( wxTreeListEvent& aEvent )
{
    const ROW_DATA* data = static_cast<const ROW_DATA*>( m_tree->GetItemData( aEvent.GetItem() ) );
    m_menuKind = data ? data->m_kind : ECO_KIND::UNMATCHED;

    wxMenu menu;
    menu.Append( ID_ENABLE_ALL, _( "Enable All" ) );
    menu.Append( ID_DISABLE_ALL, _( "Disable All" ) );
    menu.AppendSeparator();
    menu.Append( ID_ENABLE_SELECTED, _( "Enable Selected" ) );
    menu.Append( ID_DISABLE_SELECTED, _( "Disable Selected" ) );
    menu.Append( ID_ENABLE_KIND, _( "Enable All of Same Kind" ) );
    menu.Append( ID_DISABLE_KIND, _( "Disable All of Same Kind" ) );
    menu.Append( ID_INVERT_SELECTION, _( "Invert Selection" ) );
    menu.AppendSeparator();
    menu.Append( ID_EXPAND_ALL, _( "Expand All" ) );
    menu.Append( ID_COLLAPSE_ALL, _( "Collapse All" ) );
    menu.AppendSeparator();
    menu.Append( ID_CROSS_PROBE, _( "Cross Probe" ) )->Enable( static_cast<bool>( m_actions.m_crossProbe ) );
    menu.Append( ID_CREATE_REPORT, _( "Create Report..." ) );

    if( !data )
    {
        for( int id : { ID_ENABLE_KIND, ID_DISABLE_KIND, ID_CROSS_PROBE } )
            menu.Enable( id, false );
    }

    PopupMenu( &menu );
}


void DIALOG_CHANGE_ORDER::onMenuCommand( wxCommandEvent& aEvent )
{
    switch( aEvent.GetId() )
    {
    case ID_ENABLE_ALL: m_order.SetAllEnabled( true ); break;
    case ID_DISABLE_ALL: m_order.SetAllEnabled( false ); break;
    case ID_ENABLE_SELECTED: m_order.SetEnabled( getSelectedIndexes(), true ); break;
    case ID_DISABLE_SELECTED: m_order.SetEnabled( getSelectedIndexes(), false ); break;
    case ID_ENABLE_KIND: m_order.SetKindEnabled( m_menuKind, true ); break;
    case ID_DISABLE_KIND: m_order.SetKindEnabled( m_menuKind, false ); break;
    case ID_INVERT_SELECTION: m_order.InvertEnabled( getSelectedIndexes() ); break;
    case ID_EXPAND_ALL: expandAll( true ); return;
    case ID_COLLAPSE_ALL: expandAll( false ); return;
    case ID_CROSS_PROBE: crossProbeSelected(); return;
    case ID_CREATE_REPORT:
    {
        wxCommandEvent dummy;
        onReport( dummy );
        return;
    }
    default: aEvent.Skip(); return;
    }

    rebuildTree();
    updateButtons();
}


void DIALOG_CHANGE_ORDER::expandAll( bool aIsExpanded )
{
    m_collapsedKinds.clear();

    for( wxTreeListItem item = m_tree->GetFirstChild( m_tree->GetRootItem() ); item.IsOk();
         item = m_tree->GetNextSibling( item ) )
    {
        const ROW_DATA* data = static_cast<const ROW_DATA*>( m_tree->GetItemData( item ) );

        if( aIsExpanded )
        {
            m_tree->Expand( item );
        }
        else
        {
            m_tree->Collapse( item );

            if( data )
                m_collapsedKinds.insert( static_cast<int>( data->m_kind ) );
        }
    }
}


void DIALOG_CHANGE_ORDER::crossProbeSelected()
{
    if( !m_actions.m_crossProbe )
        return;

    wxTreeListItem item = m_tree->GetSelection();

    if( !item.IsOk() )
        return;

    const ROW_DATA* data = static_cast<const ROW_DATA*>( m_tree->GetItemData( item ) );

    if( data && data->m_index >= 0 )
        m_actions.m_crossProbe( m_order.GetChanges()[data->m_index] );
}


void DIALOG_CHANGE_ORDER::onItemActivated( wxTreeListEvent& aEvent )
{
    const ROW_DATA* data = static_cast<const ROW_DATA*>( m_tree->GetItemData( aEvent.GetItem() ) );

    if( data && data->m_index >= 0 && m_actions.m_crossProbe )
        m_actions.m_crossProbe( m_order.GetChanges()[data->m_index] );
}


void DIALOG_CHANGE_ORDER::onValidate( wxCommandEvent& )
{
    ValidateChanges();
}


void DIALOG_CHANGE_ORDER::onExecute( wxCommandEvent& )
{
    ExecuteChanges();
}


void DIALOG_CHANGE_ORDER::onReport( wxCommandEvent& )
{
    wxFileDialog dialog( this, _( "Save Report" ), wxEmptyString, m_actions.m_reportName,
                         _( "Text files" ) + wxS( " (*.txt)|*.txt" ), wxFD_SAVE | wxFD_OVERWRITE_PROMPT );

    if( dialog.ShowModal() == wxID_OK && !WriteReport( dialog.GetPath() ) )
        DisplayErrorMessage( this, wxString::Format( _( "Cannot write '%s'." ), dialog.GetPath() ) );
}


void DIALOG_CHANGE_ORDER::onOnlyErrors( wxCommandEvent& )
{
    rebuildTree();
}
