/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <fstream>
#include <memory>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <wx/filename.h>

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_exclusion.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <constraints/pcb_constraint.h>
#include <footprint.h>
#include <footprint_library_adapter.h>
#include <libraries/library_manager.h>
#include <pgm_base.h>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/latin1_locale.h>
#include <pcb_group.h>
#include <pcb_marker.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <settings/settings_manager.h>
#include <zone.h>
#include <zone_filler.h>

#include <api/api_handler_fp_libraries.h>
#include <api/api_handler_pcb.h>
#include <api/common/commands/library_commands.pb.h>
#include <api/api_task_scheduler.h>
#include <api/headless_pcb_context.h>
#include <api/board/board_commands.pb.h>
#include <api/board/board_rules.pb.h>
#include <api/board/board_tasks.pb.h>
#include <api/common/commands/editor_commands.pb.h>
#include <api/common/envelope.pb.h>
#include <api/common/tasks.pb.h>
#include <api/common/types/base_types.pb.h>
#include <jobs/job_export_pcb_odb.h>


namespace
{

/// issue5830 is a four-copper-zone board with stable, human-readable zone UUIDs.
const wxString F_CU_ZONE = wxS( "00000000-0000-0000-0000-00005c07d704" );
const wxString B_CU_ZONE = wxS( "00000000-0000-0000-0000-00005c07d701" );
const wxString IN1_CU_ZONE = wxS( "00000000-0000-0000-0000-00005c07d707" );
const wxString IN2_CU_ZONE = wxS( "00000000-0000-0000-0000-00005c07d70a" );


struct API_HANDLER_PCB_FIXTURE
{
    SETTINGS_MANAGER                      m_settingsManager;
    std::unique_ptr<BOARD>                m_board;
    std::shared_ptr<HEADLESS_PCB_CONTEXT> m_context;

    // The context takes ownership of the board; the returned raw pointer lets the test inspect
    // zone state after the handler runs.
    BOARD* loadBoard( const wxString& aRelPath )
    {
        KI_TEST::LoadBoard( m_settingsManager, aRelPath, m_board );

        BOARD* board = m_board.get();
        m_context = std::make_shared<HEADLESS_PCB_CONTEXT>( std::move( m_board ), &m_settingsManager.Prj(), nullptr );
        return board;
    }

    kiapi::common::ApiRequest makeRefillRequest( BOARD* aBoard, const std::vector<wxString>& aZoneIds ) const
    {
        kiapi::board::commands::RefillZones command;
        command.mutable_board()->set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
        command.mutable_board()->set_board_filename( wxFileName( aBoard->GetFileName() ).GetFullName().ToStdString() );

        for( const wxString& id : aZoneIds )
            command.add_zones()->set_value( id.ToStdString() );

        kiapi::common::ApiRequest request;
        request.mutable_header()->set_client_name( "kicad.qa" );
        BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

        return request;
    }

    ZONE* zoneByUuid( BOARD* aBoard, const wxString& aUuid ) const
    {
        for( ZONE* zone : aBoard->Zones() )
        {
            if( zone->m_Uuid.AsString() == aUuid )
                return zone;
        }

        return nullptr;
    }

    void unfillAll( BOARD* aBoard ) const
    {
        // Start from a clean slate so a positive IsFilled() result can only come from this fill
        for( ZONE* zone : aBoard->Zones() )
        {
            zone->UnFill();
            BOOST_REQUIRE( !zone->IsFilled() );
        }
    }
};


API_RESULT sendCommand( API_HANDLER& aHandler, const google::protobuf::Message& aCommand )
{
    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( aCommand ) );

    return aHandler.Handle( request );
}


kiapi::common::ApiRequest makeBeginCommitRequest()
{
    // No header, so the pre-11.0 path assumes the PCB editor
    kiapi::common::commands::BeginCommit command;

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    return request;
}


kiapi::common::ApiRequest makeRevertRequest( BOARD* aBoard )
{
    kiapi::common::commands::RevertDocument command;
    command.mutable_document()->set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
    command.mutable_document()->set_board_filename( wxFileName( aBoard->GetFileName() ).GetFullName().ToStdString() );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    return request;
}


kiapi::common::types::DocumentSpecifier makeBoardDocument( const BOARD& aBoard )
{
    kiapi::common::types::DocumentSpecifier document;
    document.set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
    document.set_board_filename( wxFileName( aBoard.GetFileName() ).GetFullName().ToStdString() );

    return document;
}


kiapi::common::ApiRequest makeStartRefillZonesTaskRequest( const BOARD&                 aBoard,
                                                           const std::vector<wxString>& aZoneIds = {} )
{
    kiapi::board::tasks::StartRefillZonesTask command;
    *command.mutable_board() = makeBoardDocument( aBoard );

    for( const wxString& id : aZoneIds )
        command.add_zones()->set_value( id.ToStdString() );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    return request;
}


kiapi::common::ApiRequest makeStartDrcTaskRequest( const BOARD& aBoard, bool aTestSchematicParity = false,
                                                   bool aRequireZonesFilled = false )
{
    kiapi::board::tasks::StartDrcTask command;
    *command.mutable_board() = makeBoardDocument( aBoard );
    command.set_test_schematic_parity( aTestSchematicParity );
    command.set_require_zones_filled( aRequireZonesFilled );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    return request;
}


kiapi::common::ApiRequest makeGetDrcTaskResultRequest( const std::string& aToken )
{
    kiapi::board::tasks::GetDrcTaskResult command;
    command.mutable_token()->set_value( aToken );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    return request;
}


