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
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <functional>
#include <list>
#include <map>
#include <string>
#include <vector>

#include <wx/defs.h>

#include <hotkeys_basic.h>
#include <hotkey_defaults.h>
#include <router/pns_routing_settings.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tool/tool_action.h>
#include <tool/tool_event.h>
#include <tools/pcb_actions.h>

// The routing keys of the Altium-style profile (docs/reckless/altium-style.md#routing; step 5 in
// altium-style-history.md#routing-history): the actions that are new, the keys they and the router's and the length
// tuner's own actions have under each profile, which action a key reaches with the router or the tuner on the tool
// stack and which with none, and the look-ahead that is a session's choice and not a stored setting.

namespace
{
const char* const ROUTER = "pcb.InteractiveRouter";
const char* const DRAWING = "pcb.InteractiveDrawing";
const char* const SCOPE = "pcb.";

const TOOL_ACTION* findRegistered( const std::string& aName )
{
    const auto& actions = ACTION_MANAGER::GetActionList();
    auto        found = std::find_if( actions.begin(), actions.end(),
                                      [&]( const TOOL_ACTION* aAction )
                                      {
                                   return aAction->GetName() == aName;
                                      } );

    return found == actions.end() ? nullptr : *found;
}


/// The actions each key holds in the PCB editor under a profile's table: what the action manager builds when it
/// updates the hotkeys.
std::map<int, std::list<TOOL_ACTION*>> keysOfPcbEditor( const DEFAULT_HOTKEY_LAYER& aLayer )
{
    std::map<int, std::list<TOOL_ACTION*>> byKey;

    for( TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
    {
        const std::string actionScope = HotKeyScopeOf( action->GetName() );

        if( actionScope != "common." && actionScope != SCOPE )
            continue;

        const std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey( *action, std::map<std::string, int>(), aLayer,
                                                                        HOTKEY_BINDING_MAP(), SCOPE );

        for( int key : { keys.first, keys.second } )
        {
            if( key > 0 )
                byKey[key].push_back( action );
        }
    }

    return byKey;
}


/// What a key does with these tools on the stack, lowest first: the action RunHotKey would run (the target of an alias),
/// else the names of the global actions that would be tried, in order.
struct KEY_RESULT
{
    std::string              contextAction; ///< empty when no tool on the stack has one
    std::vector<std::string> globalActions;
};

KEY_RESULT pressKey( const std::map<int, std::list<TOOL_ACTION*>>& aByKey, int aKey,
                     const std::vector<std::string>& aToolStack )
{
    KEY_RESULT result;
    auto       held = aByKey.find( aKey );

    if( held == aByKey.end() )
        return result;

    std::vector<const TOOL_ACTION*> global;

    const TOOL_ACTION* context = ACTION_MANAGER::ChooseContextAction(
            held->second,
            [&]( const TOOL_ACTION& aAction )
            {
                auto onStack = std::find( aToolStack.begin(), aToolStack.end(), aAction.GetToolName() );

                return onStack == aToolStack.end() ? -1 : static_cast<int>( onStack - aToolStack.begin() );
            },
            global );

    if( context )
        result.contextAction = ( context->GetForwardTarget() ? context->GetForwardTarget() : context )->GetName();

    for( const TOOL_ACTION* action : global )
        result.globalActions.push_back( action->GetName() );

    return result;
}

const int NUMPAD_PLUS = WXK_NUMPAD_ADD;
const int NUMPAD_MINUS = WXK_NUMPAD_SUBTRACT;
const int NUMPAD_STAR = WXK_NUMPAD_MULTIPLY;
const int SHIFT_SPACE = static_cast<int>( MD_SHIFT ) + static_cast<int>( WXK_SPACE );
} // namespace


BOOST_AUTO_TEST_SUITE( RoutingKeysProfile )


BOOST_AUTO_TEST_CASE( EveryNewActionIsRegisteredBoundUnderTheProfileAndUnboundInStock )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    struct EXPECTED
    {
        const TOOL_ACTION& action;
        int                key;
        int                alternate;
    };

