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

#include "pcb_heads_up_model.h"

#include <algorithm>

#include <wx/tokenzr.h>
#include <wx/translation.h>

#include <base_screen.h>
#include <base_units.h>
#include <board.h>
#include <board_item.h>
#include <eda_units.h>
#include <hotkeys_basic.h>
#include <tool/tool_event.h>
#include <layer_ids.h>
#include <geometry/shape_line_chain.h>
#include <math/util.h>
#include <core/typeinfo.h>
#include <board_connected_item.h>
#include <footprint.h>
#include <length_delay_calculation/length_delay_calculation.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <view/view.h>
#include <zone.h>

#include <drc/drc_violation_index.h>
#include <drc/drc_violation_text.h>
#include <router/pns_routing_settings.h>
#include <router/pns_itemset.h>
#include <router/pns_arc.h>
#include <router/pns_drag_algo.h>
#include <router/pns_multi_dragger.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>
#include <wx/intl.h>


bool IsHeadsUpShown( int aSetting )
{
    return aSetting != HEADS_UP_OFF;
}


int ToggledHeadsUpSetting( int aSetting )
{
    return IsHeadsUpShown( aSetting ) ? HEADS_UP_OFF : HEADS_UP_ON;
}


HEADS_UP_WIDTH_SOURCE HeadsUpWidthSource( bool aIsCustomSizeInUse, bool aIsNetClassWidthInUse )
{
    if( aIsCustomSizeInUse )
        return HEADS_UP_WIDTH_SOURCE::CUSTOM;

    return aIsNetClassWidthInUse ? HEADS_UP_WIDTH_SOURCE::NET_CLASS : HEADS_UP_WIDTH_SOURCE::USER;
}


HEADS_UP_GLOSS HeadsUpGlossFromEffort( PNS::PNS_OPTIMIZATION_EFFORT aEffort )
{
    switch( aEffort )
    {
    case PNS::OE_LOW: return HEADS_UP_GLOSS::OFF;
    case PNS::OE_MEDIUM: return HEADS_UP_GLOSS::WEAK;
    case PNS::OE_FULL: return HEADS_UP_GLOSS::STRONG;
    }

    return HEADS_UP_GLOSS::WEAK;
}


PNS::PNS_OPTIMIZATION_EFFORT EffortFromHeadsUpGloss( HEADS_UP_GLOSS aGloss )
{
    switch( aGloss )
    {
    case HEADS_UP_GLOSS::OFF: return PNS::OE_LOW;
    case HEADS_UP_GLOSS::WEAK: return PNS::OE_MEDIUM;
    case HEADS_UP_GLOSS::STRONG: return PNS::OE_FULL;
    }

    return PNS::OE_MEDIUM;
}


PNS::PNS_OPTIMIZATION_EFFORT NextGlossEffort( PNS::PNS_OPTIMIZATION_EFFORT aEffort )
{
    switch( HeadsUpGlossFromEffort( aEffort ) )
    {
    case HEADS_UP_GLOSS::OFF: return EffortFromHeadsUpGloss( HEADS_UP_GLOSS::WEAK );
    case HEADS_UP_GLOSS::WEAK: return EffortFromHeadsUpGloss( HEADS_UP_GLOSS::STRONG );
    case HEADS_UP_GLOSS::STRONG: return EffortFromHeadsUpGloss( HEADS_UP_GLOSS::OFF );
    }

    return PNS::OE_MEDIUM;
}


HEADS_UP_ROUTE_LENGTHS HeadsUpRouteLengths( const PNS::ITEM_SET& aTraces )
{
    HEADS_UP_ROUTE_LENGTHS lengths;

    if( aTraces.Count() > 0 )
    {
        if( const PNS::LINE* line = dynamic_cast<const PNS::LINE*>( aTraces[0] ) )
        {
            const SHAPE_LINE_CHAIN& chain = line->CLine();

            lengths.laid = chain.Length();

            if( chain.SegmentCount() > 0 )
                lengths.segment = chain.CSegment( chain.SegmentCount() - 1 ).Length();
        }
    }

    return lengths;
}


long long HeadsUpFixedRouteLength( PNS::NODE* aNode, PNS::NET_HANDLE aNet )
{
    if( !aNode || !aNet )
        return 0;

    auto lengthOf = [aNet]( const PNS::ITEM* aItem ) -> long long
    {
        if( aItem->Net() != aNet )
            return 0;

        if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( aItem ) )
            return segment->Seg().Length();

        if( const PNS::ARC* arc = dynamic_cast<const PNS::ARC*>( aItem ) )
            return KiROUND( arc->CArc().GetLength() );

        return 0;
    };

    PNS::NODE::ITEM_VECTOR removed;
    PNS::NODE::ITEM_VECTOR added;
    aNode->GetUpdatedItems( removed, added );

    long long length = 0;

    for( const PNS::ITEM* item : added )
        length += lengthOf( item );

    for( const PNS::ITEM* item : removed )
        length -= lengthOf( item );

    return length;
}


VIATYPE HeadsUpViaType( VIATYPE aSizesViaType, bool aIsPlacingVia, VIATYPE aNextViaType )
{
    return aIsPlacingVia ? aSizesViaType : aNextViaType;
}


void HeadsUpShowNextVia( PNS::SIZES_SETTINGS& aSizes, bool aIsPlacingVia, VIATYPE aNextViaType,
                         const std::function<std::pair<int, int>( VIATYPE )>& aSizesForType )
{
    if( aIsPlacingVia )
        return;

    const VIATYPE type = HeadsUpViaType( aSizes.ViaType(), aIsPlacingVia, aNextViaType );
    const auto [diameter, drill] = aSizesForType( type );

    aSizes.SetViaType( type );
    aSizes.SetViaDiameter( diameter );
    aSizes.SetViaDrill( drill );
}


