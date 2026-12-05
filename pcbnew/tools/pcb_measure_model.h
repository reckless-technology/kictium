/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PCB_MEASURE_MODEL_H
#define PCB_MEASURE_MODEL_H

#include <optional>
#include <vector>

#include <wx/string.h>

#include <eda_units.h>
#include <gal/color4d.h>
#include <layer_ids.h>
#include <math/vector2d.h>

class BOARD_ITEM;

/**
 * The arithmetic and the wording behind the Altium-style measuring commands (Measure Distance, Measure Primitives and
 * Measure Selected Objects, issue 302). Nothing here needs a window: the tool asks for a result and for the lines to
 * say, the heads-up display and the result box say them, and the tags drawn on the board are made from the same
 * numbers.
 */

/// The distance between two picked points, in internal units
struct MEASURE_DISTANCE_RESULT
{
    VECTOR2I start;
    VECTOR2I end;

    /// The straight-line distance
    double Distance() const;

    /// The horizontal and vertical distances, never negative
    int DeltaX() const;
    int DeltaY() const;

    bool operator==( const MEASURE_DISTANCE_RESULT& aOther ) const = default;
};

/**
 * A value in both units, the current one first: "20.853mm (820.975mil)". At most three decimals, with trailing zeros
 * dropped, so 17.272 mm in mils is "(680mil)". The mil is used when the current units are not millimeters.
 *
 * @param aValue internal units.
 */
wxString FormatMeasureValue( double aValue, EDA_UNITS aCurrentUnits );

/// The same in the current unit alone, for lists where both units on every line would only be noise: "5.606mm"
wxString FormatMeasureValueInUnit( double aValue, EDA_UNITS aCurrentUnits );

/// The heads-up line of a measurement under way: "Distance:20.853mm (820.975mil)  Dx:...  Dy:..."
wxString BuildMeasureDistanceHeadsUpLine( const MEASURE_DISTANCE_RESULT& aResult, EDA_UNITS aUnits );

/// The result box of Measure Distance: Distance, X Distance and Y Distance, then the line about Shift+C
std::vector<wxString> BuildMeasureDistanceBoxLines( const MEASURE_DISTANCE_RESULT& aResult, EDA_UNITS aUnits );

/// What a measuring command is waiting for, and what it has so far, as the heads-up display shows it
struct HEADS_UP_MEASURE
{
    wxString                               prompt;   ///< "Select Measure Start Point", "Choose First Primitive", ...
    std::optional<MEASURE_DISTANCE_RESULT> distance; ///< set while the end point is being chosen

    bool operator==( const HEADS_UP_MEASURE& aOther ) const = default;
};

/// The rows of the display for a measuring command: the prompt, then the distance line when there is one
std::vector<wxString> BuildHeadsUpMeasureLines( const HEADS_UP_MEASURE& aMeasure, EDA_UNITS aUnits );

/// The edge-to-edge clearance between two items
struct MEASURE_CLEARANCE_RESULT
{
    int          distance = 0;  ///< internal units; 0 when the items touch or overlap
    VECTOR2I     pointOnFirst;  ///< the point of the first item nearest the second
    VECTOR2I     pointOnSecond; ///< and of the second nearest the first
    PCB_LAYER_ID layerOfFirst = UNDEFINED_LAYER;
    PCB_LAYER_ID layerOfSecond = UNDEFINED_LAYER;
};

/**
 * The shortest distance between the edges of two items, from the same shape code the design rule checker measures a
 * clearance with: the items' effective shapes on a layer, #SHAPE::Collide for the distance and #SHAPE::NearestPoints
 * for where it is.
 *
 * The layer is @a aPreferredLayer when both items are on it, else the first layer both are on (copper first), else
 * each item's own first layer.
 *
 * @return nothing when an item has no shape.
 */
std::optional<MEASURE_CLEARANCE_RESULT> MeasureClearance( const BOARD_ITEM& aFirst, const BOARD_ITEM& aSecond,
                                                          PCB_LAYER_ID aPreferredLayer );

/**
 * What the result box calls an item: "Pad R1-1(12.7mm,34.2mm) on Multi-Layer".
 *
 * @param aDisplayPosition the item's position as the user's origin and axes show it, internal units.
 */
wxString DescribeMeasuredItem( const BOARD_ITEM& aItem, PCB_LAYER_ID aLayer, const VECTOR2D& aDisplayPosition,
                               EDA_UNITS aUnits );

/// The result box of Measure Primitives / Measure Selected Objects
std::vector<wxString> BuildClearanceBoxLines( const wxString& aFirstDescription, const wxString& aSecondDescription,
                                              int aDistance, EDA_UNITS aUnits );

/// One tag left on the board by a measurement. Its text is made when it is drawn, so Q changes it with the rest.
struct MEASURE_TAG
{
    enum class KIND
    {
        LINE,     ///< the yellow tag: the measurement's own line, with its length
        DIMENSION ///< a cyan tag: the X or the Y part of a distance
    };

    KIND     kind = KIND::LINE;
    VECTOR2I start;
    VECTOR2I end;

    bool operator==( const MEASURE_TAG& aOther ) const = default;
};

/// The tags a distance leaves: its line, and the X and Y parts as cyan dimension tags along the legs of the right angle
std::vector<MEASURE_TAG> BuildDistanceTags( const MEASURE_DISTANCE_RESULT& aResult );

/// The tag a clearance leaves: its line from edge to edge
std::vector<MEASURE_TAG> BuildClearanceTags( const MEASURE_CLEARANCE_RESULT& aResult );

/// The text of a tag in the given units, the length of its line in both units
wxString BuildMeasureTagText( const MEASURE_TAG& aTag, EDA_UNITS aUnits );

/// The two colors of the tags, chosen against the board's background by luminance, never by hue
struct MEASURE_TAG_COLORS
{
    KIGFX::COLOR4D line;      ///< the capture's yellow tag: the extreme of the two (brightest on a dark canvas)
    KIGFX::COLOR4D dimension; ///< the capture's cyan tags: always the palette's grayed text, the middle step
};

/**
 * The tag colors for a background. On a dark canvas the line is the Kictium palette's cream ink and the dimensions its
 * grayed text; on a light one the line is the palette's panel color and the dimensions its grayed text. Either way the
 * two differ from each other, and from the background, by at least 3:1 in luminance (the amber, at 1.68:1 against the
 * ink, could not make that step).
 */
MEASURE_TAG_COLORS MeasureTagColors( const KIGFX::COLOR4D& aBackground );

/// The WCAG contrast ratio of two colors, from 1 to 21
double ContrastRatio( const KIGFX::COLOR4D& aFirst, const KIGFX::COLOR4D& aSecond );

#endif // PCB_MEASURE_MODEL_H
