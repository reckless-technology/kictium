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

#include <array>
#include <functional>
#include <map>
#include <vector>

#include <dialog_shim.h>
#include <sch_annotation_plan.h>

class SCH_EDIT_FRAME;
class wxButton;
class wxCheckBox;
class wxCheckListBox;
class wxChoice;
class wxFlexGridSizer;
class wxListCtrl;
class wxRadioButton;
class wxStaticText;
class wxTextCtrl;


/**
 * Altium's Annotate dialog (Tools > Annotation > Annotate Schematics): the processing order with a picture each, the
 * numbering, the sheets to annotate and the proposed change list. Update Changes List fills the list from the
 * options, Reset All and Reset Duplicates and Back Annotate fill it with their changes, and Accept Changes makes the
 * list a change order in the Engineering Change Order dialog.
 */
class DIALOG_ANNOTATE : public DIALOG_SHIM
{
public:
    DIALOG_ANNOTATE( SCH_EDIT_FRAME* aParent, const wxString& aMessage );
    ~DIALOG_ANNOTATE() override;

    /// The options as the dialog shows them.
    SCH_ANNOTATE_OPTIONS ReadOptions() const;

    /// The changes the list shows.
    const std::vector<SCH_ANNOTATION_CHANGE>& GetChanges() const { return m_changes; }

    /// The buttons, for tests.
    void UpdateChangesList();
    void ResetAll();
    void ResetDuplicates();
    void AcceptChanges();
    void GiveEachCopyAStart();

    bool Show( bool aShow = true ) override;

private:
    bool TransferDataToWindow() override;

    void setChanges( std::function<std::vector<SCH_ANNOTATION_CHANGE>()> aPlanner );
    void fillList();
    void backAnnotate();
    void storeOptions();

    /// A sheet's line in the list: its name, and its own start index when it has one
    wxString sheetLabel( size_t aIndex ) const;

    /// Where the numbering method starts a sheet, the start index the sheet takes when it has none of its own
    int  methodStart( size_t aIndex ) const;
    void showSheetStart();
    void takeSheetStart();

    /// Give the sheet list the height of the sheets it holds, up to ten whole rows
    void fitSheetList();

    /// Grow a window which has become too small for what it holds
    void growToContent();

    static constexpr int ORDER_COUNT = 4;

    SCH_EDIT_FRAME* m_frame;

    std::array<wxRadioButton*, ORDER_COUNT> m_orderButtons;
    wxChoice*                               m_numbering = nullptr;
    wxChoice*                               m_location = nullptr; ///< by part or by designator location (#230)
    wxChoice*                               m_packageCompletion = nullptr;
    wxTextCtrl*                             m_startIndex = nullptr;
    wxCheckBox*                             m_protectLocked = nullptr;
    wxCheckListBox*                         m_sheets = nullptr;
    wxFlexGridSizer*                        m_mainSizer = nullptr;
    int                                     m_sheetsRow = 0; ///< the row of m_mainSizer the sheet list is in
    wxTextCtrl*                             m_sheetStart = nullptr;
    wxListCtrl*                             m_list = nullptr;
    wxStaticText*                           m_summary = nullptr;
    wxButton*                               m_acceptButton = nullptr;

    std::vector<KIID_PATH>   m_sheetPaths;
    std::vector<wxString>    m_sheetNames;
    std::vector<int>         m_sheetNumbers;
    std::map<KIID_PATH, int> m_sheetStarts;

    /// The sheets whose file is used more than once, which the change list names by sheet and not by file
    std::map<KIID_PATH, wxString> m_repeatedSheetNames;

    std::function<std::vector<SCH_ANNOTATION_CHANGE>()> m_planner;
    std::vector<SCH_ANNOTATION_CHANGE>                  m_changes;
    wxString                                            m_changeTitle;
    std::vector<SCH_RANGE_PROBLEM>                      m_problems; ///< with the designator ranges (#1363)
};
