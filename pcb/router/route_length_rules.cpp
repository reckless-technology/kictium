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

#include "route_length_rules.h"

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule.h>
#include <footprint.h>
#include <generators/pcb_tuning_pattern.h>
#include <net_chain_bridging.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>


namespace
{
/// A net chain's bridging length and delay, as the tuner and DRC take them
long long bridgingOf( const BOARD* aBoard, const wxString& aNetChain, double* aDelayOut )
{
    auto [length, delay] = BoardChainBridging( aBoard, aNetChain );

    if( aDelayOut )
        *aDelayOut = delay;

    return static_cast<long long>( length );
}


/// The net's length rule from the tuner's target, in the rule's own domain: the tuner's own flag can be the chain's
void netLengthRule( BOARD_CONNECTED_ITEM* aItem, LENGTH_TUNING_MODE aMode, std::optional<MINOPTMAX<int>>& aLimits,
                    bool& aIsTimeDomain )
{
    const BOARD*                          board = aItem->GetBoard();
    const PCB_TUNING_PATTERN::RULE_TARGET target =
            PCB_TUNING_PATTERN::EvaluateRuleTarget( aItem, aMode,
                                                    [board]( const wxString& aNetChain, double* aDelayOut )
                                                    {
                                                        return bridgingOf( board, aNetChain, aDelayOut );
                                                    } );

    if( target.length && !target.constraint.IsNull() )
    {
        aLimits = target.constraint.GetValue();
        aIsTimeDomain = target.constraint.GetOption( DRC_CONSTRAINT::OPTIONS::TIME_DOMAIN );
    }
}


/// Whether a rule covers any net of the board but the pair's two, found from one item of each net
bool coversAnotherNet( BOARD* aBoard, DRC_RULE* aRule, int aNetCode, int aCoupledNetCode )
{
    BOARD_DESIGN_SETTINGS& settings = aBoard->GetDesignSettings();
    std::set<int>          tried = { aNetCode, aCoupledNetCode, 0 };

    auto isCovered = [&]( BOARD_CONNECTED_ITEM* aItem )
    {
        if( !tried.insert( aItem->GetNetCode() ).second )
            return false;

        const DRC_CONSTRAINT constraint =
                settings.m_DRCEngine->EvalRules( SKEW_CONSTRAINT, aItem, nullptr, aItem->GetLayer() );

        return !constraint.IsNull() && constraint.GetParentRule() == aRule;
    };

    // Stopping at the first such net
    for( PCB_TRACK* track : aBoard->Tracks() )
    {
        if( isCovered( track ) )
            return true;
    }

    for( FOOTPRINT* footprint : aBoard->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            if( isCovered( pad ) )
                return true;
        }
    }

    return false;
}
} // namespace


ROUTE_LENGTH_RULES RouteLengthRules( BOARD_CONNECTED_ITEM* aItem, BOARD_CONNECTED_ITEM* aCoupledItem )
{
    ROUTE_LENGTH_RULES rules;

    if( !aItem || !aItem->GetBoard() )
        return rules;

    BOARD* board = aItem->GetBoard();

    netLengthRule( aItem, aCoupledItem ? LENGTH_TUNING_MODE::DIFF_PAIR : LENGTH_TUNING_MODE::SINGLE, rules.length,
                   rules.isLengthTimeDomain );

    if( !aCoupledItem )
        return rules;

    netLengthRule( aCoupledItem, LENGTH_TUNING_MODE::DIFF_PAIR, rules.coupledLength, rules.isCoupledLengthTimeDomain );

    const PCB_TUNING_PATTERN::RULE_TARGET skew =
            PCB_TUNING_PATTERN::EvaluateRuleTarget( aItem, LENGTH_TUNING_MODE::DIFF_PAIR_SKEW,
                                                    [board]( const wxString& aNetChain, double* aDelayOut )
                                                    {
                                                        return bridgingOf( board, aNetChain, aDelayOut );
                                                    } );

    // DRC skips a rule whose severity is ignore; the tuner does not, and is left as it is
    if( !skew.skew || skew.constraint.IsNull() || skew.constraint.GetSeverity() == RPT_SEVERITY_IGNORE )
        return rules;

    rules.skew = skew.constraint.GetValue();
    rules.isSkewTimeDomain = skew.constraint.GetOption( DRC_CONSTRAINT::OPTIONS::TIME_DOMAIN );
    rules.isSkewBetweenMembers = skew.constraint.GetOption( DRC_CONSTRAINT::OPTIONS::SKEW_WITHIN_DIFF_PAIRS )
                                 || !coversAnotherNet( board, skew.constraint.GetParentRule(), aItem->GetNetCode(),
                                                       aCoupledItem->GetNetCode() );

    return rules;
}
