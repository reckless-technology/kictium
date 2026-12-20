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
#ifndef PANEL_SCH_LIBRARY_H
#define PANEL_SCH_LIBRARY_H

#include <vector>

#include <wx/panel.h>
#include <wx/string.h>

#include <memory>
#include <optional>

#include <libraries/library_revision.h>

#include <widgets/list_sort_indicator.h>

#include "sch_library_model.h"

class SCH_LIBRARY_PANEL_HOST;
class SCH_LIBRARY_LIST;
class wxButton;
class wxComboBox;
class wxListEvent;

/**
 * The SCH Library panel of the symbol editor (Altium-style note, #symbol-editor), opening with the editor: a mask box
 * over the symbols of the library being edited (Design Item ID, Description; a click on a header sorts by it), with
 * Place, Add, Delete and Edit. It follows the library of the
 * symbol the editor is working on (the library tree's selection, or the symbol on the canvas); what it lists comes from
 * sch_library_model.h. The editor tells it when these change (SYMBOL_EDIT_FRAME::RequestPanelsFollow()): it
 * reads nothing on a timer.
 */
class PANEL_SCH_LIBRARY : public wxPanel
{
public:
    /// The panel, in \a aParent, asking \a aHost what it needs of the editor until #DetachHost()
    PANEL_SCH_LIBRARY( wxWindow* aParent, SCH_LIBRARY_PANEL_HOST& aHost );

    /**
     * Stop asking the host anything, before it goes: the owner calls this first as it is destroyed. Detached, the
     * panel's follow, commands and list events do nothing, so whatever the list or a later change runs during
     * teardown cannot reach a destroyed host.
     */
    void DetachHost() { m_host = nullptr; }

    /// Read the symbols of the current library again.
    void ReloadLibrary();

    /**
     * Follow the editor: list the library it targets, read that library again when its contents changed, and choose
     * the symbol it targets. The buttons are brought up to date before it returns.
     */
    void FollowEditor();

    /// The library the panel lists.
    const wxString& GetLibraryNickname() const { return m_library; }

    /// The rows the list shows: the library's rows the mask lets through, in the order chosen.
    const std::vector<SCH_LIBRARY_SYMBOL_ROW>& GetRows() const { return m_rows; }

    /// List only the symbols \a aMask lets through (SchLibraryRowMatchesMask), as typing in the mask box does.
    void SetMask( const wxString& aMask );

    /// Sort the list by \a aColumn, as a click on its header does.
    void SortBy( SCH_LIBRARY_COLUMN aColumn, bool aIsAscending );

    /// Open the chosen symbol and show it in the Properties panel, as a double-click does.
    void ShowSelectedProperties();

    /// The Design Item ID of the symbol chosen in the list; empty for none.
    const wxString& GetSelectedName() const { return m_selectedName; }

    /// Choose a symbol of the list by name, as a click does. Returns false when it is not listed.
    bool SelectSymbol( const wxString& aName );

    /// What the Place, Add, Delete and Edit buttons do (the buttons call these).
    void PlaceSelected();
    void AddSymbol();
    void DeleteSelected();
    void EditSelected();

private:
    void rebuildList();

    /// Fill the shown rows from the library's, through the mask and in the order chosen, and rebuild the list.
    void applyMaskAndSort();

    /// Put the mask in the box's history, most recent first.
    void rememberMask();

    /// Open the chosen symbol on the canvas unless it is the one there; false when it could not be opened.
    bool loadSelected();

    void onSymbolSelected( wxListEvent& aEvent );
    void onSymbolActivated( wxListEvent& aEvent );
    void onColumnClicked( wxListEvent& aEvent );

    bool canPlace() const;
    bool hasSelection() const { return !m_selectedName.IsEmpty(); }

    /**
     * Bring the buttons up to date now. Their states come from UpdateUI, which wx sends at idle but skips within its
     * update interval of the last time, asking for no idle after: a change the panel makes would otherwise show only
     * at the next input.
     */
    void updateButtons();

    SCH_LIBRARY_PANEL_HOST*             m_host; ///< null once detached (DetachHost)
    wxString                            m_library;
    std::optional<LIBRARY_REVISION>     m_libraryRevision; ///< the library's revision when last read; none unread
    wxString                            m_selectedName;
    std::vector<SCH_LIBRARY_SYMBOL_ROW> m_libraryRows; ///< every symbol of the library
    std::vector<SCH_LIBRARY_SYMBOL_ROW> m_rows;        ///< the rows shown
    SCH_LIBRARY_COLUMN                  m_sortColumn;
    bool                                m_isSortAscending;

    wxComboBox*                          m_maskBox;
    wxButton*                            m_maskClearButton;
    SCH_LIBRARY_LIST*                    m_symbolList;
    std::unique_ptr<LIST_SORT_INDICATOR> m_sortIndicator; ///< shows the sort in the list's header
    bool                                 m_isSyncing;     ///< a selection the panel makes itself is not a click
};

#endif // PANEL_SCH_LIBRARY_H
