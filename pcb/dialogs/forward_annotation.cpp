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

#include "forward_annotation.h"

#include <board.h>
#include <dialogs/dialog_change_order.h>
#include <eco/eco_change_order.h>
#include <footprint.h>
#include <netlist_reader/board_netlist_updater.h>
#include <netlist_reader/pcb_netlist.h>
#include <pcb_edit_frame.h>
#include <tools/pcb_selection_tool.h>
#include <project.h>
#include <reporter.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <view/view_controls.h>
#include <wx/intl.h>


namespace
{
/// The options the old Update PCB dialog opened with: footprints are replaced and fields updated, nothing else.
void configureUpdater( BOARD_NETLIST_UPDATER& aUpdater, bool aIsDryRun )
{
    aUpdater.SetIsDryRun( aIsDryRun );
    aUpdater.SetWillDrag( !aIsDryRun );
    aUpdater.SetLookupByTimestamp( true );
    aUpdater.SetDeleteUnusedFootprints( false );
    aUpdater.SetReplaceFootprints( true );
    aUpdater.SetTransferGroups( false );
    aUpdater.SetApplyDesignBlockLayouts( false );
    aUpdater.SetOverrideLocks( false );
    aUpdater.SetUpdateFields( true );
    aUpdater.SetRemoveExtraFields( false );
}
} // namespace


void ShowForwardChangeOrder( PCB_EDIT_FRAME* aFrame, NETLIST& aNetlist )
{
    aNetlist.SortByReference();
    aNetlist.SetFindByTimeStamp( true );
    aNetlist.SetReplaceFootprints( true );

    auto buildOrder = [aFrame, &aNetlist]() -> ECO_CHANGE_ORDER
    {
        ECO_CHANGE_ORDER      order;
        BOARD_NETLIST_UPDATER updater( aFrame, aFrame->GetBoard() );
        updater.SetReporter( &NULL_REPORTER::GetInstance() );
        configureUpdater( updater, true );
        updater.SetChangeOrder( &order );
        updater.UpdateNetlist( aNetlist );
        return order;
    };

    bool isDragWanted = false;

    DIALOG_CHANGE_ORDER::CALLBACKS callbacks;
    callbacks.m_rebuild = buildOrder;

    callbacks.m_apply = [aFrame, &aNetlist, &isDragWanted]( ECO_CHANGE_ORDER& aOrder )
    {
        aFrame->GetToolManager()->DeactivateTool();
        aFrame->GetToolManager()->RunAction( ACTIONS::selectionClear );

        BOARD_NETLIST_UPDATER updater( aFrame, aFrame->GetBoard() );
        updater.SetReporter( &NULL_REPORTER::GetInstance() );
        configureUpdater( updater, false );
        updater.SetChangeOrder( &aOrder );
        updater.UpdateNetlist( aNetlist );

        aFrame->OnNetlistChanged( updater, &isDragWanted );
    };

    callbacks.m_crossProbe = [aFrame]( const ECO_CHANGE& aChange )
    {
        wxString reference = aChange.GetReference();

        if( FOOTPRINT* footprint = aFrame->GetBoard()->FindFootprintByReference( reference ) )
            aFrame->FocusOnItem( static_cast<BOARD_ITEM*>( footprint ) );
    };

    callbacks.m_logPath =
            aFrame->Prj().GetProjectPath()
            + ECO_CHANGE_ORDER::GetLogFileName( aFrame->Prj().GetProjectName(), false, wxDateTime::Now() );
    callbacks.m_reportName = aFrame->Prj().GetProjectName() + wxS( " PCB ECO.txt" );

    DIALOG_CHANGE_ORDER dialog( aFrame, _( "Engineering Change Order" ), buildOrder(), callbacks );
    dialog.ShowModal();

    // New footprints are put down for the user to place, as the old dialog did on closing
    if( isDragWanted )
    {
        PCB_SELECTION_TOOL* selectionTool = aFrame->GetToolManager()->GetTool<PCB_SELECTION_TOOL>();
        PCB_SELECTION&      selection = selectionTool->GetSelection();

        // Reference point (0,0) where the new footprints were spread, so the move tool knows where they are
        if( selection.Size() > 0 )
            selection.SetReferencePoint( VECTOR2I( 0, 0 ) );

        KIGFX::VIEW_CONTROLS* controls = aFrame->GetCanvas()->GetViewControls();
        controls->SetCursorPosition( controls->GetMousePosition() );
        aFrame->GetToolManager()->RunAction( PCB_ACTIONS::move );
    }
}
