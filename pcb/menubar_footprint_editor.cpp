/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2015 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2015 SoftPLC Corporation, Dick Hollenbeck <dick@softplc.com>
 * Copyright (C) 2015 Wayne Stambaugh <stambaughw@gmail.com>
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

#include "footprint_edit_frame.h"
#include "pcbnew_id.h"

#include <bitmaps.h>
#include <interaction/footprint_menus.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/actions.h>
#include <tool/action_menu.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_selection_tool.h>
#include <widgets/wx_menubar.h>


void FOOTPRINT_EDIT_FRAME::doReCreateMenuBar()
{
    PCB_SELECTION_TOOL* selTool = m_toolManager->GetTool<PCB_SELECTION_TOOL>();

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == FOOTPRINT_MENU_SLOT::EXPORT_PNG )
        {
            aParent.Add( aNode.m_label, _( "Create a PNG file from the current view" ), ID_FPEDIT_SAVE_PNG,
                         BITMAPS::export_png );
        }
        else if( aSlot == FOOTPRINT_MENU_SLOT::LAYER_PRESET_SWITCHER )
        {
            addLayerPresetSwitcherMenuItem( aParent );
        }
        else if( aSlot == FOOTPRINT_MENU_SLOT::CLOSE )
        {
            aParent.AddClose( _( "Footprint Editor" ) );
        }
        else if( aSlot == FOOTPRINT_MENU_SLOT::PLUGINS )
        {
            ACTION_MENU* plugins = new ACTION_MENU( false, selTool );
            plugins->SetTitle( aNode.m_label );
            plugins->SetIcon( BITMAPS::puzzle_piece );

            if( Pgm().GetCommonSettings()->m_Api.enable_server && AddApiPluginMenuItems( plugins ) > 0 )
                plugins->AppendSeparator();

            plugins->Add( ACTIONS::pluginsReload );
            plugins->Add( ACTIONS::pluginsShowFolder );
            aParent.Add( plugins );
        }
        else if( aSlot == FOOTPRINT_MENU_SLOT::LANGUAGES )
        {
            AddMenuLanguageList( &aParent, selTool );
        }
        else if( aSlot == FOOTPRINT_MENU_SLOT::DOCUMENT_TABS )
        {
            addDocumentTabMenuItems( aParent );
        }
    };

    // wxWidgets handles the Mac Application menu behind the scenes, but that means we always have to start from
    // scratch with a new wxMenuBar.
    wxMenuBar*  oldMenuBar = GetMenuBar();
    WX_MENUBAR* menuBar = BuildMenuBar( FootprintMenuBar(), selTool, fillSlot );

    AddStandardHelpMenu( menuBar );

    SetMenuBar( menuBar );
    delete oldMenuBar;
}