HEADS_UP_WIDTH_SOURCE HeadsUpViaSizeSource( VIATYPE aType, bool aIsCustomSizeInUse, bool aIsNetClassViaInUse )
{
    if( aType == VIATYPE::MICROVIA )
        return HEADS_UP_WIDTH_SOURCE::NET_CLASS;

    return HeadsUpWidthSource( aIsCustomSizeInUse, aIsNetClassViaInUse );
}


HEADS_UP_ROUTE HeadsUpRouteFromRouter( const PNS::ROUTING_SETTINGS& aSettings, const PNS::SIZES_SETTINGS& aSizes,
                                       bool aIsDiffPair, HEADS_UP_WIDTH_SOURCE aWidthSource,
                                       HEADS_UP_WIDTH_SOURCE aViaSizeSource, const wxString& aLayerFrom,
                                       const wxString& aLayerTo, const wxString& aNetName, long long aRoutedNetLength,
                                       const HEADS_UP_ROUTE_LENGTHS& aLengths, bool aIsLengthGaugeShown )
{
    HEADS_UP_ROUTE route;

    if( aSettings.GetFreeAngleMode() )
    {
        route.cornerMode = HEADS_UP_CORNER_MODE::FREE_ANGLE;
    }
    else
    {
        switch( aSettings.GetCornerMode() )
        {
        case DIRECTION_45::CORNER_MODE::MITERED_45: route.cornerMode = HEADS_UP_CORNER_MODE::MITERED_45; break;
        case DIRECTION_45::CORNER_MODE::ROUNDED_45: route.cornerMode = HEADS_UP_CORNER_MODE::ROUNDED_45; break;
        case DIRECTION_45::CORNER_MODE::MITERED_90: route.cornerMode = HEADS_UP_CORNER_MODE::MITERED_90; break;
        case DIRECTION_45::CORNER_MODE::ROUNDED_90: route.cornerMode = HEADS_UP_CORNER_MODE::ROUNDED_90; break;
        default: break;
        }
    }

    route.cornerRadius = aSettings.GetCornerRadius();

    switch( aSettings.Mode() )
    {
    case PNS::PNS_MODE::RM_MarkObstacles:
        route.routerMode = aSettings.AllowDRCViolations() ? HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES
                                                          : HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS;
        break;
    case PNS::PNS_MODE::RM_Walkaround: route.routerMode = HEADS_UP_ROUTER_MODE::WALK_AROUND; break;
    case PNS::PNS_MODE::RM_Shove: route.routerMode = HEADS_UP_ROUTER_MODE::SHOVE; break;
    default: break;
    }

    // Altium's look-ahead is the router's "fix all segments" the other way round
    route.isLookAheadOn = !aSettings.GetFixAllSegments();

    route.gloss = HeadsUpGlossFromEffort( aSettings.OptimizerEffort() );

    switch( aSizes.ViaType() )
    {
    case VIATYPE::BLIND: route.viaType = HEADS_UP_VIA_TYPE::BLIND; break;
    case VIATYPE::BURIED: route.viaType = HEADS_UP_VIA_TYPE::BURIED; break;
    case VIATYPE::MICROVIA: route.viaType = HEADS_UP_VIA_TYPE::MICRO; break;
    default: route.viaType = HEADS_UP_VIA_TYPE::THROUGH; break;
    }

    route.trackWidth = aIsDiffPair ? aSizes.DiffPairWidth() : aSizes.TrackWidth();
    route.widthSource = aWidthSource;
    route.viaDiameter = aSizes.ViaDiameter();
    route.viaDrill = aSizes.ViaDrill();
    route.viaSizeSource = aViaSizeSource;
    route.isDiffPair = aIsDiffPair;
    route.diffPairGap = aSizes.DiffPairGap();
    route.gapSource = aWidthSource;
    route.layerFrom = aLayerFrom;
    route.layerTo = aLayerTo;
    route.netName = aNetName;
    route.netLength = aRoutedNetLength + aLengths.laid;
    route.segmentLength = aLengths.segment;
    route.isLengthGaugeShown = aIsLengthGaugeShown;

    return route;
}


FINISH_REFUSAL_SAYING SayFinishRefusal( const wxString& aReason, bool aIsHeadsUpShown )
{
    FINISH_REFUSAL_SAYING saying;

    if( aIsHeadsUpShown )
        saying.routeNotice = aReason;
    else
        saying.infoBar = aReason;

    return saying;
}


HEADS_UP_LIMITS HeadsUpLimits( const MINOPTMAX<int>& aLimits )
{
    HEADS_UP_LIMITS limits;

    if( aLimits.HasMin() )
        limits.minimum = aLimits.Min();

    if( aLimits.HasOpt() )
        limits.target = aLimits.Opt();

    if( aLimits.HasMax() )
        limits.maximum = aLimits.Max();

    return limits;
}


HEADS_UP_LENGTH_RULE HeadsUpLengthRule( const MINOPTMAX<int>& aLimits, bool aIsTimeDomain, long long aRouted,
                                        std::optional<long long> aToTarget )
{
    HEADS_UP_LENGTH_RULE rule;

    rule.limits = HeadsUpLimits( aLimits );
    rule.isTimeDomain = aIsTimeDomain;
    rule.routed = aRouted;
    rule.estimated = aRouted + aToTarget.value_or( 0 );
    rule.isJudgedOnRouted = aToTarget.value_or( 0 ) == 0;
    rule.judgment = JudgeLength( aLimits, static_cast<double>( rule.isJudgedOnRouted ? rule.routed : rule.estimated ) );

    return rule;
}


