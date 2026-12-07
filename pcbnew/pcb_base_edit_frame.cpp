/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014 CERN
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

#include <algorithm>
#include <memory>

// wx/event.h first: its forward declaration is what makes wxEventFilter, which wx/eventfilter.h declares without an
// export macro, an import from the wxWidgets DLL rather than a class defined again here
#include <wx/event.h>
#include <wx/eventfilter.h>
#include <wx/utils.h>

#include <kiface_base.h>
#include <kiplatform/ui.h>
#include <background_jobs_monitor.h>
#include <bitmaps.h>
#include <document_tab_key_routing.h>
#include <tool/action_menu.h>
#include <pcbnew_id.h>
#include <bitmaps.h>
#include <pcb_base_edit_frame.h>
#include <3d_viewer/eda_3d_viewer_frame.h>
#include <tool/tool_manager.h>
#include <tools/live_highlight.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_selection_tool.h>
#include <widgets/panel_selection_filter.h>
#include <widgets/pcb_layer_tab_bar.h>
#include <widgets/pcb_layer_tab_bar_model.h>
#include <drc/drc_violation_overlay.h>
#include <widgets/pcb_drc_run_box.h>
#include <widgets/pcb_heads_up.h>
#include <widgets/pcb_heads_up_model.h>
#include <pgm_base.h>
#include <board.h>
#include <vector>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <tool/action_toolbar.h>
#include <gal/graphics_abstraction_layer.h>
#include <view/view.h>
#include <pcb_painter.h>
#include <pcb_marker.h>
#include <view/view_controls.h>
#include <pcb_draw_panel_gal.h>
#include <math/util.h>
#include <pcb_dimension.h>
#include <pcb_layer_box_selector.h>
#include <footprint.h>
#include <layer_pairs.h>
#include <project.h>
#include <settings/color_settings.h>
#include <settings/settings_manager.h>
#include <widgets/appearance_controls.h>
#include <widgets/pcb_properties_panel.h>
#include <widgets/vertex_editor_pane.h>
#include <dialogs/eda_view_switcher.h>
#include <wildcards_and_files_ext.h>

#include <widgets/kistatusbar.h>
#include <widgets/wx_aui_utils.h>
#include <id.h>


namespace
{
bool s_isPresetSwitcherPending = false;   ///< The layer-preset switcher is scheduled or open.
bool s_isViewportSwitcherPending = false; ///< The viewport switcher is scheduled or open.


bool isViewSwitcherPending( bool aIsViewport )
{
    return aIsViewport ? s_isViewportSwitcherPending : s_isPresetSwitcherPending;
}


/// Drops the echo of the key that opened a view switcher (VIEW_SWITCHER_KEY_ECHO) wherever it is delivered.
class VIEW_SWITCHER_ECHO_FILTER : public wxEventFilter
{
public:
    int FilterEvent( wxEvent& aEvent ) override
    {
        const wxEventType type = aEvent.GetEventType();

        // The switcher's own steps arrive while it is open; the echo comes once it has closed
        if( ( type != wxEVT_CHAR_HOOK && type != wxEVT_KEY_DOWN && type != wxEVT_CHAR ) || !m_echo.IsWatching()
            || s_isPresetSwitcherPending || s_isViewportSwitcherPending )
        {
            return Event_Skip;
        }

        const wxKeyEvent& keyEvent = static_cast<const wxKeyEvent&>( aEvent );
        const int         keyCode = keyEvent.GetKeyCode();
        const bool        isModifierKey =
                keyCode == WXK_CONTROL || keyCode == WXK_RAW_CONTROL || keyCode == WXK_SHIFT || keyCode == WXK_ALT;

        const VIEW_SWITCHER_KEY_ECHO::KIND kind = type == wxEVT_CHAR_HOOK  ? VIEW_SWITCHER_KEY_ECHO::KIND::CHAR_HOOK
                                                  : type == wxEVT_KEY_DOWN ? VIEW_SWITCHER_KEY_ECHO::KIND::KEY_DOWN
                                                                           : VIEW_SWITCHER_KEY_ECHO::KIND::CHAR;

        return m_echo.IsEcho( kind, keyCode, isModifierKey ) ? Event_Processed : Event_Skip;
    }

    VIEW_SWITCHER_KEY_ECHO m_echo;
};


std::unique_ptr<VIEW_SWITCHER_ECHO_FILTER> s_switcherEchoFilter; ///< installed while a frame is open

#ifdef __WXMSW__
// Only Windows echoes the opening key (WM_CHAR is posted again once the switcher closes). On GTK and macOS the filter
// is not installed, so every key event takes the path it took before the filter existed.
int s_switcherEchoFilterUsers = 0; ///< the frames open
#endif


/// Watch for the echo of the key event that has just opened a view switcher.
void watchSwitcherKeyEcho( const wxEvent& aEvent )
{
    // On macOS the Tab switchers open on the key state, from whatever event comes
    if( aEvent.GetEventType() != wxEVT_CHAR && aEvent.GetEventType() != wxEVT_CHAR_HOOK )
        return;

    const wxKeyEvent& keyEvent = static_cast<const wxKeyEvent&>( aEvent );

    if( s_switcherEchoFilter )
        s_switcherEchoFilter->m_echo.Watch( keyEvent.GetKeyCode() );
}
} // namespace


