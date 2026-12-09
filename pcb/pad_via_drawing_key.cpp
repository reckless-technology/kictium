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

#include "pad_via_drawing_key.h"

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_condition.h>
#include <netclass.h>
#include <project/net_settings.h>

#include <fmt/format.h>


namespace
{

bool isMaskOrPasteConstraint( DRC_CONSTRAINT_T aType )
{
    return aType == SOLDER_MASK_EXPANSION_CONSTRAINT || aType == SOLDER_PASTE_ABS_MARGIN_CONSTRAINT
           || aType == SOLDER_PASTE_REL_MARGIN_CONSTRAINT;
}


void appendValue( std::string& aKey, const MINOPTMAX<int>& aValue )
{
    aKey += fmt::format( " {}:{} {}:{} {}:{}", aValue.HasMin(), aValue.HasMin() ? aValue.Min() : 0, aValue.HasOpt(),
                         aValue.HasOpt() ? aValue.Opt() : 0, aValue.HasMax(), aValue.HasMax() ? aValue.Max() : 0 );
}

} // namespace


std::optional<std::string> PadViaDrawingKey( const BOARD& aBoard )
{
    const BOARD_DESIGN_SETTINGS& settings = aBoard.GetDesignSettings();

    // The solder mask and paste values every pad and via falls back on, and the via protection defaults that decide
    // whether a via shows on a mask layer at all
    std::string key = fmt::format(
            "mask {} {} {} paste {} {:.17g} bridges {} via {}{}{}{}{}{}{}{}", settings.m_SolderMaskExpansion,
            settings.m_SolderMaskMinWidth, settings.m_SolderMaskToCopperClearance, settings.m_SolderPasteMargin,
            settings.m_SolderPasteMarginRatio, settings.m_AllowSoldermaskBridgesInFPs, settings.m_TentViasFront,
            settings.m_TentViasBack, settings.m_CoverViasFront, settings.m_CoverViasBack, settings.m_PlugViasFront,
            settings.m_PlugViasBack, settings.m_CapVias, settings.m_FillVias );

    // With net colors shown, a pad or via draws in its net class's color or its net's own
    if( const std::shared_ptr<NET_SETTINGS>& netSettings = settings.m_NetSettings )
    {
        auto appendNetclassColor = [&]( const std::shared_ptr<NETCLASS>& aNetclass )
        {
            if( aNetclass )
            {
                key += fmt::format( "\nclass {} {}", aNetclass->GetName().ToUTF8().data(),
                                    aNetclass->GetPcbColor().ToHexString().ToUTF8().data() );
            }
        };

        appendNetclassColor( netSettings->GetDefaultNetclass() );

        for( const auto& [name, netclass] : netSettings->GetNetclasses() )
            appendNetclassColor( netclass );

        for( const auto& [net, color] : netSettings->GetNetColorAssignments() )
            key += fmt::format( "\nnet {} {}", net.ToUTF8().data(), color.ToHexString().ToUTF8().data() );
    }

    if( !settings.m_DRCEngine )
        return key;

    // The rules that override them, in the engine's order, which is the order they are tried in
    for( const std::shared_ptr<DRC_RULE>& rule : settings.m_DRCEngine->GetRules() )
    {
        bool isRuleListed = false;

        for( const DRC_CONSTRAINT& constraint : rule->m_Constraints )
        {
            if( !isMaskOrPasteConstraint( constraint.m_Type ) )
                continue;

            // A condition can match other items after a change to net classes, component classes or anything else
            // it tests: such a board is never compared
            if( ( rule->m_Condition && !rule->m_Condition->GetExpression().IsEmpty() ) || constraint.m_Test
                || !rule->m_ImplicitNetclass.IsEmpty() )
            {
                return std::nullopt;
            }

            if( !isRuleListed )
            {
                key += fmt::format( "\nrule {} {} {} {}", rule->m_Name.ToUTF8().data(), rule->m_LayerCondition.FmtHex(),
                                    static_cast<int>( rule->m_Severity ), rule->m_ImplicitItemId.AsStdString() );
                isRuleListed = true;
            }

            key += fmt::format( " c{}", static_cast<int>( constraint.m_Type ) );
            appendValue( key, constraint.GetValue() );
        }
    }

    return key;
}