HEADS_UP_PAIR_SKEW HeadsUpPairSkew( long long aPositive, long long aNegative, bool aIsTimeDomain,
                                    const std::optional<MINOPTMAX<int>>& aSkewLimits, bool aIsBetweenMembers )
{
    HEADS_UP_PAIR_SKEW pair;

    pair.positive = aPositive;
    pair.negative = aNegative;
    pair.isTimeDomain = aIsTimeDomain;

    // DRC measures each net against the longer, its reference, which the minimum is never applied to
    pair.skew = SkewAgainstLongest( static_cast<double>( std::min( aPositive, aNegative ) ),
                                    static_cast<double>( std::max( aPositive, aNegative ) ) );

    if( aSkewLimits )
    {
        pair.limits = HeadsUpLimits( *aSkewLimits );
        pair.isJudged = aIsBetweenMembers;

        if( pair.isJudged )
            pair.judgment = JudgeSkew( *aSkewLimits, static_cast<int>( pair.skew ), false );
    }

    return pair;
}


HEADS_UP_DRAG_ITEM HeadsUpDragItem( int aDragMode )
{
    // Once started, a single item's dragger says which kind of item it took; the free-angle flag may be with it
    switch( aDragMode & ~PNS::DM_FREE_ANGLE )
    {
    case PNS::DM_SEGMENT: return HEADS_UP_DRAG_ITEM::TRACK;
    case PNS::DM_CORNER: return HEADS_UP_DRAG_ITEM::CORNER;
    case PNS::DM_ARC: return HEADS_UP_DRAG_ITEM::ARC;
    case PNS::DM_VIA: return HEADS_UP_DRAG_ITEM::VIA;
    default: return HEADS_UP_DRAG_ITEM::SEVERAL;
    }
}


HEADS_UP_ROUTER_MODE HeadsUpDragRouterMode( PNS::PNS_MODE aMode, bool aIsFreeAngle, bool aIsOnlyHighlighting,
                                            bool aAreViolationsAllowed )
{
    // Violations are allowed only to highlighting by its mode, and then the drag goes down where it collides
    if( aMode == PNS::RM_MarkObstacles && aAreViolationsAllowed )
        return HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES;

    if( aIsFreeAngle || aIsOnlyHighlighting )
        return HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS;

    switch( aMode )
    {
    case PNS::PNS_MODE::RM_MarkObstacles: return HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS;
    case PNS::PNS_MODE::RM_Walkaround: return HEADS_UP_ROUTER_MODE::WALK_AROUND;
    default: return HEADS_UP_ROUTER_MODE::SHOVE;
    }
}


HEADS_UP_DRAG_RESULT HeadsUpDragResult( HEADS_UP_DRAGGER aDragger, bool aIsDragLegal, bool aIsColliding, bool aIsForced,
                                        HEADS_UP_ROUTER_MODE aMode, bool aAreViolationsAllowed )
{
    const bool isOnlyHighlighting =
            aMode == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS || aMode == HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES;

    // A legal status is committed where it is, colliding or not
    if( aIsDragLegal )
        return aIsColliding ? HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN : HEADS_UP_DRAG_RESULT::LEGAL;

    if( aDragger == HEADS_UP_DRAGGER::SINGLE )
    {
        // DRAGGER::FixRoute: forced, only with Ctrl; highlighting, the step at the cursor again, which collides; shoving
        // or walking around, the last place it reached legally
        if( aIsForced )
            return HEADS_UP_DRAG_RESULT::VIOLATION_FORCIBLE;

        return isOnlyHighlighting ? HEADS_UP_DRAG_RESULT::VIOLATION : HEADS_UP_DRAG_RESULT::HELD;
    }

    // MULTI_DRAGGER::FixRoute commits a step that failed only when the router allows violations
    if( aAreViolationsAllowed )
        return HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN;

    return isOnlyHighlighting ? HEADS_UP_DRAG_RESULT::VIOLATION : HEADS_UP_DRAG_RESULT::BLOCKED;
}


std::optional<HEADS_UP_DRAG> HeadsUpDragFromRouter( PNS::ROUTER& aRouter, bool aIsFreeAngle, long long aBoardNetLength,
                                                    bool aIsLengthGaugeShown )
{
    PNS::DRAG_ALGO* dragger = aRouter.GetDragger();

    if( !dragger || aRouter.GetState() != PNS::ROUTER::DRAG_SEGMENT )
        return std::nullopt;

    // Several segments are one dragger of their own, which says nothing of the items it holds in its mode and drags at
    // 45 degrees whatever it was asked
    const bool isSeveral = dynamic_cast<PNS::MULTI_DRAGGER*>( dragger ) != nullptr;

    bool       isDragLegal = false;
    const bool isForced = dragger->GetForceMarkObstaclesMode( &isDragLegal );

    HEADS_UP_DRAG drag;
    drag.item = isSeveral ? HEADS_UP_DRAG_ITEM::SEVERAL : HeadsUpDragItem( dragger->Mode() );
    drag.isFreeAngle = aIsFreeAngle && !isSeveral;
    // The dragger's own mode: one track's drag keeps the mode it started in when Shift+R stores another (R2)
    drag.routerMode = HeadsUpDragRouterMode( dragger->CurrentMode(), drag.isFreeAngle, isForced,
                                             aRouter.Settings().AllowDRCViolations() );

    // Whether the copper drawn collides: asked only of a legal status, which is committed whether it collides or not
    bool isColliding = false;

    if( isDragLegal )
    {
        PNS::NODE*    node = dragger->CurrentNode();
        PNS::ITEM_SET traces = dragger->Traces();

        for( PNS::ITEM* item : traces.Items() )
            isColliding |= node && node->CheckColliding( item ).has_value();
    }

    drag.result = HeadsUpDragResult( isSeveral ? HEADS_UP_DRAGGER::SEVERAL : HEADS_UP_DRAGGER::SINGLE, isDragLegal,
                                     isColliding, isForced, drag.routerMode, aRouter.Settings().AllowDRCViolations() );
    drag.isLengthGaugeShown = aIsLengthGaugeShown;
    drag.netLength = aBoardNetLength;

    const std::vector<PNS::NET_HANDLE> nets = dragger->CurrentNets();

    if( !nets.empty() && nets[0] )
    {
        drag.netName = static_cast<NETINFO_ITEM*>( nets[0] )->GetNetname();
        drag.netLength += HeadsUpFixedRouteLength( dragger->CurrentNode(), nets[0] );
    }

    return drag;
}


