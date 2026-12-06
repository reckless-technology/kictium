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

#pragma once

#include <memory>
#include <vector>

#include <wx/panel.h>

#include <board_stackup_manager/stackup_model.h>
#include <board_stackup_manager/via_types.h>

class PCB_EDIT_FRAME;
class VIA_BARREL_PANEL;
class WX_GRID;
class wxButton;
class wxGridEvent;
class wxNotebook;
class wxStaticText;


/**
 * The content of the Layer Stack Manager (`D` `K`), as Altium's: the board's stackup as a table with a layer on each
 * row, shaded by kind, and the totals and the stack's symmetry beside it, and the via types a board of these layers
 * can have.
 *
 * It edits a staged copy (#STACKUP_MODEL) of the stackup Board Setup's Physical Stackup page edits, and writes it
 * through the same function (#CommitStackupToBoard) when the host calls Apply(). The panel has no OK, Cancel or Apply
 * buttons: #DIALOG_LAYER_STACK_MANAGER hosts it today, and the Stackup document tab will.
 */
class PANEL_LAYER_STACK_MANAGER : public wxPanel
{
public:
    /// The table's columns
    enum COLUMN
    {
        COLUMN_NUMBER = 0,
        COLUMN_NAME,
        COLUMN_MATERIAL,
        COLUMN_TYPE,
        COLUMN_WEIGHT,
        COLUMN_THICKNESS,
        COLUMN_DK,
        COLUMN_DF,
        COLUMN_COUNT
    };

    PANEL_LAYER_STACK_MANAGER( wxWindow* aParent, PCB_EDIT_FRAME* aFrame );
    ~PANEL_LAYER_STACK_MANAGER() override;

    /// The staged stackup, for the tests
    STACKUP_MODEL& GetModel() { return m_model; }

    /// Write the staged stackup to the board, as Apply does. False, with the problem shown, when it cannot be.
    bool Apply();

private:
    wxPanel* buildStackupPage( wxWindow* aParent );
    wxPanel* buildImpedancePage( wxWindow* aParent );
    wxPanel* buildViaTypesPage( wxWindow* aParent );

    /// Fill the table and the totals from the staged stackup, keeping the selected row when it is still there
    void refreshStackup();
    void refreshViaTypes();
    void updateButtons();

    /// The staged stackup's row of the selected table row, or none
    const STACKUP_ROW* selectedRow();

    void onAdd( wxCommandEvent& aEvent );
    void onModify( wxCommandEvent& aEvent );
    void onDelete( wxCommandEvent& aEvent );
    void onFeatures( wxCommandEvent& aEvent );
    void onCellDoubleClick( wxGridEvent& aEvent );

    void addDielectric();
    void removeDielectric();
    void addCopperPair();
    void removeCopperPair();
    void modifyRow();

    /// What has to be asked before the board's copper layers become the staged count. False when the person said no.
    bool confirmLayerRemoval();

    PCB_EDIT_FRAME* m_frame;
    STACKUP_MODEL   m_model;

    std::vector<STACKUP_ROW>  m_rows;
    std::vector<VIA_TYPE_ROW> m_viaTypes;

    wxNotebook*       m_notebook;
    WX_GRID*          m_grid;
    wxButton*         m_addButton;
    wxButton*         m_modifyButton;
    wxButton*         m_deleteButton;
    wxButton*         m_featuresButton;
    wxStaticText*     m_layerCount;
    wxStaticText*     m_totalThickness;
    wxStaticText*     m_symmetry;
    wxStaticText*     m_symmetryDetail;
    wxStaticText*     m_message;
    WX_GRID*          m_viaGrid;
    VIA_BARREL_PANEL* m_barrel;
};
