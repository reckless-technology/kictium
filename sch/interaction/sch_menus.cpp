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

#include "sch_menus.h"

#include <memory>

#include <advanced_config.h>
#include <bitmaps.h>
#include <file_history.h>
#include <key_sequence.h>
#include <kiface_base.h>
#include <pgm_base.h>
#include <sch_edit_frame.h>
#include <settings/common_settings.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/sch_selection_tool.h>
#include <tools/sch_actions.h>
#include <widgets/panel_remote_symbol.h>
#include <widgets/wx_menubar.h>
#include <wx/translation.h>
#include <wx/intl.h>


MENU_DEF SchPlaceMenu()
{
    using M = MENU_DEF;

    return M::Submenu(
            'P', _( "&Place" ),
            { M::Item( 'P', _( "&Part..." ), SCH_ACTIONS::placeSymbol ),
              M::Item( 'W', _( "&Wire" ), SCH_ACTIONS::drawWire ),
              M::Item( 'B', _( "&Bus" ), SCH_ACTIONS::drawBus ),
              M::Item( 'U', _( "B&us Entry" ), SCH_ACTIONS::placeBusWireEntry ),
              M::Item( 'N', _( "&Net Label" ), SCH_ACTIONS::placeLabel ),
              M::Item( 'O', _( "P&ower Port" ), SCH_ACTIONS::placePower ),
              M::Item( 'R', _( "Hierarchical Po&rt" ), SCH_ACTIONS::placeHierLabel ),
              M::Item( 'C', _( "Off-Sheet &Connector" ), SCH_ACTIONS::placeGlobalLabel ),
              M::Item( 'J', _( "&Junction" ), SCH_ACTIONS::placeJunction ),
              M::Submenu( 'V', _( "Directi&ves" ),
                          { M::Item( 'N', _( "&No Connect Flag" ), SCH_ACTIONS::placeNoConnect ),
                            M::Item( 'M', _( "Para&meter Set (Directive Label)" ), SCH_ACTIONS::placeClassLabel ),
                            M::Item( 'L', _( "Ru&le Area" ), SCH_ACTIONS::drawRuleArea ) } ),
              M::Separator(),
              M::Item( 'S', _( "&Sheet Symbol" ), SCH_ACTIONS::drawSheet ),
              M::Item( 'E', _( "Sheet &Entry" ), SCH_ACTIONS::placeSheetPin ),
              M::Item( 'Y', _( "S&ynchronize Sheet Pins" ), SCH_ACTIONS::syncAllSheetsPins ),
              M::Item( 'I', _( "&Import Sheet..." ), SCH_ACTIONS::importSheet ),
              M::Separator(),
              M::Item( 'T', _( "&Text String" ), SCH_ACTIONS::placeSchematicText ),
              M::Item( 'F', _( "Text &Frame" ), SCH_ACTIONS::drawTextBox ),
              M::Item( 'A', _( "T&able" ), SCH_ACTIONS::drawTable ),
              M::Submenu( 'D', _( "&Drawing Tools" ),
                          { M::Item( 'L', _( "&Line" ), SCH_ACTIONS::drawLines ),
                            M::Item( 'R', _( "&Rectangle" ), SCH_ACTIONS::drawRectangle ),
                            M::Item( 'A', _( "&Arc" ), SCH_ACTIONS::drawArc ),
                            M::Item( 'U', _( "F&ull Circle" ), SCH_ACTIONS::drawCircle ),
                            M::Item( 'E', _( "&Ellipse" ), SCH_ACTIONS::drawEllipse ),
                            M::Item( 'C', _( "Ellipse Ar&c" ), SCH_ACTIONS::drawEllipseArc ),
                            M::Item( 'Y', _( "Pol&ygon" ), SCH_ACTIONS::drawPolygon ),
                            M::Item( 'B', _( "&Bezier" ), SCH_ACTIONS::drawBezier ),
                            M::Item( 'G', _( "&Graphic..." ), SCH_ACTIONS::placeImage ) } ) } );
}


