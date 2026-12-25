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

#include "pcb_menus.h"

#include <memory>

#include <advanced_config.h>
#include <bitmaps.h>
#include <file_history.h>
#include <key_sequence.h>
#include <kiface_base.h>
#include <pcb_edit_frame.h>
#include <board.h>
#include <tool/tool_manager.h>
#include <tools/pcb_selection_tool.h>
#include <zone.h>
#include <zone_pour_state.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_planning_mode.h>
#include <widgets/wx_menubar.h>
#include <wx/translation.h>
#include <wx/intl.h>


/// The polygon pours of the editor's board and of its selection: what the captions of Tools > Polygon Pours count.
static POLYGON_POURS::COUNTS poursOf( TOOL_MANAGER* aToolManager )
{
    BOARD* board = aToolManager ? dynamic_cast<BOARD*>( aToolManager->GetModel() ) : nullptr;

    if( !board )
        return POLYGON_POURS::COUNTS();

    std::vector<ZONE*> selected;

    if( PCB_SELECTION_TOOL* selectionTool = aToolManager->GetTool<PCB_SELECTION_TOOL>() )
    {
        for( EDA_ITEM* item : selectionTool->GetSelection() )
        {
            if( ZONE* zone = dynamic_cast<ZONE*>( item ) )
                selected.push_back( zone );
        }
    }

    return POLYGON_POURS::Count( *board, &selected );
}


/// A Tools > Polygon Pours entry whose caption carries \a aCaption's count, and which is greyed while the count of
/// \a aActsOn is zero.
static MENU_DEF pourItem( wxUniChar aKey, const wxString& aLabel, const TOOL_ACTION& aAction,
                          wxString ( *aCaption )( const POLYGON_POURS::COUNTS& ), int POLYGON_POURS::COUNTS::* aActsOn )
{
    return MENU_DEF::Item( aKey, aLabel, aAction )
            .WithCaption(
                    [aCaption]( TOOL_MANAGER* aMgr )
                    {
                        return aCaption( poursOf( aMgr ) );
                    },
                    [aActsOn]( TOOL_MANAGER* aMgr )
                    {
                        return poursOf( aMgr ).*aActsOn > 0;
                    } );
}


/// The Tools > Polygon Pours menu: counts in the captions, an entry greyed when it has nothing to act on.
static MENU_DEF PolygonPoursMenu()
{
    using M = MENU_DEF;
    using COUNTS = POLYGON_POURS::COUNTS;

    return M::Submenu( 'G', _( "Poly&gon Pours" ),
                       { M::Item( 'M', _( "Polygon &Manager..." ), PCB_ACTIONS::zonesManager ), M::Separator(),
                         pourItem( 'H', _( "S&helve" ), PCB_ACTIONS::zoneShelve, POLYGON_POURS::ShelveCaption,
                                   &COUNTS::m_shelvable ),
                         pourItem( 'E', _( "R&estore" ), PCB_ACTIONS::zoneRestore, POLYGON_POURS::RestoreCaption,
                                   &COUNTS::m_shelved ),
                         M::Separator(),
                         pourItem( 'R', _( "&Repour Selected" ), PCB_ACTIONS::zoneFill,
                                   POLYGON_POURS::RepourSelectedCaption, &COUNTS::m_selected ),
                         pourItem( 'A', _( "Repour &All" ), PCB_ACTIONS::zoneFillAll, POLYGON_POURS::RepourAllCaption,
                                   &COUNTS::m_shelvable ),
                         pourItem( 'V', _( "Repour &Violating" ), PCB_ACTIONS::zoneFillViolating,
                                   POLYGON_POURS::RepourViolatingCaption, &COUNTS::m_violating ),
                         pourItem( 'O', _( "Repour M&odified" ), PCB_ACTIONS::zoneFillModified,
                                   POLYGON_POURS::RepourModifiedCaption, &COUNTS::m_modified ) } );
}