    const std::vector<EXPECTED> expected = {
        { PCB_ACTIONS::layerNextVisible, NUMPAD_PLUS, '+' },
        { PCB_ACTIONS::layerPrevVisible, NUMPAD_MINUS, '-' },
        { PCB_ACTIONS::layerNextWhileRouting, NUMPAD_PLUS, '+' },
        { PCB_ACTIONS::layerPrevWhileRouting, NUMPAD_MINUS, '-' },
        { PCB_ACTIONS::cycleRouterModeWhileRouting, MD_SHIFT + 'R', 0 },
        { PCB_ACTIONS::snapOptionsWhileDragging, MD_CTRL + 'E', 0 },
        { PCB_ACTIONS::trackWidthIncWhileRouting, '3', 0 },
        { PCB_ACTIONS::viaSizeIncWhileRouting, '4', 0 },
        { PCB_ACTIONS::routerToggleLookAhead, '1', 0 },
        { PCB_ACTIONS::routerToggleLoopRemoval, MD_SHIFT + 'D', 0 },
        { PCB_ACTIONS::routerShowTrackWidthMenu, MD_SHIFT + 'W', 0 },
        { PCB_ACTIONS::routerShowViaSizeMenu, MD_SHIFT + 'V', 0 },
        { PCB_ACTIONS::routerCycleViaType, '6', 0 },
        { PCB_ACTIONS::routerShowViaTypeMenu, '8', 0 },
        { PCB_ACTIONS::routerToggleLengthGauge, MD_SHIFT + 'G', 0 },
        { PCB_ACTIONS::routerCycleGloss, MD_CTRL + MD_SHIFT + 'G', 0 },
        { PCB_ACTIONS::routerStartAccordion, MD_SHIFT + 'A', 0 },
        { PCB_ACTIONS::browseViolations, MD_SHIFT + 'V', 0 },
        { PCB_ACTIONS::amplDecreaseWhileTuning, ',', 0 },
        { PCB_ACTIONS::amplIncreaseWhileTuning, '.', 0 },
        { PCB_ACTIONS::spacingDecreaseWhileTuning, '3', 0 },
        { PCB_ACTIONS::spacingIncreaseWhileTuning, '4', 0 },
        { PCB_ACTIONS::miterDecreaseWhileTuning, '1', 0 },
        { PCB_ACTIONS::miterIncreaseWhileTuning, '2', 0 },
        { PCB_ACTIONS::routerToggleSubnetSwapping, MD_SHIFT + 'C', 0 },
        { PCB_ACTIONS::routerSwapTargetSubnet, MD_SHIFT + 'T', 0 },
        { PCB_ACTIONS::routerCycleDiffPairGap, MD_SHIFT + '6', 0 },
        { PCB_ACTIONS::routerCycleDiffPairSizes, MD_SHIFT + 'B', 0 },
        { PCB_ACTIONS::routerCornerRadiusDecrease, ',', 0 },
        { PCB_ACTIONS::routerCornerRadiusIncrease, '.', 0 },
        { PCB_ACTIONS::routerCornerRadiusDecreaseCoarse, '<', 0 },
        { PCB_ACTIONS::routerCornerRadiusIncreaseCoarse, '>', 0 },
    };

    for( const EXPECTED& entry : expected )
    {
        const std::string& name = entry.action.GetName();

        BOOST_TEST_CONTEXT( name )
        {
            BOOST_CHECK( findRegistered( name ) == &entry.action );

            const std::pair<int, int> profile = ACTION_MANAGER::ResolveHotKey(
                    entry.action, std::map<std::string, int>(), altium, HOTKEY_BINDING_MAP(), SCOPE );

            BOOST_CHECK_EQUAL( profile.first, entry.key );
            BOOST_CHECK_EQUAL( profile.second, entry.alternate );
            BOOST_CHECK_EQUAL( entry.action.GetDefaultHotKey(), 0 );
        }
    }

    // The two router toggles and the two menus are the router's own, never global: idle, their keys mean what they meant
    for( const TOOL_ACTION* routerAction :
         { &PCB_ACTIONS::routerToggleLookAhead, &PCB_ACTIONS::routerToggleLoopRemoval,
           &PCB_ACTIONS::routerShowTrackWidthMenu, &PCB_ACTIONS::routerShowViaSizeMenu,
           &PCB_ACTIONS::routerToggleLengthGauge, &PCB_ACTIONS::routerCycleGloss, &PCB_ACTIONS::routerStartAccordion,
           &PCB_ACTIONS::routerToggleSubnetSwapping, &PCB_ACTIONS::routerSwapTargetSubnet,
           &PCB_ACTIONS::routerCycleDiffPairGap, &PCB_ACTIONS::routerCycleDiffPairSizes } )
    {
        BOOST_CHECK( routerAction->GetScope() == AS_CONTEXT );
        BOOST_CHECK_EQUAL( routerAction->GetToolName(), ROUTER );
    }
}


