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


MENU_DEF SymbolMenuBar()
{
    using M = MENU_DEF;

    // The letters are Altium Designer 21.7.2's own for its SchLib editor (recorded for #303, question 1): the `&` letter
    // of a menu, and the letter a key sequence takes to the entry. A submenu whose key sequence letter is not in its
    // label, as Altium's DeSelect is reached by X, says it in the label ("DeSelect (&X)"). Entries Altium does not
    // have take the letters Altium leaves over, and those of Altium's entries still to be built are kept free.

    M file = M::Submenu(
            'F', _( "&File" ),
            { M::Item( 'N', _( "&New Library..." ), ACTIONS::newLibrary ),
              M::Item( 'B', _( "Add Li&brary..." ), ACTIONS::addLibrary ),
              M::Slot( 'C', _( "Close" ), SYMBOL_MENU_SLOT::CLOSE ), M::Separator(),
              M::Item( 'S', _( "&Save" ), ACTIONS::save ),
              M::Item( 'A', _( "Save &As..." ), SCH_ACTIONS::saveSymbolAs ),
              M::Item( 'Y', _( "Save Cop&y As..." ), SCH_ACTIONS::saveSymbolCopyAs ),
              M::Item( 'L', _( "Save A&ll" ), ACTIONS::saveAll ), M::Separator(),
              M::Item( 'R', _( "Save Lib&rary As..." ), SCH_ACTIONS::saveLibraryAs ),
              M::Item( 'V', _( "Re&vert" ), ACTIONS::revert ), M::Separator(),
              M::Submenu( 'I', _( "&Import" ),
                          { M::Item( 'S', _( "&Symbol..." ), SCH_ACTIONS::importSymbol ),
                            M::Item( 'G', _( "&Graphics..." ), SCH_ACTIONS::importGraphics ) } ),
              M::Submenu( 'E', _( "&Export" ),
                          { M::Item( 'S', _( "&Symbol..." ), SCH_ACTIONS::exportSymbol ),
                            M::Item( 'P', _( "View as &PNG..." ), SCH_ACTIONS::exportSymbolView ),
                            M::Item( 'V', _( "Symbol as S&VG..." ), SCH_ACTIONS::exportSymbolAsSVG ),
                            M::Item( 'O', _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( 'A', _( "Library as &Altium..." ), ACTIONS::exportToAltium ) } ),
              M::Separator(), M::Item( 'D', _( "E&dit Library Symbol..." ), SCH_ACTIONS::editLibSymbolWithLibEdit ),
              M::Item( 'P', _( "Symbol &Properties..." ), SCH_ACTIONS::symbolProperties ),
              M::Item( 'M', _( "Co&mpare Library with File..." ), SCH_ACTIONS::compareLibraryWithFile ) } );

    M edit = M::Submenu( 'E', _( "&Edit" ),
                         { M::Item( 'U', _( "&Undo" ), ACTIONS::undo ),
                           M::Item( 'R', _( "&Redo" ), ACTIONS::redo ),
                           M::Separator(),
                           M::Item( 'T', _( "Cu&t" ), ACTIONS::cut ),
                           M::Item( 'C', _( "&Copy" ), ACTIONS::copy ),
                           M::Item( 'E', _( "Copy as T&ext" ), ACTIONS::copyAsText ),
                           M::Item( 'P', _( "&Paste" ), ACTIONS::paste ),
                           M::Separator(),
                           M::Item( 'F', _( "&Find Text..." ), ACTIONS::find ),
                           M::Item( 'A', _( "Repl&ace Text..." ), ACTIONS::findAndReplace ),
                           M::Separator(),
                           M::Submenu( 'S', _( "&Select" ),
                                       { M::Item( 'E', _( "Lasso S&elect" ), ACTIONS::selectSetLasso ),
                                         M::Item( 'I', _( "&Inside Area" ), ACTIONS::selectSetRect ),
                                         M::Item( 'A', _( "&All" ), ACTIONS::selectAll ) } ),
                           M::Submenu( 'X', _( "DeSelect (&X)" ),
                                       { M::Item( 'A', _( "&All On Current Document" ), ACTIONS::unselectAll ) } ),
                           M::Separator(),
                           M::Item( 'D', _( "&Delete" ), ACTIONS::deleteTool ),
                           M::Item( 'O', _( "Delete Selecti&on" ), ACTIONS::doDelete ),
                           M::Item( 'L', _( "Dup&licate" ), ACTIONS::duplicate ),
                           M::Submenu( 'M', _( "&Move" ),
                                       { M::Item( 'M', _( "&Move" ), SCH_ACTIONS::move ),
                                         M::Item( 'S', _( "Move &Selection" ), SCH_ACTIONS::move ).KeyOnly(),
                                         M::Item( 'E', _( "Rotat&e Selection" ), SCH_ACTIONS::rotateCCW ),
                                         M::Item( 'L', _( "Rotate Se&lection Clockwise" ), SCH_ACTIONS::rotateCW ),
                                         M::Item( 'H', _( "Mirror &Horizontally" ), SCH_ACTIONS::mirrorH ),
                                         M::Item( 'V', _( "Mirror &Vertically" ), SCH_ACTIONS::mirrorV ) } ),
                           M::Separator(),
                           M::Item( 'I', _( "P&in Table..." ), SCH_ACTIONS::pinTable ),
                           M::Item( 'Y', _( "S&ymbol Pin Maps..." ), SCH_ACTIONS::editSymbolPinMaps ),
                           M::Item( 'B', _( "Update Sym&bol Fields..." ), SCH_ACTIONS::updateSymbolFields ),
                           M::Item( 'K', _( "Bul&k Edit Symbol Fields..." ), SCH_ACTIONS::showLibFieldsTable ) } );

    M view = M::Submenu(
            'V', _( "&View" ),
            { M::Item( 'D', _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( 'F', _( "&Fit All Objects" ), ACTIONS::zoomFitObjects ),
              M::Item( 'A', _( "&Area" ), ACTIONS::zoomTool ),
              M::Item( 'E', _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Separator(),
              M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( 'Z', _( "&Zoom Last" ), ACTIONS::zoomUndo ),
              M::Item( 'R', _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(),
              M::Item( 'S', _( "Full &Screen" ), ACTIONS::fullScreen ),
              M::Slot( 'N', _( "Symbol Tabs" ), SYMBOL_MENU_SLOT::DOCUMENT_TABS ),
              M::Separator(),
              M::Submenu( 'K', _( "Panels (&K)" ),
                          { M::CheckItem( 'P', _( "&Properties" ), ACTIONS::showProperties ),
                            M::CheckItem( 'L', _( "&Libraries" ), ACTIONS::showLibraryTree ),
                            M::CheckItem( 'S', _( "&SCH Library" ), SCH_ACTIONS::showSchLibraryPanel ),
                            M::CheckItem( 'E', _( "&Editor" ), SCH_ACTIONS::showSymbolModelsPanel ) } ),
              M::Item( 'W', _( "Symbol Bro&wser" ), ACTIONS::showSymbolBrowser ),
              M::Separator(),
              M::Submenu( 'G', _( "&Grids" ),
                          { M::Item( 'G', _( "Cycle Snap &Grid" ), ACTIONS::gridNext ),
                            M::Item( 'R', _( "Cycle Snap G&rid (Reverse)" ), ACTIONS::gridPrev ),
                            M::Item( 'V', _( "Toggle &Visible Grid" ), ACTIONS::toggleGrid ), M::Separator(),
                            M::Item( 'S', _( "Set &Snap Grid..." ), ACTIONS::gridProperties ) } ),
              M::Item( 'U', _( "Toggle &Units" ), ACTIONS::toggleUnits ),
              M::Separator(),
              M::CheckItem( 'H', _( "Show &Hidden Pins" ), SCH_ACTIONS::showHiddenPins ),
              M::Submenu( 'L', _( "Disp&lay" ),
                          { M::CheckItem( 'F', _( "Hidden &Fields" ), SCH_ACTIONS::showHiddenFields ),
                            M::CheckItem( 'A', _( "Pin &Alternate Icons" ), SCH_ACTIONS::togglePinAltIcons ),
                            M::CheckItem( 'E', _( "Pin &Electrical Types" ), SCH_ACTIONS::showElectricalTypes ),
                            M::CheckItem( 'N', _( "Pin &Numbers" ), SCH_ACTIONS::showPinNumbers ) } ) } );

    // Project: Altium's Validate PCB Project has no counterpart in a library editor; the symbol checker is Altium's
    // Component Rule Check, which is in Reports. What is left is the library tables.
    M project = M::Submenu( 'C', _( "Proje&ct" ),
                            { M::Item( 'L', _( "Symbol &Libraries..." ), ACTIONS::showSymbolLibTable ),
                              M::Item( 'P', _( "Configure &Paths..." ), ACTIONS::configurePaths ) } );

    // Place, flat as Altium's: Pin, the arcs and ellipses, the lines, the polygons and the texts
    M place = M::Submenu( 'P', _( "&Place" ),
                          { M::Item( 'P', _( "&Pin" ), SCH_ACTIONS::placeSymbolPin ), M::Separator(),
                            M::Item( 'A', _( "&Arc" ), SCH_ACTIONS::drawArc ),
                            M::Item( 'U', _( "F&ull Circle" ), SCH_ACTIONS::drawCircle ),
                            M::Item( 'I', _( "Ell&iptical Arc" ), SCH_ACTIONS::drawEllipseArc ),
                            M::Item( 'E', _( "&Ellipse" ), SCH_ACTIONS::drawEllipse ), M::Separator(),
                            M::Item( 'L', _( "&Line" ), SCH_ACTIONS::drawSymbolLines ),
                            M::Item( 'R', _( "&Rectangle" ), SCH_ACTIONS::drawRectangle ),
                            M::Item( 'O', _( "R&ound Rectangle" ), SCH_ACTIONS::drawRoundRectangle ), M::Separator(),
                            M::Item( 'Y', _( "Pol&ygon" ), SCH_ACTIONS::drawSymbolPolygon ),
                            M::Item( 'B', _( "&Bezier" ), SCH_ACTIONS::drawBezier ),
                            M::Item( 'T', _( "&Text String" ), SCH_ACTIONS::placeSymbolText ),
                            M::Item( 'F', _( "Text &Frame" ), SCH_ACTIONS::drawSymbolTextBox ), M::Separator(),
                            M::Item( 'H', _( "Symbol Anc&hor" ), SCH_ACTIONS::placeSymbolAnchor ) } );

    // Tools, in Altium's live order, then the commands KiCad's symbol editor adds
    M tools = M::Submenu(
            'T', _( "&Tools" ),
            { M::Item( 'C', _( "New &Component..." ), SCH_ACTIONS::newSymbol ),
              M::Item( 'B', _( "Sym&bol Wizard..." ), SCH_ACTIONS::showSymbolWizard ),
              M::Item( 'R', _( "&Remove Component" ), SCH_ACTIONS::deleteSymbol ), M::Separator(),
              M::Item( 'Y', _( "Cop&y Component..." ), SCH_ACTIONS::copySymbolToLibrary ),
              M::Item( 'M', _( "&Move Component..." ), SCH_ACTIONS::moveSymbolToLibrary ), M::Separator(),
              M::Item( 'W', _( "Ne&w Part" ), SCH_ACTIONS::newSymbolUnit ),
              M::Item( 'T', _( "Remove Par&t" ), SCH_ACTIONS::removeSymbolUnit ), M::Separator(),
              // Mode, as Altium's: Previous, Next, Rename; Add, Remove; the modes, the one shown
              // checked (the frame fills the list in, as it changes with the symbol)
              M::Submenu( 'E', _( "Mod&e" ),
                          { M::Item( 'P', _( "&Previous" ), SCH_ACTIONS::previousBodyStyle ),
                            M::Item( 'N', _( "&Next" ), SCH_ACTIONS::cycleBodyStyle ),
                            M::Item( 'R', _( "&Rename..." ), SCH_ACTIONS::renameBodyStyle ), M::Separator(),
                            M::Item( 'A', _( "&Add" ), SCH_ACTIONS::addBodyStyle ),
                            M::Item( 'M', _( "Re&move" ), SCH_ACTIONS::removeBodyStyle ), M::Separator(),
                            M::Slot( _( "Modes" ), SYMBOL_MENU_SLOT::MODES ).Generated() } ),
              M::Separator(), M::Item( 'A', _( "Model M&anager..." ), SCH_ACTIONS::showModelManager ),
              M::Item( 'U', _( "&Update Schematics" ), SCH_ACTIONS::updateSchematicsFromSymbol ), M::Separator(),
              M::Item( 'V', _( "Deri&ve Component..." ), SCH_ACTIONS::deriveFromExistingSymbol ),
              M::Item( 'L', _( "Dup&licate Component" ), SCH_ACTIONS::duplicateSymbol ),
              M::Item( 'N', _( "Re&name Component..." ), SCH_ACTIONS::renameSymbol ),
              M::Item( 'F', _( "&Flatten Component" ), SCH_ACTIONS::flattenSymbol ),
              M::Item( 'H', _( "Add to Sc&hematic" ), SCH_ACTIONS::addSymbolToSchematic ), M::Separator(),
              M::Item( 'D', _( "&Document Options..." ), SCH_ACTIONS::showLibraryOptions ), M::Separator(),
              M::Slot( 'X', _( "External Plugins" ), SYMBOL_MENU_SLOT::PLUGINS ),
              M::Slot( 'G', _( "Language" ), SYMBOL_MENU_SLOT::LANGUAGES ), M::Separator().When( M::IsNotMacOS ),
              M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ).KeyOnlyOnMacOS() } );

    // Reports: Altium's Component Rule Check is the symbol checker; Show Datasheet is KiCad's own
    M reports = M::Submenu( 'R', _( "&Reports" ),
                            { M::Item( 'R', _( "Component &Rule Check..." ), SCH_ACTIONS::checkSymbol ), M::Separator(),
                              M::Item( 'D', _( "Show &Datasheet" ), ACTIONS::showDatasheet ) } );

    M window = M::Submenu( 'W', _( "&Window" ),
                           { M::Item( 'N', _( "&Next Symbol Tab" ), SCH_ACTIONS::nextSymbolTab ),
                             M::Item( 'P', _( "&Previous Symbol Tab" ), SCH_ACTIONS::prevSymbolTab ),
                             M::Item( 'C', _( "&Close Symbol Tab" ), SCH_ACTIONS::closeSymbolTab ) } );

    // The zoom popup of the key sequences (Z), as in the schematic editor
    M zoom = M::Submenu( 'Z', _( "&Zoom" ),
                         { M::Item( 'W', _( "&Window" ), ACTIONS::zoomTool ),
                           M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomIn ),
                           M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOut ),
                           M::Item( 'E', _( "Selected Objects (&E)" ), ACTIONS::zoomFitSelection ),
                           M::Item( 'L', _( "&Last" ), ACTIONS::zoomUndo ),
                           M::Item( 'A', _( "&All Objects" ), ACTIONS::zoomFitObjects ),
                           M::Item( 'S', _( "Document (&S)" ), ACTIONS::zoomFitScreen ) } )
                     .KeyOnly();

    // D alone shows the datasheet, KiCad's stock key: the editor has no Design menu, so it lends the Design root's
    // letter to this entry (#952). Reports > Show Datasheet keeps R D.
    M datasheet = M::Item( 'D', _( "Show &Datasheet" ), ACTIONS::showDatasheet ).KeyOnly();

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, tools, reports, window, zoom, datasheet } );
}


