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

#include "footprint_menus.h"

#include <memory>

#include <footprint_edit_frame.h>
#include <interaction/pcb_menus.h>
#include <key_sequence.h>
#include <tool/actions.h>
#include <tools/pcb_actions.h>
#include <wx/intl.h>


MENU_DEF FootprintMenuBar()
{
    using M = MENU_DEF;

    // The letters are the PCB editor's (PcbMenuBar()) wherever the entry is the same, so that the keys an Altium user
    // types in one editor are the keys in the other; the footprint editor's own entries take the letters left over.

    M file = M::Submenu(
            'F', _( "&File" ),
            { M::Item( 'N', _( "&New Library..." ), ACTIONS::newLibrary ),
              M::Item( 'B', _( "Add Li&brary..." ), ACTIONS::addLibrary ),
              M::Item( 'F', _( "Edit Library &Footprint..." ), PCB_ACTIONS::editLibFpInFpEditor ), M::Separator(),
              M::Item( 'S', _( "&Save" ), ACTIONS::save ), M::Item( 'A', _( "Save &As..." ), ACTIONS::saveAs ),
              M::Item( 'V', _( "Re&vert" ), ACTIONS::revert ), M::Separator(),
              M::Submenu( 'I', _( "&Import" ),
                          { M::Item( 'F', _( "&Footprint..." ), PCB_ACTIONS::importFootprint ),
                            M::Item( 'G', _( "&Graphics..." ), PCB_ACTIONS::placeImportedGraphics ) } ),
              M::Submenu( 'E', _( "&Export" ),
                          { M::Item( 'F', _( "&Footprint..." ), PCB_ACTIONS::exportFootprint ),
                            M::Item( 'S', _( "Footprint as &SVG..." ), PCB_ACTIONS::exportFootprintAsSVG ),
                            M::Item( 'O', _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( 'A', _( "Library as &Altium..." ), ACTIONS::exportToAltium ),
                            M::Slot( 'P', _( "View as &PNG..." ), FOOTPRINT_MENU_SLOT::EXPORT_PNG ) } ),
              M::Separator(),
              M::Item( 'M', _( "Co&mpare Library with File..." ), PCB_ACTIONS::compareFpLibraryWithFile ),
              M::Separator(), M::Item( 'P', _( "&Print..." ), ACTIONS::print ), M::Separator(),
              M::Slot( 'C', _( "Close" ), FOOTPRINT_MENU_SLOT::CLOSE ) } );

    M edit = M::Submenu(
            'E', _( "&Edit" ),
            { M::Item( 'U', _( "&Undo" ), ACTIONS::undo ), M::Item( 'R', _( "&Redo" ), ACTIONS::redo ), M::Separator(),
              M::Item( 'T', _( "Cu&t" ), ACTIONS::cut ), M::Item( 'C', _( "&Copy" ), ACTIONS::copy ),
              M::Item( 'P', _( "&Paste" ), ACTIONS::paste ),
              M::Item( 'I', _( "Delete Select&ion" ), ACTIONS::doDelete ),
              M::Item( 'D', _( "&Delete" ), ACTIONS::deleteTool ),
              M::Item( 'L', _( "Dup&licate" ), ACTIONS::duplicate ), M::Separator(),
              M::Submenu( 'M', _( "&Move" ),
                          { M::Item( 'M', _( "&Move" ), PCB_ACTIONS::move ),
                            M::Item( 'S', _( "Move &Selection" ), PCB_ACTIONS::move ).KeyOnly(),
                            M::Item( 'X', _( "Move Selection by &X, Y..." ), PCB_ACTIONS::moveExact ),
                            M::Item( 'I', _( "Fl&ip Selection" ), PCB_ACTIONS::flip ),
                            M::Item( 'O', _( "R&otate Selection" ), PCB_ACTIONS::rotateCcw ) } ),
              M::Submenu( 'S', _( "&Select" ),
                          { M::Item( 'E', _( "Lasso S&elect" ), ACTIONS::selectSetLasso ),
                            M::Item( 'I', _( "&Inside Area" ), ACTIONS::selectSetRect ),
                            M::Item( 'O', _( "&Outside Area" ), PCB_ACTIONS::selectOutsideArea ),
                            M::Item( 'U', _( "To&uching Rectangle" ), PCB_ACTIONS::selectTouchingRectangle ),
                            M::Item( 'L', _( "Touching &Line" ), PCB_ACTIONS::selectTouchingLine ),
                            M::Item( 'A', _( "&All" ), ACTIONS::selectAll ), M::Separator(),
                            M::Item( 'Y', _( "All on La&yer" ), PCB_ACTIONS::selectAllOnLayer ),
                            M::Item( 'K', _( "All Loc&ked" ), PCB_ACTIONS::selectAllLocked ), M::Separator(),
                            M::Item( 'T', _( "&Toggle Selection" ), PCB_ACTIONS::toggleSelection ) } ),
              PcbDeselectMenu( 'X', _( "DeSelect (&X)" ) ), PcbDeselectMenu( 'E', _( "DeSelect (&E)" ) ).KeyOnly(),
              PcbAlignMenu(), PcbAlignKeysMenu(),
              M::Submenu( 'O', _( "&Origin" ),
                          { M::Item( 'S', _( "&Set" ), ACTIONS::gridSetOrigin ),
                            M::Item( 'R', _( "&Reset" ), ACTIONS::gridResetOrigin ),
                            M::Item( 'G', _( "&Grid Origin..." ), ACTIONS::gridOrigin ) } ) } );

    // View: the PCB editor's, with a footprint where it has a board and the panels of this editor
    M view = M::Submenu( 'V', _( "&View" ),
                         { M::Item( 'F', _( "&Fit Footprint" ), ACTIONS::zoomFitObjects ),
                           M::Item( 'D', _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
                           M::Item( 'A', _( "Zoom &Area" ), ACTIONS::zoomTool ),
                           M::Item( 'E', _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
                           M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
                           M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
                           M::Item( 'Z', _( "&Zoom Last" ), ACTIONS::zoomUndo ),
                           M::Item( 'R', _( "&Redraw" ), ACTIONS::zoomRedraw ),
                           M::Separator(),
                           M::CheckItem( 'B', _( "Flip &Board" ), PCB_ACTIONS::flipBoard ),
                           M::Separator(),
                           M::Item( 'S', _( "Full &Screen" ), ACTIONS::fullScreen ),
                           M::Slot( 'N', _( "Footprint Tabs" ), FOOTPRINT_MENU_SLOT::DOCUMENT_TABS ),
                           M::Separator(),
                           M::Submenu( 'G', _( "&Grids" ),
                                       { M::Item( 'G', _( "Next &Grid" ), ACTIONS::gridNext ),
                                         M::Item( 'R', _( "&Reverse Grid" ), ACTIONS::gridPrev ),
                                         M::Item( 'V', _( "Grid &Visible" ), ACTIONS::toggleGrid ),
                                         M::Item( 'S', _( "&Set Grid..." ), ACTIONS::gridProperties ) } ),
                           M::Item( 'U', _( "Toggle &Units" ), ACTIONS::toggleUnits ),
                           M::Separator(),
                           M::Submenu( 'P', _( "&Panels" ),
                                       { M::CheckItem( 'P', _( "&Properties" ), ACTIONS::showProperties ),
                                         M::CheckItem( 'L', _( "&Libraries" ), ACTIONS::showLibraryTree ),
                                         M::CheckItem( 'B', _( "PC&B Library" ), PCB_ACTIONS::showPcbLibraryPanel ),
                                         M::Item( 'F', _( "Selection &Filter" ), ACTIONS::showSelectionFilter ),
                                         M::Item( 'T', _( "&Toggle All Panels" ), ACTIONS::toggleAllPanes ),
                                         M::Item( 'O', _( "Panel F&ocus" ), ACTIONS::switchPanelFocus ),
                                         M::CheckItem( 'A', _( "&Appearance" ), PCB_ACTIONS::showLayersManager ),
                                         M::CheckItem( 'Y', _( "La&yer Tab Bar" ), PCB_ACTIONS::showLayerTabBar ),
                                         M::CheckItem( 'H', _( "&Heads-Up Display" ), PCB_ACTIONS::toggleHeadsUp ) } ),
                           M::Item( 'T', _( "Foo&tprint Browser" ), ACTIONS::showFootprintBrowser ),
                           M::Item( 'W', _( "3D Vie&wer" ), ACTIONS::show3DViewer ),
                           M::Submenu( 'M', _( "Drawing &Mode" ),
                                       { M::CheckItem( 'P', _( "&Pads" ), PCB_ACTIONS::padDisplayMode ),
                                         M::CheckItem( 'G', _( "&Graphics Outlines" ), PCB_ACTIONS::graphicsOutlines ),
                                         M::CheckItem( 'X', _( "Te&xt Outlines" ), PCB_ACTIONS::textOutlines ) } ),
                           M::Submenu( 'C', _( "&Contrast Mode" ),
                                       { M::CheckItem( 'H', _( "&High Contrast Mode" ), ACTIONS::highContrastMode ),
                                         M::Item( 'D', _( "&Decrease Layer Opacity" ), PCB_ACTIONS::layerAlphaDec ),
                                         M::Item( 'I', _( "&Increase Layer Opacity" ), PCB_ACTIONS::layerAlphaInc ) } ),
                           M::Slot( 'H', _( "Layer Preset Switcher" ), FOOTPRINT_MENU_SLOT::LAYER_PRESET_SWITCHER ) } );

    // Project: Altium's Compile and the library tables
    M project = M::Submenu( 'C', _( "Proje&ct" ),
                            { M::Item( 'C', _( "&Compile (Footprint Checker)" ), PCB_ACTIONS::checkFootprint ),
                              M::Separator(),
                              M::Item( 'L', _( "Footprint &Libraries..." ), ACTIONS::showFootprintLibTable ),
                              M::Item( 'P', _( "Configure &Paths..." ), ACTIONS::configurePaths ) } );

    M place = M::Submenu( 'P', _( "&Place" ),
                          { M::Item( 'P', _( "&Pad" ), PCB_ACTIONS::placePad ),
                            M::Item( 'K', _( "Rule Area (&Keepout)" ), PCB_ACTIONS::drawRuleArea ), M::Separator(),
                            M::Item( 'L', _( "&Line" ), PCB_ACTIONS::drawLine ),
                            M::Item( 'S', _( "Text &String" ), PCB_ACTIONS::placeText ),
                            M::Item( 'F', _( "&Fill (Rectangle)" ), PCB_ACTIONS::drawRectangle ),
                            M::Item( 'E', _( "R&ectangle" ), PCB_ACTIONS::drawRectangle ).KeyOnly(),
                            M::Item( 'R', _( "Solid &Region (Polygon)" ), PCB_ACTIONS::drawPolygon ),
                            M::Submenu( 'A', _( "&Arc" ),
                                        { M::Item( 'A', _( "&Arc by Center" ), PCB_ACTIONS::drawArcCenter ),
                                          M::Item( 'E', _( "Arc by &Edge" ), PCB_ACTIONS::drawArc ),
                                          M::Item( 'U', _( "F&ull Circle" ), PCB_ACTIONS::drawCircle ) } ),
                            M::Submenu( 'D', _( "&Dimension" ),
                                        { M::Item( 'L', _( "&Linear" ), PCB_ACTIONS::drawAlignedDimension ),
                                          M::Item( 'R', _( "&Radial" ), PCB_ACTIONS::drawRadialDimension ),
                                          M::Item( 'E', _( "L&eader" ), PCB_ACTIONS::drawLeader ),
                                          M::Item( 'C', _( "&Center" ), PCB_ACTIONS::drawCenterDimension ),
                                          M::Item( 'O', _( "&Orthogonal" ), PCB_ACTIONS::drawOrthogonalDimension ) } ),
                            M::Submenu( 'G', _( "Other &Graphics" ),
                                        { M::Item( 'E', _( "&Ellipse" ), PCB_ACTIONS::drawEllipse ),
                                          M::Item( 'A', _( "Ellipse &Arc" ), PCB_ACTIONS::drawEllipseArc ),
                                          M::Item( 'B', _( "&Bezier" ), PCB_ACTIONS::drawBezier ),
                                          M::Item( 'I', _( "Reference &Image..." ), PCB_ACTIONS::placeReferenceImage ),
                                          M::Item( 'X', _( "Te&xt Box" ), PCB_ACTIONS::drawTextBox ),
                                          M::Item( 'T', _( "&Table" ), PCB_ACTIONS::drawTable ),
                                          M::Item( 'P', _( "&Point" ), PCB_ACTIONS::placePoint ),
                                          M::Item( 'C', _( "Bar&code" ), PCB_ACTIONS::placeBarcode ) } ),
                            M::Separator(), M::Item( 'B', _( "3D &Body..." ), PCB_ACTIONS::manage3DBodies ),
                            M::Separator(), M::Item( 'H', _( "Footprint Anc&hor" ), PCB_ACTIONS::setAnchor ) } );

    // Tools, in Altium's order (its New Blank Footprint to Update PCB With All Footprints), then the commands KiCad's
    // footprint editor adds
    M tools = M::Submenu(
            'T', _( "&Tools" ),
            { M::Item( 'N', _( "&New Blank Footprint" ), PCB_ACTIONS::newFootprint ),
              M::Item( 'W', _( "Footprint &Wizard..." ), PCB_ACTIONS::createFootprint ),
              M::Item( 'Z', _( "IPC Compliant Footprint Wi&zard..." ), PCB_ACTIONS::ipcFootprintWizard ),
              M::Item( 'H', _( "IPC Compliant Footprints Batc&h Generator..." ),
                       PCB_ACTIONS::ipcFootprintBatchGenerator ),
              M::Item( 'M', _( "Re&move Footprint" ), PCB_ACTIONS::deleteFootprint ),
              M::Item( 'R', _( "Footprint P&roperties..." ), PCB_ACTIONS::footprintProperties ),
              M::Separator(),
              M::Item( 'B', _( "Manage 3D &Bodies for Current Footprint..." ), PCB_ACTIONS::manage3DBodies ),
              M::Separator(),
              M::Item( 'U', _( "&Update PCB With Current Footprint" ), PCB_ACTIONS::updatePcbFromCurrentFootprint ),
              M::Item( 'A', _( "Update PCB With &All Footprints" ), PCB_ACTIONS::updatePcbFromAllFootprints ),
              M::Separator(),
              M::Item( 'L', _( "&Load Footprint from PCB" ), PCB_ACTIONS::loadFpFromBoard ),
              M::Item( 'I', _( "&Insert Footprint into PCB" ), PCB_ACTIONS::saveFpToBoard ),
              M::Item( 'C', _( "&Cleanup Graphics..." ), PCB_ACTIONS::cleanupGraphics ),
              M::Item( 'F', _( "Repair &Footprint" ), PCB_ACTIONS::repairFootprint ),
              M::Submenu( 'O', _( "Edit &Objects" ),
                          { M::Item( 'G', _( "Extend &Graphic" ), PCB_ACTIONS::extendGraphic ),
                            M::Item( 'T', _( "&Trim Graphic" ), PCB_ACTIONS::trimGraphic ),
                            M::Item( 'X', _( "Te&xt and Graphics..." ), PCB_ACTIONS::editTextAndGraphics ),
                            M::Item( 'M', _( "&Mirror" ), PCB_ACTIONS::mirrorInteractive ),
                            M::Item( 'F', _( "Footprint &Fields Table..." ), PCB_ACTIONS::showLibFootprintFieldsTable ),
                            M::Item( 'P', _( "&Pad Table..." ), PCB_ACTIONS::padTable ),
                            M::Item( 'E', _( "&Enumerate Pads" ), PCB_ACTIONS::enumeratePads ) } ),
              M::Separator(),
              M::Slot( 'X', _( "External Plugins" ), FOOTPRINT_MENU_SLOT::PLUGINS ),
              M::Slot( 'G', _( "Language" ), FOOTPRINT_MENU_SLOT::LANGUAGES ),
              M::Separator().When( M::IsNotMacOS ),
              M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ).KeyOnlyOnMacOS() } );

    M reports = M::Submenu( 'R', _( "&Reports" ),
                            { M::Item( 'U', _( "Footprint &Users" ), PCB_ACTIONS::showFootprintUsers ),
                              M::Item( 'D', _( "Show &Datasheet" ), ACTIONS::showDatasheet ), M::Separator(),
                              M::Item( 'M', _( "&Measure Distance" ), ACTIONS::measureTool ) } );

    M window = M::Submenu( 'W', _( "&Window" ),
                           { M::Item( 'N', _( "&Next Footprint Tab" ), PCB_ACTIONS::nextFootprintTab ),
                             M::Item( 'P', _( "&Previous Footprint Tab" ), PCB_ACTIONS::prevFootprintTab ),
                             M::Item( 'C', _( "&Close Footprint Tab" ), PCB_ACTIONS::closeFootprintTab ) } );

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, tools, reports, window } );
}


