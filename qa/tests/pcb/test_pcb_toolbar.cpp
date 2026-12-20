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

#include <tool/actions.h>
#include <tool/ui/toolbar_configuration.h>
#include <toolbars_pcb_editor.h>
#include <tools/pcb_actions.h>

#include "../common/toolbar_checks.h"

// The PCB editor's drawing toolbar (Altium-style note, #panels-and-toolbars).

namespace
{
TOOLBAR_CONFIGURATION drawingToolbar()
{
    PCB_EDIT_TOOLBAR_SETTINGS settings;

    return settings.DefaultToolbarConfig( TOOLBAR_LOC::RIGHT ).value();
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbToolbar )

BOOST_AUTO_TEST_CASE( TheDrawingToolbarFollowsTheActiveBar )
{
    const std::vector<std::string> expected = {
        ACTIONS::showSelectionFilter.GetName(), // Selection Filter
        "Move",
        "Select",
        "Align",
        "|",
        PCB_ACTIONS::placeFootprint.GetName(), // Components
        "Routing",
        "Length tuning",
        "Via tools",                         // Pad/Via
        PCB_ACTIONS::drawZone.GetName(),     // Polygons
        PCB_ACTIONS::drawRuleArea.GetName(), // Keepout
        "Dimension objects",
        "Text objects", // String
        // The drawing tools
        PCB_ACTIONS::drawLine.GetName(),
        "Arc",
        "Circle",
        PCB_ACTIONS::drawRectangle.GetName(),
        PCB_ACTIONS::drawPolygon.GetName(),
        PCB_ACTIONS::drawBezier.GetName(),
        PCB_ACTIONS::placeReferenceImage.GetName(),
        "Constraints",
        ACTIONS::deleteTool.GetName(),
        // KiCad's own tools, after the Active Bar's
        "|",
        "PCB origins and points",
        PCB_ACTIONS::placePoint.GetName(),
        PCB_ACTIONS::placeSubGrid.GetName(),
        ACTIONS::measureTool.GetName(),
    };

    std::vector<std::string> buttons = TOOLBAR_CHECKS::Buttons( drawingToolbar() );

    BOOST_CHECK_EQUAL_COLLECTIONS( buttons.begin(), buttons.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( TheGroupsOpenWithTheEntryTheActiveBarShows )
{
    TOOLBAR_CONFIGURATION config = drawingToolbar();

    std::map<std::string, std::string> firstEntries = {
        { "Move", PCB_ACTIONS::move.GetName() },
        { "Select", ACTIONS::selectSetRect.GetName() },
        { "Align", PCB_ACTIONS::alignLeft.GetName() },
        { "Routing", PCB_ACTIONS::routeSingleTrack.GetName() },
        { "Length tuning", PCB_ACTIONS::tuneSingleTrack.GetName() },
        { "Via tools", PCB_ACTIONS::drawVia.GetName() },
    };

    size_t found = 0;

    for( const TOOLBAR_ITEM& item : config.GetToolbarItems() )
    {
        auto expected = firstEntries.find( item.m_GroupName.ToStdString() );

        if( item.m_Type == TOOLBAR_ITEM_TYPE::TB_GROUP && expected != firstEntries.end() )
        {
            BOOST_CHECK_EQUAL( item.m_GroupItems.front().m_ActionName, expected->second );
            ++found;
        }
    }

    BOOST_CHECK_EQUAL( found, firstEntries.size() );
}


BOOST_AUTO_TEST_CASE( EveryButtonHasAnIcon )
{
    TOOLBAR_CHECKS::CheckToolbarActions( drawingToolbar() );
}


BOOST_AUTO_TEST_CASE( NoGroupHasFewerThanTwoActions )
{
    TOOLBAR_CHECKS::CheckNoSmallGroups( drawingToolbar() );
}


BOOST_AUTO_TEST_CASE( ASavedToolbarWinsOverTheDefault )
{
    PCB_EDIT_TOOLBAR_SETTINGS settings;

    TOOLBAR_CONFIGURATION custom;
    custom.AppendAction( PCB_ACTIONS::drawLine );
    settings.SetStoredToolbarConfig( TOOLBAR_LOC::RIGHT, custom );

    BOOST_CHECK( TOOLBAR_CHECKS::Tokens( settings.GetToolbarConfig( TOOLBAR_LOC::RIGHT ).value() )
                 == TOOLBAR_CHECKS::Tokens( custom ) );

    // Asked for the default, it is the built-in one
    BOOST_CHECK( TOOLBAR_CHECKS::Tokens( settings.GetToolbarConfig( TOOLBAR_LOC::RIGHT, false ).value() )
                 == TOOLBAR_CHECKS::Tokens( drawingToolbar() ) );
}

BOOST_AUTO_TEST_SUITE_END()
