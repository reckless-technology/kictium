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

#include <jobs/job_export_altium.h>
#include <i18n_utility.h>
#include <wx/intl.h>


JOB_EXPORT_ALTIUM::JOB_EXPORT_ALTIUM( const std::string& aType ) :
        JOB( aType, true )
{
}


wxString JOB_EXPORT_ALTIUM::GetDefaultDescription() const
{
    return _( "Export to Altium Designer" );
}


JOB_EXPORT_SCH_ALTIUM::JOB_EXPORT_SCH_ALTIUM() :
        JOB_EXPORT_ALTIUM( "sch_export_altium" )
{
}


JOB_EXPORT_PCB_ALTIUM::JOB_EXPORT_PCB_ALTIUM() :
        JOB_EXPORT_ALTIUM( "pcb_export_altium" )
{
}


JOB_SYM_EXPORT_ALTIUM::JOB_SYM_EXPORT_ALTIUM() :
        JOB_EXPORT_ALTIUM( "sym_export_altium" )
{
}


JOB_FP_EXPORT_ALTIUM::JOB_FP_EXPORT_ALTIUM() :
        JOB_EXPORT_ALTIUM( "fp_export_altium" )
{
}
