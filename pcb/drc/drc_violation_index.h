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

#ifndef DRC_VIOLATION_INDEX_H
#define DRC_VIOLATION_INDEX_H

#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <kiid.h>

#include <drc/drc_item.h>
#include <drc/rule_editor/drc_rule_kinds.h>

class BOARD;
class BOARD_ITEM;
class PCB_MARKER;
class DRC_RULE_VIEW;


/**
 * Maps each board item to the violations it takes part in (design section 5.6).
 *
 * The overlay, the hover lines and the context menu read this; it holds no state of its own beyond the map, so it is
 * rebuilt from the board's markers whenever they change. Excluded (waived) markers are left out unless asked for.
 */
/**
 * A rule to open in the rules editor: its identity, and the kind of constraint that named it, which a net class or a
 * board default row needs to be found (a custom rule is found by its name alone). It is the parameter of the rules
 * editor action, and what a link in a resolution report carries.
 */
struct DRC_RULE_REFERENCE
{
    DRC_RULE_IDENTITY               m_identity;
    std::optional<DRC_RULE_KIND_ID> m_kind;

    bool operator==( const DRC_RULE_REFERENCE& aOther ) const = default;
};


class DRC_VIOLATION_INDEX
{
public:
    /// Build the index of \a aBoard's markers, in the board's marker order
    explicit DRC_VIOLATION_INDEX( const BOARD* aBoard = nullptr, bool aIncludeExcluded = false );

    /// Forget the old contents and read \a aBoard's markers again; a null board empties the index
    void Rebuild( const BOARD* aBoard, bool aIncludeExcluded = false );

    /// Every indexed marker once, in the board's marker order
    const std::vector<PCB_MARKER*>& Markers() const { return m_markers; }

    /// The markers that name \a aItemId as the main or the auxiliary item; empty for an item with none
    const std::vector<PCB_MARKER*>& MarkersFor( const KIID& aItemId ) const;

    /**
     * The ids whose violations belong to \a aItem: its own, and for a pad its footprint's (a violation of a whole
     * footprint is shown on its pads).
     */
    static std::vector<KIID> IdsFor( const BOARD_ITEM* aItem );

    /// The markers of every id of #IdsFor, each once
    std::vector<PCB_MARKER*> MarkersForItem( const BOARD_ITEM* aItem ) const;

    bool HasViolations( const KIID& aItemId ) const { return !MarkersFor( aItemId ).empty(); }

    /// The DRC record behind a marker, or nullptr when the marker is not a DRC one
    static std::shared_ptr<DRC_ITEM> RecordOf( const PCB_MARKER* aMarker );

    /**
     * The row of \a aView that decided a violation, or -1 when none did (a local override, a rule that is
     * no longer there, a check with no kind). The row is looked up by identity, so it is the same row after the
     * rules have been reloaded. A custom rule is found by name among every row of the document, a net class by its
     * class in the rows of the violation's kind, and a board default as that kind's default row.
     */
    static int ResolveRuleRow( const DRC_RULE_IDENTITY& aIdentity, int aViolationCode, const DRC_RULE_VIEW& aView );

    /// The same, for a kind already known (a resolution report names the constraint, not a violation)
    static int ResolveRuleRow( const DRC_RULE_IDENTITY& aIdentity, std::optional<DRC_RULE_KIND_ID> aKind,
                               const DRC_RULE_VIEW& aView );

    /// The reference a report's link names: its identity, and the kind of its constraint
    static DRC_RULE_REFERENCE RuleReferenceOf( const DRC_RULE_LINK& aLink );

    /// The reference of the rule that decided \a aViolation, or none when none did
    static std::optional<DRC_RULE_REFERENCE> RuleReferenceOf( const DRC_ITEM& aViolation );

private:
    std::vector<PCB_MARKER*>                 m_markers;
    std::map<KIID, std::vector<PCB_MARKER*>> m_byItem;
};

#endif // DRC_VIOLATION_INDEX_H
