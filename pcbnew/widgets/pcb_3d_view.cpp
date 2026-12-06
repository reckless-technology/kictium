/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include "pcb_3d_view.h"

#include <algorithm>

#include <3d_canvas/eda_3d_canvas.h>
#include <3d_viewer/eda_3d_viewer_settings.h>
#include <3d_viewer/tools/eda_3d_actions.h>
#include <3d_viewer/tools/eda_3d_controller.h>
#include <board.h>
#include <footprint.h>
#include <tool/actions.h>
#include <class_draw_panel_gal.h>
#include <common_ogl/ogl_attr_list.h>
#include <pcb_edit_frame.h>
#include <pgm_base.h>
#include <project_pcb.h>
#include <settings/common_settings.h>
#include <settings/settings_manager.h>
#include <tool/tool_dispatcher.h>
#include <tool/tool_manager.h>
#include <widgets/wx_infobar.h>

#include <wx/sizer.h>


PCB_3D_VIEW::PCB_3D_VIEW( wxWindow* aParent, PCB_EDIT_FRAME* aFrame ) :
        wxPanel( aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxNO_BORDER ),
        m_frame( aFrame ),
        m_trackBallCamera( 2 * RANGE_SCALE_3D ),
        m_currentCamera( m_trackBallCamera ),
        m_canvas( nullptr ),
        m_infoBar( nullptr ),
        m_isStale( false )
{
    // Made hidden: the host shows it in place of the 2D canvas
    Hide();

    // The view keeps settings of its own, which start as a copy of the separate viewer's. The viewer changes its
    // color preset when it opens (the legacy flag becomes "follow plot settings"), and the appearance of a view
    // that is already on screen must not change with it.
    m_settings.ResetToDefaults();

    if( EDA_3D_VIEWER_SETTINGS* viewerSettings = GetAppSettings<EDA_3D_VIEWER_SETTINGS>( "3d_viewer" ) )
    {
        m_settings.m_Render = viewerSettings->m_Render;
        m_settings.m_Camera = viewerSettings->m_Camera;
        m_settings.m_Viewer = viewerSettings->m_Viewer;
        m_settings.m_Preview = viewerSettings->m_Preview;
        m_settings.m_UseStackupColors = viewerSettings->m_UseStackupColors;
        m_settings.m_LayerPresets = viewerSettings->m_LayerPresets;
        m_settings.m_CurrentPreset = viewerSettings->m_CurrentPreset;
    }

    EDA_3D_VIEWER_SETTINGS* cfg = &m_settings;
    ANTIALIASING_MODE       aaMode = static_cast<ANTIALIASING_MODE>( cfg->m_Render.opengl_AA_mode );

    m_canvas = new EDA_3D_CANVAS( this, OGL_ATT_LIST::GetAttributesList( aaMode, true ), m_boardAdapter,
                                  m_currentCamera, PROJECT_PCB::Get3DCacheManager( &aFrame->Prj() ) );

    // The canvas reports a failed context or an unsupported OpenGL here. The editor's status bar is not given to it:
    // its fields are the 3D viewer's, not the editor's.
    m_infoBar = new WX_INFOBAR( this );
    m_canvas->SetInfoBar( m_infoBar );

    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );
    sizer->Add( m_infoBar, 0, wxEXPAND );
    sizer->Add( m_canvas, 1, wxEXPAND );
    SetSizer( sizer );

    // The settings the 3D viewer frame applies to its own canvas
    m_boardAdapter.m_MousewheelPanning = Pgm().GetCommonSettings()->m_Input.scroll_modifier_zoom != 0;

    {
        m_boardAdapter.m_Cfg = cfg;

        // As in the viewer: OpenGL first, never the ray tracer, which can take long enough to look like a hang
        cfg->m_Render.engine = RENDER_ENGINE::OPENGL;

        m_canvas->SetAnimationEnabled( cfg->m_Camera.animation_enabled );
        m_canvas->SetMovingSpeedMultiplier( cfg->m_Camera.moving_speed_multiplier );
        m_canvas->SetProjectionMode( cfg->m_Viewer.projection_mode );
    }

    m_canvas->SetVcSettings( EDA_DRAW_PANEL_GAL::GetVcSettings() );

    // A click selects in the editor's board, and the editor cross-probes the schematic as it does for a click on the
    // 2D canvas. The canvas would otherwise mail a frame it is not in.
    m_canvas->SetSelectionHandler(
            [this]( FOOTPRINT* aFootprint )
            {
                selectFootprint( aFootprint );
            } );

    m_boardAdapter.SetBoard( aFrame->GetBoard() );
    m_boardAdapter.InitSettings( nullptr, nullptr );

    m_toolManager = new TOOL_MANAGER;
    m_toolManager->SetEnvironment( aFrame->GetBoard(), nullptr, nullptr, cfg, this );

    m_actions = new EDA_3D_ACTIONS();
    m_toolDispatcher = new TOOL_DISPATCHER( m_toolManager );
    m_canvas->SetEventDispatcher( m_toolDispatcher );

    m_toolManager->RegisterTool( new EDA_3D_CONTROLLER );
    m_toolManager->InitTools();

    if( EDA_3D_CONTROLLER* controller = m_toolManager->GetTool<EDA_3D_CONTROLLER>() )
        controller->SetRotationIncrement( cfg->m_Camera.rotation_increment );

    // The viewer's control tool is always active
    m_toolManager->InvokeTool( "3DViewer.Control" );

    CommonSettingsChanged( 0 );

    // The board is loaded at the first frame, which is drawn once the host shows the view
    m_canvas->ReloadRequest( aFrame->GetBoard(), PROJECT_PCB::Get3DCacheManager( &aFrame->Prj() ) );

    Bind( wxEVT_SHOW, &PCB_3D_VIEW::onShow, this );
}