// A check's message is built whether or not it fails, so it must not take the error of a success
std::string why( const std::string& aWhen, const API_RESULT& aResult )
{
    return aResult.has_value() ? std::string() : aWhen + aResult.error().error_message();
}

} // namespace


BOOST_FIXTURE_TEST_SUITE( ApiHandlerPcb, API_HANDLER_PCB_FIXTURE )


BOOST_AUTO_TEST_CASE( OdbJobRequestMapsVariants )
{
    using PACKAGING = JOB_EXPORT_PCB_ODB::VARIANT_PACKAGING;
    kiapi::board::jobs::RunBoardJobExportODB request;
    request.add_variant_names( "var1" );
    request.add_variant_names( "var2" );
    request.set_variant( "legacy" );
    request.set_variant_packaging( kiapi::board::jobs::ODBVP_COMBINED );
    request.set_manufacturer_part_number_column( "MPN" );
    JOB_EXPORT_PCB_ODB job;
    ApplyOdbJobRequest( request, job );
    BOOST_REQUIRE_EQUAL( job.m_variantNames.size(), 2u );
    BOOST_CHECK_EQUAL( job.m_variantNames[0], wxS( "var1" ) );
    BOOST_CHECK_EQUAL( job.m_variantNames[1], wxS( "var2" ) );
    BOOST_CHECK( job.m_variantPackaging == PACKAGING::COMBINED );
    BOOST_CHECK_EQUAL( job.m_colMfgPn, wxString( wxS( "MPN" ) ) );

    kiapi::board::jobs::RunBoardJobExportODB legacyRequest;
    legacyRequest.set_variant( "legacy" );
    JOB_EXPORT_PCB_ODB legacyJob;
    ApplyOdbJobRequest( legacyRequest, legacyJob );
    BOOST_REQUIRE_EQUAL( legacyJob.m_variantNames.size(), 1u );
    BOOST_CHECK_EQUAL( legacyJob.m_variantNames[0], wxS( "legacy" ) );
    BOOST_CHECK( legacyJob.m_variantPackaging == PACKAGING::SEPARATE );
}


BOOST_AUTO_TEST_CASE( OdbJobRequestMapsExportOptions )
{
    kiapi::board::jobs::RunBoardJobExportODB request;
    request.set_origin( kiapi::board::jobs::ODBO_GRID );
    request.set_product_name( "board product" );
    request.mutable_content()->set_data_set( kiapi::board::jobs::FDS_ASSEMBLY );
    request.mutable_content()->set_sections( "KP" );
    request.mutable_content()->set_net_names( kiapi::board::jobs::FNNP_ANONYMIZE );

    JOB_EXPORT_PCB_ODB job;
    ApplyOdbJobRequest( request, job );
    BOOST_CHECK( job.m_origin == JOB_EXPORT_PCB_ODB::ORIGIN::GRID );
    BOOST_CHECK_EQUAL( job.m_productName, wxString( wxS( "board product" ) ) );
    BOOST_CHECK( job.m_dataSet == JOB_EXPORT_PCB_FAB::DATA_SET::ASSEMBLY );
    BOOST_REQUIRE( job.m_sections );
    BOOST_CHECK_EQUAL( *job.m_sections, wxString( wxS( "KP" ) ) );
    BOOST_CHECK( job.m_netNames == JOB_EXPORT_PCB_FAB::NET_NAMES::ANONYMIZE );

    kiapi::board::jobs::RunBoardJobExportODB legacy;
    JOB_EXPORT_PCB_ODB                       defaultJob;
    ApplyOdbJobRequest( legacy, defaultJob );
    BOOST_CHECK( defaultJob.m_origin == JOB_EXPORT_PCB_ODB::ORIGIN::ABSOLUTE_COORDS );
    BOOST_CHECK( defaultJob.m_dataSet == JOB_EXPORT_PCB_FAB::DATA_SET::USERDEF );
    BOOST_CHECK( defaultJob.m_netNames == JOB_EXPORT_PCB_FAB::NET_NAMES::INCLUDE );
}


BOOST_AUTO_TEST_CASE( RefillZonesSubset )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    unfillAll( board );

    API_HANDLER_PCB           handler( m_context );
    kiapi::common::ApiRequest request = makeRefillRequest( board, { F_CU_ZONE, IN1_CU_ZONE } );
    API_RESULT                result = handler.Handle( request );

    if( !result.has_value() )
    {
        BOOST_FAIL( "RefillZones returned status " << result.error().status() << ": "
                                                   << result.error().error_message() );
    }

    BOOST_CHECK_EQUAL( result->status().status(), kiapi::common::ApiStatusCode::AS_OK );

    ZONE* fCu = zoneByUuid( board, F_CU_ZONE );
    ZONE* bCu = zoneByUuid( board, B_CU_ZONE );
    ZONE* in1Cu = zoneByUuid( board, IN1_CU_ZONE );
    ZONE* in2Cu = zoneByUuid( board, IN2_CU_ZONE );

    BOOST_REQUIRE( fCu && bCu && in1Cu && in2Cu );

    // Exactly the requested zones must be filled; the others must be untouched.
    BOOST_CHECK( fCu->IsFilled() );
    BOOST_CHECK( in1Cu->IsFilled() );
    BOOST_CHECK( !bCu->IsFilled() );
    BOOST_CHECK( !in2Cu->IsFilled() );
}


