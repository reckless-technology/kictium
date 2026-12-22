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

#include <bitmaps.h>
#include <eda_draw_frame.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/actions.h>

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
    // Held until it is returned, so that a failed assertion, which a test turns into an exception, frees it
    std::unique_ptr<ACTION_MENU> menu = std::make_unique<ACTION_MENU>( false, aTool );

    // Every label is shown with its entry's key marked: the key is the entry's, whatever the translation marks (#937)
    menu->SetTitle( aSubmenu.MarkedLabel( aSubmenu.m_label ) );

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
            const size_t                countBefore = menu->GetMenuItemCount();
            [[maybe_unused]] const bool isFilled = aFillSlot && aFillSlot( entry.m_slot, entry, *menu );
            std::vector<wxMenuItem*>    items;

            for( size_t i = countBefore; i < menu->GetMenuItemCount(); ++i )
            {
                if( wxMenuItem* item = menu->FindItemByPosition( i ); !item->IsSeparator() )
                    items.push_back( item );
            }

            // The slot's key selects its one item, whatever label the frame gave it (Close where the tree says Quit)
            if( items.size() == 1 && entry.Key() )
                items[0]->SetItemLabel( entry.MarkedLabel( items[0]->GetItemLabel() ) );

            menu->SetSlotItems( entry.m_slot, items );

            // A slot no filler knows would leave its place empty with no other sign: a new slot name, or a typo
            wxASSERT_MSG( isFilled, wxString::Format( wxS( "No filler fills the menu slot '%s'" ),
                                                      wxString::FromUTF8( entry.m_slot ) ) );
        }
        else if( entry.IsAction() )
        {
            wxMenuItem* item = menu->Add( *entry.m_action, entry.m_isCheck, entry.MarkedLabel( entry.m_label ),
                                          entry.m_keyAction );

            if( entry.m_caption || entry.m_isEnabled )
            {
                std::function<wxString( TOOL_MANAGER* )> caption;

                if( entry.m_caption )
                {
                    caption = [shown = entry.m_caption, key = entry.Key()]( TOOL_MANAGER* aToolManager )
                    {
                        return MENU_DEF::MarkLabel( shown( aToolManager ), key );
                    };
                }

                menu->SetDynamicItem( item->GetId(), caption, entry.m_isEnabled ? entry.m_isEnabled : nullptr );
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

    return menu.release();
}


bool FillCommonMenuSlot( EDA_BASE_FRAME& aFrame, TOOL_INTERACTIVE* aTool, const std::string& aSlot,
                         const MENU_DEF& aNode [[maybe_unused]], ACTION_MENU& aParent )
{
    if( aSlot == COMMON_MENU_SLOT::LANGUAGES )
    {
        aFrame.AddMenuLanguageList( &aParent, aTool );
        return true;
    }

    return false;
}


bool FillCommonMenuSlot( EDA_DRAW_FRAME& aFrame, TOOL_INTERACTIVE* aTool, const std::string& aSlot,
                         const MENU_DEF& aNode, ACTION_MENU& aParent )
{
    if( aSlot == COMMON_MENU_SLOT::PLUGINS )
    {
        ACTION_MENU* plugins = new ACTION_MENU( false, aTool );
        plugins->SetTitle( aNode.m_label );
        plugins->SetIcon( BITMAPS::puzzle_piece );

        if( Pgm().GetCommonSettings()->m_Api.enable_server && aFrame.AddApiPluginMenuItems( plugins ) > 0 )
            plugins->AppendSeparator();

        plugins->Add( ACTIONS::pluginsReload );
        plugins->Add( ACTIONS::pluginsShowFolder );
        aParent.Add( plugins );
        return true;
    }

    return FillCommonMenuSlot( static_cast<EDA_BASE_FRAME&>( aFrame ), aTool, aSlot, aNode, aParent );
}


CONDITIONAL_MENU* BuildConditionalMenu( const MENU_DEF& aSubmenu, TOOL_INTERACTIVE* aTool,
                                        const CONDITIONAL_SLOT_FILLER& aFillSlot )
{
    CONDITIONAL_MENU* menu = new CONDITIONAL_MENU( aTool );
    menu->SetTitle( aSubmenu.m_label );

    // An entry that does not apply to the selection is disabled in place, never hidden, so every entry keeps its
    // position (#932). A slot's submenu is the tool's own, whose update() reads the selection, so a slot that does not
    // apply is a disabled item with its title and its submenu is not added
    const int              anyOrder = CONDITIONAL_MENU::ANY_ORDER;
    const CONDITION_EFFECT disable = CONDITION_EFFECT::DISABLE;

    for( const MENU_DEF& entry : aSubmenu.m_children )
    {
        if( !entry.IsAvailable() || entry.m_isKeyOnly )
            continue;

        if( entry.IsSeparator() )
        {
            menu->AddSeparator( entry.m_appliesTo );
        }
        else if( entry.IsSlot() )
        {
            if( aFillSlot )
            {
                if( ACTION_MENU* filled = aFillSlot( entry ) )
                {
                    menu->AddMenu( filled, entry.m_appliesTo, anyOrder, CONDITION_EFFECT::DISABLE_AS_PLACEHOLDER );
                }
            }
        }
        else if( entry.IsAction() )
        {
            if( entry.m_isCheck )
                menu->AddCheckItem( *entry.m_action, entry.m_appliesTo, anyOrder, disable );
            else
                menu->AddItem( *entry.m_action, entry.m_appliesTo, anyOrder, disable );
        }
        else
        {
            menu->AddMenu( BuildConditionalMenu( entry, aTool, aFillSlot ), entry.m_appliesTo, anyOrder, disable );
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


/// The items of the slot \a aSlot in \a aMenu or a submenu of it; empty when it has none
static std::vector<wxMenuItem*> findSlotItems( const wxMenu& aMenu, const std::string& aSlot )
{
    if( const ACTION_MENU* menu = dynamic_cast<const ACTION_MENU*>( &aMenu ) )
    {
        if( std::vector<wxMenuItem*> items = menu->GetSlotItems( aSlot ); !items.empty() )
            return items;
    }

    for( const wxMenuItem* item : aMenu.GetMenuItems() )
    {
        if( const wxMenu* submenu = item->GetSubMenu() )
        {
            if( std::vector<wxMenuItem*> items = findSlotItems( *submenu, aSlot ); !items.empty() )
                return items;
        }
    }

    return {};
}


std::vector<wxMenuItem*> FindSlotItems( const wxMenuBar& aMenuBar, const std::string& aSlot )
{
    for( size_t i = 0; i < aMenuBar.GetMenuCount(); ++i )
    {
        if( std::vector<wxMenuItem*> items = findSlotItems( *aMenuBar.GetMenu( i ), aSlot ); !items.empty() )
            return items;
    }

    return {};
}


WX_MENUBAR* BuildMenuBar( const MENU_DEF& aBar, TOOL_INTERACTIVE* aTool, const MENU_SLOT_FILLER& aFillSlot )
{
    WX_MENUBAR* menuBar = new WX_MENUBAR();

    for( const MENU_DEF& menu : aBar.m_children )
    {
        if( menu.IsAvailable() && !menu.m_isKeyOnly )
            menuBar->Append( BuildActionMenu( menu, aTool, aFillSlot ), menu.MarkedLabel( menu.m_label ) );
    }

    return menuBar;
}
