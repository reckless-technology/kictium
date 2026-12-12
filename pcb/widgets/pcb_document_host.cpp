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

#include "pcb_document_host.h"

#include "pcb_document.h"

#include <widgets/editor_tabs_panel.h>

#include <algorithm>

#include <wx/sizer.h>
#include <wx/window.h>


namespace
{
/// The height, at 100 % scaling, of the strip with the default font
constexpr int TAB_STRIP_HEIGHT = 32;
} // namespace


PCB_DOCUMENT_HOST::PCB_DOCUMENT_HOST( wxWindow* aParent ) :
        wxPanel( aParent )
{
    // The strip has no canvas of its own: the content below it is this host's
    m_tabs = new EDITOR_TABS_PANEL( this, nullptr );

    // The strip measures its tabs only once it is drawn, and until then reports a shorter row. A floor at the usual
    // height lays the content out for the final row from the first layout, so the canvas below is not resized, and
    // fitted again, a moment after it first appears.
    m_tabs->SetMinSize( wxSize( -1, FromDIP( TAB_STRIP_HEIGHT ) ) );

    m_sizer = new wxBoxSizer( wxVERTICAL );
    m_sizer->Add( m_tabs, 0, wxEXPAND );
    SetSizer( m_sizer );

    m_tabs->onActivateTab = [this]( int aIndex )
    {
        activateDocument( aIndex );
    };

    m_tabs->onCloseTabRequested = [this]( int aIndex ) -> bool
    {
        return requestClose( aIndex );
    };

    // requestClose() activates the successor itself, so the strip only moves its selection
    m_tabs->SetSuppressActivateOnClose( true );

    m_tabs->onQueryVisualState = [this]( int aIndex ) -> TAB_VISUAL_STATE
    {
        if( aIndex < 0 || aIndex >= static_cast<int>( m_documents.size() ) )
            return TAB_VISUAL_STATE{};

        return ResolveTabVisualState( false, m_documents[aIndex]->IsModified() );
    };
}


void PCB_DOCUMENT_HOST::SetSaveHandler( std::function<void()> aSave )
{
    if( !aSave )
    {
        m_tabs->onSaveTabRequested = nullptr;
        return;
    }

    m_tabs->onSaveTabRequested = [this, save = std::move( aSave )]( int aIndex )
    {
        if( aIndex < 0 || aIndex >= static_cast<int>( m_documents.size() ) )
            return;

        RaiseDocument( m_documents[aIndex]->GetKey() );
        save();
    };
}


PCB_DOCUMENT_HOST::~PCB_DOCUMENT_HOST()
{
    // The strip must not call back into documents that are going away
    m_tabs->onActivateTab = nullptr;
    m_tabs->onCloseTabRequested = nullptr;
    m_tabs->onQueryVisualState = nullptr;
}


PCB_DOCUMENT* PCB_DOCUMENT_HOST::AddDocument( std::unique_ptr<PCB_DOCUMENT> aDocument )
{
    if( PCB_DOCUMENT* existing = FindDocument( aDocument->GetKey() ) )
    {
        RaiseDocument( existing->GetKey() );
        return existing;
    }

    wxWindow* window = aDocument->GetWindow();

    adoptWindow( window );

    PCB_DOCUMENT*  document = aDocument.get();
    const wxString key = document->GetKey();

    m_documents.push_back( std::move( aDocument ) );
    m_shownTitles.push_back( document->GetTitle() );
    m_windows.push_back( window );

    // The strip activates the new tab, which calls activateDocument()
    m_tabs->ActivateOrCreateTab( key, document->GetTitle(), false );

    return document;
}


bool PCB_DOCUMENT_HOST::RaiseDocument( const wxString& aKey )
{
    const int index = m_tabs->FindTab( aKey );

    if( index < 0 )
        return false;

    // Selecting the tab already showing is a no-op for the document, so a command that raises its own
    // document never cancels itself
    if( index != m_activeIndex )
        m_tabs->SelectTab( index );

    return true;
}


bool PCB_DOCUMENT_HOST::CloseDocument( const wxString& aKey )
{
    const int index = m_tabs->FindTab( aKey );

    if( index < 0 )
        return false;

    return m_tabs->CloseTab( index );
}


bool PCB_DOCUMENT_HOST::CloseActiveDocument()
{
    return m_activeIndex >= 0 && m_tabs->CloseTab( m_activeIndex );
}


void PCB_DOCUMENT_HOST::AdvanceDocument( bool aForward )
{
    m_tabs->AdvanceTab( aForward );
}


PCB_DOCUMENT* PCB_DOCUMENT_HOST::GetActiveDocument() const
{
    if( m_activeIndex < 0 || m_activeIndex >= static_cast<int>( m_documents.size() ) )
        return nullptr;

    return m_documents[m_activeIndex].get();
}


PCB_DOCUMENT* PCB_DOCUMENT_HOST::FindDocument( const wxString& aKey ) const
{
    for( const std::unique_ptr<PCB_DOCUMENT>& document : m_documents )
    {
        if( document->GetKey() == aKey )
            return document.get();
    }

    return nullptr;
}