BOOST_AUTO_TEST_CASE( TheRoutersOwnActionsHaveTheirKeysUnderTheProfile )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    struct EXPECTED
    {
        const char* name;
        int         key;
    };

    // Space, Shift+Space, 2, 9 and Ctrl+L are the keys of actions the router already has, which are context actions;
    // Tab and Backspace and Enter are as they were
    for( const EXPECTED& entry : std::vector<EXPECTED>( {
                 { "pcb.InteractiveRouter.SwitchPosture", WXK_SPACE },
                 { "pcb.InteractiveRouter.SwitchRoundingToNext", SHIFT_SPACE },
                 { "pcb.InteractiveRouter.PlaceViaStayOnLayer", '2' },
                 { "pcb.InteractiveRouter.ContinueFromEnd", '9' },
                 { "pcb.InteractiveRouter.SelLayerAndPlaceVia", MD_CTRL + 'L' },
                 { "pcb.InteractiveRouter.CustomTrackViaSize", WXK_TAB },
         } ) )
    {
        const TOOL_ACTION* action = findRegistered( entry.name );

        BOOST_REQUIRE_MESSAGE( action, entry.name );
        BOOST_CHECK( action->GetScope() == AS_CONTEXT );
        BOOST_CHECK_EQUAL( action->GetToolName(), ROUTER );
        BOOST_CHECK_EQUAL( ACTION_MANAGER::ResolveHotKey( *action, std::map<std::string, int>(), altium,
                                                          HOTKEY_BINDING_MAP(), SCOPE )
                                   .first,
                           entry.key );
    }

    // Backspace undoes the segment and Enter clicks, which the table does not touch: the keys are what stock gives them
    const auto byKey = keysOfPcbEditor( altium );

    BOOST_CHECK_EQUAL( PCB_ACTIONS::routerUndoLastSegment.GetDefaultHotKey(), WXK_BACK );
    BOOST_CHECK_EQUAL( pressKey( byKey, WXK_BACK, { ROUTER } ).contextAction,
                       PCB_ACTIONS::routerUndoLastSegment.GetName() );
    BOOST_CHECK_EQUAL( ACTIONS::cursorClick.GetDefaultHotKey(), WXK_RETURN );

    const KEY_RESULT enter = pressKey( byKey, WXK_RETURN, { ROUTER } );

    BOOST_CHECK( enter.contextAction.empty() );
    BOOST_CHECK( std::find( enter.globalActions.begin(), enter.globalActions.end(), ACTIONS::cursorClick.GetName() )
                 != enter.globalActions.end() );
}


