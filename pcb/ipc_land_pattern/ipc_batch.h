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

#ifndef IPC_BATCH_H
#define IPC_BATCH_H

#include <string>
#include <vector>

#include "ipc_wizard_model.h"

/**
 * @file ipc_batch.h
 *
 * The IPC Compliant Footprints Batch Generator's file: a CSV of one footprint a row, each read into the wizard's
 * model, so a batch makes the footprints the wizard would make one at a time (#303). The format is documented in
 * docs/reckless/altium-style.md#ipc-footprint-wizard; qa/data/pcb/ipc_batch/sample.csv is an example. No board, no
 * window.
 */

/// One row of a batch file.
struct IPC_BATCH_ROW
{
    int                      m_line = 0; ///< the line of the file the row is on, from 1
    IPC_WIZARD_MODEL         m_model;    ///< what the row describes, on the defaults of its family
    std::vector<std::string> m_errors;   ///< what is wrong with the row, one sentence each; empty when it can be built

    bool IsValid() const { return m_errors.empty(); }

    /// The name the footprint gets: the row's Name, or the one the land pattern generates.
    std::string Name() const;
};

/// A batch file as read.
struct IPC_BATCH
{
    std::vector<IPC_BATCH_ROW> m_rows;
    std::vector<std::string>   m_errors; ///< what is wrong with the file as a whole, which leaves no row read

    /// The rows that can be built.
    int ValidCount() const;
};

/**
 * Read a batch file's text.
 *
 * The first line that is not blank and does not start with '#' names the columns, separated by commas; every later one
 * is a footprint. A field may be quoted ("a, b"), with "" for a quote inside it. A row is checked with the wizard's own
 * Validate(), and a name already given by an earlier row is an error.
 */
IPC_BATCH ReadIpcBatch( const std::string& aText );

#endif // IPC_BATCH_H