MENU_DEF PcbPlaceMenu()
{
    using M = MENU_DEF;

    M constraints = M::Submenu( 'N', _( "Co&nstraints" ), {} );

    for( const TOOL_ACTION* action : PCB_ACTIONS::ConstraintAddActions() )
        constraints.m_children.push_back( M::Item( action->GetFriendlyName(), *action ).Generated() );

    constraints.m_children.push_back( M::Separator() );
    constraints.m_children.push_back( M::Item( 'R', _( "&Remove Constraints" ), PCB_ACTIONS::removeConstraints ) );

    M place = M::Submenu(
            'P', _( "&Place" ),
            { M::Item( 'T', _( "&Track (Interactive Routing)" ), PCB_ACTIONS::routeSingleTrack ),
              M::Item( 'V', _( "&Via" ), PCB_ACTIONS::drawVia ),
              M::Item( 'C', _( "&Component..." ), PCB_ACTIONS::placeFootprint ),
              M::Item( 'G', _( "Poly&gon Pour" ), PCB_ACTIONS::drawZone ),
              M::Item( 'Y', _( "Pol&ygon Pour Cutout" ), PCB_ACTIONS::drawPourCutout ),
              M::Item( 'K', _( "Rule Area (&Keepout)" ), PCB_ACTIONS::drawRuleArea ),
              M::Separator(),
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
              M::Separator(),
              M::Item( 'I', _( "V&ia Stack" ), PCB_ACTIONS::placeViaStack ),
              M::Item( 'M', _( "&Make Via Stack" ), PCB_ACTIONS::makeViaStack ),
              M::Item( 'Z', _( "Copper Thieving &Zone" ), PCB_ACTIONS::drawCopperThievingZone ),
              M::Submenu( 'B', _( "&Board Graphics" ),
                          { M::Item( 'E', _( "&Ellipse" ), PCB_ACTIONS::drawEllipse ),
                            M::Item( 'A', _( "Ellipse &Arc" ), PCB_ACTIONS::drawEllipseArc ),
                            M::Item( 'B', _( "&Bezier" ), PCB_ACTIONS::drawBezier ),
                            M::Item( 'I', _( "Reference &Image..." ), PCB_ACTIONS::placeReferenceImage ),
                            M::Item( 'X', _( "Te&xt Box" ), PCB_ACTIONS::drawTextBox ),
                            M::Item( 'T', _( "&Table" ), PCB_ACTIONS::drawTable ),
                            M::Item( 'P', _( "&Point" ), PCB_ACTIONS::placePoint ),
                            M::Item( 'C', _( "Bar&code" ), PCB_ACTIONS::placeBarcode ),
                            M::Item( 'S', _( "&Subgrid" ), PCB_ACTIONS::placeSubGrid ) } ),
              M::Submenu( 'W', _( "Micro&wave Shapes" ),
                          { M::Item( 'L', _( "&Line" ), PCB_ACTIONS::microwaveCreateLine ),
                            M::Item( 'G', _( "&Gap" ), PCB_ACTIONS::microwaveCreateGap ),
                            M::Item( 'S', _( "&Stub" ), PCB_ACTIONS::microwaveCreateStub ),
                            M::Item( 'T', _( "S&tub Arc" ), PCB_ACTIONS::microwaveCreateStubArc ),
                            M::Item( 'P', _( "&Polygonal Shape" ), PCB_ACTIONS::microwaveCreateFunctionShape ) } ),
              constraints,
              M::Submenu( 'U', _( "Doc&umentation" ),
                          { M::Item( 'C', _( "&Characteristics Table" ), PCB_ACTIONS::placeCharacteristics ),
                            M::Item( 'S', _( "&Stackup Table" ), PCB_ACTIONS::placeStackup ),
                            M::Item( 'R', _( "Drill Cha&rt" ), PCB_ACTIONS::placeDrillChart ),
                            M::Item( 'M', _( "Drill &Map" ), PCB_ACTIONS::placeDrillMap ) } ),
              M::Submenu( 'O', _( "Drill &Origin" ),
                          { M::Item( 'S', _( "&Set" ), PCB_ACTIONS::drillOrigin ),
                            M::Item( 'R', _( "&Reset" ), PCB_ACTIONS::drillResetOrigin ) } ),
              M::Submenu(
                      'P', _( "Auto-&Place Footprints" ),
                      { M::Item( 'O', _( "&Off-Board Footprints" ), PCB_ACTIONS::autoplaceOffboardComponents ),
                        M::Item( 'S', _( "&Selected Footprints" ), PCB_ACTIONS::autoplaceSelectedComponents ) } ) } );

    return place;
}


namespace
{
MENU_DEF buildPcbAlignMenu( wxUniChar aKey, const wxString& aLabel )
{
    using M = MENU_DEF;

    return M::Submenu( aKey, aLabel,
                       { M::Item( 'L', _( "&Left" ), PCB_ACTIONS::alignLeft ),
                         M::Item( 'R', _( "&Right" ), PCB_ACTIONS::alignRight ),
                         M::Item( 'T', _( "&Top" ), PCB_ACTIONS::alignTop ),
                         M::Item( 'B', _( "&Bottom" ), PCB_ACTIONS::alignBottom ),
                         M::Item( 'C', _( "Horizontal &Centers" ), PCB_ACTIONS::alignCenterX ),
                         M::Item( 'V', _( "&Vertical Centers" ), PCB_ACTIONS::alignCenterY ),
                         M::Item( 'D', _( "&Distribute Horizontally" ), PCB_ACTIONS::distributeHorizontallyGaps ),
                         M::Item( 'S', _( "Di&stribute Vertically" ), PCB_ACTIONS::distributeVerticallyGaps ) } );
}
} // namespace


namespace
{
/// Edit > DeSelect: the menu is reached by X, and its keys-only copy by E (Altium's E E)
MENU_DEF buildPcbDeselectMenu( wxUniChar aKey, const wxString& aLabel )
{
    using M = MENU_DEF;

    return M::Submenu( aKey, aLabel,
                       { M::Item( 'E', _( "Lasso D&eselect" ), PCB_ACTIONS::deselectLasso ),
                         M::Item( 'I', _( "&Inside Area" ), PCB_ACTIONS::deselectInsideArea ),
                         M::Item( 'O', _( "&Outside Area" ), PCB_ACTIONS::deselectOutsideArea ),
                         M::Item( 'L', _( "Touching &Line" ), PCB_ACTIONS::deselectTouchingLine ),
                         M::Item( 'R', _( "Touching &Rectangle" ), PCB_ACTIONS::deselectTouchingRectangle ),
                         M::Item( 'A', _( "&All" ), ACTIONS::unselectAll ), M::Separator(),
                         M::Item( 'Y', _( "All on La&yer" ), PCB_ACTIONS::deselectAllOnLayer ),
                         M::Item( 'F', _( "&Free Objects" ), PCB_ACTIONS::deselectFreeObjects ), M::Separator(),
                         M::Item( 'T', _( "&Toggle Selection" ), PCB_ACTIONS::toggleSelection ) } );
}
} // namespace


