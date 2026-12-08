/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013-2023 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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

#include <eda_draw_frame.h>
#include <tool/action_manager.h>
#include <tool/renamed_action_names.h>
#include <tool/tool_action.h>
#include <tool/tool_manager.h>
#include <trace_helpers.h>
#include <wx/log.h>

#include <hotkeys_basic.h>
#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>


ACTION_MANAGER::ACTION_MANAGER( TOOL_MANAGER* aToolManager ) :
    m_toolMgr( aToolManager )
{
    // Register known actions
    std::list<TOOL_ACTION*>& actionList = GetActionList();

    for( TOOL_ACTION* action : actionList )
    {
        if( action->m_id == -1 )
            action->m_id = MakeActionId( action->m_name );

        int         groupID   = 0;
        std::string groupName = "none";

        std::optional<TOOL_ACTION_GROUP> group = action->GetActionGroup();

        if( group.has_value() )
        {
            groupID   = group.value().GetGroupID();
            groupName = group.value().GetName();
        }

        wxLogTrace( kicadTraceToolStack, "ACTION_MANAGER::ACTION_MANAGER: Registering action %s with ID %d, UI ID %d, "
                                         "group %s(%d), toolbar state %s",
                    action->m_name, action->m_id, action->GetUIId(), groupName, groupID,
                    action->m_toolbarState.to_string() );

        RegisterAction( action );
    }
}


ACTION_MANAGER::~ACTION_MANAGER()
{
}


void ACTION_MANAGER::RegisterAction( TOOL_ACTION* aAction )
{
    // TOOL_ACTIONs are supposed to be named [appName.]toolName.actionName (with dots between)
    // action name without specifying at least toolName is not valid
    wxASSERT( aAction->GetName().find( '.', 0 ) != std::string::npos );

    // TOOL_ACTIONs must have unique names & ids
    wxASSERT_MSG( m_actionNameIndex.find( aAction->m_name ) == m_actionNameIndex.end(),
                  wxString::Format( "Action '%s' already registered", aAction->m_name ) );

    m_actionNameIndex[aAction->m_name] = aAction;

    if( aAction->HasCustomUIId() )
        m_customUIIdIndex[aAction->GetUIId()] = aAction;
}


void ACTION_MANAGER::SetConditions( const TOOL_ACTION& aAction, const ACTION_CONDITIONS& aConditions )
{
    // Remove any existing handlers with the old conditions to ensure the UI layer doesn't have
    // stale data.
    if( m_toolMgr )
        m_toolMgr->GetToolHolder()->UnregisterUIUpdateHandler( aAction );

    m_uiConditions[aAction.GetId()] = aConditions;

    wxLogTrace( kicadTraceToolStack, wxS( "ACTION_MANAGER::SetConditions: Registering conditions for ID %d - %s" ),
                aAction.GetId(), aAction.GetName() );

    // Register a new handler with the new conditions
    if( m_toolMgr )
        m_toolMgr->GetToolHolder()->RegisterUIUpdateHandler( aAction, aConditions );
}


const ACTION_CONDITIONS* ACTION_MANAGER::GetCondition( const TOOL_ACTION& aAction ) const
{
    const auto it = m_uiConditions.find( aAction.GetId() );

    // If the action doesn't have something registered, then return null
    if( it == m_uiConditions.end() )
        return nullptr;
    else
        return &it->second;
}


int ACTION_MANAGER::MakeActionId( const std::string& aActionName [[maybe_unused]] )
{
    static int currentActionId = 1;

    return currentActionId++;
}


TOOL_ACTION* ACTION_MANAGER::FindAction( const std::string& aActionName ) const
{
    std::map<std::string, TOOL_ACTION*>::const_iterator it = m_actionNameIndex.find( aActionName );

    if( it != m_actionNameIndex.end() )
        return it->second;

    // A caller that still has an action under an editor's earlier name (a script, a saved setting) finds it
    const std::string currentName = MigrateActionName( aActionName );

    if( currentName != aActionName )
    {
        it = m_actionNameIndex.find( currentName );

        if( it != m_actionNameIndex.end() )
            return it->second;
    }

    return nullptr;
}