bool PCB_DOCUMENT_HOST::IsDocumentActive( const wxString& aKey ) const
{
    return m_activeIndex >= 0 && m_activeIndex < static_cast<int>( m_documents.size() )
           && m_documents[m_activeIndex]->GetKey() == aKey;
}


void PCB_DOCUMENT_HOST::RefreshDocument( const wxString& aKey )
{
    const int index = m_tabs->FindTab( aKey );

    if( index < 0 || index >= static_cast<int>( m_documents.size() ) )
        return;

    const wxString title = m_documents[index]->GetTitle();

    if( title != m_shownTitles[index] )
    {
        m_shownTitles[index] = title;
        m_tabs->RenameTab( aKey, aKey, title );
    }

    m_tabs->RefreshTabLabels();
}


void PCB_DOCUMENT_HOST::UpdateDocumentWindow( const wxString& aKey )
{
    int index = -1;

    for( size_t ii = 0; ii < m_documents.size(); ++ii )
    {
        if( m_documents[ii]->GetKey() == aKey )
            index = static_cast<int>( ii );
    }

    if( index < 0 )
        return;

    wxWindow* window = m_documents[index]->GetWindow();
    wxWindow* replaced = m_windows[index];

    if( window == replaced )
        return;

    if( !m_sizer->GetItem( window ) )
        adoptWindow( window );

    m_windows[index] = window;

    // An inactive document's windows all stay hidden: the new one is shown when its tab is
    if( index != m_activeIndex )
    {
        window->Hide();
        return;
    }

    // The keys go to what is shown, as on activation only while the focus is in this editor. Read before the hide,
    // which can move the focus.
    wxWindow*  focused = wxWindow::FindFocus();
    const bool isFocusHere = focused && wxGetTopLevelParent( focused ) == wxGetTopLevelParent( this );

    // Hidden first, so that the two are never on screen together, not even for one frame
    replaced->Hide();
    window->Show();
    Layout();

    if( isFocusHere )
        window->SetFocus();
}


void PCB_DOCUMENT_HOST::adoptWindow( wxWindow* aWindow )
{
    // Adopted once and only shown and hidden afterwards, so that a tab switch never disturbs a GL context. The window
    // that is about to become the only one shown is left as it is: hiding and showing a GL canvas again before its
    // first frame would only make it start over.
    if( aWindow->GetParent() != this )
        aWindow->Reparent( this );

    if( GetActiveDocument() )
        aWindow->Hide();

    m_sizer->Add( aWindow, 1, wxEXPAND );
}


void PCB_DOCUMENT_HOST::ReleaseWindow( wxWindow* aWindow, wxWindow* aNewParent )
{
    m_sizer->Detach( aWindow );
    aWindow->Reparent( aNewParent );
}


void PCB_DOCUMENT_HOST::activateDocument( int aIndex )
{
    if( aIndex < 0 || aIndex >= static_cast<int>( m_documents.size() ) || aIndex == m_activeIndex )
        return;

    if( PCB_DOCUMENT* previous = GetActiveDocument() )
    {
        previous->OnDeactivate();
        m_windows[m_activeIndex]->Hide();
    }

    m_activeIndex = aIndex;
    PCB_DOCUMENT* document = m_documents[aIndex].get();
    m_activeKey = document->GetKey();

    m_windows[aIndex]->Show();
    Layout();
    document->OnActivate();

    // The click that selected the tab gives the strip the focus after this returns, so the content takes it back once
    // the event is done. Only when the focus is in this editor: an editor that was made without being shown, because
    // another editor asked for it, would be shown by a focus put in it.
    CallAfter(
            [this, key = m_activeKey]()
            {
                const wxWindow* focused = wxWindow::FindFocus();

                if( IsDocumentActive( key ) && focused
                    && wxGetTopLevelParent( const_cast<wxWindow*>( focused ) ) == wxGetTopLevelParent( this ) )
                    m_windows[m_activeIndex]->SetFocus();
            } );
}


bool PCB_DOCUMENT_HOST::requestClose( int aIndex )
{
    if( aIndex < 0 || aIndex >= static_cast<int>( m_documents.size() ) )
        return true;

    if( !m_documents[aIndex]->RequestClose() )
        return false;

    // The strip removes the tab after this returns, so the vectors lose the entry now to stay index-aligned with it
    std::unique_ptr<PCB_DOCUMENT> closing = std::move( m_documents[aIndex] );

    const bool wasActive = aIndex == m_activeIndex;

    wxWindow* closingWindow = m_windows[aIndex];

    if( wasActive )
    {
        closing->OnDeactivate();
        closingWindow->Hide();
        m_activeIndex = -1;
        m_activeKey.clear();
    }
    else if( aIndex < m_activeIndex )
    {
        --m_activeIndex;
    }

    m_sizer->Detach( closingWindow );
    m_documents.erase( m_documents.begin() + aIndex );
    m_shownTitles.erase( m_shownTitles.begin() + aIndex );
    m_windows.erase( m_windows.begin() + aIndex );

    if( wasActive && !m_documents.empty() )
        activateDocument( std::min( aIndex, static_cast<int>( m_documents.size() ) - 1 ) );

    return true;
}