BOOST_AUTO_TEST_CASE( EachRoutingKeyReachesItsActionWhileTheRouterIsOnTheStack )
{
    const auto byKey = keysOfPcbEditor( BuildDefaultHotKeyLayer() );

    struct EXPECTED
    {
        int         key;
        const char* action;
    };

    // The aliases run the global action they forward to; the router's own actions run themselves
    for( const EXPECTED& entry : std::vector<EXPECTED>( {
                 { WXK_SPACE, "pcb.InteractiveRouter.SwitchPosture" },
                 { SHIFT_SPACE, "pcb.InteractiveRouter.SwitchRoundingToNext" },
                 { MD_SHIFT + 'R', "pcb.InteractiveRouter.CycleRouterMode" },
                 { '3', "pcb.EditorControl.trackWidthInc" },
                 { '4', "pcb.EditorControl.viaSizeInc" },
                 { '1', "pcb.InteractiveRouter.ToggleLookAhead" },
                 { MD_SHIFT + 'D', "pcb.InteractiveRouter.ToggleLoopRemoval" },
                 { '9', "pcb.InteractiveRouter.ContinueFromEnd" },
                 { '2', "pcb.InteractiveRouter.PlaceViaStayOnLayer" },
                 { MD_SHIFT + 'W', "pcb.InteractiveRouter.ShowTrackWidthMenu" },
                 { MD_SHIFT + 'V', "pcb.InteractiveRouter.ShowViaSizeMenu" },
                 { '6', "pcb.InteractiveRouter.CycleViaType" },
                 { '8', "pcb.InteractiveRouter.ShowViaTypeMenu" },
                 { MD_SHIFT + 'G', "pcb.InteractiveRouter.ToggleLengthGauge" },
                 { MD_CTRL + MD_SHIFT + 'G', "pcb.InteractiveRouter.CycleGlossEffort" },
                 { MD_SHIFT + 'A', "pcb.InteractiveRouter.StartAccordion" },
                 { MD_SHIFT + 'C', "pcb.InteractiveRouter.ToggleSubnetSwapping" },
                 { MD_SHIFT + 'T', "pcb.InteractiveRouter.SwapTargetSubnet" },
                 { MD_SHIFT + '6', "pcb.InteractiveRouter.CycleDiffPairGap" },
                 { MD_SHIFT + 'B', "pcb.InteractiveRouter.CycleDiffPairSizes" },
                 { MD_CTRL + 'L', "pcb.InteractiveRouter.SelLayerAndPlaceVia" },
                 { NUMPAD_PLUS, "pcb.Control.layerNext" },
                 { '+', "pcb.Control.layerNext" },
                 { NUMPAD_MINUS, "pcb.Control.layerPrev" },
                 { '-', "pcb.Control.layerPrev" },
                 { WXK_TAB, "pcb.InteractiveRouter.CustomTrackViaSize" },
                 { ',', "pcb.InteractiveRouter.CornerRadiusDecrease" },
                 { '.', "pcb.InteractiveRouter.CornerRadiusIncrease" },
                 { '<', "pcb.InteractiveRouter.CornerRadiusDecreaseCoarse" },
                 { '>', "pcb.InteractiveRouter.CornerRadiusIncreaseCoarse" },
         } ) )
    {
        BOOST_TEST_CONTEXT( KeyNameFromKeyCode( entry.key ) )
        {
            const KEY_RESULT result = pressKey( byKey, entry.key, { ROUTER } );

            BOOST_CHECK_EQUAL( result.contextAction, entry.action );
        }
    }

    // The numpad star is the global layer-next action itself, which the router handles with a via
    const KEY_RESULT star = pressKey( byKey, NUMPAD_STAR, { ROUTER } );

    BOOST_CHECK( star.contextAction.empty() );
    BOOST_CHECK( std::find( star.globalActions.begin(), star.globalActions.end(), PCB_ACTIONS::layerNext.GetName() )
                 != star.globalActions.end() );
}


BOOST_AUTO_TEST_CASE( ShiftVBrowsesViolationsIdleAndShowsTheViaSizesWhileRouting )
{
    const auto byKey = keysOfPcbEditor( BuildDefaultHotKeyLayer() );

    // With a route running the via-size popup is the router's: the router's own action is the one that runs
    const KEY_RESULT routing = pressKey( byKey, MD_SHIFT + 'V', { ROUTER } );

    BOOST_CHECK_EQUAL( routing.contextAction, "pcb.InteractiveRouter.ShowViaSizeMenu" );

    // Idle, the key is Browse Violations and nothing else
    const KEY_RESULT idle = pressKey( byKey, MD_SHIFT + 'V', {} );

    BOOST_CHECK( idle.contextAction.empty() );
    BOOST_CHECK_EQUAL( idle.globalActions.size(), 1u );
    BOOST_CHECK_EQUAL( idle.globalActions.front(), PCB_ACTIONS::browseViolations.GetName() );
}


