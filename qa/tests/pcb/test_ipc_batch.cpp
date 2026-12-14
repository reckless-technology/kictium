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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include <pcb_utils/board_file_utils.h>

#include <dialogs/dialog_ipc_batch_generator.h>
#include <ipc_land_pattern/ipc_batch.h>

#include <wx/button.h>

using namespace IPC7351;

// The IPC Compliant Footprints Batch Generator's file (#303): a CSV read into the wizard's model, one footprint a row.

namespace
{
std::string sampleText()
{
    std::ifstream     file( KI_TEST::GetPcbnewTestDataDir() + "ipc_batch/sample.csv" );
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}


/// Every pad of two land patterns in the same place and of the same size, to a nanometer
void checkSamePads( const LAND_PATTERN& aActual, const LAND_PATTERN& aExpected )
{
    BOOST_REQUIRE_EQUAL( aActual.m_pads.size(), aExpected.m_pads.size() );

    for( size_t index = 0; index < aActual.m_pads.size(); ++index )
    {
        const LAND_PAD& actual = aActual.m_pads[index];
        const LAND_PAD& expected = aExpected.m_pads[index];

        BOOST_TEST_CONTEXT( "pad " << expected.m_number )
        {
            BOOST_CHECK_EQUAL( actual.m_number, expected.m_number );
            BOOST_CHECK_SMALL( actual.m_x - expected.m_x, 1e-6 );
            BOOST_CHECK_SMALL( actual.m_y - expected.m_y, 1e-6 );
            BOOST_CHECK_SMALL( actual.m_width - expected.m_width, 1e-6 );
            BOOST_CHECK_SMALL( actual.m_height - expected.m_height, 1e-6 );
        }
    }
}


/// The errors of the one row of a file of a header and that row
std::vector<std::string> rowErrors( const std::string& aHeader, const std::string& aRow )
{
    IPC_BATCH batch = ReadIpcBatch( aHeader + "\n" + aRow + "\n" );
    BOOST_REQUIRE( batch.m_errors.empty() );
    BOOST_REQUIRE_EQUAL( batch.m_rows.size(), 1u );
    return batch.m_rows[0].m_errors;
}


bool mentions( const std::vector<std::string>& aErrors, const std::string& aText )
{
    for( const std::string& error : aErrors )
    {
        if( error.find( aText ) != std::string::npos )
            return true;
    }

    return false;
}
} // namespace


BOOST_AUTO_TEST_SUITE( IpcBatch )


BOOST_AUTO_TEST_CASE( TheSampleMakesWhatTheWizardMakes )
{
    const IPC_BATCH batch = ReadIpcBatch( sampleText() );

    BOOST_REQUIRE( batch.m_errors.empty() );
    BOOST_REQUIRE_EQUAL( batch.m_rows.size(), 6u );

    for( const IPC_BATCH_ROW& row : batch.m_rows )
    {
        BOOST_TEST_CONTEXT( "line " << row.m_line )
        {
            BOOST_CHECK_MESSAGE( row.IsValid(), ( row.m_errors.empty() ? std::string() : row.m_errors.front() ) );
        }
    }

    BOOST_CHECK_EQUAL( batch.ValidCount(), 6 );

    // The first four rows are the wizard's defaults: the same footprints, by name and by every pad
    const PACKAGE_FAMILY families[] = { PACKAGE_FAMILY::CHIP, PACKAGE_FAMILY::SOIC, PACKAGE_FAMILY::QFN,
                                        PACKAGE_FAMILY::QFP };

    for( size_t index = 0; index < 4; ++index )
    {
        const LAND_PATTERN fromWizard = IPC_WIZARD_MODEL::ForFamily( families[index] ).Build();
        const LAND_PATTERN fromBatch = batch.m_rows[index].m_model.Build();

        BOOST_TEST_CONTEXT( fromWizard.m_name )
        {
            BOOST_CHECK_EQUAL( batch.m_rows[index].Name(), fromWizard.m_name );
            checkSamePads( fromBatch, fromWizard );
        }
    }

    // The rows after them: a 0402 capacitor at the Most level, and a no-lead package without a pad, named in quotes
    BOOST_CHECK_EQUAL( batch.m_rows[4].Name(), "C_0402_1005Metric_Most" );
    BOOST_CHECK( batch.m_rows[4].m_model.m_options.m_density == DENSITY_LEVEL::MOST );
    BOOST_CHECK_EQUAL( batch.m_rows[5].Name(), "QFN-16, no pad" );
    BOOST_CHECK( !batch.m_rows[5].m_model.m_leaded.m_hasExposedPad );
}


BOOST_AUTO_TEST_CASE( AFileWithoutAFamilyColumnReadsNothing )
{
    BOOST_CHECK( !ReadIpcBatch( "" ).m_errors.empty() );
    BOOST_CHECK( !ReadIpcBatch( "# only a comment\n\n" ).m_errors.empty() );

    IPC_BATCH batch = ReadIpcBatch( "Kind,Name\nChip,R1\n" );
    BOOST_CHECK( !batch.m_errors.empty() );
    BOOST_CHECK( batch.m_rows.empty() );
}


