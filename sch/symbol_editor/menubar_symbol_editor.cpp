/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2007 Jean-Pierre Charras, jaen-pierre.charras@gipsa-lab.inpg.com
 * Copyright (C) 2009 Wayne Stambaugh <stambaughw@gmail.com>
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

#include <bitmaps.h>
#include <interaction/symbol_menus.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/sch_selection_tool.h>
#include "symbol_edit_frame.h"
#include <widgets/wx_menubar.h>


void SYMBOL_EDIT_FRAME::doReCreateMenuBar()
{
    SCH_SELECTION_TOOL* selTool = m_toolManager->GetTool<SCH_SELECTION_TOOL>();

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == SYMBOL_MENU_SLOT::CLOSE )
        {
            aParent.AddClose( _( "Symbol Editor" ) );
        }
        else if( aSlot == SYMBOL_MENU_SLOT::PLUGINS )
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
        else if( aSlot == SYMBOL_MENU_SLOT::LANGUAGES )
        {
            AddMenuLanguageList( &aParent, selTool );
        }
    };

    // wxWidgets handles the Mac Application menu behind the scenes, but that means we always have to start from
    // scratch with a new wxMenuBar.
    wxMenuBar*  oldMenuBar = GetMenuBar();
    WX_MENUBAR* menuBar = BuildMenuBar( SymbolMenuBar(), selTool, fillSlot );

    AddStandardHelpMenu( menuBar );

    SetMenuBar( menuBar );
    delete oldMenuBar;
}