BOOST_AUTO_TEST_CASE( EachRoutingKeyIsWhatItWasIdleWithNoCommandRunning )
{
    const auto byKey = keysOfPcbEditor( BuildDefaultHotKeyLayer() );

    auto idleGlobals = [&]( int aKey )
    {
        return pressKey( byKey, aKey, {} );
    };

    auto isAmong = []( const KEY_RESULT& aResult, const std::string& aName )
    {
        return std::find( aResult.globalActions.begin(), aResult.globalActions.end(), aName )
               != aResult.globalActions.end();
    };

    // 3 is the 3D viewer, and nothing else
    KEY_RESULT three = idleGlobals( '3' );

    BOOST_CHECK( three.contextAction.empty() );
    BOOST_CHECK_EQUAL( three.globalActions.size(), 1u );
    BOOST_CHECK( isAmong( three, ACTIONS::show3DViewer.GetName() ) );

    // The keys the router took keep what they did: rotate, the width, the tuner's settings and the skew tuner; Shift+V
    // browses the violations, which took it from the layer pair presets' cycle; the tuner's own keys are gone from the
    // global actions
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + 'R' ), PCB_ACTIONS::rotateCw.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + 'W' ), PCB_ACTIONS::trackWidthDec.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + 'V' ), PCB_ACTIONS::browseViolations.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( MD_CTRL + 'L' ), PCB_ACTIONS::lengthTunerSettings.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( '9' ), PCB_ACTIONS::tuneSkew.GetName() ) );

    // 6 and 8, the via type's keys in a route (#528), route a differential pair and tune one idle, as they did
    BOOST_CHECK( isAmong( idleGlobals( '6' ), PCB_ACTIONS::routeDiffPair.GetName() ) );
    BOOST_CHECK( idleGlobals( '6' ).contextAction.empty() );
    BOOST_CHECK( isAmong( idleGlobals( '8' ), PCB_ACTIONS::tuneDiffPair.GetName() ) );
    BOOST_CHECK( idleGlobals( '8' ).contextAction.empty() );

    // 1 and 2 are Board Planning Mode and the 2D layout idle (#292); while routing they are the router's, below
    KEY_RESULT one = idleGlobals( '1' );
    KEY_RESULT two = idleGlobals( '2' );

    BOOST_CHECK( one.contextAction.empty() );
    BOOST_CHECK_EQUAL( one.globalActions.size(), 1u );
    BOOST_CHECK( isAmong( one, PCB_ACTIONS::boardPlanningMode.GetName() ) );
    BOOST_CHECK( two.contextAction.empty() );
    BOOST_CHECK_EQUAL( two.globalActions.size(), 1u );
    BOOST_CHECK( isAmong( two, PCB_ACTIONS::layoutMode2D.GetName() ) );

    BOOST_CHECK_EQUAL( pressKey( byKey, '1', { ROUTER } ).contextAction, "pcb.InteractiveRouter.ToggleLookAhead" );
    BOOST_CHECK_EQUAL( pressKey( byKey, '2', { ROUTER } ).contextAction, "pcb.InteractiveRouter.PlaceViaStayOnLayer" );

    // Shift+G and Ctrl+Shift+G are what they were: the heads-up display following the cursor, and the grid overrides
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + 'G' ), PCB_ACTIONS::toggleHeadsUpFollow.GetName() ) );
    BOOST_CHECK( idleGlobals( MD_SHIFT + 'G' ).contextAction.empty() );
    BOOST_CHECK( isAmong( idleGlobals( MD_CTRL + MD_SHIFT + 'G' ), ACTIONS::toggleGridOverrides.GetName() ) );
    BOOST_CHECK( idleGlobals( MD_CTRL + MD_SHIFT + 'G' ).contextAction.empty() );

    // Shift+A has no idle meaning
    BOOST_CHECK( idleGlobals( MD_SHIFT + 'A' ).contextAction.empty() );
    BOOST_CHECK( idleGlobals( MD_SHIFT + 'A' ).globalActions.empty() );

    // Shift+C clears the highlight and Shift+B places a design block, as they did; Shift+T and Shift+6 mean nothing
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + 'C' ), PCB_ACTIONS::clearHighlight.GetName() ) );
    BOOST_CHECK( idleGlobals( MD_SHIFT + 'C' ).contextAction.empty() );
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + 'B' ), PCB_ACTIONS::placeDesignBlock.GetName() ) );
    BOOST_CHECK( idleGlobals( MD_SHIFT + 'B' ).contextAction.empty() );

    for( int key : std::vector<int>{ '4', ',', '.', MD_SHIFT + 'D', MD_SHIFT + 'T', MD_SHIFT + '6' } )
    {
        BOOST_TEST_CONTEXT( KeyNameFromKeyCode( key ) )
        {
            const KEY_RESULT result = idleGlobals( key );

            BOOST_CHECK( result.contextAction.empty() );
            BOOST_CHECK( result.globalActions.empty() );
        }
    }

    // Idle, plus and minus walk every visible layer; the star walks the copper layers
    BOOST_CHECK( isAmong( idleGlobals( NUMPAD_PLUS ), PCB_ACTIONS::layerNextVisible.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( '+' ), PCB_ACTIONS::layerNextVisible.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( NUMPAD_MINUS ), PCB_ACTIONS::layerPrevVisible.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( '-' ), PCB_ACTIONS::layerPrevVisible.GetName() ) );
    BOOST_CHECK( !isAmong( idleGlobals( NUMPAD_PLUS ), PCB_ACTIONS::layerNext.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( NUMPAD_STAR ), PCB_ACTIONS::layerNext.GetName() ) );
    BOOST_CHECK( isAmong( idleGlobals( MD_SHIFT + NUMPAD_STAR ), PCB_ACTIONS::layerPrev.GetName() ) );
}