MENU_DEF PcbDeselectMenu( wxUniChar aKey, const wxString& aLabel )
{
    return buildPcbDeselectMenu( aKey, aLabel );
}


MENU_DEF PcbAlignMenu()
{
    return buildPcbAlignMenu( 'A', _( "&Align" ) );
}


MENU_DEF PcbAlignKeysMenu()
{
    // Altium's Edit > Align is reached by E G; the menu is Edit > Align (E A, also the A popup), so this is the same
    // entries again under G, for the keys only
    return buildPcbAlignMenu( 'G', _( "Ali&gn" ) ).KeyOnly();
}


MENU_DEF PcbMenuBar()
{
    using M = MENU_DEF;

    // The entries follow altium-style-history.md#pcb-sequences: the letter of an entry is the letter that follows the
    // menu's own in the key sequence, so the key-sequence engine can read this tree.

    M file = M::Submenu(
            'F', _( "&File" ),
            { M::Item( 'N', _( "&New..." ), ACTIONS::doNew )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Item( 'O', _( "&Open..." ), ACTIONS::open )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Slot( 'R', _( "Open &Recent" ), PCB_MENU_SLOT::OPEN_RECENT ),
              M::Item( 'D', _( "Appen&d Board..." ), PCB_ACTIONS::appendBoard ),
              M::Item( 'M', _( "Co&mpare with File..." ), PCB_ACTIONS::compareBoardWithFile ),
              M::Item( 'Y', _( "Compare with Histor&y..." ), PCB_ACTIONS::compareBoardWithHistory ),
              M::Separator(),
              M::Item( 'S', _( "&Save" ), ACTIONS::save ),
              M::Item( 'A', _( "Save &As..." ), ACTIONS::saveAs )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Item( 'C', _( "Save &Copy As..." ), ACTIONS::saveCopy )
                      .When(
                              []()
                              {
                                  return !Kiface().IsSingle();
                              } ),
              M::Item( 'V', _( "Re&vert" ), ACTIONS::revert ),
              M::Separator(),
              M::Item( 'U', _( "Resc&ue Autosave..." ), PCB_ACTIONS::rescueAutosave ),
              M::Separator(),
              M::Submenu( 'I', _( "&Import" ),
                          { M::Item( 'N', _( "&Netlist..." ), PCB_ACTIONS::importNetlist ),
                            M::Item( 'S', _( "&Specctra Session..." ), PCB_ACTIONS::importSpecctraSession ),
                            M::Item( 'G', _( "&Graphics..." ), PCB_ACTIONS::placeImportedGraphics ),
                            M::Item( 'B', _( "Non-KiCad &Board File..." ), PCB_ACTIONS::openNonKicadBoard ) } ),
              M::Submenu( 'E', _( "&Export" ),
                          { M::Item( 'D', _( "Specctra &DSN..." ), PCB_ACTIONS::exportSpecctraDSN ),
                            M::Item( 'O', _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( 'P', _( "Altium Designer &Project..." ), ACTIONS::exportToAltium ),
                            M::Item( 'G', _( "&GenCAD..." ), PCB_ACTIONS::exportGenCAD ),
                            M::Item( 'V', _( "&VRML..." ), PCB_ACTIONS::exportVRML ),
                            M::Item( 'I', _( "&IDFv3..." ), PCB_ACTIONS::exportIDF ),
                            M::Item( 'T', _( "S&TEP/GLB/BREP/XAO/PLY/STL..." ), PCB_ACTIONS::exportSTEP ),
                            M::Item( 'A', _( "Footprint &Association (.cmp) File..." ), PCB_ACTIONS::exportCmpFile ),
                            M::Item( 'H', _( "&Hyperlynx..." ), PCB_ACTIONS::exportHyperlynx ),
                            M::Slot( 'S', _( "Netli&st..." ), PCB_MENU_SLOT::EXPORT_NETLIST ), M::Separator(),
                            M::Item( 'F', _( "&Footprints..." ), PCB_ACTIONS::exportFootprints ) } ),
              M::Submenu( 'F', _( "&Fabrication Outputs" ),
                          { M::Item( 'G', _( "&Gerbers (.gbr)..." ), PCB_ACTIONS::generateGerbers ),
                            M::Item( 'D', _( "&Drill Files (.drl)..." ), PCB_ACTIONS::generateDrillFiles ),
                            M::Item( 'I', _( "&IPC-2581 File..." ), PCB_ACTIONS::generateIPC2581File ),
                            M::Item( 'O', _( "&ODB++ File..." ), PCB_ACTIONS::generateODBPPFile ),
                            M::Item( 'P', _( "&Placement Files..." ), PCB_ACTIONS::generatePosFile ),
                            M::Item( 'R', _( "&Report File..." ), PCB_ACTIONS::generateReportFile ),
                            M::Item( 'N', _( "IPC-D-356 &Netlist File..." ), PCB_ACTIONS::generateD356File ),
                            M::Item( 'B', _( "&Bill of Materials..." ), PCB_ACTIONS::generateBOM ),
                            M::Item( 'L', _( "&Legacy Bill of Materials..." ), PCB_ACTIONS::generateBOMLegacy ) } ),
              M::Separator(),
              M::Item( 'P', _( "&Print..." ), ACTIONS::print ),
              M::Item( 'L', _( "P&lot..." ), ACTIONS::plot ),
              M::Separator(),
              M::Slot( 'Q', _( "Quit" ), PCB_MENU_SLOT::EXIT ) } );

    M edit = M::Submenu(
            'E', _( "&Edit" ),
            { M::Item( 'U', _( "&Undo" ), ACTIONS::undo ),
              M::Item( 'R', _( "&Redo" ), ACTIONS::redo ),
              M::Separator(),
              M::Item( 'T', _( "Cu&t" ), ACTIONS::cut ),
              M::Item( 'C', _( "&Copy" ), ACTIONS::copy ),
              M::Item( 'P', _( "&Paste" ), ACTIONS::paste ),
              M::Item( 'L', _( "Paste Specia&l..." ), ACTIONS::pasteSpecial ),
              M::Item( 'I', _( "Delete Select&ion" ), ACTIONS::doDelete ),
              M::Separator(),
              M::Item( 'D', _( "&Delete" ), ACTIONS::deleteTool ),
              M::Separator(),
              M::Item( 'F', _( "&Find..." ), ACTIONS::find ),
              M::Item( 'N', _( "Fi&nd Similar Objects..." ), PCB_ACTIONS::findSimilar ),
              M::Separator(),
              M::Submenu( 'M', _( "&Move" ),
                          { M::Item( 'M', _( "&Move" ), PCB_ACTIONS::move ),
                            M::Item( 'S', _( "Move &Selection" ), PCB_ACTIONS::move ).KeyOnly(),
                            M::Item( 'D', _( "&Drag" ), PCB_ACTIONS::drag45Degree ),
                            M::Item( 'C', _( "Move &Component" ), PCB_ACTIONS::moveComponent ),
                            M::Item( 'B', _( "&Break Track" ), PCB_ACTIONS::breakTrack ),
                            M::Item( 'X', _( "Move Selection by &X, Y..." ), PCB_ACTIONS::moveExact ),
                            M::Item( 'I', _( "Fl&ip Selection" ), PCB_ACTIONS::flip ),
                            M::Item( 'O', _( "R&otate Selection" ), PCB_ACTIONS::rotateCcw ) } ),
              M::Submenu( 'S', _( "&Select" ),
                          { M::Item( 'E', _( "Lasso S&elect" ), ACTIONS::selectSetLasso ),
                            M::Item( 'I', _( "&Inside Area" ), ACTIONS::selectSetRect ),
                            M::Item( 'O', _( "&Outside Area" ), PCB_ACTIONS::selectOutsideArea ),
                            M::Item( 'U', _( "To&uching Rectangle" ), PCB_ACTIONS::selectTouchingRectangle ),
                            M::Item( 'L', _( "Touching &Line" ), PCB_ACTIONS::selectTouchingLine ),
                            M::Item( 'A', _( "&All" ), ACTIONS::selectAll ),
                            M::Item( 'B', _( "&Board" ), PCB_ACTIONS::selectBoard ), M::Separator(),
                            M::Item( 'N', _( "&Net" ), PCB_ACTIONS::selectNet ),
                            M::Item( 'P', _( "Connected Co&pper" ), PCB_ACTIONS::selectConnectedCopper ),
                            M::Item( 'C', _( "Physical &Connection" ), PCB_ACTIONS::selectConnection ), M::Separator(),
                            M::Item( 'Y', _( "All on La&yer" ), PCB_ACTIONS::selectAllOnLayer ),
                            M::Item( 'F', _( "&Free Objects" ), PCB_ACTIONS::selectFreeObjects ),
                            M::Item( 'K', _( "All Loc&ked" ), PCB_ACTIONS::selectAllLocked ),
                            M::Item( 'G', _( "Off &Grid Pads" ), PCB_ACTIONS::selectOffGridPads ), M::Separator(),
                            M::Item( 'T', _( "&Toggle Selection" ), PCB_ACTIONS::toggleSelection ) } ),
              buildPcbDeselectMenu( 'X', _( "DeSelect (&X)" ) ),
              buildPcbDeselectMenu( 'E', _( "DeSelect (&E)" ) ).KeyOnly(),
              PcbAlignMenu(),
              PcbAlignKeysMenu(),
              M::Submenu( 'J', _( "&Jump" ),
                          { M::Item( 'A', _( "&Absolute Origin" ), PCB_ACTIONS::jumpToAbsoluteOrigin ),
                            M::Item( 'O', _( "Current &Origin" ), PCB_ACTIONS::jumpToCurrentOrigin ), M::Separator(),
                            M::Item( 'C', _( "To &Component..." ), PCB_ACTIONS::jumpToComponent ),
                            M::Item( 'N', _( "To &Net..." ), PCB_ACTIONS::jumpToNet ),
                            M::Item( 'P', _( "To &Pad..." ), PCB_ACTIONS::jumpToPad ),
                            M::Item( 'S', _( "To &String..." ), PCB_ACTIONS::jumpToString ) } ),
              M::Submenu( 'O', _( "&Origin" ),
                          { M::Item( 'S', _( "&Set" ), ACTIONS::gridSetOrigin ),
                            M::Item( 'R', _( "&Reset" ), ACTIONS::gridResetOrigin ) } ) } );

    M view = M::Submenu(
            'V', _( "&View" ),
            { M::Item( 'F', _( "&Fit Board" ), ACTIONS::zoomFitObjects ),
              M::Item( 'D', _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( 'A', _( "Zoom &Area" ), ACTIONS::zoomTool ),
              M::Item( 'E', _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( 'Z', _( "&Zoom Last" ), ACTIONS::zoomUndo ),
              M::Item( 'R', _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(),
              M::CheckItem( 'B', _( "Flip &Board" ), PCB_ACTIONS::flipBoard ),
              M::CheckItem( 'L', _( "Board P&lanning Mode" ), PCB_ACTIONS::boardPlanningMode ),
              M::Item( 'Y', _( "2D La&yout Mode" ), PCB_ACTIONS::layoutMode2D ),
              M::Item( '3', _( "&3D Layout Mode" ), ACTIONS::show3DViewer ),
              M::Separator(),
              M::Item( 'S', _( "Full &Screen" ), ACTIONS::fullScreen ),
              M::Slot( 'K', _( "Document Tabs" ), PCB_MENU_SLOT::DOCUMENT_TABS ),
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
                            M::CheckItem( 'S', _( "&Search" ), PCB_ACTIONS::showSearch ),
                            M::Item( 'F', _( "Selection &Filter" ), ACTIONS::showSelectionFilter ),
                            M::Item( 'T', _( "&Toggle All Panels" ), ACTIONS::toggleAllPanes ),
                            M::Item( 'O', _( "Panel F&ocus" ), ACTIONS::switchPanelFocus ),
                            M::CheckItem( 'A', _( "&Appearance" ), PCB_ACTIONS::showLayersManager ),
                            M::CheckItem( 'L', _( "&Layer Tab Bar" ), PCB_ACTIONS::showLayerTabBar ),
                            M::CheckItem( 'H', _( "&Heads-Up Display" ), PCB_ACTIONS::toggleHeadsUp ),
                            M::CheckItem( 'N', _( "&Net Inspector" ), PCB_ACTIONS::showNetInspector ),
                            M::CheckItem( 'M', _( "&Messages" ), PCB_ACTIONS::showMessagesPanel ),
                            M::CheckItem( 'C', _( "&Constraints" ), PCB_ACTIONS::showConstraintsPanel ),
                            M::CheckItem( 'G', _( "&Git Commit" ), ACTIONS::showGitCommitPane ),
                            M::CheckItem( 'B', _( "Design &Blocks" ), PCB_ACTIONS::showDesignBlockPanel )
                                    .When(
                                            []()
                                            {
                                                return ADVANCED_CFG::GetCfg().m_EnablePcbDesignBlocks;
                                            } ) } ),
              M::Submenu( 'N', _( "Co&nnections" ),
                          { M::CheckItem( 'A', _( "Show/Hide &All Connections" ), PCB_ACTIONS::showRatsnest ),
                            M::Item( 'N', _( "Show &Net Connections" ), PCB_ACTIONS::showNetInRatsnest ),
                            M::Item( 'I', _( "Hide Net Connect&ions" ), PCB_ACTIONS::hideNetInRatsnest ),
                            // Altium's own order of the keys is show or hide, then all or a net
                            M::Submenu( 'S', _( "&Show" ),
                                        { M::Item( 'A', _( "&All" ), PCB_ACTIONS::showRatsnest ),
                                          M::Item( 'N', _( "&Net" ), PCB_ACTIONS::showNetInRatsnest ) } )
                                    .KeyOnly(),
                            M::Submenu( 'H', _( "&Hide" ),
                                        { M::Item( 'A', _( "&All" ), PCB_ACTIONS::showRatsnest ),
                                          M::Item( 'N', _( "&Net" ), PCB_ACTIONS::hideNetInRatsnest ) } )
                                    .KeyOnly() } ),
              M::Item( 'T', _( "Foo&tprint Browser" ), ACTIONS::showFootprintBrowser ),
              M::Item( 'W', _( "3D Vie&wer" ), PCB_ACTIONS::show3DViewerWindow ),
              M::Submenu( 'M', _( "Drawing &Mode" ),
                          { M::CheckItem( 'F', _( "Zones &Filled" ), PCB_ACTIONS::zoneDisplayFilled ),
                            M::CheckItem( 'O', _( "Zones &Outline" ), PCB_ACTIONS::zoneDisplayOutline ),
                            M::CheckItem( 'C', _( "Zones Fra&ctured" ), PCB_ACTIONS::zoneDisplayFractured )
                                    .When(
                                            []()
                                            {
                                                return ADVANCED_CFG::GetCfg().m_ExtraZoneDisplayModes;
                                            } ),
                            M::CheckItem( 'T', _( "Zones &Triangulated" ), PCB_ACTIONS::zoneDisplayTriangulated )
                                    .When(
                                            []()
                                            {
                                                return ADVANCED_CFG::GetCfg().m_ExtraZoneDisplayModes;
                                            } ),
                            M::Separator(), M::CheckItem( 'P', _( "&Pads" ), PCB_ACTIONS::padDisplayMode ),
                            M::CheckItem( 'V', _( "&Vias" ), PCB_ACTIONS::viaDisplayMode ),
                            M::CheckItem( 'R', _( "T&racks" ), PCB_ACTIONS::trackDisplayMode ), M::Separator(),
                            M::CheckItem( 'G', _( "&Graphics Outlines" ), PCB_ACTIONS::graphicsOutlines ),
                            M::CheckItem( 'X', _( "Te&xt Outlines" ), PCB_ACTIONS::textOutlines ) } ),
              M::Submenu(
                      'V', _( "2D &View Presets" ),
                      { M::CheckItem( 'S', _( "Kictium &Standard 2D" ), PCB_ACTIONS::viewPresetStandard2D ),
                        M::CheckItem( 'T', _( "Kictium &Transparent 2D" ), PCB_ACTIONS::viewPresetTransparent2D ) } ),
              M::Submenu( 'C', _( "&Contrast Mode" ),
                          { M::CheckItem( 'H', _( "&High Contrast Mode" ), ACTIONS::highContrastMode ),
                            M::Item( 'D', _( "&Decrease Layer Opacity" ), PCB_ACTIONS::layerAlphaDec ),
                            M::Item( 'I', _( "&Increase Layer Opacity" ), PCB_ACTIONS::layerAlphaInc ) } ),
              M::Slot( 'H', _( "Layer Preset Switcher" ), PCB_MENU_SLOT::LAYER_PRESET_SWITCHER ) } );

    M project = M::Submenu( 'C', _( "Proje&ct" ),
                            { M::Item( 'C', _( "&Compile" ), PCB_ACTIONS::compileDRC ),
                              M::Item( 'O', _( "Project &Options..." ), PCB_ACTIONS::boardSetup ),
                              M::Item( 'V', _( "Browse &Violations" ), PCB_ACTIONS::browseViolations ), M::Separator(),
                              M::Item( 'N', _( "&Next Marker" ), ACTIONS::nextMarker ),
                              M::Item( 'P', _( "&Previous Marker" ), ACTIONS::prevMarker ),
                              M::Item( 'E', _( "&Exclude Marker" ), ACTIONS::excludeMarker ) } );

    // The constraints submenu is the list the context menu uses, so the two cannot drift
    M place = PcbPlaceMenu();

    M design = M::Submenu(
            'D', _( "&Design" ),
            { // Board Planning Mode takes D R for Redefine Board Shape, as Altium does; the rules editor is back with the
              // 2D layout
              M::Item( 'R', _( "&Redefine Board Shape" ), PCB_ACTIONS::redefineBoardShape ).When( PlanningModeActive ),
              M::Item( 'D', _( "E&dit Board Shape" ), PCB_ACTIONS::editBoardShape ).When( PlanningModeActive ),
              M::Item( 'M', _( "&Move Board Shape" ), PCB_ACTIONS::moveBoardShape ).When( PlanningModeActive ),
              M::Separator().When( PlanningModeActive ),
              M::Item( 'R', _( "&Rules..." ), PCB_ACTIONS::rulesEditor ).When( PlanningModeInactive ),
              M::Item( 'W', _( "Rule &Wizard..." ), PCB_ACTIONS::ruleWizard ),
              M::Item( 'K', _( "Layer Stac&k Manager..." ), PCB_ACTIONS::layerStackManager ).KeyOnly(),
              M::Item( 'C', _( "&Classes..." ), PCB_ACTIONS::boardSetup ).KeyOnly(), M::Separator(),
              M::Item( 'I', _( "&Import Changes From Schematic..." ), ACTIONS::updatePcbFromSchematic ),
              M::Item( 'U', _( "&Update Schematic from PCB..." ), ACTIONS::updateSchematicFromPcb ), M::Separator(),
              M::Item( 'N', _( "&Net Inspector" ), PCB_ACTIONS::showNetInspector ), M::Separator(),
              M::Submenu(
                      'S', _( "Board &Shape" ),
                      { M::Item( 'D', _( "&Define from Selected Objects" ), PCB_ACTIONS::boardShapeFromSelection ),
                        M::Item( 'P', _( "Create &Primitives From Board Shape" ), PCB_ACTIONS::boardShapePrimitives ),
                        M::Item( 'C', _( "Define Board &Cutout" ), PCB_ACTIONS::boardShapeCutout ) } ) } );

    M tools = M::Submenu(
            'T', _( "&Tools" ),
            { M::Item( 'D', _( "&Design Rule Check..." ), PCB_ACTIONS::runDRC ),
              M::Item( 'M', _( "Reset Error &Markers" ), PCB_ACTIONS::resetErrorMarkers ), PolygonPoursMenu(),
              M::Item( 'E', _( "T&eardrops..." ), PCB_ACTIONS::editTeardrops ),
              M::Item( 'N', _( "Re-A&nnotate..." ), PCB_ACTIONS::boardReannotate ),
              M::Item( 'H', _( "Via Stitc&hing" ), PCB_ACTIONS::drawViaStitchArea ),
              M::Item( 'C', _( "&Cross Probe" ), PCB_ACTIONS::crossProbe ),
              M::Item( 'X', _( "Cross Select Mode" ), ACTIONS::crossSelectMode ), M::Separator(),
              M::Submenu( 'O', _( "Edit &Objects" ),
                          { M::Item( 'G', _( "Extend &Graphic" ), PCB_ACTIONS::extendGraphic ),
                            M::Item( 'T', _( "&Trim Graphic" ), PCB_ACTIONS::trimGraphic ),
                            M::Item( 'V', _( "Tracks and &Vias..." ), PCB_ACTIONS::editTracksAndVias ),
                            M::Item( 'X', _( "Te&xt and Graphics..." ), PCB_ACTIONS::editTextAndGraphics ),
                            M::Item( 'M', _( "&Mirror" ), PCB_ACTIONS::mirrorInteractive ),
                            M::Item( 'F', _( "Change &Footprints..." ), PCB_ACTIONS::changeFootprints ),
                            M::Item( 'W', _( "S&wap Layers..." ), PCB_ACTIONS::swapLayers ),
                            M::Item( 'R', _( "&Regenerate Tuning Patterns" ), PCB_ACTIONS::regenerateAllTuning ),
                            M::Item( 'E', _( "Footprint Fi&elds..." ), PCB_ACTIONS::editFootprintFields ) } ),
              M::Submenu( 'A', _( "Cle&anup" ),
                          { M::Item( 'T', _( "&Tracks and Vias..." ), PCB_ACTIONS::cleanupTracksAndVias ),
                            M::Item( 'U', _( "&Unused Pads..." ), PCB_ACTIONS::removeUnusedPads ),
                            M::Item( 'G', _( "&Graphics..." ), PCB_ACTIONS::cleanupGraphics ),
                            M::Item( 'R', _( "&Repair Board" ), PCB_ACTIONS::repairBoard ) } ),
              M::Separator(), M::Item( 'F', _( "&Footprint Editor" ), ACTIONS::showFootprintEditor ),
              M::Item( 'Y', _( "Update Footprints from Librar&y..." ), PCB_ACTIONS::updateFootprints ),
              M::Item( 'L', _( "Update From PCB &Libraries..." ), PCB_ACTIONS::updateFromPcbLibraries ),
              M::Item( '3', _( "Migrate &3D Models..." ), PCB_ACTIONS::migrate3DModels ),
              M::Item( 'S', _( "Collect 3D Model&s..." ), PCB_ACTIONS::collect3DModels ),
              M::Item( 'I', _( "Dr&ill Groups..." ), PCB_ACTIONS::showDrillGroups ), M::Separator(),
              M::Submenu( 'R', _( "Gene&rators" ),
                          { M::Item( 'M', _( "&Manager" ), PCB_ACTIONS::generatorsShowManager ),
                            M::Item( 'A', _( "Regenerate &All" ), PCB_ACTIONS::regenerateAll ),
                            M::Item( 'S', _( "Regenerate &Selected" ), PCB_ACTIONS::regenerateSelected ) } )
                      .When(
                              []()
                              {
                                  return ADVANCED_CFG::GetCfg().m_EnableGenerators;
                              } ),
              M::Submenu( 'B', _( "Multi-Channel (&B)" ),
                          { M::Item( 'G', _( "&Generate Placement Rule Areas..." ),
                                     PCB_ACTIONS::generatePlacementRuleAreas ),
                            M::Item( 'M', _( "Expand to &Matching Topology" ), PCB_ACTIONS::expandToMatchingTopology ),
                            M::Item( 'L', _( "Expand to &Largest Topology" ), PCB_ACTIONS::expandToLargestTopology ),
                            M::Item( 'R', _( "&Repeat Layout..." ), PCB_ACTIONS::repeatLayout ),
                            M::Item( 'U', _( "&Update Linked Layouts..." ), PCB_ACTIONS::updateLinkedLayouts ),
                            M::Item( 'N', _( "U&nlink Layout" ), PCB_ACTIONS::unlinkLayout ) } ),
              M::Separator(), M::Item( 'T', _( "Schema&tic Editor" ), PCB_ACTIONS::showEeschema ),
              M::Item( 'J', _( "Pro&ject Manager" ), ACTIONS::showProjectManager )
                      .When(
                              []()
                              {
                                  return !Kiface().IsSingle();
                              } ),
              M::Item( 'U', _( "Calc&ulator Tools" ), ACTIONS::showCalculatorTools ),
              M::Slot( 'W', _( "External Plugins" ), PCB_MENU_SLOT::PLUGINS ),
              // The bar has a second Preferences item, in Options: on macOS that one is moved to the application menu,
              // and this one stays a key-only entry, so `T` `P` works there too
              M::Separator().When( M::IsNotMacOS ),
              M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ).KeyOnlyOnMacOS() } );

    M route = M::Submenu(
            'U', _( "Ro&ute" ),
            { M::Item( 'T', _( "Interactive Rou&ting" ), PCB_ACTIONS::routeSingleTrack ),
              M::Item( 'I', _( "Interactive D&ifferential Pair Routing" ), PCB_ACTIONS::routeDiffPair ),
              M::Item( 'R', _( "Length Tuning (Single T&rack)" ), PCB_ACTIONS::tuneSingleTrack ),
              M::Item( 'P', _( "Length Tuning (Differential &Pair)" ), PCB_ACTIONS::tuneDiffPair ),
              M::Item( 'K', _( "S&kew Tuning (Differential Pair)" ), PCB_ACTIONS::tuneSkew ), M::Separator(),
              M::Item( 'L', _( "G&loss Selected" ), PCB_ACTIONS::routerOptimizeSelected ),
              M::Item( 'C', _( "Retra&ce Selected" ), PCB_ACTIONS::routerRetraceSelected ),
              M::Item( 'S', _( "&Spread Tracks" ), PCB_ACTIONS::routerSpreadTracks ),
              M::Submenu( 'U', _( "&Un-Route" ), { M::Item( 'A', _( "&All..." ), PCB_ACTIONS::globalDeletions ) } ),
              M::Separator(), M::Item( 'E', _( "Select Lay&er Pair..." ), PCB_ACTIONS::selectLayerPair ),
              M::Item( 'N', _( "Routing Setti&ngs..." ), PCB_ACTIONS::routerSettingsDialog ) } );

    // Reports as in the Altium Designer capture (issue 302): Bill of Materials, Project Reports, Netlist Status, the
    // measuring commands, Board Information. The Bill of Materials is the footprint fields table's export, the
    // PCB editor's own.
    M reports = M::Submenu(
            'R', _( "&Reports" ),
            { M::Item( 'L', _( "Bil&l of Materials" ), PCB_ACTIONS::generateBOM ),
              M::Submenu( 'R', _( "Project &Reports" ),
                          { M::Item( 'B', _( "&Board Statistics" ), PCB_ACTIONS::boardStatistics ),
                            M::Item( 'A', _( "Footprint &Associations" ), PCB_ACTIONS::showFootprintAssociations ),
                            M::Item( 'D', _( "Footprint &Diff..." ), PCB_ACTIONS::diffFootprint ),
                            M::Item( 'O', _( "Inspect C&onstraints..." ), PCB_ACTIONS::inspectConstraints ),
                            M::Item( 'R', _( "Clearance &Resolution" ), PCB_ACTIONS::inspectClearance ) } ),
              M::Item( 'N', _( "&Netlist Status" ), PCB_ACTIONS::netlistStatus ), M::Separator(),
              M::Item( 'M', _( "&Measure Distance" ), ACTIONS::measureTool ),
              M::Item( 'P', _( "Measure &Primitives" ), PCB_ACTIONS::measurePrimitives ),
              M::Item( 'S', _( "Measure &Selected Objects" ), PCB_ACTIONS::measureSelectedObjects ), M::Separator(),
              M::Item( 'B', _( "&Board Information" ), PCB_ACTIONS::boardReport ) } );

    M options =
            M::Submenu( 'O', _( "&Options" ),
                        { M::Item( 'S', _( "Page &Settings..." ), ACTIONS::pageSettings ),
                          M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ),
                          M::Item( 'G', _( "&Grids..." ), ACTIONS::gridProperties ),
                          M::Item( 'T', _( "Rou&ting Options..." ), PCB_ACTIONS::routerSettingsDialog ),
                          M::Item( 'K', _( "Layer Stac&k Manager..." ), PCB_ACTIONS::layerStackManager ).KeyOnly(),
                          M::Item( 'W', _( "Favorite Routing &Widths..." ), PCB_ACTIONS::predefinedSizes ).KeyOnly(),
                          M::Separator(), M::Item( 'I', _( "Conf&igure Paths..." ), ACTIONS::configurePaths ),
                          M::Item( 'F', _( "&Footprint Libraries..." ), ACTIONS::showFootprintLibTable ),
                          M::Item( 'B', _( "Design &Block Libraries..." ), ACTIONS::showDesignBlockLibTable )
                                  .When(
                                          []()
                                          {
                                              return ADVANCED_CFG::GetCfg().m_EnablePcbDesignBlocks;
                                          } ),
                          M::Slot( 'L', _( "Language" ), PCB_MENU_SLOT::LANGUAGES ) } );

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, design, tools, route, reports, options } );
}


