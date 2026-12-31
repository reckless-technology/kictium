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

#ifndef ALTIUM_PCB_CUSTOM_RULES_H
#define ALTIUM_PCB_CUSTOM_RULES_H

#include "altium_pcb_rule_records.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#include <wx/string.h>

class BOARD;

/// The custom rules of a board (its .kicad_dru) as Altium design rules (#1235)
namespace ALTIUM_PCB_WRITING
{

/// The largest value an Altium rule writes where the board has no limit: 10000 mil
constexpr int NO_LIMIT = 254000000;


/// The footprints of one name the file holds, by the libraries they come from
struct FOOTPRINT_NAMES
{
    wxString           name; ///< as the file writes it
    std::set<wxString> libraries;
};


/// What the file being written holds, by which a condition can name it, and the board's values that fill in what a
/// custom rule leaves out
struct CUSTOM_RULE_CONTEXT
{
    // Each name as the file writes it, found by the name in lower case, which is how a condition compares
    std::map<wxString, wxString>        nets;
    std::map<wxString, wxString>        netClasses;
    std::map<wxString, wxString>        componentClasses;
    std::map<wxString, wxString>        copperLayers;
    std::map<wxString, FOOTPRINT_NAMES> footprints;

    int trackMinimum = 0; ///< the board's smallest track width
    int trackWidth = 0;   ///< the default net class's
    int viaMinimum = 0;   ///< the board's smallest via diameter
    int viaDiameter = 0;  ///< the default net class's
    int drillMinimum = 0; ///< the board's smallest hole
    int viaDrill = 0;     ///< the default net class's
    int thermalGap = 0;   ///< the board's thermal relief gap
    int spokeWidth = 0;   ///< and spoke width

    std::string copperScope; ///< the scope of everything on copper, which an edge clearance is for

    std::vector<int> otherClearances; ///< the clearances of the net classes, zones and board
};


/// One record of Rules6
struct CUSTOM_RECORD
{
    std::string kind;
    std::string scope1;
    std::string scope2;
    std::string extra; ///< the properties of the kind, each led by a bar
    std::string netScope;
};


/// The custom rules as they are written
struct CUSTOM_RULES
{
    std::vector<CUSTOM_RECORD> records;    ///< highest priority first
    std::vector<CLASS_RECORD>  padClasses; ///< the pad classes the records name
    std::map<wxString, int>    losses;     ///< what is not written, by the sentence that names it
};


/**
 * The custom rules of \a aBoard, read with the program's own rules parser, so that a comment is not a rule.
 *
 * A rule file's last matching rule wins and Altium's priority 1 does, so the records come in the reverse of the file's
 * order.  A rule, or one constraint of it, that Altium cannot say exactly is left out and counted in the losses: a rule
 * with a part of its condition missing would allow what the board forbids.
 */
CUSTOM_RULES customRules( const BOARD& aBoard, const CUSTOM_RULE_CONTEXT& aContext );

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_CUSTOM_RULES_H
