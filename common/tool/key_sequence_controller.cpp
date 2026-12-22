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

#include <tool/key_sequence_controller.h>

#include <dialogs/key_sequence_popup.h>
#include <hotkeys_basic.h>
#include <key_sequence_rows.h>
#include <kiplatform/ui.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/tool_action.h>
#include <tool/tool_event.h>
#include <tool/tool_interactive.h>
#include <tool/tool_manager.h>
#include <tool/tools_holder.h>
#include <trace_helpers.h>

#include <memory>

#include <menu_def.h>

#include <wx/frame.h>
#include <wx/log.h>
#include <wx/utils.h>
#include <wx/menu.h>
#include <wx/window.h>


KEY_SEQUENCE_CONTROLLER::KEY_SEQUENCE_CONTROLLER( TOOL_MANAGER* aToolManager ) :
        m_toolManager( aToolManager )
{
    m_timer.SetOwner( this );
    Bind( wxEVT_TIMER, &KEY_SEQUENCE_CONTROLLER::onTimer, this );
}


KEY_SEQUENCE_CONTROLLER::~KEY_SEQUENCE_CONTROLLER()
{
    m_timer.Stop();

    if( m_popup )
        m_popup->Destroy();
}


bool KEY_SEQUENCE_CONTROLLER::UsesPopupWindow()
{
    wxString override;

    if( wxGetEnv( wxS( "KICAD_KEY_SEQUENCE_POPUP" ), &override ) )
        return override == wxS( "1" );

#ifdef __WXMAC__
    return true;
#else
    return false;
#endif
}


int KEY_SEQUENCE_CONTROLLER::HintDelayMilliseconds()
{
    COMMON_SETTINGS* settings = Pgm().GetCommonSettings();

    return settings ? settings->m_Input.key_sequence_hint_delay_ms : 300;
}


bool KEY_SEQUENCE_CONTROLLER::Begin( const TOOL_ACTION& aRoot )
{
    TOOLS_HOLDER*     holder = m_toolManager->GetToolHolder();
    KEY_SEQUENCE_SPEC spec;

    if( !holder || !holder->GetKeySequenceSpec( spec ) )
        return false;

    wxUniChar mnemonic = 0;

    for( const auto& [action, letter] : spec.m_roots )
    {
        if( action == &aRoot )
            mnemonic = letter;
    }

    // The root's letter is the one of the menu it opens
    m_engine.SetTree( spec.m_tree );

    KEY_SEQUENCE_RESULT result;

    if( mnemonic )
        result = m_engine.Enter( mnemonic );

    if( result.m_outcome == KEY_SEQUENCE_RESULT::OUTCOME::RUN_ACTION )
    {
        // The frame lends the root's letter to one entry of its own (#952): it runs, and nothing is pending
        afterEngineChange();
        wxLogTrace( kicadTraceKeySequence, wxS( "root %s runs %s" ), aRoot.GetName(), result.m_action->GetName() );
        m_toolManager->GetActionManager()->RunActionAsHotKey( *result.m_action );
        return true;
    }

    if( result.m_outcome != KEY_SEQUENCE_RESULT::OUTCOME::CONSUMED )
    {
        afterEngineChange();
        return false;
    }

    wxLogTrace( kicadTraceKeySequence, wxS( "root %s opened %s" ), aRoot.GetName(), m_engine.KeysTyped() );
    afterEngineChange();
    return true;
}


void KEY_SEQUENCE_CONTROLLER::Cancel()
{
    m_engine.Clear();
    afterEngineChange();
}


bool KEY_SEQUENCE_CONTROLLER::Handle( const TOOL_EVENT& aEvent )
{
    if( !m_engine.IsPending() )
        return false;

    KEY_SEQUENCE_RESULT result;

    if( aEvent.IsKeyPressed() )
    {
        bool hasCommandModifier = aEvent.Modifier( MD_CTRL | MD_ALT | MD_SUPER | MD_META | MD_ALTGR ) != 0;

        result = m_engine.HandleKey( aEvent.KeyCode(), hasCommandModifier );
    }
    else if( aEvent.IsCancel() && aEvent.GetCommandId() && *aEvent.GetCommandId() == WXK_ESCAPE ) // the Esc key
    {
        result = m_engine.HandleKey( WXK_ESCAPE, false );
    }
    else if( aEvent.IsCancelFromRightClick() )
    {
        // A right-click that cancels abandons the sequence, as Esc does, and cancels nothing else
        m_engine.Clear();
        afterEngineChange();
        return true;
    }
    else if( aEvent.Category() == TC_MOUSE && aEvent.Action() != TA_MOUSE_MOTION && aEvent.Action() != TA_MOUSE_WHEEL )
    {
        // A click abandons the sequence, and goes on to its usual meaning
        m_engine.Clear();
        afterEngineChange();
        return false;
    }
    else
    {
        return false;
    }

    // Leave the status bar as it was before the action runs: a tool the action starts shows its own name there
    afterEngineChange();

    return applyResult( result, aEvent.KeyCode() );
}


