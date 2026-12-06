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

#ifndef DRC_POLYGON_CONNECT_H
#define DRC_POLYGON_CONNECT_H

#include <optional>

#include <wx/string.h>


/**
 * The four values of a Polygon Connect Style rule (design section 3.2): how a zone joins a pad, the gap of a thermal
 * relief, the width of its spokes and the fewest spokes that must be left. A Power Plane Connect Style rule is the
 * same four values with a layer clause on plane layers, which the rule text keeps.
 *
 * The values are read from, and written into, the text of a rule, leaving everything else in it as it was: the
 * condition, the layer clause, comments and clauses of other constraints.
 */
struct DRC_POLYGON_CONNECT
{
    /// thermal_reliefs, solid or none, as the rules language spells it
    std::optional<wxString> m_style;

    std::optional<int> m_reliefGap;     ///< Internal units
    std::optional<int> m_spokeWidth;    ///< Internal units
    std::optional<int> m_minimumSpokes; ///< A count

    bool operator==( const DRC_POLYGON_CONNECT& aOther ) const = default;

    /// The text of the style, as the rules language spells it
    static const wxChar* const STYLE_RELIEF;
    static const wxChar* const STYLE_SOLID;
    static const wxChar* const STYLE_NONE;

    /// The values a rule text sets. A constraint the text does not set is left empty.
    static DRC_POLYGON_CONNECT Read( const wxString& aRuleBody );

    /**
     * The rule body with these values in it: a clause the text has is changed in place, one it lacks is added at the
     * end, and a value left empty removes its clause.
     */
    static wxString Write( const wxString& aRuleBody, const DRC_POLYGON_CONNECT& aValues );

    /**
     * True when the body sets at least one of the four constraints and no other constraint, so the panel can show it
     * whole. A rule that also sets a clearance is shown as text.
     */
    static bool IsConnectBody( const wxString& aRuleBody );

    /// The body of a new rule: thermal reliefs with the board's usual gap and spokes
    static wxString DefaultBody();
};

#endif // DRC_POLYGON_CONNECT_H
