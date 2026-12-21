/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
* Copyright (C) 2023 CERN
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

#include <sim/toolbars_simulator_frame.h>

#include <interaction/simulator_menus.h>
#include <sim/simulator_frame.h>
#include <tool/action_menu.h>
#include <tool/action_toolbar.h>
#include <tool/common_control.h>
#include <tool/tool_manager.h>
#include <tools/sch_actions.h>
#include <widgets/wx_menubar.h>


std::optional<TOOLBAR_CONFIGURATION> SIMULATOR_TOOLBAR_SETTINGS::DefaultToolbarConfig( TOOLBAR_LOC aToolbar )
{
    TOOLBAR_CONFIGURATION config;

    // clang-format off
    switch( aToolbar )
    {
    case TOOLBAR_LOC::LEFT:
    case TOOLBAR_LOC::RIGHT:
    case TOOLBAR_LOC::TOP_AUX:
        return std::nullopt;

    case TOOLBAR_LOC::TOP_MAIN:
        config.AppendAction( SCH_ACTIONS::openWorkbook )
              .AppendAction( SCH_ACTIONS::saveWorkbook );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::newAnalysisTab )
              .AppendAction( SCH_ACTIONS::simAnalysisProperties );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::runSimulation )
              .AppendAction( SCH_ACTIONS::stopSimulation );

        config.AppendSeparator()
              .AppendAction( ACTIONS::zoomInCenter )
              .AppendAction( ACTIONS::zoomOutCenter )
              .AppendAction( ACTIONS::zoomInHorizontally )
              .AppendAction( ACTIONS::zoomOutHorizontally )
              .AppendAction( ACTIONS::zoomInVertically )
              .AppendAction( ACTIONS::zoomOutVertically )
              .AppendAction( ACTIONS::zoomFitScreen );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::simProbe )
              .AppendAction( SCH_ACTIONS::simTune );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::editUserDefinedSignals )
              .AppendAction( SCH_ACTIONS::showNetlist );
        break;
    }

    // clang-format on
    return config;
}


void SIMULATOR_FRAME::doReCreateMenuBar()
{
    COMMON_CONTROL* tool = m_toolManager->GetTool<COMMON_CONTROL>();

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == SIMULATOR_MENU_SLOT::CLOSE )
        {
            aParent.AddClose( _( "Simulator" ) );
            return true;
        }

        // A frame without a canvas: the shared slots it has are the ones of any frame (#901)
        return FillCommonMenuSlot( *this, tool, aSlot, aNode, aParent );
    };

    WX_MENUBAR* menuBar = BuildMenuBar( SimulatorMenuBar(), tool, fillSlot );

    AddStandardHelpMenu( menuBar );

    // wxWidgets handles the OSX Application menu behind the scenes, but that means we always have to start from scratch
    // with a new wxMenuBar.
    wxMenuBar* oldMenuBar = GetMenuBar();

    SetMenuBar( menuBar );
    delete oldMenuBar;
}