BOOST_AUTO_TEST_CASE( RefillZonesSubsetRebuildsConnectivity )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    unfillAll( board );

    // Baseline ratsnest with every zone empty; the GND planes are unfilled so their pads still
    // ratsnest together.
    board->BuildConnectivity();
    const unsigned baseline = board->GetConnectivity()->GetUnconnectedCount( false );
    BOOST_REQUIRE_MESSAGE( baseline > 0, "expected an unconnected baseline with zones empty" );

    API_HANDLER_PCB           handler( m_context );
    kiapi::common::ApiRequest request = makeRefillRequest( board, { F_CU_ZONE, IN1_CU_ZONE } );
    API_RESULT                result = handler.Handle( request );

    if( !result.has_value() )
    {
        BOOST_FAIL( "RefillZones returned status " << result.error().status() << ": "
                                                   << result.error().error_message() );
    }

    const unsigned afterFill = board->GetConnectivity()->GetUnconnectedCount( false );

    // Filling the GND planes bridges GND pads that previously ratsnested, so the unconnected
    // count drops.  Push cleared the ratsnest, so if the handler skipped the connectivity
    // rebuild this would read zero instead of the reduced-but-nonzero count.
    BOOST_CHECK_MESSAGE( afterFill > 0, "connectivity was cleared, not rebuilt, after the fill" );
    BOOST_CHECK_MESSAGE( afterFill < baseline, "filling the GND planes should reduce the unconnected count ("
                                                       << afterFill << " vs baseline " << baseline << ")" );
}


BOOST_AUTO_TEST_CASE( RefillZonesAllHeadless )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    unfillAll( board );

    API_HANDLER_PCB           handler( m_context );
    kiapi::common::ApiRequest request = makeRefillRequest( board, {} );
    API_RESULT                result = handler.Handle( request );

    if( !result.has_value() )
    {
        BOOST_FAIL( "RefillZones returned status " << result.error().status() << ": "
                                                   << result.error().error_message() );
    }

    BOOST_CHECK_EQUAL( result->status().status(), kiapi::common::ApiStatusCode::AS_OK );

    // With no frame the empty-zones request must fill everything synchronously
    for( ZONE* zone : board->Zones() )
        BOOST_CHECK_MESSAGE( zone->IsFilled(), "zone " << zone->m_Uuid.AsStdString() << " not filled" );
}


BOOST_AUTO_TEST_CASE( RefillZonesUnknownIdRejected )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB           handler( m_context );
    kiapi::common::ApiRequest request = makeRefillRequest( board, { wxS( "deadbeef-0000-0000-0000-000000000000" ) } );
    API_RESULT                result = handler.Handle( request );

    BOOST_REQUIRE( !result.has_value() );
    BOOST_CHECK_EQUAL( result.error().status(), kiapi::common::ApiStatusCode::AS_BAD_REQUEST );
}


// RevertDocument reloads the board, freeing every item an in-flight client commit points at.
// The handler must refuse with AS_BUSY while a commit is open, or the pointers dangle
// (use-after-free). Latent UAF found via #24803.
BOOST_AUTO_TEST_CASE( RevertDocumentRejectedWithOpenCommit )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    // Open a client transaction, as a client staging edits would
    kiapi::common::ApiRequest beginRequest = makeBeginCommitRequest();
    BOOST_REQUIRE( handler.Handle( beginRequest ).has_value() );

    kiapi::common::ApiRequest request = makeRevertRequest( board );
    API_RESULT                result = handler.Handle( request );

    BOOST_REQUIRE( !result.has_value() );
    BOOST_CHECK_EQUAL( result.error().status(), kiapi::common::ApiStatusCode::AS_BUSY );
    BOOST_CHECK( result.error().error_message().find( "commit" ) != std::string::npos );
}


// With no open commit the guard passes; the reload then needs a running editor, so a headless
// handler reports AS_UNIMPLEMENTED. This confirms the guard does not reject the normal path.
BOOST_AUTO_TEST_CASE( RevertDocumentWithoutCommitPassesGuard )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB           handler( m_context );
    kiapi::common::ApiRequest request = makeRevertRequest( board );
    API_RESULT                result = handler.Handle( request );

    BOOST_REQUIRE( !result.has_value() );
    BOOST_CHECK_EQUAL( result.error().status(), kiapi::common::ApiStatusCode::AS_BAD_REQUEST );
}


/*
 * Long-running API tasks: StartRefillZonesTask must fill the requested zones via the task
 * scheduler and report COMPLETED; StartDrcTask must run DRC headlessly and produce a result
 * retrievable through GetDrcTaskResult.
 */

BOOST_AUTO_TEST_CASE( StartRefillZonesTaskCompletes )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    unfillAll( board );

    API_HANDLER_PCB handler( m_context );

    kiapi::board::tasks::StartRefillZonesTask command;
    command.mutable_board()->set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
    command.mutable_board()->set_board_filename( wxFileName( board->GetFileName() ).GetFullName().ToStdString() );
    command.add_zones()->set_value( F_CU_ZONE.ToStdString() );
    command.add_zones()->set_value( IN1_CU_ZONE.ToStdString() );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    API_RESULT result = handler.Handle( request );

    BOOST_REQUIRE( result.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( result->message().UnpackTo( &response ) );
    BOOST_REQUIRE( !response.token().value().empty() );

    // No event loop here: drain the scheduler synchronously until the task finishes
    API_TASK_SCHEDULER::Instance().Pump();

    auto status = API_TASK_SCHEDULER::Instance().GetStatus( response.token().value() );
    BOOST_REQUIRE( status.has_value() );
    BOOST_CHECK_EQUAL( status->state(), kiapi::common::tasks::TS_COMPLETED );

    ZONE* fCu = zoneByUuid( board, F_CU_ZONE );
    ZONE* in1Cu = zoneByUuid( board, IN1_CU_ZONE );
    ZONE* bCu = zoneByUuid( board, B_CU_ZONE );

    BOOST_REQUIRE( fCu && in1Cu && bCu );
    BOOST_CHECK( fCu->IsFilled() );
    BOOST_CHECK( in1Cu->IsFilled() );
    BOOST_CHECK( !bCu->IsFilled() );
}


