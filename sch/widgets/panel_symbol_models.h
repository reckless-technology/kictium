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
#ifndef PANEL_SYMBOL_MODELS_H
#define PANEL_SYMBOL_MODELS_H

#include <optional>
#include <vector>

#include <wx/panel.h>
#include <wx/string.h>

#include "symbol_model_list.h"

class FOOTPRINT_3D_PREVIEW_PANEL_BASE;
class FOOTPRINT_PREVIEW_WIDGET;
class SPLIT_BUTTON;
class SYMBOL_EDIT_FRAME;
class wxBoxSizer;
class wxButton;
class wxListEvent;
class wxListView;
class wxStaticText;
class wxToggleButton;

/**
 * The Editor pane of the symbol editor, under the canvas (Altium-style note, #symbol-editor): the models the symbol
 * carries (Model, Type, Location, Description, from symbol_model_list.h), a 3D preview of its footprint with a 2D
 * toggle, and Add Footprint (with
 * Simulation Model under its arrow), Remove and Edit. A KiCad symbol carries one footprint, so adding a footprint to a
 * symbol that has one replaces it. The editor tells the pane when the symbol changes
 * (SYMBOL_EDIT_FRAME::RequestPanelsFollow()).
 */
class PANEL_SYMBOL_MODELS : public wxPanel
{
public:
    /**
     * @param aParent is the window the panel goes in: the frame for the Editor pane, or the Model Manager dialog.
     * @param aIsPreviewBelow puts the preview under the list and its buttons, as the Model Manager has it, rather than
     *                        at the right end, as the Editor pane has it.
     */
    PANEL_SYMBOL_MODELS( SYMBOL_EDIT_FRAME* aFrame, wxWindow* aParent = nullptr, bool aIsPreviewBelow = false );

    /// List the models of the symbol on the canvas and preview its footprint; the buttons are up to date after it.
    void FollowEditor();

    /// The rows the list shows.
    const std::vector<SYMBOL_MODEL_ROW>& GetRows() const { return m_rows; }

    /// The row chosen in the list, or -1.
    int GetSelectedRow() const { return m_selectedRow; }

    /// Choose a row of the list, as a click does; false when there is no such row.
    bool SelectRow( int aRow );

    /// What the buttons do (the buttons call these): the footprint chooser, the simulation model dialog, and the
    /// chosen row taken away or opened in its chooser or dialog.
    void AddFootprint();
    void AddSimulationModel();
    void RemoveSelected();
    void EditSelected();

    /// Stop the preview's canvas drawing before the editor is destroyed.
    void ShutdownCanvas();

private:
    void rebuildList( std::optional<SYMBOL_MODEL_KIND> aChosenKind );
    void showFootprint();

    /// The footprint chooser, starting at aFootprint; false when nothing was chosen.
    bool chooseFootprint( wxString& aFootprint );
    void setFootprint( const wxString& aFootprint, const wxString& aUndoText );
    void removeSimulationModel();

    bool canEdit() const;
    bool hasSelection() const { return m_selectedRow >= 0 && m_selectedRow < static_cast<int>( m_rows.size() ); }

    void onRowSelected( wxListEvent& aEvent );
    void onRowActivated( wxListEvent& aEvent );

    /// Bring the buttons up to date now, past wx's throttle of idle UI updates.
    void updateButtons();

    SYMBOL_EDIT_FRAME*            m_frame;
    std::vector<SYMBOL_MODEL_ROW> m_rows;
    int                           m_selectedRow;
    wxString                      m_shownFootprint; ///< the footprint the preview shows, so it is loaded once

    wxListView*                      m_modelList;
    SPLIT_BUTTON*                    m_addButton;
    wxButton*                        m_removeButton;
    wxButton*                        m_editButton;
    wxBoxSizer*                      m_previewSizer;
    wxStaticText*                    m_previewStatus;
    wxBoxSizer*                      m_statusSizer; ///< the status text, centered, in place of a view
    wxToggleButton*                  m_2DButton;    ///< down: the 2D view; up: the 3D view, which Altium opens with
    FOOTPRINT_PREVIEW_WIDGET*        m_preview;     ///< the 2D view, made when there is first a footprint to show in 2D
    FOOTPRINT_3D_PREVIEW_PANEL_BASE* m_preview3D;   ///< the 3D view, made when there is first one to show in 3D
    bool                             m_isShown3D;   ///< the view the shown footprint is in
    bool                             m_is3DUnavailable; ///< no 3D view could be made: 2D is shown instead
    bool                             m_isPreviewShown;  ///< a view, not the status text, is shown
};

#endif // PANEL_SYMBOL_MODELS_H
