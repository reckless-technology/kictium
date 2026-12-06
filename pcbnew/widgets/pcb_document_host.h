/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PCB_DOCUMENT_HOST_H
#define PCB_DOCUMENT_HOST_H

#include <memory>
#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/panel.h>

class EDITOR_TABS_PANEL;
class PCB_DOCUMENT;
class wxBoxSizer;

/**
 * The center of the PCB editor: a strip of document tabs over the content of the active document.
 *
 * The strip is the tab panel the footprint and symbol editors use, given no canvas: this class keeps the content, one
 * child shown at a time, below it. Documents and tabs are index-aligned.
 */
class PCB_DOCUMENT_HOST : public wxPanel
{
public:
    explicit PCB_DOCUMENT_HOST( wxWindow* aParent );
    ~PCB_DOCUMENT_HOST() override;

    /**
     * Add a document as the last tab and make it active. When a document with the same key is open, that one is
     * raised and @p aDocument is dropped.
     *
     * @return the document now in the tab for that key.
     */
    PCB_DOCUMENT* AddDocument( std::unique_ptr<PCB_DOCUMENT> aDocument );

    /// Make the document with @p aKey active. @return false when there is none.
    bool RaiseDocument( const wxString& aKey );

    /// Close the document with @p aKey, as its tab's close button would. @return false when it is not open or declined.
    bool CloseDocument( const wxString& aKey );

    /// Close the active document.
    bool CloseActiveDocument();

    /// Step to the next (or previous) document, most recently used first.
    void AdvanceDocument( bool aForward );

    PCB_DOCUMENT* GetActiveDocument() const;
    PCB_DOCUMENT* FindDocument( const wxString& aKey ) const;
    size_t        GetDocumentCount() const { return m_documents.size(); }

    /// True when the strip shows the document with @p aKey as the active tab.
    bool IsDocumentActive( const wxString& aKey ) const;

    /// Read the title and modified state of the document with @p aKey again and redraw its tab.
    void RefreshDocument( const wxString& aKey );

    /**
     * The document with @p aKey now gives another window from GetWindow(), as the board does when it shows its 3D view
     * in place of its 2D canvas. The host adopts that window the first time, as it adopted the first, and shows it in
     * place of the one it showed if the document is active. The window it replaces is hidden and kept.
     */
    void UpdateDocumentWindow( const wxString& aKey );

    /**
     * Give a window the host adopted back to @p aNewParent, so that its owner frees it exactly once. The host must do
     * this for every window it does not own before the owner's destructor runs.
     */
    void ReleaseWindow( wxWindow* aWindow, wxWindow* aNewParent );

    EDITOR_TABS_PANEL* GetTabs() const { return m_tabs; }

private:
    void activateDocument( int aIndex );
    bool requestClose( int aIndex );

    EDITOR_TABS_PANEL*                         m_tabs;
    wxBoxSizer*                                m_sizer;
    std::vector<std::unique_ptr<PCB_DOCUMENT>> m_documents;
    int                                        m_activeIndex = -1;
    wxString                                   m_activeKey;

    /// The title last given to each tab, index-aligned with m_documents.
    std::vector<wxString> m_shownTitles;

    /// The window shown for each document while it is active, index-aligned with m_documents.
    std::vector<wxWindow*> m_windows;

    /// Take @p aWindow into the content area, hidden unless nothing is shown there yet.
    void adoptWindow( wxWindow* aWindow );
};

#endif // PCB_DOCUMENT_HOST_H
