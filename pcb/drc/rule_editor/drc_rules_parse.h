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
#ifndef DRC_RULES_PARSE_H
#define DRC_RULES_PARSE_H

#include <memory>
#include <vector>

#include <wx/string.h>

class DRC_RULE;

/**
 * The version line the rules editor gives rules text that has none, as the rules file loader does. The parser reads
 * the number only to tell a file too recent for it, so any number up to its own parses alike.
 */
inline const wxString DRC_RULES_VERSION_LINE = wxS( "(version 2)\n" );

/// Rules text parsed by #ParseDrcRulesText: its rules, or what is wrong with it.
struct DRC_RULES_PARSE_RESULT
{
    std::vector<std::shared_ptr<DRC_RULE>> rules;
    bool                                   isParsed = true;
    wxString                               problem; ///< the parser's message, with its line and column, if not parsed
};

/**
 * Whether rules text starts with its version line, as the rules file loader decides it: the first expression, past
 * whitespace and lines whose first character is '#', is (version ...). The word inside a string or a comment is not.
 */
bool HasDrcRulesVersionLine( const wxString& aText );

/**
 * Parse rules text the way the rules editor does everywhere (#874): with #DRC_RULES_VERSION_LINE before it when it has
 * no version line of its own. Nothing is thrown: a text that does not parse gives no rules and the parser's problem.
 * A line number in the problem counts the version line, when one was added.
 *
 * @param aSource names the text in the parser's messages.
 */
DRC_RULES_PARSE_RESULT ParseDrcRulesText( const wxString& aText, const wxString& aSource );

#endif // DRC_RULES_PARSE_H