namespace
{
MENU_DEF buildSchAlignMenu( wxUniChar aKey, const wxString& aLabel )
{
    using M = MENU_DEF;

    return M::Submenu( aKey, aLabel,
                       { M::Item( 'L', _( "&Left" ), SCH_ACTIONS::alignLeft ),
                         M::Item( 'R', _( "&Right" ), SCH_ACTIONS::alignRight ),
                         M::Item( 'T', _( "&Top" ), SCH_ACTIONS::alignTop ),
                         M::Item( 'B', _( "&Bottom" ), SCH_ACTIONS::alignBottom ),
                         M::Item( 'C', _( "Horizontal &Centers" ), SCH_ACTIONS::alignCenterX ),
                         M::Item( 'V', _( "&Vertical Centers" ), SCH_ACTIONS::alignCenterY ),
                         M::Item( 'G', _( "To &Grid" ), SCH_ACTIONS::alignToGrid ) } );
}
} // namespace


MENU_DEF SchAlignMenu()
{
    return buildSchAlignMenu( 'A', _( "&Align" ) );
}


MENU_DEF SchAlignKeysMenu()
{
    // Altium's Edit > Align is reached by E G: the same entries again under G, for the keys only
    return buildSchAlignMenu( 'G', _( "Ali&gn" ) ).KeyOnly();
}


