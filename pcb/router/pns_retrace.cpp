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

/**
 * Retrace Selected (R8, #522): the selected segments laid again at the width the rules give them now, and a
 * differential pair's members at the pair's width and gap (#1094).
 */

#include <algorithm>
#include <optional>
#include <set>
#include <vector>

#include "pns_diff_pair.h"
#include "pns_line.h"
#include "pns_node.h"
#include "pns_pair_relay.h"
#include "pns_router.h"
#include "pns_shove.h"
#include "pns_topology.h"

namespace PNS
{

namespace
{

    /// The width the rules give @a aSegment where it lies now, or 0 when no rule gives one
    int ruleWidth( NODE* aNode, const LINKED_ITEM* aSegment )
    {
        RULE_RESOLVER* resolver = aNode->GetRuleResolver();
        CONSTRAINT     constraint;

        if( !resolver
            || !resolver->QueryConstraint( CONSTRAINT_TYPE::CT_WIDTH, aSegment, nullptr, aSegment->Layer(),
                                           &constraint ) )
        {
            return 0;
        }

        return std::max( constraint.m_Value.PinnedOpt(), 0 );
    }


    /// A run: consecutive given segments of one line, all to be laid at one width
    struct RUN
    {
        int first = 0; ///< index of its first segment in the line
        int last = 0;  ///< index of its last
        int width = 0; ///< the width the rules give it
    };