namespace
{
wxString formatDistance( EDA_UNITS aUnits, double aValue, bool aAddUnitLabel )
{
    return EDA_UNIT_UTILS::UI::MessageTextFromValue( pcbIUScale, aUnits, aValue, aAddUnitLabel );
}


/// A length in the user's units, or a delay in picoseconds
wxString formatFigure( EDA_UNITS aUnits, long long aValue, bool aIsTimeDomain )
{
    if( aIsTimeDomain )
    {
        return EDA_UNIT_UTILS::UI::MessageTextFromValue( pcbIUScale, EDA_UNITS::PS, static_cast<double>( aValue ), true,
                                                         EDA_DATA_TYPE::TIME );
    }

    return formatDistance( aUnits, static_cast<double>( aValue ), true );
}


/// A rule's limits as "[Min a, Target b, Max c]", leaving out what the rule does not set
wxString formatLimits( EDA_UNITS aUnits, const HEADS_UP_LIMITS& aLimits, bool aIsTimeDomain )
{
    std::vector<wxString> parts;

    if( aLimits.minimum )
        parts.push_back( wxString::Format( _( "Min %s" ), formatFigure( aUnits, *aLimits.minimum, aIsTimeDomain ) ) );

    if( aLimits.target )
        parts.push_back( wxString::Format( _( "Target %s" ), formatFigure( aUnits, *aLimits.target, aIsTimeDomain ) ) );

    if( aLimits.maximum )
        parts.push_back( wxString::Format( _( "Max %s" ), formatFigure( aUnits, *aLimits.maximum, aIsTimeDomain ) ) );

    wxString text = wxS( "[" );

    for( size_t ii = 0; ii < parts.size(); ++ii )
        text += ( ii ? wxS( ", " ) : wxS( "" ) ) + parts[ii];

    return text + wxS( "]" );
}
} // namespace


wxString BuildDrcCheckingLine( const wxString& aChecking )
{
    return wxString::Format( _( "Checking : %s" ), aChecking );
}


std::vector<wxString> BuildDrcRunBoxLines( const DRC_RUN_BOX_STATE& aState )
{
    return { _( "DRC" ), wxString::Format( _( "Violations : %d" ), aState.violations ),
             BuildDrcCheckingLine( aState.checking ) };
}


wxString HeadsUpCornerRadiusText( int aRadius, std::optional<int> aLargest, EDA_UNITS aUnits )
{
    wxString text =
            wxString::Format( _( "radius %s" ), formatDistance( aUnits, static_cast<double>( aRadius ), true ) );

    if( aLargest && *aLargest < aRadius )
        text << wxS( " " )
             << wxString::Format( _( "(%s fits)" ), formatDistance( aUnits, static_cast<double>( *aLargest ), true ) );

    return text;
}


