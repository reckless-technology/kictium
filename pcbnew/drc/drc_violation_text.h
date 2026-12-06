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

#ifndef DRC_VIOLATION_TEXT_H
#define DRC_VIOLATION_TEXT_H

#include <vector>

#include <eda_units.h>
#include <math/vector2d.h>
#include <wx/string.h>

#include <drc/drc_item.h>

class BOARD;
class BOARD_ITEM;
class DRC_VIOLATION_INDEX;


/**
 * The violation texts in Altium's form (design sections 5.4 and 5.5), built from a violation's recorded
 * measurement in the user's units and never from its translated message.
 *
 * The functions are pure: the same violation, board and units give the same text, so they are tested without a window.
 */
namespace DRC_VIOLATION_TEXT
{
/// The most violation lines the hover list shows before "and n more"
constexpr int HOVER_LINE_LIMIT = 30;

/// One object of a violation, as the texts name it
struct OBJECT
{
    wxString m_type;     ///< "Track", "Via", "Pad C13-2", "Component U1"
    wxString m_layers;   ///< "F.Cu", or "F.Cu - B.Cu" for an object on several copper layers
    wxString m_net;      ///< The net's name, empty when the object has none
    VECTOR2I m_position; ///< Internal units
};

/// Describe a board item for the texts
OBJECT DescribeObject( const BOARD_ITEM* aItem );

/**
 * A length in internal units as Altium writes one: the unit's suffix without a space, at most three decimals for mils,
 * four for millimeters, trailing zeros dropped ("98.413mil", "20mil", "1.12mm"). Independent of the locale. Units
 * other than mils, inches and micrometers are written in millimeters.
 */
wxString FormatLength( double aInternalUnits, EDA_UNITS aUnits );

/// A point as "(6075mil,4196.85mil)", or with a space after the comma when \a aSpaced
wxString FormatPosition( const VECTOR2I& aPosition, EDA_UNITS aUnits, bool aSpaced = false );

/// A measurement's value in its own kind of unit: a length, an area ("mil²"), a volume, an angle or a plain number
wxString FormatMeasuredValue( double aValue, DRC_MEASUREMENT::TYPE aType, EDA_UNITS aUnits );

/**
 * "(actual < required)", or "(actual > required)" when the actual value is the larger (a maximum exceeded).
 */
wxString FormatMeasurement( const DRC_MEASUREMENT& aMeasurement, EDA_UNITS aUnits );

/// The kind's long name ("Clearance Constraint"), or the violation's own error text for a code no kind reports
wxString KindName( const DRC_ITEM& aViolation );

/// The Messages panel's Class column: "Clearance Constraint Violation"
wxString ClassText( const DRC_ITEM& aViolation );

/**
 * The hover line: "Clearance Constraint (5mil < 8mil) Between Track on F.Cu And Via on F.Cu - B.Cu", or with one
 * object "Width Constraint (4mil < 6mil) Track on F.Cu". A violation with no measurement has no bracket.
 */
wxString HoverLine( const DRC_ITEM& aViolation, const BOARD& aBoard, EDA_UNITS aUnits );

/**
 * The Messages panel's message: "Clearance Constraint: (5mil < 8mil) Between Track(1200mil,3400mil) on F.Cu And
 * Via(1210mil,3400mil) on F.Cu - B.Cu"; the objects carry their positions.
 */
wxString MessageText( const DRC_ITEM& aViolation, const BOARD& aBoard, EDA_UNITS aUnits );

/// The detail pane's line for one object: "Track on F.Cu, net GND, at (1200mil, 3400mil)"
wxString ObjectDetailLine( const OBJECT& aObject, EDA_UNITS aUnits );

/**
 * The hover lines for one board item: one per violation it takes part in, in marker order, cut at
 * \a aLimit with a last line "and n more".
 */
std::vector<wxString> HoverLines( const DRC_VIOLATION_INDEX& aIndex, const BOARD& aBoard, const KIID& aItemId,
                                  EDA_UNITS aUnits, int aLimit = HOVER_LINE_LIMIT );

/**
 * The hover lines of several items at once (the object under the cursor and the footprint it belongs to), a violation
 * that names more than one of them listed once, cut at \a aLimit with "and n more".
 */
std::vector<wxString> HoverLines( const DRC_VIOLATION_INDEX& aIndex, const BOARD& aBoard,
                                  const std::vector<KIID>& aItemIds, EDA_UNITS aUnits, int aLimit = HOVER_LINE_LIMIT );

/// How the detail box and the Messages detail name the rule that decided a violation: "Rule: Clearance_HV",
/// "Net class: HV", "Rule: board setup default". Empty when no rule did.
wxString RuleText( const DRC_RULE_IDENTITY& aIdentity );

/**
 * The lines of the detail box of a violation: the rule, the kind, what was measured and what was required, each
 * object with its layers, net and position, and the layers all of them are on.
 */
std::vector<wxString> DetailLines( const DRC_ITEM& aViolation, const BOARD& aBoard, EDA_UNITS aUnits );

/// The label of a right-click submenu entry: "Violation 1: Clearance Constraint (5mil < 8mil)"
wxString MenuLabel( const DRC_ITEM& aViolation, int aNumber, EDA_UNITS aUnits );
} // namespace DRC_VIOLATION_TEXT

#endif // DRC_VIOLATION_TEXT_H