BOOST_AUTO_TEST_CASE( StartRefillZonesTaskUnknownIdRejected )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    kiapi::board::tasks::StartRefillZonesTask command;
    command.mutable_board()->set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
    command.mutable_board()->set_board_filename( wxFileName( board->GetFileName() ).GetFullName().ToStdString() );
    command.add_zones()->set_value( "deadbeef-0000-0000-0000-000000000000" );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    API_RESULT result = handler.Handle( request );

    // Validation happens at request time, before any task starts
    BOOST_REQUIRE( !result.has_value() );
    BOOST_CHECK_EQUAL( result.error().status(), kiapi::common::ApiStatusCode::AS_BAD_REQUEST );
}


BOOST_AUTO_TEST_CASE( StartRefillZonesTaskEmptyListFillsAllZones )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    unfillAll( board );

    API_HANDLER_PCB handler( m_context );

    // An empty zone list means "all zones", matching the synchronous RefillZones command
    kiapi::common::ApiRequest request = makeStartRefillZonesTaskRequest( *board );
    API_RESULT                result = handler.Handle( request );
    BOOST_REQUIRE( result.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( result->message().UnpackTo( &response ) );
    BOOST_REQUIRE( !response.token().value().empty() );

    API_TASK_SCHEDULER::Instance().Pump();

    auto status = API_TASK_SCHEDULER::Instance().GetStatus( response.token().value() );
    BOOST_REQUIRE( status.has_value() );
    BOOST_CHECK_EQUAL( status->state(), kiapi::common::tasks::TS_COMPLETED );

    for( ZONE* zone : board->Zones() )
    {
        if( !zone->GetIsRuleArea() )
            BOOST_CHECK_MESSAGE( zone->IsFilled(), "zone " << zone->GetZoneName() << " was not filled" );
    }

    // Headless contexts track modification themselves; the task must report it like the
    // synchronous command so clients know the board needs saving.
    kiapi::common::commands::GetDocumentModifiedState stateCommand;
    *stateCommand.mutable_document() = makeBoardDocument( *board );

    kiapi::common::ApiRequest stateRequest;
    stateRequest.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( stateRequest.mutable_message()->PackFrom( stateCommand ) );

    API_RESULT stateResult = handler.Handle( stateRequest );
    BOOST_REQUIRE( stateResult.has_value() );

    kiapi::common::commands::GetDocumentModifiedStateResponse state;
    BOOST_REQUIRE( stateResult->message().UnpackTo( &state ) );
    BOOST_CHECK_EQUAL( state.state(), kiapi::common::commands::DMS_MODIFIED );
}


BOOST_AUTO_TEST_CASE( StartDrcTaskCompletesWithResults )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    kiapi::board::tasks::StartDrcTask command;
    command.mutable_board()->set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
    command.mutable_board()->set_board_filename( wxFileName( board->GetFileName() ).GetFullName().ToStdString() );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );

    API_RESULT result = handler.Handle( request );
    BOOST_REQUIRE( result.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( result->message().UnpackTo( &response ) );
    BOOST_REQUIRE( !response.token().value().empty() );

    API_TASK_SCHEDULER::Instance().Pump();

    auto status = API_TASK_SCHEDULER::Instance().GetStatus( response.token().value() );
    BOOST_REQUIRE( status.has_value() );
    BOOST_CHECK_EQUAL( status->state(), kiapi::common::tasks::TS_COMPLETED );

    // Fetch the result via a GetDrcTaskResult request, like a real client
    kiapi::board::tasks::GetDrcTaskResult resultRequest;
    resultRequest.mutable_token()->set_value( response.token().value() );

    kiapi::common::ApiRequest resultApiRequest;
    resultApiRequest.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( resultApiRequest.mutable_message()->PackFrom( resultRequest ) );

    API_RESULT resultResponse = handler.Handle( resultApiRequest );
    BOOST_REQUIRE( resultResponse.has_value() );

    kiapi::board::tasks::DrcTaskResult drcResult;
    BOOST_REQUIRE( resultResponse->message().UnpackTo( &drcResult ) );

    // issue5830 has unfilled zones and minimal clearances: DRC must find violations, and
    // the run must have produced board markers retrievable via the standard item API
    BOOST_CHECK_GT( drcResult.violations_size(), 0 );
    BOOST_CHECK_EQUAL( board->Markers().size(), drcResult.violations_size() );

    // Each violation entry must carry a description and a valid error type
    for( const kiapi::board::DrcMarker& violation : drcResult.violations() )
    {
        BOOST_CHECK( !violation.description().empty() );
        BOOST_CHECK( violation.error_type() != kiapi::board::DrcErrorType::DRCET_UNKNOWN );
    }
}


