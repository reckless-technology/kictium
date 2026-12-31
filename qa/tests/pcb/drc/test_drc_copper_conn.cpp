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

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>
#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb_marker.h>
#include <zone.h>
#include <footprint.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <settings/settings_manager.h>
#include <utility>


namespace
{
struct DRC_REGRESSION_TEST_FIXTURE
{
    DRC_REGRESSION_TEST_FIXTURE() {}

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
};
} // namespace


BOOST_FIXTURE_TEST_CASE( DRCCopperConn, DRC_REGRESSION_TEST_FIXTURE )
{
    // Check for minimum copper connection errors

    std::vector<std::pair<wxString, int>> tests = {
        { "issue9870", 12 }, { "connection_width_rules", 3 }, { "issue12831", 0 }, { "issue14130", 0 }
    };

    for( const std::pair<wxString, int>& test : tests )
    {
        KI_TEST::LoadBoard( m_settingsManager, test.first, m_board );
        KI_TEST::FillZones( m_board.get() );

        std::vector<DRC_ITEM>  violations;
        BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

        // Disable DRC tests not useful or not handled in this testcase
        bds.m_DRCSeverities[DRCE_INVALID_OUTLINE] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_UNCONNECTED_ITEMS] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_COPPER_SLIVER] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_STARVED_THERMAL] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_DRILL_OUT_OF_RANGE] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_VIA_DIAMETER] = SEVERITY::RPT_SEVERITY_IGNORE;
        // These DRC tests are not useful and do not work because they need a footprint library
        // associated to the board
        bds.m_DRCSeverities[DRCE_LIB_FOOTPRINT_ISSUES] = SEVERITY::RPT_SEVERITY_IGNORE;
        bds.m_DRCSeverities[DRCE_LIB_FOOTPRINT_MISMATCH] = SEVERITY::RPT_SEVERITY_IGNORE;

        // Ensure that our desired error is fired
        bds.m_DRCSeverities[DRCE_CONNECTION_WIDTH] = SEVERITY::RPT_SEVERITY_ERROR;

        bds.m_DRCEngine->SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos [[maybe_unused]],
                     int                                       aLayer [[maybe_unused]],
                     const std::function<void( PCB_MARKER* )>& aPathGenerator [[maybe_unused]] )
                {
                    if( bds.GetSeverity( aItem->GetErrorCode() ) == SEVERITY::RPT_SEVERITY_ERROR )
                        violations.push_back( *aItem );
                } );

        bds.m_DRCEngine->RunTests( EDA_UNITS::MM, true, false );

        if( std::cmp_equal( violations.size(), test.second ) )
        {
            BOOST_CHECK_EQUAL( 1, 1 ); // quiet "did not check any assertions" warning
            BOOST_TEST_MESSAGE( wxString::Format( "DRC connection width: %s, passed", test.first ) );
        }
        else
        {
            UNITS_PROVIDER unitsProvider( pcbIUScale, EDA_UNITS::INCH );

            BOARD_RC_ITEM_RESOLVER resolver( *m_board );

            for( const DRC_ITEM& item : violations )
            {
                BOOST_TEST_MESSAGE( item.ShowReport( &unitsProvider, RPT_SEVERITY_ERROR, resolver ) );
            }

            BOOST_ERROR( wxString::Format( "DRC connection width: %s, failed (violations found %d expected %d)",
                                           test.first, (int) violations.size(), test.second ) );
        }
    }
}


// A zone with no net cannot be connected to anything, so its fill is not reported as isolated copper.  The fill of a
// zone whose net has nothing else still is.
BOOST_FIXTURE_TEST_CASE( DRCIsolatedCopperIgnoresZonesWithoutNet, DRC_REGRESSION_TEST_FIXTURE )
{
    m_board = std::make_unique<BOARD>();

    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( m_board.get(), &bds );
    bds.m_DRCEngine->InitEngine( wxFileName() );

    m_board->Add( new NETINFO_ITEM( m_board.get(), wxT( "LONELY" ), 1 ) );

    auto addZone = [&]( int aNet, int aLeft ) -> ZONE*
    {
        ZONE* zone = new ZONE( m_board.get() );

        zone->SetLayer( F_Cu );
        zone->SetNetCode( aNet );
        zone->Outline()->NewOutline();

        for( const auto& [x, y] : { std::pair( 0, 0 ), std::pair( 10, 0 ), std::pair( 10, 10 ), std::pair( 0, 10 ) } )
            zone->Outline()->Append( pcbIUScale.mmToIU( aLeft + x ), pcbIUScale.mmToIU( y ) );

        m_board->Add( zone );
        return zone;
    };

    ZONE* noNetZone = addZone( NETINFO_LIST::UNCONNECTED, 0 );
    ZONE* lonelyZone = addZone( 1, 50 );

    KI_TEST::FillZones( m_board.get() );

    BOOST_REQUIRE( !noNetZone->GetFilledPolysList( F_Cu )->IsEmpty() );
    BOOST_REQUIRE( !lonelyZone->GetFilledPolysList( F_Cu )->IsEmpty() );

    std::vector<KIID> isolated;

    bds.m_DRCEngine->SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos [[maybe_unused]],
                 int                                       aLayer [[maybe_unused]],
                 const std::function<void( PCB_MARKER* )>& aPathGenerator [[maybe_unused]] )
            {
                if( aItem->GetErrorCode() == DRCE_ISOLATED_COPPER )
                    isolated.push_back( aItem->GetMainItemID() );
            } );

    bds.m_DRCEngine->RunTests( EDA_UNITS::MM, true, false );

    BOOST_CHECK_EQUAL( std::count( isolated.begin(), isolated.end(), noNetZone->m_Uuid ), 0 );
    BOOST_CHECK_EQUAL( std::count( isolated.begin(), isolated.end(), lonelyZone->m_Uuid ), 1 );
}
