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

#ifndef DRC_VIOLATION_OVERLAY_H
#define DRC_VIOLATION_OVERLAY_H

#include <cstddef>
#include <optional>
#include <unordered_set>
#include <vector>

#include <eda_units.h>
#include <gal/color4d.h>
#include <kiid.h>
#include <view/view_item.h>
#include <wx/string.h>

#include <drc/drc_item.h>
#include <drc/drc_violation_index.h>

class BOARD;


/**
 * The violation overlay (design section 5.3): what is drawn over the objects that take part in a violation.
 *
 * The objects themselves are recolored by the render settings, from the set this item keeps (#Violators). This view
 * item draws the rest, on the general purpose overlay layer, over the copper:
 *
 *  - a pattern in the canvas background color on every violating object, so the object never depends on its hue to be
 *    told from its neighbors (the DRC color has only 2.9 to 1 contrast against top copper in the classic theme):
 *    a grid of circles, each with a cross, where the object is large enough to hold one, and a fine dot pattern with a
 *    one pixel outline where it is not;
 *  - the required value of a clearance violation, written at the gap ("< 8mil"), once the zoom is close enough that the
 *    text fits along the gap (the gap is at least as long on the screen as the text).
 *
 * The pattern color is the canvas background where that has at least #MINIMUM_CONTRAST to 1 against the DRC color, and
 * black or white, whichever has more, where it does not (a light canvas), so the pattern always shows.
 */
class DRC_VIOLATION_OVERLAY : public KIGFX::VIEW_ITEM
{
public:
    /// The least contrast ratio WCAG 2.1 (1.4.11) asks of a graphic
    static constexpr double MINIMUM_CONTRAST = 3.0;

    /// An object at least this many pixels across (its smaller side) gets the circles
    static constexpr double LARGE_OBJECT_PIXELS = 12.0;

    /// The spacing of the circles and the radius of one, in screen pixels
    static constexpr double CELL_PIXELS = 12.0;
    static constexpr double CIRCLE_RADIUS_PIXELS = 3.0;

    /// The spacing of the dots of the fine pattern, in screen pixels
    static constexpr double DOT_PIXELS = 3.0;

    /// What an object is covered with
    enum class PATTERN
    {
        CIRCLES_WITH_CROSSES, ///< the object holds at least one circle with its cross
        DOTS_AND_OUTLINE      ///< too small for one: dots and a background-colored outline
    };

    /// WCAG 2.1 relative luminance of a color (alpha is ignored)
    static double RelativeLuminance( const KIGFX::COLOR4D& aColor );

    /// WCAG 2.1 contrast ratio, 1 to 21, of two colors (alpha is ignored)
    static double ContrastRatio( const KIGFX::COLOR4D& aFirst, const KIGFX::COLOR4D& aSecond );

    /// The color the pattern is drawn in over \a aDrcColor on a canvas of \a aBackground, as described above
    static KIGFX::COLOR4D PatternColor( const KIGFX::COLOR4D& aDrcColor, const KIGFX::COLOR4D& aBackground );

    /// Every board item some indexed geometric violation (DRC_RULE_KINDS::IsGeometricViolation) names, once, in a stable order
    static std::vector<KIID> ViolatorsOf( const DRC_VIOLATION_INDEX& aIndex );

    /**
     * The text written at a violation's gap: "< 8mil", or "> 8mil" when a maximum is exceeded; the required value in
     * the user's units. None for a violation with no measurement, one that is not a length, or one with a single object
     * (there is no gap).
     */
    static std::optional<wxString> GapText( const DRC_ITEM& aViolation, EDA_UNITS aUnits );

    /**
     * Which pattern an object of \a aWidthPixels by \a aHeightPixels (the sides of its box on the screen) gets: the
     * circles where it is at least #LARGE_OBJECT_PIXELS across, else the dots. (The drawing falls back to the dots
     * for an object whose box is that large but which cannot hold a circle, a thin diagonal track.)
     */
    static PATTERN PatternFor( double aWidthPixels, double aHeightPixels );

    DRC_VIOLATION_OVERLAY();

    /**
     * Read the markers of \a aBoard again if anything the overlay shows has changed since the last call.
     *
     * @param aBoard is the board, or nullptr to show nothing.
     * @param aIsVisible is whether the DRC layer is shown; hidden, there is nothing to show.
     * @param aDrcColor is the color of the violating objects.
     * @param aBackground is the canvas color.
     * @return true if what is shown changed, so that the objects' colors and this item are to be redrawn.
     */
    bool Refresh( const BOARD* aBoard, bool aIsVisible, EDA_UNITS aUnits, const KIGFX::COLOR4D& aDrcColor,
                  const KIGFX::COLOR4D& aBackground );

    /**
     * The objects to recolor and pattern, and no others: the objects some violation names, with a violating footprint
     * stood for by its pads. The overlay draws the pattern on exactly these.
     */
    const std::unordered_set<KIID>& Violators() const { return m_violators; }

    /// The index of the violations shown: empty while the DRC layer is hidden. The hover lines and the menu read it.
    const DRC_VIOLATION_INDEX& Index() const { return m_index; }

    /// The ids a violation names that are shown on the board, so that a marker naming one has no glyph of its own
    const std::unordered_set<KIID>& ShownIds() const { return m_shownIds; }

    // VIEW_ITEM
    wxString         GetClass() const override { return wxS( "DRC_VIOLATION_OVERLAY" ); }
    const BOX2I      ViewBBox() const override;
    void             ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;
    std::vector<int> ViewGetLayers() const override;
    double           ViewGetLOD( int aLayer, const KIGFX::VIEW* aView ) const override;

private:
    size_t signatureOf( const BOARD* aBoard, bool aIsVisible, EDA_UNITS aUnits, const KIGFX::COLOR4D& aDrcColor,
                        const KIGFX::COLOR4D& aBackground ) const;

    const BOARD*             m_board;
    EDA_UNITS                m_units;
    KIGFX::COLOR4D           m_drcColor;
    KIGFX::COLOR4D           m_background;
    DRC_VIOLATION_INDEX      m_index;
    std::vector<KIID>        m_violatorList;
    std::unordered_set<KIID> m_violators;
    std::unordered_set<KIID> m_shownIds;
    size_t                   m_signature;
};

#endif // DRC_VIOLATION_OVERLAY_H
