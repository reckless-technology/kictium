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

#include "symbol_menus.h"

#include <memory>

#include <key_sequence.h>
#include <symbol_edit_frame.h>
#include <tool/actions.h>
#include <tools/sch_actions.h>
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


MENU_DEF SymbolMenuBar()
{
    using M = MENU_DEF;

    // The letters are the schematic editor's (SchMenuBar()) wherever the entry is the same, so that the keys an
    // Altium user types in one editor are the keys in the other; the symbol editor's own entries take the letters
    // left over until Altium's own are recorded (#303, question 1).

    M file = M::Submenu(
            _( "&File" ),
            { M::Item( _( "&New Library..." ), ACTIONS::newLibrary ),
              M::Item( _( "Add Li&brary..." ), ACTIONS::addLibrary ),
              M::Item( _( "Edit Library S&ymbol..." ), SCH_ACTIONS::editLibSymbolWithLibEdit ), M::Separator(),
              M::Item( _( "&Save" ), ACTIONS::save ), M::Item( _( "Save &As..." ), SCH_ACTIONS::saveSymbolAs ),
              M::Item( _( "Save &Copy As..." ), SCH_ACTIONS::saveSymbolCopyAs ),
              M::Item( _( "Save A&ll" ), ACTIONS::saveAll ),
              M::Item( _( "Save Lib&rary As..." ), SCH_ACTIONS::saveLibraryAs ),
              M::Item( _( "Re&vert" ), ACTIONS::revert ), M::Separator(),
              M::Submenu( _( "&Import" ), { M::Item( _( "&Symbol..." ), SCH_ACTIONS::importSymbol ),
                                            M::Item( _( "&Graphics..." ), SCH_ACTIONS::importGraphics ) } ),
              M::Submenu( _( "&Export" ),
                          { M::Item( _( "&Symbol..." ), SCH_ACTIONS::exportSymbol ),
                            M::Item( _( "View as &PNG..." ), SCH_ACTIONS::exportSymbolView ),
                            M::Item( _( "Symbol as S&VG..." ), SCH_ACTIONS::exportSymbolAsSVG ),
                            M::Item( _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( _( "Library as &Altium..." ), ACTIONS::exportToAltium ) } ),
              M::Separator(), M::Item( _( "Co&mpare Library with File..." ), SCH_ACTIONS::compareLibraryWithFile ),
              M::Separator(), M::Item( _( "Symbol &Properties..." ), SCH_ACTIONS::symbolProperties ), M::Separator(),
              M::Slot( _( "Close" ), SYMBOL_MENU_SLOT::CLOSE ) } );

    M edit = M::Submenu( _( "&Edit" ),
                         { M::Item( _( "&Undo" ), ACTIONS::undo ),
                           M::Item( _( "&Redo" ), ACTIONS::redo ),
                           M::Separator(),
                           M::Item( _( "Cu&t" ), ACTIONS::cut ),
                           M::Item( _( "&Copy" ), ACTIONS::copy ),
                           M::Item( _( "Copy as T&ext" ), ACTIONS::copyAsText ),
                           M::Item( _( "&Paste" ), ACTIONS::paste ),
                           M::Item( _( "Delete Selecti&on" ), ACTIONS::doDelete ),
                           M::Item( _( "Dup&licate" ), ACTIONS::duplicate ),
                           M::Separator(),
                           M::Item( _( "&Delete" ), ACTIONS::deleteTool ),
                           M::Separator(),
                           M::Submenu( _( "&Move" ), { M::Item( _( "&Move" ), SCH_ACTIONS::move ),
                                                       M::Item( _( "Move &Selection" ), SCH_ACTIONS::move ).KeyOnly(),
                                                       M::Item( _( "Rotat&e Selection" ), SCH_ACTIONS::rotateCCW ),
                                                       M::Item( _( "Rotate C&lockwise" ), SCH_ACTIONS::rotateCW ),
                                                       M::Item( _( "Mirror &Horizontally" ), SCH_ACTIONS::mirrorH ),
                                                       M::Item( _( "Mirror &Vertically" ), SCH_ACTIONS::mirrorV ) } ),
                           M::Submenu( _( "&Select" ), { M::Item( _( "&All" ), ACTIONS::selectAll ),
                                                         M::Item( _( "&Inside Area" ), ACTIONS::selectSetRect ),
                                                         M::Item( _( "Lasso S&elect" ), ACTIONS::selectSetLasso ) } ),
                           M::Submenu( _( "DeSelect (&X)" ), { M::Item( _( "&All" ), ACTIONS::unselectAll ) } ),
                           M::Separator(),
                           M::Item( _( "&Find..." ), ACTIONS::find ),
                           M::Item( _( "F&ind and Replace..." ), ACTIONS::findAndReplace ),
                           M::Separator(),
                           M::Item( _( "Pin T&able..." ), SCH_ACTIONS::pinTable ),
                           M::Item( _( "S&ymbol Pin Maps..." ), SCH_ACTIONS::editSymbolPinMaps ),
                           M::Item( _( "Update Sym&bol Fields..." ), SCH_ACTIONS::updateSymbolFields ),
                           M::Item( _( "Bul&k Edit Symbol Fields..." ), SCH_ACTIONS::showLibFieldsTable ) } );

    M view = M::Submenu(
            _( "&View" ),
            { M::Item( _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( _( "&Fit All Objects" ), ACTIONS::zoomFitObjects ),
              M::Item( _( "Zoom &Area" ), ACTIONS::zoomTool ),
              M::Item( _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Item( _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( _( "&Zoom Last" ), ACTIONS::zoomUndo ), M::Item( _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(), M::Item( _( "Full &Screen" ), ACTIONS::fullScreen ), M::Separator(),
              M::Submenu( _( "&Grids" ), { M::Item( _( "Next &Grid" ), ACTIONS::gridNext ),
                                           M::Item( _( "&Reverse Grid" ), ACTIONS::gridPrev ),
                                           M::Item( _( "Grid &Visible" ), ACTIONS::toggleGrid ),
                                           M::Item( _( "&Set Grid..." ), ACTIONS::gridProperties ) } ),
              M::Item( _( "Toggle &Units" ), ACTIONS::toggleUnits ), M::Separator(),
              M::Submenu( _( "&Panels" ), { M::CheckItem( _( "&Properties" ), ACTIONS::showProperties ),
                                            M::CheckItem( _( "&Libraries" ), ACTIONS::showLibraryTree ),
                                            M::CheckItem( _( "&SCH Library" ), SCH_ACTIONS::showSchLibraryPanel ),
                                            M::CheckItem( _( "&Editor" ), SCH_ACTIONS::showSymbolModelsPanel ) } ),
              M::Item( _( "Symbol &Browser" ), ACTIONS::showSymbolBrowser ),
              M::Submenu( _( "Disp&lay" ),
                          { M::CheckItem( _( "Hidden &Pins" ), SCH_ACTIONS::showHiddenPins ),
                            M::CheckItem( _( "Hidden &Fields" ), SCH_ACTIONS::showHiddenFields ),
                            M::CheckItem( _( "Pin &Alternate Icons" ), SCH_ACTIONS::togglePinAltIcons ),
                            M::CheckItem( _( "Pin &Electrical Types" ), SCH_ACTIONS::showElectricalTypes ),
                            M::CheckItem( _( "Pin &Numbers" ), SCH_ACTIONS::showPinNumbers ) } ) } );

    // Project: Altium's Compile and the library tables
    M project = M::Submenu( _( "Proje&ct" ),
                            { M::Item( _( "&Compile (Symbol Checker)" ), SCH_ACTIONS::checkSymbol ), M::Separator(),
                              M::Item( _( "Symbol &Libraries..." ), ACTIONS::showSymbolLibTable ),
                              M::Item( _( "Configure &Paths..." ), ACTIONS::configurePaths ) } );

    // Place: the drawing items and Pin, with the schematic editor's letters for the drawing tools (P D ...)
    M place = M::Submenu(
            _( "&Place" ),
            { M::Item( _( "&Pin" ), SCH_ACTIONS::placeSymbolPin ),
              M::Item( _( "&Text String" ), SCH_ACTIONS::placeSymbolText ),
              M::Item( _( "Text &Frame" ), SCH_ACTIONS::drawSymbolTextBox ),
              M::Submenu( _( "&Drawing Tools" ), { M::Item( _( "&Line" ), SCH_ACTIONS::drawSymbolLines ),
                                                   M::Item( _( "&Rectangle" ), SCH_ACTIONS::drawRectangle ),
                                                   M::Item( _( "&Arc" ), SCH_ACTIONS::drawArc ),
                                                   M::Item( _( "F&ull Circle" ), SCH_ACTIONS::drawCircle ),
                                                   M::Item( _( "&Ellipse" ), SCH_ACTIONS::drawEllipse ),
                                                   M::Item( _( "Ellipse Ar&c" ), SCH_ACTIONS::drawEllipseArc ),
                                                   M::Item( _( "Pol&ygon" ), SCH_ACTIONS::drawSymbolPolygon ),
                                                   M::Item( _( "&Bezier" ), SCH_ACTIONS::drawBezier ) } ),
              M::Separator(), M::Item( _( "Symbol Anc&hor" ), SCH_ACTIONS::placeSymbolAnchor ) } );

    // Tools, in Altium's order (its New Component to Update Schematics), then the commands KiCad's symbol editor adds
    M tools =
            M::Submenu( _( "&Tools" ),
                        { M::Item( _( "&New Component..." ), SCH_ACTIONS::newSymbol ),
                          M::Item( _( "&Copy Component..." ), SCH_ACTIONS::saveSymbolCopyAs ),
                          M::Item( _( "&Remove Component" ), SCH_ACTIONS::deleteSymbol ),
                          M::Item( _( "Ne&w Part" ), SCH_ACTIONS::newSymbolUnit ),
                          M::Item( _( "Remo&ve Part" ), SCH_ACTIONS::removeSymbolUnit ),
                          M::Submenu( _( "M&ode" ), { M::Item( _( "&Next Mode" ), SCH_ACTIONS::cycleBodyStyle ) } ),
                          M::Item( _( "&Update Schematics" ), SCH_ACTIONS::updateSchematicsFromSymbol ), M::Separator(),
                          M::Item( _( "&Derive Component..." ), SCH_ACTIONS::deriveFromExistingSymbol ),
                          M::Item( _( "Dup&licate Component" ), SCH_ACTIONS::duplicateSymbol ),
                          M::Item( _( "Rena&me Component..." ), SCH_ACTIONS::renameSymbol ),
                          M::Item( _( "&Flatten Component" ), SCH_ACTIONS::flattenSymbol ),
                          M::Item( _( "Add to Sc&hematic" ), SCH_ACTIONS::addSymbolToSchematic ), M::Separator(),
                          M::Slot( _( "External Plugins" ), SYMBOL_MENU_SLOT::PLUGINS ),
                          M::Slot( _( "Language" ), SYMBOL_MENU_SLOT::LANGUAGES ), M::Separator().When( isNotMacOS ),
                          keyOnlyOnMacOS( M::Item( _( "&Preferences..." ), ACTIONS::openPreferences ) ) } );

    M reports = M::Submenu( _( "&Reports" ), { M::Item( _( "Show &Datasheet" ), ACTIONS::showDatasheet ) } );

    M window = M::Submenu( _( "&Window" ), { M::Item( _( "&Next Symbol Tab" ), SCH_ACTIONS::nextSymbolTab ),
                                             M::Item( _( "&Previous Symbol Tab" ), SCH_ACTIONS::prevSymbolTab ),
                                             M::Item( _( "&Close Symbol Tab" ), SCH_ACTIONS::closeSymbolTab ) } );

    // The zoom popup of the key sequences (Z), as in the schematic editor
    M zoom = M::Submenu( _( "&Zoom" ),
                         { M::Item( _( "&Window" ), ACTIONS::zoomTool ), M::Item( _( "Zoom &In" ), ACTIONS::zoomIn ),
                           M::Item( _( "Zoom &Out" ), ACTIONS::zoomOut ),
                           M::Item( _( "Selected Objects (&E)" ), ACTIONS::zoomFitSelection ),
                           M::Item( _( "&Last" ), ACTIONS::zoomUndo ),
                           M::Item( _( "&All Objects" ), ACTIONS::zoomFitObjects ),
                           M::Item( _( "Document (&S)" ), ACTIONS::zoomFitScreen ) } )
                     .KeyOnly();

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, tools, reports, window, zoom } );
}


const std::vector<MENU_OMISSION>& SymbolMenuOmissions()
{
    // "To be recorded" entries wait for Altium's behavior (#303, questions 2 to 8); the others have no counterpart
    static const std::vector<MENU_OMISSION> omissions = {
        { "T (Move Component)", nullptr,
          "to be recorded: KiCad has no move of a symbol to another library; Copy Component copies it there and "
          "Remove Component removes it here" },
        { "T (Symbol Wizard)", nullptr,
          "to be recorded: KiCad has no symbol generator; the Pin Table (Edit) enters the pins as rows" },
        { "T (Mode: adding and removing modes)", nullptr,
          "to be recorded: a symbol's body styles are named in its properties; Next Mode shows the next one" },
        { "T (Model Manager)", nullptr, "to be recorded: a KiCad symbol has one footprint, set in its properties" },
        { "T (Document Options)", nullptr,
          "to be recorded: a KiCad symbol library has no document options; the grids and units are in View" },
        { "P (IEEE Symbols)", nullptr,
          "to be recorded: KiCad draws the IEEE marks as pin shapes (inverted, clock and the others), set in a pin's "
          "properties" },
        { "the schematic editor's Design and Simulate", nullptr, "Altium's SchLib editor has neither menu" },
    };

    return omissions;
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SymbolSequenceRoots()
{
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = {
        { &ACTIONS::sequencePlace, 'P' },   { &ACTIONS::sequenceEdit, 'E' },     { &ACTIONS::sequenceMove, 'M' },
        { &ACTIONS::sequenceSelect, 'S' },  { &ACTIONS::sequenceDeselect, 'X' }, { &ACTIONS::sequenceView, 'V' },
        { &ACTIONS::sequenceProject, 'C' }, { &ACTIONS::sequenceTools, 'T' },    { &ACTIONS::sequenceReports, 'R' },
        { &ACTIONS::sequenceFile, 'F' },    { &SCH_ACTIONS::sequenceZoom, 'Z' }
    };

    return roots;
}


bool SYMBOL_EDIT_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( SymbolMenuBar() );
    aSpec.m_roots = SymbolSequenceRoots();
    return true;
}