std::vector<wxString> BuildHeadsUpRouteLines( const HEADS_UP_ROUTE& aRoute, EDA_UNITS aUnits )
{
    wxString corner;

    switch( aRoute.cornerMode )
    {
    case HEADS_UP_CORNER_MODE::FREE_ANGLE: corner = _( "Free-angle" ); break;
    case HEADS_UP_CORNER_MODE::MITERED_45: corner = _( "45-degree" ); break;
    case HEADS_UP_CORNER_MODE::ROUNDED_45: corner = _( "45-degree rounded" ); break;
    case HEADS_UP_CORNER_MODE::MITERED_90: corner = _( "90-degree" ); break;
    case HEADS_UP_CORNER_MODE::ROUNDED_90: corner = _( "90-degree rounded" ); break;
    }

    const bool isRounded = aRoute.cornerMode == HEADS_UP_CORNER_MODE::ROUNDED_45
                           || aRoute.cornerMode == HEADS_UP_CORNER_MODE::ROUNDED_90;

    if( isRounded && aRoute.cornerRadius )
        corner << wxS( " " ) << HeadsUpCornerRadiusText( *aRoute.cornerRadius, aRoute.largestCornerRadius, aUnits );

    wxString mode;

    switch( aRoute.routerMode )
    {
    case HEADS_UP_ROUTER_MODE::WALK_AROUND: mode = _( "Walk around" ); break;
    case HEADS_UP_ROUTER_MODE::SHOVE: mode = _( "Shove" ); break;
    case HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS: mode = _( "Highlight collisions" ); break;
    case HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES: mode = _( "Ignore obstacles" ); break;
    }

    auto sourceName = []( HEADS_UP_WIDTH_SOURCE aSource )
    {
        switch( aSource )
        {
        case HEADS_UP_WIDTH_SOURCE::NET_CLASS: return _( "Net Class" );
        case HEADS_UP_WIDTH_SOURCE::USER: return _( "User Choice" );
        case HEADS_UP_WIDTH_SOURCE::CUSTOM: return _( "Custom" );
        }

        return wxString();
    };

    wxString viaType;

    switch( aRoute.viaType )
    {
    case HEADS_UP_VIA_TYPE::THROUGH: viaType = _( "Thru" ); break;
    case HEADS_UP_VIA_TYPE::BLIND: viaType = _( "Blind" ); break;
    case HEADS_UP_VIA_TYPE::BURIED: viaType = _( "Buried" ); break;
    case HEADS_UP_VIA_TYPE::MICRO: viaType = _( "Micro" ); break;
    }

    wxString gloss;

    switch( aRoute.gloss )
    {
    case HEADS_UP_GLOSS::OFF: gloss = _( "Off" ); break;
    case HEADS_UP_GLOSS::WEAK: gloss = _( "Weak" ); break;
    case HEADS_UP_GLOSS::STRONG: gloss = _( "Strong" ); break;
    }

    wxString layers = aRoute.layerFrom;

    if( !aRoute.layerTo.IsEmpty() && aRoute.layerTo != aRoute.layerFrom )
        layers += wxS( ":" ) + aRoute.layerTo;

    const wxString lookAhead = aRoute.isLookAheadOn ? _( "look-ahead on" ) : _( "look-ahead off" );

    // A pair's gap has a source of its own in Altium's line
    wxString gap;

    if( aRoute.isDiffPair )
    {
        gap = wxString::Format( _( "[Gap %s From: %s], " ), formatDistance( aUnits, aRoute.diffPairGap, true ),
                                sourceName( aRoute.gapSource ) );
    }

    // Altium's line: corner and conflict mode, the sources, the via and the gloss; commas let it wrap onto rows
    const wxString modes =
            wxString::Format( _( "Track %s:%s, %s, [Width From: %s], [Via-Size From: %s], %s[%s %s], Gloss: %s" ),
                              corner, mode, lookAhead, sourceName( aRoute.widthSource ),
                              sourceName( aRoute.viaSizeSource ), gap, viaType, layers, gloss );

    // and the second: the net as it is routed, with what is being laid, and the track on the cursor
    wxString lengths = wxString::Format( _( "Track[%s x %s]" ), formatDistance( aUnits, aRoute.trackWidth, true ),
                                         formatDistance( aUnits, static_cast<double>( aRoute.segmentLength ), true ) );

    if( aRoute.isLengthGaugeShown )
    {
        // The net's length rule and a pair's skew, judged as DRC will judge them (#519)
        wxString rule;

        if( aRoute.lengthRule )
        {
            const HEADS_UP_LENGTH_RULE& length = *aRoute.lengthRule;
            wxString                    judgment;

            switch( length.judgment )
            {
            case LENGTH_JUDGMENT::SHORT: judgment = _( "Short" ); break;
            case LENGTH_JUDGMENT::IN_RANGE: judgment = _( "In range" ); break;
            case LENGTH_JUDGMENT::LONG: judgment = _( "Long" ); break;
            }

            if( length.isTimeDomain )
                rule += wxString::Format( _( "Delay %s  " ), formatFigure( aUnits, length.routed, true ) );

            if( length.isJudgedOnRouted )
            {
                rule += wxString::Format( _( "%s %s, as routed  " ),
                                          formatLimits( aUnits, length.limits, length.isTimeDomain ), judgment );
            }
            else
            {
                rule += wxString::Format( _( "Estimated %s %s %s, as estimated  " ),
                                          formatFigure( aUnits, length.estimated, length.isTimeDomain ),
                                          formatLimits( aUnits, length.limits, length.isTimeDomain ), judgment );
            }
        }

        if( aRoute.pairSkew )
        {
            const HEADS_UP_PAIR_SKEW& pair = *aRoute.pairSkew;

            rule += wxString::Format( _( "Pair %s / %s, Skew %s" ),
                                      formatFigure( aUnits, pair.positive, pair.isTimeDomain ),
                                      formatFigure( aUnits, pair.negative, pair.isTimeDomain ),
                                      formatFigure( aUnits, pair.skew, pair.isTimeDomain ) );

            if( pair.limits && !pair.isJudged )
            {
                // DRC measures this skew against the longest net the rule covers, which the line does not know
                rule += wxString::Format( wxS( " %s" ), formatLimits( aUnits, *pair.limits, pair.isTimeDomain ) );
            }
            else if( pair.limits )
            {
                wxString judgment;

                switch( pair.judgment )
                {
                case SKEW_JUDGMENT::TOO_SMALL: judgment = _( "Too small" ); break;
                case SKEW_JUDGMENT::IN_RANGE: judgment = _( "In range" ); break;
                case SKEW_JUDGMENT::TOO_LARGE: judgment = _( "Too large" ); break;
                }

                rule += wxString::Format( wxS( " %s %s" ), formatLimits( aUnits, *pair.limits, pair.isTimeDomain ),
                                          judgment );
            }

            rule += wxS( "  " );
        }

        // A pair's other member is judged by its own length rule too, and named when it is out of range
        if( aRoute.coupledLengthRule && aRoute.coupledLengthRule->judgment != LENGTH_JUDGMENT::IN_RANGE )
        {
            const HEADS_UP_LENGTH_RULE& coupled = *aRoute.coupledLengthRule;

            rule += wxString::Format( _( "%s %s %s, as %s  " ), aRoute.coupledNetName,
                                      formatLimits( aUnits, coupled.limits, coupled.isTimeDomain ),
                                      coupled.judgment == LENGTH_JUDGMENT::SHORT ? _( "Short" ) : _( "Long" ),
                                      coupled.isJudgedOnRouted ? _( "routed" ) : _( "estimated" ) );
        }

        lengths = wxString::Format( _( "Net Length(%s) = %s  " ),
                                    aRoute.netName.IsEmpty() ? wxString( wxS( "-" ) ) : aRoute.netName,
                                    formatDistance( aUnits, static_cast<double>( aRoute.netLength ), true ) )
                  + rule + lengths;
    }

    std::vector<wxString> rows = WrapAtCommas( modes, HEADS_UP_ROUTE_ROW_CHARACTERS );

    for( const wxString& row : WrapAtParts( lengths, HEADS_UP_ROUTE_ROW_CHARACTERS ) )
        rows.push_back( row );

    // A refused Ctrl+click says why, below the lengths (#518)
    if( !aRoute.notice.IsEmpty() )
    {
        for( const wxString& row : WrapAtParts( aRoute.notice, HEADS_UP_ROUTE_ROW_CHARACTERS ) )
            rows.push_back( row );
    }

    return rows;
}