BOOST_AUTO_TEST_CASE( GetDrcTaskResultRejectsUnknownToken )
{
    loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    kiapi::board::tasks::GetDrcTaskResult resultRequest;
    resultRequest.mutable_token()->set_value( "deadbeef-0000-0000-0000-000000000000" );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( resultRequest ) );

    API_RESULT result = handler.Handle( request );

    BOOST_REQUIRE( !result.has_value() );
    BOOST_CHECK_EQUAL( result.error().status(), kiapi::common::ApiStatusCode::AS_BAD_REQUEST );
}


BOOST_AUTO_TEST_CASE( StartDrcTaskRequiresFilledZones )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    auto makeStartRequest = [&]() -> kiapi::common::ApiRequest
    {
        kiapi::board::tasks::StartDrcTask command;
        command.mutable_board()->set_type( kiapi::common::types::DocumentType::DOCTYPE_PCB );
        command.mutable_board()->set_board_filename( wxFileName( board->GetFileName() ).GetFullName().ToStdString() );
        command.set_require_zones_filled( true );

        kiapi::common::ApiRequest request;
        request.mutable_header()->set_client_name( "kicad.qa" );
        BOOST_REQUIRE( request.mutable_message()->PackFrom( command ) );
        return request;
    };

    // Stale zones: unfill everything; the task must refuse to run DRC
    unfillAll( board );

    kiapi::common::ApiRequest request = makeStartRequest();
    API_RESULT                result = handler.Handle( request );
    BOOST_REQUIRE( result.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( result->message().UnpackTo( &response ) );

    API_TASK_SCHEDULER::Instance().Pump();

    auto status = API_TASK_SCHEDULER::Instance().GetStatus( response.token().value() );
    BOOST_REQUIRE( status.has_value() );
    BOOST_CHECK_EQUAL( status->state(), kiapi::common::tasks::TS_FAILED );
    BOOST_CHECK( status->error_message().find( "zone" ) != std::string::npos );

    // Filled zones: the task must now run
    for( ZONE* zone : board->Zones() )
    {
        if( !zone->GetIsRuleArea() )
        {
            ZONE_FILLER        filler( board, nullptr );
            std::vector<ZONE*> toFill = { zone };
            BOOST_REQUIRE( filler.Fill( toFill ) );
        }
    }

    kiapi::common::ApiRequest request2 = makeStartRequest();
    API_RESULT                result2 = handler.Handle( request2 );
    BOOST_REQUIRE( result2.has_value() );

    kiapi::common::tasks::StartTaskResponse response2;
    BOOST_REQUIRE( result2->message().UnpackTo( &response2 ) );

    API_TASK_SCHEDULER::Instance().Pump();

    auto status2 = API_TASK_SCHEDULER::Instance().GetStatus( response2.token().value() );
    BOOST_REQUIRE( status2.has_value() );
    BOOST_CHECK_EQUAL( status2->state(), kiapi::common::tasks::TS_COMPLETED );
}


BOOST_AUTO_TEST_CASE( GetDrcTaskResultOnFailedTaskReturnsInternalError )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    unfillAll( board );

    API_HANDLER_PCB handler( m_context );

    kiapi::common::ApiRequest startRequest = makeStartDrcTaskRequest( *board, false, true /* requireFilledZones */ );
    API_RESULT                start = handler.Handle( startRequest );
    BOOST_REQUIRE( start.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( start->message().UnpackTo( &response ) );

    API_TASK_SCHEDULER::Instance().Pump();

    auto status = API_TASK_SCHEDULER::Instance().GetStatus( response.token().value() );
    BOOST_REQUIRE( status.has_value() );
    BOOST_CHECK_EQUAL( status->state(), kiapi::common::tasks::TS_FAILED );

    kiapi::common::ApiRequest resultRequest = makeGetDrcTaskResultRequest( response.token().value() );
    API_RESULT                result = handler.Handle( resultRequest );
    BOOST_REQUIRE( !result.has_value() );
    BOOST_CHECK_EQUAL( result.error().status(), kiapi::common::ApiStatusCode::AS_INTERNAL_ERROR );
    BOOST_CHECK( result.error().error_message().find( "zone" ) != std::string::npos );
}


BOOST_AUTO_TEST_CASE( StartDrcTaskWithParityWithoutKiwayFails )
{
    BOARD* board = loadBoard( wxS( "via_off_center" ) );

    // The QA loader reads boards from a stream, which leaves the board without a file name.
    // Set it so the parity lookup finds the schematic next to this board and reaches the
    // kiface step; the headless test context has no KIWAY.
    board->SetFileName( wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() ) + wxS( "via_off_center.kicad_pcb" ) );

    API_HANDLER_PCB handler( m_context );

    kiapi::common::ApiRequest startRequest = makeStartDrcTaskRequest( *board, true /* testFootprints */, false );
    API_RESULT                start = handler.Handle( startRequest );
    BOOST_REQUIRE( start.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( start->message().UnpackTo( &response ) );

    API_TASK_SCHEDULER::Instance().Pump();

    auto status = API_TASK_SCHEDULER::Instance().GetStatus( response.token().value() );
    BOOST_REQUIRE( status.has_value() );
    BOOST_CHECK_EQUAL( status->state(), kiapi::common::tasks::TS_FAILED );
    BOOST_CHECK_MESSAGE( status->error_message().find( "parity tests" ) != std::string::npos,
                         "unexpected error: " << status->error_message() );
}


