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

#include "kicad_manager_menus.h"

#include <paths.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/actions.h>
#include <tools/kicad_manager_actions.h>

#include <wx/dir.h>


bool IsGitMenuEntryShown()
{
    return Pgm().GetCommonSettings() && Pgm().GetCommonSettings()->m_Git.enableGit;
}


bool IsDemoMenuEntryShown()
{
    return wxDir::Exists( PATHS::GetStockDemosPath() );
}


MENU_DEF KicadManagerMenuBar()
{
    using M = MENU_DEF;

    // Each entry keeps the label the project manager's menus had before they were a tree (its action's, or the one
    // given there), with a mnemonic marked in it

    M file = M::Submenu(
            'F', _( "&File" ),
            { M::Item( 'N', _( "&New Project..." ), KICAD_MANAGER_ACTIONS::newProject ),
              M::Item( 'L', _( "C&lone Project from Repository..." ), KICAD_MANAGER_ACTIONS::newFromRepository )
                      .When( IsGitMenuEntryShown ),
              M::Item( 'D', _( "Open &Demo Project..." ), KICAD_MANAGER_ACTIONS::openDemoProject )
                      .When( IsDemoMenuEntryShown ),
              M::Item( 'O', _( "&Open Project..." ), KICAD_MANAGER_ACTIONS::openProject ),
              M::Slot( 'R', _( "Open &Recent" ), KICAD_MANAGER_MENU_SLOT::OPEN_RECENT ),
              M::Separator(),
              M::Item( 'J', _( "New &Jobset File..." ), KICAD_MANAGER_ACTIONS::newJobsetFile ),
              M::Item( 'B', _( "Open Jo&bset File..." ), KICAD_MANAGER_ACTIONS::openJobsetFile ),
              M::Separator(),
              M::Item( 'C', _( "&Close Project" ), KICAD_MANAGER_ACTIONS::closeProject ),
              M::Separator(),
              M::Item( 'T', _( "Res&tore Project from Local History..." ), KICAD_MANAGER_ACTIONS::restoreLocalHistory ),
              M::Separator(),
              M::Item( 'A', _( "Save &As..." ), ACTIONS::saveAs ),
              M::Item( 'V', _( "Export for Older KiCad &Version..." ), ACTIONS::exportForOlderVersion ),
              M::Submenu( 'E', _( "&Export" ),
                          { M::Item( 'A', _( "&Altium Designer Project..." ), ACTIONS::exportToAltium ) } ),
              M::Separator(),
              M::Slot( 'I', _( "&Import Non-KiCad Project..." ), KICAD_MANAGER_MENU_SLOT::IMPORT_PROJECT ),
              M::Separator(),
              M::Item( 'H', _( "Arc&hive Project..." ), KICAD_MANAGER_ACTIONS::archiveProject ),
              M::Item( 'U', _( "&Unarchive Project..." ), KICAD_MANAGER_ACTIONS::unarchiveProject ),
              M::Separator(),
              M::Slot( 'Q', _( "Quit" ), KICAD_MANAGER_MENU_SLOT::QUIT ) } );

    // Cut, Copy and Paste are not used by the manager itself: they are there so that the keys work in the text
    // boxes of its file dialogs
    M edit = M::Submenu(
            'E', _( "&Edit" ),
            { M::Item( 'T', _( "Cu&t" ), ACTIONS::cut ), M::Item( 'C', _( "&Copy" ), ACTIONS::copy ),
              M::Item( 'P', _( "&Paste" ), ACTIONS::paste ),
              M::Slot( 'A', _( "Edit &Advanced Config..." ), KICAD_MANAGER_MENU_SLOT::EDIT_ADVANCED_CONFIG ) } );

#ifdef __APPLE__
    const wxUniChar projectDirectoryKey = 'F';
    const wxString  projectDirectoryLabel = _( "Reveal Project in &Finder" );
#else
    const wxUniChar projectDirectoryKey = 'B';
    const wxString  projectDirectoryLabel = _( "&Browse Project Files" );
#endif

    M view = M::Submenu(
            'V', _( "&View" ),
            { M::Submenu( 'P', _( "&Panels" ),
                          { M::CheckItem( 'L', _( "&Local History" ), KICAD_MANAGER_ACTIONS::showLocalHistory ),
                            M::CheckItem( 'V', _( "&Version Control" ), ACTIONS::showGitCommitPane ) } ),
              M::Separator(), M::Item( 'R', _( "&Refresh" ), ACTIONS::zoomRedraw ), M::Separator(),
              M::Item( 'T', _( "Open &Text Editor" ), KICAD_MANAGER_ACTIONS::openTextEditor ),
              M::Item( projectDirectoryKey, projectDirectoryLabel, KICAD_MANAGER_ACTIONS::openProjectDirectory ),
              // macOS puts its own items into this menu after ours, so the separator is needed there only
              M::Separator().When(
                      []()
                      {
                          return !M::IsNotMacOS();
                      } ) } );

    M tools = M::Submenu(
            'T', _( "&Tools" ),
            { M::Item( 'S', _( "&Schematic Editor" ), KICAD_MANAGER_ACTIONS::editSchematic ),
              M::Item( 'Y', _( "S&ymbol Editor" ), KICAD_MANAGER_ACTIONS::editSymbols ),
              M::Item( 'P', _( "&PCB Editor" ), KICAD_MANAGER_ACTIONS::editPCB ),
              M::Item( 'F', _( "&Footprint Editor" ), KICAD_MANAGER_ACTIONS::editFootprints ), M::Separator(),
              M::Item( 'G', _( "&Gerber Viewer" ), KICAD_MANAGER_ACTIONS::viewGerbers ),
              M::Item( 'C', _( "&Calculator Tools" ), KICAD_MANAGER_ACTIONS::showCalculator ),
              M::Item( 'D', _( "&Drawing Sheet Editor" ), KICAD_MANAGER_ACTIONS::editDrawingSheet ),
              M::Item( 'M', _( "Plugin and Content &Manager" ), KICAD_MANAGER_ACTIONS::showPluginManager ),
              M::Separator(),
              M::Slot( 'B', _( "Compare Project &Branches..." ), KICAD_MANAGER_MENU_SLOT::COMPARE_PROJECT_BRANCHES ),
              M::Slot( 'L', _( "Edit &Local File..." ), KICAD_MANAGER_MENU_SLOT::EDIT_LOCAL_FILE ) } );

    M preferences =
            M::Submenu( 'P', _( "&Preferences" ),
                        { M::Item( 'P', _( "Configure &Paths..." ), ACTIONS::configurePaths ),
                          M::Item( 'S', _( "Manage &Symbol Libraries..." ), ACTIONS::showSymbolLibTable ),
                          M::Item( 'F', _( "Manage &Footprint Libraries..." ), ACTIONS::showFootprintLibTable ),
                          M::Item( 'D', _( "Manage &Design Block Libraries..." ), ACTIONS::showDesignBlockLibTable ),
                          M::Item( 'R', _( "P&references..." ), ACTIONS::openPreferences ), M::Separator(),
                          M::Slot( 'L', _( "Language" ), KICAD_MANAGER_MENU_SLOT::LANGUAGES ) } );

    return M::Submenu( wxEmptyString, { file, edit, view, tools, preferences } );
}


const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& KicadManagerSequenceRoots()
{
    // P has no root: it is Place in the editors, and the manager has nothing to place (#902, as #901 and #904)
    static const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>> roots = { { &ACTIONS::sequenceFile, 'F' },
                                                                                 { &ACTIONS::sequenceEdit, 'E' },
                                                                                 { &ACTIONS::sequenceView, 'V' },
                                                                                 { &ACTIONS::sequenceTools, 'T' } };

    return roots;
}