std::vector<wxString> BuildHeadsUpDragLines( const HEADS_UP_DRAG& aDrag, EDA_UNITS aUnits )
{
    wxString item;

    switch( aDrag.item )
    {
    case HEADS_UP_DRAG_ITEM::TRACK: item = _( "Track" ); break;
    case HEADS_UP_DRAG_ITEM::CORNER: item = _( "Corner" ); break;
    case HEADS_UP_DRAG_ITEM::ARC: item = _( "Arc" ); break;
    case HEADS_UP_DRAG_ITEM::VIA: item = _( "Via" ); break;
    case HEADS_UP_DRAG_ITEM::SEVERAL: item = _( "Tracks" ); break;
    }

    wxString mode;

    switch( aDrag.routerMode )
    {
    case HEADS_UP_ROUTER_MODE::WALK_AROUND: mode = _( "Walk around" ); break;
    case HEADS_UP_ROUTER_MODE::SHOVE: mode = _( "Shove" ); break;
    case HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS: mode = _( "Highlight collisions" ); break;
    case HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES: mode = _( "Ignore obstacles" ); break;
    }

    wxString result;

    switch( aDrag.result )
    {
    case HEADS_UP_DRAG_RESULT::LEGAL: result = _( "Legal" ); break;
    case HEADS_UP_DRAG_RESULT::HELD: result = _( "Held at the last legal place" ); break;
    case HEADS_UP_DRAG_RESULT::BLOCKED: result = _( "Cannot be put down here" ); break;
    case HEADS_UP_DRAG_RESULT::VIOLATION: result = _( "Violates DRC" ); break;
    case HEADS_UP_DRAG_RESULT::VIOLATION_FORCIBLE:
        result = wxString::Format( _( "Violates DRC, %s puts it down" ),
                                   KeyNameFromKeyCode( MD_CTRL + PSEUDO_WXK_CLICK ) );
        break;
    case HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN: result = _( "Violates DRC, a click puts it down" ); break;
    }

    // The routing line's words for the kind and the mode, so a slide reads as the route that laid the track
    const wxString kind = aDrag.isFreeAngle ? _( "Free-angle" ) : _( "45-degree" );
    const wxString how = wxString::Format( _( "Drag %s %s:%s, %s" ), item, kind, mode, result );

    const wxString net = aDrag.netName.IsEmpty() ? wxString( wxS( "-" ) ) : aDrag.netName;
    wxString       length;

    if( aDrag.isLengthGaugeShown )
    {
        length = wxString::Format( _( "Net Length(%s) = %s" ), net,
                                   formatDistance( aUnits, static_cast<double>( aDrag.netLength ), true ) );
    }
    else
    {
        length = wxString::Format( _( "Net(%s)" ), net );
    }

    return { how, length };
}


wxString HeadsUpCornerModeName( LEADER_MODE aMode )
{
    switch( aMode )
    {
    case LEADER_MODE::DEG45: return _( "Line 90/45" );
    case LEADER_MODE::DEG90: return _( "Line 90" );
    default: return _( "Line Any Angle" );
    }
}


wxString BuildHeadsUpPourPrompt( LEADER_MODE aMode )
{
    return wxString::Format( _( "Placing Polygon Pour: %s" ), HeadsUpCornerModeName( aMode ) );
}


std::vector<wxString> BuildHeadsUpMoveLines( const HEADS_UP_MOVE& aMove, EDA_UNITS aUnits )
{
    std::vector<wxString> lines;

    if( aMove.objectCount <= 0 )
    {
        if( !aMove.prompt.IsEmpty() )
            lines.push_back( aMove.prompt );

        return lines;
    }

    lines.push_back( wxString::Format( _( "Moving %d Object(s)" ), aMove.objectCount ) );

    if( aMove.pushMode )
        lines.push_back( wxString::Format( _( "Moving [Push : %s]" ), ComponentPushModeName( *aMove.pushMode ) ) );

    if( aMove.isComponentRerouteOn )
    {
        lines.push_back( wxString::Format( _( "Moving [Component Re-route : %s]" ),
                                           *aMove.isComponentRerouteOn ? _( "On" ) : _( "Off" ) ) );
    }

    lines.push_back( wxString::Format( _( "Offset dX %s  dY %s" ), formatDistance( aUnits, aMove.offset.x, false ),
                                       formatDistance( aUnits, aMove.offset.y, true ) ) );

    if( aMove.rotationDegrees || aMove.isOnBackSide )
    {
        wxString row;

        if( aMove.rotationDegrees )
            row = wxString::Format( _( "Rotation %.1f deg" ), *aMove.rotationDegrees );

        if( aMove.isOnBackSide )
        {
            if( !row.IsEmpty() )
                row += wxS( "  " );

            row += wxString::Format( _( "Side %s" ), *aMove.isOnBackSide ? _( "Bottom" ) : _( "Top" ) );
        }

        lines.push_back( row );
    }

    if( aMove.netLineMode )
    {
        lines.push_back( wxString::Format( _( "Net Line Connect Mode: %s (Press N to change mode)" ),
                                           NetLineConnectModeName( *aMove.netLineMode ) ) );
    }

    if( !aMove.notice.IsEmpty() )
    {
        wxStringTokenizer rows( aMove.notice, wxS( "\n" ) );

        while( rows.HasMoreTokens() )
            lines.push_back( rows.GetNextToken() );
    }

    return lines;
}


