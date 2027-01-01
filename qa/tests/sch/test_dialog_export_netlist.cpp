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

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialog_export_netlist.h>
#include <jobs/job_export_sch_netlist.h>

// The settings dialog of a netlist job shows what the job holds, whatever an earlier job's dialog was closed with:
// OK without a change leaves the job as it was.

namespace
{
/// Open the job's dialog, as showing it does, and close it with OK
void acceptUnchanged( JOB_EXPORT_SCH_NETLIST& aJob )
{
    // As the job set's panel opens it
    DIALOG_SHIM::JOB_SETTINGS_SCOPE jobSettings;

    // On the heap and released with Destroy(), as no event loop runs here
    DIALOG_EXPORT_NETLIST* dialog = new DIALOG_EXPORT_NETLIST( nullptr, nullptr, &aJob );

    dialog->InitDialog();
    BOOST_CHECK( dialog->TransferDataFromWindow() );
    dialog->SaveControlState();
    dialog->Destroy();
}
} // namespace


BOOST_AUTO_TEST_SUITE( DialogExportNetlistJob )


BOOST_AUTO_TEST_CASE( AnotherJobsSettingsStayOut )
{
    if( !KI_TEST::CanDoDisplayTests() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    KI_TEST::WINDOW_APP_FIXTURE app;

    JOB_EXPORT_SCH_NETLIST first;
    first.format = JOB_EXPORT_SCH_NETLIST::FORMAT::ORCADPCB2;
    first.SetConfiguredOutputPath( wxS( "first.net" ) );
    first.m_spiceSaveAllVoltages = false;

    JOB_EXPORT_SCH_NETLIST second;
    second.format = JOB_EXPORT_SCH_NETLIST::FORMAT::SPICE;
    second.SetConfiguredOutputPath( wxS( "second.cir" ) );
    second.m_spiceSaveAllVoltages = true;

    acceptUnchanged( first );
    acceptUnchanged( second );

    BOOST_CHECK( second.format == JOB_EXPORT_SCH_NETLIST::FORMAT::SPICE );
    BOOST_CHECK_EQUAL( second.GetConfiguredOutputPath(), wxString( "second.cir" ) );
    BOOST_CHECK_EQUAL( second.m_spiceSaveAllVoltages, true );
}


BOOST_AUTO_TEST_SUITE_END()