BOOST_AUTO_TEST_CASE( StartTaskWhileAnotherIsRunningIsRejected )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    kiapi::common::ApiRequest startRequest = makeStartDrcTaskRequest( *board );
    API_RESULT                first = handler.Handle( startRequest );
    BOOST_REQUIRE( first.has_value() );

    kiapi::common::tasks::StartTaskResponse response;
    BOOST_REQUIRE( first->message().UnpackTo( &response ) );
    BOOST_REQUIRE( !response.token().value().empty() );

    // The DRC run event has not been pumped, so the task is still running
    kiapi::common::ApiRequest secondRequest = makeStartRefillZonesTaskRequest( *board, { F_CU_ZONE } );
    API_RESULT                second = handler.Handle( secondRequest );
    BOOST_REQUIRE( !second.has_value() );
    BOOST_CHECK_EQUAL( second.error().status(), kiapi::common::ApiStatusCode::AS_BUSY );

    // Result queries are served during a task, but report that it is not finished yet
    kiapi::common::ApiRequest runningRequest = makeGetDrcTaskResultRequest( response.token().value() );
    API_RESULT                runningResult = handler.Handle( runningRequest );
    BOOST_REQUIRE( !runningResult.has_value() );
    BOOST_CHECK_EQUAL( runningResult.error().status(), kiapi::common::ApiStatusCode::AS_BUSY );

    API_TASK_SCHEDULER::Instance().Pump();

    kiapi::common::ApiRequest finishedRequest = makeGetDrcTaskResultRequest( response.token().value() );
    API_RESULT                finishedResult = handler.Handle( finishedRequest );
    BOOST_REQUIRE( finishedResult.has_value() );
}


BOOST_AUTO_TEST_CASE( TaskQueriesAllowedDuringTask )
{
    loadBoard( wxS( "issue5830" ) );

    API_HANDLER_PCB handler( m_context );

    // Status/result retrieval is safe while a task runs
    BOOST_CHECK( handler.AllowsDuringTask( std::string( kiapi::board::tasks::GetDrcTaskResult().GetTypeName() ) ) );

    // Starting or mutating commands is not
    BOOST_CHECK( !handler.AllowsDuringTask( std::string( kiapi::board::tasks::StartDrcTask().GetTypeName() ) ) );
    BOOST_CHECK(
            !handler.AllowsDuringTask( std::string( kiapi::board::tasks::StartRefillZonesTask().GetTypeName() ) ) );
    BOOST_CHECK( !handler.AllowsDuringTask( std::string( kiapi::common::commands::GetItems().GetTypeName() ) ) );
}


BOOST_AUTO_TEST_CASE( DrcExclusionDropsMarkerReportFields )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_CLEARANCE );
    drcItem->SetItems( KIID( "12345678-1234-1234-1234-123456789abc" ), KIID( "87654321-4321-4321-4321-cba987654321" ) );

    DRC_RULE rule( wxS( "custom clearance" ) );
    drcItem->SetViolatingRule( &rule );

    PCB_MARKER* marker = new PCB_MARKER( drcItem, VECTOR2I( 1000, 1000 ) );
    board->Add( marker );
    marker->SetExcluded( true, "Test exclusion comment" );

    kiapi::board::DrcMarker msg;
    PCB_MARKER::ToProto( msg, *marker );
    BOOST_CHECK_EQUAL( msg.violating_rule(), "custom clearance" );
    BOOST_CHECK( !msg.description().empty() );
    BOOST_CHECK( msg.excluded() );

    DRC_EXCLUSION                  exclusion = DRC_EXCLUSION::FromMarker( *marker );
    const kiapi::board::DrcMarker& canonical = exclusion.ToProto().marker();

    BOOST_CHECK( canonical.violating_rule().empty() );
    BOOST_CHECK( canonical.description().empty() );
    BOOST_CHECK_EQUAL( canonical.severity(), kiapi::common::types::RuleSeverity::RS_UNKNOWN );
    BOOST_CHECK( !canonical.excluded() );

    // Canonicalization is stable across a proto round trip
    DRC_EXCLUSION roundTripped = DRC_EXCLUSION::FromProto( exclusion.ToProto() );
    BOOST_CHECK( roundTripped == exclusion );

    const kiapi::board::DrcMarker& roundTrippedMsg = roundTripped.ToProto().marker();
    BOOST_CHECK( roundTrippedMsg.violating_rule().empty() );
    BOOST_CHECK( roundTrippedMsg.description().empty() );
    BOOST_CHECK( !roundTrippedMsg.excluded() );
}


// A footprint's children are held in its frame: sent back unchanged, they must stay where they are
BOOST_AUTO_TEST_CASE( UpdateFootprintChildrenKeepsPlacement )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    FOOTPRINT* footprint = new FOOTPRINT( board );
    footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 30 ), pcbIUScale.mmToIU( 40 ) ) );
    footprint->SetOrientation( ANGLE_90 );

    PCB_TEXT* text = new PCB_TEXT( footprint );
    text->SetText( wxS( "note" ) );
    text->SetPosition( footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 3 ), 0 ) );
    text->SetTextAngle( ANGLE_45 );
    footprint->Add( text );

    PCB_SHAPE* line = new PCB_SHAPE( footprint, SHAPE_T::SEGMENT );
    line->SetLayer( F_SilkS );
    line->SetStart( footprint->GetPosition() + VECTOR2I( 0, pcbIUScale.mmToIU( 2 ) ) );
    line->SetEnd( footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 2 ) ) );
    footprint->Add( line );

    board->Add( footprint );

    const VECTOR2I  textPosition = text->GetPosition();
    const EDA_ANGLE textAngle = text->GetTextAngle();
    const VECTOR2I  start = line->GetStart();
    const VECTOR2I  end = line->GetEnd();

    kiapi::common::commands::UpdateItems command;
    *command.mutable_header()->mutable_document() = makeBoardDocument( *board );
    text->Serialize( *command.add_items() );
    line->Serialize( *command.add_items() );

    API_HANDLER_PCB handler( m_context );
    API_RESULT      result = sendCommand( handler, command );
    BOOST_REQUIRE( result.has_value() );

    kiapi::common::commands::UpdateItemsResponse response;
    BOOST_REQUIRE( result->message().UnpackTo( &response ) );
    BOOST_REQUIRE_EQUAL( response.updated_items_size(), 2 );

    for( const auto& updated : response.updated_items() )
        BOOST_CHECK_EQUAL( updated.status().code(), kiapi::common::commands::ISC_OK );

    BOOST_CHECK_EQUAL( text->GetPosition(), textPosition );
    BOOST_CHECK_EQUAL( text->GetTextAngle().AsDegrees(), textAngle.AsDegrees() );
    BOOST_CHECK_EQUAL( line->GetStart(), start );
    BOOST_CHECK_EQUAL( line->GetEnd(), end );
}


