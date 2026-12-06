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

#ifndef DRC_RULE_TEXTS_H
#define DRC_RULE_TEXTS_H

#include <vector>

#include <wx/string.h>

class DRC_RULE_DOCUMENT;
class DRC_RULE_VIEW;


/**
 * The rules editor's two text forms, with no GUI (design section 4.1): the Report of a table, and the whole rule
 * document as text, which the person may edit and which then parses back into the document.
 */
class DRC_RULE_TEXTS
{
public:
    /**
     * A table of the view's rows as text: a title, then a header line and one line per row with the columns the
     * editor shows (Name, Priority, Enabled, Type, Category, Scope, Attributes), each padded to its widest cell.
     *
     * @param aTitle is the first line, such as the name of the kind.
     * @param aRows are indices into the view's rows, in the order the table shows them.
     */
    static wxString Report( const DRC_RULE_VIEW& aView, const DRC_RULE_DOCUMENT& aDocument, const wxString& aTitle,
                            const std::vector<int>& aRows );

    /**
     * Check rules text with the rules parser.
     *
     * @return the parser's message, with its line and column, or an empty string when the text parses.
     */
    static wxString CheckSyntax( const wxString& aText );

    /**
     * Replace the document's rules with the rules of aText.
     *
     * Nothing is changed when the text does not parse, or parses and cannot be read into rules the editor holds.
     *
     * @param aError receives what is wrong when this returns false.
     */
    static bool Apply( DRC_RULE_DOCUMENT& aDocument, const wxString& aText, wxString* aError );
};

#endif // DRC_RULE_TEXTS_H