int ACTION_MANAGER::DigitOfShiftedSymbol( int aKey )
{
    // The symbols a US keyboard types with Shift and a digit, so that a table's "Shift+6" is reached by the ^ that the
    // key then produces
    static const std::string symbols = ")!@#$%^&*(";

    if( aKey > 0 && aKey < 128 )
    {
        const size_t index = symbols.find( static_cast<char>( aKey ) );

        if( index != std::string::npos )
            return static_cast<int>( '0' + index );
    }

    return 0;
}


bool ACTION_MANAGER::RunHotKey( int aHotKey ) const
{
    int key = aHotKey & ~MD_MODIFIER_MASK;
    int mod = aHotKey & MD_MODIFIER_MASK;

    if( key >= 'a' && key <= 'z' )
        key = std::toupper( key );

    wxLogTrace( kicadTraceToolStack, wxS( "ACTION_MANAGER::RunHotKey Key: %s" ), KeyNameFromKeyCode( aHotKey ) );

    int  matchedHotKey = key | mod;
    auto it = m_actionHotKeys.find( matchedHotKey );

    // If no luck, try without Shift, to handle keys that require it
    // e.g. to get ? you need to press Shift+/ without US keyboard layout
    // Hardcoding ? as Shift+/ is a bad idea, as on another layout you may need to press a
    // different combination.
    // This doesn't apply for letters, as we already handled case normalisation.
    if( it == m_actionHotKeys.end() && !std::isalpha( key ) )
    {
        matchedHotKey = key | ( mod & ~MD_SHIFT );

        wxLogTrace( kicadTraceToolStack, wxS( "ACTION_MANAGER::RunHotKey No actions found, searching with key: %s" ),
                    KeyNameFromKeyCode( matchedHotKey ) );

        it = m_actionHotKeys.find( matchedHotKey );
    }

    // Shift and a digit produces a symbol: the table binds the digit with Shift
    if( it == m_actionHotKeys.end() && ( mod & MD_SHIFT ) )
    {
        if( int digit = DigitOfShiftedSymbol( key ) )
        {
            matchedHotKey = digit | mod;
            it = m_actionHotKeys.find( matchedHotKey );
        }
    }

    // Still no luck, we're done without a match
    if( it == m_actionHotKeys.end() )
        return false; // no appropriate action found for the hotkey

    const std::list<TOOL_ACTION*>& actions = it->second;

    // Choose the action that has the highest priority on the active tools stack
    // If there is none, run the global action associated with the hot key
    std::vector<const TOOL_ACTION*> global; // pointers to global actions if there are no context actions

    const TOOL_ACTION* context = ChooseContextAction(
            actions,
            [this]( const TOOL_ACTION& aAction )
            {
                TOOL_BASE* tool = m_toolMgr->FindTool( aAction.GetToolName() );

                return tool ? m_toolMgr->GetPriority( tool->GetId() ) : -1;
            },
            global );

    // Get the selection to use to test if the action is enabled
    SELECTION& sel = m_toolMgr->GetToolHolder()->GetCurrentSelection();

    if( context )
    {
        // A context alias runs the action it forwards to, as the key for that action would
        const TOOL_ACTION* toRun = context->GetForwardTarget() ? context->GetForwardTarget() : context;
        bool               runAction = true;

        if( const ACTION_CONDITIONS* aCond = GetCondition( *toRun ) )
            runAction = aCond->GetHotkeyCondition()( sel );

        wxLogTrace( kicadTraceToolStack, wxS( "ACTION_MANAGER::RunHotKey %s context action: %s for hotkey %s" ),
                    runAction ? wxS( "Running" ) : wxS( "Not running" ), toRun->GetName(),
                    KeyNameFromKeyCode( aHotKey ) );

        if( runAction )
            return m_toolMgr->RunAction( *toRun );
    }

    // A context action that cannot run releases the key, otherwise its tool would shadow the
    // global ones for as long as it is on the stack.
    if( !global.empty() )
    {
        if( global.size() > 1 )
        {
            if( EDA_BASE_FRAME* frame = dynamic_cast<EDA_BASE_FRAME*>( m_toolMgr->GetToolHolder() ) )
                PromoteUserBoundFrameAction( global, frame->GetFrameType(), matchedHotKey );
        }

        for( const TOOL_ACTION* act : global )
        {
            bool runAction = true;

            if( const ACTION_CONDITIONS* aCond = GetCondition( *act ) )
                runAction = aCond->GetHotkeyCondition()( sel );

            wxLogTrace( kicadTraceToolStack, wxS( "ACTION_MANAGER::RunHotKey %s global action: %s for hotkey %s" ),
                        runAction ? wxS( "Running" ) : wxS( "Not running" ),
                        act->GetName(), KeyNameFromKeyCode( aHotKey ) );

            if( runAction && m_toolMgr->RunAction( *act ) )
                return true;
        }
    }

    wxLogTrace( kicadTraceToolStack, wxS( "ACTION_MANAGER::RunHotKey No action found for key %s" ),
                KeyNameFromKeyCode( aHotKey ) );

    return false;
}


