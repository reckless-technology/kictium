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

#include <tools/pcb_board_report.h>

class PCB_EDIT_FRAME;
class wxButton;
class wxCheckBox;
class wxCheckListBox;


/**
 * The Board Report of Board Information (issue 302): a checklist of what to report on, all off to begin with, All On
 * and All Off, "Selected objects only", Report and Close. Report shows the report in a box of its own, with Copy and
 * Save, and leaves this one open.
 */
class DIALOG_BOARD_REPORT : public DIALOG_SHIM
{
public:
    explicit DIALOG_BOARD_REPORT( PCB_EDIT_FRAME* aFrame );

    /// What the checklist and the check box say now
    BOARD_REPORT_OPTIONS GetOptions() const;

private:
    void setAll( bool aIsChecked );
    void updateReportButton();
    void onReport();

    PCB_EDIT_FRAME* m_frame;
    wxCheckListBox* m_checklist;
    wxCheckBox*     m_isSelectedOnly;
    wxButton*       m_report;
};
