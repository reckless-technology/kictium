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
 */

#pragma once

#include <kicommon.h>
#include <wx/image.h>

class wxListCtrl;

/**
 * Shows which column a report-mode list is sorted by, and which way, with an arrow in the header.
 *
 * Where the system draws the header (Windows and macOS) the arrow is the system's own, from
 * wxListCtrl::ShowSortIndicator. Where wx's generic control draws it (GTK) that arrow takes its color from the button's
 * border and measures 1.4:1 against the header in the house dark look, and no CSS reaches it, so the arrow is instead
 * shown as the sorted column's image: a small arrow in the look's secondary text color with a gap around it, so it
 * does not touch the title.
 *
 * The helper adds its two images to the list's small image list, making one if the list has none, and so leaves any
 * image the list already has alone. Make it once the list has its columns, and call Show() as the sort changes.
 */
class KICOMMON_API LIST_SORT_INDICATOR
{
public:
    /// The arrow a column of the list shows.
    enum class ARROW
    {
        NONE, ///< No arrow: the column is not the one sorted by.
        UP,   ///< Sorted ascending.
        DOWN  ///< Sorted descending.
    };

    /**
     * The arrow that column aColumn shows when the list is sorted by aSortColumn.
     *
     * @param aSortColumn the sorted column, or a negative number when the list is not sorted, which clears every
     *                    arrow.
     */
    static ARROW ArrowFor( int aColumn, int aSortColumn, bool aIsAscending );

    /**
     * The image of one arrow: a triangle pointing up or down in aColor, anti-aliased through its alpha channel, with
     * aGap fully transparent pixels either side of it.
     *
     * @param aArrowWidth and aArrowHeight the triangle's size in pixels, without the gap.
     * @param aColor the arrow's color as 0xRRGGBB.
     */
    static wxImage MakeArrow( bool aIsUp, int aArrowWidth, int aArrowHeight, int aGap, unsigned aColor );

    /// Whether this platform draws the arrow as a column image, rather than leaving it to the system header.
    static bool IsDrawnAsImage();

    /// Prepare aList (which must outlive this) to show its sort. The arrows are sized from DIP at aList's scale.
    explicit LIST_SORT_INDICATOR( wxListCtrl* aList );

    /**
     * Show the sort: the arrow on column aSortColumn for the direction, and none on the others.
     *
     * @param aSortColumn the column the list is sorted by, or a negative number to clear the arrow.
     */
    void Show( int aSortColumn, bool aIsAscending );

private:
    wxListCtrl* m_list;
    int         m_upImage;   ///< Index of the up arrow in the list's image list, or -1 if drawn by the system.
    int         m_downImage; ///< Index of the down arrow, or -1.
};