BOOST_AUTO_TEST_CASE( TheLengthTunerKeysReachTheTunerWhileTheDrawingToolIsOnTheStack )
{
    const auto byKey = keysOfPcbEditor( BuildDefaultHotKeyLayer() );

    struct EXPECTED
    {
        int         key;
        const char* action;
    };

    // Comma and period step the amplitude down and up, 3 and 4 the spacing down and up, 1 and 2 the miter down and up
    for( const EXPECTED& entry : std::vector<EXPECTED>( {
                 { ',', "pcb.lengthTuner.AmplDecrease" },
                 { '.', "pcb.lengthTuner.AmplIncrease" },
                 { '3', "pcb.lengthTuner.SpacingDecrease" },
                 { '4', "pcb.lengthTuner.SpacingIncrease" },
                 { '1', "pcb.lengthTuner.MiterDecrease" },
                 { '2', "pcb.lengthTuner.MiterIncrease" },
         } ) )
    {
        BOOST_TEST_CONTEXT( KeyNameFromKeyCode( entry.key ) )
        {
            BOOST_CHECK_EQUAL( pressKey( byKey, entry.key, { DRAWING } ).contextAction, entry.action );
        }
    }

    // The router above the drawing tool on the stack wins its own 3 and 4
    BOOST_CHECK_EQUAL( pressKey( byKey, '3', { DRAWING, ROUTER } ).contextAction,
                       PCB_ACTIONS::trackWidthInc.GetName() );
    BOOST_CHECK_EQUAL( pressKey( byKey, '3', { ROUTER, DRAWING } ).contextAction,
                       PCB_ACTIONS::spacingDecrease.GetName() );

    // The tuner's stock actions lose their keys to the table: they are reached by the aliases only
    for( const TOOL_ACTION* stockAction : { &PCB_ACTIONS::spacingIncrease, &PCB_ACTIONS::spacingDecrease,
                                            &PCB_ACTIONS::amplIncrease, &PCB_ACTIONS::amplDecrease } )
    {
        BOOST_CHECK_MESSAGE( stockAction->GetDefaultHotKey() > 0, stockAction->GetName() << " has a stock key" );

        const std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey(
                *stockAction, std::map<std::string, int>(), BuildDefaultHotKeyLayer(), HOTKEY_BINDING_MAP(), SCOPE );

        BOOST_CHECK_MESSAGE( keys.first == 0 && keys.second == 0, stockAction->GetName() << " keeps a key" );
    }

    // The tuner's miter actions have no key of their own in stock KiCad
    BOOST_CHECK_EQUAL( PCB_ACTIONS::miterIncrease.GetDefaultHotKey(), 0 );
    BOOST_CHECK_EQUAL( PCB_ACTIONS::miterDecrease.GetDefaultHotKey(), 0 );
}


BOOST_AUTO_TEST_CASE( AShiftedDigitIsReachedByTheSymbolItTypes )
{
    // Shift+6 types ^ on a US keyboard, and the table binds the 6 with Shift
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( '^' ), '6' );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( '!' ), '1' );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( ')' ), '0' );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( '(' ), '9' );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( 'a' ), 0 );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( '6' ), 0 );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::DigitOfShiftedSymbol( 0 ), 0 );
}


