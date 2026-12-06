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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#ifndef DIALOG_SELECTION_MEMORY_H
#define DIALOG_SELECTION_MEMORY_H

#include <array>

#include <dialog_shim.h>

class SELECTION_TOOL;
class wxButton;
class wxCheckBox;
class wxStaticText;

/**
 * Altium's Selection Memory panel: eight rows of Store, Clear, Apply and Recall, each with the number of objects the
 * memory holds and a Lock, the options of a recall (Mask, Select, Zoom and Clear Existing) and Clear All.
 *
 * It stays open beside the editor; the selection tool keeps the memories and does the work.
 */
class DIALOG_SELECTION_MEMORY : public DIALOG_SHIM
{
public:
    DIALOG_SELECTION_MEMORY( wxWindow* aParent, SELECTION_TOOL& aTool );

    /// Show each memory's status and lock, and the options, as the tool has them now.
    void RefreshStatus();

private:
    void onIdle( wxIdleEvent& aEvent );
    void onOptionChanged( wxCommandEvent& aEvent );

    SELECTION_TOOL&              m_tool;
    unsigned                     m_shownGeneration = 0;
    std::array<wxStaticText*, 8> m_status;
    std::array<wxCheckBox*, 8>   m_lock;
    wxCheckBox*                  m_mask;
    wxCheckBox*                  m_select;
    wxCheckBox*                  m_zoom;
    wxCheckBox*                  m_clearExisting;
};

#endif