PCB_BASE_EDIT_FRAME::PCB_BASE_EDIT_FRAME( KIWAY* aKiway, wxWindow* aParent, FRAME_T aFrameType, const wxString& aTitle,
                                          const wxPoint& aPos, const wxSize& aSize, long aStyle,
                                          const wxString& aFrameName ) :
        PCB_BASE_FRAME( aKiway, aParent, aFrameType, aTitle, aPos, aSize, aStyle, aFrameName ),
        m_undoRedoBlocked( false ),
        m_selectionFilterPanel( nullptr ),
        m_appearancePanel( nullptr ),
        m_layerTabBar( nullptr ),
        m_headsUp(),
        m_headsUpLookupLayer( UNDEFINED_LAYER ),
        m_isHeadsUpLookupValid( false ),
        m_vertexEditorPane( nullptr ),
        m_tabbedPanel( nullptr )
{
    m_SelLayerBox = nullptr;

#ifdef __WXMSW__
    if( s_switcherEchoFilterUsers++ == 0 )
    {
        s_switcherEchoFilter = std::make_unique<VIEW_SWITCHER_ECHO_FILTER>();
        wxEvtHandler::AddFilter( s_switcherEchoFilter.get() );
    }
#endif

#ifdef __WXMAC__
    Bind( wxEVT_MENU, &PCB_BASE_EDIT_FRAME::onLayerPresetSwitcherMenu, this, ID_LAYER_PRESET_SWITCHER );
#endif

    // Do not register the idle event handler if we are running in headless mode.
    if( !wxApp::GetGUIInstance() )
        return;

    Bind( wxEVT_IDLE,
          [this]( wxIdleEvent& aEvent )
          {
              // Handle cursor adjustments.  While we can get motion and key events through
              // wxWidgets, we can't get modifier-key-up events.
              if( m_toolManager )
              {
                  PCB_SELECTION_TOOL* selTool = m_toolManager->GetTool<PCB_SELECTION_TOOL>();

                  if( selTool )
                      selTool->OnIdle( aEvent );
              }

              UpdateDrcOverlay();

              if( m_liveHighlight )
                  m_liveHighlight->OnIdle();
          } );

    Bind( wxEVT_SYS_COLOUR_CHANGED, wxSysColourChangedEventHandler( PCB_BASE_EDIT_FRAME::onDarkModeToggle ), this );

#ifdef __WXMAC__
    Bind( wxEVT_MENU, &PCB_BASE_EDIT_FRAME::onDocumentTabMenu, this, ID_NEXT_DOCUMENT_TAB, ID_PREVIOUS_DOCUMENT_TAB );
#endif

    Pgm().GetBackgroundJobMonitor().RegisterStatusBar( static_cast<KISTATUSBAR*>( GetStatusBar() ) );
}


PCB_BASE_EDIT_FRAME::~PCB_BASE_EDIT_FRAME()
{
    Unbind( wxEVT_SYS_COLOUR_CHANGED, wxSysColourChangedEventHandler( PCB_BASE_EDIT_FRAME::onDarkModeToggle ), this );

    Pgm().GetBackgroundJobMonitor().UnregisterStatusBar( static_cast<KISTATUSBAR*>( GetStatusBar() ) );
    CloseVertexEditor();
    GetCanvas()->GetView()->Clear();

#ifdef __WXMSW__
    if( --s_switcherEchoFilterUsers == 0 )
    {
        wxEvtHandler::RemoveFilter( s_switcherEchoFilter.get() );
        s_switcherEchoFilter.reset();
    }
#endif
}


void PCB_BASE_EDIT_FRAME::RefreshSelectionFilterPanel()
{
    if( !m_selectionFilterPanel || !GetToolManager() )
        return;

    if( PCB_SELECTION_TOOL* selTool = GetToolManager()->GetTool<PCB_SELECTION_TOOL>() )
        m_selectionFilterPanel->SetCheckboxesFromFilter( selTool->GetFilter() );
}


void PCB_BASE_EDIT_FRAME::doCloseWindow()
{
    SETTINGS_MANAGER* mgr = GetSettingsManager();

    // Close the project if we are standalone, so it gets cleaned up properly
    if( mgr->IsProjectOpen() && Kiface().IsSingle() )
        mgr->UnloadProject( &Prj(), false );
}


bool PCB_BASE_EDIT_FRAME::isFocusInAppearancePanel() const
{
    for( wxWindow* focus = wxWindow::FindFocus(); focus && m_appearancePanel; focus = focus->GetParent() )
    {
        if( focus == m_appearancePanel )
            return true;
    }

    return false;
}


bool PCB_BASE_EDIT_FRAME::OpenViewSwitcher( bool aIsViewport, int aStepKey )
{
    if( isViewSwitcherPending( aIsViewport ) || !m_appearancePanel || !IsActive() )
        return false;

    if( ( aIsViewport ? m_appearancePanel->GetViewportsMRU() : m_appearancePanel->GetLayerPresetsMRU() ).empty() )
        return false;

    // Opened once the handler of the key (or menu command) has returned, so the key is consumed and removed from the
    // queue normally: a modal loop run inside a key hook leaves the key-down queued on Windows, and it is delivered
    // again after the dialog closes, with the modifier up, as a plain key press (` runs Highlight Net, Tab moves the
    // focus). The switcher polls the modifier, so holding and releasing still work, and it counts the opening press as
    // its first step, so a tap that is over by the time it opens still steps.
    bool& isPending = aIsViewport ? s_isViewportSwitcherPending : s_isPresetSwitcherPending;

    isPending = true;

    CallAfter(
            [this, aIsViewport, aStepKey, &isPending]()
            {
                const wxArrayString items =
                        aIsViewport ? m_appearancePanel->GetViewportsMRU() : m_appearancePanel->GetLayerPresetsMRU();
                const wxKeyCode modifier = aIsViewport ? VIEWPORT_SWITCH_KEY : PRESET_SWITCH_KEY;

                EDA_VIEW_SWITCHER switcher( this, items, modifier, aStepKey );

                const int switcherDialogRet = switcher.ShowModal();
                isPending = false;

                if( switcherDialogRet == wxID_OK )
                {
                    int idx = switcher.GetSelection();

                    if( idx >= 0 && idx < (int) items.size() )
                    {
                        if( aIsViewport )
                            m_appearancePanel->ApplyViewport( items[idx] );
                        else
                            m_appearancePanel->ApplyLayerPreset( items[idx] );
                    }
                }
            } );

    return true;
}