const std::vector<MENU_OMISSION>& FootprintMenuOmissions()
{
    static const std::vector<MENU_OMISSION> omissions = {
        { "T (Manage 3D Bodies for Library, Extract 3D Models, 3D Body Placement)", nullptr,
          "KiCad edits the 3D models of one footprint (its properties, 3D Models tab); it has no library-wide manager, "
          "extractor or placement tool" },
        { "T (Convert)", nullptr,
          "Altium's conversions between primitive kinds: the footprint editor's own convert commands "
          "are on the context menu" },
        { "T (Add Designators for Assembly Drawing)", nullptr,
          "no counterpart: KiCad has no assembly drawing generator" },
        { "T (Clear Server Links, Library Splitter Wizard, SVN Database Library Maker)", nullptr,
          "no counterpart: KiCad has no server links, no splitter and no SVN database library" },
        { "T (Layer Stack Manager, Import Mechanical Layers)", nullptr,
          "no counterpart: a footprint has no layer stack, and a KiCad footprint library holds no mechanical layers" },
        { "P O", nullptr, "3D Model: the 3D Models tab (P B) holds both the models and the extruded bodies" },
    };

    return omissions;
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& FootprintSequenceRoots()
{
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = {
        { &ACTIONS::sequencePlace, 'P' },   { &ACTIONS::sequenceEdit, 'E' },     { &ACTIONS::sequenceMove, 'M' },
        { &ACTIONS::sequenceSelect, 'S' },  { &ACTIONS::sequenceDeselect, 'X' }, { &ACTIONS::sequenceAlign, 'A' },
        { &ACTIONS::sequenceView, 'V' },    { &ACTIONS::sequenceProject, 'C' },  { &ACTIONS::sequenceTools, 'T' },
        { &ACTIONS::sequenceReports, 'R' }, { &ACTIONS::sequenceFile, 'F' }
    };

    return roots;
}


bool FOOTPRINT_EDIT_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( FootprintMenuBar() );
    aSpec.m_roots = FootprintSequenceRoots();
    return true;
}
