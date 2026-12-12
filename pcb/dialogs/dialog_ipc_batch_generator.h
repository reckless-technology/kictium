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

#ifndef DIALOG_IPC_BATCH_GENERATOR_H
#define DIALOG_IPC_BATCH_GENERATOR_H

#include <dialog_shim.h>

#include <ipc_land_pattern/ipc_batch.h>

class wxButton;
class wxFilePickerCtrl;
class wxListCtrl;
class wxStaticText;

/**
 * Tools > IPC Compliant Footprints Batch Generator (#303): choose a batch file, see what each row makes or why it
 * cannot, and Generate. The rows that can be built are the result; the tool adds them to the open library.
 */
class DIALOG_IPC_BATCH_GENERATOR : public DIALOG_SHIM
{
public:
    DIALOG_IPC_BATCH_GENERATOR( wxWindow* aParent, const wxString& aLibraryName );

    /// The batch as last read, every row with its errors.
    const IPC_BATCH& GetBatch() const { return m_batch; }

    /// Read a batch file and show its rows, as choosing it in the dialog does.
    void LoadFile( const wxString& aPath );

private:
    void fillList();

    IPC_BATCH         m_batch;
    wxFilePickerCtrl* m_file = nullptr;
    wxListCtrl*       m_list = nullptr;
    wxStaticText*     m_summary = nullptr;
    wxButton*         m_generate = nullptr;
};

#endif // DIALOG_IPC_BATCH_GENERATOR_H
