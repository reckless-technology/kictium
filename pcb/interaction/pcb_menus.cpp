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


// On macOS, wxWidgets moves a Preferences item into the application menu, and the bar has two (Tools and Options). The
// one at the end of Tools is kept out of the menus there, with its separator, so the one moved is the one in Options
// and Tools does not end in a separator. It stays in the tree as a key-only entry, so `T` `P` works on every platform.
static bool isNotMacOS()
{
#ifdef __WXMAC__
    return false;
#else
    return true;
#endif
}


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
static MENU_DEF pourItem( const wxString& aLabel, const TOOL_ACTION&                  aAction,
                          wxString ( *aCaption )( const POLYGON_POURS::COUNTS& ), int POLYGON_POURS::COUNTS::* aActsOn )
{
    return MENU_DEF::Item( aLabel, aAction )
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

    return M::Submenu( _( "Poly&gon Pours" ), { pourItem( _( "Repour &All" ), PCB_ACTIONS::zoneFillAll,
                                                          POLYGON_POURS::RepourAllCaption, &COUNTS::m_shelvable ),
                                                pourItem( _( "&Repour Selected" ), PCB_ACTIONS::zoneFill,
                                                          POLYGON_POURS::RepourSelectedCaption, &COUNTS::m_selected ),
                                                pourItem( _( "Repour M&odified" ), PCB_ACTIONS::zoneFillModified,
                                                          POLYGON_POURS::RepourModifiedCaption, &COUNTS::m_modified ),
                                                M::Item( _( "Polygon &Manager..." ), PCB_ACTIONS::zonesManager ),
                                                pourItem( _( "S&helve" ), PCB_ACTIONS::zoneShelve,
                                                          POLYGON_POURS::ShelveCaption, &COUNTS::m_shelvable ),
                                                pourItem( _( "R&estore" ), PCB_ACTIONS::zoneRestore,
                                                          POLYGON_POURS::RestoreCaption, &COUNTS::m_shelved ) } );
}


static MENU_DEF keyOnlyOnMacOS( const MENU_DEF& aEntry )
{
#ifdef __WXMAC__
    return aEntry.KeyOnly();
#else
    return aEntry;
#endif
}


MENU_DEF PcbPlaceMenu()
{
    using M = MENU_DEF;

    M constraints = M::Submenu( _( "Co&nstraints" ), {} );

    for( const TOOL_ACTION* action : PCB_ACTIONS::ConstraintAddActions() )
        constraints.m_children.push_back( M::Item( action->GetFriendlyName(), *action ) );

    constraints.m_children.push_back( M::Separator() );
    constraints.m_children.push_back( M::Item( _( "&Remove Constraints" ), PCB_ACTIONS::removeConstraints ) );

    M place = M::Submenu(
            _( "&Place" ),
            { M::Item( _( "&Track (Interactive Routing)" ), PCB_ACTIONS::routeSingleTrack ),
              M::Item( _( "&Via" ), PCB_ACTIONS::drawVia ),
              M::Item( _( "&Component..." ), PCB_ACTIONS::placeFootprint ),
              M::Item( _( "Poly&gon Pour" ), PCB_ACTIONS::drawZone ),
              M::Item( _( "Pol&ygon Pour Cutout" ), PCB_ACTIONS::drawPourCutout ),
              M::Item( _( "Rule Area (&Keepout)" ), PCB_ACTIONS::drawRuleArea ),
              M::Separator(),
              M::Item( _( "&Line" ), PCB_ACTIONS::drawLine ),
              M::Item( _( "Text &String" ), PCB_ACTIONS::placeText ),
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
              M::Separator(),
              M::Item( _( "V&ia Stack" ), PCB_ACTIONS::placeViaStack ),
              M::Item( _( "&Make Via Stack" ), PCB_ACTIONS::makeViaStack ),
              M::Item( _( "Copper Thieving &Zone" ), PCB_ACTIONS::drawCopperThievingZone ),
              M::Submenu( _( "&Board Graphics" ),
                          { M::Item( _( "&Ellipse" ), PCB_ACTIONS::drawEllipse ),
                            M::Item( _( "Ellipse &Arc" ), PCB_ACTIONS::drawEllipseArc ),
                            M::Item( _( "&Bezier" ), PCB_ACTIONS::drawBezier ),
                            M::Item( _( "Reference &Image..." ), PCB_ACTIONS::placeReferenceImage ),
                            M::Item( _( "Te&xt Box" ), PCB_ACTIONS::drawTextBox ),
                            M::Item( _( "&Table" ), PCB_ACTIONS::drawTable ),
                            M::Item( _( "&Point" ), PCB_ACTIONS::placePoint ),
                            M::Item( _( "Bar&code" ), PCB_ACTIONS::placeBarcode ),
                            M::Item( _( "&Subgrid" ), PCB_ACTIONS::placeSubGrid ) } ),
              M::Submenu( _( "Micro&wave Shapes" ),
                          { M::Item( _( "&Line" ), PCB_ACTIONS::microwaveCreateLine ),
                            M::Item( _( "&Gap" ), PCB_ACTIONS::microwaveCreateGap ),
                            M::Item( _( "&Stub" ), PCB_ACTIONS::microwaveCreateStub ),
                            M::Item( _( "S&tub Arc" ), PCB_ACTIONS::microwaveCreateStubArc ),
                            M::Item( _( "&Polygonal Shape" ), PCB_ACTIONS::microwaveCreateFunctionShape ) } ),
              constraints,
              M::Submenu( _( "Doc&umentation" ),
                          { M::Item( _( "&Characteristics Table" ), PCB_ACTIONS::placeCharacteristics ),
                            M::Item( _( "&Stackup Table" ), PCB_ACTIONS::placeStackup ),
                            M::Item( _( "Drill Cha&rt" ), PCB_ACTIONS::placeDrillChart ),
                            M::Item( _( "Drill &Map" ), PCB_ACTIONS::placeDrillMap ) } ),
              M::Submenu( _( "Drill &Origin" ), { M::Item( _( "&Set" ), PCB_ACTIONS::drillOrigin ),
                                                  M::Item( _( "&Reset" ), PCB_ACTIONS::drillResetOrigin ) } ),
              M::Submenu( _( "Auto-&Place Footprints" ),
                          { M::Item( _( "&Off-Board Footprints" ), PCB_ACTIONS::autoplaceOffboardComponents ),
                            M::Item( _( "&Selected Footprints" ), PCB_ACTIONS::autoplaceSelectedComponents ) } ) } );

    return place;
}


