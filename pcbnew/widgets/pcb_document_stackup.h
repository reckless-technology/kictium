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

#include "pcb_document.h"

#include <wx/weakref.h>

class PANEL_LAYER_STACK_MANAGER;
class PCB_DOCUMENT_HOST;
class PCB_EDIT_FRAME;

/**
 * The Layer Stack Manager as a document tab beside the board's (`D` `K`).
 *
 * The tab holds #PANEL_LAYER_STACK_MANAGER, which edits a staged copy of the board's stackup. The edits are not in the
 * board's undo history and are written by Apply, so the tab shows the modified mark while there are edits not applied,
 * closing it with edits asks Apply, Discard or Cancel, and Save, with this tab shown, applies and then saves the board.
 * Because the tab is not modal, Board Setup can change the stackup while it is open: when the tab is shown again, a
 * tab without edits reads the board again and a tab with edits asks whether to keep them or reload.
 */
class PCB_STACKUP_DOCUMENT : public PCB_DOCUMENT
{
public:
    static const wxString KEY;

    PCB_STACKUP_DOCUMENT( PCB_EDIT_FRAME* aFrame, PCB_DOCUMENT_HOST* aHost );
    ~PCB_STACKUP_DOCUMENT() override;

    wxString  GetKey() const override { return KEY; }
    wxString  GetTitle() const override;
    bool      IsModified() const override;
    wxWindow* GetWindow() override;
    void      OnActivate() override;
    bool      RequestClose() override;

    /// The panel, until the tab has closed
    PANEL_LAYER_STACK_MANAGER* GetPanel() const;

    /**
     * Write the staged stackup to the board. False, with the problem shown, when it cannot be written.
     */
    bool Apply();

    /**
     * Ask what to do with edits not applied, when there are any: Apply, Discard or Cancel.
     *
     * @return false when the person chose Cancel or Apply failed; true when nothing is edited, or the edits were applied
     *         or are to be thrown away.
     */
    bool ResolveEdits();

private:
    /// Check the tab against the board after it is shown, asking when there are edits that the board's change touches
    void checkAgainstBoard();

    PCB_EDIT_FRAME*                      m_frame;
    PCB_DOCUMENT_HOST*                   m_host;
    wxWeakRef<PANEL_LAYER_STACK_MANAGER> m_panel;
    bool                                 m_isAsking = false;
};
