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

#include "gerbview_menus.h"

#include "gerbview_frame.h"
#include <key_sequence.h>
#include <tool/actions.h>
#include <tools/gerbview_actions.h>


MENU_DEF GerbviewMenuBar()
{
    using M = MENU_DEF;

    // Each entry keeps the label the viewer's menu had before it was a tree, with a mnemonic marked in it. The two
    // submenus of View had theirs already (Units, Inactive Layer View Mode), so no entry of View takes I or U.

    M file = M::Submenu( _( "&File" ),
                         { M::Item( _( "Open &Autodetected File(s)..." ), GERBVIEW_ACTIONS::openAutodetected ),
                           M::Item( _( "Open &Gerber Plot File(s)..." ), GERBVIEW_ACTIONS::openGerber ),
                           M::Slot( _( "Open &Recent Gerber File" ), GERBVIEW_MENU_SLOT::OPEN_RECENT_GERBER ),
                           M::Item( _( "Open &Excellon Drill File(s)..." ), GERBVIEW_ACTIONS::openDrillFile ),
                           M::Slot( _( "Open Recent &Drill File" ), GERBVIEW_MENU_SLOT::OPEN_RECENT_DRILL ),
                           M::Item( _( "Open Gerber &Job File..." ), GERBVIEW_ACTIONS::openJobFile ),
                           M::Slot( _( "Open Recent Jo&b File" ), GERBVIEW_MENU_SLOT::OPEN_RECENT_JOB ),
                           M::Item( _( "Open &Zip Archive File..." ), GERBVIEW_ACTIONS::openZipFile ),
                           M::Slot( _( "Open Recent Z&ip File" ), GERBVIEW_MENU_SLOT::OPEN_RECENT_ZIP ), M::Separator(),
                           M::Item( _( "&Clear All Layers" ), GERBVIEW_ACTIONS::clearAllLayers ),
                           M::Item( _( "Re&load All Layers" ), GERBVIEW_ACTIONS::reloadAllLayers ), M::Separator(),
                           M::Item( _( "E&xport to PCB Editor..." ), GERBVIEW_ACTIONS::exportToPcbnew ), M::Separator(),
                           M::Item( _( "&Print..." ), ACTIONS::print ), M::Separator(),
                           M::Slot( _( "Quit" ), GERBVIEW_MENU_SLOT::EXIT ) } );

    M view = M::Submenu(
            _( "&View" ),
            { M::Item( _( "&Zoom In" ), ACTIONS::zoomInCenter ), M::Item( _( "Zoom &Out" ), ACTIONS::zoomOutCenter ),
              M::Item( _( "Zoom to &Fit" ), ACTIONS::zoomFitScreen ),
              M::Item( _( "Zoom to &Selection Area" ), ACTIONS::zoomTool ),
              M::Item( _( "&Refresh" ), ACTIONS::zoomRedraw ), M::Separator(),
              M::CheckItem( _( "Show &Grid" ), ACTIONS::toggleGrid ),
              M::CheckItem( _( "&Polar Coordinates" ), ACTIONS::togglePolarCoords ),
              // macOS puts its own items into this menu after ours, so the separator is needed there only
              M::Separator().When(
                      []()
                      {
                          return !M::IsNotMacOS();
                      } ),
              M::Submenu( _( "&Units" ), { M::CheckItem( _( "&Inches" ), ACTIONS::inchesUnits ),
                                           M::CheckItem( _( "&Mils" ), ACTIONS::milsUnits ),
                                           M::CheckItem( _( "Mi&llimeters" ), ACTIONS::millimetersUnits ) } ),
              M::Separator(), M::CheckItem( _( "Sketch Fl&ashed Items" ), GERBVIEW_ACTIONS::flashedDisplayOutlines ),
              M::CheckItem( _( "Ske&tch Lines" ), GERBVIEW_ACTIONS::linesDisplayOutlines ),
              M::CheckItem( _( "Sketch Pol&ygons" ), GERBVIEW_ACTIONS::polygonsDisplayOutlines ),
              M::CheckItem( _( "Show &DCodes" ), GERBVIEW_ACTIONS::dcodeDisplay ),
              M::CheckItem( _( "Ghost &Negative Objects" ), GERBVIEW_ACTIONS::negativeObjectDisplay ),
              M::CheckItem( _( "Show with Forced Opacity &Mode" ), GERBVIEW_ACTIONS::toggleForceOpacityMode ),
              M::CheckItem( _( "Show in &XOR Mode" ), GERBVIEW_ACTIONS::toggleXORMode ),
              M::CheckItem( _( "Flip Gerber &View" ), GERBVIEW_ACTIONS::flipGerberView ),
              M::Submenu( _( "&Inactive Layer View Mode" ),
                          { M::CheckItem( _( "Show Inactive Layers &Normally" ), GERBVIEW_ACTIONS::showInactiveLayers ),
                            M::CheckItem( _( "&Dim Inactive Layers" ), GERBVIEW_ACTIONS::dimInactiveLayers ),
                            M::CheckItem( _( "&Hide Inactive Layers" ), GERBVIEW_ACTIONS::hideInactiveLayers ) } ),
              M::Separator(), M::CheckItem( _( "Show &Layers Manager" ), GERBVIEW_ACTIONS::toggleLayerManager ) } );

    M tools = M::Submenu( _( "&Tools" ), { M::Item( _( "List &DCodes..." ), GERBVIEW_ACTIONS::showDCodes ),
                                           M::Item( _( "Show &Source..." ), GERBVIEW_ACTIONS::showSource ),
                                           M::Item( _( "&Measure Tool" ), ACTIONS::measureTool ), M::Separator(),
                                           M::Item( _( "&Clear Current Layer..." ), GERBVIEW_ACTIONS::clearLayer ) } );

    M preferences = M::Submenu( _( "&Preferences" ),
                                { M::Item( _( "&Preferences..." ), ACTIONS::openPreferences ), M::Separator(),
                                  M::Slot( _( "Language" ), GERBVIEW_MENU_SLOT::LANGUAGES ) } );

    return M::Submenu( wxEmptyString, { file, view, tools, preferences } );
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& GerbviewSequenceRoots()
{
    // The Preferences menu has no root: P is the Place root of the editors, and this viewer has nothing to place
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = { { &ACTIONS::sequenceFile, 'F' },
                                                                                 { &ACTIONS::sequenceView, 'V' },
                                                                                 { &ACTIONS::sequenceTools, 'T' } };

    return roots;
}


bool GERBVIEW_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( GerbviewMenuBar() );
    aSpec.m_roots = GerbviewSequenceRoots();
    return true;
}