namespace
{
MENU_DEF buildPcbAlignMenu( const wxString& aLabel )
{
    using M = MENU_DEF;

    return M::Submenu( aLabel, { M::Item( _( "&Left" ), PCB_ACTIONS::alignLeft ),
                                 M::Item( _( "&Right" ), PCB_ACTIONS::alignRight ),
                                 M::Item( _( "&Top" ), PCB_ACTIONS::alignTop ),
                                 M::Item( _( "&Bottom" ), PCB_ACTIONS::alignBottom ),
                                 M::Item( _( "Horizontal &Centers" ), PCB_ACTIONS::alignCenterX ),
                                 M::Item( _( "&Vertical Centers" ), PCB_ACTIONS::alignCenterY ),
                                 M::Item( _( "&Distribute Horizontally" ), PCB_ACTIONS::distributeHorizontallyGaps ),
                                 M::Item( _( "Di&stribute Vertically" ), PCB_ACTIONS::distributeVerticallyGaps ) } );
}
} // namespace


namespace
{
/// Edit > DeSelect: the menu is reached by X, and its keys-only copy by E (Altium's E E)
MENU_DEF buildPcbDeselectMenu( const wxString& aLabel )
{
    using M = MENU_DEF;

    return M::Submenu( aLabel, { M::Item( _( "Lasso D&eselect" ), PCB_ACTIONS::deselectLasso ),
                                 M::Item( _( "&Inside Area" ), PCB_ACTIONS::deselectInsideArea ),
                                 M::Item( _( "&Outside Area" ), PCB_ACTIONS::deselectOutsideArea ),
                                 M::Item( _( "Touching &Line" ), PCB_ACTIONS::deselectTouchingLine ),
                                 M::Item( _( "Touching &Rectangle" ), PCB_ACTIONS::deselectTouchingRectangle ),
                                 M::Item( _( "&All" ), ACTIONS::unselectAll ), M::Separator(),
                                 M::Item( _( "All on La&yer" ), PCB_ACTIONS::deselectAllOnLayer ),
                                 M::Item( _( "&Free Objects" ), PCB_ACTIONS::deselectFreeObjects ), M::Separator(),
                                 M::Item( _( "&Toggle Selection" ), PCB_ACTIONS::toggleSelection ) } );
}
} // namespace


MENU_DEF PcbDeselectMenu( const wxString& aLabel )
{
    return buildPcbDeselectMenu( aLabel );
}


MENU_DEF PcbAlignMenu()
{
    return buildPcbAlignMenu( _( "&Align" ) );
}


MENU_DEF PcbAlignKeysMenu()
{
    // Altium's Edit > Align is reached by E G; the menu is Edit > Align (E A, also the A popup), so this is the same
    // entries again under G, for the keys only
    return buildPcbAlignMenu( _( "Ali&gn" ) ).KeyOnly();
}


