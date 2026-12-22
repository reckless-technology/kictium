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

#include "simulator_menus.h"

#include <memory>

#include <key_sequence.h>
#include <sim/simulator_frame.h>
#include <tool/actions.h>
#include <tools/sch_actions.h>


MENU_DEF SimulatorMenuBar()
{
    using M = MENU_DEF;

    // Each entry keeps the label of its action, which the simulator's menus showed before they were a tree, with a
    // mnemonic marked in it

    M file = M::Submenu( 'F', _( "&File" ),
                         { M::Item( 'N', _( "&New Analysis Tab..." ), SCH_ACTIONS::newAnalysisTab ), M::Separator(),
                           M::Item( 'O', _( "&Open Workbook..." ), SCH_ACTIONS::openWorkbook ),
                           M::Item( 'S', _( "&Save Workbook" ), SCH_ACTIONS::saveWorkbook ),
                           M::Item( 'A', _( "Save Workbook &As..." ), SCH_ACTIONS::saveWorkbookAs ), M::Separator(),
                           M::Item( 'P', _( "Export Current Plot as &PNG..." ), SCH_ACTIONS::exportPlotAsPNG ),
                           M::Item( 'C', _( "Export Current Plot as &CSV..." ), SCH_ACTIONS::exportPlotAsCSV ),
                           M::Separator(),
                           M::Item( 'B', _( "Export Current Plot to Clip&board" ), SCH_ACTIONS::exportPlotToClipboard ),
                           M::Item( 'H', _( "Export Current Plot to Sc&hematic" ), SCH_ACTIONS::exportPlotToSchematic ),
                           M::Separator(), M::Slot( 'L', _( "Close" ), SIMULATOR_MENU_SLOT::CLOSE ) } );

    M view = M::Submenu( 'V', _( "&View" ),
                         { M::CheckItem( 'P', _( "Show Simulation Side &Panel" ), SCH_ACTIONS::toggleSimSidePanel ),
                           M::CheckItem( 'C', _( "Show Simulation &Console Panel" ), SCH_ACTIONS::toggleSimConsole ),
                           M::Separator(),
                           M::Item( 'U', _( "&Undo Last Zoom" ), ACTIONS::zoomUndo ),
                           M::Item( 'R', _( "&Redo Last Zoom" ), ACTIONS::zoomRedo ),
                           M::Separator(),
                           M::Item( 'Z', _( "&Zoom In" ), ACTIONS::zoomInCenter ),
                           M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOutCenter ),
                           M::Item( 'H', _( "Zoom In &Horizontally" ), ACTIONS::zoomInHorizontally ),
                           M::Item( 'Y', _( "Zoom Out Horizontall&y" ), ACTIONS::zoomOutHorizontally ),
                           M::Item( 'V', _( "Zoom In &Vertically" ), ACTIONS::zoomInVertically ),
                           M::Item( 'T', _( "Zoom Out Ver&tically" ), ACTIONS::zoomOutVertically ),
                           M::Item( 'F', _( "Zoom to &Fit" ), ACTIONS::zoomFitScreen ),
                           M::Separator(),
                           M::CheckItem( 'G', _( "Show &Grid" ), ACTIONS::toggleGrid ),
                           M::CheckItem( 'L', _( "Show &Legend" ), SCH_ACTIONS::toggleLegend ),
                           M::CheckItem( 'D', _( "&Dotted Current/Phase" ), SCH_ACTIONS::toggleDottedSecondary ),
                           M::CheckItem( 'S', _( "&Smith Chart" ), SCH_ACTIONS::toggleSmithChart ),
                           M::CheckItem( 'K', _( "Dar&k Mode Plots" ), SCH_ACTIONS::toggleDarkModePlots ),
                           M::CheckItem( 'A', _( "Tr&ack Cursor" ), SCH_ACTIONS::toggleTrackCursor ) } );

    M simulation = M::Submenu( 'S', _( "&Simulation" ),
                               { M::Item( 'N', _( "&New Analysis Tab..." ), SCH_ACTIONS::newAnalysisTab ),
                                 M::Item( 'E', _( "&Edit Analysis Tab..." ), SCH_ACTIONS::simAnalysisProperties ),
                                 M::Item( 'R', _( "&Run Simulation" ), SCH_ACTIONS::runSimulation ), M::Separator(),
                                 M::Item( 'P', _( "&Probe Schematic..." ), SCH_ACTIONS::simProbe ),
                                 M::Item( 'T', _( "Add &Tuned Value..." ), SCH_ACTIONS::simTune ), M::Separator(),
                                 M::Item( 'U', _( "&User-defined Signals..." ), SCH_ACTIONS::editUserDefinedSignals ),
                                 M::Item( 'S', _( "Show &SPICE Netlist" ), SCH_ACTIONS::showNetlist ) } );

    M preferences = M::Submenu( 'P', _( "&Preferences" ),
                                { M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ), M::Separator(),
                                  M::Slot( 'L', _( "Language" ), SIMULATOR_MENU_SLOT::LANGUAGES ) } );

    return M::Submenu( wxEmptyString, { file, view, simulation, preferences } );
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SimulatorSequenceRoots()
{
    // S and P have no roots: they are Select and Place in the editors, and the simulator has neither (#901, as #904
    // left P without one in the Gerber viewer)
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = { { &ACTIONS::sequenceFile, 'F' },
                                                                                 { &ACTIONS::sequenceView, 'V' } };

    return roots;
}


bool SIMULATOR_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( SimulatorMenuBar() );
    aSpec.m_roots = SimulatorSequenceRoots();
    return true;
}
