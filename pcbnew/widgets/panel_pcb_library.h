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

#ifndef PANEL_PCB_LIBRARY_H
#define PANEL_PCB_LIBRARY_H

#include <vector>

#include <wx/panel.h>
#include <wx/string.h>

#include <lib_id.h>

#include "pcb_library_model.h"

class FOOTPRINT_EDIT_FRAME;
class FOOTPRINT_PREVIEW_WIDGET;
class wxButton;
class wxCheckBox;
class wxChoice;
class wxListCtrl;
class wxListEvent;
class wxTextCtrl;
class wxTimer;
class wxTimerEvent;
class wxToggleButton;
class PCB_LIBRARY_LIST;

/**
 * The PCB Library panel of the footprint editor (Altium-style note, 5.11), opening with the editor: the Mask controls,
 * the Footprints of the library being edited (Name, Pads, Primitives) with Place, Add, Delete and Edit, the Footprint
 * Primitives of the chosen one, and a preview. It follows the library of the footprint the editor is working on (the
 * library tree's selection, or the loaded footprint); what it lists comes from PCB_LIBRARY_MODEL's functions.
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

    PANEL_PCB_LIBRARY( FOOTPRINT_EDIT_FRAME* aFrame );
    ~PANEL_PCB_LIBRARY() override;

    /// Read the footprints of the current library again (after one was saved, deleted or added).
    void ReloadLibrary();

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
    void followEditor();
    void applyMask();

    void onFootprintSelected( wxListEvent& aEvent );
    void onFootprintActivated( wxListEvent& aEvent );
    void onPrimitiveSelected( wxListEvent& aEvent );
    void onTimer( wxTimerEvent& aEvent );
    void onMagnify( wxCommandEvent& aEvent );
    void onUpdateButtons();

    /// The primitives of the chosen footprint: the editor's own, with its unsaved edits, when it is the one loaded.
    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> currentPrimitiveRows() const;

    FOOTPRINT_EDIT_FRAME* m_frame;
    wxString              m_library;
    wxString              m_selectedName;
    wxString              m_mask;
    MASK_MODE             m_maskMode;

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
    wxButton*                 m_placeButton;
    wxButton*                 m_addButton;
    wxButton*                 m_deleteButton;
    wxButton*                 m_editButton;
    FOOTPRINT_PREVIEW_WIDGET* m_preview;
    wxTimer*                  m_timer;
    bool                      m_isSyncing; ///< a selection the panel makes itself is not a click
};

#endif // PANEL_PCB_LIBRARY_H
