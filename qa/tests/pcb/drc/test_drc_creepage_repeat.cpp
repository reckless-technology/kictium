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

/**
 * @file
 * One board gives one creepage report (#1251).  Two paths of one length, to two tracks of a net, were told apart by
 * where things lay in memory and by which thread ended first, so the report named another track from run to run.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_item.h>
#include <drc/drc_engine.h>
#include <settings/settings_manager.h>
#include <widgets/report_severity.h>

#include <algorithm>


static std::vector<wxString> creepageReport( const wxString& aBoard )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, aBoard, board );
    BOOST_REQUIRE( board );

    std::vector<wxString>  report;
    BOARD_DESIGN_SETTINGS& bds = board->GetDesignSettings();

    BOOST_REQUIRE( bds.m_DRCEngine );

    for( int ii = DRCE_FIRST; ii <= DRCE_LAST; ++ii )
        bds.m_DRCSeverities[ii] = SEVERITY::RPT_SEVERITY_IGNORE;

    bds.m_DRCSeverities[DRCE_CREEPAGE] = SEVERITY::RPT_SEVERITY_ERROR;

    bds.m_DRCEngine->SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I&, int,
                 const std::function<void( PCB_MARKER* )>& )
            {
                if( aItem->GetErrorCode() == DRCE_CREEPAGE )
                {
                    report.push_back( aItem->GetErrorMessage( false ) + wxS( " " ) + aItem->GetMainItemID().AsString()
                                      + wxS( " " ) + aItem->GetAuxItemID().AsString() );
                }
            } );

    bds.m_DRCEngine->RunTests( EDA_UNITS::MM, true, false );
    bds.m_DRCEngine->ClearViolationHandler();
    board->SetProject( nullptr );

    std::sort( report.begin(), report.end() );
    return report;
}


BOOST_AUTO_TEST_CASE( CreepageReportsTheSameItemsInEveryRun )
{
    for( const char* name : { "issue20480/issue20480", "issue23389/issue23389", "issue24286/issue24286" } )
    {
        BOOST_TEST_CONTEXT( name )
        {
            const std::vector<wxString> first = creepageReport( name );
            BOOST_CHECK( !first.empty() );

            for( int run = 0; run < 12; ++run )
                BOOST_REQUIRE( creepageReport( name ) == first );
        }
    }
}
