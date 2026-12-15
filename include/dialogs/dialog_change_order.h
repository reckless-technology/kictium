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

#include <functional>
#include <set>

#include <wx/treelist.h>

#include <dialog_shim.h>
#include <eco/eco_change_order.h>

class wxButton;
class wxCheckBox;
class wxStaticText;


/**
 * The Engineering Change Order dialog of both directions of annotation: the changes as rows grouped by kind, with
 * Validate Changes, Execute Changes, Report Changes, Only Show Errors and Close.
 */
class KICOMMON_API DIALOG_CHANGE_ORDER : public DIALOG_SHIM
{
public:
    /// What the dialog asks of the editor that opened it.
    struct CALLBACKS
    {
        /// Build the list again from the documents as they are now: Validate Changes compares the rows with it.
        std::function<ECO_CHANGE_ORDER()> m_rebuild;

        /// Make the enabled changes in the target document, calling Propose() on the list for each (see Execute()).
        std::function<void( ECO_CHANGE_ORDER& )> m_apply;

        /// Show a change in its editor (Cross Probe). May be empty.
        std::function<void( const ECO_CHANGE& )> m_crossProbe;

        /// Asked when Execute Changes is pressed, before anything is applied (Update From PCB Libraries' Component(s)
        /// Update Options). False leaves the order as it was, to be executed later. May be empty.
        std::function<bool()> m_beforeExecute;

        /// Where the log of an execution is appended; empty for none.
        wxString m_logPath;

        /// Where Report Changes starts saving.
        wxString m_reportName;
    };

    DIALOG_CHANGE_ORDER( wxWindow* aParent, const wxString& aTitle, const ECO_CHANGE_ORDER& aOrder,
                         const CALLBACKS& aCallbacks );

    const ECO_CHANGE_ORDER& GetOrder() const { return m_order; }

    /// Validate Changes, for the dialog's own button and for tests.
    void ValidateChanges();

    /// Execute Changes: apply the enabled rows, fill Done, write the log.
    void ExecuteChanges();

    /// Write the plain text report to aPath. Returns false when it cannot be written.
    bool WriteReport( const wxString& aPath ) const;

private:
    void buildUi();
    void rebuildTree();
    void updateButtons();

    /// The change indexes of the selected rows (a group row stands for all of its children).
    std::vector<size_t> getSelectedIndexes() const;

    void onItemChecked( wxTreeListEvent& aEvent );
    /// Make the Message column fill the tree's width.
    void stretchMessageColumn();

    void onContextMenu( wxTreeListEvent& aEvent );
    void onItemActivated( wxTreeListEvent& aEvent );
    void onValidate( wxCommandEvent& aEvent );
    void onExecute( wxCommandEvent& aEvent );
    void onReport( wxCommandEvent& aEvent );
    void onOnlyErrors( wxCommandEvent& aEvent );
    void onMenuCommand( wxCommandEvent& aEvent );

    void expandAll( bool aIsExpanded );
    void crossProbeSelected();

    ECO_CHANGE_ORDER m_order;
    CALLBACKS        m_actions;

    wxTreeListCtrl* m_tree = nullptr;
    wxStaticText*   m_summary = nullptr;
    wxButton*       m_validateButton = nullptr;
    wxButton*       m_executeButton = nullptr;
    wxCheckBox*     m_onlyErrors = nullptr;

    std::set<int> m_collapsedKinds;
    bool          m_isRebuilding = false;
    ECO_KIND      m_menuKind = ECO_KIND::UNMATCHED;
};
