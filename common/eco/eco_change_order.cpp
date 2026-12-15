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

#include <eco/eco_change_order.h>

#include <algorithm>

#include <wx/ffile.h>
#include <wx/intl.h>

#include <i18n_utility.h>


wxString ECO_CHANGE::GetKey() const
{
    return wxString::Format( wxS( "%d|%s|%s" ), static_cast<int>( m_kind ), m_affectedObject, m_affectedDocument );
}


wxString ECO_CHANGE::GetReference() const
{
    for( const wxString& name : { wxString( wxS( "OldDesignator" ) ), wxString( wxS( "Designator" ) ) } )
    {
        for( const auto& [parameter, value] : m_logParameters )
        {
            if( parameter == name )
                return value;
        }
    }

    return wxEmptyString;
}


wxString ECO_CHANGE_ORDER::GetKindTitle( ECO_KIND aKind )
{
    switch( aKind )
    {
    case ECO_KIND::ADD_COMPONENT: return _( "Add Components" );
    case ECO_KIND::REMOVE_COMPONENT: return _( "Remove Components" );
    case ECO_KIND::CHANGE_DESIGNATOR: return _( "Change Component Designators" );
    case ECO_KIND::CHANGE_VALUE: return _( "Change Component Values" );
    case ECO_KIND::CHANGE_FOOTPRINT: return _( "Change Component Footprints" );
    case ECO_KIND::CHANGE_ATTRIBUTE: return _( "Change Component Attributes" );
    case ECO_KIND::CHANGE_FIELDS: return _( "Change Component Fields" );
    case ECO_KIND::CHANGE_PHYSICAL_FOOTPRINT: return _( "Change Physical Footprints" );
    case ECO_KIND::ADD_NET: return _( "Add Nets" );
    case ECO_KIND::REMOVE_NET: return _( "Remove Nets" );
    case ECO_KIND::CHANGE_NET_NAME: return _( "Change Net Names" );
    case ECO_KIND::ADD_PIN_TO_NET: return _( "Add Pins To Nets" );
    case ECO_KIND::CHANGE_PIN_NET: return _( "Change Pin Nets" );
    case ECO_KIND::REMOVE_PIN_FROM_NET: return _( "Remove Pins From Nets" );
    case ECO_KIND::UNMATCHED: return _( "Unmatched Objects" );
    default: return wxEmptyString;
    }
}


wxString ECO_CHANGE_ORDER::GetLogVerb( ECO_KIND aKind )
{
    // The log is a file other tools read, so these are not translated
    switch( aKind )
    {
    case ECO_KIND::ADD_COMPONENT: return wxS( "Add Component" );
    case ECO_KIND::REMOVE_COMPONENT: return wxS( "Remove Component" );
    case ECO_KIND::CHANGE_DESIGNATOR: return wxS( "Change Component Designator" );
    case ECO_KIND::CHANGE_VALUE: return wxS( "Change Component Value" );
    case ECO_KIND::CHANGE_FOOTPRINT: return wxS( "Change Component Footprint" );
    case ECO_KIND::CHANGE_ATTRIBUTE: return wxS( "Change Component Attribute" );
    case ECO_KIND::CHANGE_FIELDS: return wxS( "Change Component Fields" );
    case ECO_KIND::CHANGE_PHYSICAL_FOOTPRINT: return wxS( "Change Physical Footprint" );
    case ECO_KIND::ADD_NET: return wxS( "Add Net" );
    case ECO_KIND::REMOVE_NET: return wxS( "Remove Net" );
    case ECO_KIND::CHANGE_NET_NAME: return wxS( "Change Net Name" );
    case ECO_KIND::ADD_PIN_TO_NET: return wxS( "Add Pin To Net" );
    case ECO_KIND::CHANGE_PIN_NET: return wxS( "Change Pin Net" );
    case ECO_KIND::REMOVE_PIN_FROM_NET: return wxS( "Remove Pin From Net" );
    case ECO_KIND::UNMATCHED: return wxS( "Unmatched Object" );
    default: return wxEmptyString;
    }
}


wxString ECO_CHANGE_ORDER::FormatLogLine( const ECO_CHANGE& aChange )
{
    wxString line = GetLogVerb( aChange.m_kind ) + wxS( ":" );

    for( const auto& [name, value] : aChange.m_logParameters )
        line += wxS( " " ) + name + wxS( "=" ) + value;

    return line;
}