MENU_DEF PcbMenuBar()
{
    using M = MENU_DEF;

    // The entries follow the Altium-style note, 6.3: the letter of an entry is the letter that follows the
    // menu's own in the note's key sequence, so the key-sequence engine can read this tree.

    M file = M::Submenu(
            _( "&File" ),
            { M::Item( _( "&New..." ), ACTIONS::doNew )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Item( _( "&Open..." ), ACTIONS::open )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Slot( _( "Open &Recent" ), PCB_MENU_SLOT::OPEN_RECENT ),
              M::Item( _( "Appen&d Board..." ), PCB_ACTIONS::appendBoard ),
              M::Item( _( "Co&mpare with File..." ), PCB_ACTIONS::compareBoardWithFile ),
              M::Item( _( "Compare with Histor&y..." ), PCB_ACTIONS::compareBoardWithHistory ),
              M::Separator(),
              M::Item( _( "&Save" ), ACTIONS::save ),
              M::Item( _( "Save &As..." ), ACTIONS::saveAs )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Item( _( "Save &Copy As..." ), ACTIONS::saveCopy )
                      .When(
                              []()
                              {
                                  return !Kiface().IsSingle();
                              } ),
              M::Item( _( "Re&vert" ), ACTIONS::revert ),
              M::Separator(),
              M::Item( _( "Resc&ue Autosave..." ), PCB_ACTIONS::rescueAutosave ),
              M::Separator(),
              M::Submenu( _( "&Import" ),
                          { M::Item( _( "&Netlist..." ), PCB_ACTIONS::importNetlist ),
                            M::Item( _( "&Specctra Session..." ), PCB_ACTIONS::importSpecctraSession ),
                            M::Item( _( "&Graphics..." ), PCB_ACTIONS::placeImportedGraphics ),
                            M::Item( _( "Non-KiCad &Board File..." ), PCB_ACTIONS::openNonKicadBoard ) } ),
              M::Submenu( _( "&Export" ),
                          { M::Item( _( "Specctra &DSN..." ), PCB_ACTIONS::exportSpecctraDSN ),
                            M::Item( _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( _( "Altium Designer &Project..." ), ACTIONS::exportToAltium ),
                            M::Item( _( "&GenCAD..." ), PCB_ACTIONS::exportGenCAD ),
                            M::Item( _( "&VRML..." ), PCB_ACTIONS::exportVRML ),
                            M::Item( _( "&IDFv3..." ), PCB_ACTIONS::exportIDF ),
                            M::Item( _( "S&TEP/GLB/BREP/XAO/PLY/STL..." ), PCB_ACTIONS::exportSTEP ),
                            M::Item( _( "Footprint &Association (.cmp) File..." ), PCB_ACTIONS::exportCmpFile ),
                            M::Item( _( "&Hyperlynx..." ), PCB_ACTIONS::exportHyperlynx ),
                            M::Slot( _( "Netli&st..." ), PCB_MENU_SLOT::EXPORT_NETLIST ), M::Separator(),
                            M::Item( _( "&Footprints..." ), PCB_ACTIONS::exportFootprints ) } ),
              M::Submenu( _( "&Fabrication Outputs" ),
                          { M::Item( _( "&Gerbers (.gbr)..." ), PCB_ACTIONS::generateGerbers ),
                            M::Item( _( "&Drill Files (.drl)..." ), PCB_ACTIONS::generateDrillFiles ),
                            M::Item( _( "&IPC-2581 File..." ), PCB_ACTIONS::generateIPC2581File ),
                            M::Item( _( "&ODB++ File..." ), PCB_ACTIONS::generateODBPPFile ),
                            M::Item( _( "&Placement Files..." ), PCB_ACTIONS::generatePosFile ),
                            M::Item( _( "&Report File..." ), PCB_ACTIONS::generateReportFile ),
                            M::Item( _( "IPC-D-356 &Netlist File..." ), PCB_ACTIONS::generateD356File ),
                            M::Item( _( "&Bill of Materials..." ), PCB_ACTIONS::generateBOM ),
                            M::Item( _( "&Legacy Bill of Materials..." ), PCB_ACTIONS::generateBOMLegacy ) } ),
              M::Separator(),
              M::Item( _( "&Print..." ), ACTIONS::print ),
              M::Item( _( "P&lot..." ), ACTIONS::plot ),
              M::Separator(),
              M::Slot( _( "Quit" ), PCB_MENU_SLOT::EXIT ) } );

    M edit = M::Submenu(
            _( "&Edit" ),
            { M::Item( _( "&Undo" ), ACTIONS::undo ),
              M::Item( _( "&Redo" ), ACTIONS::redo ),
              M::Separator(),
              M::Item( _( "Cu&t" ), ACTIONS::cut ),
              M::Item( _( "&Copy" ), ACTIONS::copy ),
              M::Item( _( "&Paste" ), ACTIONS::paste ),
              M::Item( _( "Paste Specia&l..." ), ACTIONS::pasteSpecial ),
              M::Item( _( "Delete Select&ion" ), ACTIONS::doDelete ),
              M::Separator(),
              M::Item( _( "&Delete" ), ACTIONS::deleteTool ),
              M::Separator(),
              M::Item( _( "&Find..." ), ACTIONS::find ),
              M::Item( _( "Fi&nd Similar Objects..." ), PCB_ACTIONS::findSimilar ),
              M::Separator(),
              M::Submenu( _( "&Move" ), { M::Item( _( "&Move" ), PCB_ACTIONS::move ),
                                          M::Item( _( "Move &Selection" ), PCB_ACTIONS::move ).KeyOnly(),
                                          M::Item( _( "&Drag" ), PCB_ACTIONS::drag45Degree ),
                                          M::Item( _( "Move &Component" ), PCB_ACTIONS::moveComponent ),
                                          M::Item( _( "&Break Track" ), PCB_ACTIONS::breakTrack ),
                                          M::Item( _( "Move Selection by &X, Y..." ), PCB_ACTIONS::moveExact ),
                                          M::Item( _( "Fl&ip Selection" ), PCB_ACTIONS::flip ),
                                          M::Item( _( "R&otate Selection" ), PCB_ACTIONS::rotateCcw ) } ),
              M::Submenu( _( "&Select" ),
                          { M::Item( _( "Lasso S&elect" ), ACTIONS::selectSetLasso ),
                            M::Item( _( "&Inside Area" ), ACTIONS::selectSetRect ),
                            M::Item( _( "&Outside Area" ), PCB_ACTIONS::selectOutsideArea ),
                            M::Item( _( "To&uching Rectangle" ), PCB_ACTIONS::selectTouchingRectangle ),
                            M::Item( _( "Touching &Line" ), PCB_ACTIONS::selectTouchingLine ),
                            M::Item( _( "&All" ), ACTIONS::selectAll ),
                            M::Item( _( "&Board" ), PCB_ACTIONS::selectBoard ), M::Separator(),
                            M::Item( _( "&Net" ), PCB_ACTIONS::selectNet ),
                            M::Item( _( "Connected Co&pper" ), PCB_ACTIONS::selectConnectedCopper ),
                            M::Item( _( "Physical &Connection" ), PCB_ACTIONS::selectConnection ), M::Separator(),
                            M::Item( _( "All on La&yer" ), PCB_ACTIONS::selectAllOnLayer ),
                            M::Item( _( "&Free Objects" ), PCB_ACTIONS::selectFreeObjects ),
                            M::Item( _( "All Loc&ked" ), PCB_ACTIONS::selectAllLocked ),
                            M::Item( _( "Off &Grid Pads" ), PCB_ACTIONS::selectOffGridPads ), M::Separator(),
                            M::Item( _( "&Toggle Selection" ), PCB_ACTIONS::toggleSelection ) } ),
              buildPcbDeselectMenu( _( "DeSelect (&X)" ) ),
              buildPcbDeselectMenu( _( "DeSelect (&E)" ) ).KeyOnly(),
              PcbAlignMenu(),
              PcbAlignKeysMenu(),
              M::Submenu( _( "&Jump" ),
                          { M::Item( _( "&Absolute Origin" ), PCB_ACTIONS::jumpToAbsoluteOrigin ),
                            M::Item( _( "Current &Origin" ), PCB_ACTIONS::jumpToCurrentOrigin ), M::Separator(),
                            M::Item( _( "To &Component..." ), PCB_ACTIONS::jumpToComponent ),
                            M::Item( _( "To &Net..." ), PCB_ACTIONS::jumpToNet ),
                            M::Item( _( "To &Pad..." ), PCB_ACTIONS::jumpToPad ),
                            M::Item( _( "To &String..." ), PCB_ACTIONS::jumpToString ) } ),
              M::Submenu( _( "&Origin" ), { M::Item( _( "&Set" ), ACTIONS::gridSetOrigin ),
                                            M::Item( _( "&Reset" ), ACTIONS::gridResetOrigin ) } ) } );

    M view = M::Submenu(
            _( "&View" ),
            { M::Item( _( "&Fit Board" ), ACTIONS::zoomFitObjects ),
              M::Item( _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( _( "Zoom &Area" ), ACTIONS::zoomTool ),
              M::Item( _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Item( _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( _( "&Zoom Last" ), ACTIONS::zoomUndo ),
              M::Item( _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(),
              M::CheckItem( _( "Flip &Board" ), PCB_ACTIONS::flipBoard ),
              M::CheckItem( _( "Board P&lanning Mode" ), PCB_ACTIONS::boardPlanningMode ),
              M::Item( _( "2D La&yout Mode" ), PCB_ACTIONS::layoutMode2D ),
              M::Item( _( "&3D Layout Mode" ), ACTIONS::show3DViewer ),
              M::Separator(),
              M::Item( _( "Full &Screen" ), ACTIONS::fullScreen ),
              M::Slot( _( "Document Tabs" ), PCB_MENU_SLOT::DOCUMENT_TABS ),
              M::Separator(),
              M::Submenu( _( "&Grids" ), { M::Item( _( "Next &Grid" ), ACTIONS::gridNext ),
                                           M::Item( _( "&Reverse Grid" ), ACTIONS::gridPrev ),
                                           M::Item( _( "Grid &Visible" ), ACTIONS::toggleGrid ),
                                           M::Item( _( "&Set Grid..." ), ACTIONS::gridProperties ) } ),
              M::Item( _( "Toggle &Units" ), ACTIONS::toggleUnits ),
              M::Separator(),
              M::Submenu( _( "&Panels" ), { M::CheckItem( _( "&Properties" ), ACTIONS::showProperties ),
                                            M::CheckItem( _( "&Search" ), PCB_ACTIONS::showSearch ),
                                            M::Item( _( "Selection &Filter" ), ACTIONS::showSelectionFilter ),
                                            M::Item( _( "&Toggle All Panels" ), ACTIONS::toggleAllPanes ),
                                            M::Item( _( "Panel F&ocus" ), ACTIONS::switchPanelFocus ),
                                            M::CheckItem( _( "&Appearance" ), PCB_ACTIONS::showLayersManager ),
                                            M::CheckItem( _( "&Layer Tab Bar" ), PCB_ACTIONS::showLayerTabBar ),
                                            M::CheckItem( _( "&Heads-Up Display" ), PCB_ACTIONS::toggleHeadsUp ),
                                            M::CheckItem( _( "&Net Inspector" ), PCB_ACTIONS::showNetInspector ),
                                            M::CheckItem( _( "&Messages" ), PCB_ACTIONS::showMessagesPanel ),
                                            M::CheckItem( _( "&Constraints" ), PCB_ACTIONS::showConstraintsPanel ),
                                            M::CheckItem( _( "&Git Commit" ), ACTIONS::showGitCommitPane ),
                                            M::CheckItem( _( "Design &Blocks" ), PCB_ACTIONS::showDesignBlockPanel )
                                                    .When(
                                                            []()
                                                            {
                                                                return ADVANCED_CFG::GetCfg().m_EnablePcbDesignBlocks;
                                                            } ) } ),
              M::Submenu( _( "Co&nnections" ),
                          { M::CheckItem( _( "Show/Hide &All Connections" ), PCB_ACTIONS::showRatsnest ),
                            M::Item( _( "Show &Net Connections" ), PCB_ACTIONS::showNetInRatsnest ),
                            M::Item( _( "Hide Net Connect&ions" ), PCB_ACTIONS::hideNetInRatsnest ),
                            // Altium's own order of the keys is show or hide, then all or a net
                            M::Submenu( _( "&Show" ), { M::Item( _( "&All" ), PCB_ACTIONS::showRatsnest ),
                                                        M::Item( _( "&Net" ), PCB_ACTIONS::showNetInRatsnest ) } )
                                    .KeyOnly(),
                            M::Submenu( _( "&Hide" ), { M::Item( _( "&All" ), PCB_ACTIONS::showRatsnest ),
                                                        M::Item( _( "&Net" ), PCB_ACTIONS::hideNetInRatsnest ) } )
                                    .KeyOnly() } ),
              M::Item( _( "Foo&tprint Browser" ), ACTIONS::showFootprintBrowser ),
              M::Item( _( "3D Vie&wer" ), PCB_ACTIONS::show3DViewerWindow ),
              M::Submenu( _( "Drawing &Mode" ),
                          { M::CheckItem( _( "Zones &Filled" ), PCB_ACTIONS::zoneDisplayFilled ),
                            M::CheckItem( _( "Zones &Outline" ), PCB_ACTIONS::zoneDisplayOutline ),
                            M::CheckItem( _( "Zones Fra&ctured" ), PCB_ACTIONS::zoneDisplayFractured )
                                    .When(
                                            []()
                                            {
                                                return ADVANCED_CFG::GetCfg().m_ExtraZoneDisplayModes;
                                            } ),
                            M::CheckItem( _( "Zones &Triangulated" ), PCB_ACTIONS::zoneDisplayTriangulated )
                                    .When(
                                            []()
                                            {
                                                return ADVANCED_CFG::GetCfg().m_ExtraZoneDisplayModes;
                                            } ),
                            M::Separator(), M::CheckItem( _( "&Pads" ), PCB_ACTIONS::padDisplayMode ),
                            M::CheckItem( _( "&Vias" ), PCB_ACTIONS::viaDisplayMode ),
                            M::CheckItem( _( "T&racks" ), PCB_ACTIONS::trackDisplayMode ), M::Separator(),
                            M::CheckItem( _( "&Graphics Outlines" ), PCB_ACTIONS::graphicsOutlines ),
                            M::CheckItem( _( "Te&xt Outlines" ), PCB_ACTIONS::textOutlines ) } ),
              M::Submenu( _( "2D &View Presets" ),
                          { M::CheckItem( _( "Kictium &Standard 2D" ), PCB_ACTIONS::viewPresetStandard2D ),
                            M::CheckItem( _( "Kictium &Transparent 2D" ), PCB_ACTIONS::viewPresetTransparent2D ) } ),
              M::Submenu( _( "&Contrast Mode" ),
                          { M::CheckItem( _( "&High Contrast Mode" ), ACTIONS::highContrastMode ),
                            M::Item( _( "&Decrease Layer Opacity" ), PCB_ACTIONS::layerAlphaDec ),
                            M::Item( _( "&Increase Layer Opacity" ), PCB_ACTIONS::layerAlphaInc ) } ),
              M::Slot( _( "Layer Preset Switcher" ), PCB_MENU_SLOT::LAYER_PRESET_SWITCHER ) } );

    M project = M::Submenu( _( "Proje&ct" ), { M::Item( _( "&Compile" ), PCB_ACTIONS::compileDRC ),
                                               M::Item( _( "Project &Options..." ), PCB_ACTIONS::boardSetup ),
                                               M::Item( _( "Browse &Violations" ), PCB_ACTIONS::browseViolations ),
                                               M::Separator(), M::Item( _( "&Next Marker" ), ACTIONS::nextMarker ),
                                               M::Item( _( "&Previous Marker" ), ACTIONS::prevMarker ),
                                               M::Item( _( "&Exclude Marker" ), ACTIONS::excludeMarker ) } );

    // The constraints submenu is the list the context menu uses, so the two cannot drift
    M place = PcbPlaceMenu();

    M design = M::Submenu(
            _( "&Design" ),
            { // Board Planning Mode takes D R for Redefine Board Shape, as Altium does; the rules editor is back with the
              // 2D layout
              M::Item( _( "&Redefine Board Shape" ), PCB_ACTIONS::redefineBoardShape ).When( PlanningModeActive ),
              M::Item( _( "E&dit Board Shape" ), PCB_ACTIONS::editBoardShape ).When( PlanningModeActive ),
              M::Item( _( "&Move Board Shape" ), PCB_ACTIONS::moveBoardShape ).When( PlanningModeActive ),
              M::Separator().When( PlanningModeActive ),
              M::Item( _( "&Rules..." ), PCB_ACTIONS::rulesEditor ).When( PlanningModeInactive ),
              M::Item( _( "Rule &Wizard..." ), PCB_ACTIONS::ruleWizard ),
              M::Item( _( "Layer Stac&k Manager..." ), PCB_ACTIONS::layerStackManager ).KeyOnly(),
              M::Item( _( "&Classes..." ), PCB_ACTIONS::boardSetup ).KeyOnly(), M::Separator(),
              M::Item( _( "&Import Changes From Schematic..." ), ACTIONS::updatePcbFromSchematic ),
              M::Item( _( "&Update Schematic from PCB..." ), ACTIONS::updateSchematicFromPcb ), M::Separator(),
              M::Item( _( "&Net Inspector" ), PCB_ACTIONS::showNetInspector ), M::Separator(),
              M::Submenu( _( "Board &Shape" ),
                          { M::Item( _( "&Define from Selected Objects" ), PCB_ACTIONS::boardShapeFromSelection ),
                            M::Item( _( "Create &Primitives From Board Shape" ), PCB_ACTIONS::boardShapePrimitives ),
                            M::Item( _( "Define Board &Cutout" ), PCB_ACTIONS::boardShapeCutout ) } ) } );

    M tools = M::Submenu(
            _( "&Tools" ),
            { M::Item( _( "&Design Rule Check..." ), PCB_ACTIONS::runDRC ),
              M::Item( _( "Reset Error &Markers" ), PCB_ACTIONS::resetErrorMarkers ),
              PolygonPoursMenu(),
              M::Item( _( "T&eardrops..." ), PCB_ACTIONS::editTeardrops ),
              M::Item( _( "Re-A&nnotate..." ), PCB_ACTIONS::boardReannotate ),
              M::Item( _( "Via Stitc&hing" ), PCB_ACTIONS::drawViaStitchArea ),
              M::Item( _( "&Cross Probe" ), PCB_ACTIONS::crossProbe ),
              M::Item( _( "Cross Select Mode" ), ACTIONS::crossSelectMode ),
              M::Separator(),
              M::Submenu( _( "Edit &Objects" ),
                          { M::Item( _( "Extend &Graphic" ), PCB_ACTIONS::extendGraphic ),
                            M::Item( _( "&Trim Graphic" ), PCB_ACTIONS::trimGraphic ),
                            M::Item( _( "Tracks and &Vias..." ), PCB_ACTIONS::editTracksAndVias ),
                            M::Item( _( "Te&xt and Graphics..." ), PCB_ACTIONS::editTextAndGraphics ),
                            M::Item( _( "&Mirror" ), PCB_ACTIONS::mirrorInteractive ),
                            M::Item( _( "Change &Footprints..." ), PCB_ACTIONS::changeFootprints ),
                            M::Item( _( "S&wap Layers..." ), PCB_ACTIONS::swapLayers ),
                            M::Item( _( "&Regenerate Tuning Patterns" ), PCB_ACTIONS::regenerateAllTuning ),
                            M::Item( _( "Footprint Fi&elds..." ), PCB_ACTIONS::editFootprintFields ) } ),
              M::Submenu( _( "Cle&anup" ), { M::Item( _( "&Tracks and Vias..." ), PCB_ACTIONS::cleanupTracksAndVias ),
                                             M::Item( _( "&Unused Pads..." ), PCB_ACTIONS::removeUnusedPads ),
                                             M::Item( _( "&Graphics..." ), PCB_ACTIONS::cleanupGraphics ),
                                             M::Item( _( "&Repair Board" ), PCB_ACTIONS::repairBoard ) } ),
              M::Separator(),
              M::Item( _( "&Footprint Editor" ), ACTIONS::showFootprintEditor ),
              M::Item( _( "Update Footprints from Librar&y..." ), PCB_ACTIONS::updateFootprints ),
              M::Item( _( "Migrate &3D Models..." ), PCB_ACTIONS::migrate3DModels ),
              M::Item( _( "Collect 3D Model&s..." ), PCB_ACTIONS::collect3DModels ),
              M::Item( _( "Dr&ill Groups..." ), PCB_ACTIONS::showDrillGroups ),
              M::Separator(),
              M::Submenu( _( "Gene&rators" ),
                          { M::Item( _( "&Manager" ), PCB_ACTIONS::generatorsShowManager ),
                            M::Item( _( "Regenerate &All" ), PCB_ACTIONS::regenerateAll ),
                            M::Item( _( "Regenerate &Selected" ), PCB_ACTIONS::regenerateSelected ) } )
                      .When(
                              []()
                              {
                                  return ADVANCED_CFG::GetCfg().m_EnableGenerators;
                              } ),
              M::Submenu(
                      _( "Mu&lti-Channel" ),
                      { M::Item( _( "&Generate Placement Rule Areas..." ), PCB_ACTIONS::generatePlacementRuleAreas ),
                        M::Item( _( "Expand to &Matching Topology" ), PCB_ACTIONS::expandToMatchingTopology ),
                        M::Item( _( "Expand to &Largest Topology" ), PCB_ACTIONS::expandToLargestTopology ),
                        M::Item( _( "&Repeat Layout..." ), PCB_ACTIONS::repeatLayout ),
                        M::Item( _( "&Update Linked Layouts..." ), PCB_ACTIONS::updateLinkedLayouts ),
                        M::Item( _( "U&nlink Layout" ), PCB_ACTIONS::unlinkLayout ) } ),
              M::Separator(),
              M::Item( _( "Schema&tic Editor" ), PCB_ACTIONS::showEeschema ),
              M::Item( _( "Pro&ject Manager" ), ACTIONS::showProjectManager )
                      .When(
                              []()
                              {
                                  return !Kiface().IsSingle();
                              } ),
              M::Item( _( "Calc&ulator Tools" ), ACTIONS::showCalculatorTools ),
              M::Slot( _( "External Plugins" ), PCB_MENU_SLOT::PLUGINS ),
              M::Separator().When( isNotMacOS ),
              keyOnlyOnMacOS( M::Item( _( "&Preferences..." ), ACTIONS::openPreferences ) ) } );

    M route = M::Submenu( _( "Ro&ute" ),
                          { M::Item( _( "Interactive Rou&ting" ), PCB_ACTIONS::routeSingleTrack ),
                            M::Item( _( "Interactive D&ifferential Pair Routing" ), PCB_ACTIONS::routeDiffPair ),
                            M::Item( _( "Length Tuning (Single T&rack)" ), PCB_ACTIONS::tuneSingleTrack ),
                            M::Item( _( "Length Tuning (Differential &Pair)" ), PCB_ACTIONS::tuneDiffPair ),
                            M::Item( _( "S&kew Tuning (Differential Pair)" ), PCB_ACTIONS::tuneSkew ), M::Separator(),
                            M::Item( _( "G&loss Selected" ), PCB_ACTIONS::routerOptimizeSelected ),
                            M::Item( _( "Spread Tra&cks" ), PCB_ACTIONS::routerSpreadTracks ),
                            M::Submenu( _( "&Un-Route" ), { M::Item( _( "&All..." ), PCB_ACTIONS::globalDeletions ) } ),
                            M::Separator(), M::Item( _( "Select Lay&er Pair..." ), PCB_ACTIONS::selectLayerPair ),
                            M::Item( _( "Routing Setti&ngs..." ), PCB_ACTIONS::routerSettingsDialog ) } );

    // Reports as in the Altium Designer capture (issue 302): Bill of Materials, Project Reports, Netlist Status, the
    // measuring commands, Board Information. The Bill of Materials is the footprint fields table's export, the
    // PCB editor's own.
    M reports = M::Submenu(
            _( "&Reports" ),
            { M::Item( _( "Bil&l of Materials" ), PCB_ACTIONS::generateBOM ),
              M::Submenu( _( "Project &Reports" ),
                          { M::Item( _( "&Board Statistics" ), PCB_ACTIONS::boardStatistics ),
                            M::Item( _( "Footprint &Associations" ), PCB_ACTIONS::showFootprintAssociations ),
                            M::Item( _( "Footprint &Diff..." ), PCB_ACTIONS::diffFootprint ),
                            M::Item( _( "Inspect C&onstraints..." ), PCB_ACTIONS::inspectConstraints ),
                            M::Item( _( "Clearance &Resolution" ), PCB_ACTIONS::inspectClearance ) } ),
              M::Item( _( "&Netlist Status" ), PCB_ACTIONS::netlistStatus ), M::Separator(),
              M::Item( _( "&Measure Distance" ), ACTIONS::measureTool ),
              M::Item( _( "Measure &Primitives" ), PCB_ACTIONS::measurePrimitives ),
              M::Item( _( "Measure &Selected Objects" ), PCB_ACTIONS::measureSelectedObjects ), M::Separator(),
              M::Item( _( "&Board Information" ), PCB_ACTIONS::boardReport ) } );

    M options = M::Submenu( _( "&Options" ),
                            { M::Item( _( "Page &Settings..." ), ACTIONS::pageSettings ),
                              M::Item( _( "&Preferences..." ), ACTIONS::openPreferences ),
                              M::Item( _( "&Grids..." ), ACTIONS::gridProperties ),
                              M::Item( _( "Rou&ting Options..." ), PCB_ACTIONS::routerSettingsDialog ),
                              M::Item( _( "Layer Stac&k Manager..." ), PCB_ACTIONS::layerStackManager ).KeyOnly(),
                              M::Item( _( "Favorite Routing &Widths..." ), PCB_ACTIONS::predefinedSizes ).KeyOnly(),
                              M::Separator(), M::Item( _( "Conf&igure Paths..." ), ACTIONS::configurePaths ),
                              M::Item( _( "&Footprint Libraries..." ), ACTIONS::showFootprintLibTable ),
                              M::Item( _( "Design &Block Libraries..." ), ACTIONS::showDesignBlockLibTable )
                                      .When(
                                              []()
                                              {
                                                  return ADVANCED_CFG::GetCfg().m_EnablePcbDesignBlocks;
                                              } ),
                              M::Slot( _( "Language" ), PCB_MENU_SLOT::LANGUAGES ) } );

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, design, tools, route, reports, options } );
}


const std::vector<MENU_OMISSION>& PcbMenuOmissions()
{
    static const std::vector<MENU_OMISSION> omissions = {
        { "P P", "pcb.PadTool.placePad", "Pad: placed in the footprint editor only" },
        { "P B, P O, T B", nullptr, "3D bodies: new (note, 5.10)" },
        { "U U N, U U C, U U O", nullptr, "Un-Route net, connection, component: new composite actions" },
        { "G", nullptr, "Snap grid popup: new, small (5.7)" },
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