std::vector<wxString> WrapAtCommas( const wxString& aLine, int aMaxCharacters )
{
    std::vector<wxString> rows;
    wxString              row;
    size_t                start = 0;

    while( start < aLine.length() )
    {
        // The part up to and including its comma and the space after it
        size_t end = aLine.find( wxS( ", " ), start );
        end = end == wxString::npos ? aLine.length() : end + 2;

        wxString part = aLine.substr( start, end - start );

        if( !row.IsEmpty() && static_cast<int>( row.length() + part.length() ) > aMaxCharacters + 1 )
        {
            rows.push_back( row.Trim() );
            row.clear();
        }

        row += part;
        start = end;
    }

    if( !row.IsEmpty() )
        rows.push_back( row.Trim() );

    return rows;
}


std::vector<wxString> WrapAtParts( const wxString& aLine, int aMaxCharacters )
{
    std::vector<wxString> rows;
    wxString              row;
    size_t                start = 0;

    auto addRow = [&]( const wxString& aRow )
    {
        // A part longer than a row is broken at its own commas
        for( const wxString& piece : WrapAtCommas( aRow, aMaxCharacters ) )
            rows.push_back( piece );
    };

    while( start < aLine.length() )
    {
        size_t end = aLine.find( wxS( "  " ), start );
        end = end == wxString::npos ? aLine.length() : end;

        const wxString part = aLine.substr( start, end - start ).Trim().Trim( false );

        // past the two spaces, and any more
        start = aLine.find_first_not_of( wxS( ' ' ), end );
        start = start == wxString::npos ? aLine.length() : start;

        if( part.IsEmpty() )
            continue;

        if( !row.IsEmpty() && static_cast<int>( row.length() + 2 + part.length() ) > aMaxCharacters )
        {
            addRow( row );
            row.clear();
        }

        row += ( row.IsEmpty() ? wxString() : wxString( wxS( "  " ) ) ) + part;
    }

    if( !row.IsEmpty() )
        addRow( row );

    return rows;
}


namespace
{
/// The cursor, delta, layer and snap grid lines, which the heads-up display and the hover box both open with
void appendCursorLines( std::vector<HEADS_UP_LINE>& lines, const HEADS_UP_STATE& aState )
{
    const wxString unitLabel = EDA_UNIT_UTILS::GetLabel( aState.units );

    lines.push_back( { wxString::Format( wxS( "X %s  Y %s %s" ), formatDistance( aState.units, aState.cursor.x, false ),
                                         formatDistance( aState.units, aState.cursor.y, false ), unitLabel ),
                       false } );

    lines.push_back(
            { wxString::Format( wxS( "dX %s  dY %s  dist %s" ), formatDistance( aState.units, aState.delta.x, false ),
                                formatDistance( aState.units, aState.delta.y, false ),
                                formatDistance( aState.units, aState.delta.EuclideanNorm(), true ) ),
              false } );

    lines.push_back( { wxString::Format( _( "Layer %s" ), aState.layerName ), true } );

    wxString grid = formatDistance( aState.units, aState.gridX, false );

    if( aState.gridX != aState.gridY )
        grid += wxS( " x " ) + formatDistance( aState.units, aState.gridY, false );

    // Ctrl held while moving suspends all snapping, and the line that says what snaps goes until it is let go
    if( !( aState.move && aState.move->isSnapSuspended ) )
    {
        lines.push_back( { wxString::Format( _( "Grid %s %s, snap %s" ), grid, unitLabel,
                                             aState.isSnapEnabled ? _( "on" ) : _( "off" ) ),
                           false } );
    }
}
} // namespace


std::vector<HEADS_UP_LINE> BuildHeadsUpLines( const HEADS_UP_STATE& aState )
{
    std::vector<HEADS_UP_LINE> lines;

    appendCursorLines( lines, aState );

    if( aState.violationLines )
    {
        for( const wxString& text : *aState.violationLines )
            lines.push_back( { text, false } );
    }

    const wxString none = wxS( "-" );

    lines.push_back(
            { wxString::Format( _( "Net %s  Ref %s" ), aState.item.netName.IsEmpty() ? none : aState.item.netName,
                                aState.item.reference.IsEmpty() ? none : aState.item.reference ),
              false } );

    if( aState.highlight )
    {
        lines.push_back( { wxString::Format( _( "Highlight %s  Length %s  Nodes %d" ), aState.highlight->netName,
                                             formatDistance( aState.units,
                                                             static_cast<double>( aState.highlight->length ), true ),
                                             aState.highlight->nodeCount ),
                           false } );
    }

    if( aState.route )
    {
        for( const wxString& row : BuildHeadsUpRouteLines( *aState.route, aState.units ) )
            lines.push_back( { row, false } );
    }

    if( aState.drag )
    {
        for( const wxString& row : BuildHeadsUpDragLines( *aState.drag, aState.units ) )
            lines.push_back( { row, false } );
    }

    if( aState.move )
    {
        for( const wxString& row : BuildHeadsUpMoveLines( *aState.move, aState.units ) )
            lines.push_back( { row, false } );
    }

    if( aState.measure )
    {
        for( const wxString& row : BuildHeadsUpMeasureLines( *aState.measure, aState.units ) )
            lines.push_back( { row, false } );
    }

    return lines;
}


HOVER_DETAILS HoverDetailsFor( const BOARD& aBoard, const HEADS_UP_ITEM& aItem )
{
    HOVER_DETAILS details;

    details.netName = aItem.netName;

    if( !aItem.netName.IsEmpty() )
    {
        const NETINFO_ITEM* net = aBoard.FindNet( aItem.netName );

        if( net && net->GetNetClass() )
            details.netClass = net->GetNetClass()->GetName();
        else if( net )
            details.netClass = wxString::FromUTF8( NETCLASS::Default );
    }

    details.reference = aItem.reference;

    if( !aItem.reference.IsEmpty() )
    {
        if( const FOOTPRINT* footprint = aBoard.FindFootprintByReference( aItem.reference ) )
        {
            details.value = footprint->GetValue();
            details.footprint = wxString::FromUTF8( footprint->GetFPID().GetLibItemName().c_str() );
        }
    }

    return details;
}


