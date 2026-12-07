/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include "footprint_menus.h"

#include <memory>

#include <footprint_edit_frame.h>
#include <interaction/pcb_menus.h>
#include <key_sequence.h>
#include <tool/actions.h>
#include <tools/pcb_actions.h>
#include <wx/intl.h>


// On macOS, wxWidgets moves a Preferences item into the application menu: the one at the end of Tools is kept out of
// the menus there, with its separator, and stays a key-only entry, so the keys work on every platform.
static bool isNotMacOS()
{
#ifdef __WXMAC__
    return false;
#else
    return true;
#endif
}


static MENU_DEF keyOnlyOnMacOS( const MENU_DEF& aEntry )
{
#ifdef __WXMAC__
    return aEntry.KeyOnly();
#else
    return aEntry;
#endif
}


MENU_DEF FootprintMenuBar()
{
    using M = MENU_DEF;

    // The letters are the PCB editor's (PcbMenuBar()) wherever the entry is the same, so that the keys an Altium user
    // types in one editor are the keys in the other; the footprint editor's own entries take the letters left over.

    M file = M::Submenu(
            _( "&File" ),
            { M::Item( _( "&New Library..." ), ACTIONS::newLibrary ),
              M::Item( _( "Add Li&brary..." ), ACTIONS::addLibrary ),
              M::Item( _( "Edit Library &Footprint..." ), PCB_ACTIONS::editLibFpInFpEditor ), M::Separator(),
              M::Item( _( "&Save" ), ACTIONS::save ), M::Item( _( "Save &As..." ), ACTIONS::saveAs ),
              M::Item( _( "Re&vert" ), ACTIONS::revert ), M::Separator(),
              M::Submenu( _( "&Import" ), { M::Item( _( "&Footprint..." ), PCB_ACTIONS::importFootprint ),
                                            M::Item( _( "&Graphics..." ), PCB_ACTIONS::placeImportedGraphics ) } ),
              M::Submenu( _( "&Export" ),
                          { M::Item( _( "&Footprint..." ), PCB_ACTIONS::exportFootprint ),
                            M::Item( _( "Footprint as &SVG..." ), PCB_ACTIONS::exportFootprintAsSVG ),
                            M::Item( _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( _( "Library as &Altium..." ), ACTIONS::exportToAltium ),
                            M::Slot( _( "View as &PNG..." ), FOOTPRINT_MENU_SLOT::EXPORT_PNG ) } ),
              M::Separator(), M::Item( _( "Co&mpare Library with File..." ), PCB_ACTIONS::compareFpLibraryWithFile ),
              M::Separator(), M::Item( _( "&Print..." ), ACTIONS::print ), M::Separator(),
              M::Slot( _( "Close" ), FOOTPRINT_MENU_SLOT::CLOSE ) } );

    M edit = M::Submenu(
            _( "&Edit" ),
            { M::Item( _( "&Undo" ), ACTIONS::undo ), M::Item( _( "&Redo" ), ACTIONS::redo ), M::Separator(),
              M::Item( _( "Cu&t" ), ACTIONS::cut ), M::Item( _( "&Copy" ), ACTIONS::copy ),
              M::Item( _( "&Paste" ), ACTIONS::paste ), M::Item( _( "Delete Select&ion" ), ACTIONS::doDelete ),
              M::Item( _( "&Delete" ), ACTIONS::deleteTool ), M::Item( _( "Dup&licate" ), ACTIONS::duplicate ),
              M::Separator(),
              M::Submenu( _( "&Move" ), { M::Item( _( "&Move" ), PCB_ACTIONS::move ),
                                          M::Item( _( "Move &Selection" ), PCB_ACTIONS::move ).KeyOnly(),
                                          M::Item( _( "Move Selection by &X, Y..." ), PCB_ACTIONS::moveExact ),
                                          M::Item( _( "Fl&ip Selection" ), PCB_ACTIONS::flip ),
                                          M::Item( _( "R&otate Selection" ), PCB_ACTIONS::rotateCcw ) } ),
              M::Submenu( _( "&Select" ), { M::Item( _( "Lasso S&elect" ), ACTIONS::selectSetLasso ),
                                            M::Item( _( "&Inside Area" ), ACTIONS::selectSetRect ),
                                            M::Item( _( "&Outside Area" ), PCB_ACTIONS::selectOutsideArea ),
                                            M::Item( _( "To&uching Rectangle" ), PCB_ACTIONS::selectTouchingRectangle ),
                                            M::Item( _( "Touching &Line" ), PCB_ACTIONS::selectTouchingLine ),
                                            M::Item( _( "&All" ), ACTIONS::selectAll ), M::Separator(),
                                            M::Item( _( "All on La&yer" ), PCB_ACTIONS::selectAllOnLayer ),
                                            M::Item( _( "All Loc&ked" ), PCB_ACTIONS::selectAllLocked ), M::Separator(),
                                            M::Item( _( "&Toggle Selection" ), PCB_ACTIONS::toggleSelection ) } ),
              PcbDeselectMenu( _( "DeSelect (&X)" ) ), PcbDeselectMenu( _( "DeSelect (&E)" ) ).KeyOnly(),
              PcbAlignMenu(), PcbAlignKeysMenu(),
              M::Submenu( _( "&Origin" ), { M::Item( _( "&Set" ), ACTIONS::gridSetOrigin ),
                                            M::Item( _( "&Reset" ), ACTIONS::gridResetOrigin ),
                                            M::Item( _( "&Grid Origin..." ), ACTIONS::gridOrigin ) } ) } );

    // View: the PCB editor's, with a footprint where it has a board and the panels of this editor
    M view = M::Submenu(
            _( "&View" ),
            { M::Item( _( "&Fit Footprint" ), ACTIONS::zoomFitObjects ),
              M::Item( _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( _( "Zoom &Area" ), ACTIONS::zoomTool ),
              M::Item( _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Item( _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( _( "&Zoom Last" ), ACTIONS::zoomUndo ),
              M::Item( _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(),
              M::CheckItem( _( "Flip &Board" ), PCB_ACTIONS::flipBoard ),
              M::Separator(),
              M::Item( _( "Full &Screen" ), ACTIONS::fullScreen ),
              M::Slot( _( "Footprint Tabs" ), FOOTPRINT_MENU_SLOT::DOCUMENT_TABS ),
              M::Separator(),
              M::Submenu( _( "&Grids" ), { M::Item( _( "Next &Grid" ), ACTIONS::gridNext ),
                                           M::Item( _( "&Reverse Grid" ), ACTIONS::gridPrev ),
                                           M::Item( _( "Grid &Visible" ), ACTIONS::toggleGrid ),
                                           M::Item( _( "&Set Grid..." ), ACTIONS::gridProperties ) } ),
              M::Item( _( "Toggle &Units" ), ACTIONS::toggleUnits ),
              M::Separator(),
              M::Submenu( _( "&Panels" ), { M::CheckItem( _( "&Properties" ), ACTIONS::showProperties ),
                                            M::CheckItem( _( "&Libraries" ), ACTIONS::showLibraryTree ),
                                            M::CheckItem( _( "PC&B Library" ), PCB_ACTIONS::showPcbLibraryPanel ),
                                            M::Item( _( "Selection &Filter" ), ACTIONS::showSelectionFilter ),
                                            M::Item( _( "&Toggle All Panels" ), ACTIONS::toggleAllPanes ),
                                            M::Item( _( "Panel F&ocus" ), ACTIONS::switchPanelFocus ),
                                            M::CheckItem( _( "&Appearance" ), PCB_ACTIONS::showLayersManager ),
                                            M::CheckItem( _( "La&yer Tab Bar" ), PCB_ACTIONS::showLayerTabBar ),
                                            M::CheckItem( _( "&Heads-Up Display" ), PCB_ACTIONS::toggleHeadsUp ) } ),
              M::Item( _( "Foo&tprint Browser" ), ACTIONS::showFootprintBrowser ),
              M::Item( _( "3D Vie&wer" ), ACTIONS::show3DViewer ),
              M::Submenu( _( "Drawing &Mode" ),
                          { M::CheckItem( _( "&Pads" ), PCB_ACTIONS::padDisplayMode ),
                            M::CheckItem( _( "&Graphics Outlines" ), PCB_ACTIONS::graphicsOutlines ),
                            M::CheckItem( _( "Te&xt Outlines" ), PCB_ACTIONS::textOutlines ) } ),
              M::Submenu( _( "&Contrast Mode" ),
                          { M::CheckItem( _( "&High Contrast Mode" ), ACTIONS::highContrastMode ),
                            M::Item( _( "&Decrease Layer Opacity" ), PCB_ACTIONS::layerAlphaDec ),
                            M::Item( _( "&Increase Layer Opacity" ), PCB_ACTIONS::layerAlphaInc ) } ),
              M::Slot( _( "Layer Preset Switcher" ), FOOTPRINT_MENU_SLOT::LAYER_PRESET_SWITCHER ) } );

    // Project: Altium's Compile and the library tables
    M project = M::Submenu( _( "Proje&ct" ),
                            { M::Item( _( "&Compile (Footprint Checker)" ), PCB_ACTIONS::checkFootprint ),
                              M::Separator(), M::Item( _( "Footprint &Libraries..." ), ACTIONS::showFootprintLibTable ),
                              M::Item( _( "Configure &Paths..." ), ACTIONS::configurePaths ) } );

    M place = M::Submenu(
            _( "&Place" ),
            { M::Item( _( "&Pad" ), PCB_ACTIONS::placePad ),
              M::Item( _( "Rule Area (&Keepout)" ), PCB_ACTIONS::drawRuleArea ), M::Separator(),
              M::Item( _( "&Line" ), PCB_ACTIONS::drawLine ), M::Item( _( "Text &String" ), PCB_ACTIONS::placeText ),
              M::Item( _( "&Fill (Rectangle)" ), PCB_ACTIONS::drawRectangle ),
              M::Item( _( "R&ectangle" ), PCB_ACTIONS::drawRectangle ).KeyOnly(),
              M::Item( _( "Solid &Region (Polygon)" ), PCB_ACTIONS::drawPolygon ),
              M::Submenu( _( "&Arc" ), { M::Item( _( "&Arc by Center" ), PCB_ACTIONS::drawArcCenter ),
                                         M::Item( _( "Arc by &Edge" ), PCB_ACTIONS::drawArc ),
                                         M::Item( _( "F&ull Circle" ), PCB_ACTIONS::drawCircle ) } ),
              M::Submenu( _( "&Dimension" ), { M::Item( _( "&Linear" ), PCB_ACTIONS::drawAlignedDimension ),
                                               M::Item( _( "&Radial" ), PCB_ACTIONS::drawRadialDimension ),
                                               M::Item( _( "L&eader" ), PCB_ACTIONS::drawLeader ),
                                               M::Item( _( "&Center" ), PCB_ACTIONS::drawCenterDimension ),
                                               M::Item( _( "&Orthogonal" ), PCB_ACTIONS::drawOrthogonalDimension ) } ),
              M::Submenu( _( "Other &Graphics" ),
                          { M::Item( _( "&Ellipse" ), PCB_ACTIONS::drawEllipse ),
                            M::Item( _( "Ellipse &Arc" ), PCB_ACTIONS::drawEllipseArc ),
                            M::Item( _( "&Bezier" ), PCB_ACTIONS::drawBezier ),
                            M::Item( _( "Reference &Image..." ), PCB_ACTIONS::placeReferenceImage ),
                            M::Item( _( "Te&xt Box" ), PCB_ACTIONS::drawTextBox ),
                            M::Item( _( "&Table" ), PCB_ACTIONS::drawTable ),
                            M::Item( _( "&Point" ), PCB_ACTIONS::placePoint ),
                            M::Item( _( "Bar&code" ), PCB_ACTIONS::placeBarcode ) } ),
              M::Separator(), M::Item( _( "3D &Body..." ), PCB_ACTIONS::manage3DBodies ), M::Separator(),
              M::Item( _( "Footprint Anc&hor" ), PCB_ACTIONS::setAnchor ) } );

    // Tools, in Altium's order (its New Blank Footprint to Update PCB With All Footprints), then the commands KiCad's
    // footprint editor adds
    M tools = M::Submenu(
            _( "&Tools" ),
            { M::Item( _( "&New Blank Footprint" ), PCB_ACTIONS::newFootprint ),
              M::Item( _( "Footprint &Wizard..." ), PCB_ACTIONS::createFootprint ),
              M::Item( _( "IPC Compliant Footprint Wi&zard..." ), PCB_ACTIONS::ipcFootprintWizard ),
              M::Item( _( "Re&move Footprint" ), PCB_ACTIONS::deleteFootprint ),
              M::Item( _( "Footprint P&roperties..." ), PCB_ACTIONS::footprintProperties ),
              M::Separator(),
              M::Item( _( "Manage 3D &Bodies for Current Footprint..." ), PCB_ACTIONS::manage3DBodies ),
              M::Separator(),
              M::Item( _( "&Update PCB With Current Footprint" ), PCB_ACTIONS::updatePcbFromCurrentFootprint ),
              M::Item( _( "Update PCB With &All Footprints" ), PCB_ACTIONS::updatePcbFromAllFootprints ),
              M::Separator(),
              M::Item( _( "&Load Footprint from PCB" ), PCB_ACTIONS::loadFpFromBoard ),
              M::Item( _( "&Insert Footprint into PCB" ), PCB_ACTIONS::saveFpToBoard ),
              M::Item( _( "&Cleanup Graphics..." ), PCB_ACTIONS::cleanupGraphics ),
              M::Item( _( "Repair &Footprint" ), PCB_ACTIONS::repairFootprint ),
              M::Submenu( _( "Edit &Objects" ),
                          { M::Item( _( "Extend &Graphic" ), PCB_ACTIONS::extendGraphic ),
                            M::Item( _( "&Trim Graphic" ), PCB_ACTIONS::trimGraphic ),
                            M::Item( _( "Te&xt and Graphics..." ), PCB_ACTIONS::editTextAndGraphics ),
                            M::Item( _( "&Mirror" ), PCB_ACTIONS::mirrorInteractive ),
                            M::Item( _( "Footprint &Fields Table..." ), PCB_ACTIONS::showLibFootprintFieldsTable ),
                            M::Item( _( "&Pad Table..." ), PCB_ACTIONS::padTable ),
                            M::Item( _( "&Enumerate Pads" ), PCB_ACTIONS::enumeratePads ) } ),
              M::Separator(),
              M::Slot( _( "External Plugins" ), FOOTPRINT_MENU_SLOT::PLUGINS ),
              M::Slot( _( "Language" ), FOOTPRINT_MENU_SLOT::LANGUAGES ),
              M::Separator().When( isNotMacOS ),
              keyOnlyOnMacOS( M::Item( _( "&Preferences..." ), ACTIONS::openPreferences ) ) } );

    M reports =
            M::Submenu( _( "&Reports" ), { M::Item( _( "Footprint &Users" ), PCB_ACTIONS::showFootprintUsers ),
                                           M::Item( _( "Show &Datasheet" ), ACTIONS::showDatasheet ), M::Separator(),
                                           M::Item( _( "&Measure Distance" ), ACTIONS::measureTool ) } );

    M window = M::Submenu( _( "&Window" ), { M::Item( _( "&Next Footprint Tab" ), PCB_ACTIONS::nextFootprintTab ),
                                             M::Item( _( "&Previous Footprint Tab" ), PCB_ACTIONS::prevFootprintTab ),
                                             M::Item( _( "&Close Footprint Tab" ), PCB_ACTIONS::closeFootprintTab ) } );

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, tools, reports, window } );
}


const std::vector<MENU_OMISSION>& FootprintMenuOmissions()
{
    static const std::vector<MENU_OMISSION> omissions = {
        { "T (IPC Compliant Footprints Batch generator)", nullptr,
          "a separate, later piece: it needs IPC-7351 land patterns (the issue's second part)" },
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
