/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#ifndef PCB_FIND_SIMILAR_H
#define PCB_FIND_SIMILAR_H

#include <vector>

#include <wx/string.h>

class BOARD;
class EDA_ITEM;
class FIND_SIMILAR;

/**
 * Every object on a board that Find Similar Objects can look at: tracks, vias, footprints with their pads, fields,
 * graphics and zones, the board's own drawings and zones, and groups.
 */
std::vector<EDA_ITEM*> CollectFindSimilarCandidates( BOARD* aBoard );


/// The rules of a Find Similar search written as a query expression.
struct FIND_SIMILAR_EXPRESSION
{
    /// The expression, in the language of custom rules and Find by Properties; "true" when no row is set
    wxString m_text;

    /// The names of the rows the expression language cannot say, which the expression leaves out
    std::vector<wxString> m_skippedRows;
};


/**
 * Write the rows of a search as one query expression: every Same row becomes `A.Property == value` and every Different
 * row `A.Property != value`, joined by `&&`, in the rows' order.  The expression can be pasted into a custom rule.
 *
 * Lengths are written in millimeters and angles in degrees, so the text does not depend on the editor's units.
 */
FIND_SIMILAR_EXPRESSION BuildFindSimilarExpression( const FIND_SIMILAR& aCriteria );


/**
 * Run a query expression over objects and return the ones it is true for.
 *
 * @param aError receives the compiler's message when the expression does not compile.
 * @return false when the expression does not compile; aMatches is then empty.
 */
bool SelectByExpression( const wxString& aExpression, const std::vector<EDA_ITEM*>& aCandidates,
                         std::vector<EDA_ITEM*>& aMatches, wxString& aError );

#endif