const TOOL_ACTION* ACTION_MANAGER::ChooseContextAction( const std::list<TOOL_ACTION*>&                  aActions,
                                                        const std::function<int( const TOOL_ACTION& )>& aPriorityOfTool,
                                                        std::vector<const TOOL_ACTION*>&                aGlobal )
{
    int                highestPriority = -1;
    const TOOL_ACTION* context = nullptr; // context action of the highest priority tool

    for( const TOOL_ACTION* action : aActions )
    {
        if( action->GetScope() == AS_GLOBAL )
        {
            // Store the global action in case there are no context actions to run
            aGlobal.emplace_back( action );
            continue;
        }

        // Choose the action that goes to the tool with highest priority (i.e. is on the top of active tools stack)
        int priority = aPriorityOfTool( *action );

        if( priority >= 0 && priority > highestPriority )
        {
            highestPriority = priority;
            context = action;
        }
    }

    return context;
}


bool ACTION_MANAGER::RunActionAsHotKey( const TOOL_ACTION& aAction ) const
{
    if( const ACTION_CONDITIONS* aCond = GetCondition( aAction ) )
    {
        if( !aCond->GetHotkeyCondition()( m_toolMgr->GetToolHolder()->GetCurrentSelection() ) )
            return false;
    }

    return m_toolMgr->RunAction( aAction );
}


std::string ACTION_MANAGER::EditorScopeOf( FRAME_T aFrameType )
{
    return aFrameType == KICAD_MAIN_FRAME_T ? std::string() : FrameNamespacePrefix( aFrameType );
}


std::string ACTION_MANAGER::FrameNamespacePrefix( FRAME_T aFrameType )
{
    switch( aFrameType )
    {
    case FRAME_PCB_EDITOR:
    case FRAME_FOOTPRINT_EDITOR:
    case FRAME_FOOTPRINT_VIEWER: return "pcb.";

    case FRAME_SCH:
    case FRAME_SCH_SYMBOL_EDITOR:
    case FRAME_SCH_VIEWER:
    case FRAME_SIMULATOR: return "sch.";

    case FRAME_CVPCB:
    case FRAME_CVPCB_DISPLAY: return "fp.";

    case FRAME_GERBER: return "gbr.";

    case FRAME_PL_EDITOR: return "dws.";

    case KICAD_MAIN_FRAME_T:
        return "kicad.";

    default:
        return "";
    }
}


void ACTION_MANAGER::PromoteUserBoundFrameAction( std::vector<const TOOL_ACTION*>& aGlobalActions, FRAME_T aFrameType,
                                                  int aMatchedHotKey )
{
    const std::string framePrefix = FrameNamespacePrefix( aFrameType );

    if( framePrefix.empty() )
        return;

    auto userBoundInFrame = [&]( const TOOL_ACTION* aAction )
    {
        return aAction->GetName().starts_with( framePrefix ) && aAction->IsHotKeyUserBound( aMatchedHotKey );
    };

    if( std::any_of( aGlobalActions.begin(), aGlobalActions.end(), userBoundInFrame ) )
        std::stable_partition( aGlobalActions.begin(), aGlobalActions.end(), userBoundInFrame );
}


