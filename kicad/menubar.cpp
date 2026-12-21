/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2017 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2009 Wayne Stambaugh <stambaughw@verizon.net>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * Copyright (C) 2019 CERN
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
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

#include <settings/common_settings.h>
#include <advanced_config.h>
#include <build_version.h>
#include <bitmaps.h>
#include <file_history.h>
#include <kiplatform/policy.h>
#include <kiway.h>
#include <local_history.h>
#include <policy_keys.h>
#include <tool/action_manager.h>
#include <tool/action_toolbar.h>
#include <tool/tool_manager.h>
#include <tool/selection.h>
#include <tools/kicad_manager_control.h>
#include <tools/kicad_manager_actions.h>
#include "kicad_manager_frame.h"
#include "kicad_manager_menus.h"
#include "pgm_kicad.h"
#include "kicad_id.h"
#include <key_sequence.h>
#include <widgets/wx_menubar.h>
#include <wx/utils.h>

#include <memory>


void KICAD_MANAGER_FRAME::doReCreateMenuBar()
{
    KICAD_MANAGER_CONTROL* controlTool = m_toolManager->GetTool<KICAD_MANAGER_CONTROL>();
    FILE_HISTORY&          fileHistory = GetFileHistory();

    fileHistory.SetClearText( _( "Clear Recent Projects" ) );

    // Made once and cloned into each new bar: adding a file to or from the history refreshes the menu
    static ACTION_MENU* openRecentMenu = nullptr;

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == KICAD_MANAGER_MENU_SLOT::OPEN_RECENT )
        {
            if( !openRecentMenu )
            {
                openRecentMenu = new ACTION_MENU( false, controlTool );
                openRecentMenu->SetIcon( BITMAPS::recent );

                fileHistory.UseMenu( openRecentMenu );
                fileHistory.AddFilesToMenu();
            }

            // Ensure the title is up to date after changing language
            openRecentMenu->SetTitle( aNode.m_label );

            wxMenuItem*       item = aParent.Add( openRecentMenu->Clone() );
            ACTION_CONDITIONS cond;
            cond.Enable( FILE_HISTORY::FileHistoryNotEmpty( fileHistory ) );
            RegisterUIUpdateHandler( item->GetId(), cond );
        }
        else if( aSlot == KICAD_MANAGER_MENU_SLOT::IMPORT_PROJECT )
        {
            aParent.Add( buildImportMenu( controlTool, aNode.m_label ) );
        }
        else if( aSlot == KICAD_MANAGER_MENU_SLOT::QUIT )
        {
            aParent.AddQuitOrClose( nullptr, GetProductName(), true );
        }
        else if( aSlot == KICAD_MANAGER_MENU_SLOT::EDIT_ADVANCED_CONFIG )
        {
            wxString editCfgEnv;

            if( wxGetEnv( wxS( "KICAD_EDIT_ADVANCED_CFG" ), &editCfgEnv ); editCfgEnv == wxS( "1" ) )
                aParent.Add( aNode.m_label, _( "Edit advanced settings" ), ID_EDIT_ADVANCED_CFG, BITMAPS::editor );
        }
        else if( aSlot == KICAD_MANAGER_MENU_SLOT::COMPARE_PROJECT_BRANCHES )
        {
            aParent.Add( aNode.m_label, _( "Review the file changes between two git refs in the current project" ),
                         ID_COMPARE_PROJECT_BRANCHES, BITMAPS::change_entry_orient );
        }
        else if( aSlot == KICAD_MANAGER_MENU_SLOT::EDIT_LOCAL_FILE )
        {
            aParent.Add( aNode.m_label, _( "Edit local file in text editor" ), ID_EDIT_LOCAL_FILE_IN_TEXT_EDITOR,
                         BITMAPS::editor );
        }
        else
        {
            // A frame without a canvas: the shared slots it has are the ones of any frame (#901)
            return FillCommonMenuSlot( *this, controlTool, aSlot, aNode, aParent );
        }

        return true;
    };

    WX_MENUBAR* menuBar = BuildMenuBar( KicadManagerMenuBar(), controlTool, fillSlot );

    // The item's ID is its action's UI ID, as it was when the menu was built by hand
    ACTION_CONDITIONS historyCond;
    historyCond.Enable(
            [&]( const SELECTION& )
            {
                return Pgm().GetCommonSettings()->AutosaveUsesLocalHistory()
                       && Kiway().LocalHistory().HistoryExists( Prj().GetProjectPath() );
            } );
    RegisterUIUpdateHandler( KICAD_MANAGER_ACTIONS::restoreLocalHistory.GetUIId(), historyCond );

    if( KIPLATFORM::POLICY::GetPolicyBool( POLICY_KEY_PCM ) == KIPLATFORM::POLICY::PBOOL::DISABLED )
    {
        if( wxMenuItem* pcmMenuItem = menuBar->FindItem( KICAD_MANAGER_ACTIONS::showPluginManager.GetUIId() ) )
            pcmMenuItem->Enable( false );
    }

    AddStandardHelpMenu( menuBar );

    // wxWidgets handles the Mac Application menu behind the scenes, but that means we always have to start from
    // scratch with a new wxMenuBar.
    wxMenuBar* oldMenuBar = GetMenuBar();

    SetMenuBar( menuBar );
    delete oldMenuBar;
}


