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

#include "pcb_messages_source.h"

#include <algorithm>
#include <functional>

#include <board.h>
#include <wx/filename.h>
#include <drc/drc_item.h>
#include <drc/drc_violation_index.h>
#include <drc/drc_violation_text.h>
#include <pcb_edit_frame.h>
#include <pcb_marker.h>
#include <pcbnew_settings.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <widgets/appearance_controls.h>
#include <widgets/wx_infobar.h>


PCB_MESSAGES_SOURCE::PCB_MESSAGES_SOURCE( PCB_EDIT_FRAME* aFrame, MESSAGES_PANE* aPane ) :
        m_frame( aFrame ),
        m_pane( aPane )
{
}


std::vector<MESSAGES_ROW> PCB_MESSAGES_SOURCE::BuildRows( BOARD& aBoard, EDA_UNITS aUnits,
                                                          std::map<KIID, wxDateTime>&               aFirstSeen,
                                                          const wxDateTime&                         aNow,
                                                          const std::function<void( const KIID& )>& aActivate )
{
    std::vector<MESSAGES_ROW> rows;
    DRC_VIOLATION_INDEX       index( &aBoard );
    wxString                  document = wxFileName( aBoard.GetFileName() ).GetFullName();

    std::map<KIID, wxDateTime> stillThere;

    for( PCB_MARKER* marker : index.Markers() )
    {
        std::shared_ptr<DRC_ITEM> record = DRC_VIOLATION_INDEX::RecordOf( marker );

        if( !record )
            continue;

        auto       seen = aFirstSeen.find( marker->m_Uuid );
        wxDateTime when = seen != aFirstSeen.end() ? seen->second : aNow;
        stillThere[marker->m_Uuid] = when;

        MESSAGES_ROW row;
        row.m_level = marker->GetSeverity() == RPT_SEVERITY_WARNING ? MESSAGES_ROW::LEVEL::WARNING_LEVEL
                                                                    : MESSAGES_ROW::LEVEL::ERROR_LEVEL;
        row.m_class = wxS( "[" ) + DRC_VIOLATION_TEXT::ClassText( *record ) + wxS( "]" );
        row.m_document = document;
        row.m_source = _( "DRC" );
        row.m_message = DRC_VIOLATION_TEXT::MessageText( *record, aBoard, aUnits );
        row.m_time = when.FormatTime();
        row.m_date = when.FormatDate();

        for( const KIID& id : { record->GetMainItemID(), record->GetAuxItemID() } )
        {
            if( BOARD_ITEM* item = id == niluuid ? nullptr : aBoard.ResolveItem( id, true ) )
            {
                row.m_detailLines.push_back(
                        DRC_VIOLATION_TEXT::ObjectDetailLine( DRC_VIOLATION_TEXT::DescribeObject( item ), aUnits ) );
            }
        }

        const DRC_RULE_IDENTITY& rule = record->GetRuleIdentity();

        switch( rule.m_kind )
        {
        case DRC_RULE_IDENTITY::KIND::CUSTOM_RULE:
            row.m_detailLines.push_back( _( "Rule:" ) + wxS( " " ) + rule.m_name );
            break;
        case DRC_RULE_IDENTITY::KIND::NET_CLASS:
            row.m_detailLines.push_back( _( "Net class:" ) + wxS( " " ) + rule.m_name );
            break;
        case DRC_RULE_IDENTITY::KIND::OTHER_IMPLICIT:
            row.m_detailLines.push_back( _( "Rule:" ) + wxS( " " ) + rule.m_name );
            break;
        case DRC_RULE_IDENTITY::KIND::BOARD_DEFAULT:
            row.m_detailLines.push_back( _( "Rule: board setup default" ) );
            break;
        case DRC_RULE_IDENTITY::KIND::NONE: break;
        }

        // The row holds the marker's id, never the marker: it can be gone by the time the row is opened
        if( aActivate )
        {
            KIID markerId = marker->m_Uuid;
            row.m_activate = [aActivate, markerId]()
            {
                aActivate( markerId );
            };
        }

        rows.push_back( std::move( row ) );
    }

    // The checker's worker threads report in no fixed order, so list the violations in a fixed one: by class, then by
    // the message text
    std::stable_sort( rows.begin(), rows.end(),
                      []( const MESSAGES_ROW& aLeft, const MESSAGES_ROW& aRight )
                      {
                          if( aLeft.m_class != aRight.m_class )
                              return aLeft.m_class < aRight.m_class;

                          return aLeft.m_message < aRight.m_message;
                      } );

    aFirstSeen = std::move( stillThere );
    return rows;
}


void PCB_MESSAGES_SOURCE::Refresh()
{
    m_refreshPending = false;

    BOARD* board = m_frame->GetBoard();

    if( !board )
    {
        m_pane->SetRows( {} );
        return;
    }

    std::vector<MESSAGES_ROW> rows = BuildRows( *board, m_frame->GetUserUnits(), m_firstSeen, wxDateTime::Now(),
                                                [this]( const KIID& aMarkerId )
                                                {
                                                    ShowViolation( aMarkerId );
                                                } );

    m_pane->SetRows( std::move( rows ) );
}


void PCB_MESSAGES_SOURCE::ScheduleRefresh()
{
    if( m_refreshPending )
        return;

    m_refreshPending = true;
    m_frame->CallAfter(
            [this]()
            {
                Refresh();
            } );
}


void PCB_MESSAGES_SOURCE::ShowViolation( const KIID& aMarkerId )
{
    BOARD* board = m_frame->GetBoard();

    if( !board )
        return;

    PCB_MARKER* marker = nullptr;

    for( PCB_MARKER* candidate : board->Markers() )
    {
        if( candidate->m_Uuid == aMarkerId )
        {
            marker = candidate;
            break;
        }
    }

    std::shared_ptr<DRC_ITEM> record = marker ? DRC_VIOLATION_INDEX::RecordOf( marker ) : nullptr;

    if( !record )
        return;

    EDA_ITEMS items;

    for( const KIID& id : record->GetIDs() )
    {
        BOARD_ITEM* item = id == niluuid ? nullptr : board->ResolveItem( id, true );

        if( item && std::find( items.begin(), items.end(), item ) == items.end() )
            items.push_back( item );
    }

    // Show the layer the violation is on, as the checker dialog does
    PCB_LAYER_ID principalLayer = UNDEFINED_LAYER;
    LSET         violationLayers;

    DRC_ITEM::GetViolationLayers( board, record, marker, principalLayer, violationLayers );

    if( principalLayer > UNDEFINED_LAYER && ( violationLayers & board->GetVisibleLayers() ).none() )
        m_frame->GetAppearancePanel()->SetLayerVisible( principalLayer, true );

    if( principalLayer > UNDEFINED_LAYER && board->GetVisibleLayers().test( principalLayer ) )
        m_frame->SetActiveLayer( principalLayer );

    TOOL_MANAGER* toolManager = m_frame->GetToolManager();

    toolManager->RunAction( ACTIONS::selectionClear );

    if( items.empty() )
    {
        // A violation that names no object (a board-wide check): go to where it was reported
        m_frame->FocusOnLocation( marker->GetPos() );
        return;
    }

    toolManager->RunAction<EDA_ITEMS*>( ACTIONS::selectItems, &items );
    toolManager->RunAction( ACTIONS::zoomFitSelection );
    m_frame->GetCanvas()->ForceRefresh();
}