void PCB_BASE_EDIT_FRAME::addDocumentTabMenuItems( ACTION_MENU& aParent )
{
#ifdef __WXMAC__
    aParent.Add( _( "Next Tab" ) + wxS( "\tRawCtrl+Tab" ), _( "Switch to the next tab" ), ID_NEXT_DOCUMENT_TAB,
                 BITMAPS::INVALID_BITMAP );
    aParent.Add( _( "Previous Tab" ) + wxS( "\tRawCtrl+Shift+Tab" ), _( "Switch to the previous tab" ),
                 ID_PREVIOUS_DOCUMENT_TAB, BITMAPS::INVALID_BITMAP );
#else
    wxUnusedVar( aParent );
#endif
}


void PCB_BASE_EDIT_FRAME::onDocumentTabMenu( wxCommandEvent& aEvent )
{
    // The Appearance panel keeps the keys while it has the focus, as the char hooks do elsewhere
    if( DocumentTabsOwnTabKey( ownsDocumentTabKeys(), isFocusInAppearancePanel() ) )
        stepDocumentTab( aEvent.GetId() == ID_NEXT_DOCUMENT_TAB );
}


bool PCB_BASE_EDIT_FRAME::TryBefore( wxEvent& aEvent )
{
    // Ctrl+` (the physical Control key on macOS) opens the layer-preset switcher and cycles it while the modifier is
    // held, from any frame, whatever the document tabs and the Appearance panel's focus. The event carries the
    // modifier, so unlike Ctrl+Tab below no key-state query decides whether it applies.
    if( ( aEvent.GetEventType() == wxEVT_CHAR || aEvent.GetEventType() == wxEVT_CHAR_HOOK )
        && IsLayerPresetSwitcherKey( static_cast<wxKeyEvent&>( aEvent ) ) )
    {
        if( OpenViewSwitcher( false, PRESET_SWITCHER_STEP_KEY ) )
        {
            watchSwitcherKeyEcho( aEvent );
            return true;
        }

        // A repeat of the key before the switcher has opened is consumed with it
        if( isViewSwitcherPending( false ) )
            return true;

        return PCB_BASE_FRAME::TryBefore( aEvent );
    }

    // wxWidgets generates no key events for the tab key when the ctrl key is held down.  One
    // way around this is to look at all events and inspect the keyboard state of the tab key.
    // However, this runs into issues on some linux VMs where querying the keyboard state is
    // very slow.  Fortunately we only use ctrl-tab on Mac, so we implement this lovely hack:
#ifdef __WXMAC__
    if( wxGetKeyState( WXK_TAB ) )
#else
    if( ( aEvent.GetEventType() == wxEVT_CHAR || aEvent.GetEventType() == wxEVT_CHAR_HOOK )
            && static_cast<wxKeyEvent&>( aEvent ).GetKeyCode() == WXK_TAB )
#endif
    {
        // Ctrl+Tab and Ctrl+Shift+Tab belong to the document (or footprint) tabs in a frame that has them, whatever the
        // frame's active state or the timing of the key-state query: only the Appearance panel keeps them, for its
        // layer-preset cycle. The tabs' own key hooks run after this, so leave the event alone for them. Frames
        // without tabs keep the layer-preset and viewport switchers as before.
        if( DocumentTabsOwnTabKey( ownsDocumentTabKeys(), isFocusInAppearancePanel() )
            && wxGetKeyState( PRESET_SWITCH_KEY ) )
        {
            return PCB_BASE_FRAME::TryBefore( aEvent );
        }

        if( !isViewSwitcherPending( false ) && wxGetKeyState( PRESET_SWITCH_KEY ) )
        {
            if( OpenViewSwitcher( false, WXK_TAB ) )
            {
                watchSwitcherKeyEcho( aEvent );
                return true;
            }
        }
        else if( !isViewSwitcherPending( true ) && wxGetKeyState( VIEWPORT_SWITCH_KEY ) )
        {
            if( OpenViewSwitcher( true, WXK_TAB ) )
            {
                watchSwitcherKeyEcho( aEvent );
                return true;
            }
        }
    }

    return PCB_BASE_FRAME::TryBefore( aEvent );
}


EDA_ANGLE PCB_BASE_EDIT_FRAME::GetRotationAngle() const
{
    // Return a default angle (90 degrees) used for rotate operations.
    return ANGLE_90;
}


void PCB_BASE_EDIT_FRAME::ActivateGalCanvas()
{
    PCB_BASE_FRAME::ActivateGalCanvas();

    GetCanvas()->SyncLayersVisibility( m_pcb );
}


void PCB_BASE_EDIT_FRAME::SetBoard( BOARD* aBoard, PROGRESS_REPORTER* aReporter )
{
    bool is_new_board = ( aBoard != m_pcb );

    if( is_new_board )
    {
        if( m_toolManager )
            m_toolManager->ResetTools( TOOL_BASE::MODEL_RELOAD );

        wxCommandEvent e( EDA_EVT_BOARD_CHANGING );
        ProcessEventLocally( e );

        GetCanvas()->GetView()->Clear();
        GetCanvas()->GetView()->InitPreview();
    }

    PCB_BASE_FRAME::SetBoard( aBoard, aReporter );

    GetCanvas()->GetGAL()->SetGridOrigin( VECTOR2D( aBoard->GetDesignSettings().GetGridOrigin() ) );

    if( is_new_board )
    {
        BOARD_DESIGN_SETTINGS& bds = aBoard->GetDesignSettings();
        bds.m_DRCEngine            = std::make_shared<DRC_ENGINE>( aBoard, &bds );
    }

    // update the tool manager with the new board and its view.
    if( m_toolManager )
    {
        GetCanvas()->DisplayBoard( aBoard, aReporter );

        GetCanvas()->UpdateColors();
        m_toolManager->SetEnvironment( aBoard, GetCanvas()->GetView(),
                                       GetCanvas()->GetViewControls(), config(), this );

        if( is_new_board )
            m_toolManager->ResetTools( TOOL_BASE::MODEL_RELOAD );
    }
}