MENU_DEF SchMenuBar()
{
    using M = MENU_DEF;

    // The entries follow altium-style-history.md#schematic-sequences: the letter of an entry is the letter that
    // follows the menu's own in the key sequence, so the key-sequence engine can read this tree.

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
              M::Slot( 'R', _( "Open &Recent" ), SCH_MENU_SLOT::OPEN_RECENT ),
              M::Separator().When(
                      []()
                      {
                          return Kiface().IsSingle();
                      } ),
              M::Item( 'S', _( "&Save" ), ACTIONS::save ),
              M::Item( 'A', _( "Save &As..." ), ACTIONS::saveAs )
                      .When(
                              []()
                              {
                                  return Kiface().IsSingle();
                              } ),
              M::Item( 'C', _( "Save &Copy As..." ), SCH_ACTIONS::saveCurrSheetCopyAs )
                      .When(
                              []()
                              {
                                  return !Kiface().IsSingle();
                              } ),
              M::Item( 'V', _( "Re&vert" ), ACTIONS::revert ), M::Separator(),
              M::Submenu( 'I', _( "&Import" ),
                          { M::Item( 'N', _( "&Non-KiCad Schematic..." ), SCH_ACTIONS::importNonKicadSchematic ),
                            M::Item( 'F', _( "&Footprint Assignments..." ), SCH_ACTIONS::importFPAssignments ),
                            M::Item( 'G', _( "&Graphics..." ), SCH_ACTIONS::importGraphics ) } ),
              M::Submenu( 'E', _( "&Export" ),
                          { M::Item( 'D', _( "&Drawing to Clipboard" ), SCH_ACTIONS::drawSheetOnClipboard ),
                            M::Item( 'S', _( "&Symbols..." ), SCH_ACTIONS::exportSymbolsToLibrary ),
                            M::Item( 'O', _( "For &Older KiCad Version..." ), ACTIONS::exportForOlderVersion ),
                            M::Item( 'P', _( "Altium Designer &Project..." ), ACTIONS::exportToAltium ) } ),
              M::Separator(), M::Item( 'M', _( "Co&mpare with File..." ), SCH_ACTIONS::compareSchematicWithFile ),
              M::Item( 'Y', _( "Compare with Histor&y..." ), SCH_ACTIONS::compareSchematicWithHistory ), M::Separator(),
              M::Item( 'P', _( "&Print..." ), ACTIONS::print ), M::Item( 'L', _( "P&lot..." ), ACTIONS::plot ),
              M::Separator(), M::Slot( 'Q', _( "Quit" ), SCH_MENU_SLOT::EXIT ) } );

    M edit = M::Submenu(
            'E', _( "&Edit" ),
            { M::Item( 'U', _( "&Undo" ), ACTIONS::undo ),
              M::Item( 'R', _( "&Redo" ), ACTIONS::redo ),
              M::Separator(),
              M::Item( 'T', _( "Cu&t" ), ACTIONS::cut ),
              M::Item( 'C', _( "&Copy" ), ACTIONS::copy ),
              M::Item( 'E', _( "Copy as T&ext" ), ACTIONS::copyAsText ),
              M::Item( 'P', _( "&Paste" ), ACTIONS::paste ),
              M::Item( 'L', _( "Paste Specia&l..." ), ACTIONS::pasteSpecial ),
              M::Item( 'O', _( "Delete Selecti&on" ), ACTIONS::doDelete ),
              M::Separator(),
              M::Item( 'D', _( "&Delete" ), ACTIONS::deleteTool ),
              M::Item( 'W', _( "Break &Wire" ), SCH_ACTIONS::breakWire ),
              M::Item( 'N', _( "Fi&nd Similar Objects..." ), SCH_ACTIONS::findSimilar ),
              M::Separator(),
              M::Submenu( 'M', _( "&Move" ),
                          { M::Item( 'M', _( "&Move" ), SCH_ACTIONS::move ),
                            M::Item( 'D', _( "&Drag" ), SCH_ACTIONS::drag ),
                            M::Item( 'S', _( "Move &Selection" ), SCH_ACTIONS::move ).KeyOnly(),
                            M::Item( 'R', _( "D&rag Selection" ), SCH_ACTIONS::drag ).KeyOnly(),
                            M::Item( 'E', _( "Rotat&e Selection" ), SCH_ACTIONS::rotateCCW ),
                            M::Item( 'L', _( "Rotate C&lockwise" ), SCH_ACTIONS::rotateCW ) } ),
              M::Submenu( 'S', _( "&Select" ),
                          { M::Item( 'A', _( "&All" ), ACTIONS::selectAll ),
                            M::Item( 'C', _( "&Connection" ), SCH_ACTIONS::selectConnection ),
                            M::Item( 'N', _( "&Next Net Item" ), SCH_ACTIONS::nextNetItem ),
                            M::Item( 'I', _( "&Inside Area" ), ACTIONS::selectSetRect ),
                            M::Item( 'E', _( "Lasso S&elect" ), ACTIONS::selectSetLasso ) } ),
              M::Submenu( 'X', _( "DeSelect (&X)" ), { M::Item( 'A', _( "&All" ), ACTIONS::unselectAll ) } ),
              SchAlignMenu(),
              SchAlignKeysMenu(),
              M::Submenu( 'J', _( "&Jump" ), { M::Item( 'C', _( "To &Component..." ), ACTIONS::find ) } ),
              M::Separator(),
              M::Item( 'F', _( "&Find..." ), ACTIONS::find ),
              M::Item( 'I', _( "F&ind and Replace..." ), ACTIONS::findAndReplace ),
              M::Separator(),
              M::Item( 'H', _( "Text and Grap&hics Properties..." ), SCH_ACTIONS::editTextAndGraphics ),
              M::Item( 'Y', _( "Change S&ymbols..." ), SCH_ACTIONS::changeSymbols ),
              M::Item( 'V', _( "Page Number (&V)..." ), SCH_ACTIONS::editPageNumber ),
              M::Submenu(
                      'B', _( "Attri&butes" ),
                      { M::CheckItem( 'S', _( "Exclude from &Simulation" ), SCH_ACTIONS::setExcludeFromSim ),
                        M::CheckItem( 'B', _( "Exclude from &BOM" ), SCH_ACTIONS::setExcludeFromBOM ),
                        M::CheckItem( 'R', _( "Exclude from Boa&rd" ), SCH_ACTIONS::setExcludeFromBoard ),
                        M::CheckItem( 'P', _( "Exclude from &Position Files" ), SCH_ACTIONS::setExcludeFromPosFiles ),
                        M::CheckItem( 'D', _( "&Do Not Populate" ), SCH_ACTIONS::setDNP ) } ) } );

    M view = M::Submenu(
            'V', _( "&View" ),
            { M::Item( 'D', _( "Fit &Document" ), ACTIONS::zoomFitScreen ),
              M::Item( 'F', _( "&Fit All Objects" ), ACTIONS::zoomFitObjects ),
              M::Item( 'A', _( "Zoom &Area" ), ACTIONS::zoomTool ),
              M::Item( 'E', _( "S&elected Objects" ), ACTIONS::zoomFitSelection ),
              M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
              M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ),
              M::Item( 'Z', _( "&Zoom Last" ), ACTIONS::zoomUndo ), M::Item( 'R', _( "&Redraw" ), ACTIONS::zoomRedraw ),
              M::Separator(), M::Item( 'S', _( "Full &Screen" ), ACTIONS::fullScreen ),
              M::Slot( 'K', _( "Sheet Tabs" ), SCH_MENU_SLOT::DOCUMENT_TABS ), M::Separator(),
              M::Submenu( 'G', _( "&Grids" ),
                          { M::Item( 'G', _( "Next &Grid" ), ACTIONS::gridNext ),
                            M::Item( 'R', _( "&Reverse Grid" ), ACTIONS::gridPrev ),
                            M::Item( 'V', _( "Grid &Visible" ), ACTIONS::toggleGrid ),
                            M::Item( 'S', _( "&Set Grid..." ), ACTIONS::gridProperties ) } ),
              M::Item( 'U', _( "Toggle &Units" ), ACTIONS::toggleUnits ), M::Separator(),
              M::Submenu( 'P', _( "&Panels" ),
                          { M::CheckItem( 'P', _( "&Properties" ), ACTIONS::showProperties ),
                            M::CheckItem( 'G', _( "&Git Commit" ), ACTIONS::showGitCommitPane ),
                            M::CheckItem( 'S', _( "&Search" ), ACTIONS::showSearch ),
                            M::Item( 'F', _( "Selection &Filter" ), ACTIONS::showSelectionFilter ),
                            M::Item( 'T', _( "&Toggle All Panels" ), ACTIONS::toggleAllPanes ),
                            M::Item( 'O', _( "Panel F&ocus" ), ACTIONS::switchPanelFocus ),
                            M::CheckItem( 'H', _( "&Hierarchy" ), SCH_ACTIONS::showHierarchy ),
                            M::CheckItem( 'N', _( "&Net Navigator" ), SCH_ACTIONS::showNetNavigator )
                                    .When(
                                            []()
                                            {
                                                return ADVANCED_CFG::GetCfg().m_IncrementalConnectivity;
                                            } ),
                            M::CheckItem( 'B', _( "Design &Blocks" ), SCH_ACTIONS::showDesignBlockPanel ),
                            M::CheckItem( 'R', _( "&Remote Symbols" ), SCH_ACTIONS::showRemoteSymbolPanel ) } ),
              M::Submenu( 'N', _( "&Navigate" ),
                          { M::Item( 'B', _( "&Back" ), SCH_ACTIONS::navigateBack ),
                            M::Item( 'F', _( "&Forward" ), SCH_ACTIONS::navigateForward ),
                            M::Item( 'U', _( "&Up" ), SCH_ACTIONS::navigateUp ),
                            M::Item( 'P', _( "&Previous" ), SCH_ACTIONS::navigatePrevious ),
                            M::Item( 'N', _( "&Next" ), SCH_ACTIONS::navigateNext ) } ),
              M::Submenu( 'L', _( "Disp&lay" ),
                          { M::CheckItem( 'P', _( "Hidden &Pins" ), SCH_ACTIONS::toggleHiddenPins ),
                            M::CheckItem( 'F', _( "Hidden &Fields" ), SCH_ACTIONS::toggleHiddenFields ),
                            M::CheckItem( 'D', _( "&Directive Labels" ), SCH_ACTIONS::toggleDirectiveLabels ),
                            M::CheckItem( 'E', _( "ERC &Errors" ), SCH_ACTIONS::toggleERCErrors ),
                            M::CheckItem( 'W', _( "ERC &Warnings" ), SCH_ACTIONS::toggleERCWarnings ),
                            M::CheckItem( 'X', _( "ERC E&xclusions" ), SCH_ACTIONS::toggleERCExclusions ),
                            M::CheckItem( 'S', _( "&Simulation Exclusions" ), SCH_ACTIONS::markSimExclusions ),
                            M::CheckItem( 'V', _( "OP &Voltages" ), SCH_ACTIONS::toggleOPVoltages ),
                            M::CheckItem( 'C', _( "OP &Currents" ), SCH_ACTIONS::toggleOPCurrents ),
                            M::CheckItem( 'A', _( "Pin &Alternate Icons" ), SCH_ACTIONS::togglePinAltIcons ) } ) } );

    M project = M::Submenu( 'C', _( "Proje&ct" ),
                            { M::Item( 'C', _( "&Compile (Run ERC)..." ), SCH_ACTIONS::runERC ),
                              M::Item( 'O', _( "Project &Options..." ), SCH_ACTIONS::schematicSetup ), M::Separator(),
                              M::Item( 'N', _( "&Next Marker" ), ACTIONS::nextMarker ),
                              M::Item( 'P', _( "&Previous Marker" ), ACTIONS::prevMarker ),
                              M::Item( 'E', _( "&Exclude Marker" ), ACTIONS::excludeMarker ) } );

    M place = SchPlaceMenu();

    M design = M::Submenu( 'D', _( "&Design" ),
                           { M::Item( 'U', _( "&Update PCB Document" ), ACTIONS::updatePcbFromSchematic ),
                             M::Item( 'S', _( "Update &Schematic from PCB..." ), ACTIONS::updateSchematicFromPcb ),
                             M::Separator(), M::Item( 'B', _( "&Browse Library..." ), ACTIONS::showSymbolBrowser ),
                             M::Item( 'N', _( "&Netlist..." ), SCH_ACTIONS::exportNetlist ) } );

    M tools = M::Submenu(
            'T', _( "&Tools" ),
            { M::Submenu( 'A', _( "&Annotate" ),
                          { M::Item( 'A', _( "&Annotate Schematics..." ), SCH_ACTIONS::annotate ),
                            M::Item( 'U', _( "Annotate Schematics Q&uietly" ), SCH_ACTIONS::annotateQuietly ),
                            M::Item( 'R', _( "&Reset Schematic Designators" ), SCH_ACTIONS::resetAnnotation ),
                            M::Item( 'D', _( "Reset &Duplicate Schematic Designators" ),
                                     SCH_ACTIONS::resetDuplicateAnnotation ),
                            M::Item( 'I', _( "&Increment Annotations..." ), SCH_ACTIONS::incrementAnnotations ) } ),
              M::Item( 'G', _( "Footprint Mana&ger..." ), SCH_ACTIONS::assignFootprints ),
              M::Item( 'R', _( "Symbol Fields Table (Pa&rameter Manager)..." ), SCH_ACTIONS::editSymbolFields ),
              M::Item( 'L', _( "Update From &Libraries..." ), SCH_ACTIONS::updateSymbols ),
              M::Item( 'K', _( "Symbol Library Lin&ks..." ), SCH_ACTIONS::editSymbolLibraryLinks ),
              M::Item( 'Y', _( "Rescue S&ymbols..." ), SCH_ACTIONS::rescueSymbols ),
              M::Item( 'M', _( "Re&map Symbols..." ), SCH_ACTIONS::remapSymbols ),
              M::Item( 'N', _( "Create &Net Chain..." ), SCH_ACTIONS::createNetChain ),
              M::Submenu( 'V', _( "&Variants" ),
                          { M::Item( 'A', _( "&Add..." ), SCH_ACTIONS::addVariant ),
                            M::Item( 'R', _( "&Remove..." ), SCH_ACTIONS::removeVariant ),
                            M::Item( 'E', _( "&Edit Description..." ), SCH_ACTIONS::editVariantDescription ),
                            M::Item( 'N', _( "Re&name..." ), SCH_ACTIONS::renameVariant ),
                            M::Item( 'C', _( "&Copy..." ), SCH_ACTIONS::copyVariant ) } ),
              M::Separator(),
              M::Item( 'C', _( "&Cross Probe" ), SCH_ACTIONS::crossProbe ),
              M::Item( 'D', _( "Cross Select Mo&de" ), ACTIONS::crossSelectMode ),
              M::Item( 'S', _( "&Simulator..." ), SCH_ACTIONS::showSimulator ),
              M::Separator(),
              M::Item( 'E', _( "Symbol &Editor" ), ACTIONS::showSymbolEditor ),
              M::Item( 'T', _( "PCB Edi&tor" ), SCH_ACTIONS::showPcbNew ),
              M::Item( 'J', _( "Pro&ject Manager" ), ACTIONS::showProjectManager )
                      .When(
                              []()
                              {
                                  return !Kiface().IsSingle();
                              } ),
              M::Item( 'U', _( "Calc&ulator Tools" ), ACTIONS::showCalculatorTools ),
              M::Slot( 'X', _( "External Plugins" ), SCH_MENU_SLOT::PLUGINS ),
              M::Separator().When( M::IsNotMacOS ),
              M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ).KeyOnlyOnMacOS() } );

    M reports = M::Submenu( 'R', _( "&Reports" ),
                            { M::Item( 'I', _( "B&ill of Materials..." ), SCH_ACTIONS::generateBOM ),
                              M::Item( 'L', _( "&Legacy Bill of Materials..." ), SCH_ACTIONS::generateBOMLegacy ),
                              M::Separator(), M::Item( 'M', _( "&Measure Distance" ), ACTIONS::measureTool ),
                              M::Item( 'F', _( "Symbol Dif&f..." ), SCH_ACTIONS::diffSymbol ),
                              M::Item( 'Y', _( "Bus S&yntax Help" ), SCH_ACTIONS::showBusSyntaxHelp ) } );

    M options = M::Submenu( 'O', _( "&Options" ),
                            { M::Item( 'S', _( "Page &Settings..." ), ACTIONS::pageSettings ),
                              M::Item( 'P', _( "&Preferences..." ), ACTIONS::openPreferences ),
                              M::Item( 'G', _( "&Grids..." ), ACTIONS::gridProperties ),
                              M::Item( 'D', _( "&Document Options..." ), ACTIONS::pageSettings ).KeyOnly(),
                              M::Separator(), M::Item( 'T', _( "Configure Pa&ths..." ), ACTIONS::configurePaths ),
                              M::Item( 'L', _( "Symbol &Libraries..." ), ACTIONS::showSymbolLibTable ),
                              M::Item( 'B', _( "Design &Block Libraries..." ), ACTIONS::showDesignBlockLibTable ),
                              M::Slot( 'A', _( "Language" ), SCH_MENU_SLOT::LANGUAGES ) } );

    // The zoom popup of the key sequences (Z): the same entries as View, to be typed with the cursor where the zoom is
    M zoom = M::Submenu( 'Z', _( "&Zoom" ),
                         { M::Item( 'W', _( "&Window" ), ACTIONS::zoomTool ),
                           M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomIn ),
                           M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOut ),
                           M::Item( 'E', _( "Selected Objects (&E)" ), ACTIONS::zoomFitSelection ),
                           M::Item( 'L', _( "&Last" ), ACTIONS::zoomUndo ),
                           M::Item( 'A', _( "&All Objects" ), ACTIONS::zoomFitObjects ),
                           M::Item( 'S', _( "&Sheet" ), ACTIONS::zoomFitScreen ) } )
                     .KeyOnly();

    return M::Submenu( wxEmptyString, { file, edit, view, project, place, design, tools, reports, options, zoom } );
}