bool ACTION_MANAGER::IsActionUIId( int aId ) const
{
    // Automatically assigned IDs are always in this range
    if( aId >= TOOL_ACTION::GetBaseUIId() )
        return true;

    // Search the custom assigned UI IDs
    auto it = m_customUIIdIndex.find( aId );

    return ( it != m_customUIIdIndex.end() );
}


const std::map<std::string, TOOL_ACTION*>& ACTION_MANAGER::GetActions() const
{
    return m_actionNameIndex;
}


int ACTION_MANAGER::GetHotKey( const TOOL_ACTION& aAction ) const
{
    std::map<int, int>::const_iterator it = m_hotkeys.find( aAction.GetId() );

    if( it == m_hotkeys.end() )
        return 0;

    return it->second;
}


void ACTION_MANAGER::UpdateHotKeys( bool aFullUpdate )
{
    static std::map<std::string, int>                 legacyHotKeyMap;
    static std::map<std::string, std::pair<int, int>> userHotKeyMap;
    static bool                                       mapsInitialized = false;

    // The default table's layer sits between the compiled defaults and the user's file
    DEFAULT_HOTKEY_LAYER defaultLayer = BuildDefaultHotKeyLayer();

    // A key the table binds for one editor is taken from the actions of that editor only
    std::string editorScope;

    if( EDA_BASE_FRAME* frame = dynamic_cast<EDA_BASE_FRAME*>( m_toolMgr->GetToolHolder() ) )
        editorScope = EditorScopeOf( frame->GetFrameType() );

    m_actionHotKeys.clear();
    m_hotkeys.clear();

    if( m_toolMgr->GetToolHolder() && ( aFullUpdate || !mapsInitialized ) )
    {
        ReadLegacyHotkeyConfig( m_toolMgr->GetToolHolder()->ConfigBaseName(), legacyHotKeyMap );
        ReadHotKeyConfig( wxEmptyString, userHotKeyMap );
        mapsInitialized = true;
    }

    for( const auto& ii : m_actionNameIndex )
    {
        TOOL_ACTION* action = ii.second;
        int          hotkey = 0;
        int          alt    = 0;

        if( aFullUpdate )
            processHotKey( action, legacyHotKeyMap, defaultLayer, userHotKeyMap, editorScope );

        hotkey = action->GetHotKey();
        alt    = action->GetHotKeyAlt();

        if( hotkey > 0 )
            m_actionHotKeys[hotkey].push_back( action );

        if( alt > 0 )
            m_actionHotKeys[alt].push_back( action );

        m_hotkeys[action->GetId()] = hotkey;
    }
}


std::pair<int, int> ACTION_MANAGER::ResolveHotKey( const TOOL_ACTION&                                aAction,
                                                   const std::map<std::string, int>&                 aLegacyMap,
                                                   const DEFAULT_HOTKEY_LAYER&                       aDefaultLayer,
                                                   const std::map<std::string, std::pair<int, int>>& aHotKeyMap,
                                                   const std::string&                                aEditorScope )
{
    int hotkey = aAction.m_defaultHotKey;
    int alternate = aAction.m_defaultHotKeyAlt;

    if( !aAction.m_legacyName.empty() && aLegacyMap.count( aAction.m_legacyName ) )
        hotkey = aLegacyMap.at( aAction.m_legacyName );

    // The default table, and the removal of the keys it takes from every action it does not name
    std::pair<int, int> keys = ApplyHotKeyLayer( aDefaultLayer, aAction.m_name, { hotkey, alternate }, aEditorScope,
                                                 aAction.GetScope() == AS_CONTEXT );

    // The user's own file wins over everything
    if( aHotKeyMap.count( aAction.m_name ) )
        keys = aHotKeyMap.at( aAction.m_name );

    return keys;
}


void ACTION_MANAGER::processHotKey( TOOL_ACTION* aAction, const std::map<std::string, int>& aLegacyMap,
                                    const DEFAULT_HOTKEY_LAYER&                       aDefaultLayer,
                                    const std::map<std::string, std::pair<int, int>>& aHotKeyMap,
                                    const std::string&                                aEditorScope )
{
    std::pair<int, int> keys = ResolveHotKey( *aAction, aLegacyMap, aDefaultLayer, aHotKeyMap, aEditorScope );

    aAction->SetHotKey( keys.first, keys.second );
}