// The message has no place for a footprint's groups and constraints, so an update must not lose them
BOOST_AUTO_TEST_CASE( UpdateFootprintKeepsGroupsAndConstraints )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    FOOTPRINT* footprint = new FOOTPRINT( board );
    PCB_SHAPE* line = new PCB_SHAPE( footprint, SHAPE_T::SEGMENT );
    line->SetLayer( F_SilkS );
    line->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5 ), 0 ) );
    footprint->Add( line );

    PCB_GROUP* group = new PCB_GROUP( footprint );
    group->SetName( wxS( "outline" ) );
    footprint->Add( group );
    group->AddItem( line );

    PCB_CONSTRAINT* constraint = new PCB_CONSTRAINT( footprint, PCB_CONSTRAINT_TYPE::HORIZONTAL );
    constraint->AddMember( line->m_Uuid, CONSTRAINT_ANCHOR::WHOLE );
    footprint->Add( constraint );

    board->Add( footprint );

    const KIID footprintId = footprint->m_Uuid;
    const KIID groupId = group->m_Uuid;
    const KIID lineId = line->m_Uuid;

    kiapi::common::commands::UpdateItems command;
    *command.mutable_header()->mutable_document() = makeBoardDocument( *board );
    footprint->Serialize( *command.add_items() );

    API_HANDLER_PCB handler( m_context );
    BOOST_REQUIRE( sendCommand( handler, command ).has_value() );

    FOOTPRINT* updated = nullptr;

    for( FOOTPRINT* candidate : board->Footprints() )
    {
        if( candidate->m_Uuid == footprintId )
            updated = candidate;
    }

    BOOST_REQUIRE( updated );
    BOOST_REQUIRE_EQUAL( updated->Groups().size(), 1 );

    PCB_GROUP* kept = updated->Groups().front();
    BOOST_CHECK( kept->m_Uuid == groupId );
    BOOST_CHECK_EQUAL( kept->GetName(), wxS( "outline" ) );
    BOOST_REQUIRE_EQUAL( kept->GetItems().size(), 1 );
    BOOST_CHECK( ( *kept->GetItems().begin() )->m_Uuid == lineId );

    BOOST_CHECK_EQUAL( updated->Constraints().size(), 1 );
}


// Flipping a group flips its members, which must not be flipped again when they are named too
BOOST_AUTO_TEST_CASE( FlipGroupAndMemberFlipsOnce )
{
    BOARD* board = loadBoard( wxS( "issue5830" ) );

    PCB_SHAPE* line = new PCB_SHAPE( board, SHAPE_T::SEGMENT );
    line->SetLayer( F_SilkS );
    line->SetStart( VECTOR2I( 0, 0 ) );
    line->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5 ), 0 ) );
    board->Add( line );

    PCB_GROUP* group = new PCB_GROUP( board );
    board->Add( group );
    group->AddItem( line );

    kiapi::board::commands::FlipItems command;
    *command.mutable_header()->mutable_document() = makeBoardDocument( *board );
    command.set_direction( kiapi::board::commands::BFD_LEFT_RIGHT );
    command.add_items()->set_value( group->m_Uuid.AsStdString() );
    command.add_items()->set_value( line->m_Uuid.AsStdString() );

    API_HANDLER_PCB handler( m_context );
    API_RESULT      result = sendCommand( handler, command );
    BOOST_REQUIRE( result.has_value() );

    BOOST_CHECK_EQUAL( line->GetLayer(), B_SilkS );
}


// A request which changes nothing must not leave the client with a commit it never began
BOOST_AUTO_TEST_CASE( RequestThatChangesNothingLeavesNoCommit )
{
    BOARD*          board = loadBoard( wxS( "issue5830" ) );
    API_HANDLER_PCB handler( m_context );

    kiapi::board::commands::FlipItems flip;
    *flip.mutable_header()->mutable_document() = makeBoardDocument( *board );
    flip.set_direction( kiapi::board::commands::BFD_LEFT_RIGHT );
    flip.add_items()->set_value( "12345678-1234-1234-1234-123456789abc" );

    BOOST_REQUIRE( sendCommand( handler, flip ).has_value() );

    kiapi::common::ApiRequest begin = makeBeginCommitRequest();
    API_RESULT                begun = handler.Handle( begin );
    BOOST_REQUIRE_MESSAGE( begun.has_value(), why( "after a flip of nothing: ", begun ) );

    kiapi::common::commands::UpdateItems update;
    *update.mutable_header()->mutable_document() = makeBoardDocument( *board );

    google::protobuf::Any* unreadable = update.add_items();
    unreadable->set_type_url( "type.googleapis.com/kiapi.board.types.BoardText" );
    unreadable->set_value( "\xff\xff\xff" );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa.other" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( update ) );
    BOOST_CHECK( !handler.Handle( request ).has_value() );

    request = makeBeginCommitRequest();
    request.mutable_header()->set_client_name( "kicad.qa.other" );
    begun = handler.Handle( request );
    BOOST_CHECK_MESSAGE( begun.has_value(), why( "after an unreadable item: ", begun ) );
}