BOOST_AUTO_TEST_CASE( LookAheadIsASessionsChoiceAndTheStoredSettingDoesNotMove )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );

    // The stored default is the one the owner routes with: a click fixes everything up to the cursor
    BOOST_CHECK( settings.GetStoredFixAllSegments() );
    BOOST_CHECK( settings.GetFixAllSegments() );
    BOOST_CHECK( !settings.IsFixAllSegmentsSessionChoice() );

    const std::string before = settings.FormatAsString();

    settings.ToggleSessionFixAllSegments();

    BOOST_CHECK( !settings.GetFixAllSegments() );
    BOOST_CHECK( settings.IsFixAllSegmentsSessionChoice() );
    BOOST_CHECK( settings.GetStoredFixAllSegments() );

    // What would be written to the settings file is what it was
    BOOST_CHECK_EQUAL( settings.FormatAsString(), before );
    BOOST_CHECK( settings.FormatAsString().find( "\"fix_all_segments\": true" ) != std::string::npos );

    settings.ToggleSessionFixAllSegments();

    BOOST_CHECK( settings.GetFixAllSegments() );
    BOOST_CHECK( settings.GetStoredFixAllSegments() );

    // The stored setting, when it is changed on purpose, is what is in force again
    settings.ToggleSessionFixAllSegments();
    settings.SetFixAllSegments( false );

    BOOST_CHECK( !settings.GetFixAllSegments() );
    BOOST_CHECK( !settings.GetStoredFixAllSegments() );
    BOOST_CHECK( !settings.IsFixAllSegmentsSessionChoice() );
    BOOST_CHECK( settings.FormatAsString().find( "\"fix_all_segments\": false" ) != std::string::npos );

    // The loop removal is the stored setting itself
    BOOST_CHECK( settings.RemoveLoops() );
    settings.SetRemoveLoops( !settings.RemoveLoops() );
    BOOST_CHECK( !settings.RemoveLoops() );
}


BOOST_AUTO_TEST_CASE( TheRouterStartsInShoveAndAChosenModeIsKept )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );

    // Nothing is stored: the profile's starting mode is in force, and the file says so with -1
    BOOST_CHECK_EQUAL( settings.ModeSetting(), PNS::ROUTING_SETTINGS::MODE_FOLLOWS_PROFILE );
    BOOST_CHECK_EQUAL( static_cast<int>( settings.Mode() ), static_cast<int>( PNS::RM_Shove ) );
    BOOST_CHECK( settings.FormatAsString().find( "\"mode\": -1" ) != std::string::npos );

    // A mode the user chooses is stored and kept, Walk around (which was KiCad's own start) and Highlight too
    settings.SetMode( PNS::RM_Walkaround );

    BOOST_CHECK_EQUAL( static_cast<int>( settings.Mode() ), static_cast<int>( PNS::RM_Walkaround ) );
    BOOST_CHECK( settings.FormatAsString().find( "\"mode\": 2" ) != std::string::npos );

    settings.SetMode( PNS::RM_MarkObstacles );

    BOOST_CHECK_EQUAL( static_cast<int>( settings.Mode() ), static_cast<int>( PNS::RM_MarkObstacles ) );
    BOOST_CHECK( settings.FormatAsString().find( "\"mode\": 0" ) != std::string::npos );

    // An explicit Shove is a choice too, and is stored as 1, not as the sentinel
    settings.SetMode( PNS::RM_Shove );

    BOOST_CHECK_EQUAL( settings.ModeSetting(), 1 );
}


BOOST_AUTO_TEST_CASE( CtrlShiftWheelStepsTheLayersIdleAndWhileRouting )
{
    const int bothModifiers = MD_CTRL | MD_SHIFT;

    auto wheel = []( int aModifiers, int aRotation )
    {
        TOOL_EVENT event( TC_MOUSE, TA_MOUSE_WHEEL, aModifiers );
        event.SetParameter<int>( aRotation );
        return event;
    };

    // Idle the wheel steps through the visible layers, as + and - do
    BOOST_CHECK_EQUAL( PCB_ACTIONS::LayerActionForWheel( wheel( bothModifiers, -120 ), false ),
                       &PCB_ACTIONS::layerNextVisible );
    BOOST_CHECK_EQUAL( PCB_ACTIONS::LayerActionForWheel( wheel( bothModifiers, 120 ), false ),
                       &PCB_ACTIONS::layerPrevVisible );

    // While routing it is the action numpad + and - reach in the router, which inserts the via
    BOOST_CHECK_EQUAL( PCB_ACTIONS::LayerActionForWheel( wheel( bothModifiers, -120 ), true ),
                       &PCB_ACTIONS::layerNext );
    BOOST_CHECK_EQUAL( PCB_ACTIONS::LayerActionForWheel( wheel( bothModifiers, 120 ), true ), &PCB_ACTIONS::layerPrev );

    // Any other modifiers, and no rotation, are not the layer change
    BOOST_CHECK( !PCB_ACTIONS::LayerActionForWheel( wheel( MD_CTRL, 120 ), false ) );
    BOOST_CHECK( !PCB_ACTIONS::LayerActionForWheel( wheel( MD_SHIFT, 120 ), false ) );
    BOOST_CHECK( !PCB_ACTIONS::LayerActionForWheel( wheel( MD_SHIFT | MD_ALT, 120 ), false ) );
    BOOST_CHECK( !PCB_ACTIONS::LayerActionForWheel( wheel( bothModifiers | MD_ALT, 120 ), true ) );
    BOOST_CHECK( !PCB_ACTIONS::LayerActionForWheel( wheel( bothModifiers, 0 ), false ) );

    // A mouse move is not a wheel
    BOOST_CHECK( !PCB_ACTIONS::LayerActionForWheel( TOOL_EVENT( TC_MOUSE, TA_MOUSE_MOTION, bothModifiers ), false ) );
}


