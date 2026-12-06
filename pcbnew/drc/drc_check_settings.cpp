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

#include "drc_check_settings.h"

#include <board_design_settings.h>
#include <drc/drc_item.h>
#include <i18n_utility.h>
#include <pcbnew_settings.h>
#include <wx/intl.h>


namespace
{

/// The page of a row that no kind reports
DRC_CHECK_PAGE pageForCheckRow( const DRC_CHECK_ROW& aRow )
{
    for( int code : aRow.m_violationCodes )
    {
        if( code == DRCE_SCHEMATIC_PARITY )
            return DRC_CHECK_PAGE::SCHEMATIC_PARITY;

        if( code == DRCE_NET_CHAIN_TUNING_PROFILES )
            return DRC_CHECK_PAGE::HIGH_SPEED;
    }

    return DRC_CHECK_PAGE::MISCELLANEOUS;
}


/// A row's batch flag and severity as the settings hold them
void readSeverity( const BOARD_DESIGN_SETTINGS& aSettings, const std::vector<int>& aCodes, bool& aIsBatch,
                   SEVERITY& aSeverity )
{
    aIsBatch = false;
    aSeverity = RPT_SEVERITY_ERROR;

    for( int code : aCodes )
    {
        SEVERITY severity = aSettings.GetSeverity( code );

        if( severity == RPT_SEVERITY_IGNORE )
            continue;

        if( !aIsBatch )
            aSeverity = severity;

        aIsBatch = true;
    }
}

} // namespace


DRC_BATCH_OPTIONS DRC_BATCH_OPTIONS::FromSettings( const PCBNEW_SETTINGS* aSettings )
{
    DRC_BATCH_OPTIONS options;

    if( !aSettings )
        return options;

    options.m_refillZones = aSettings->m_DRCDialog.refill_zones;
    options.m_testParity = aSettings->m_DRCDialog.test_parity;
    options.m_reportAllTrackErrors = aSettings->m_DRCDialog.report_all_track_errors;
    options.m_createViolations = aSettings->m_DRCDialog.create_violations;
    options.m_createReportFile = aSettings->m_DRCDialog.create_report_file;
    options.m_violationLimit = aSettings->m_DRCDialog.violation_limit;

    return options;
}


void DRC_BATCH_OPTIONS::ToSettings( PCBNEW_SETTINGS* aSettings ) const
{
    if( !aSettings )
        return;

    aSettings->m_DRCDialog.refill_zones = m_refillZones;
    aSettings->m_DRCDialog.test_parity = m_testParity;
    aSettings->m_DRCDialog.report_all_track_errors = m_reportAllTrackErrors;
    aSettings->m_DRCDialog.create_violations = m_createViolations;
    aSettings->m_DRCDialog.create_report_file = m_createReportFile;
    aSettings->m_DRCDialog.violation_limit = m_violationLimit;
}


const std::vector<DRC_CHECK_PAGE>& DRC_CHECK_SETTINGS::Pages()
{
    static const std::vector<DRC_CHECK_PAGE> pages = { DRC_CHECK_PAGE::ELECTRICAL,    DRC_CHECK_PAGE::ROUTING,
                                                       DRC_CHECK_PAGE::MASK,          DRC_CHECK_PAGE::PLANE,
                                                       DRC_CHECK_PAGE::MANUFACTURING, DRC_CHECK_PAGE::HIGH_SPEED,
                                                       DRC_CHECK_PAGE::PLACEMENT,     DRC_CHECK_PAGE::SCHEMATIC_PARITY,
                                                       DRC_CHECK_PAGE::MISCELLANEOUS };

    return pages;
}


wxString DRC_CHECK_SETTINGS::PageName( DRC_CHECK_PAGE aPage )
{
    switch( aPage )
    {
    case DRC_CHECK_PAGE::ELECTRICAL: return _( "Electrical" );
    case DRC_CHECK_PAGE::ROUTING: return _( "Routing" );
    case DRC_CHECK_PAGE::MASK: return _( "Mask" );
    case DRC_CHECK_PAGE::PLANE: return _( "Plane" );
    case DRC_CHECK_PAGE::MANUFACTURING: return _( "Manufacturing" );
    case DRC_CHECK_PAGE::HIGH_SPEED: return _( "High Speed" );
    case DRC_CHECK_PAGE::PLACEMENT: return _( "Placement" );
    case DRC_CHECK_PAGE::SCHEMATIC_PARITY: return _( "Schematic Parity" );
    case DRC_CHECK_PAGE::MISCELLANEOUS: return _( "Miscellaneous" );
    }

    return wxEmptyString;
}


DRC_CHECK_PAGE DRC_CHECK_SETTINGS::PageForCategory( DRC_RULE_CATEGORY aCategory )
{
    switch( aCategory )
    {
    case DRC_RULE_CATEGORY::ELECTRICAL: return DRC_CHECK_PAGE::ELECTRICAL;
    case DRC_RULE_CATEGORY::ROUTING: return DRC_CHECK_PAGE::ROUTING;
    case DRC_RULE_CATEGORY::MASK: return DRC_CHECK_PAGE::MASK;
    case DRC_RULE_CATEGORY::PLANE: return DRC_CHECK_PAGE::PLANE;
    case DRC_RULE_CATEGORY::MANUFACTURING: return DRC_CHECK_PAGE::MANUFACTURING;
    case DRC_RULE_CATEGORY::HIGH_SPEED: return DRC_CHECK_PAGE::HIGH_SPEED;
    case DRC_RULE_CATEGORY::PLACEMENT: return DRC_CHECK_PAGE::PLACEMENT;
    case DRC_RULE_CATEGORY::CUSTOM: return DRC_CHECK_PAGE::MISCELLANEOUS;
    }

    return DRC_CHECK_PAGE::MISCELLANEOUS;
}