PCB_3D_VIEW::~PCB_3D_VIEW()
{
    Unbind( wxEVT_SHOW, &PCB_3D_VIEW::onShow, this );

    m_canvas->SetSelectionHandler( {} );

    if( m_toolManager )
        m_toolManager->ShutdownAllTools();

    // Stop dispatching events before the tools and their menus go
    m_canvas->SetEventDispatcher( nullptr );
    delete m_toolDispatcher;
    m_toolDispatcher = nullptr;

    delete m_toolManager;
    m_toolManager = nullptr;

    delete m_actions;
    m_actions = nullptr;

    // The canvas joins its rendering worker and releases its GL context, made current on its own window, which is
    // still shown in this hidden panel. Deleted here, before the adapter and the camera it refers to.
    delete m_canvas;
    m_canvas = nullptr;
}


wxWindow* PCB_3D_VIEW::GetToolCanvas() const
{
    return m_canvas;
}


void PCB_3D_VIEW::CommonSettingsChanged( int aFlags )
{
    TOOLS_HOLDER::CommonSettingsChanged( aFlags );

    m_boardAdapter.m_MousewheelPanning = Pgm().GetCommonSettings()->m_Input.scroll_modifier_zoom != 0;
    m_canvas->SetVcSettings( EDA_DRAW_PANEL_GAL::GetVcSettings() );
}


void PCB_3D_VIEW::ShowPcbEditor()
{
    m_frame->ShowBoard2D();
}


void PCB_3D_VIEW::ReloadBoard()
{
    reload();
}


void PCB_3D_VIEW::SetFocus()
{
    m_canvas->SetFocus();
}


void PCB_3D_VIEW::MarkBoardChanged()
{
    if( IsShownOnScreen() )
    {
        reload();
        return;
    }

    // The first change after the view was hidden also stops the worker the last reload started, which reads the board
    // the editor is changing; later changes cost nothing at all
    if( !m_isStale )
        m_canvas->ReloadRequest();

    m_isStale = true;
}


void PCB_3D_VIEW::SelectionChanged()
{
    if( IsShownOnScreen() )
        m_canvas->Request_refresh();
}


void PCB_3D_VIEW::selectFootprint( FOOTPRINT* aFootprint )
{
    // The canvas names a footprint of the board it last loaded; take only one the editor still has
    if( aFootprint )
    {
        const auto& footprints = m_frame->GetBoard()->Footprints();

        if( std::find( footprints.begin(), footprints.end(), aFootprint ) == footprints.end() )
            aFootprint = nullptr;
    }

    TOOL_MANAGER* editorTools = m_frame->GetToolManager();

    editorTools->RunAction( ACTIONS::selectionClear );

    if( aFootprint )
        editorTools->RunAction<EDA_ITEM*>( ACTIONS::selectItem, aFootprint );

    // The selection tool tells the editor, which reaches SelectionChanged() through Update3DView(); this covers a
    // selection that did not change
    SelectionChanged();
}


void PCB_3D_VIEW::SetBoard( BOARD* aBoard )
{
    m_toolManager->SetEnvironment( aBoard, nullptr, nullptr, m_boardAdapter.m_Cfg, this );

    // At once even while hidden: the adapter must not keep the board that was just deleted
    m_canvas->ReloadRequest( aBoard, PROJECT_PCB::Get3DCacheManager( &m_frame->Prj() ) );
    m_isStale = true;

    if( IsShownOnScreen() )
        reload();
}


void PCB_3D_VIEW::reload()
{
    m_isStale = false;
    m_canvas->ReloadRequest( m_frame->GetBoard(), PROJECT_PCB::Get3DCacheManager( &m_frame->Prj() ) );
    m_canvas->Request_refresh();
}


void PCB_3D_VIEW::onShow( wxShowEvent& aEvent )
{
    aEvent.Skip();

    // A board changed while the 2D canvas was shown is loaded as the view comes back, with the camera as it was
    if( aEvent.IsShown() && m_isStale )
        reload();
    else if( aEvent.IsShown() )
        m_canvas->Request_refresh(); // the selection may have changed while the 2D canvas was shown
}
