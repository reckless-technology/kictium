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

#include "sch_sheet_tabs.h"

#include <widgets/editor_tabs_panel.h>
#include <widgets/kicad_tab_art.h>

#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>

#include <wx/filename.h>
#include <wx/intl.h>

#include <algorithm>
#include <map>


SCH_SHEET_TAB_SHEET SchSheetTabEntry( const SCH_SHEET_PATH& aPath )
{
    SCH_SHEET_TAB_SHEET entry;

    // Not PathAsString(), which leaves the first sheet out and so is "/" for every top-level sheet
    entry.key = aPath.Path().AsString();
    entry.fullPath = aPath.PathHumanReadable( false, true );

    // A sheet is called by its name; the root has none, and any sheet without one by its file
    if( aPath.size() > 1 && aPath.Last() )
        entry.name = aPath.Last()->GetName();

    if( entry.name.IsEmpty() && aPath.LastScreen() )
        entry.name = wxFileName( aPath.LastScreen()->GetFileName() ).GetFullName();

    if( entry.name.IsEmpty() )
        entry.name = _( "[Unsaved]" );

    return entry;
}


SCH_SHEET_TAB_SET::SCH_SHEET_TAB_SET( const SCH_SHEET_TAB_SHEET& aRoot )
{
    m_tabs.push_back( { aRoot.key, aRoot.name, aRoot.fullPath } );
    m_activeKey = aRoot.key;
}


int SCH_SHEET_TAB_SET::Find( const wxString& aKey ) const
{
    for( size_t index = 0; index < m_tabs.size(); ++index )
    {
        if( m_tabs[index].key == aKey )
            return static_cast<int>( index );
    }

    return -1;
}


bool SCH_SHEET_TAB_SET::Show( const SCH_SHEET_TAB_SHEET& aSheet )
{
    const int  index = Find( aSheet.key );
    const bool added = index < 0;

    if( added )
        m_tabs.push_back( { aSheet.key, aSheet.name, aSheet.fullPath } );
    else
    {
        m_tabs[index].name = aSheet.name;
        m_tabs[index].fullPath = aSheet.fullPath;
    }

    m_activeKey = aSheet.key;
    return added;
}


bool SCH_SHEET_TAB_SET::Close( const wxString& aKey, wxString* aSuccessor )
{
    const int index = Find( aKey );

    // The root sheet is the document: its tab stays
    if( index <= 0 )
        return false;

    m_tabs.erase( m_tabs.begin() + index );

    if( m_activeKey == aKey )
    {
        m_activeKey = m_tabs[std::min( static_cast<size_t>( index ), m_tabs.size() - 1 )].key;

        if( aSuccessor )
            *aSuccessor = m_activeKey;
    }

    return true;
}


bool SCH_SHEET_TAB_SET::Reconcile( const std::vector<SCH_SHEET_TAB_SHEET>& aHierarchy )
{
    if( aHierarchy.empty() )
        return false;

    bool changed = false;

    std::map<wxString, const SCH_SHEET_TAB_SHEET*> sheets;

    for( const SCH_SHEET_TAB_SHEET& sheet : aHierarchy )
        sheets[sheet.key] = &sheet;

    const SCH_SHEET_TAB_SHEET& root = aHierarchy.front();

    // The first tab is the root, whichever schematic is loaded.  While its sheet is still there it stays that sheet's,
    // as when new page numbers put another top-level sheet first.
    if( sheets.count( m_tabs.front().key ) == 0 )
    {
        if( m_activeKey == m_tabs.front().key )
            m_activeKey = root.key;

        const int opened = Find( root.key );

        if( opened > 0 )
            m_tabs.erase( m_tabs.begin() + opened );

        m_tabs.front().key = root.key;
        changed = true;
    }

    for( size_t index = m_tabs.size(); index-- > 1; )
    {
        if( sheets.count( m_tabs[index].key ) == 0 )
        {
            m_tabs.erase( m_tabs.begin() + index );
            changed = true;
        }
    }

    for( TAB& tab : m_tabs )
    {
        const SCH_SHEET_TAB_SHEET* sheet = sheets[tab.key];

        if( tab.name != sheet->name || tab.fullPath != sheet->fullPath )
        {
            tab.name = sheet->name;
            tab.fullPath = sheet->fullPath;
            changed = true;
        }
    }

    if( Find( m_activeKey ) < 0 )
    {
        m_activeKey = m_tabs.front().key;
        changed = true;
    }

    return changed;
}


wxString SCH_SHEET_TAB_SET::Title( int aIndex ) const
{
    if( aIndex < 0 || aIndex >= static_cast<int>( m_tabs.size() ) )
        return wxString();

    const TAB& tab = m_tabs[aIndex];

    for( size_t other = 0; other < m_tabs.size(); ++other )
    {
        if( static_cast<int>( other ) != aIndex && m_tabs[other].name == tab.name )
            return tab.fullPath.IsEmpty() ? tab.name : tab.fullPath;
    }

    return tab.name;
}