bool KEY_SEQUENCE_CONTROLLER::applyResult( const KEY_SEQUENCE_RESULT& aResult, int aKeyCode )
{
    using OUTCOME = KEY_SEQUENCE_RESULT::OUTCOME;

    switch( aResult.m_outcome )
    {
    case OUTCOME::RUN_ACTION:
        wxLogTrace( kicadTraceKeySequence, wxS( "key %d runs %s" ), aKeyCode, aResult.m_action->GetName() );
        m_toolManager->GetActionManager()->RunActionAsHotKey( *aResult.m_action );
        return true;

    case OUTCOME::RUN_SLOT:
        wxLogTrace( kicadTraceKeySequence, wxS( "key %d chooses the slot %s" ), aKeyCode, aResult.m_node->m_slot );

        // Not from inside the key's own dispatch: Quit and Close close the frame, and a submenu is a modal loop
        CallAfter(
                [this, slot = aResult.m_node->m_slot]()
                {
                    runSlot( slot );
                } );
        return true;

    case OUTCOME::CONSUMED: return true;

    case OUTCOME::SHOW_NODE:
    case OUTCOME::NOT_MINE:
        wxLogTrace( kicadTraceKeySequence, wxS( "key %d is not part of the sequence" ), aKeyCode );
        return false;
    }

    return false;
}


std::vector<wxMenuItem*> KEY_SEQUENCE_CONTROLLER::slotItems( const std::string& aSlot ) const
{
    wxFrame*   frame = dynamic_cast<wxFrame*>( m_toolManager->GetToolHolder() );
    wxMenuBar* menuBar = frame ? frame->GetMenuBar() : nullptr;

    if( !menuBar )
        return {};

    std::vector<wxMenuItem*> items = FindSlotItems( *menuBar, aSlot );

    if( !items.empty() )
        items[0]->GetMenu()->UpdateUI( frame->GetEventHandler() );

    return items;
}


void KEY_SEQUENCE_CONTROLLER::runSlot( const std::string& aSlot )
{
    std::vector<wxMenuItem*> items = slotItems( aSlot );

    if( items.empty() || ( items.size() == 1 && !items[0]->IsEnabled() ) )
        return;

    if( items.size() == 1 && !items[0]->IsSubMenu() )
    {
        items[0]->GetMenu()->SendEvent( items[0]->GetId() );
        return; // the frame may be gone, and this with it
    }

    std::unique_ptr<ACTION_MENU> menu;

    if( items.size() == 1 )
    {
        if( ACTION_MENU* submenu = dynamic_cast<ACTION_MENU*>( items[0]->GetSubMenu() ) )
            menu.reset( submenu->Clone() );
    }
    else
    {
        menu = std::make_unique<ACTION_MENU>(
                false, dynamic_cast<TOOL_INTERACTIVE*>( m_toolManager->FindTool( "common.SuiteControl" ) ) );
        menu->AppendCopiesOf( items );
    }

    if( menu )
        popUpMenu( *menu );
}


void KEY_SEQUENCE_CONTROLLER::popUpMenu( ACTION_MENU& aMenu )
{
    if( wxWindow* frame = dynamic_cast<wxWindow*>( m_toolManager->GetToolHolder() ) )
        frame->PopupMenu( &aMenu, frame->ScreenToClient( KIPLATFORM::UI::GetMousePosition() ) );
}


void KEY_SEQUENCE_CONTROLLER::typeLetter( wxUniChar aLetter )
{
    if( !m_engine.IsPending() )
        return;

    KEY_SEQUENCE_RESULT result = m_engine.HandleKey( static_cast<int>( aLetter.GetValue() ), false );

    afterEngineChange();
    applyResult( result, static_cast<int>( aLetter.GetValue() ) );
}


void KEY_SEQUENCE_CONTROLLER::afterEngineChange()
{
    m_timer.Stop();

    if( !m_engine.IsPending() )
    {
        hidePopup();
        restoreStatus();
        return;
    }

    showStatus();

    if( m_popup && m_popup->IsShown() )
    {
        // The engine went down into a submenu: the same window draws it, at once, and no second window opens
        showPopup( *m_engine.PendingNode() );
        return;
    }

    int delay = HintDelayMilliseconds();

    m_timerToken = m_engine.Token();

    if( delay <= 0 )
    {
        // At once, but not from inside the key's own dispatch: the menu is a modal loop
        unsigned token = m_timerToken;

        CallAfter(
                [this, token]()
                {
                    onHintDue( token );
                } );
    }
    else
    {
        m_timer.StartOnce( delay );
    }
}


void KEY_SEQUENCE_CONTROLLER::onTimer( wxTimerEvent& )
{
    onHintDue( m_timerToken );
}