const std::vector<MENU_OMISSION>& PcbMenuOmissions()
{
    static const std::vector<MENU_OMISSION> omissions = {
        { "P P", "pcb.PadTool.placePad", "Pad: placed in the footprint editor only" },
        { "P B, P O, T B", nullptr, "3D bodies: new (note, #three-d-viewer)" },
        { "U U N, U U C, U U O", nullptr, "Un-Route net, connection, component: new composite actions" },
        { "G", nullptr, "Snap grid popup: new, small (note, #pcb-views)" },
        { "O D, Ctrl+D", nullptr, "View Options: new, small" },
        { "S X, S -, Tab, Shift+Tab", nullptr,
          "Select next and Select overlapped: KiCad has no step from the selection to the next connected or overlapped "
          "object" },
        { "S S", nullptr, "Physical Connection Single Layer: the connection walk has no stop at a layer change" },
        { "S -", nullptr, "Component Connections, Component Nets and Room Connections: no such selection in KiCad" },
        { "D T", nullptr, "Manage Layer Sets: the Appearance panel's presets, which have no action" },
        { "D S R", nullptr,
          "Create Board Region from Selected Object or from 3D body: KiCad's board has no regions of the layer stack "
          "(rigid and flex areas with a stack each)" },
        { "D S B", nullptr,
          "Define Board Shape from 3D body: the 2D editor cannot pick a face of a model's solid, and the board shape "
          "is not taken from a model's footprint" },
        { "D L", nullptr, "Slice Board Region: there are no board regions to slice (see D S R)" },
    };

    return omissions;
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& PcbSequenceRoots()
{
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = {
        { &ACTIONS::sequencePlace, 'P' },   { &ACTIONS::sequenceEdit, 'E' },     { &ACTIONS::sequenceMove, 'M' },
        { &ACTIONS::sequenceSelect, 'S' },  { &ACTIONS::sequenceDeselect, 'X' }, { &ACTIONS::sequenceAlign, 'A' },
        { &ACTIONS::sequenceJump, 'J' },    { &ACTIONS::sequenceView, 'V' },     { &ACTIONS::sequenceProject, 'C' },
        { &ACTIONS::sequenceDesign, 'D' },  { &ACTIONS::sequenceTools, 'T' },    { &ACTIONS::sequenceReports, 'R' },
        { &ACTIONS::sequenceOptions, 'O' }, { &ACTIONS::sequenceFile, 'F' },     { &PCB_ACTIONS::sequenceRoute, 'U' },
        { &PCB_ACTIONS::sequenceNets, 'N' }
    };

    return roots;
}


bool PCB_EDIT_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( PcbMenuBar() );
    aSpec.m_roots = PcbSequenceRoots();
    return true;
}