ACTION_MENU* KICAD_MANAGER_FRAME::buildImportMenu( TOOL_INTERACTIVE* aTool, const wxString& aTitle )
{
    ACTION_MENU* importMenu = new ACTION_MENU( false, aTool );
    importMenu->SetTitle( aTitle );
    importMenu->SetIcon( BITMAPS::import_project );

    importMenu->Add( _( "Altium Project..." ), _( "Import Altium Schematic and PCB (*.PrjPcb)" ),
                     ID_IMPORT_ALTIUM_PROJECT, BITMAPS::import_project );
    importMenu->Add( _( "CADSTAR Project..." ), _( "Import CADSTAR Archive Schematic and PCB (*.csa, *.cpa)" ),
                     ID_IMPORT_CADSTAR_ARCHIVE_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "EAGLE Project..." ), _( "Import EAGLE CAD XML schematic and board" ), ID_IMPORT_EAGLE_PROJECT,
                     BITMAPS::import_project );

    importMenu->Add( _( "EasyEDA (JLCEDA) Std Backup..." ), _( "Import EasyEDA (JLCEDA) Standard schematic and board" ),
                     ID_IMPORT_EASYEDA_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "EasyEDA (JLCEDA) Pro Project..." ),
                     _( "Import EasyEDA (JLCEDA) Professional schematic and board" ), ID_IMPORT_EASYEDAPRO_PROJECT,
                     BITMAPS::import_project );

    importMenu->Add( _( "PADS Project..." ), _( "Import PADS Logic schematic and PADS ASCII PCB (*.asc, *.txt)" ),
                     ID_IMPORT_PADS_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "P-CAD Project..." ), _( "Import P-CAD ASCII schematic and board" ), ID_IMPORT_PCAD_PROJECT,
                     BITMAPS::import_project );

    importMenu->Add( _( "gEDA / Lepton EDA Project..." ), _( "Import gEDA or Lepton EDA schematic and PCB layout" ),
                     ID_IMPORT_GEDA_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "DipTrace Project..." ), _( "Import DipTrace schematic and PCB (*.dch, *.dip)" ),
                     ID_IMPORT_DIPTRACE_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "Easy-PC / DesignSpark PCB Project..." ),
                     _( "Import Easy-PC or DesignSpark PCB project, schematic and PCB (*.prj, *.sch, *.pcb)" ),
                     ID_IMPORT_EASYPC_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "TARGET 3001! Project..." ), _( "Import TARGET 3001! project schematic and PCB (*.T3001)" ),
                     ID_IMPORT_TARGET3001_PROJECT, BITMAPS::import_project );

    importMenu->Add( _( "OrCAD Project..." ), _( "Import OrCAD schematic (*.dsn) and optional Allegro board (*.brd)" ),
                     ID_IMPORT_ORCAD_PROJECT, BITMAPS::import_project );

    return importMenu;
}


bool KICAD_MANAGER_FRAME::GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const
{
    aSpec.m_tree = std::make_shared<const MENU_DEF>( KicadManagerMenuBar() );
    aSpec.m_roots = KicadManagerSequenceRoots();
    return true;
}