// A library's nickname arrives as UTF-8, whatever character set the computer is set to
BOOST_AUTO_TEST_CASE( ReloadLibraryOfANameOutsideAscii )
{
    KI_TEST::SCOPED_TEMP_DIR directory( wxS( "api_reload_library" ) );
    const std::string        nickname = "caf\xc3\xa9";

    {
        std::ofstream table( directory.Path() / "fp-lib-table" );
        table << "(fp_lib_table\n (version 7)\n (lib (name \"" << nickname
              << "\")(type \"KiCad\")(uri \"${KIPRJMOD}\")(options \"\")(descr \"\"))\n)\n";
    }

    LIBRARY_MANAGER& manager = Pgm().GetLibraryManager();

    if( !manager.Adapter( LIBRARY_TABLE_TYPE::FOOTPRINT ) )
    {
        manager.RegisterAdapter( LIBRARY_TABLE_TYPE::FOOTPRINT,
                                 std::make_unique<FOOTPRINT_LIBRARY_ADAPTER>( manager ) );
    }

    manager.LoadProjectTables( directory.PathStr(), { LIBRARY_TABLE_TYPE::FOOTPRINT } );

    kiapi::common::commands::ReloadLibrary command;
    command.set_type( kiapi::common::types::LT_FOOTPRINT );
    command.set_scope( kiapi::common::types::LTS_PROJECT );
    command.add_nickname( nickname );

    API_HANDLER_FP_LIBRARIES handler;

    // A guard, so that the locale is put back whatever the command throws
    const API_RESULT result = [&]()
    {
        KI_TEST::SCOPED_LATIN1_LOCALE latin1;
        return sendCommand( handler, command );
    }();

    BOOST_REQUIRE( result.has_value() );

    kiapi::common::types::LibraryCommandStatus status;
    BOOST_REQUIRE( result->message().UnpackTo( &status ) );
    BOOST_CHECK_MESSAGE( status.code() == kiapi::common::types::LibraryCommandStatus::LCS_OK, status.error_message() );
}


// A session which cannot be read must take nothing from the client's commit, and open none
BOOST_AUTO_TEST_CASE( FailedSpecctraImportLeavesCommitsAsTheyWere )
{
    BOARD*          board = loadBoard( wxS( "issue5830" ) );
    API_HANDLER_PCB handler( m_context );

    KI_TEST::SCOPED_TEMP_DIR directory( wxS( "api_specctra" ) );
    const std::string        session = ( directory.Path() / "unreadable.ses" ).string();
    std::ofstream( session ) << "(not_a_session)";

    kiapi::board::commands::ImportSpecctraSession import;
    *import.mutable_board() = makeBoardDocument( *board );
    import.set_session_path( session );

    kiapi::common::ApiRequest request;
    request.mutable_header()->set_client_name( "kicad.qa.other" );
    BOOST_REQUIRE( request.mutable_message()->PackFrom( import ) );
    BOOST_REQUIRE( !handler.Handle( request ).has_value() );

    request = makeBeginCommitRequest();
    request.mutable_header()->set_client_name( "kicad.qa.other" );
    API_RESULT begun = handler.Handle( request );
    BOOST_CHECK_MESSAGE( begun.has_value(), ( begun.has_value() ? std::string() : begun.error().error_message() ) );

    // A client which had begun a commit keeps what it did in it
    request = makeBeginCommitRequest();
    API_RESULT mine = handler.Handle( request );
    BOOST_REQUIRE( mine.has_value() );

    kiapi::common::commands::BeginCommitResponse commit;
    BOOST_REQUIRE( mine->message().UnpackTo( &commit ) );

    PCB_SHAPE line( board, SHAPE_T::SEGMENT );
    line.SetLayer( F_SilkS );
    line.SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5 ), 0 ) );

    kiapi::common::commands::CreateItems create;
    *create.mutable_header()->mutable_document() = makeBoardDocument( *board );
    line.Serialize( *create.add_items() );

    BOOST_REQUIRE( request.mutable_message()->PackFrom( create ) );
    BOOST_REQUIRE( handler.Handle( request ).has_value() );

    const size_t drawings = board->Drawings().size();

    BOOST_REQUIRE( request.mutable_message()->PackFrom( import ) );
    BOOST_REQUIRE( !handler.Handle( request ).has_value() );

    kiapi::common::commands::EndCommit end;
    *end.mutable_header()->mutable_document() = makeBoardDocument( *board );
    *end.mutable_id() = commit.id();
    end.set_action( kiapi::common::commands::CMA_COMMIT );

    BOOST_REQUIRE( request.mutable_message()->PackFrom( end ) );
    BOOST_REQUIRE( handler.Handle( request ).has_value() );

    BOOST_CHECK_EQUAL( board->Drawings().size(), drawings + 1 );
}


BOOST_AUTO_TEST_SUITE_END()
