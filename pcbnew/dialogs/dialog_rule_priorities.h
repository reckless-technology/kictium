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

#ifndef DIALOG_RULE_PRIORITIES_H
#define DIALOG_RULE_PRIORITIES_H

#include <vector>

#include <dialog_shim.h>
#include <drc/rule_editor/drc_rule_kinds.h>

class DRC_RULE_DOCUMENT;
class DRC_RULE_VIEW;
class wxButton;
class wxChoice;
class wxCommandEvent;
class wxGrid;
class wxGridEvent;


/**
 * Edit Rule Priorities (design section 4.2): the rules of one kind in the order the engine reads them, with the two
 * buttons that move the selected rule one place. It edits the rules document the editor holds; nothing is written
 * until the editor applies.
 */
class DIALOG_RULE_PRIORITIES : public DIALOG_SHIM
{
public:
    DIALOG_RULE_PRIORITIES( wxWindow* aParent, DRC_RULE_DOCUMENT* aDocument, DRC_RULE_VIEW* aView,
                            DRC_RULE_KIND_ID aInitialKind );

private:
    void fillTable( int aSelectDocumentIndex = -1 );
    void updateButtons();
    void moveSelected( bool aIncrease );

    /// The view row the selected table row shows, or -1
    int selectedViewRow() const;

    void onKindChoice( wxCommandEvent& aEvent );
    void onSelection( wxGridEvent& aEvent );
    void onIncrease( wxCommandEvent& aEvent );
    void onDecrease( wxCommandEvent& aEvent );

    DRC_RULE_DOCUMENT* m_document;
    DRC_RULE_VIEW*     m_view;

    wxChoice* m_kindChoice;
    wxGrid*   m_grid;
    wxButton* m_increaseButton;
    wxButton* m_decreaseButton;

    std::vector<DRC_RULE_KIND_ID> m_kinds;
    std::vector<int>              m_tableRows;
};

#endif
