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
#include "footprint_3d_preview_panel.h"

#include <wx/sizer.h>

#include <3d_canvas/eda_3d_canvas.h>
#include <3d_viewer/eda_3d_viewer_settings.h>
#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <common_ogl/ogl_attr_list.h>
#include <footprint.h>
#include <footprint_library_adapter.h>
#include <lib_id.h>
#include <lset.h>
#include <project_pcb.h>
#include <settings/settings_manager.h>


FOOTPRINT_3D_PREVIEW_PANEL::FOOTPRINT_3D_PREVIEW_PANEL( KIWAY* aKiway, wxWindow* aParent ) :
        wxPanel( aParent ),
        KIWAY_HOLDER( aKiway, KIWAY_HOLDER::PANEL ),
        m_board( std::make_unique<BOARD>() ),
        m_camera( 2 * RANGE_SCALE_3D ),
        m_canvas( nullptr ),
        m_isShutDown( false )
{
    // The board the chooser's 3D canvas draws on: two copper layers on a 1.6 mm stackup
    m_board->SetProject( &Prj() );

    BOARD_DESIGN_SETTINGS& settings = m_board->GetDesignSettings();
    settings.SetBoardThickness( pcbIUScale.mmToIU( 1.6 ) );
    settings.SetEnabledLayers( LSET::FrontMask() | LSET::BackMask() );

    BOARD_STACKUP& stackup = settings.GetStackupDescriptor();
    stackup.RemoveAll();
    stackup.BuildDefaultStackupList( &settings, 2 );

    m_boardAdapter.SetBoard( m_board.get() );
    m_boardAdapter.m_IsBoardView = false;
    m_boardAdapter.m_IsPreviewer = true; // the models are shown whatever the 3D viewer's own options say
    m_boardAdapter.m_Cfg = GetAppSettings<EDA_3D_VIEWER_SETTINGS>( "3d_viewer" );

    m_canvas = new EDA_3D_CANVAS( this, OGL_ATT_LIST::GetAttributesList( ANTIALIASING_MODE::AA_8X ), m_boardAdapter,
                                  m_camera, PROJECT_PCB::Get3DCacheManager( &Prj() ) );

    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );
    sizer->Add( m_canvas, 1, wxEXPAND );
    SetSizer( sizer );
}


FOOTPRINT_3D_PREVIEW_PANEL::~FOOTPRINT_3D_PREVIEW_PANEL()
{
    Shutdown();

    // The canvas holds references to the board adapter and the camera, which go before wx would destroy it
    delete m_canvas;
    m_canvas = nullptr;
}


void FOOTPRINT_3D_PREVIEW_PANEL::Shutdown()
{
    if( m_isShutDown || !m_canvas )
        return;

    m_isShutDown = true;

    // As the footprint chooser does: the canvas releases its GL context only while it is shown
    m_canvas->Show();

    wxCloseEvent closing;
    m_canvas->OnCloseWindow( closing );
    m_canvas->SetEvtHandlerEnabled( false );
}


bool FOOTPRINT_3D_PREVIEW_PANEL::DisplayFootprint( const LIB_ID& aFootprint )
{
    if( m_isShutDown )
        return false;

    // A background load of models reads the footprints
    m_canvas->StopBgWorker();
    m_board->DeleteAllFootprints();

    FOOTPRINT_LIBRARY_ADAPTER* adapter = PROJECT_PCB::FootprintLibAdapter( &Prj() );
    FOOTPRINT*                 footprint = nullptr;

    try
    {
        // The preview needs this one library, not every library in the tables loaded in the background
        if( !adapter->IsLibraryLoaded( aFootprint.GetLibNickname() ) )
            adapter->LoadOne( aFootprint.GetLibNickname() );

        footprint = adapter->LoadFootprint( aFootprint.GetLibNickname(), aFootprint.GetLibItemName(), false );
    }
    catch( ... )
    {
        footprint = nullptr;
    }

    if( footprint )
        m_board->Add( footprint );

    // Each footprint is seen as the view first shows one, whatever the last was turned or zoomed to
    m_camera.Reset();

    m_canvas->ReloadRequest( m_board.get(), PROJECT_PCB::Get3DCacheManager( &Prj() ) );
    m_canvas->Request_refresh();

    return footprint != nullptr;
}
