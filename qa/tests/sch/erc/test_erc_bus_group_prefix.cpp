/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
 * even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not,
 * see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * @file test_erc_bus_group_prefix.cpp
 * Bus groups that differ only in their outer prefix share their members.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <schematic_utils/schematic_file_util.h>

#include <connection_graph.h>
#include <erc/erc_item.h>
#include <erc/erc_settings.h>
#include <locale_io.h>
#include <sch_marker.h>
#include <sch_screen.h>
#include <schematic.h>
#include <settings/settings_manager.h>


BOOST_AUTO_TEST_CASE( ERCBusGroupsUnderTwoPrefixesShareTheirMembers )
{
    LOCALE_IO                  locale;
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;

    KI_TEST::LoadSchematic( settings, "bus_group_prefix/bus_group_prefix", schematic );

    for( auto& [code, severity] : schematic->ErcSettings().m_ERCSeverities )
        severity = RPT_SEVERITY_IGNORE;

    schematic->ErcSettings().m_ERCSeverities[ERCE_BUS_TO_BUS_CONFLICT] = RPT_SEVERITY_ERROR;
    schematic->RebuildConnectivity();
    schematic->ConnectionGraph()->RunERC();

    std::vector<int> conflictHeights;

    for( SCH_ITEM* item : schematic->Hierarchy().at( 0 ).LastScreen()->Items().OfType( SCH_MARKER_T ) )
        conflictHeights.push_back( item->GetPosition().y );

    // Only the bus at 76.2 mm, whose two labels have no member in common
    BOOST_REQUIRE_EQUAL( conflictHeights.size(), 1 );
    BOOST_CHECK_EQUAL( conflictHeights[0], schIUScale.mmToIU( 76.2 ) );
}
