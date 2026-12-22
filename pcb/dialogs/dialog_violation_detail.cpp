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


#include "dialog_violation_detail.h"

#include <wx/button.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

#include <board.h>
#include <pcb_edit_frame.h>
#include <pcb_marker.h>

#include <drc/drc_violation_text.h>
#include <tool/tool_manager.h>
#include <tools/drc_tool.h>


DIALOG_VIOLATION_DETAIL::DIALOG_VIOLATION_DETAIL( PCB_EDIT_FRAME* aFrame, const VIOLATION_DETAIL_REQUEST& aRequest ) :
        DIALOG_SHIM( aFrame, wxID_ANY, _( "Violation Details" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_VIOLATION_DETAIL" ) ),
        m_frame( aFrame ),
        m_markerIds( aRequest.m_markerIds ),
        m_shown( 0 ),
        m_list( nullptr )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    if( m_markerIds.size() > 1 )
    {
        wxArrayString entries;

        for( const KIID& id : m_markerIds )
            entries.Add( listLine( findMarker( id ) ) );

        m_list = new wxListBox( this, wxID_ANY, wxDefaultPosition, wxSize( 760, 120 ), entries );
        m_list->SetName( wxS( "violation_list" ) );
        mainSizer->Add( m_list, 0, wxEXPAND | wxALL, 8 );
    }

    m_detail = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 760, 190 ),
                               wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP );
    m_detail->SetName( wxS( "violation_detail" ) );
    mainSizer->Add( m_detail, 1, wxEXPAND | wxALL, 8 );

    wxBoxSizer* buttonSizer = new wxBoxSizer( wxHORIZONTAL );

    m_openRuleButton = new wxButton( this, ID_OPEN_RULE, _( "Open Rule" ) );
    buttonSizer->Add( m_openRuleButton, 0, wxRIGHT, 6 );

    // As wide as the longer of its two labels, so that nothing moves when the label changes
    m_excludeButton = new wxButton( this, wxID_ANY, _( "Remove Exclusion" ) );
    m_excludeButton->SetMinSize( m_excludeButton->GetBestSize() );
    buttonSizer->Add( m_excludeButton, 0, wxRIGHT, 6 );
    buttonSizer->AddStretchSpacer( 1 );
    buttonSizer->Add( new wxButton( this, wxID_CANCEL, _( "Close" ) ), 0 );
    mainSizer->Add( buttonSizer, 0, wxEXPAND | wxALL, 8 );

    SetSizer( mainSizer );
    SetEscapeId( wxID_CANCEL );
    SetAffirmativeId( wxID_CANCEL );

    m_openRuleButton->Bind( wxEVT_BUTTON, &DIALOG_VIOLATION_DETAIL::onOpenRule, this );
    m_excludeButton->Bind( wxEVT_BUTTON, &DIALOG_VIOLATION_DETAIL::onExclude, this );

    if( m_list )
        m_list->Bind( wxEVT_LISTBOX, &DIALOG_VIOLATION_DETAIL::onList, this );

    showViolation( aRequest.m_first < m_markerIds.size() ? aRequest.m_first : 0 );

    Layout();
    mainSizer->SetSizeHints( this );
    Centre();
}


PCB_MARKER* DIALOG_VIOLATION_DETAIL::findMarker( const KIID& aId ) const
{
    for( PCB_MARKER* marker : m_frame->GetBoard()->Markers() )
    {
        if( marker->m_Uuid == aId )
            return marker;
    }

    return nullptr;
}


wxString DIALOG_VIOLATION_DETAIL::listLine( const PCB_MARKER* aMarker ) const
{
    std::shared_ptr<DRC_ITEM> record = DRC_VIOLATION_INDEX::RecordOf( aMarker );

    if( !record )
        return wxEmptyString;

    const wxString line = DRC_VIOLATION_TEXT::HoverLine( *record, *m_frame->GetBoard(), m_frame->GetUserUnits() );

    return aMarker->IsExcluded() ? wxString::Format( _( "%s (excluded)" ), line ) : line;
}


void DIALOG_VIOLATION_DETAIL::showViolation( size_t aIndex )
{
    m_shown = aIndex;
    m_shownRule.reset();

    const PCB_MARKER*         marker = aIndex < m_markerIds.size() ? findMarker( m_markerIds[aIndex] ) : nullptr;
    std::shared_ptr<DRC_ITEM> record = DRC_VIOLATION_INDEX::RecordOf( marker );
    const bool                isExcluded = record && marker->IsExcluded();

    wxString text;

    if( record )
    {
        for( const wxString& line :
             DRC_VIOLATION_TEXT::DetailLines( *record, *m_frame->GetBoard(), m_frame->GetUserUnits() ) )
            text += line + wxS( "\n" );

        if( isExcluded && !marker->GetComment().IsEmpty() )
            text += wxString::Format( _( "Excluded: %s" ), marker->GetComment() ) + wxS( "\n" );
        else if( isExcluded )
            text += _( "Excluded" ) + wxS( "\n" );

        m_shownRule = DRC_VIOLATION_INDEX::RuleReferenceOf( *record );
    }
    else
    {
        text = _( "This violation is no longer on the board." );
    }

    m_detail->ChangeValue( text );
    m_openRuleButton->Enable( m_shownRule.has_value() );
    m_excludeButton->Enable( record != nullptr );
    m_excludeButton->SetLabel( isExcluded ? _( "Remove Exclusion" ) : _( "Exclude" ) );

    if( m_list && m_list->GetSelection() != static_cast<int>( aIndex ) )
        m_list->SetSelection( static_cast<int>( aIndex ) );
}


wxString DIALOG_VIOLATION_DETAIL::GetDetailText() const
{
    return m_detail->GetValue();
}


void DIALOG_VIOLATION_DETAIL::onList( wxCommandEvent& aEvent )
{
    if( aEvent.GetInt() >= 0 )
        showViolation( static_cast<size_t>( aEvent.GetInt() ) );
}


void DIALOG_VIOLATION_DETAIL::onOpenRule( wxCommandEvent& aEvent [[maybe_unused]] )
{
    m_ruleToOpen = m_shownRule;
    EndModal( ID_OPEN_RULE );
}


void DIALOG_VIOLATION_DETAIL::onExclude( wxCommandEvent& aEvent [[maybe_unused]] )
{
    PCB_MARKER* marker = m_shown < m_markerIds.size() ? findMarker( m_markerIds[m_shown] ) : nullptr;

    if( !marker )
        return;

    m_frame->GetToolManager()->GetTool<DRC_TOOL>()->SetViolationsExcluded( { marker }, !marker->IsExcluded() );

    if( m_list )
        m_list->SetString( static_cast<unsigned int>( m_shown ), listLine( marker ) );

    showViolation( m_shown );
}
