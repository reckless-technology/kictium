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

#ifndef PANEL_PCB_LIBRARY_H
#define PANEL_PCB_LIBRARY_H

#include <optional>
#include <vector>

#include <wx/panel.h>
#include <wx/string.h>

#include <lib_id.h>
#include <libraries/library_revision.h>

#include "pcb_library_model.h"

class FOOTPRINT_PREVIEW_WIDGET;
class PCB_LIBRARY_PANEL_HOST;
class wxCheckBox;
class wxChoice;
class wxListCtrl;
class wxListEvent;
class wxTextCtrl;
class wxToggleButton;
class PCB_LIBRARY_LIST;

/**
 * The PCB Library panel of the footprint editor (Altium-style note, #panels-and-toolbars), opening with the editor: the
 * Mask controls, the Footprints of the library being edited (Name, Pads, Primitives) with Place, Add, Delete and Edit,
 * the Footprint Primitives of the chosen one, and a preview. It follows the library of the footprint the editor is
 * working on (the library tree's selection, or the loaded footprint); what it lists comes from PCB_LIBRARY_MODEL's
 * functions. The editor tells it when these change (FOOTPRINT_EDIT_FRAME::RequestPcbLibraryPanelFollow()): it reads
 * nothing on a timer.
 */
class PANEL_PCB_LIBRARY : public wxPanel
{
public:
    /// The modes of the Mask: Normal lists only the footprints that match, Mask lists them all and greys the rest.
    enum class MASK_MODE
    {
        NORMAL = 0,
        MASK = 1
    };

    /// The panel, in \a aParent, asking \a aHost what it needs of the editor until #DetachHost()
    PANEL_PCB_LIBRARY( wxWindow* aParent, PCB_LIBRARY_PANEL_HOST& aHost );

    /**
     * Stop asking the host anything, before it goes: the owner calls this first as it is destroyed. Detached, the
     * panel's follow, commands and list events do nothing, so whatever the lists or a later change run during
     * teardown cannot reach a destroyed host.
     */
    void DetachHost() { m_host = nullptr; }

    /// Read the footprints of the current library again (after one was saved, deleted or added).
    void ReloadLibrary();

    /**
     * Follow the editor: list the library it targets, choose the footprint it targets, and show the open footprint's
     * edits in its primitives. The buttons are brought up to date before it returns.
     */
    void FollowEditor();

    /// The library the panel lists.
    const wxString& GetLibraryNickname() const { return m_library; }

    /// The footprints the list shows, after the Mask.
    std::vector<PCB_LIBRARY_FOOTPRINT_ROW> GetShownFootprints() const;

    /// The primitives the Footprint Primitives list shows.
    const std::vector<PCB_LIBRARY_PRIMITIVE_ROW>& GetPrimitiveRows() const { return m_primitiveRows; }

    /// The name of the footprint chosen in the Footprints list; empty for none.
    wxString GetSelectedFootprintName() const;

    /// Choose a footprint of the list by name, as a click does. Returns false when it is not listed.
    bool SelectFootprint( const wxString& aName );

    void SetMask( const wxString& aMask, MASK_MODE aMode );

    /// What the Place, Add, Delete and Edit buttons do (the buttons call these).
    void PlaceSelected();
    void AddFootprint();
    void DeleteSelected();
    void EditSelected();

private:
    void rebuildFootprintList();
    void rebuildPrimitiveList();
    void showPreview();
    void applyMask();

    void onFootprintSelected( wxListEvent& aEvent );
    void onFootprintActivated( wxListEvent& aEvent );
    void onPrimitiveSelected( wxListEvent& aEvent );
    void onMagnify( wxCommandEvent& aEvent );
    bool canPlace() const;
    bool hasSelection() const { return !m_selectedName.IsEmpty(); }

    /**
     * Bring the buttons up to date now. Their states come from UpdateUI, which wx sends at idle but skips within its
     * update interval of the last time, asking for no idle after: a change the panel makes would otherwise show only
     * at the next input.
     */
    void updateButtons();

    /// The primitives of the chosen footprint: the editor's own, with its unsaved edits, when it is the one loaded.
    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> currentPrimitiveRows() const;

    PCB_LIBRARY_PANEL_HOST*         m_host;            ///< null once detached (DetachHost)
    std::optional<LIBRARY_REVISION> m_libraryRevision; ///< the library's revision when last read; none unread
    wxString                        m_library;
    wxString                        m_selectedName;
    wxString                        m_mask;
    MASK_MODE                       m_maskMode;

    std::vector<PCB_LIBRARY_FOOTPRINT_ROW> m_allRows;
    std::vector<int>                       m_shown; ///< indexes into m_allRows, in the order of the list
    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> m_primitiveRows;

    wxTextCtrl*               m_maskBox;
    wxChoice*                 m_modeChoice;
    wxCheckBox*               m_selectBox;
    wxCheckBox*               m_zoomBox;
    wxCheckBox*               m_clearExistingBox;
    wxToggleButton*           m_magnifyButton;
    PCB_LIBRARY_LIST*         m_footprintList;
    wxListCtrl*               m_primitiveList;
    FOOTPRINT_PREVIEW_WIDGET* m_preview;
    bool                      m_isSyncing; ///< a selection the panel makes itself is not a click
};

#endif // PANEL_PCB_LIBRARY_H