const TOOL_ACTION* PCB_BASE_EDIT_FRAME::drawArcAction( ARC_DRAW_MODE aMode ) const
{
    return &PCB_ACTIONS::DrawArcForMode( aMode );
}


void PCB_BASE_EDIT_FRAME::unitsChangeRefresh()
{
    PCB_BASE_FRAME::unitsChangeRefresh();

    if( BOARD* board = GetBoard() )
    {
        board->UpdateUserUnits( board, GetCanvas()->GetView() );
        m_toolManager->PostEvent( EVENTS::SelectedItemsModified );
    }

    ReCreateAuxiliaryToolbar();
    UpdateProperties();
}


void PCB_BASE_EDIT_FRAME::SetGridVisibility( bool aVisible )
{
    PCB_BASE_FRAME::SetGridVisibility( aVisible );

    // Update the grid checkbox in the layer widget
    if( m_appearancePanel )
        m_appearancePanel->SetObjectVisible( LAYER_GRID, aVisible );
}


void PCB_BASE_EDIT_FRAME::SetObjectVisible( GAL_LAYER_ID aLayer, bool aVisible )
{
    if( m_appearancePanel )
        m_appearancePanel->SetObjectVisible( aLayer, aVisible );
}


COLOR_SETTINGS* PCB_BASE_EDIT_FRAME::GetColorSettings( bool aForceRefresh [[maybe_unused]] ) const
{
    PCBNEW_SETTINGS* cfg = GetPcbNewSettings();
    return ::GetColorSettings( cfg ? cfg->m_ColorTheme : DEFAULT_THEME );
}


void PCB_BASE_EDIT_FRAME::CreateLayerTabBar( int aDockLayer )
{
    wxCHECK( m_appearancePanel && !m_layerTabBar, /* void */ );

    m_layerTabBar = new PCB_LAYER_TAB_BAR( this );
    m_appearancePanel->SetLayerTabBar( m_layerTabBar );

    const wxSize best = m_layerTabBar->GetBestSize();

    m_auimgr.AddPane( m_layerTabBar, EDA_PANE().HToolbar().Name( LayerTabBarPaneName() )
                      .Bottom().Layer( aDockLayer )
                      .MinSize( best ).BestSize( best ).Hide() );
}


void PCB_BASE_EDIT_FRAME::ApplyLayerTabBarSetting( bool aUpdate )
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( !m_layerTabBar || !settings )
        return;

    const bool isShown = ::IsLayerTabBarShown( settings->m_LayerTabBarMode );

    m_auimgr.GetPane( LayerTabBarPaneName() ).Show( isShown );

    if( aUpdate )
        m_auimgr.Update();
}


bool PCB_BASE_EDIT_FRAME::IsLayerTabBarShown()
{
    return m_layerTabBar && m_auimgr.GetPane( LayerTabBarPaneName() ).IsShown();
}


void PCB_BASE_EDIT_FRAME::RefreshLayerTabBar()
{
    if( m_layerTabBar )
        m_layerTabBar->OnLayerStateChanged();
}


void PCB_BASE_EDIT_FRAME::ToggleLayerTabBar()
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( !settings )
        return;

    settings->m_LayerTabBarMode = ToggledLayerTabBarSetting( settings->m_LayerTabBarMode );
    ApplyLayerTabBarSetting();
}


void PCB_BASE_EDIT_FRAME::CreateHeadsUp()
{
    wxCHECK( GetCanvas() && !m_headsUp, /* void */ );

    m_headsUp = std::make_unique<PCB_HEADS_UP>();
    GetCanvas()->SetPersistentItem( m_headsUp.get() );

    // Board Insight's hover mode is a second display of the same class, drawn at the cursor; it reads
    // the same state through buildHeadsUpState() and says what BuildHoverLines() makes of it
    m_hoverBox = std::make_unique<PCB_HEADS_UP>();
    GetCanvas()->AddPersistentItem( m_hoverBox.get() );

    m_hoverTimer.SetOwner( this );
    Bind(
            wxEVT_TIMER,
            [this]( wxTimerEvent& )
            {
                ShowHoverNow();
            },
            m_hoverTimer.GetId() );

    // A move of the pointer takes the box away and starts the wait again; so does anything else the user does
    // over the canvas. The handlers leave the event for the canvas's own.
    GetCanvas()->Bind( wxEVT_MOTION,
                       [this]( wxMouseEvent& aEvent )
                       {
                           aEvent.Skip();

                           // The first motion after the window is activated, shown or resized only teaches the
                           // position: the system sends one when a window appears under a pointer that has not moved
                           if( m_isHoverLearningPointer )
                           {
                               m_isHoverLearningPointer = false;
                               m_hoverRestPointer = aEvent.GetPosition();
                               return;
                           }

                           if( !m_hoverRestPointer || aEvent.GetPosition() != *m_hoverRestPointer )
                           {
                               m_hoverRestPointer = aEvent.GetPosition();
                               HideHover();
                               StartHoverWait();
                           }
                       } );

    auto hideOnMouse = [this]( wxMouseEvent& aEvent )
    {
        aEvent.Skip();
        HideHover();
    };

    GetCanvas()->Bind( wxEVT_LEFT_DOWN, hideOnMouse );
    GetCanvas()->Bind( wxEVT_MIDDLE_DOWN, hideOnMouse );
    GetCanvas()->Bind( wxEVT_RIGHT_DOWN, hideOnMouse );
    GetCanvas()->Bind( wxEVT_MOUSEWHEEL, hideOnMouse );

    GetCanvas()->Bind( wxEVT_KEY_DOWN,
                       [this]( wxKeyEvent& aEvent )
                       {
                           aEvent.Skip();
                           HideHover();
                       } );

    auto forgetPointer = [this]( wxEvent& aEvent )
    {
        aEvent.Skip();
        m_isHoverLearningPointer = true;
    };

    GetCanvas()->Bind( wxEVT_SIZE, forgetPointer );
    Bind( wxEVT_SHOW, forgetPointer );

    GetCanvas()->Bind( wxEVT_LEAVE_WINDOW,
                       [this]( wxMouseEvent& aEvent )
                       {
                           aEvent.Skip();
                           m_hoverRestPointer.reset();
                           m_isHoverLearningPointer = true;
                           m_hoverTimer.Stop();
                           HideHover();
                       } );

    CreateDrcOverlay();

    if( GetFrameType() == FRAME_PCB_EDITOR )
        m_liveHighlight = std::make_unique<LIVE_HIGHLIGHT>( this );

    m_drcRunBox = std::make_unique<PCB_DRC_RUN_BOX>();
    GetCanvas()->AddPersistentItem( m_drcRunBox.get() );
}