wxString ECO_CHANGE_ORDER::GetLogFileName( const wxString& aProjectName, bool aIsSchematic, const wxDateTime& aTime )
{
    return wxString::Format( wxS( "%s %s ECO %s.LOG" ), aProjectName, aIsSchematic ? wxS( "SCH" ) : wxS( "PCB" ),
                             aTime.Format( wxS( "%Y-%m-%d %H-%M-%S" ) ) );
}


bool ECO_CHANGE_ORDER::AppendToLog( const wxString& aPath, const std::vector<wxString>& aLines )
{
    wxFFile file( aPath, wxS( "ab" ) );

    if( !file.IsOpened() )
        return false;

    for( const wxString& line : aLines )
    {
        if( !file.Write( line + wxS( "\r\n" ), wxConvUTF8 ) )
            return false;
    }

    return file.Close();
}


bool ECO_CHANGE_ORDER::Propose( const ECO_CHANGE& aChange )
{
    if( m_mode == MODE::COLLECT )
    {
        m_changes.push_back( aChange );
        return true;
    }

    const wxString key = aChange.GetKey();

    for( size_t index = 0; index < m_changes.size(); ++index )
    {
        if( m_isConsumed[index] || m_changes[index].GetKey() != key )
            continue;

        m_isConsumed[index] = true;

        if( !m_changes[index].m_isEnabled || m_changes[index].m_kind == ECO_KIND::UNMATCHED )
            return false;

        m_changes[index].m_done = ECO_STATUS::OK;
        return true;
    }

    // A change the user was never shown is not made
    return false;
}


void ECO_CHANGE_ORDER::AddUnmatched( const wxString& aObject, const wxString& aDocument, const wxString& aMessage )
{
    ECO_CHANGE change;
    change.m_kind = ECO_KIND::UNMATCHED;
    change.m_action = ECO_ACTION::MODIFY;
    change.m_affectedObject = aObject;
    change.m_affectedDocument = aDocument;
    change.m_isEnabled = false;
    change.m_check = ECO_STATUS::FAILED;
    change.m_message = aMessage;
    change.m_logParameters = { { wxS( "Object" ), aObject } };
    m_changes.push_back( change );
}


int ECO_CHANGE_ORDER::GetCount( ECO_KIND aKind ) const
{
    return static_cast<int>( std::count_if( m_changes.begin(), m_changes.end(),
                                            [aKind]( const ECO_CHANGE& aChange )
                                            {
                                                return aChange.m_kind == aKind;
                                            } ) );
}


std::vector<ECO_KIND> ECO_CHANGE_ORDER::GetKinds() const
{
    std::vector<ECO_KIND> kinds;

    for( int kind = 0; kind < static_cast<int>( ECO_KIND::COUNT_ ); ++kind )
    {
        if( GetCount( static_cast<ECO_KIND>( kind ) ) > 0 )
            kinds.push_back( static_cast<ECO_KIND>( kind ) );
    }

    return kinds;
}


wxString ECO_CHANGE_ORDER::GetGroupTitle( ECO_KIND aKind ) const
{
    return wxString::Format( wxS( "%s (%d)" ), GetKindTitle( aKind ), GetCount( aKind ) );
}


std::vector<size_t> ECO_CHANGE_ORDER::GetIndexes( ECO_KIND aKind ) const
{
    std::vector<size_t> indexes;

    for( size_t index = 0; index < m_changes.size(); ++index )
    {
        if( m_changes[index].m_kind == aKind )
            indexes.push_back( index );
    }

    return indexes;
}


int ECO_CHANGE_ORDER::GetResolvableCount() const
{
    return static_cast<int>( m_changes.size() ) - GetCount( ECO_KIND::UNMATCHED );
}


void ECO_CHANGE_ORDER::SetAllEnabled( bool aIsEnabled )
{
    for( ECO_CHANGE& change : m_changes )
        change.m_isEnabled = aIsEnabled && change.m_kind != ECO_KIND::UNMATCHED;
}


void ECO_CHANGE_ORDER::SetKindEnabled( ECO_KIND aKind, bool aIsEnabled )
{
    SetEnabled( GetIndexes( aKind ), aIsEnabled );
}


void ECO_CHANGE_ORDER::SetEnabled( const std::vector<size_t>& aIndexes, bool aIsEnabled )
{
    for( size_t index : aIndexes )
    {
        if( index < m_changes.size() )
            m_changes[index].m_isEnabled = aIsEnabled && m_changes[index].m_kind != ECO_KIND::UNMATCHED;
    }
}


void ECO_CHANGE_ORDER::InvertEnabled( const std::vector<size_t>& aIndexes )
{
    for( size_t index : aIndexes )
    {
        if( index < m_changes.size() && m_changes[index].m_kind != ECO_KIND::UNMATCHED )
            m_changes[index].m_isEnabled = !m_changes[index].m_isEnabled;
    }
}