void KEY_SEQUENCE_CONTROLLER::onHintDue( unsigned aToken )
{
    if( UsesPopupWindow() )
    {
        // The engine stays pending: it keeps reading the keys, and the window is only a picture of its node
        if( m_engine.IsPending() && aToken == m_engine.Token() )
        {
            wxLogTrace( kicadTraceKeySequence, wxS( "hint popup shown for %s" ), m_engine.PendingNode()->m_label );
            showPopup( *m_engine.PendingNode() );
        }

        return;
    }

    KEY_SEQUENCE_RESULT result = m_engine.HintTimerFired( aToken );

    if( result.m_outcome != KEY_SEQUENCE_RESULT::OUTCOME::SHOW_NODE )
        return;

    wxLogTrace( kicadTraceKeySequence, wxS( "hint shown for %s" ), result.m_node->m_label );
    restoreStatus();
    showHint( *result.m_node );
}


void KEY_SEQUENCE_CONTROLLER::showStatus()
{
    if( TOOLS_HOLDER* holder = m_toolManager->GetToolHolder() )
    {
        holder->DisplayToolMsg( m_engine.KeysTyped() );
        m_isStatusShown = true;
    }
}


void KEY_SEQUENCE_CONTROLLER::restoreStatus()
{
    if( !m_isStatusShown )
        return;

    m_isStatusShown = false;

    if( TOOLS_HOLDER* holder = m_toolManager->GetToolHolder() )
        holder->RestoreToolMsg();
}


void KEY_SEQUENCE_CONTROLLER::showHint( const MENU_DEF& aNode )
{
    TOOLS_HOLDER* holder = m_toolManager->GetToolHolder();
    wxWindow*     frame = dynamic_cast<wxWindow*>( holder );
    // The tool that takes the roots, which every frame with key sequences has, canvas or none (#901)
    TOOL_INTERACTIVE* tool = dynamic_cast<TOOL_INTERACTIVE*>( m_toolManager->FindTool( "common.SuiteControl" ) );

    if( !frame || !tool )
        return;

    // The same builder as the menu bar's makes the menu, so its mnemonics are the sequence's keys. On macOS the letters
    // are shown beside the entries, because its popups have no mnemonics.
    MENU_DEF hinted = aNode;

#ifdef __WXMAC__
    hinted = MENU_DEF::WithLetterHints( aNode );
#endif

    // A slot shows what the menu bar has there; an empty one adds nothing
    MENU_SLOT_FILLER fillSlot = [this]( const std::string& aSlot, const MENU_DEF&, ACTION_MENU& aParent )
    {
        aParent.AppendCopiesOf( slotItems( aSlot ) );
        return true;
    };

    std::unique_ptr<ACTION_MENU> menu( BuildActionMenu( hinted, tool, fillSlot ) );

    popUpMenu( *menu );
}


void KEY_SEQUENCE_CONTROLLER::showPopup( const MENU_DEF& aNode )
{
    wxWindow* frame = dynamic_cast<wxWindow*>( m_toolManager->GetToolHolder() );

    if( !frame )
        return;

    if( !m_popup )
    {
        m_popup = new KEY_SEQUENCE_POPUP( frame );
        m_popup->SetClickHandler(
                [this]( wxUniChar aLetter )
                {
                    // Not from inside the popup's own mouse event: running the action may close the window
                    CallAfter(
                            [this, aLetter]()
                            {
                                typeLetter( aLetter );
                            } );
                } );
    }

    if( !m_isFrameBound )
    {
        // Losing the focus to another application abandons the sequence, so no window is left over the desktop
        frame->Bind( wxEVT_ACTIVATE, &KEY_SEQUENCE_CONTROLLER::onFrameActivate, this );
        m_isFrameBound = true;
    }

    TOOL_MANAGER* toolManager = m_toolManager;

    auto hotkeyText = [toolManager]( const TOOL_ACTION& aAction ) -> wxString
    {
        int hotkey = toolManager->GetHotKey( aAction );

        // The key's own name, not a menu accelerator: on macOS AddHotkeyName() writes Cmd as Ctrl so that native menus
        // draw the command glyph, and the popup draws its text itself
        return hotkey ? KeyNameFromKeyCode( hotkey ) : wxString();
    };

    auto slotRow = [this]( const MENU_DEF& aSlot ) -> std::optional<KEY_SEQUENCE_ROW>
    {
        std::vector<wxMenuItem*> items = slotItems( aSlot.m_slot );

        if( items.empty() )
            return std::nullopt;

        // Several items open as a menu named by the slot
        KEY_SEQUENCE_ROW row;
        const bool       isOneItem = items.size() == 1;

        row.m_label = StripMnemonicMarkers( isOneItem ? items[0]->GetItemLabel() : aSlot.m_label );
        row.m_isSubmenu = !isOneItem || items[0]->IsSubMenu();
        row.m_isEnabled = !isOneItem || items[0]->IsEnabled();
        return row;
    };

    m_popup->ShowRows( StripMnemonicMarkers( aNode.m_label ), BuildKeySequenceRows( aNode, hotkeyText, slotRow ),
                       KIPLATFORM::UI::GetMousePosition() );
}


void KEY_SEQUENCE_CONTROLLER::hidePopup()
{
    if( m_popup )
        m_popup->HidePopup();
}


void KEY_SEQUENCE_CONTROLLER::onFrameActivate( wxActivateEvent& aEvent )
{
    aEvent.Skip();

    if( !aEvent.GetActive() && m_engine.IsPending() )
        Cancel();
}
