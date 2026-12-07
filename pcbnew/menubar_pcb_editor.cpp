/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2017 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2012 SoftPLC Corporation, Dick Hollenbeck <dick@softplc.com>
 * Copyright (C) 2012 Wayne Stambaugh <stambaughw@gmail.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#include <advanced_config.h>
#include <bitmaps.h>
#include <file_history.h>
#include <interaction/pcb_menus.h>
#include <kiface_base.h>
#include <pcb_edit_frame.h>
#include <pcbnew_id.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_selection_tool.h>
#include <widgets/wx_menubar.h>


void PCB_EDIT_FRAME::doReCreateMenuBar()
{
    PCB_SELECTION_TOOL* selectionTool = m_toolManager->GetTool<PCB_SELECTION_TOOL>();

    // Open Recent is made once and cloned into each new bar
    static ACTION_MENU* openRecentMenu = nullptr;

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == PCB_MENU_SLOT::OPEN_RECENT )
        {
            if( !Kiface().IsSingle() )
                return;

            FILE_HISTORY& fileHistory = GetFileHistory();

            if( !openRecentMenu )
            {
                openRecentMenu = new ACTION_MENU( false, selectionTool );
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
        else if( aSlot == PCB_MENU_SLOT::EXPORT_NETLIST )
        {
            if( ADVANCED_CFG::GetCfg().m_ShowPcbnewExportNetlist && m_exportNetlistAction )
                aParent.Add( *m_exportNetlistAction, false, aNode.m_label );
        }
        else if( aSlot == PCB_MENU_SLOT::LAYER_PRESET_SWITCHER )
        {
            addLayerPresetSwitcherMenuItem( aParent );
        }
        else if( aSlot == PCB_MENU_SLOT::EXIT )
        {
            aParent.AddQuitOrClose( &Kiface(), _( "PCB Editor" ) );
        }
        else if( aSlot == PCB_MENU_SLOT::PLUGINS )
        {
            ACTION_MENU* plugins = new ACTION_MENU( false, selectionTool );
            plugins->SetTitle( aNode.m_label );
            plugins->SetIcon( BITMAPS::puzzle_piece );

            if( Pgm().GetCommonSettings()->m_Api.enable_server && AddApiPluginMenuItems( plugins ) > 0 )
                plugins->AppendSeparator();

            plugins->Add( ACTIONS::pluginsReload );
            plugins->Add( ACTIONS::pluginsShowFolder );
            aParent.Add( plugins );
        }
        else if( aSlot == PCB_MENU_SLOT::LANGUAGES )
        {
            AddMenuLanguageList( &aParent, selectionTool );
        }
        else if( aSlot == PCB_MENU_SLOT::DOCUMENT_TABS )
        {
            addDocumentTabMenuItems( aParent );
        }
    };

    WX_MENUBAR* menuBar = BuildMenuBar( PcbMenuBar(), selectionTool, fillSlot );

    // Entries that exist under a project manager only, or that depend on a setting read when the bar is shown
    if( wxMenuItem* item = menuBar->FindItem( ACTIONS::updatePcbFromSchematic.GetUIId() ) )
        item->Enable( !Kiface().IsSingle() );

    if( wxMenuItem* item = menuBar->FindItem( ACTIONS::updateSchematicFromPcb.GetUIId() ) )
        item->Enable( !Kiface().IsSingle() );

    if( wxMenuItem* item = menuBar->FindItem( PCB_ACTIONS::compareBoardWithHistory.GetUIId() ) )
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

    AddStandardHelpMenu( menuBar );

    // wxWidgets handles the Mac Application menu behind the scenes, so a new wxMenuBar replaces the old one
    wxMenuBar* previousMenuBar = GetMenuBar();

    SetMenuBar( menuBar );
    delete previousMenuBar;
}
