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
#ifndef DIALOG_MODEL_MANAGER_H
#define DIALOG_MODEL_MANAGER_H

#include <vector>

#include <wx/string.h>

#include <dialog_shim.h>
#include <widgets/sch_library_model.h>

class PANEL_SYMBOL_MODELS;
class SYMBOL_EDIT_FRAME;
class wxListEvent;
class wxListView;
class wxTextCtrl;

/**
 * Altium's Model Manager (Tools > Model Manager, Altium-style note, #symbol-editor): at the left a Mask and the
 * library's symbols (Component, Description); at the right the chosen symbol's models with Add Footprint, Remove and
 * Edit, and the preview under them, which is the Editor pane's panel; Close at the bottom. Choosing a symbol opens it
 * in the editor, so the models shown and edited are those of the symbol on the canvas.
 */
class DIALOG_MODEL_MANAGER : public DIALOG_SHIM
{
public:
    DIALOG_MODEL_MANAGER( SYMBOL_EDIT_FRAME* aFrame );
    ~DIALOG_MODEL_MANAGER() override;

    /// The rows the symbols list shows.
    const std::vector<SCH_LIBRARY_SYMBOL_ROW>& GetRows() const { return m_rows; }

private:
    /// Read the library again when it changed, list it through the mask, choose the symbol on the canvas.
    void followEditor();

    /// List the library's rows the mask lets through, the symbol on the canvas chosen.
    void rebuildList();

    void onSymbolSelected( wxListEvent& aEvent );

    SYMBOL_EDIT_FRAME*                  m_frame;
    wxString                            m_library;
    int                                 m_libraryHash; ///< the library manager's hash of the library when last read
    std::vector<SCH_LIBRARY_SYMBOL_ROW> m_libraryRows; ///< every symbol of the library
    std::vector<SCH_LIBRARY_SYMBOL_ROW> m_rows;        ///< the rows shown
    bool                                m_isSyncing;   ///< a selection the dialog makes itself is not a click

    wxTextCtrl*          m_maskBox;
    wxListView*          m_symbolList;
    PANEL_SYMBOL_MODELS* m_models;
};

#endif // DIALOG_MODEL_MANAGER_H
