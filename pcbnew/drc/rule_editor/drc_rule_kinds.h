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

#ifndef DRC_RULE_KINDS_H
#define DRC_RULE_KINDS_H

#include <vector>

#include <wx/string.h>

#include <drc/drc_constraint_types.h>

#include "drc_rule_editor_enums.h"


/// The groups of the rule tree, in the order the tree lists them
enum class DRC_RULE_CATEGORY
{
    ELECTRICAL,
    ROUTING,
    MASK,
    PLANE,
    MANUFACTURING,
    HIGH_SPEED,
    PLACEMENT,
    CUSTOM
};


/// One value per row of the catalog; the order is the order of the tree inside each category
enum class DRC_RULE_KIND_ID
{
    CLEARANCE,
    SHORT_CIRCUIT,
    UNROUTED_NET,
    CREEPAGE_DISTANCE,
    HOLE_CLEARANCE,
    PHYSICAL_CLEARANCE,

    WIDTH,
    ROUTING_VIA_STYLE,
    DIFF_PAIRS_ROUTING,

    SOLDER_MASK_EXPANSION,
    PASTE_MASK_EXPANSION,

    POLYGON_CONNECT_STYLE,
    POWER_PLANE_CONNECT_STYLE,
    POWER_PLANE_CLEARANCE,

    MINIMUM_ANNULAR_RING,
    HOLE_SIZE,
    HOLE_TO_HOLE_CLEARANCE,
    MINIMUM_SOLDER_MASK_SLIVER,
    SILK_TO_SOLDER_MASK_CLEARANCE,
    SILK_TO_SILK_CLEARANCE,
    BOARD_OUTLINE_CLEARANCE,
    ACUTE_ANGLE,
    NET_ANTENNAE,
    TEXT_HEIGHT_AND_THICKNESS,
    CONNECTION_WIDTH,
    HOLE_ASPECT_RATIO,
    MICROVIA_STACK_DEPTH,

    LENGTH,
    MATCHED_LENGTH,
    DAISY_CHAIN_STUB_LENGTH,
    MAXIMUM_VIA_COUNT,
    VIAS_UNDER_SMD,
    RETURN_PATH,

    COMPONENT_CLEARANCE,
    COMPONENT_ORIENTATIONS,
    PERMITTED_LAYERS,

    CUSTOM
};


/**
 * A row of the kind catalog (design section 3.2).
 *
 * A kind that only restricts another to a scope (Power Plane Clearance is Clearance on plane layers) names that kind
 * in #m_variantOf and owns no constraint of its own; the view tells the two apart by the rule's layers or condition.
 */
struct DRC_RULE_KIND
{
    DRC_RULE_KIND_ID  m_id;
    DRC_RULE_CATEGORY m_category;

    /// The name in the tree and in violation class text, as Altium spells it
    const wxChar* m_name;

    /// The name in the Rule Wizard's tree
    const wxChar* m_longName;

    /**
     * The name the Altium importer and exporter give the kind, or an empty string for a kind they never write. The
     * name is the one the importer's translate() and the exporter's kind table use.
     */
    const wxChar* m_altiumRecordName;

    /// What the kind's attributes are called, for the table's summary column
    const wxChar* m_attributeSummary;

    /// The pages (and so the loaded rule entries) that edit this kind
    std::vector<DRC_RULE_EDITOR_CONSTRAINT_NAME> m_panelTypes;

    /// Constraints this kind owns: each constraint is owned by exactly one non-variant kind
    std::vector<DRC_CONSTRAINT_T> m_ownedConstraints;

    /// Constraints a rule of this kind also sets, whose owner is another kind
    std::vector<DRC_CONSTRAINT_T> m_sharedConstraints;

    /// Violation codes (PCB_DRC_CODE values) reported for this kind
    std::vector<int> m_violationCodes;

    /// True when the kind has one scope, not two
    bool m_isUnary;

    /// True for a kind Altium has not got
    bool m_isKiCadKind;

    /// True for a kind with no rules to edit: one fixed, read-only row
    bool m_isFixedRow;

    /// The kind this one is a scoped form of, or the kind itself when it is not a variant
    DRC_RULE_KIND_ID m_variantOf;

    wxString GetName() const;
    wxString GetLongName() const;
    wxString GetAttributeSummary() const;

    bool IsVariant() const { return m_variantOf != m_id; }
};


/**
 * A row of the checker's Rules To Check pages for violations that no rule kind reports: footprint, parity and the
 * like. Together with the kinds, the rows cover every violation code that has a severity.
 */
struct DRC_CHECK_ROW
{
    const wxChar*    m_name;
    std::vector<int> m_violationCodes;

    wxString GetName() const;
};


/**
 * The catalog of rule kinds. The editor's tree, the wizard, the Priorities drop-down, the checker's Rules To Check
 * pages, the violation class text and the link from a violation to its rule read this and nothing else.
 */
class DRC_RULE_KINDS
{
public:
    /// Every kind, in tree order (category, then catalog order)
    static const std::vector<DRC_RULE_KIND>& All();

    static const DRC_RULE_KIND& Get( DRC_RULE_KIND_ID aId );

    /// The kinds of one category, in tree order
    static std::vector<const DRC_RULE_KIND*> InCategory( DRC_RULE_CATEGORY aCategory );

    static wxString CategoryName( DRC_RULE_CATEGORY aCategory );

    /// The kind whose Altium name is aName, or nullptr
    static const DRC_RULE_KIND* FindByName( const wxString& aName );

    /// The kind the importer and exporter call aRecordName, or nullptr
    static const DRC_RULE_KIND* FindByAltiumRecordName( const wxString& aRecordName );

    /**
     * Altium rule names the importer or exporter writes that have no kind here, because KiCad has no check for them
     * (design section 3.2, "would need engine work" and "out of scope").
     */
    static const std::vector<wxString>& UnsupportedAltiumRecordNames();

    /// The non-variant kind the loaded entries of aPanel belong to
    static const DRC_RULE_KIND& ForPanelType( DRC_RULE_EDITOR_CONSTRAINT_NAME aPanel );

    /// The non-variant kind that owns aConstraint, or the Custom kind when no kind does
    static const DRC_RULE_KIND& ForConstraint( DRC_CONSTRAINT_T aConstraint );

    /// The kind that reports a violation code, or nullptr when the code belongs to a check row
    static const DRC_RULE_KIND* ForViolationCode( int aCode );

    /// The Rules To Check rows for the codes no kind reports
    static const std::vector<DRC_CHECK_ROW>& CheckRows();

    /// The check row that holds a violation code, or nullptr
    static const DRC_CHECK_ROW* CheckRowForViolationCode( int aCode );

    /**
     * True when a violation code describes geometry on the board, so that the overlay shows its objects (recolor and
     * pattern). Every code a kind reports is geometric, and so are the board outline, zone, pad and via checks and the
     * courtyard overlap. The codes that do not are those of the library issues, the schematic parity, the footprint
     * type and attribute checks, the net chain and tuning checks and the generic ones: they appear in the Messages panel
     * and as the marker's own glyph, as Altium shows only rule violations on the board.
     */
    static bool IsGeometricViolation( int aCode );

    /// "Clearance Constraint Violation", the text the Messages panel puts on a violation of a kind
    static wxString ViolationClassText( const DRC_RULE_KIND& aKind );

    /// The kind's name with everything but letters and digits dropped: "RoutingViaStyle", the prefix of a rule's name
    static wxString RuleNameStem( const DRC_RULE_KIND& aKind );
};

#endif // DRC_RULE_KINDS_H