std::vector<HEADS_UP_LINE> BuildHoverLines( const HEADS_UP_STATE& aState, const HOVER_DETAILS& aDetails )
{
    std::vector<HEADS_UP_LINE> lines;

    appendCursorLines( lines, aState );

    if( aState.violationLines )
    {
        for( const wxString& text : *aState.violationLines )
            lines.push_back( { text, false } );
    }

    const wxString none = wxS( "-" );

    lines.push_back( { wxString::Format( _( "Net %s  Class %s" ), aDetails.netName.IsEmpty() ? none : aDetails.netName,
                                         aDetails.netClass.IsEmpty() ? none : aDetails.netClass ),
                       false } );

    lines.push_back(
            { wxString::Format( _( "Component %s  Value %s" ), aDetails.reference.IsEmpty() ? none : aDetails.reference,
                                aDetails.value.IsEmpty() ? none : aDetails.value ),
              false } );

    if( !aDetails.footprint.IsEmpty() )
        lines.push_back( { wxString::Format( _( "Footprint %s" ), aDetails.footprint ), false } );

    return lines;
}


bool MayShowHover( const std::optional<wxPoint>& aLastMotion, const wxPoint& aPointer, const wxRect& aCanvas )
{
    return aLastMotion && *aLastMotion == aPointer && aCanvas.Contains( aPointer );
}


std::optional<HEADS_UP_HIGHLIGHT> HeadsUpHighlight( const BOARD& aBoard, int aNetCode )
{
    const NETINFO_ITEM* net = aBoard.FindNet( aNetCode );

    if( !net )
        return std::nullopt;

    LENGTH_DELAY_CALCULATION* calculation = aBoard.GetLengthCalculation();

    std::vector<LENGTH_DELAY_CALCULATION_ITEM> items;

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( track->GetNetCode() == aNetCode )
            items.push_back( calculation->GetLengthCalculationItem( track ) );
    }

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( const PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() == aNetCode )
                items.push_back( calculation->GetLengthCalculationItem( pad ) );
        }
    }

    // As DRC's length check measures the net (#519)
    const LENGTH_DELAY_STATS stats = calculation->CalculateNetLength( items );

    HEADS_UP_HIGHLIGHT highlight;

    highlight.netName = net->GetNetname();
    highlight.length = stats.TotalLength();
    highlight.nodeCount = stats.NumPads;

    return highlight;
}


std::optional<std::vector<wxString>> HeadsUpViolationLines( const DRC_VIOLATION_INDEX& aIndex, const BOARD& aBoard,
                                                            const HEADS_UP_ITEM& aItem, EDA_UNITS aUnits )
{
    std::vector<wxString> lines = DRC_VIOLATION_TEXT::HoverLines( aIndex, aBoard, aItem.violationIds, aUnits );

    if( lines.empty() )
        return std::nullopt;

    return lines;
}


VECTOR2D HeadsUpDelta( const VECTOR2D& aCursor, const BASE_SCREEN& aScreen )
{
    return aCursor - aScreen.m_LocalOrigin;
}


namespace
{
/// How strongly a kind of item claims the point; the active layer breaks ties inside a kind
int kindRank( KICAD_T aType )
{
    switch( aType )
    {
    case PCB_PAD_T: return 5;
    case PCB_VIA_T: return 4;
    case PCB_TRACE_T:
    case PCB_ARC_T: return 3;
    case PCB_ZONE_T: return 2;
    case PCB_FOOTPRINT_T: return 1;
    default: return 0;
    }
}
} // namespace


HEADS_UP_ITEM FindHeadsUpItem( const KIGFX::VIEW& aView, const VECTOR2I& aPosition, int aMargin,
                               PCB_LAYER_ID aActiveLayer )
{
    std::vector<KIGFX::VIEW::LAYER_ITEM_PAIR> candidates;

    const BOX2I area( aPosition - VECTOR2I( aMargin, aMargin ), VECTOR2I( aMargin * 2 + 1, aMargin * 2 + 1 ) );

    aView.Query( area, candidates );

    const BOARD_ITEM* best = nullptr;
    int               bestScore = 0;

    for( const KIGFX::VIEW::LAYER_ITEM_PAIR& candidate : candidates )
    {
        const BOARD_ITEM* item = dynamic_cast<const BOARD_ITEM*>( candidate.first );

        if( !item )
            continue;

        // The layers of the view a board item is drawn on include virtual ones (net names, clearances, the object
        // kinds). The board layers say whether the item itself is on show; a footprint has only virtual ones.
        if( item->Type() != PCB_FOOTPRINT_T && candidate.second >= PCB_LAYER_ID_COUNT )
            continue;

        if( !aView.IsLayerVisible( candidate.second ) )
            continue;

        const int rank = kindRank( item->Type() );

        if( rank == 0 )
            continue;

        const int score = rank * 2 + ( item->IsOnLayer( aActiveLayer ) ? 1 : 0 );

        if( score <= bestScore || !item->HitTest( aPosition, aMargin ) )
            continue;

        best = item;
        bestScore = score;
    }

    HEADS_UP_ITEM found;

    if( !best )
        return found;

    if( const BOARD_CONNECTED_ITEM* connected = dynamic_cast<const BOARD_CONNECTED_ITEM*>( best ) )
        found.netName = connected->GetNetname();

    found.violationIds = DRC_VIOLATION_INDEX::IdsFor( best );

    if( const FOOTPRINT* footprint =
                best->Type() == PCB_FOOTPRINT_T ? static_cast<const FOOTPRINT*>( best ) : best->GetParentFootprint() )
    {
        found.reference = footprint->GetReference();
    }

    return found;
}
