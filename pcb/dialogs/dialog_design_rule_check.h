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

#pragma once

#include <vector>

#include <dialog_shim.h>
#include <drc/drc_check_settings.h>

class PCB_EDIT_FRAME;
class WX_GRID;
class wxButton;
class wxCheckBox;
class wxGridEvent;
class wxPanel;
class wxSpinCtrl;
class wxTreeCtrl;
class wxTreeEvent;
class wxSizer;


/**
 * The Design Rule Checker (`T` `D`), as Altium's: Report Options and the Rules To Check, a page for each category with
 * a row for each kind of rule (design section 5.1).
 *
 * A row has Online (the on-line check runs it after each edit), Batch (the check run from here runs it) and Severity
 * (Error or Warning). OK keeps the settings; Run Design Rule Check... keeps them, closes the dialog and returns
 * #RUN_CHECK, and the caller runs the batch check. KiCad's own dialog of the same job (#DIALOG_DRC) is not shown any
 * more: its lists are the Messages panel's rows, its ignored tests are the unticked Batch boxes.
 */
class DIALOG_DESIGN_RULE_CHECK : public DIALOG_SHIM
{
public:
    /// What ShowQuasiModal() returns when the check is to run
    static constexpr int RUN_CHECK = wxID_EXECUTE;

    DIALOG_DESIGN_RULE_CHECK( PCB_EDIT_FRAME* aParentFrame );
    ~DIALOG_DESIGN_RULE_CHECK() override;

    /// The title, with the unit in brackets: "Design Rule Checker [mil]"
    static wxString TitleFor( EDA_UNITS aUnits );

    /// The options as the dialog now shows them
    DRC_BATCH_OPTIONS GetOptions() const;

private:
    enum COLUMN
    {
        COLUMN_RULE,
        COLUMN_CATEGORY,
        COLUMN_ONLINE,
        COLUMN_BATCH,
        COLUMN_SEVERITY,
        COLUMN_COUNT
    };

    bool TransferDataFromWindow() override;

    void showOptions();
    void showPage( DRC_CHECK_PAGE aPage );
    void fillGrid();
    void formatRow( int aGridRow );

    void onTreeSelection( wxTreeEvent& aEvent );
    void onCellLeftClick( wxGridEvent& aEvent );
    void onCellChanged( wxGridEvent& aEvent );
    void onRun( wxCommandEvent& aEvent );

    PCB_EDIT_FRAME* m_frame;

    std::vector<DRC_CHECK_ROW_STATE> m_rows;
    std::vector<size_t>              m_gridRows; ///< Index in m_rows of each row of the grid
    DRC_CHECK_PAGE                   m_page;
    bool                             m_hasEdits;

    wxTreeCtrl* m_tree;
    wxPanel*    m_optionsPanel;
    WX_GRID*    m_grid;
    wxSizer*    m_rightSizer;

    wxCheckBox* m_createReportFile;
    wxCheckBox* m_createViolations;
    wxSpinCtrl* m_violationLimit;
    wxSpinCtrl* m_minimumSpokes;
    wxCheckBox* m_refillZones;
    wxCheckBox* m_reportAllTrackErrors;
    wxCheckBox* m_testParity;

    wxButton* m_runButton;
};