bool PCB_BASE_EDIT_FRAME::IsHoverShown() const
{
    return m_hoverBox && m_hoverBox->IsShown();
}


void PCB_BASE_EDIT_FRAME::HideHover()
{
    m_hoverTimer.Stop();

    if( m_hoverBox && m_hoverBox->SetShown( false ) && !IsClosing() && GetCanvas() )
    {
        GetCanvas()->GetView()->Update( m_hoverBox.get(), KIGFX::ALL );
        GetCanvas()->Refresh();
    }
}


void PCB_BASE_EDIT_FRAME::StartHoverWait()
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( settings && settings->m_IsHoverOn && !IsClosing() )
    {
        m_hoverTimer.StartOnce(
                std::clamp( settings->m_HoverDelayMilliseconds, HOVER_MINIMUM_DELAY_MS, HOVER_MAXIMUM_DELAY_MS ) );
    }
}


void PCB_BASE_EDIT_FRAME::ShowHoverNow()
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( !m_hoverBox || !settings || !settings->m_IsHoverOn || IsClosing() || !GetBoard() || !GetScreen() )
        return;

    // Not while a tool has an interactive action going (routing, moving, dragging, drawing), or a button is down
    if( !ToolStackIsEmpty() || m_headsUpRoute || m_headsUpMove )
        return;

    const wxMouseState mouse = wxGetMouseState();

    if( mouse.LeftIsDown() || mouse.MiddleIsDown() || mouse.RightIsDown() )
        return;

    // Not before the canvas has seen the pointer move: the cursor position is not known yet
    if( !MayShowHover( m_hoverRestPointer, GetCanvas()->ScreenToClient( mouse.GetPosition() ),
                       GetCanvas()->GetClientRect() ) )
    {
        return;
    }

    KIGFX::VIEW* view = GetCanvas()->GetView();

    const HEADS_UP_STATE state = buildHeadsUpState();
    const VECTOR2D       cursor = GetCanvas()->GetViewControls()->GetCursorPosition();

    const std::vector<HEADS_UP_LINE> lines = BuildHoverLines( state, HoverDetailsFor( *GetBoard(), state.item ) );

    if( lines.empty() )
        return;

    bool isChanged = m_hoverBox->SetLines( lines, state.layerColor );

    const int percent =
            std::clamp( settings->m_HoverOpacityPercent, HOVER_MINIMUM_OPACITY_PERCENT, HOVER_MAXIMUM_OPACITY_PERCENT );

    isChanged |= m_hoverBox->SetOpacity( percent / 100.0 );

    if( COLOR_SETTINGS* theme = GetColorSettings() )
        isChanged |= m_hoverBox->SetBackground( theme->GetColor( LAYER_PCB_BACKGROUND ) );

    isChanged |= m_hoverBox->SetFollowing( true, cursor );
    isChanged |= m_hoverBox->SetShown( true );

    if( isChanged )
    {
        view->Update( m_hoverBox.get(), KIGFX::ALL );
        GetCanvas()->Refresh();
    }
}


void PCB_BASE_EDIT_FRAME::CreateDrcOverlay()
{
    wxCHECK( GetCanvas() && !m_drcOverlay, /* void */ );

    m_drcOverlay = std::make_unique<DRC_VIOLATION_OVERLAY>();
    GetCanvas()->AddPersistentItem( m_drcOverlay.get() );
}


const DRC_VIOLATION_INDEX* PCB_BASE_EDIT_FRAME::GetDrcViolationIndex() const
{
    return m_drcOverlay ? &m_drcOverlay->Index() : nullptr;
}


