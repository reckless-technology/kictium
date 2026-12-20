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

#include <menu_def.h>

#include <tool/action_menu.h>
#include <tool/conditional_menu.h>
#include <tool/tool_action.h>
#include <widgets/wx_menubar.h>

#include <memory>
#include <vector>

#include <wx/debug.h>
#include <wx/string.h>


ACTION_MENU* BuildActionMenu( const MENU_DEF& aSubmenu, TOOL_INTERACTIVE* aTool, const MENU_SLOT_FILLER& aFillSlot )
{
    ACTION_MENU* menu = new ACTION_MENU( false, aTool );
    menu->SetTitle( aSubmenu.m_label );

    for( const MENU_DEF& entry : aSubmenu.m_children )
    {
        if( !entry.IsAvailable() || entry.m_isKeyOnly )
            continue;

        if( entry.IsSeparator() )
        {
            menu->AppendSeparator();
        }
        else if( entry.IsSlot() )
        {
            if( aFillSlot )
                aFillSlot( entry.m_slot, entry, *menu );
        }
        else if( entry.IsAction() )
        {
            wxMenuItem* item = menu->Add( *entry.m_action, entry.m_isCheck, entry.m_label, entry.m_keyAction );

            if( entry.m_caption || entry.m_isEnabled )
            {
                menu->SetDynamicItem( item->GetId(), entry.m_caption ? entry.m_caption : nullptr,
                                      entry.m_isEnabled ? entry.m_isEnabled : nullptr );
            }
        }
        else
        {
            menu->Add( BuildActionMenu( entry, aTool, aFillSlot ) );
        }
    }

    // The keys shown beside the items are put in now, while the menu is built: wxGTK sends wxEVT_MENU_OPEN when the
    // popup is already sized, so text added then widens the menu only from its second opening (#755)
    menu->UpdateAll();

    return menu;
}


CONDITIONAL_MENU* BuildConditionalMenu( const MENU_DEF& aSubmenu, TOOL_INTERACTIVE* aTool,
                                        const CONDITIONAL_SLOT_FILLER& aFillSlot )
{
    CONDITIONAL_MENU* menu = new CONDITIONAL_MENU( aTool );
    menu->SetTitle( aSubmenu.m_label );

    for( const MENU_DEF& entry : aSubmenu.m_children )
    {
        if( !entry.IsAvailable() || entry.m_isKeyOnly )
            continue;

        if( entry.IsSeparator() )
        {
            menu->AddSeparator( entry.m_show );
        }
        else if( entry.IsSlot() )
        {
            if( aFillSlot )
            {
                if( ACTION_MENU* filled = aFillSlot( entry ) )
                    menu->AddMenu( filled, entry.m_show );
            }
        }
        else if( entry.IsAction() )
        {
            if( entry.m_isCheck )
                menu->AddCheckItem( *entry.m_action, entry.m_show );
            else
                menu->AddItem( *entry.m_action, entry.m_show );
        }
        else
        {
            menu->AddMenu( BuildConditionalMenu( entry, aTool, aFillSlot ), entry.m_show );
        }
    }

    return menu;
}


ACTION_MENU* FindSlotSubMenu( const std::vector<std::shared_ptr<ACTION_MENU>>& aSubMenus, const MENU_DEF& aSlot )
{
    ACTION_MENU* found = nullptr;

    for( const std::shared_ptr<ACTION_MENU>& subMenu : aSubMenus )
    {
        subMenu->UpdateTitle();

        if( !found && !aSlot.m_slot.empty() && subMenu->GetSlotName() == aSlot.m_slot )
            found = subMenu.get();
    }

    // Every slot names a submenu the editor's tools add in Init, so a miss means a menu lost its slot name
    wxASSERT_MSG( found, wxString::Format( wxS( "No submenu fills the right-click menu slot '%s'" ),
                                           wxString::FromUTF8( aSlot.m_slot ) ) );
    return found;
}


WX_MENUBAR* BuildMenuBar( const MENU_DEF& aBar, TOOL_INTERACTIVE* aTool, const MENU_SLOT_FILLER& aFillSlot )
{
    WX_MENUBAR* menuBar = new WX_MENUBAR();

    for( const MENU_DEF& menu : aBar.m_children )
    {
        if( menu.IsAvailable() && !menu.m_isKeyOnly )
            menuBar->Append( BuildActionMenu( menu, aTool, aFillSlot ), menu.m_label );
    }

    return menuBar;
}
