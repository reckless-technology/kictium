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
#include <pcbnew_utils/board_test_utils.h>

#include <atomic>
#include <functional>
#include <map>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <pcb_marker.h>
#include <settings/settings_manager.h>
#include <units_provider.h>


namespace
{
struct DRC_VIOLATION_RECORD_FIXTURE
{
    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
};
} // namespace


BOOST_AUTO_TEST_SUITE( DRCViolationRecord )


BOOST_AUTO_TEST_CASE( IdentityOfEachKindOfRule )
{
    BOOST_CHECK( DRC_RULE_IDENTITY::FromRule( nullptr ).m_kind == DRC_RULE_IDENTITY::KIND::NONE );

    DRC_RULE          custom( wxT( "Clearance_1" ) );
    DRC_RULE_IDENTITY identity = DRC_RULE_IDENTITY::FromRule( &custom );
    BOOST_CHECK( identity.m_kind == DRC_RULE_IDENTITY::KIND::CUSTOM_RULE );
    BOOST_CHECK_EQUAL( identity.m_name, wxT( "Clearance_1" ) );

    // The name shown for a net class rule is translated; the identity carries the class name itself.
    DRC_RULE netClass( wxT( "netclass 'Power'" ) );
    netClass.SetImplicitSource( DRC_IMPLICIT_SOURCE::NET_CLASS );
    netClass.m_ImplicitNetclass = wxT( "Power" );
    identity = DRC_RULE_IDENTITY::FromRule( &netClass );
    BOOST_CHECK( identity.m_kind == DRC_RULE_IDENTITY::KIND::NET_CLASS );
    BOOST_CHECK_EQUAL( identity.m_name, wxT( "Power" ) );

    DRC_RULE boardDefault( wxT( "board setup constraints" ) );
    boardDefault.SetImplicitSource( DRC_IMPLICIT_SOURCE::BOARD_SETUP_CONSTRAINT );
    identity = DRC_RULE_IDENTITY::FromRule( &boardDefault );
    BOOST_CHECK( identity.m_kind == DRC_RULE_IDENTITY::KIND::BOARD_DEFAULT );
    BOOST_CHECK( identity.m_name.IsEmpty() );

    DRC_RULE tuning( wxT( "tuning profile 'P'" ) );
    tuning.SetImplicitSource( DRC_IMPLICIT_SOURCE::TUNING_PROFILE );
    identity = DRC_RULE_IDENTITY::FromRule( &tuning );
    BOOST_CHECK( identity.m_kind == DRC_RULE_IDENTITY::KIND::OTHER_IMPLICIT );
    BOOST_CHECK_EQUAL( identity.m_name, wxT( "tuning profile 'P'" ) );
}


BOOST_AUTO_TEST_CASE( IdentitySurvivesRuleReload )
{
    DRC_ENGINE engine;
    DRC_RULE*  rule = new DRC_RULE( wxT( "Width_1" ) );

    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_TRACK_WIDTH );
    item->SetViolatingRule( rule );

    delete rule; // what a reload does to the pointer's target

    BOOST_CHECK( item->GetRuleIdentity().m_kind == DRC_RULE_IDENTITY::KIND::CUSTOM_RULE );
    BOOST_CHECK_EQUAL( item->GetRuleIdentity().m_name, wxT( "Width_1" ) );

    item->SetViolatingRule( nullptr );
    BOOST_CHECK( item->GetRuleIdentity().m_kind == DRC_RULE_IDENTITY::KIND::NONE );
}


BOOST_AUTO_TEST_CASE( MeasurementTypes )
{
    DRC_MEASUREMENT distance( 150000.0, 100000.0 );
    BOOST_CHECK( distance.m_type == DRC_MEASUREMENT::TYPE::DISTANCE );
    BOOST_CHECK_EQUAL( distance.m_required, 150000.0 );
    BOOST_CHECK_EQUAL( distance.m_actual, 100000.0 );

    DRC_MEASUREMENT area( 1.0, 2.0, EDA_DATA_TYPE::AREA );
    BOOST_CHECK( area.m_type == DRC_MEASUREMENT::TYPE::AREA );

    DRC_MEASUREMENT angle( EDA_ANGLE( 45.0, DEGREES_T ), EDA_ANGLE( 30.0, DEGREES_T ) );
    BOOST_CHECK( angle.m_type == DRC_MEASUREMENT::TYPE::DEGREES );
    BOOST_CHECK_CLOSE( angle.m_required, 45.0, 1e-9 );
    BOOST_CHECK_CLOSE( angle.m_actual, 30.0, 1e-9 );

    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
    BOOST_CHECK( !item->GetMeasurement().has_value() );
    item->SetMeasurement( distance );
    BOOST_REQUIRE( item->GetMeasurement().has_value() );
    BOOST_CHECK_EQUAL( item->GetMeasurement()->m_actual, 100000.0 );
}