std::vector<wxString> SCH_SHEET_TAB_SET::Titles() const
{
    std::vector<wxString> titles;

    for( size_t index = 0; index < m_tabs.size(); ++index )
        titles.push_back( Title( static_cast<int>( index ) ) );

    return titles;
}


SCH_SHEET_TABS::SCH_SHEET_TABS( EDITOR_TABS_PANEL* aPanel, const SCH_SHEET_TAB_SHEET& aRoot ) :
        m_panel( aPanel ),
        m_set( aRoot )
{
    m_panel->onActivateTab = [this]( int aIndex )
    {
        if( m_syncing || aIndex < 0 || aIndex >= static_cast<int>( m_set.Tabs().size() ) )
            return;

        // A click on a tab goes to the sheet; the frame answers with ShowSheet(), which finds the tab raised
        const wxString key = m_set.Tabs()[aIndex].key;

        if( currentKey && currentKey() == key )
            return;

        if( onNavigate )
            onNavigate( key );
    };

    m_panel->onCloseTabRequested = [this]( int aIndex ) -> bool
    {
        // The model already dropped a tab that the strip is made to match
        if( m_syncing )
            return true;

        if( aIndex < 0 || aIndex >= static_cast<int>( m_set.Tabs().size() ) )
            return false;

        const wxString key = m_set.Tabs()[aIndex].key;
        wxString       successor;

        // The root sheet is the document: closing its tab closes the schematic, after the frame's save prompt. The
        // tab itself stays, so a cancelled prompt leaves the strip as it was.
        if( aIndex == 0 )
        {
            if( onCloseDocument )
                onCloseDocument();

            return false;
        }

        // Only the strip changes: the sheet and its screen are left alone
        if( !m_set.Close( key, &successor ) )
            return false;

        // The panel removes the page after this returns, and selects the neighbor that takes its place
        if( !successor.IsEmpty() && onNavigate )
        {
            m_closing = true;
            onNavigate( successor );
            m_closing = false;
        }

        return true;
    };

    m_panel->SetSuppressActivateOnClose( true );

    m_panel->onQueryVisualState = [this]( int aIndex ) -> TAB_VISUAL_STATE
    {
        if( aIndex < 0 || aIndex >= static_cast<int>( m_set.Tabs().size() ) )
            return TAB_VISUAL_STATE{};

        return ResolveTabVisualState( false, isModified && isModified( m_set.Tabs()[aIndex].key ) );
    };

    syncStrip();
}


SCH_SHEET_TABS::~SCH_SHEET_TABS()
{
    m_panel->onActivateTab = nullptr;
    m_panel->onCloseTabRequested = nullptr;
    m_panel->onQueryVisualState = nullptr;
}


void SCH_SHEET_TABS::ShowSheet( const SCH_SHEET_TAB_SHEET& aSheet )
{
    m_set.Show( aSheet );

    // While a tab is being closed the strip finishes the job itself
    if( !m_closing )
        syncStrip();
}


void SCH_SHEET_TABS::Reconcile( const std::vector<SCH_SHEET_TAB_SHEET>& aHierarchy )
{
    if( m_set.Reconcile( aHierarchy ) && !m_closing )
        syncStrip();
}


void SCH_SHEET_TABS::RefreshMarks()
{
    m_panel->RefreshTabLabels();
}


void SCH_SHEET_TABS::syncStrip()
{
    m_syncing = true;

    const std::vector<SCH_SHEET_TAB_SET::TAB>& tabs = m_set.Tabs();
    const std::vector<wxString>                titles = m_set.Titles();

    // Drop the strip's tabs that the model no longer has. They are closed here, not asked about: the model decided.
    for( int index = static_cast<int>( m_panel->Model().Entries().size() ); index-- > 0; )
    {
        const wxString key = m_panel->Model().Entries()[index].key;

        if( m_set.Find( key ) < 0 )
        {
            m_panel->CloseTab( index );
        }
    }

    // Add the missing ones, in the model's order after the existing, then name every tab
    for( size_t index = 0; index < tabs.size(); ++index )
    {
        if( m_panel->FindTab( tabs[index].key ) < 0 )
            m_panel->ActivateOrCreateTab( tabs[index].key, titles[index], false );
        else
            m_panel->RenameTab( tabs[index].key, tabs[index].key, titles[index] );
    }

    const int active = m_panel->FindTab( m_set.ActiveKey() );

    if( active >= 0 && active != m_panel->GetActiveTab() )
        m_panel->SelectTab( active );

    m_panel->RefreshTabLabels();
    m_syncing = false;
}