bool DRC_CHECK_SETTINGS::CanRunOnline( DRC_RULE_KIND_ID aKind )
{
    // Each of these is reported by a provider that answers SupportsItemScope(); Un-Routed Net stays batch only
    switch( aKind )
    {
    case DRC_RULE_KIND_ID::CLEARANCE:
    case DRC_RULE_KIND_ID::SHORT_CIRCUIT:
    case DRC_RULE_KIND_ID::HOLE_CLEARANCE:
    case DRC_RULE_KIND_ID::WIDTH:
    case DRC_RULE_KIND_ID::ROUTING_VIA_STYLE:
    case DRC_RULE_KIND_ID::MINIMUM_ANNULAR_RING:
    case DRC_RULE_KIND_ID::HOLE_SIZE: return true;
    default: return false;
    }
}


std::string DRC_CHECK_SETTINGS::OnlineKey( DRC_RULE_KIND_ID aKind )
{
    return std::string( DRC_RULE_KINDS::RuleNameStem( DRC_RULE_KINDS::Get( aKind ) ).ToUTF8() );
}


bool DRC_CHECK_SETTINGS::IsOnline( const BOARD_DESIGN_SETTINGS& aSettings, DRC_RULE_KIND_ID aKind )
{
    if( !CanRunOnline( aKind ) )
        return false;

    // A kind the person never set takes the catalog's default (design decision 19): on, for every kind that can be
    auto found = aSettings.m_RuleOnline.find( OnlineKey( aKind ) );

    return found == aSettings.m_RuleOnline.end() || found->second;
}


std::vector<DRC_CHECK_ROW_STATE> DRC_CHECK_SETTINGS::BuildRows( const BOARD_DESIGN_SETTINGS& aSettings )
{
    std::vector<DRC_CHECK_ROW_STATE> rows;

    for( DRC_CHECK_PAGE page : Pages() )
    {
        for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
        {
            if( kind.m_violationCodes.empty() || PageForCategory( kind.m_category ) != page )
                continue;

            DRC_CHECK_ROW_STATE row;

            row.m_name = kind.GetName();
            row.m_page = page;
            row.m_violationCodes = kind.m_violationCodes;
            row.m_key = OnlineKey( kind.m_id );
            row.m_canRunOnline = CanRunOnline( kind.m_id );
            row.m_isOnline = IsOnline( aSettings, kind.m_id );

            readSeverity( aSettings, row.m_violationCodes, row.m_isBatch, row.m_severity );
            rows.push_back( row );
        }

        for( const DRC_CHECK_ROW& checkRow : DRC_RULE_KINDS::CheckRows() )
        {
            if( pageForCheckRow( checkRow ) != page )
                continue;

            DRC_CHECK_ROW_STATE row;

            row.m_name = checkRow.GetName();
            row.m_page = page;
            row.m_violationCodes = checkRow.m_violationCodes;

            readSeverity( aSettings, row.m_violationCodes, row.m_isBatch, row.m_severity );
            rows.push_back( row );
        }
    }

    return rows;
}


void DRC_CHECK_SETTINGS::Apply( const std::vector<DRC_CHECK_ROW_STATE>& aRows, BOARD_DESIGN_SETTINGS& aSettings )
{
    for( const DRC_CHECK_ROW_STATE& row : aRows )
    {
        bool     wasBatch = false;
        SEVERITY wasSeverity = RPT_SEVERITY_ERROR;

        readSeverity( aSettings, row.m_violationCodes, wasBatch, wasSeverity );

        // Only a row the person changed is written, so that a row whose codes differ among themselves (some ignored)
        // is not made uniform by pressing OK
        if( row.m_isBatch != wasBatch )
        {
            for( int code : row.m_violationCodes )
                aSettings.m_DRCSeverities[code] = row.m_isBatch ? row.m_severity : RPT_SEVERITY_IGNORE;
        }
        else if( row.m_isBatch && row.m_severity != wasSeverity )
        {
            for( int code : row.m_violationCodes )
            {
                if( aSettings.GetSeverity( code ) != RPT_SEVERITY_IGNORE )
                    aSettings.m_DRCSeverities[code] = row.m_severity;
            }
        }

        if( !row.m_key.empty() && row.m_canRunOnline )
        {
            auto found = aSettings.m_RuleOnline.find( row.m_key );
            bool wasOnline = found == aSettings.m_RuleOnline.end() || found->second;

            // A flag at its default stays unset, so that a project the person never changed has nothing to save
            if( row.m_isOnline != wasOnline )
                aSettings.SetRuleOnline( row.m_key, row.m_isOnline );
        }
    }
}


std::vector<DRC_RULE_KIND_ID> DRC_CHECK_SETTINGS::BatchKinds( const BOARD_DESIGN_SETTINGS& aSettings )
{
    std::vector<DRC_RULE_KIND_ID> kinds;

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        bool     isBatch = false;
        SEVERITY severity = RPT_SEVERITY_ERROR;

        if( kind.m_violationCodes.empty() )
            continue;

        readSeverity( aSettings, kind.m_violationCodes, isBatch, severity );

        if( isBatch )
            kinds.push_back( kind.m_id );
    }

    return kinds;
}


std::vector<DRC_RULE_KIND_ID> DRC_CHECK_SETTINGS::OnlineKinds( const BOARD_DESIGN_SETTINGS& aSettings )
{
    std::vector<DRC_RULE_KIND_ID> kinds;

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        if( IsOnline( aSettings, kind.m_id ) )
            kinds.push_back( kind.m_id );
    }

    return kinds;
}
