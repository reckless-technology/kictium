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

#ifndef ZONE_POUR_RULES_H
#define ZONE_POUR_RULES_H

#include <wx/string.h>

class DRC_RULE_DOCUMENT;
class DRC_RULE_VIEW;
class ZONE;


/**
 * The Polygon Pour Manager's New Clearance Rule and New Connect Style (Altium's, #298): a rule for one pour, or for
 * every pour of its class (`ZONE::GetPourClass`), added to the design rules document as the Rule Wizard adds one, so
 * it is an ordinary custom rule of the project's `.kicad_dru`, shown and edited in Design Rules like any other. The
 * rule is given the highest priority of its kind, as a rule written for one pour is meant to win.
 *
 * The rule's condition names the pour as A; the engine tries a condition with its two items both ways round, so the
 * rule holds whichever side the pour is on.
 */
namespace POLYGON_POURS
{

/// What a new rule is written for
enum class RULE_SCOPE
{
    THIS_POUR, ///< the pour, by its name
    POUR_CLASS ///< every pour of the pour's class
};

/**
 * The rule's condition: `A.Type == 'Zone' && A.Name == '<name>'`, or `A.Type == 'Zone' &&
 * A.customProperty('kictium_pour_class') == '<class>'`. Empty when there is no name or class, or it holds a quote,
 * which the rules language cannot write inside a string.
 */
wxString PourRuleCondition( const ZONE& aPour, RULE_SCOPE aScope );

/// A rule name that says where the rule came from, `Pour_<name>_<aWhat>` or `PourClass_<class>_<aWhat>`, made unique
wxString PourRuleName( const DRC_RULE_DOCUMENT& aDocument, const ZONE& aPour, RULE_SCOPE aScope,
                       const wxString& aWhat );

/// Add a clearance rule of \a aClearance (internal units). Returns the rule's index, or -1 when none can be written.
int AddPourClearanceRule( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const ZONE& aPour, RULE_SCOPE aScope,
                          int aClearance );

/**
 * Add a Polygon Connect Style rule of \a aStyle, `thermal_reliefs`, `solid` or `none` as the rules language spells it
 * (`DRC_POLYGON_CONNECT`), with the board's usual relief gap and spokes. Returns the rule's index, or -1.
 */
int AddPourConnectStyleRule( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const ZONE& aPour, RULE_SCOPE aScope,
                             const wxString& aStyle );

} // namespace POLYGON_POURS

#endif // ZONE_POUR_RULES_H
