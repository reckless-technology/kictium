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

    // The letters are Altium Designer 21.7.2's own for its SchLib editor (recorded for #303, question 1): the `&` letter
    // of a menu, and the letter a key sequence takes to the entry. A submenu whose key sequence letter is not in its
    // label, as Altium's DeSelect is reached by X, says it in the label ("DeSelect (&X)"). Entries Altium does not
    // have take the letters Altium leaves over, and those of Altium's entries still to be built are kept free.

    M file = M::Submenu(
            _( "&File" ),
            { M::Item( _( "&New Library..." ), ACTIONS::newLibrary ),
              M::Item( _( "Add Li&brary..." ), ACTIONS::addLibrary ), M::Slot( _( "Close" ), SYMBOL_MENU_SLOT::CLOSE ),
              M::Separator(), M::Item( _( "&Save" ), ACTIONS::save ),
              M::Item( _( "Save &As..." ), SCH_ACTIONS::saveSymbolAs ),
              M::Item( _( "Save Cop&y As..." ), SCH_ACTIONS::saveSymbolCopyAs ),
              M::Item( _( "Save A&ll" ), ACTIONS::saveAll ), M::Separator(),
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
              M::Separator(), M::Item( _( "E&dit Library Symbol..." ), SCH_ACTIONS::editLibSymbolWithLibEdit ),
              M::Item( _( "Symbol &Properties..." ), SCH_ACTIONS::symbolProperties ),
              M::Item( _( "Co&mpare Library with File..." ), SCH_ACTIONS::compareLibraryWithFile ) } );

    M edit = M::Submenu(
            _( "&Edit" ),
            { M::Item( _( "&Undo" ), ACTIONS::undo ),
              M::Item( _( "&Redo" ), ACTIONS::redo ),
              M::Separator(),
              M::Item( _( "Cu&t" ), ACTIONS::cut ),
              M::Item( _( "&Copy" ), ACTIONS::copy ),
              M::Item( _( "Copy as T&ext" ), ACTIONS::copyAsText ),
              M::Item( _( "&Paste" ), ACTIONS::paste ),
              M::Separator(),
              M::Item( _( "&Find Text..." ), ACTIONS::find ),
              M::Item( _( "Repl&ace Text..." ), ACTIONS::findAndReplace ),
              M::Separator(),
              M::Submenu( _( "&Select" ), { M::Item( _( "Lasso S&elect" ), ACTIONS::selectSetLasso ),
                                            M::Item( _( "&Inside Area" ), ACTIONS::selectSetRect ),
                                            M::Item( _( "&All" ), ACTIONS::selectAll ) } ),
              M::Submenu( _( "DeSelect (&X)" ), { M::Item( _( "&All On Current Document" ), ACTIONS::unselectAll ) } ),
              M::Separator(),
              M::Item( _( "&Delete" ), ACTIONS::deleteTool ),
              M::Item( _( "Delete Selecti&on" ), ACTIONS::doDelete ),
              M::Item( _( "Dup&licate" ), ACTIONS::duplicate ),
              M::Submenu( _( "&Move" ), { M::Item( _( "&Move" ), SCH_ACTIONS::move ),
                                          M::Item( _( "Move &Selection" ), SCH_ACTIONS::move ).KeyOnly(),
                                          M::Item( _( "Rotat&e Selection" ), SCH_ACTIONS::rotateCCW ),
                                          M::Item( _( "Rotate Se&lection Clockwise" ), SCH_ACTIONS::rotateCW ),
                                          M::Item( _( "Mirror &Horizontally" ), SCH_ACTIONS::mirrorH ),
                                          M::Item( _( "Mirror &Vertically" ), SCH_ACTIONS::mirrorV ) } ),
              M::Separator(),
              M::Item( _( "P&in Table..." ), SCH_ACTIONS::pinTable ),
              M::Item( _( "S&ymbol Pin Maps..." ), SCH_ACTIONS::editSymbolPinMaps ),
              M::Item( _( "Update Sym&bol Fields..." ), SCH_ACTIONS::updateSymbolFields ),
              M::Item( _( "Bul&k Edit Symbol Fields..." ), SCH_ACTIONS::showLibFieldsTable ) } );

    M view = M::Submenu(
            _( "&View" ),
            { M::Item( _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( _( "&Fit All Objects" ), ACTIONS::zoomFitObjects ),
              M::Item( _( "&Area" ), ACTIONS::zoomTool ),
              M::Item( _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Separator(),
              M::Item( _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( _( "&Zoom Last" ), ACTIONS::zoomUndo ),
              M::Item( _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(),
              M::Item( _( "Full &Screen" ), ACTIONS::fullScreen ),
              M::Separator(),
              M::Submenu( _( "Panels (&K)" ), { M::CheckItem( _( "&Properties" ), ACTIONS::showProperties ),
                                                M::CheckItem( _( "&Libraries" ), ACTIONS::showLibraryTree ),
                                                M::CheckItem( _( "&SCH Library" ), SCH_ACTIONS::showSchLibraryPanel ),
                                                M::CheckItem( _( "&Editor" ), SCH_ACTIONS::showSymbolModelsPanel ) } ),
              M::Item( _( "Symbol Bro&wser" ), ACTIONS::showSymbolBrowser ),
              M::Separator(),
              M::Submenu( _( "&Grids" ), { M::Item( _( "Cycle Snap &Grid" ), ACTIONS::gridNext ),
                                           M::Item( _( "Cycle Snap G&rid (Reverse)" ), ACTIONS::gridPrev ),
                                           M::Item( _( "Toggle &Visible Grid" ), ACTIONS::toggleGrid ), M::Separator(),
                                           M::Item( _( "Set &Snap Grid..." ), ACTIONS::gridProperties ) } ),
              M::Item( _( "Toggle &Units" ), ACTIONS::toggleUnits ),
              M::Separator(),
              M::CheckItem( _( "Show &Hidden Pins" ), SCH_ACTIONS::showHiddenPins ),
              M::Submenu( _( "Disp&lay" ),
                          { M::CheckItem( _( "Hidden &Fields" ), SCH_ACTIONS::showHiddenFields ),
                            M::CheckItem( _( "Pin &Alternate Icons" ), SCH_ACTIONS::togglePinAltIcons ),
                            M::CheckItem( _( "Pin &Electrical Types" ), SCH_ACTIONS::showElectricalTypes ),
                            M::CheckItem( _( "Pin &Numbers" ), SCH_ACTIONS::showPinNumbers ) } ) } );

    // Project: Altium's Validate PCB Project has no counterpart in a library editor; the symbol checker is Altium's
    // Component Rule Check, which is in Reports. What is left is the library tables.
    M project = M::Submenu( _( "Proje&ct" ), { M::Item( _( "Symbol &Libraries..." ), ACTIONS::showSymbolLibTable ),
                                               M::Item( _( "Configure &Paths..." ), ACTIONS::configurePaths ) } );

    // Place, flat as Altium's: Pin, the arcs and ellipses, the lines, the polygons and the texts
    M place =
            M::Submenu( _( "&Place" ), { M::Item( _( "&Pin" ), SCH_ACTIONS::placeSymbolPin ), M::Separator(),
                                         M::Item( _( "&Arc" ), SCH_ACTIONS::drawArc ),
                                         M::Item( _( "F&ull Circle" ), SCH_ACTIONS::drawCircle ),
                                         M::Item( _( "Ell&iptical Arc" ), SCH_ACTIONS::drawEllipseArc ),
                                         M::Item( _( "&Ellipse" ), SCH_ACTIONS::drawEllipse ), M::Separator(),
                                         M::Item( _( "&Line" ), SCH_ACTIONS::drawSymbolLines ),
                                         M::Item( _( "&Rectangle" ), SCH_ACTIONS::drawRectangle ),
                                         M::Item( _( "R&ound Rectangle" ), SCH_ACTIONS::drawRoundRectangle ),
                                         M::Separator(), M::Item( _( "Pol&ygon" ), SCH_ACTIONS::drawSymbolPolygon ),
                                         M::Item( _( "&Bezier" ), SCH_ACTIONS::drawBezier ),
                                         M::Item( _( "&Text String" ), SCH_ACTIONS::placeSymbolText ),
                                         M::Item( _( "Text &Frame" ), SCH_ACTIONS::drawSymbolTextBox ), M::Separator(),
                                         M::Item( _( "Symbol Anc&hor" ), SCH_ACTIONS::placeSymbolAnchor ) } );

    // Tools, in Altium's live order, then the commands KiCad's symbol editor adds. The letters of Altium's entries that
    // are not built yet (Symbol Wizard B, Move Component M, Model Manager A, Document Options D) stay free.
    M tools = M::Submenu( _( "&Tools" ),
                          { M::Item( _( "New &Component..." ), SCH_ACTIONS::newSymbol ),
                            M::Item( _( "&Remove Component" ), SCH_ACTIONS::deleteSymbol ),
                            M::Separator(),
                            M::Item( _( "Cop&y Component..." ), SCH_ACTIONS::saveSymbolCopyAs ),
                            M::Separator(),
                            M::Item( _( "Ne&w Part" ), SCH_ACTIONS::newSymbolUnit ),
                            M::Item( _( "Remove Par&t" ), SCH_ACTIONS::removeSymbolUnit ),
                            M::Separator(),
                            M::Submenu( _( "Mod&e" ), { M::Item( _( "&Next Mode" ), SCH_ACTIONS::cycleBodyStyle ) } ),
                            M::Separator(),
                            M::Item( _( "&Update Schematics" ), SCH_ACTIONS::updateSchematicsFromSymbol ),
                            M::Separator(),
                            M::Item( _( "Deri&ve Component..." ), SCH_ACTIONS::deriveFromExistingSymbol ),
                            M::Item( _( "Dup&licate Component" ), SCH_ACTIONS::duplicateSymbol ),
                            M::Item( _( "Re&name Component..." ), SCH_ACTIONS::renameSymbol ),
                            M::Item( _( "&Flatten Component" ), SCH_ACTIONS::flattenSymbol ),
                            M::Item( _( "Add to Sc&hematic" ), SCH_ACTIONS::addSymbolToSchematic ),
                            M::Separator(),
                            M::Slot( _( "External Plugins" ), SYMBOL_MENU_SLOT::PLUGINS ),
                            M::Slot( _( "Language" ), SYMBOL_MENU_SLOT::LANGUAGES ),
                            M::Separator().When( isNotMacOS ),
                            keyOnlyOnMacOS( M::Item( _( "&Preferences..." ), ACTIONS::openPreferences ) ) } );

    // Reports: Altium's Component Rule Check is the symbol checker; Show Datasheet is KiCad's own
    M reports = M::Submenu( _( "&Reports" ),
                            { M::Item( _( "Component &Rule Check..." ), SCH_ACTIONS::checkSymbol ), M::Separator(),
                              M::Item( _( "Show &Datasheet" ), ACTIONS::showDatasheet ) } );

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
    // Altium's SchLib editor entries that the tree does not have (#303, questions 1 to 8), each with its reason
    static const std::vector<MENU_OMISSION> omissions = {
        { "T B (Symbol Wizard)", nullptr,
          "built in a later #303 piece; until then the Pin Table (Edit) enters the pins as rows" },
        { "T M (Move Component)", nullptr,
          "built in a later #303 piece; until then Copy Component copies it to another library and Remove Component "
          "removes it here" },
        { "T A (Model Manager)", nullptr,
          "built in a later #303 piece; until then the Editor pane lists the symbol's footprint and simulation model" },
        { "T D (Document Options)", nullptr,
          "built in a later #303 piece; until then the grids and units are in View and the hidden pins in Show Hidden "
          "Pins" },
        { "T E (Mode: Previous, Rename, Add and Remove, and the list of modes)", nullptr,
          "built in the next #303 piece; Next Mode shows the next body style" },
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