// The limit is settable, applies to every code, survives a rule reload and can be put back.
BOOST_AUTO_TEST_CASE( ViolationLimitIsSettable )
{
    BOARD      board;
    DRC_ENGINE engine( &board, &board.GetDesignSettings() );

    std::atomic<int> reported( 0 );

    engine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>&, const VECTOR2I&, int, const std::function<void( PCB_MARKER* )>& )
            {
                reported.fetch_add( 1 );
            } );

    auto emitUntilCapped = [&]( int aCode )
    {
        reported = 0;

        for( int ii = 0; ii < 1000 && !engine.IsErrorLimitExceeded( aCode ); ++ii )
        {
            engine.ReportViolation( DRC_ITEM::Create( aCode ), VECTOR2I(), 0,
                                    []( PCB_MARKER* )
                                    {
                                    } );
        }

        return reported.load();
    };

    BOOST_CHECK( !engine.GetViolationLimit().has_value() );
    BOOST_CHECK_EQUAL( emitUntilCapped( DRCE_TRACK_WIDTH ), 199 );

    engine.SetViolationLimit( 7 );
    BOOST_CHECK_EQUAL( emitUntilCapped( DRCE_TRACK_WIDTH ), 7 );
    BOOST_CHECK_EQUAL( emitUntilCapped( DRCE_CLEARANCE ), 7 );

    engine.InitEngine( std::make_shared<DRC_RULE>( wxT( "Reload" ) ) );
    BOOST_CHECK_EQUAL( emitUntilCapped( DRCE_TRACK_WIDTH ), 7 );

    engine.SetViolationLimit( 500 );
    BOOST_CHECK_EQUAL( emitUntilCapped( DRCE_TRACK_WIDTH ), 500 );

    engine.SetViolationLimit( std::nullopt );
    BOOST_CHECK_EQUAL( emitUntilCapped( DRCE_TRACK_WIDTH ), 199 );
}


// Every violation whose message states a measurement carries it, and the rule identity matches the
// rule the violation points to; the numbers are the ones in the message.
BOOST_FIXTURE_TEST_CASE( ViolationsOnTestBoardsCarryTheirRecord, DRC_VIOLATION_RECORD_FIXTURE )
{
    const std::vector<wxString> boards = { "issue14334", "issue16566", "reverse_via", "issue18878",
                                           "issue22102", "issue12109", "issue6879",   "issue7267" };

    UNITS_PROVIDER unitsProvider( pcbIUScale, EDA_UNITS::MM );
    int            measured = 0;
    int            named = 0;

    for( const wxString& name : boards )
    {
        KI_TEST::LoadBoard( m_settingsManager, name, m_board );

        BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();
        bds.m_DRCSeverities[DRCE_COPPER_SLIVER] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_LIB_FOOTPRINT_ISSUES] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_LIB_FOOTPRINT_MISMATCH] = SEVERITY::RPT_SEVERITY_IGNORE;

        std::vector<DRC_ITEM> violations;

        bds.m_DRCEngine->SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I&, int,
                     const std::function<void( PCB_MARKER* )>& )
                {
                    violations.push_back( *aItem );
                } );

        bds.m_DRCEngine->RunTests( EDA_UNITS::MM, true, false );

        for( const DRC_ITEM& item : violations )
        {
            // Starved thermals state a count in their own way and are not one of the measured checks
            if( item.GetErrorCode() == DRCE_STARVED_THERMAL
                || !item.GetErrorMessage( false ).Contains( wxT( "; actual " ) ) )
            {
                continue;
            }

            BOOST_TEST_CONTEXT( name << ": " << item.GetErrorMessage( false ) )
            {
                BOOST_REQUIRE( item.GetMeasurement().has_value() );
                ++measured;

                BOOST_CHECK( item.GetRuleIdentity() == DRC_RULE_IDENTITY::FromRule( item.GetViolatingRule() ) );

                if( item.GetViolatingRule() )
                    ++named;

                const DRC_MEASUREMENT& measurement = *item.GetMeasurement();

                if( measurement.m_type == DRC_MEASUREMENT::TYPE::DISTANCE )
                {
                    wxString text = item.GetErrorMessage( false );
                    wxString actualShort = unitsProvider.MessageTextFromValue( measurement.m_actual );
                    wxString actualLong = unitsProvider.StringFromValue( measurement.m_actual, true );

                    BOOST_CHECK( text.Contains( actualShort ) || text.Contains( actualLong ) );
                }
            }
        }
    }

    BOOST_CHECK_GT( measured, 0 );
    BOOST_CHECK_GT( named, 0 );
}


BOOST_AUTO_TEST_SUITE_END()
