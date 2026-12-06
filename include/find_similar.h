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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#ifndef FIND_SIMILAR_H
#define FIND_SIMILAR_H

#include <functional>
#include <vector>

#include <wx/string.h>
#include <wx/variant.h>

class EDA_DRAW_FRAME;
class EDA_ITEM;
class PROPERTY_BASE;

/**
 * Find Similar Objects: the matching behind Altium's dialog of that name.
 *
 * It is built from one template object.  Every property the template offers becomes a row holding the template's value
 * and a mode: Any (the row does not matter), Same (a match has the template's value) or Different (a match has some
 * other value).  The rows come from the property system, so every kind of object is covered, in both editors, without a
 * list of properties of its own.  A candidate matches when every row agrees.
 *
 * Tracks and pads have templates of their own, the rows Altium lists for them in its order: for a track Layer, Net, the
 * solder mask expansion, X1 Y1 X2 Y2 (Start and End), Width and Locked; for a pad also its Component, Designator (Pad
 * Number), hole, shape, sizes, mask and paste overrides, delay, position and rotation.  Rows Altium lists and KiCad has
 * no property for are left out.
 *
 * An object that lacks a property takes the value its parent footprint has for it, as a query expression does, so a
 * pad is on a footprint's side of the board, or is locked with it.
 */
class FIND_SIMILAR
{
public:
    enum class MODE
    {
        ANY,
        SAME,
        DIFFERENT
    };

    /// How the board is drawn after a search: Normal leaves it as it was, Mask nearly blacks out what did not match and
    /// Dim fades it.  The numeric values are what the settings file keeps.
    enum class DISPLAY_MODE
    {
        NORMAL = 0,
        MASK = 1,
        DIM = 2
    };

    /// The share of its own brightness that an object which did not match keeps in a display mode, 1 for Normal.
    static double KeepFractionFor( DISPLAY_MODE aMode );

    /// The three collapsible groups of rows in Altium's dialog.
    enum class GROUP
    {
        KIND,
        OBJECT_SPECIFIC,
        GRAPHICAL
    };

    struct ROW
    {
        PROPERTY_BASE* m_property = nullptr;
        wxString       m_name;
        wxString       m_label; ///< What the dialog calls the row, when that is not the property's name
        GROUP          m_group = GROUP::OBJECT_SPECIFIC;
        wxVariant      m_templateValue;
        wxString       m_displayValue; ///< The template's value as the dialog shows it
        MODE           m_mode = MODE::ANY;

        /// The row's name as the dialog shows it
        const wxString& DisplayName() const { return m_label.IsEmpty() ? m_name : m_label; }
    };

    /// Turns a value of a property into the text the dialog shows.
    using VALUE_FORMATTER = std::function<wxString( PROPERTY_BASE*, const wxVariant& )>;

    /**
     * Build the rows from a template object.
     *
     * Object Kind is preset to Same, so the first answer a user gets is the objects of the template's kind.
     *
     * @param aFormatter makes the text for each template value; the default shows the variant's own text.
     */
    explicit FIND_SIMILAR( EDA_ITEM* aTemplate, const VALUE_FORMATTER& aFormatter = nullptr );

    std::vector<ROW>&       Rows() { return m_rows; }
    const std::vector<ROW>& Rows() const { return m_rows; }

    EDA_ITEM* GetTemplate() const { return m_template; }

    /// The row for a property, by name, or null.
    ROW* FindRow( const wxString& aPropertyName );

    /// True when the candidate agrees with every row that is not Any.
    bool Matches( const EDA_ITEM* aCandidate ) const;

    /// The candidates that match, in their order.
    std::vector<EDA_ITEM*> Filter( const std::vector<EDA_ITEM*>& aCandidates ) const;

    /// True when any row is Same or Different.
    bool HasCriteria() const;

    /**
     * The group a property is listed in.
     *
     * KiCad groups its properties by what they edit ("Text Properties", "Fill Style", "Pad Properties", ...).  Altium's
     * three groups are: Kind (the object's type alone), Graphical (where an object is, how big, which way, how it is
     * drawn) and Object Specific (everything else: layer, net, designator, comment, footprint, and so on).  The
     * ungrouped base properties (position, locked) are named in the implementation, because KiCad does not group them.
     */
    static GROUP GroupFor( const PROPERTY_BASE& aProperty );

    /// The title the dialog gives a group.
    static wxString GroupTitle( GROUP aGroup );

    /// The value of a property on an item, converted the way the Properties panel converts it.  False when not set.
    static bool GetValue( const EDA_ITEM* aItem, PROPERTY_BASE* aProperty, wxVariant& aValue );

    /// A formatter that shows values as the Properties panel does, in the frame's units.
    static VALUE_FORMATTER FormatterFor( EDA_DRAW_FRAME* aFrame );

private:
    EDA_ITEM*        m_template;
    std::vector<ROW> m_rows;
};

#endif