int ECO_CHANGE_ORDER::GetEnabledCount() const
{
    return static_cast<int>( std::count_if( m_changes.begin(), m_changes.end(),
                                            []( const ECO_CHANGE& aChange )
                                            {
                                                return aChange.m_isEnabled;
                                            } ) );
}


void ECO_CHANGE_ORDER::ApplyValidation( const ECO_CHANGE_ORDER& aFresh )
{
    std::vector<bool> isUsed( aFresh.m_changes.size(), false );

    for( ECO_CHANGE& change : m_changes )
    {
        if( change.m_kind == ECO_KIND::UNMATCHED )
        {
            change.m_check = ECO_STATUS::FAILED;
            continue;
        }

        const wxString key = change.GetKey();
        bool           isFound = false;

        for( size_t index = 0; index < aFresh.m_changes.size(); ++index )
        {
            if( !isUsed[index] && aFresh.m_changes[index].GetKey() == key )
            {
                isUsed[index] = true;
                isFound = true;
                break;
            }
        }

        change.m_check = isFound ? ECO_STATUS::OK : ECO_STATUS::FAILED;
        change.m_message = isFound ? wxString() : _( "No longer applies" );
    }
}


void ECO_CHANGE_ORDER::Execute( const std::function<void()>& aApply )
{
    m_isConsumed.assign( m_changes.size(), false );

    for( ECO_CHANGE& change : m_changes )
        change.m_done = ECO_STATUS::NOT_RUN;

    m_mode = MODE::APPLY;

    try
    {
        aApply();
    }
    catch( ... )
    {
        m_mode = MODE::COLLECT;
        throw;
    }

    m_mode = MODE::COLLECT;
    m_hasExecuted = true;

    for( ECO_CHANGE& change : m_changes )
    {
        if( change.m_isEnabled && change.m_done != ECO_STATUS::OK )
        {
            change.m_done = ECO_STATUS::FAILED;
            change.m_message = _( "Not applied" );
        }
    }
}


int ECO_CHANGE_ORDER::GetErrorCount() const
{
    return static_cast<int>( std::count_if( m_changes.begin(), m_changes.end(),
                                            []( const ECO_CHANGE& aChange )
                                            {
                                                return aChange.m_check == ECO_STATUS::FAILED
                                                       || aChange.m_done == ECO_STATUS::FAILED;
                                            } ) );
}


std::vector<wxString> ECO_CHANGE_ORDER::GetLogLines() const
{
    std::vector<wxString> lines;

    for( const ECO_CHANGE& change : m_changes )
    {
        if( change.m_done == ECO_STATUS::OK )
            lines.push_back( FormatLogLine( change ) );
    }

    return lines;
}


wxString ECO_CHANGE_ORDER::FormatReport( const wxString& aTitle, bool aOnlyErrors ) const
{
    auto statusText = []( ECO_STATUS aStatus )
    {
        switch( aStatus )
        {
        case ECO_STATUS::OK: return wxString( _( "OK" ) );
        case ECO_STATUS::FAILED: return wxString( _( "Error" ) );
        default: return wxString( wxS( "-" ) );
        }
    };

    wxString report = aTitle + wxS( "\n" );

    for( ECO_KIND kind : GetKinds() )
    {
        wxString section;

        for( size_t index : GetIndexes( kind ) )
        {
            const ECO_CHANGE& change = m_changes[index];

            if( aOnlyErrors && change.m_check != ECO_STATUS::FAILED && change.m_done != ECO_STATUS::FAILED )
                continue;

            section += wxString::Format( wxS( "  [%s] %s | %s | %s | %s | Check: %s | Done: %s" ),
                                         change.m_isEnabled ? wxS( "x" ) : wxS( " " ),
                                         change.m_action == ECO_ACTION::ADD      ? _( "Add" )
                                         : change.m_action == ECO_ACTION::REMOVE ? _( "Remove" )
                                                                                 : _( "Modify" ),
                                         change.m_affectedObject, change.m_isIn ? _( "In" ) : _( "To" ),
                                         change.m_affectedDocument, statusText( change.m_check ),
                                         statusText( change.m_done ) );

            if( !change.m_message.IsEmpty() )
                section += wxS( " | " ) + change.m_message;

            section += wxS( "\n" );
        }

        if( !section.IsEmpty() )
            report += GetGroupTitle( kind ) + wxS( "\n" ) + section;
    }

    return report;
}