void PCB_BASE_EDIT_FRAME::UpdateDrcOverlay()
{
    if( !m_drcOverlay || IsClosing() || !GetCanvas() || !GetCanvas()->GetView() )
        return;

    KIGFX::VIEW*                view = GetCanvas()->GetView();
    KIGFX::PCB_RENDER_SETTINGS* settings =
            static_cast<KIGFX::PCB_RENDER_SETTINGS*>( view->GetPainter()->GetSettings() );
    const BOARD* board = GetBoard();

    const bool isVisible = board && board->IsElementVisible( LAYER_DRC_ERROR );

    if( !m_drcOverlay->Refresh( board, isVisible, GetUserUnits(), settings->GetDrcViolationColor(),
                                settings->GetBackgroundColor() ) )
    {
        return;
    }

    // The objects whose color changes: those that joined the set or left it
    std::vector<KIID> recolored;

    for( const KIID& id : settings->GetDrcViolators() )
    {
        if( !m_drcOverlay->Violators().contains( id ) )
            recolored.push_back( id );
    }

    for( const KIID& id : m_drcOverlay->Violators() )
    {
        if( !settings->GetDrcViolators().contains( id ) )
            recolored.push_back( id );
    }

    settings->SetDrcViolators( m_drcOverlay->Violators(), m_drcOverlay->ShownIds() );

    // A violator is drawn in the DRC color by its own id alone, so only the objects that joined or left the set are
    // recolored; recoloring every object of a large board takes most of a second.  A new DRC color recolors them all.
    const bool isColorChanged = !m_isDrcOverlayColorSet || m_drcOverlayColor != settings->GetDrcViolationColor();

    m_drcOverlayColor = settings->GetDrcViolationColor();
    m_isDrcOverlayColorSet = true;

    if( isColorChanged )
    {
        view->UpdateAllLayersColor();
    }
    else if( board )
    {
        for( const KIID& id : recolored )
        {
            if( BOARD_ITEM* item = board->ResolveItem( id, true ) )
                view->Update( item, KIGFX::COLOR );
        }
    }

    if( board )
    {
        for( PCB_MARKER* marker : board->Markers() )
            view->Update( marker, KIGFX::REPAINT );
    }

    view->MarkTargetDirty( KIGFX::TARGET_NONCACHED );
    view->Update( m_drcOverlay.get(), KIGFX::REPAINT );
    GetCanvas()->Refresh();
}


void PCB_BASE_EDIT_FRAME::ApplyHeadsUpSetting()
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( !m_headsUp || !settings )
        return;

    const bool isShown = ::IsHeadsUpShown( settings->m_HeadsUpMode );

    m_headsUp->SetShown( isShown );
    m_isHeadsUpLookupValid = false;

    UpdateHeadsUp();
    GetCanvas()->GetView()->Update( m_headsUp.get() );
    GetCanvas()->Refresh();
}


bool PCB_BASE_EDIT_FRAME::IsHeadsUpShown() const
{
    return m_headsUp && m_headsUp->IsShown();
}


bool PCB_BASE_EDIT_FRAME::IsHeadsUpFollowing() const
{
    PCB_VIEWERS_SETTINGS_BASE* settings = const_cast<PCB_BASE_EDIT_FRAME*>( this )->GetViewerSettingsBase();

    return settings && settings->m_IsHeadsUpFollowingCursor;
}


void PCB_BASE_EDIT_FRAME::ToggleHeadsUp()
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( !settings )
        return;

    settings->m_HeadsUpMode = ToggledHeadsUpSetting( settings->m_HeadsUpMode );
    ApplyHeadsUpSetting();
}


void PCB_BASE_EDIT_FRAME::ToggleHeadsUpFollow()
{
    PCB_VIEWERS_SETTINGS_BASE* settings = GetViewerSettingsBase();

    if( !settings )
        return;

    settings->m_IsHeadsUpFollowingCursor = !settings->m_IsHeadsUpFollowingCursor;
    UpdateHeadsUp();
}


void PCB_BASE_EDIT_FRAME::SetHeadsUpRoute( const std::optional<HEADS_UP_ROUTE>& aRoute )
{
    if( aRoute == m_headsUpRoute )
        return;

    m_headsUpRoute = aRoute;
    UpdateHeadsUp();
}


std::optional<MOVE_HAND_OVER> PCB_BASE_EDIT_FRAME::TakeMoveHandOver()
{
    std::optional<MOVE_HAND_OVER> handOver = m_moveHandOver;
    m_moveHandOver.reset();
    return handOver;
}


void PCB_BASE_EDIT_FRAME::SetHeadsUpMove( const std::optional<HEADS_UP_MOVE>& aMove )
{
    if( aMove == m_headsUpMove )
        return;

    m_headsUpMove = aMove;
    UpdateHeadsUp();
}


void PCB_BASE_EDIT_FRAME::SetHeadsUpMeasure( const std::optional<HEADS_UP_MEASURE>& aMeasure )
{
    if( aMeasure == m_headsUpMeasure )
        return;

    m_headsUpMeasure = aMeasure;
    UpdateHeadsUp();
}


void PCB_BASE_EDIT_FRAME::UpdateStatusBar()
{
    PCB_BASE_FRAME::UpdateStatusBar();
    UpdateHeadsUp();
}


void PCB_BASE_EDIT_FRAME::UpdateHeadsUp()
{
    if( !m_headsUp || !m_headsUp->IsShown() || IsClosing() || !GetBoard() || !GetScreen() )
        return;

    KIGFX::VIEW_CONTROLS* controls = GetCanvas()->GetViewControls();
    KIGFX::VIEW*          view = GetCanvas()->GetView();

    const VECTOR2D cursor = controls->GetCursorPosition();

    HEADS_UP_STATE state = buildHeadsUpState();

    COLOR_SETTINGS* theme = GetColorSettings();

    bool isChanged = m_headsUp->SetState( state );

    if( theme )
        isChanged |= m_headsUp->SetBackground( theme->GetColor( LAYER_PCB_BACKGROUND ) );

    isChanged |= m_headsUp->SetFollowing( IsHeadsUpFollowing(), cursor );

    // The cursor and the view's overlay are redrawn on every move already; this only says the item changed
    if( isChanged )
        view->Update( m_headsUp.get(), KIGFX::REPAINT );
}


