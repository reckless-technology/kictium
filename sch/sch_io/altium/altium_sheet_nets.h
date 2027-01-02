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

#include <optional>
#include <map>
#include <set>
#include <vector>

#include <string>

#include <wx/string.h>

#include <core/typeinfo.h>
#include <math/box2.h>
#include <math/vector2d.h>

class SCH_BUS_WIRE_ENTRY;
class SCH_ITEM;
class SCH_LINE;
class SCHEMATIC;
class SCH_SCREEN;
class SCH_SHEET;
class SCH_SHEET_PIN;


/**
 * A sheet's drawing as the writer has it: what is on its screen, and what is drawn for the Altium files alone, which
 * the screen does not hold. An entry of a sheet symbol among the latter has the symbol as its parent. What the
 * screen holds and the files draw otherwise is left out.
 */
class ALTIUM_DRAWING
{
public:
    ALTIUM_DRAWING( const SCH_SCREEN& aScreen, std::vector<SCH_ITEM*> aAdded = {},
                    std::set<const SCH_ITEM*> aLeftOut = {} ) :
            m_screen( aScreen ),
            m_added( std::move( aAdded ) ),
            m_leftOut( std::move( aLeftOut ) )
    {
    }

    const SCH_SCREEN& Screen() const { return m_screen; }

    /// Every item, those of the screen first
    std::vector<SCH_ITEM*> Items() const;

    std::vector<SCH_ITEM*> OfType( KICAD_T aType ) const;

    /// The items whose bounding boxes meet a box
    std::vector<SCH_ITEM*> Overlapping( const BOX2I& aBox ) const;

    /// The entries of a sheet symbol on this drawing
    std::vector<SCH_SHEET_PIN*> PinsOf( const SCH_SHEET& aSheet ) const;

private:
    const SCH_SCREEN&         m_screen;
    std::vector<SCH_ITEM*>    m_added;
    std::set<const SCH_ITEM*> m_leftOut;
};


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
    ALTIUM_SHEET_PIECES( const ALTIUM_DRAWING& aScreen, bool aIsBus );

    /// The piece a label, sheet entry or wire of the screen is of
    int PieceOf( const SCH_ITEM* aItem ) const;

    /// The piece of a line, label, entry or pin at a point, -1 where there is none
    int PieceAt( const VECTOR2I& aPoint ) const;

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

    /// Where a port or sheet entry has no bus to be labelled, a short one from here to the label is drawn for it
    std::optional<VECTOR2I> m_busStart;
};


/// True for the name of a bus, a vector or a group; the braces of a text variable are not a group's
bool AltiumIsBusName( const wxString& aText );


/**
 * A bus name as Altium is to read it: the range of a vector bus ascending. Altium matches the members of two names
 * first to first, so a reversed range joins the wrong nets, where KiCad reads it as the ascending one.
 */
wxString AltiumBusName( const wxString& aText );

/**
 * The net labels a sheet needs for Altium to join what KiCad joins. A port or sheet entry gets a net label where it
 * shares its name with a net label or port on wires or buses it does not touch: KiCad joins those, Altium only net
 * labels among themselves. A bus without a net label whose members the sheet uses gets one of the name of its port or
 * entry. The label is on the wire or bus, or at the connection point where there is none.
 *
 * @param aPortLabels are the labels of the screen which are written as ports.
 * @param aMemberNamers are ports and sheet entries that name a member of a signal harness, whose wire gets a net label
 *                      whatever else bears the name.
 */
std::vector<ALTIUM_JOIN_LABEL> AltiumJoinLabels( const ALTIUM_DRAWING&               aScreen,
                                                 const std::vector<const SCH_ITEM*>& aPortLabels,
                                                 const std::set<const SCH_ITEM*>&    aMemberNamers = {},
                                                 std::vector<wxString>*              aUntied = nullptr );