BOOST_AUTO_TEST_CASE( EachRowSaysWhatIsWrongWithIt )
{
    const std::string chip = "Family,Type,Imperial,Metric,L_min,L_max,W_min,W_max,T_min,T_max,Density";

    // A good row has no errors, and blank lines and comments are skipped
    BOOST_CHECK( rowErrors( chip, "Chip,R,0603,1608,1.5,1.7,0.7,0.95,0.15,0.4," ).empty() );

    BOOST_CHECK( mentions( rowErrors( chip, "Resistor,R,0603,1608,1.5,1.7,0.7,0.95,0.15,0.4," ), "Family" ) );
    BOOST_CHECK( mentions( rowErrors( chip, "Chip,R,0603,1608,1.5,1.7,0.7,0.95,0.15,," ), "T_max" ) );
    BOOST_CHECK( mentions( rowErrors( chip, "Chip,R,0603,1608,1.7,1.5,0.7,0.95,0.15,0.4," ), "L_min is greater" ) );
    BOOST_CHECK(
            mentions( rowErrors( chip, "Chip,R,0603,1608,1.5,1.7,0.7,wide,0.15,0.4," ), "W_max is not a number" ) );
    BOOST_CHECK( mentions( rowErrors( chip, "Chip,X,0603,1608,1.5,1.7,0.7,0.95,0.15,0.4," ), "Type" ) );
    BOOST_CHECK( mentions( rowErrors( chip, "Chip,R,0603,1608,1.5,1.7,0.7,0.95,0.15,0.4,Dense" ), "Density" ) );
    BOOST_CHECK( mentions( rowErrors( chip, "Chip,R,,,1.5,1.7,0.7,0.95,0.15,0.4," ), "Imperial and Metric" ) );

    const std::string soic = "Family,Pins,e,D_min,D_max,E1_min,E1_max,E_min,E_max,L_min,L_max,b_min,b_max";
    BOOST_CHECK( rowErrors( soic, "SOIC,4,1.27,4.8,5.0,3.8,4.0,5.8,6.2,0.4,1.27,0.31,0.51" ).empty() );
    BOOST_CHECK( mentions( rowErrors( soic, "SOIC,4.5,1.27,4.8,5.0,3.8,4.0,5.8,6.2,0.4,1.27,0.31,0.51" ), "Pins" ) );

    // A number is read in the C form whatever the locale, and the text of an error names the column
    BOOST_CHECK(
            mentions( rowErrors( soic, "SOIC,4,\"1,27\",4.8,5.0,3.8,4.0,5.8,6.2,0.4,1.27,0.31,0.51" ), "e is not" ) );
}


BOOST_AUTO_TEST_CASE( TwoRowsMayNotGiveOneName )
{
    const std::string text = "Family,Name,Type,Imperial,Metric,L_min,L_max,W_min,W_max,T_min,T_max\n"
                             "Chip,,R,0603,1608,1.5,1.7,0.7,0.95,0.15,0.4\n"
                             "# the same footprint again\n"
                             "Chip,,R,0603,1608,1.5,1.7,0.7,0.95,0.15,0.4\n"
                             "Chip,R_0603_1608Metric,R,0603,1608,1.45,1.75,0.7,0.95,0.15,0.4\n";

    IPC_BATCH batch = ReadIpcBatch( text );

    BOOST_REQUIRE_EQUAL( batch.m_rows.size(), 3u );
    BOOST_CHECK( batch.m_rows[0].IsValid() );
    BOOST_CHECK( mentions( batch.m_rows[1].m_errors, "already given by line 2" ) );
    BOOST_CHECK( mentions( batch.m_rows[2].m_errors, "already given by line 2" ) );
    BOOST_CHECK_EQUAL( batch.ValidCount(), 1 );
}


BOOST_FIXTURE_TEST_CASE( TheDialogReadsTheFileAndOffersToGenerate, KI_TEST::WINDOW_APP_FIXTURE )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    // Built and given a file as the tool does, never shown
    DIALOG_IPC_BATCH_GENERATOR* dialog = new DIALOG_IPC_BATCH_GENERATOR( nullptr, wxS( "Test" ) );
    wxWindow*                   generate = dialog->FindWindow( wxID_OK );

    BOOST_REQUIRE( generate );
    BOOST_CHECK( !generate->IsEnabled() );

    dialog->LoadFile( wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "ipc_batch/sample.csv" ) );
    BOOST_CHECK_EQUAL( dialog->GetBatch().ValidCount(), 6 );
    BOOST_CHECK( generate->IsEnabled() );

    // A file that cannot be read offers nothing
    dialog->LoadFile( wxS( "/no/such/batch.csv" ) );
    BOOST_CHECK( !dialog->GetBatch().m_errors.empty() );
    BOOST_CHECK( !generate->IsEnabled() );

    dialog->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