HEADS_UP_STATE PCB_BASE_EDIT_FRAME::buildHeadsUpState()
{
    KIGFX::VIEW_CONTROLS* controls = GetCanvas()->GetViewControls();
    KIGFX::VIEW*          view = GetCanvas()->GetView();

    const VECTOR2D     cursor = controls->GetCursorPosition();
    const PCB_LAYER_ID activeLayer = GetActiveLayer();

    HEADS_UP_STATE state;

    state.units = GetUserUnits();

    state.cursor =
            VECTOR2D( m_originTransforms.ToDisplayAbsX( cursor.x ), m_originTransforms.ToDisplayAbsY( cursor.y ) );

    const VECTOR2D delta = HeadsUpDelta( cursor, *GetScreen() );
    state.delta = VECTOR2D( m_originTransforms.ToDisplayRelX( delta.x ), m_originTransforms.ToDisplayRelY( delta.y ) );

    state.layerName = GetBoard()->GetLayerName( activeLayer );

    COLOR_SETTINGS* theme = GetColorSettings();

    if( theme )
        state.layerColor = theme->GetColor( activeLayer );

    const VECTOR2D grid = GetCanvas()->GetGAL()->GetGridSize();

    state.gridX = grid.x;
    state.gridY = grid.y;
    state.isSnapEnabled = GetCanvas()->GetGAL()->GetGridSnapping();

    // One look at what is under the cursor per move of the cursor, or per change of the layer that ranks it
    if( !m_isHeadsUpLookupValid || cursor != m_headsUpLookupPosition || activeLayer != m_headsUpLookupLayer )
    {
        m_headsUpItem = FindHeadsUpItem( *view, VECTOR2I( KiROUND( cursor.x ), KiROUND( cursor.y ) ),
                                         KiROUND( view->ToWorld( 2.0 ) ), activeLayer );
        m_headsUpLookupPosition = cursor;
        m_headsUpLookupLayer = activeLayer;
        m_isHeadsUpLookupValid = true;
    }

    state.item = m_headsUpItem;

    if( const DRC_VIOLATION_INDEX* violations = GetDrcViolationIndex() )
    {
        bool isOverViolation = false;

        for( const KIID& id : state.item.violationIds )
            isOverViolation |= violations->HasViolations( id );

        // The index holds marker pointers, so bring it up to date before reading them; that costs a pass over the
        // markers, which is paid only over an object that has violations
        if( isOverViolation )
            UpdateDrcOverlay();

        state.violationLines = HeadsUpViolationLines( *violations, *GetBoard(), state.item, state.units );
    }

    state.route = m_headsUpRoute;
    state.move = m_headsUpMove;
    state.measure = m_headsUpMeasure;

    // The net a highlight holds on to, worked out once per highlight and per edit of the board
    const auto* paintSettings = dynamic_cast<const KIGFX::PCB_RENDER_SETTINGS*>( view->GetPainter()->GetSettings() );
    int         highlightedNet = -1;

    if( paintSettings && paintSettings->IsHighlightEnabled() && paintSettings->GetHighlightNetCodes().size() == 1 )
        highlightedNet = *paintSettings->GetHighlightNetCodes().begin();

    if( highlightedNet != m_headsUpHighlightNetCode || !m_isHeadsUpHighlightValid )
    {
        m_headsUpHighlight = highlightedNet >= 0 ? HeadsUpHighlight( *GetBoard(), highlightedNet ) : std::nullopt;
        m_headsUpHighlightNetCode = highlightedNet;
        m_isHeadsUpHighlightValid = true;
    }

    state.highlight = m_headsUpHighlight;

    if( state.move )
    {
        state.move->offset = VECTOR2D( m_originTransforms.ToDisplayRelX( state.move->offset.x ),
                                       m_originTransforms.ToDisplayRelY( state.move->offset.y ) );
    }

    return state;
}


void PCB_BASE_EDIT_FRAME::handleActivateEvent( wxActivateEvent& aEvent )
{
    PCB_BASE_FRAME::handleActivateEvent( aEvent );

    // A frame that was activated or deactivated may have a pointer that moved unseen: learn it from the next motion
    m_isHoverLearningPointer = true;

    if( !aEvent.GetActive() )
    {
        m_hoverRestPointer.reset();
        HideHover();
    }

    // The text in the collapsible pane headers need to be updated
    if( m_appearancePanel )
        m_appearancePanel->RefreshCollapsiblePanes();
}


void PCB_BASE_EDIT_FRAME::onDarkModeToggle( wxSysColourChangedEvent& aEvent )
{
    if( m_appearancePanel )
        m_appearancePanel->OnDarkModeToggle();

    if( EDA_3D_VIEWER_FRAME* our3DViewer = GetOur3DViewerFrame() )
        our3DViewer->OnDarkModeToggle();

    aEvent.Skip();
}


void PCB_BASE_EDIT_FRAME::ToggleProperties()
{
    if( !m_propertiesPanel )
        return;

    bool show = !m_propertiesPanel->IsShownOnScreen();

    wxAuiPaneInfo& propertiesPaneInfo = m_auimgr.GetPane( PropertiesPaneName() );
    propertiesPaneInfo.Show( show );

    PCBNEW_SETTINGS* settings = GetPcbNewSettings();

    if( show )
    {
        SetAuiPaneSize( m_auimgr, propertiesPaneInfo,
                        settings->m_AuiPanels.properties_panel_width, -1 );
    }
    else
    {
        settings->m_AuiPanels.properties_panel_width = m_propertiesPanel->GetSize().x;
        m_auimgr.Update();
    }
}


