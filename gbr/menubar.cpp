/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2017 Jean-Pierre Charras, jp.charras at wanadoo.fr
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

#include "gerbview_frame.h"

#include <bitmaps.h>
#include "gerbview_id.h"
#include "gerbview_menus.h"
#include <file_history.h>
#include <kiface_base.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/gerbview_actions.h>
#include <tools/gerbview_selection_tool.h>
#include <widgets/wx_menubar.h>


void GERBVIEW_FRAME::doReCreateMenuBar()
{
    GERBVIEW_SELECTION_TOOL* selTool = m_toolManager->GetTool<GERBVIEW_SELECTION_TOOL>();

    // Each Open Recent menu is made once and cloned into each new bar
    static ACTION_MENU* openRecentGbrMenu = nullptr;
    static ACTION_MENU* openRecentDrlMenu = nullptr;
    static ACTION_MENU* openRecentJobMenu = nullptr;
    static ACTION_MENU* openRecentZipMenu = nullptr;

    // Create the menu of a file history if it does not exist: adding a file to or from the history refreshes the menu
    auto fillRecent = [&]( ACTION_MENU*& aRecentMenu, FILE_HISTORY& aHistory, const wxString& aClearText,
                           const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( !aRecentMenu )
        {
            aRecentMenu = new ACTION_MENU( false, selTool );
            aRecentMenu->SetIcon( BITMAPS::recent );

            aHistory.SetClearText( aClearText );
            aHistory.UseMenu( aRecentMenu );
            aHistory.AddFilesToMenu();
        }

        // Ensure the title is up to date after changing language
        aRecentMenu->SetTitle( aNode.m_label );
        aHistory.UpdateClearText( aRecentMenu, aClearText );

        wxMenuItem*       item = aParent.Add( aRecentMenu->Clone() );
        ACTION_CONDITIONS cond;
        cond.Enable( FILE_HISTORY::FileHistoryNotEmpty( aHistory ) );
        RegisterUIUpdateHandler( item->GetId(), cond );
    };

    MENU_SLOT_FILLER fillSlot = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        if( aSlot == GERBVIEW_MENU_SLOT::OPEN_RECENT_GERBER )
            fillRecent( openRecentGbrMenu, GetFileHistory(), _( "Clear Recent Gerber Files" ), aNode, aParent );
        else if( aSlot == GERBVIEW_MENU_SLOT::OPEN_RECENT_DRILL )
            fillRecent( openRecentDrlMenu, m_drillFileHistory, _( "Clear Recent Drill Files" ), aNode, aParent );
        else if( aSlot == GERBVIEW_MENU_SLOT::OPEN_RECENT_JOB )
            fillRecent( openRecentJobMenu, m_jobFileHistory, _( "Clear Recent Job Files" ), aNode, aParent );
        else if( aSlot == GERBVIEW_MENU_SLOT::OPEN_RECENT_ZIP )
            fillRecent( openRecentZipMenu, m_zipFileHistory, _( "Clear Recent Zip Files" ), aNode, aParent );
        else if( aSlot == GERBVIEW_MENU_SLOT::EXIT )
            aParent.AddQuitOrClose( &Kiface(), _( "Gerber Viewer" ) );
        else
            return FillCommonMenuSlot( *this, selTool, aSlot, aNode, aParent );

        return true;
    };

    WX_MENUBAR* menuBar = BuildMenuBar( GerbviewMenuBar(), selTool, fillSlot );

    AddStandardHelpMenu( menuBar );

    // wxWidgets handles the Mac Application menu behind the scenes, but that means
    // we always have to start from scratch with a new wxMenuBar.
    wxMenuBar* oldMenuBar = GetMenuBar();

    // Associate the menu bar with the frame, if no previous menubar
    SetMenuBar( menuBar );
    delete oldMenuBar;
}