const std::vector<MENU_OMISSION>& SymbolMenuOmissions()
{
    // Altium's SchLib editor entries that the tree does not have (#303, questions 1 to 8), each with its reason
    static const std::vector<MENU_OMISSION> omissions = {
        { "T O (Find Component)", nullptr, "no KiCad counterpart; the SCH Library panel lists the library's symbols" },
        { "T N (Parameter Manager)", nullptr,
          "no KiCad counterpart; Bulk Edit Symbol Fields (Edit) edits the fields of the library's symbols" },
        { "T X (XSpice Model Wizard)", nullptr,
          "no KiCad counterpart; the simulation model is chosen in the Editor pane" },
        { "T (Update Parameters From Database)", nullptr,
          "no KiCad counterpart: the symbol editor reads no fields from a database" },
        { "T (Generate SimModel Files)", nullptr, "no KiCad counterpart: a KiCad symbol refers to its model's file" },
        { "T (Clear Server Links, SVN Database Library Maker)", nullptr,
          "no KiCad counterpart: Altium's vault and its SVN database libraries" },
        { "T S (Library Splitter Wizard)", nullptr,
          "no KiCad counterpart; Copy Component copies a symbol to another library" },
        { "T F (Configure Pin Swapping)", nullptr, "no KiCad counterpart; the pin maps are in Edit" },
        { "P (IEEE Symbols)", nullptr, "KiCad has pin shapes but no IEEE graphic primitives" },
        { "P G (Graphic)", nullptr,
          "no KiCad counterpart: a symbol holds no images (the symbol library format has no image item); images are "
          "placed in the schematic editor, and File > Import > Graphics imports a drawing as lines" },
        { "E (Paste Array)", nullptr, "no KiCad counterpart in the symbol editor" },
        { "E X (Find Next)", nullptr,
          "Altium's letter X is DeSelect's key sequence letter here, as in Altium's popups; F3 finds the next" },
        { "E S (Outside Area, Touching Rectangle, Touching Line and Toggle Selection)", nullptr,
          "no KiCad action in the symbol editor: a drag selects what it encloses or touches by its direction" },
        { "E X (Deselect: Lasso, Inside Area, Outside Area, Touching, Toggle Selection, All Open Documents)", nullptr,
          "no KiCad action in the symbol editor: DeSelect has All, which clears the selection" },
        { "E M (Move Selection by X, Y, Move To Front, Bring To Front, Send To Back, Bring To Front Of, Send To Back "
          "Of)",
          nullptr, "no KiCad action in the symbol editor: it has no stacking order and no move by an offset" },
        { "E A (Align)", nullptr,
          "no KiCad action in the symbol editor: the alignment tool is not registered there, so Align is not built" },
        { "E J (Jump: Origin, New Location)", nullptr,
          "no KiCad action: there is no jump to the origin or to a coordinate; View > Fit Document shows the symbol" },
        { "E N (Find Similar Objects)", nullptr,
          "no KiCad action in the symbol editor: Find Similar is the schematic editor's" },
        { "V P (Around Point)", nullptr, "no KiCad action: Area zooms to a window drawn on the canvas" },
        { "V B (Toolbars)", nullptr, "KiCad has no Toolbars submenu" },
        { "V (Status Bar, Command Status)", nullptr,
          "no KiCad action: the status bar has no menu entry to show or hide it" },
        { "R C, R L, R T (Component, Library List, Library Report)", nullptr,
          "no KiCad counterpart: the symbol editor writes no component or library report" },
        { "C (Validate PCB Project and the rest of Altium's Project menu)", nullptr,
          "they work on a project, which a symbol library is not; Compile is Reports > Component Rule Check" },
        { "the schematic editor's Design and Simulate", nullptr,
          "Altium's SchLib editor has neither menu; the Design root's letter D shows the datasheet here" },
    };

    return omissions;
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SymbolSequenceRoots()
{
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = {
        { &ACTIONS::sequencePlace, 'P' },   { &ACTIONS::sequenceEdit, 'E' },     { &ACTIONS::sequenceMove, 'M' },
        { &ACTIONS::sequenceSelect, 'S' },  { &ACTIONS::sequenceDeselect, 'X' }, { &ACTIONS::sequenceView, 'V' },
        { &ACTIONS::sequenceProject, 'C' }, { &ACTIONS::sequenceDesign, 'D' },   { &ACTIONS::sequenceTools, 'T' },
        { &ACTIONS::sequenceReports, 'R' }, { &ACTIONS::sequenceFile, 'F' },     { &SCH_ACTIONS::sequenceZoom, 'Z' }
    };

    return roots;
}


bool SYMBOL_EDIT_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( SymbolMenuBar() );
    aSpec.m_roots = SymbolSequenceRoots();
    return true;
}