const std::vector<MENU_OMISSION>& SchMenuOmissions()
{
    static const std::vector<MENU_OMISSION> omissions = {
        { "T H", nullptr, "Up/Down Hierarchy: a new action, built with the sequence engine" },
    };

    return omissions;
}


void SCH_EDIT_FRAME::doReCreateMenuBar()
{
    SCH_SELECTION_TOOL* selTool = m_toolManager->GetTool<SCH_SELECTION_TOOL>();
    wxMenuBar*          previousMenuBar = GetMenuBar();

    SetMenuBar( createMenuBar( selTool ) );
    delete previousMenuBar;
}


WX_MENUBAR* SCH_EDIT_FRAME::createMenuBar( TOOL_INTERACTIVE* aTool )
{
    // Open Recent is made once and cloned into each new bar
    static ACTION_MENU* openRecentMenu = nullptr;

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == SCH_MENU_SLOT::OPEN_RECENT )
        {
            if( !Kiface().IsSingle() )
                return true;

            FILE_HISTORY& fileHistory = GetFileHistory();

            if( !openRecentMenu )
            {
                openRecentMenu = new ACTION_MENU( false, aTool );
                openRecentMenu->SetIcon( BITMAPS::recent );

                fileHistory.UseMenu( openRecentMenu );
                fileHistory.AddFilesToMenu( openRecentMenu );
            }

            openRecentMenu->SetTitle( aNode.m_label );
            fileHistory.UpdateClearText( openRecentMenu, _( "Clear Recent Files" ) );

            wxMenuItem*       item = aParent.Add( openRecentMenu->Clone() );
            ACTION_CONDITIONS cond;
            cond.Enable( FILE_HISTORY::FileHistoryNotEmpty( fileHistory ) );
            RegisterUIUpdateHandler( item->GetId(), cond );
        }
        else if( aSlot == SCH_MENU_SLOT::EXIT )
        {
            aParent.AddQuitOrClose( &Kiface(), _( "Schematic Editor" ) );
        }
        else if( aSlot == SCH_MENU_SLOT::DOCUMENT_TABS )
        {
            addDocumentTabMenuItems( aParent );
        }
        else
        {
            return FillCommonMenuSlot( *this, aTool, aSlot, aNode, aParent );
        }

        return true;
    };

    WX_MENUBAR* menuBar = BuildMenuBar( SchMenuBar(), aTool, fillSlot );

    // Entries that exist under a project manager only, or that depend on a setting read when the bar is shown
    if( wxMenuItem* item = menuBar->FindItem( ACTIONS::updatePcbFromSchematic.GetUIId() ) )
        item->Enable( !Kiface().IsSingle() );

    if( wxMenuItem* item = menuBar->FindItem( ACTIONS::updateSchematicFromPcb.GetUIId() ) )
        item->Enable( !Kiface().IsSingle() );

    if( wxMenuItem* item = menuBar->FindItem( SCH_ACTIONS::compareSchematicWithHistory.GetUIId() ) )
    {
        ACTION_CONDITIONS historyCond;
        historyCond.Enable(
                []( const SELECTION& )
                {
                    COMMON_SETTINGS* cs = Pgm().GetCommonSettings();
                    return cs && cs->AutosaveUsesLocalHistory();
                } );
        RegisterUIUpdateHandler( item->GetId(), historyCond );
    }

    if( wxMenuItem* item = menuBar->FindItem( SCH_ACTIONS::showRemoteSymbolPanel.GetUIId() );
        item && m_remoteSymbolPane && !m_remoteSymbolPane->HasDataSources() )
    {
        item->Enable( false );
        item->SetHelp( _( "Search signed-in remote symbol providers and download verified libraries." ) );
    }

    AddStandardHelpMenu( menuBar );

    return menuBar;
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SchSequenceRoots()
{
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = {
        { &ACTIONS::sequencePlace, 'P' },   { &ACTIONS::sequenceEdit, 'E' },     { &ACTIONS::sequenceMove, 'M' },
        { &ACTIONS::sequenceSelect, 'S' },  { &ACTIONS::sequenceDeselect, 'X' }, { &ACTIONS::sequenceAlign, 'A' },
        { &ACTIONS::sequenceJump, 'J' },    { &ACTIONS::sequenceView, 'V' },     { &ACTIONS::sequenceProject, 'C' },
        { &ACTIONS::sequenceDesign, 'D' },  { &ACTIONS::sequenceTools, 'T' },    { &ACTIONS::sequenceReports, 'R' },
        { &ACTIONS::sequenceOptions, 'O' }, { &ACTIONS::sequenceFile, 'F' },     { &SCH_ACTIONS::sequenceZoom, 'Z' }
    };

    return roots;
}


bool SCH_EDIT_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( SchMenuBar() );
    aSpec.m_roots = SchSequenceRoots();
    return true;
}