    /// The items @a aNode adds to the root that @a aBefore did not
    std::vector<ITEM*> addedSince( NODE* aNode, NODE* aBefore )
    {
        NODE::ITEM_VECTOR removed, added, removedBefore, addedBefore;
        aNode->GetUpdatedItems( removed, added );
        aBefore->GetUpdatedItems( removedBefore, addedBefore );

        std::set<ITEM*>    previous( addedBefore.begin(), addedBefore.end() );
        std::vector<ITEM*> result;

        for( ITEM* item : added )
        {
            if( !previous.count( item ) )
                result.push_back( item );
        }

        return result;
    }

} // namespace


bool ROUTER::retracePair( LINKED_ITEM* aSegment, NODE*& aTop, const std::set<LINKED_ITEM*>& aGiven,
                          std::set<LINKED_ITEM*>& aHandled, RETRACE_RESULT& aResult )
{
    using REFUSAL = RETRACE_RESULT::REFUSAL;

    TOPOLOGY  topology( aTop );
    DIFF_PAIR pair;

    if( !topology.AssembleDiffPair( aSegment, pair ) )
        return false;

    LINE&                    lineP = pair.PLine();
    LINE&                    lineN = pair.NLine();
    const std::optional<int> oldPitch = PairPitch( lineP.CLine(), lineN.CLine() );

    if( !oldPitch || lineP.Links().empty() || lineN.Links().empty() )
        return false;

    std::vector<LINKED_ITEM*> links( lineP.Links().begin(), lineP.Links().end() );
    links.insert( links.end(), lineN.Links().begin(), lineN.Links().end() );

    for( LINKED_ITEM* link : links )
        aHandled.insert( link );

    // The pair is laid again whole or not at all: what was given of it is listed as left
    auto leave = [&]( REFUSAL aWhy )
    {
        for( LINKED_ITEM* link : links )
        {
            if( aGiven.count( link ) && link->BoardItem() )
                aResult.refused.emplace_back( link->BoardItem(), aWhy );
        }
    };

    for( LINKED_ITEM* link : links )
    {
        if( !link->OfKind( ITEM::SEGMENT_T ) )
        {
            leave( REFUSAL::ARC );
            return true;
        }

        if( link->IsLocked() )
        {
            leave( REFUSAL::LOCKED );
            return true;
        }
    }

    // The widths and the gap the rules give the pair where it starts, each kept as it is where no rule gives one
    const int oldWidthP = lineP.Width();
    const int oldWidthN = lineN.Width();
    const int oldGap = *oldPitch - ( oldWidthP + oldWidthN ) / 2;
    const int widthP =
            ruleWidth( aTop, lineP.Links().front() ) > 0 ? ruleWidth( aTop, lineP.Links().front() ) : oldWidthP;
    const int widthN =
            ruleWidth( aTop, lineN.Links().front() ) > 0 ? ruleWidth( aTop, lineN.Links().front() ) : oldWidthN;
    int gap = oldGap;

    RULE_RESOLVER* resolver = aTop->GetRuleResolver();
    CONSTRAINT     constraint;

    if( resolver
        && resolver->QueryConstraint( CONSTRAINT_TYPE::CT_DIFF_PAIR_GAP, lineP.Links().front(), lineN.Links().front(),
                                      lineP.Layer(), &constraint ) )
    {
        gap = std::max( constraint.m_Value.PinnedOpt(), 0 );
    }

    const int newPitch = gap + ( widthP + widthN ) / 2;

    if( widthP == oldWidthP && widthN == oldWidthN && std::abs( newPitch - *oldPitch ) <= 1 )
    {
        aResult.unchangedPairs++;
        return true;
    }

    const std::optional<RELAID_PAIR> relaid = RelayPair( lineP.CLine(), lineN.CLine(), *oldPitch, newPitch );

    if( !relaid )
    {
        leave( REFUSAL::PAIR_FOLDS );
        return true;
    }

    LINE headP( lineP, relaid->p );
    LINE headN( lineN, relaid->n );
    headP.SetWidth( widthP );
    headN.SetWidth( widthN );
    headP.ClearLinks();
    headN.ClearLinks();

    NODE* attempt = aTop->Branch();

    for( LINKED_ITEM* link : links )
        attempt->Remove( link );

    bool  isKept = false;
    NODE* laid = nullptr;

    {
        MOVE_DEADLINE::SCOPE step = startStep();
        SHOVE                shove( attempt, this );
        shove.SetDefaultShovePolicy( SHOVE::SHP_SHOVE );
        shove.AddHeads( headP, SHOVE::SHP_SHOVE );
        shove.AddHeads( headN, SHOVE::SHP_SHOVE );

        // The members do not shove each other: their gap is the pair's, checked below with everything else
        const NET_HANDLE netP = lineP.Net();
        const NET_HANDLE netN = lineN.Net();

        shove.SetCollisionFilter(
                [netP, netN]( const ITEM* aItem, const ITEM* aReference [[maybe_unused]] )
                {
                    return aItem->Net() != netP && aItem->Net() != netN;
                } );

        // The pair stays where it is: a shove that had to move it would be a reroute, not a retrace
        const auto isWhereItWas = [&]( int aIndex, const LINE& aHead )
        {
            return !shove.HeadsModified( aIndex )
                   || shove.GetModifiedHead( aIndex ).CLine().CompareGeometry( aHead.CLine() );
        };

        if( shove.Run() == SHOVE::SH_OK && isWhereItWas( 0, headP ) && isWhereItWas( 1, headN ) )
        {
            laid = shove.CurrentNode()->Branch();
            laid->Add( headP );
            laid->Add( headN );
            isKept = true;

            // Each member still meets what it met at each end, a pad or a via
            for( const LINE* head : { &headP, &headN } )
            {
                for( const VECTOR2I& end : { head->CPoint( 0 ), head->CLastPoint() } )
                {
                    const JOINT* before = aTop->FindJoint( end, head->Layer(), head->Net() );
                    const JOINT* after = laid->FindJoint( end, head->Layer(), head->Net() );

                    if( before && ( !after || after->LinkCount() < before->LinkCount() ) )
                        isKept = false;
                }
            }

            // Nothing the pair laid or moved may collide, the members with each other and the pushed neighbors included
            for( ITEM* item : addedSince( laid, aTop ) )
            {
                if( laid->CheckColliding( item ) )
                {
                    isKept = false;
                    break;
                }
            }
        }
    }

    if( isKept )
    {
        aTop = laid;
        aResult.retracedPairs++;
    }
    else
    {
        attempt->KillChildren();
        delete attempt;
        leave( REFUSAL::NO_ROOM );
    }

    return true;
}


RETRACE_RESULT ROUTER::RetraceSegments( const std::vector<LINKED_ITEM*>& aSegments )
{
    RETRACE_RESULT result;

    if( m_state != IDLE || aSegments.empty() )
        return result;

    const std::set<LINKED_ITEM*> given( aSegments.begin(), aSegments.end() );
    std::set<LINKED_ITEM*>       handled;

    // Every kept run is laid on the branch before it, so the last branch holds them all, for one commit
    NODE* const first = m_world->Branch();
    NODE*       top = first;

    auto refuse = [&]( LINKED_ITEM* aSegment, RETRACE_RESULT::REFUSAL aWhy )
    {
        if( aSegment->BoardItem() )
            result.refused.emplace_back( aSegment->BoardItem(), aWhy );

        handled.insert( aSegment );
    };

    for( LINKED_ITEM* segment : aSegments )
    {
        if( handled.count( segment ) )
            continue;

        // An earlier run's shove may have moved it: it is not the segment that was given any more
        RULE_RESOLVER* resolver = top->GetRuleResolver();

        std::optional<RETRACE_RESULT::REFUSAL> why;

        if( top->Overrides( segment ) )
            why = RETRACE_RESULT::REFUSAL::MOVED;
        else if( !segment->OfKind( ITEM::SEGMENT_T ) )
            why = RETRACE_RESULT::REFUSAL::ARC;
        else if( segment->IsLocked() )
            why = RETRACE_RESULT::REFUSAL::LOCKED;

        if( why )
        {
            refuse( segment, *why );
            continue;
        }

        // A pair's member: its gap is the pair's, so laying one member alone would break it.  The pair is laid whole.
        if( resolver && resolver->DpCoupledNet( segment->Net() )
            && retracePair( segment, top, given, handled, result ) )
        {
            continue;
        }

        const LINE line = top->AssembleLine( segment );

        // Arcs: no arc-aware shove of a widened line yet, as in Gloss Selected
        if( line.ArcCount() > 0 || !line.IsLinkedChecked() )
        {
            for( LINKED_ITEM* link : line.Links() )
            {
                if( given.count( link ) )
                    refuse( link, RETRACE_RESULT::REFUSAL::ARC );
            }

            continue;
        }

        // The line's given segments in order, cut into runs where a segment was not given or takes another width (a
        // rule area or a layer rule along the line).  A line stops at a locked segment, so none is in it.
        const std::vector<LINKED_ITEM*>& links = line.Links();
        std::vector<RUN>                 runs;

        for( int index = 0; index < static_cast<int>( links.size() ); ++index )
        {
            LINKED_ITEM* link = links[index];

            if( !given.count( link ) || handled.count( link ) )
                continue;

            handled.insert( link );

            const int width = ruleWidth( top, link );

            if( !runs.empty() && runs.back().last == index - 1 && runs.back().width == width )
                runs.back().last = index;
            else
                runs.push_back( { index, index, width } );
        }

        for( const RUN& run : runs )
        {
            // The line was read before its earlier runs were laid, and their shove may have moved this run since: it is
            // not the run that was given any more, and laying it again where it was would cut the track
            bool isMoved = false;

            for( int index = run.first; index <= run.last; ++index )
                isMoved |= top->Overrides( links[index] );

            if( isMoved )
            {
                for( int index = run.first; index <= run.last; ++index )
                {
                    if( links[index]->BoardItem() )
                        result.refused.emplace_back( links[index]->BoardItem(), RETRACE_RESULT::REFUSAL::MOVED );
                }

                continue;
            }

            // No rule gives a width, or every segment of the run has it already
            bool isAtWidth = true;

            for( int index = run.first; index <= run.last && run.width > 0; ++index )
                isAtWidth &= links[index]->Width() == run.width;

            if( isAtWidth )
            {
                result.unchangedRuns++;
                continue;
            }

            LINE head( line, line.CLine().Slice( run.first, run.last + 1 ) );
            head.SetWidth( run.width );
            head.ClearLinks();

            NODE* attempt = top->Branch();

            for( int index = run.first; index <= run.last; ++index )
                attempt->Remove( links[index] );

            bool  isKept = false;
            NODE* laid = nullptr;

            {
                MOVE_DEADLINE::SCOPE step = startStep();
                SHOVE                shove( attempt, this );
                shove.SetDefaultShovePolicy( SHOVE::SHP_SHOVE );
                shove.AddHeads( head, SHOVE::SHP_SHOVE );

                // The run stays where it is: a shove that had to move it would be a reroute, not a retrace
                if( shove.Run() == SHOVE::SH_OK
                    && ( !shove.HeadsModified()
                         || shove.GetModifiedHead( 0 ).CLine().CompareGeometry( head.CLine() ) ) )
                {
                    laid = shove.CurrentNode()->Branch();
                    laid->Add( head );

                    // Each new segment takes the place of the one it retraces, so the board's track is updated, not
                    // removed and added again: it keeps its identity and its undo history
                    const std::vector<LINKED_ITEM*>& laidLinks = head.Links();

                    if( static_cast<int>( laidLinks.size() ) == run.last - run.first + 1 )
                    {
                        for( size_t index = 0; index < laidLinks.size(); ++index )
                            laidLinks[index]->SetParent( links[run.first + index]->Parent() );
                    }

                    // The run still meets what it met at each end: a shove that moved the next segment of its track
                    // away, or a via it ends on, would cut the track.  A guard: no known case reaches it, since the
                    // shove keeps a pushed line's ends where they were (ARunEndingOnAViaStaysJoinedToIt)
                    isKept = true;

                    for( const VECTOR2I& end : { head.CPoint( 0 ), head.CLastPoint() } )
                    {
                        const JOINT* before = top->FindJoint( end, head.Layer(), head.Net() );
                        const JOINT* after = laid->FindJoint( end, head.Layer(), head.Net() );

                        if( before && ( !after || after->LinkCount() < before->LinkCount() ) )
                            isKept = false;
                    }

                    // Nothing this run laid or moved may collide, the pushed neighbors included
                    for( ITEM* item : addedSince( laid, top ) )
                    {
                        if( laid->CheckColliding( item ) )
                        {
                            isKept = false;
                            break;
                        }
                    }
                }
            }

            if( isKept )
            {
                top = laid;
                result.retracedRuns++;
            }
            else
            {
                attempt->KillChildren();
                delete attempt;

                for( int index = run.first; index <= run.last; ++index )
                {
                    if( links[index]->BoardItem() )
                        result.refused.emplace_back( links[index]->BoardItem(), RETRACE_RESULT::REFUSAL::NO_ROOM );
                }
            }
        }
    }

    if( result.HasChanges() )
    {
        CommitRouting( top );
    }
    else
    {
        first->KillChildren();
        delete first;
    }

    return result;
}

} // namespace PNS
