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

#include "back_annotation.h"

#include <backannotate.h>
#include <confirm.h>
#include <dialogs/dialog_change_order.h>
#include <eco/eco_change_order.h>
#include <project.h>
#include <reporter.h>
#include <sch_edit_frame.h>
#include <sch_editor_control.h>
#include <schematic.h>
#include <tool/tool_manager.h>

#include <wx/msgdlg.h>
#include <wx/intl.h>


namespace
{
/// Compare the board with the schematic: the changes that would update the schematic, and what cannot be matched.
bool buildOrder( SCH_EDIT_FRAME* aFrame, ECO_CHANGE_ORDER& aOrder )
{
    BACK_ANNOTATE backAnnotate( aFrame, NULL_REPORTER::GetInstance(), false, true, true, true, true, true, true, true,
                                true, true );
    std::string   netlist;

    backAnnotate.SetChangeOrder( &aOrder );

    return backAnnotate.FetchNetlistFromPCB( netlist ) && backAnnotate.BackAnnotateSymbols( netlist );
}
} // namespace


void ShowBackAnnotationChangeOrder( SCH_EDIT_FRAME* aFrame )
{
    ECO_CHANGE_ORDER order;

    if( !buildOrder( aFrame, order ) )
        return;

    const int differences = static_cast<int>( order.GetChanges().size() );

    if( differences == 0 )
    {
        DisplayInfoMessage( aFrame, _( "The schematic and the PCB have no differences." ) );
        return;
    }

    wxMessageDialog question( aFrame,
                              wxString::Format( _( "%d differences were found between the PCB and the schematic.\n"
                                                   "An automatic change order can resolve %d of them.\n\n"
                                                   "Continue?" ),
                                                differences, order.GetResolvableCount() ),
                              _( "Update Schematics" ), wxYES_NO | wxCANCEL | wxICON_QUESTION | wxCENTRE );
    question.SetName( wxS( "BackAnnotationQuestion" ) );

    if( question.ShowModal() != wxID_YES )
        return;

    DIALOG_CHANGE_ORDER::CALLBACKS callbacks;

    callbacks.m_rebuild = [aFrame]() -> ECO_CHANGE_ORDER
    {
        ECO_CHANGE_ORDER fresh;
        buildOrder( aFrame, fresh );
        return fresh;
    };

    callbacks.m_apply = [aFrame]( ECO_CHANGE_ORDER& aOrder )
    {
        BACK_ANNOTATE backAnnotate( aFrame, NULL_REPORTER::GetInstance(), false, true, true, true, true, true, true,
                                    true, true, false );
        std::string   netlist;

        backAnnotate.SetChangeOrder( &aOrder );

        if( !backAnnotate.FetchNetlistFromPCB( netlist ) || !backAnnotate.BackAnnotateSymbols( netlist ) )
            return;

        for( SCH_SHEET_PATH& sheet : aFrame->Schematic().Hierarchy() )
            sheet.UpdateAllScreenReferences();

        aFrame->SetSheetNumberAndCount();
        aFrame->SyncView();
        aFrame->OnModify();
        aFrame->GetCanvas()->Refresh();
    };

    callbacks.m_crossProbe = [aFrame]( const ECO_CHANGE& aChange )
    {
        wxString reference = aChange.GetReference();

        if( reference.IsEmpty() )
            return;

        aFrame->GetToolManager()->GetTool<SCH_EDITOR_CONTROL>()->FindSymbolAndItem( nullptr, &reference, true,
                                                                                    HIGHLIGHT_SYMBOL, wxEmptyString );
    };

    callbacks.m_logPath = aFrame->Prj().GetProjectPath()
                          + ECO_CHANGE_ORDER::GetLogFileName( aFrame->Prj().GetProjectName(), true, wxDateTime::Now() );
    callbacks.m_reportName = aFrame->Prj().GetProjectName() + wxS( " SCH ECO.txt" );

    DIALOG_CHANGE_ORDER dialog( aFrame, _( "Engineering Change Order" ), order, callbacks );
    dialog.ShowModal();
}
