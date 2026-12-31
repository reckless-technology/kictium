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

#ifndef ALTIUM_SHEET_NETS_H_
#define ALTIUM_SHEET_NETS_H_

#include <map>
#include <vector>

#include <wx/string.h>

#include <math/vector2d.h>

class SCH_ITEM;
class SCH_LINE;
class SCH_SCREEN;


/**
 * What a sheet's drawing connects by touching: its wires, or its buses, with the labels, sheet entries and pins on
 * them, in the pieces that touch. Pieces joined by name alone are what a writer for Altium has to look for, as Altium
 * does not join every kind of name KiCad does.
 */
class ALTIUM_SHEET_PIECES
{
public:
    /**
     * @param aIsBus picks the buses of the sheet, else its wires.
     */
    ALTIUM_SHEET_PIECES( const SCH_SCREEN& aScreen, bool aIsBus );

    /// The piece a label, sheet entry or wire of the screen is of
    int PieceOf( const SCH_ITEM* aItem ) const;

    /// The wires or buses of a piece, none for one that is a label or sheet entry lying on a pin, or on nothing
    const std::vector<const SCH_LINE*>& LinesOf( int aPiece ) const;

    /// The labels and sheet entries of the sheet, of every piece
    const std::vector<const SCH_ITEM*>& Names() const { return m_names; }

    /// True where a wire or bus of another piece runs through the point, or a label, entry or pin of one lies on it
    bool IsOfOtherPiece( const VECTOR2I& aPoint, int aPiece ) const;

private:
    int  find( int aNode ) const;
    void join( int aFirst, int aSecond );

    std::vector<const SCH_LINE*>                        m_lines;
    std::vector<const SCH_ITEM*>                        m_names;
    std::vector<std::pair<VECTOR2I, int>>               m_points; // of names and pins, with their node
    std::map<const SCH_ITEM*, int>                      m_nodes;
    mutable std::vector<int>                            m_parents;
    mutable std::map<int, std::vector<const SCH_LINE*>> m_linesOfPiece;
};


/// A net label the writer adds, to join by name in Altium what KiCad's connectivity already joins
struct ALTIUM_JOIN_LABEL
{
    wxString m_text;
    VECTOR2I m_position;
    bool     m_isVertical = false;

    /// The port it is added for, whose text it takes its size from
    const SCH_ITEM* m_port = nullptr;
};


/**
 * The net labels a sheet needs where a port shares its name with a net label or port on wires or buses it does not
 * touch: KiCad joins those, Altium only net labels among themselves. Each such port gets a net label of the name on
 * its own wire, or at its connection point where it has no wire.
 *
 * @param aPortLabels are the labels of the screen which are written as ports.
 */
std::vector<ALTIUM_JOIN_LABEL> AltiumJoinLabels( const SCH_SCREEN&                   aScreen,
                                                 const std::vector<const SCH_ITEM*>& aPortLabels );

#endif // ALTIUM_SHEET_NETS_H_