/**
 * The harness types of a project, Altium's name for a kind of bundle and the nets it holds: its ".Harness" file.
 * A group bus is written as a signal harness of such a type, buses that hold the same members sharing one.
 */
class ALTIUM_HARNESS_TYPES
{
public:
    /**
     * The name of the type that holds the nets \a aEntries: that of a type which has them already, in whatever order,
     * else \a aName, with a number where other nets have taken that.
     */
    wxString Add( const wxString& aName, const std::vector<wxString>& aEntries );

    bool IsEmpty() const { return m_types.empty(); }

    /// The types given another name than the one asked for, because that differs from another type's only in case:
    /// each name asked for, with the name given
    const std::vector<std::pair<wxString, wxString>>& Renamed() const { return m_renamed; }

    /// The text of the .Harness file: a line for each type, its name and its entries
    std::string Text() const;

private:
    std::vector<std::pair<wxString, std::vector<wxString>>> m_types;
    std::vector<std::pair<wxString, wxString>>              m_renamed;
};


/// A harness connector, with a wire at each entry and on it a net label for each name of the entry's net
struct ALTIUM_HARNESS_CONNECTOR
{
    VECTOR2I                           m_position; ///< its top left
    VECTOR2I                           m_size;
    int                                m_stubLength = 0;
    wxString                           m_type;
    std::vector<wxString>              m_entries;
    std::vector<std::vector<wxString>> m_netNames; ///< the names of the net of each entry, its own first
    std::vector<VECTOR2I>              m_line;     ///< the harness line from the connector to its bus
    wxString                           m_busName;  ///< a net label on the line, empty for none
};


/// The name and harness type a port, sheet entry or net label on a group bus is written with
struct ALTIUM_BUS_NAME
{
    wxString m_name; ///< empty for a net label which is not written
    wxString m_type;
};


/// What of a sheet is written as signal harness, which is how Altium carries a group of differently named nets
struct ALTIUM_SHEET_HARNESSES
{
    std::set<const SCH_LINE*>                  m_lines;      ///< buses written as harness lines
    std::set<const SCH_BUS_WIRE_ENTRY*>        m_busEntries; ///< of those, not written
    std::map<const SCH_ITEM*, ALTIUM_BUS_NAME> m_names;
    std::vector<ALTIUM_HARNESS_CONNECTOR>      m_connectors;
    std::map<wxString, int>                    m_notKept;      ///< what a harness cannot hold, by name
    std::set<const SCH_ITEM*>                  m_memberNamers; ///< ports and sheet entries that name a member's wire
    std::vector<ALTIUM_JOIN_LABEL>             m_joinLabels;   ///< of the sheet, harness or not
    std::map<const SCH_ITEM*, int>             m_portWidths;   ///< of each port of the sheet, in internal units

    /// For each name of a group bus on a harness, the nets of its members in the order the name lists them
    std::map<const SCH_ITEM*, std::vector<wxString>> m_members;
};


/// The top left of an area of \a aSize on the sheet's page with nothing drawn in it, the nearest to \a aNear
VECTOR2I AltiumFreeArea( const ALTIUM_DRAWING& aScreen, const VECTOR2I& aSize, const VECTOR2I& aNear );


/**
 * The signal harnesses of a sheet: each group bus that leaves or enters it through a port or sheet entry, with a
 * connector where its members are used on the sheet, placed where there is room. With them what depends on them: the
 * net labels that AltiumJoinLabels() adds, and the width of each port, so that Altium joins nothing to it by its
 * drawing.
 *
 * @param aPortLabels are the labels of the screen which are written as ports.
 * @param aTypes collects the types the sheet uses.
 */
ALTIUM_SHEET_HARNESSES AltiumSheetHarnesses( const ALTIUM_DRAWING& aScreen, const SCHEMATIC& aSchematic,
                                             const std::vector<const SCH_ITEM*>& aPortLabels,
                                             ALTIUM_HARNESS_TYPES&               aTypes );

#endif // ALTIUM_SHEET_NETS_H_