void PCB_BASE_EDIT_FRAME::GetContextualTextVars( BOARD_ITEM* aSourceItem, const wxString& aCrossRef,
                                                 wxArrayString*  aTokens )
{
    BOARD* board = aSourceItem->GetBoard();

    if( !aCrossRef.IsEmpty() )
    {
        for( FOOTPRINT* candidate : board->Footprints() )
        {
            if( candidate->GetReference() == aCrossRef )
            {
                candidate->GetContextualTextVars( aTokens );
                break;
            }
        }
    }
    else
    {
        board->GetContextualTextVars( aTokens );

        if( FOOTPRINT* footprint = aSourceItem->GetParentFootprint() )
            footprint->GetContextualTextVars( aTokens );
    }
}


void PCB_BASE_EDIT_FRAME::configureToolbars()
{
    // Load the toolbar configuration and base controls
    PCB_BASE_FRAME::configureToolbars();

    // Layer selector
    auto layerSelectorFactory =
            [this]( ACTION_TOOLBAR* aToolbar )
            {
                if( !m_SelLayerBox )
                {
                    m_SelLayerBox = new PCB_LAYER_BOX_SELECTOR( aToolbar, ID_ON_LAYER_SELECT );
                    m_SelLayerBox->SetBoardFrame( this );
                }

                m_SelLayerBox->SetToolTip( _( "+/- to switch" ) );
                m_SelLayerBox->Resync();

                aToolbar->Add( m_SelLayerBox );

                // UI update handler for the control
                aToolbar->Bind( wxEVT_UPDATE_UI,
                                [this]( wxUpdateUIEvent& aEvent [[maybe_unused]] )
                                    {
                                        if( m_SelLayerBox->GetCount()
                                            && ( m_SelLayerBox->GetLayerSelection() != GetActiveLayer() ) )
                                        {
                                            m_SelLayerBox->SetLayerSelection( GetActiveLayer() );
                                        }
                                    },
                                m_SelLayerBox->GetId() );

                // Event handler to respond to the user interacting with the control
                aToolbar->Bind( wxEVT_COMBOBOX,
                                [this]( wxCommandEvent& aEvent [[maybe_unused]] )
                                    {
                                        SetActiveLayer( m_SelLayerBox->GetLayerIDSelection() );

                                        if( GetDisplayOptions().m_ContrastModeDisplay != HIGH_CONTRAST_MODE::NORMAL )
                                            GetCanvas()->Refresh();
                                    },
                                m_SelLayerBox->GetId() );
            };

    RegisterCustomToolbarControlFactory( ACTION_TOOLBAR_CONTROLS::layerSelector, layerSelectorFactory );
}


void PCB_BASE_EDIT_FRAME::ClearToolbarControl( int aId )
{
    PCB_BASE_FRAME::ClearToolbarControl( aId );

    switch( aId )
    {
    case ID_ON_LAYER_SELECT: m_SelLayerBox = nullptr; break;
    }
}


void PCB_BASE_EDIT_FRAME::HighlightSelectionFilter( const PCB_SELECTION_FILTER_OPTIONS& aOptions )
{
    PCB_SELECTION_FILTER_EVENT evt( aOptions );
    wxPostEvent( this, evt );
}

wxString PCB_BASE_EDIT_FRAME::VertexEditorPaneName()
{
    return wxS( "VertexEditor" );
}

void PCB_BASE_EDIT_FRAME::OpenVertexEditor( BOARD_ITEM* aItem )
{
    if( !m_vertexEditorPane )
    {
        m_vertexEditorPane = new PCB_VERTEX_EDITOR_PANE( this );

        wxAuiPaneInfo paneInfo = EDA_PANE().Name( VertexEditorPaneName() )
                                       .Float()
                                       .Caption( _( "Edit Vertices" ) )
                                       .PaneBorder( true )
                                       .CloseButton( true )
                                       .DestroyOnClose( true )
                                       .Resizable( true )
                                       .MinSize( FromDIP( wxSize( 260, 200 ) ) )
                                       .BestSize( FromDIP( wxSize( 260, 320 ) ) )
                                       .FloatingSize( FromDIP( wxSize( 320, 360 ) ) );

        m_auimgr.AddPane( m_vertexEditorPane, paneInfo );
        m_auimgr.Update();
    }

    m_vertexEditorPane->SetItem( aItem );
    m_vertexEditorPane->SetFocus();
}

void PCB_BASE_EDIT_FRAME::CloseVertexEditor()
{
    if( m_vertexEditorPane )
        m_vertexEditorPane->ClearItem();
}

void PCB_BASE_EDIT_FRAME::UpdateVertexEditorSelection( BOARD_ITEM* aItem )
{
    if( m_vertexEditorPane )
        m_vertexEditorPane->OnSelectionChanged( aItem );
}

void PCB_BASE_EDIT_FRAME::OnVertexEditorPaneClosed( PCB_VERTEX_EDITOR_PANE* aPane )
{
    if( m_vertexEditorPane == aPane )
        m_vertexEditorPane = nullptr;
}


void PCB_BASE_EDIT_FRAME::addLayerPresetSwitcherMenuItem( ACTION_MENU& aParent )
{
#ifdef __WXMAC__
    aParent.Add( _( "Layer Preset Switcher" ) + wxS( "\tRawCtrl+`" ),
                 _( "Choose a layer preset: ` again while Control is held steps, letting go applies" ),
                 ID_LAYER_PRESET_SWITCHER, BITMAPS::INVALID_BITMAP );
#else
    wxUnusedVar( aParent );
#endif
}


void PCB_BASE_EDIT_FRAME::onLayerPresetSwitcherMenu( wxCommandEvent& aEvent )
{
    wxUnusedVar( aEvent );

    // Control is still held: the switcher's own key handling steps on ` and applies on Control's release
    OpenViewSwitcher( false, PRESET_SWITCHER_STEP_KEY );
}
