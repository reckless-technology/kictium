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

#ifndef JOB_EXPORT_ALTIUM_H
#define JOB_EXPORT_ALTIUM_H

#include <kicommon.h>
#include <io/altium/altium_export_report.h>
#include "job.h"

/**
 * Export a design to Altium Designer files in a directory (the configured output path). The schematic job writes the
 * project (.PrjPcb), one .SchDoc per sheet and a .SchLib of the symbols used; the board job writes the .PcbDoc and a
 * .PcbLib of the footprints used, and lists them in the project file. The report holds what was written and lost.
 */
class KICOMMON_API JOB_EXPORT_ALTIUM : public JOB
{
public:
    wxString GetDefaultDescription() const override;

    /// The .kicad_sch or .kicad_pcb to export
    wxString m_filename;

    /// The name of the project and of the files written, without extension; the name of \a m_filename if empty
    wxString m_projectName;

    /// Output: what was written and what was left out
    ALTIUM_EXPORT_REPORT m_report;

protected:
    JOB_EXPORT_ALTIUM( const std::string& aType );
};


class KICOMMON_API JOB_EXPORT_SCH_ALTIUM : public JOB_EXPORT_ALTIUM
{
public:
    JOB_EXPORT_SCH_ALTIUM();
};


class KICOMMON_API JOB_EXPORT_PCB_ALTIUM : public JOB_EXPORT_ALTIUM
{
public:
    JOB_EXPORT_PCB_ALTIUM();
};


/// A symbol library (.kicad_sym file or .kicad_symdir) to one Altium .SchLib; the output path is the file written
class KICOMMON_API JOB_SYM_EXPORT_ALTIUM : public JOB_EXPORT_ALTIUM
{
public:
    JOB_SYM_EXPORT_ALTIUM();
};


/// A footprint library (.pretty directory) to one Altium .PcbLib; the output path is the file written
class KICOMMON_API JOB_FP_EXPORT_ALTIUM : public JOB_EXPORT_ALTIUM
{
public:
    JOB_FP_EXPORT_ALTIUM();
};

#endif