BOOST_AUTO_TEST_CASE( TabIsSelectNextIdleAndIsTheCommandsOwnInOne )
{
    // R20 (#521): under the profile Tab is Select Next (#1095), which has no stock key; Select/Expand Connection keeps U
    const DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();
    const DEFAULT_HOTKEY_LAYER stock;

    BOOST_CHECK( findRegistered( PCB_ACTIONS::selectNext.GetName() ) == &PCB_ACTIONS::selectNext );
    BOOST_CHECK( PCB_ACTIONS::selectNext.GetScope() == AS_GLOBAL );
    BOOST_CHECK_EQUAL( PCB_ACTIONS::selectNext.GetDefaultHotKey(), 0 );
    BOOST_CHECK( ACTION_MANAGER::ResolveHotKey( PCB_ACTIONS::selectNext, std::map<std::string, int>(), altium,
                                                HOTKEY_BINDING_MAP(), SCOPE )
                 == std::make_pair( static_cast<int>( WXK_TAB ), 0 ) );
    BOOST_CHECK( ACTION_MANAGER::ResolveHotKey( PCB_ACTIONS::selectNext, std::map<std::string, int>(), stock,
                                                HOTKEY_BINDING_MAP(), SCOPE )
                 == std::make_pair( 0, 0 ) );
    BOOST_CHECK( ACTION_MANAGER::ResolveHotKey( PCB_ACTIONS::selectConnection, std::map<std::string, int>(), stock,
                                                HOTKEY_BINDING_MAP(), SCOPE )
                         .first
                 == 'U' );

    // Idle under the profile, Select Next is the one action Tab reaches
    const auto       byKey = keysOfPcbEditor( altium );
    const KEY_RESULT idle = pressKey( byKey, WXK_TAB, {} );

    BOOST_CHECK( idle.contextAction.empty() );
    BOOST_CHECK( idle.globalActions == std::vector<std::string>( { PCB_ACTIONS::selectNext.GetName() } ) );

    // In a command Tab is the command's: the sizes while routing or dragging (the router's tool runs both), the
    // properties while moving or placing
    struct IN_COMMAND
    {
        const char* tool;
        std::string action;
    };

    for( const IN_COMMAND& command : std::vector<IN_COMMAND>( {
                 { ROUTER, "pcb.InteractiveRouter.CustomTrackViaSize" },
                 { "pcb.InteractiveEdit", PCB_ACTIONS::properties.GetName() },
                 { DRAWING, PCB_ACTIONS::properties.GetName() },
         } ) )
    {
        BOOST_TEST_CONTEXT( command.tool )
        {
            BOOST_CHECK_EQUAL( pressKey( byKey, WXK_TAB, { command.tool } ).contextAction, command.action );
        }
    }

    // In stock Tab does not reach Select Next, idle or in a command
    const auto stockByKey = keysOfPcbEditor( stock );

    for( const std::vector<std::string>& stack : std::vector<std::vector<std::string>>( { {}, { ROUTER } } ) )
    {
        const KEY_RESULT stockTab = pressKey( stockByKey, WXK_TAB, stack );

        BOOST_CHECK( stockTab.contextAction != PCB_ACTIONS::selectNext.GetName() );
        BOOST_CHECK( std::find( stockTab.globalActions.begin(), stockTab.globalActions.end(),
                                PCB_ACTIONS::selectNext.GetName() )
                     == stockTab.globalActions.end() );
    }
}


BOOST_AUTO_TEST_SUITE_END()
