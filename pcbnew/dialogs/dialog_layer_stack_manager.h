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

#include <dialog_shim.h>
#include <board_stackup_manager/stackup_model.h>

class PANEL_LAYER_STACK_MANAGER;
class PCB_EDIT_FRAME;
class wxCommandEvent;


/**
 * The Layer Stack Manager (`D` `K`) as a dialog: a shell with OK, Cancel and Apply over #PANEL_LAYER_STACK_MANAGER,
 * which holds the content. It is quasi-modal, like the rules editor and Board Setup: the frame is disabled while it is
 * open, because pcbnew has no document tabs to open it in yet.
 */
class DIALOG_LAYER_STACK_MANAGER : public DIALOG_SHIM
{
public:
    explicit DIALOG_LAYER_STACK_MANAGER( PCB_EDIT_FRAME* aFrame, wxWindow* aParent = nullptr );
    ~DIALOG_LAYER_STACK_MANAGER() override;

    static wxString TitleText();

    /// The staged stackup, for the tests
    STACKUP_MODEL& GetModel();

    /// Write the staged stackup to the board, as Apply does. False, with the problem shown, when it cannot be.
    bool Apply();

private:
    bool TransferDataFromWindow() override;

    void onApply( wxCommandEvent& aEvent );

    PANEL_LAYER_STACK_MANAGER* m_panel;
};
