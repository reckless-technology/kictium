/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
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

#include <array>
#include <memory>

#include <board_positional_reannotate.h>
#include <dialog_shim.h>
#include <widgets/unit_binder.h>

class PCB_EDIT_FRAME;
class wxCheckBox;
class wxRadioButton;
class wxStaticBitmap;
class wxStaticText;
class wxTextCtrl;


/**
 * Positional Re-Annotate, as Altium's Tools > Re-Annotate: renumber the board's footprints by where they sit.
 *
 * Each run writes a record of the changes beside the board and is one undo step. The dialog remembers its last
 * order, scope and options in the PCB editor settings.
 */
class DIALOG_BOARD_REANNOTATE : public DIALOG_SHIM
{
public:
    DIALOG_BOARD_REANNOTATE( PCB_EDIT_FRAME* aParentFrame );
    ~DIALOG_BOARD_REANNOTATE() override;

private:
    bool TransferDataToWindow() override;
    bool TransferDataFromWindow() override;

    /// @return the options as the dialog shows them
    POSITIONAL_REANNOTATE_OPTIONS readOptions() const;

    /// Re-annotate the board by the options and report the result. @return false when nothing could be done
    bool reannotate( const POSITIONAL_REANNOTATE_OPTIONS& aOptions );

    PCB_EDIT_FRAME* m_frame;

    static constexpr int ORDER_COUNT = 5;
    static constexpr int SCOPE_COUNT = 4;

    std::array<wxRadioButton*, ORDER_COUNT> m_orderButtons;
    std::array<wxRadioButton*, SCOPE_COUNT> m_scopeButtons;
    wxCheckBox*                             m_protectLocked;
    wxStaticText*                           m_thresholdLabel;
    wxTextCtrl*                             m_thresholdCtrl;
    wxStaticText*                           m_thresholdUnits;
    wxStaticText*                           m_startLabel;
    wxTextCtrl*                             m_startCtrl;
    std::unique_ptr<UNIT_BINDER>            m_threshold;
};
