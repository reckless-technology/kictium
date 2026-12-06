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

#ifndef TOOLBAR_CHECKS_H
#define TOOLBAR_CHECKS_H

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <bitmaps.h>
#include <tool/action_manager.h>
#include <tool/tool_action.h>
#include <tool/ui/toolbar_configuration.h>


/// Checks of a toolbar configuration, shared by the executables that link an editor's actions.
namespace TOOLBAR_CHECKS
{

inline const TOOL_ACTION* FindRegistered( const std::string& aName )
{
    for( const TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
    {
        if( action->GetName() == aName )
            return action;
    }

    return nullptr;
}


/**
 * The configuration as one list of tokens: an action is its registered name, a separator is "|", and a group is
 * "[name", its actions, then "]". Two toolbars are the same exactly when their token lists are.
 */
inline std::vector<std::string> Tokens( const TOOLBAR_CONFIGURATION& aConfig )
{
    std::vector<std::string> tokens;

    for( const TOOLBAR_ITEM& item : aConfig.GetToolbarItems() )
    {
        switch( item.m_Type )
        {
        case TOOLBAR_ITEM_TYPE::TOOL: tokens.push_back( item.m_ActionName ); break;
        case TOOLBAR_ITEM_TYPE::SEPARATOR: tokens.push_back( "|" ); break;
        case TOOLBAR_ITEM_TYPE::SPACER: tokens.push_back( "spacer" ); break;
        case TOOLBAR_ITEM_TYPE::CONTROL: tokens.push_back( "control:" + item.m_ControlName ); break;

        case TOOLBAR_ITEM_TYPE::TB_GROUP:
            tokens.push_back( "[" + item.m_GroupName.ToStdString() );

            for( const TOOLBAR_ITEM& member : item.m_GroupItems )
                tokens.push_back( member.m_ActionName );

            tokens.push_back( "]" );
            break;
        }
    }

    return tokens;
}


/// The buttons of the toolbar, in order: a group's name, or an action's registered name, with a separator as "|"
inline std::vector<std::string> Buttons( const TOOLBAR_CONFIGURATION& aConfig )
{
    std::vector<std::string> buttons;

    for( const TOOLBAR_ITEM& item : aConfig.GetToolbarItems() )
    {
        if( item.m_Type == TOOLBAR_ITEM_TYPE::TB_GROUP )
            buttons.push_back( item.m_GroupName.ToStdString() );
        else if( item.m_Type == TOOLBAR_ITEM_TYPE::SEPARATOR )
            buttons.push_back( "|" );
        else
            buttons.push_back( item.m_ActionName );
    }

    return buttons;
}


/// Every action name in the toolbar, at the top or in a group
inline std::vector<std::string> ActionNames( const TOOLBAR_CONFIGURATION& aConfig )
{
    std::vector<std::string> names;

    for( const TOOLBAR_ITEM& item : aConfig.GetToolbarItems() )
    {
        if( item.m_Type == TOOLBAR_ITEM_TYPE::TOOL )
            names.push_back( item.m_ActionName );

        for( const TOOLBAR_ITEM& member : item.m_GroupItems )
            names.push_back( member.m_ActionName );
    }

    return names;
}


/// Every action of \a aProfile is registered and has an icon, and none is there twice
inline void CheckToolbarActions( const TOOLBAR_CONFIGURATION& aProfile )
{
    std::vector<std::string> profileNames = ActionNames( aProfile );
    std::set<std::string>    profileSet( profileNames.begin(), profileNames.end() );

    BOOST_CHECK_MESSAGE( profileSet.size() == profileNames.size(), "an action is in the toolbar twice" );

    for( const std::string& name : profileNames )
    {
        const TOOL_ACTION* action = FindRegistered( name );

        BOOST_REQUIRE_MESSAGE( action, "the toolbar names an action nothing registers: " << name );
        BOOST_CHECK_MESSAGE( action->GetIcon() != BITMAPS::INVALID_BITMAP,
                             name << " has no icon, and a toolbar button needs one" );
    }
}

/// No group has fewer than two actions: a group of one shows the drop-down corner with nothing to drop down
inline void CheckNoSmallGroups( const TOOLBAR_CONFIGURATION& aConfig )
{
    for( const TOOLBAR_ITEM& item : aConfig.GetToolbarItems() )
    {
        if( item.m_Type == TOOLBAR_ITEM_TYPE::TB_GROUP )
            BOOST_CHECK_MESSAGE( item.m_GroupItems.size() >= 2, "the group " << item.m_GroupName.ToStdString()
                                                                             << " has " << item.m_GroupItems.size()
                                                                             << " action(s)" );
    }
}

} // namespace TOOLBAR_CHECKS

#endif // TOOLBAR_CHECKS_H
