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

#include "ipc_land_pattern.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include <fmt/format.h>

namespace IPC7351
{

namespace
{

    // The IPC-7351B fillet goals (toe, heel, side, courtyard excess) for the least, nominal and most density levels, and
    // the grids they are rounded to. The values are the ones KiCad's footprint generator applies, which is how the official
    // library came to be.
    struct STYLE_TABLE
    {
        FILLET_GOALS  m_goals[3];
        LAND_ROUNDING m_rounding;
    };

    const STYLE_TABLE& styleTable( LEAD_STYLE aStyle )
    {
        static const STYLE_TABLE chipSmall = {
            { { 0.10, 0.0, -0.05, 0.10 }, { 0.20, 0.0, 0.00, 0.15 }, { 0.30, 0.0, 0.05, 0.20 } }, { 0.02, 0.02, 0.02 }
        };
        static const STYLE_TABLE chip = {
            { { 0.15, 0.0, -0.05, 0.10 }, { 0.35, 0.0, 0.00, 0.25 }, { 0.55, 0.0, 0.05, 0.50 } }, { 0.05, 0.05, 0.05 }
        };
        static const STYLE_TABLE gullLarge = {
            { { 0.15, 0.25, 0.01, 0.10 }, { 0.35, 0.35, 0.03, 0.25 }, { 0.55, 0.45, 0.05, 0.50 } }, { 0.05, 0.05, 0.05 }
        };
        static const STYLE_TABLE gullSmall = {
            { { 0.15, 0.25, -0.04, 0.10 }, { 0.35, 0.35, -0.02, 0.25 }, { 0.55, 0.45, 0.01, 0.50 } },
            { 0.05, 0.05, 0.05 }
        };
        static const STYLE_TABLE flatNoLead = {
            { { 0.20, 0.0, -0.04, 0.10 }, { 0.30, 0.0, -0.04, 0.25 }, { 0.40, 0.0, -0.04, 0.50 } }, { 0.05, 0.05, 0.05 }
        };

        switch( aStyle )
        {
        case LEAD_STYLE::CHIP_SMALL: return chipSmall;
        case LEAD_STYLE::CHIP: return chip;
        case LEAD_STYLE::GULL_WING_LARGE_PITCH: return gullLarge;
        case LEAD_STYLE::GULL_WING_SMALL_PITCH: return gullSmall;
        case LEAD_STYLE::FLAT_NO_LEAD: return flatNoLead;
        }

        return chip;
    }


    /**
 * A dimension that has been built from others, with the root-sum-square tolerance the standard gives it: S = L - 2 T
 * has a tolerance of sqrt( CL^2 + 2 CT^2 ), smaller than the CL + 2 CT that the minimum and maximum say, and its
 * minimum and maximum are pulled in by half of the difference.
 */
    struct RSS_SIZE
    {
        double m_min = 0.0;
        double m_max = 0.0;
        double m_rss = 0.0; ///< the root-sum-square tolerance

        static RSS_SIZE From( const TOLERANCED_VALUE& aValue )
        {
            return { aValue.m_min, aValue.m_max, aValue.Tolerance() };
        }

        double Tolerance() const { return m_max - m_min; }

        double MinimumRss() const { return m_min + ( Tolerance() - m_rss ) / 2.0; }
        double MaximumRss() const { return m_max - ( Tolerance() - m_rss ) / 2.0; }

        RSS_SIZE Scaled( double aFactor ) const
        {
            return { m_min * aFactor, m_max * aFactor, m_rss * std::sqrt( aFactor ) };
        }

        RSS_SIZE Minus( const RSS_SIZE& aOther ) const
        {
            RSS_SIZE result;
            result.m_min = m_min - aOther.m_max;
            result.m_max = m_max - aOther.m_min;
            result.m_rss = std::sqrt( m_rss * m_rss + aOther.m_rss * aOther.m_rss );

            // A floating point error can make the root-sum-square a hair bigger than the plain tolerance
            result.m_rss = std::min( result.m_rss, result.Tolerance() );
            return result;
        }
    };


    struct LAND_RECT
    {
        double m_x0, m_y0, m_x1, m_y1;

        LAND_RECT Inflated( double aAmount ) const
        {
            return { m_x0 - aAmount, m_y0 - aAmount, m_x1 + aAmount, m_y1 + aAmount };
        }
    };


    LAND_RECT padRect( const LAND_PAD& aPad )
    {
        return { aPad.m_x - aPad.m_width / 2.0, aPad.m_y - aPad.m_height / 2.0, aPad.m_x + aPad.m_width / 2.0,
                 aPad.m_y + aPad.m_height / 2.0 };
    }


    /// The outline of the union of rectangles that have no hole, as its corners, counterclockwise in a y-up sense.
    std::vector<LAND_POINT> unionOutline( const std::vector<LAND_RECT>& aRects )
    {
        std::vector<double> xs, ys;

        for( const LAND_RECT& rect : aRects )
        {
            xs.push_back( rect.m_x0 );
            xs.push_back( rect.m_x1 );
            ys.push_back( rect.m_y0 );
            ys.push_back( rect.m_y1 );
        }

        auto uniqueSorted = []( std::vector<double>& aValues )
        {
            std::sort( aValues.begin(), aValues.end() );
            aValues.erase( std::unique( aValues.begin(), aValues.end(),
                                        []( double a, double b )
                                        {
                                            return std::abs( a - b ) < 1e-9;
                                        } ),
                           aValues.end() );
        };

        uniqueSorted( xs );
        uniqueSorted( ys );

        const int columns = static_cast<int>( xs.size() ) - 1;
        const int rows = static_cast<int>( ys.size() ) - 1;

        std::vector<std::vector<bool>> covered( columns, std::vector<bool>( rows, false ) );

        for( int i = 0; i < columns; ++i )
        {
            for( int j = 0; j < rows; ++j )
            {
                const double cx = ( xs[i] + xs[i + 1] ) / 2.0;
                const double cy = ( ys[j] + ys[j + 1] ) / 2.0;

                for( const LAND_RECT& rect : aRects )
                {
                    if( cx > rect.m_x0 && cx < rect.m_x1 && cy > rect.m_y0 && cy < rect.m_y1 )
                    {
                        covered[i][j] = true;
                        break;
                    }
                }
            }
        }

        auto isCovered = [&]( int i, int j )
        {
            return i >= 0 && j >= 0 && i < columns && j < rows && covered[i][j];
        };

        // Directed boundary edges between grid corners, with the covered cell on their left
        std::map<std::pair<int, int>, std::pair<int, int>> next;

        for( int i = 0; i < columns; ++i )
        {
            for( int j = 0; j < rows; ++j )
            {
                if( !covered[i][j] )
                    continue;

                if( !isCovered( i, j - 1 ) )
                    next[{ i, j }] = { i + 1, j }; // bottom edge, going right
                if( !isCovered( i + 1, j ) )
                    next[{ i + 1, j }] = { i + 1, j + 1 }; // right edge, going up
                if( !isCovered( i, j + 1 ) )
                    next[{ i + 1, j + 1 }] = { i, j + 1 }; // top edge, going left
                if( !isCovered( i - 1, j ) )
                    next[{ i, j + 1 }] = { i, j }; // left edge, going down
            }
        }

        std::vector<LAND_POINT> corners;

        if( next.empty() )
            return corners;

        // Walk from the lowest, leftmost corner
        const std::pair<int, int> start = next.begin()->first;
        std::pair<int, int>       current = start;

        std::vector<std::pair<int, int>> walk;

        do
        {
            walk.push_back( current );
            current = next[current];
        } while( current != start && walk.size() <= next.size() + 1 );

        // Keep the points where the direction changes
        const size_t count = walk.size();

        for( size_t k = 0; k < count; ++k )
        {
            const auto& before = walk[( k + count - 1 ) % count];
            const auto& here = walk[k];
            const auto& after = walk[( k + 1 ) % count];

            const bool straight = ( before.first == here.first && here.first == after.first )
                                  || ( before.second == here.second && here.second == after.second );

            if( !straight )
                corners.push_back( { xs[here.first], ys[here.second] } );
        }

        return corners;
    }


    void addClosedOutline( std::vector<LAND_LINE>& aLines, const std::vector<LAND_POINT>& aCorners )
    {
        for( size_t k = 0; k < aCorners.size(); ++k )
            aLines.push_back( { aCorners[k], aCorners[( k + 1 ) % aCorners.size()] } );
    }


    /**
 * Cut the parts of an axis-aligned line that come closer to a pad than the clearance, and keep what is left that is
 * long enough to be worth drawing.
 */
    void addClippedLine( std::vector<LAND_LINE>& aLines, const LAND_POINT& aStart, const LAND_POINT& aEnd,
                         const std::vector<LAND_RECT>& aBlockers, double aMinimumLength )
    {
        const bool horizontal = std::abs( aStart.m_y - aEnd.m_y ) < 1e-9;

        const double fixed = horizontal ? aStart.m_y : aStart.m_x;
        double       low = horizontal ? std::min( aStart.m_x, aEnd.m_x ) : std::min( aStart.m_y, aEnd.m_y );
        double       high = horizontal ? std::max( aStart.m_x, aEnd.m_x ) : std::max( aStart.m_y, aEnd.m_y );

        std::vector<std::pair<double, double>> pieces = { { low, high } };

        for( const LAND_RECT& blocker : aBlockers )
        {
            const double across0 = horizontal ? blocker.m_y0 : blocker.m_x0;
            const double across1 = horizontal ? blocker.m_y1 : blocker.m_x1;

            if( fixed <= across0 + 1e-9 || fixed >= across1 - 1e-9 )
                continue;

            const double cut0 = horizontal ? blocker.m_x0 : blocker.m_y0;
            const double cut1 = horizontal ? blocker.m_x1 : blocker.m_y1;

            std::vector<std::pair<double, double>> remaining;

            for( const auto& piece : pieces )
            {
                if( cut1 <= piece.first || cut0 >= piece.second )
                {
                    remaining.push_back( piece );
                    continue;
                }

                if( cut0 > piece.first )
                    remaining.push_back( { piece.first, cut0 } );
                if( cut1 < piece.second )
                    remaining.push_back( { cut1, piece.second } );
            }

            pieces = remaining;
        }

        for( const auto& piece : pieces )
        {
            if( piece.second - piece.first < aMinimumLength - 1e-9 )
                continue;

            if( horizontal )
                aLines.push_back( { { piece.first, fixed }, { piece.second, fixed } } );
            else
                aLines.push_back( { { fixed, piece.first }, { fixed, piece.second } } );
        }
    }


    double roundDimension( double aValue )
    {
        return std::round( aValue * 1000.0 ) / 1000.0;
    }

} // anonymous namespace


double RoundToBase( double aValue, double aBase )
{
    const double scaled = std::abs( aValue ) / aBase;
    const double rounded = std::floor( scaled + 0.5 + 1e-9 );

    return std::copysign( rounded * aBase, aValue );
}


FILLET_GOALS GetFilletGoals( LEAD_STYLE aStyle, DENSITY_LEVEL aDensity )
{
    return styleTable( aStyle ).m_goals[static_cast<int>( aDensity )];
}


LAND_ROUNDING GetLandRounding( LEAD_STYLE aStyle )
{
    return styleTable( aStyle ).m_rounding;
}


LEAD_STYLE GullWingStyleForPitch( double aPitch )
{
    return aPitch >= 0.625 ? LEAD_STYLE::GULL_WING_LARGE_PITCH : LEAD_STYLE::GULL_WING_SMALL_PITCH;
}


LEAD_STYLE ChipStyleForBodyLength( double aBodyLength )
{
    return aBodyLength < 1.3 ? LEAD_STYLE::CHIP_SMALL : LEAD_STYLE::CHIP;
}


LAND_EXTENT CalculateLandExtent( LEAD_STYLE aStyle, DENSITY_LEVEL aDensity, const PROCESS_TOLERANCES& aProcess,
                                 const TOLERANCED_VALUE& aLeadSpan, const TOLERANCED_VALUE& aLeadLength,
                                 const TOLERANCED_VALUE& aLeadWidth )
{
    const FILLET_GOALS  goals = GetFilletGoals( aStyle, aDensity );
    const LAND_ROUNDING rounding = GetLandRounding( aStyle );

    const double processSquare =
            aProcess.m_fabrication * aProcess.m_fabrication + aProcess.m_placement * aProcess.m_placement;

    const RSS_SIZE span = RSS_SIZE::From( aLeadSpan );
    const RSS_SIZE inside = span.Minus( RSS_SIZE::From( aLeadLength ).Scaled( 2.0 ) );
    const RSS_SIZE width = RSS_SIZE::From( aLeadWidth );

    const double gMin =
            inside.MaximumRss() - 2.0 * goals.m_heel - std::sqrt( inside.m_rss * inside.m_rss + processSquare );
    const double zMax = span.MinimumRss() + 2.0 * goals.m_toe + std::sqrt( span.m_rss * span.m_rss + processSquare );
    const double xMax =
            width.MinimumRss() + 2.0 * goals.m_side + std::sqrt( width.m_rss * width.m_rss + processSquare );

    LAND_EXTENT extent;
    extent.m_zMax = RoundToBase( zMax, rounding.m_toe );
    extent.m_gMin = RoundToBase( gMin, rounding.m_heel );
    extent.m_xMax = RoundToBase( xMax, rounding.m_side );
    return extent;
}


std::string FormatDimension( double aValue )
{
    // The shortest text that reads back as the same number, with no locale in it: 3.9, 0.5, 5
    return fmt::format( "{}", roundDimension( aValue ) );
}


std::string DensityName( DENSITY_LEVEL aDensity )
{
    switch( aDensity )
    {
    case DENSITY_LEVEL::LEAST: return "Least";
    case DENSITY_LEVEL::MOST: return "Most";
    default: return "Nominal";
    }
}


void LAND_PATTERN::Bounds( const std::vector<LAND_LINE>& aLines, double& aMinX, double& aMinY, double& aMaxX,
                           double& aMaxY )
{
    aMinX = aMinY = 1e30;
    aMaxX = aMaxY = -1e30;

    for( const LAND_LINE& line : aLines )
    {
        for( const LAND_POINT& point : { line.m_start, line.m_end } )
        {
            aMinX = std::min( aMinX, point.m_x );
            aMaxX = std::max( aMaxX, point.m_x );
            aMinY = std::min( aMinY, point.m_y );
            aMaxY = std::max( aMaxY, point.m_y );
        }
    }
}


namespace
{

    std::string densityDescription( DENSITY_LEVEL aDensity )
    {
        switch( aDensity )
        {
        case DENSITY_LEVEL::LEAST: return "IPC-7351 least";
        case DENSITY_LEVEL::MOST: return "IPC-7351 most";
        default: return "IPC-7351 nominal";
        }
    }


    std::string densitySuffix( DENSITY_LEVEL aDensity )
    {
        switch( aDensity )
        {
        case DENSITY_LEVEL::LEAST: return "_Least";
        case DENSITY_LEVEL::MOST: return "_Most";
        default: return "";
        }
    }

    /// A rectangle with bevel at its top-left (pin 1) corner, the fabrication outline of a package.
    void addBeveledBody( std::vector<LAND_LINE>& aLines, double aHalfX, double aHalfY, double aBevel )
    {
        const LAND_POINT corners[] = { { -aHalfX + aBevel, -aHalfY },
                                       { aHalfX, -aHalfY },
                                       { aHalfX, aHalfY },
                                       { -aHalfX, aHalfY },
                                       { -aHalfX, -aHalfY + aBevel } };

        for( size_t k = 0; k < 5; ++k )
            aLines.push_back( { corners[k], corners[( k + 1 ) % 5] } );
    }

} // anonymous namespace


LAND_PATTERN GenerateChipLandPattern( const CHIP_SPEC& aSpec, const LAND_PATTERN_OPTIONS& aOptions )
{
    LAND_PATTERN pattern;

    const LEAD_STYLE   style = ChipStyleForBodyLength( aSpec.m_bodyLength.m_nominal );
    const FILLET_GOALS goals = GetFilletGoals( style, aOptions.m_density );
    const double excess = aOptions.m_overrideCourtyardExcess ? aOptions.m_courtyardExcess : goals.m_courtyardExcess;

    // A chip's leads are the end terminations: the span between their outer edges is the body length (the terminals
    // sit flush with it), and the gap between them is the length less two terminal lengths.
    const LAND_EXTENT extent = CalculateLandExtent( style, aOptions.m_density, aOptions.m_process, aSpec.m_bodyLength,
                                                    aSpec.m_terminalLength, aSpec.m_bodyWidth );

    const double padCenter = extent.Center();
    const double padLength = extent.Length();
    const double padWidth = extent.m_xMax;

    pattern.m_name = aSpec.m_prefix + "_" + aSpec.m_imperialCode + "_" + aSpec.m_metricCode + "Metric"
                     + densitySuffix( aOptions.m_density );
    pattern.m_description = std::string( aSpec.m_prefix == "C" ? "Capacitor" : "Resistor" ) + " SMD "
                            + aSpec.m_imperialCode + " (" + aSpec.m_metricCode
                            + " Metric), square (rectangular) end terminal, "
                            + densityDescription( aOptions.m_density );
    pattern.m_keywords = aSpec.m_prefix == "C" ? "capacitor" : "resistor";

    pattern.m_pads.push_back( { LAND_PAD::KIND::SIGNAL, "1", -padCenter, 0.0, padLength, padWidth } );
    pattern.m_pads.push_back( { LAND_PAD::KIND::SIGNAL, "2", padCenter, 0.0, padLength, padWidth } );

    const double bodyX = aSpec.m_bodyLength.m_nominal;
    const double bodyY = aSpec.m_bodyWidth.m_nominal;

    pattern.m_bodyWidth = bodyX;
    pattern.m_bodyHeight = bodyY;

    // Fabrication: the body
    pattern.m_fabrication.push_back( { { -bodyX / 2, -bodyY / 2 }, { bodyX / 2, -bodyY / 2 } } );
    pattern.m_fabrication.push_back( { { bodyX / 2, -bodyY / 2 }, { bodyX / 2, bodyY / 2 } } );
    pattern.m_fabrication.push_back( { { bodyX / 2, bodyY / 2 }, { -bodyX / 2, bodyY / 2 } } );
    pattern.m_fabrication.push_back( { { -bodyX / 2, bodyY / 2 }, { -bodyX / 2, -bodyY / 2 } } );

    // Courtyard: the pads and the body, with the excess all around, on the grid of the chips
    const double courtyardX =
            RoundToBase( 2.0 * padCenter + padLength + 2.0 * excess, OUTLINE_STYLE::CHIP_COURTYARD_GRID );
    const double courtyardY =
            RoundToBase( std::max( padWidth, bodyY ) + 2.0 * excess, OUTLINE_STYLE::CHIP_COURTYARD_GRID );

    addClosedOutline( pattern.m_courtyard, { { -courtyardX / 2, -courtyardY / 2 },
                                             { courtyardX / 2, -courtyardY / 2 },
                                             { courtyardX / 2, courtyardY / 2 },
                                             { -courtyardX / 2, courtyardY / 2 } } );

    // Silkscreen: a line above and a line below the body, kept the clearance of small parts from the pads
    const double clearance = OUTLINE_STYLE::SILK_PAD_CLEARANCE_SMALL_PARTS + OUTLINE_STYLE::SILK_LINE_WIDTH / 2.0;
    const double silkY = bodyY / 2.0 + OUTLINE_STYLE::SILK_BODY_OFFSET;

    std::vector<LAND_RECT> blockers;

    for( const LAND_PAD& pad : pattern.m_pads )
        blockers.push_back( padRect( pad ).Inflated( clearance ) );

    // A line over the body, cut back to the pads' inner edges where the pads come as close as the clearance
    addClippedLine( pattern.m_silkscreen, { -bodyX / 2, -silkY }, { bodyX / 2, -silkY }, blockers,
                    OUTLINE_STYLE::SILK_MINIMUM_LENGTH );
    addClippedLine( pattern.m_silkscreen, { -bodyX / 2, silkY }, { bodyX / 2, silkY }, blockers,
                    OUTLINE_STYLE::SILK_MINIMUM_LENGTH );

    pattern.m_referenceAt = { 0.0, -courtyardY / 2.0 - 1.0 };
    pattern.m_valueAt = { 0.0, courtyardY / 2.0 + 1.0 };
    return pattern;
}


LAND_PATTERN GenerateLeadedLandPattern( const LEADED_SPEC& aSpec, const LAND_PATTERN_OPTIONS& aOptions )
{
    LAND_PATTERN pattern;

    const bool gullWing = aSpec.m_family != PACKAGE_FAMILY::QFN;

    const LEAD_STYLE   style = gullWing ? GullWingStyleForPitch( aSpec.m_pitch ) : LEAD_STYLE::FLAT_NO_LEAD;
    const FILLET_GOALS goals = GetFilletGoals( style, aOptions.m_density );
    const double excess = aOptions.m_overrideCourtyardExcess ? aOptions.m_courtyardExcess : goals.m_courtyardExcess;

    // A gull wing's span is the one over the lead tips; a no-lead terminal ends at the body
    const TOLERANCED_VALUE spanX = gullWing ? aSpec.m_overallX : aSpec.m_bodyX;
    const TOLERANCED_VALUE spanY = gullWing ? aSpec.m_overallY : aSpec.m_bodyY;

    LAND_EXTENT across = CalculateLandExtent( style, aOptions.m_density, aOptions.m_process, spanX, aSpec.m_leadLength,
                                              aSpec.m_leadWidth );
    LAND_EXTENT down = CalculateLandExtent( style, aOptions.m_density, aOptions.m_process, spanY, aSpec.m_leadLength,
                                            aSpec.m_leadWidth );

    // The heel must stay clear of the exposed pad: a land that would come closer than the minimum is shortened
    if( aSpec.m_hasExposedPad )
    {
        const double clearance = OUTLINE_STYLE::EXPOSED_PAD_TO_PAD_CLEARANCE;

        if( across.m_gMin - 2.0 * clearance < aSpec.m_exposedPadX )
            across.m_gMin = aSpec.m_exposedPadX + 2.0 * clearance;
        if( down.m_gMin - 2.0 * clearance < aSpec.m_exposedPadY )
            down.m_gMin = aSpec.m_exposedPadY + 2.0 * clearance;
    }

    // Pads: left from the top down, then bottom from the left, right from the bottom up, top from the right
    int number = 1;

    auto addPad = [&]( double aX, double aY, double aWidth, double aHeight )
    {
        pattern.m_pads.push_back( { LAND_PAD::KIND::SIGNAL, std::to_string( number++ ), aX, aY, aWidth, aHeight } );
    };

    const double pitch = aSpec.m_pitch;

    for( int i = 0; i < aSpec.m_pinsY; ++i )
        addPad( -across.Center(), ( i - ( aSpec.m_pinsY - 1 ) / 2.0 ) * pitch, across.Length(), across.m_xMax );

    for( int i = 0; i < aSpec.m_pinsX; ++i )
        addPad( ( i - ( aSpec.m_pinsX - 1 ) / 2.0 ) * pitch, down.Center(), across.m_xMax, down.Length() );

    for( int i = 0; i < aSpec.m_pinsY; ++i )
        addPad( across.Center(), ( ( aSpec.m_pinsY - 1 ) / 2.0 - i ) * pitch, across.Length(), across.m_xMax );

    for( int i = 0; i < aSpec.m_pinsX; ++i )
        addPad( ( ( aSpec.m_pinsX - 1 ) / 2.0 - i ) * pitch, -down.Center(), across.m_xMax, down.Length() );

    if( aSpec.m_hasExposedPad )
    {
        pattern.m_pads.push_back( { LAND_PAD::KIND::EXPOSED, std::to_string( number ), 0.0, 0.0, aSpec.m_exposedPadX,
                                    aSpec.m_exposedPadY } );

        // The paste of the exposed pad is split into a grid of smaller pads of the coverage the house style wants
        int columns = aSpec.m_pasteColumns > 0 ? aSpec.m_pasteColumns
                                               : std::max( 1, static_cast<int>( std::lround( aSpec.m_exposedPadX ) ) );
        int rows = aSpec.m_pasteRows > 0 ? aSpec.m_pasteRows
                                         : std::max( 1, static_cast<int>( std::lround( aSpec.m_exposedPadY ) ) );

        const double pasteArea = OUTLINE_STYLE::PASTE_COVERAGE * aSpec.m_exposedPadX * aSpec.m_exposedPadY;
        const double pasteSide = std::sqrt( pasteArea / ( columns * rows ) );
        const double pasteWidth = RoundToBase( pasteSide, 0.01 );
        const double stepX = pasteWidth + OUTLINE_STYLE::PASTE_GAP;

        for( int column = 0; column < columns; ++column )
        {
            for( int row = 0; row < rows; ++row )
            {
                pattern.m_pads.push_back( { LAND_PAD::KIND::PASTE, "", ( column - ( columns - 1 ) / 2.0 ) * stepX,
                                            ( row - ( rows - 1 ) / 2.0 ) * stepX, pasteWidth, pasteWidth } );
            }
        }
    }

    const double bodyX = aSpec.m_bodyX.m_nominal;
    const double bodyY = aSpec.m_bodyY.m_nominal;

    pattern.m_bodyWidth = bodyX;
    pattern.m_bodyHeight = bodyY;

    // The name, as the official library writes it
    std::string name = aSpec.m_package + "-" + std::to_string( aSpec.PinCount() );

    if( aSpec.m_hasExposedPad )
        name += "-1EP";

    name += "_" + FormatDimension( bodyX ) + "x" + FormatDimension( bodyY ) + "mm_P" + FormatDimension( pitch ) + "mm";

    if( aSpec.m_hasExposedPad )
        name += "_EP" + FormatDimension( aSpec.m_exposedPadX ) + "x" + FormatDimension( aSpec.m_exposedPadY ) + "mm";

    pattern.m_name = name + densitySuffix( aOptions.m_density );
    pattern.m_description = aSpec.m_package + ", " + std::to_string( aSpec.PinCount() ) + " Pin, "
                            + densityDescription( aOptions.m_density );
    pattern.m_keywords = aSpec.m_package + ( gullWing ? " SO" : " NoLead" );

    // Fabrication: the body with a bevel at pin 1
    const double bevel =
            std::min( OUTLINE_STYLE::FAB_BEVEL_ABSOLUTE, OUTLINE_STYLE::FAB_BEVEL_RELATIVE * std::min( bodyX, bodyY ) );
    addBeveledBody( pattern.m_fabrication, bodyX / 2.0, bodyY / 2.0, bevel );

    // Courtyard: the union of the body and the pads of each side, each with the excess, on the grid
    std::vector<LAND_RECT> parts;
    parts.push_back( LAND_RECT{ -bodyX / 2.0, -bodyY / 2.0, bodyX / 2.0, bodyY / 2.0 }.Inflated( excess ) );

    {
        struct SIDE_BOX
        {
            bool   m_used = false;
            double m_x0 = 1e30, m_y0 = 1e30, m_x1 = -1e30, m_y1 = -1e30;
        } sides[4];

        int padIndex = 0;

        const int counts[4] = { aSpec.m_pinsY, aSpec.m_pinsX, aSpec.m_pinsY, aSpec.m_pinsX };

        for( int side = 0; side < 4; ++side )
        {
            for( int k = 0; k < counts[side]; ++k, ++padIndex )
            {
                const LAND_RECT rect = padRect( pattern.m_pads[padIndex] );
                SIDE_BOX&       box = sides[side];

                box.m_used = true;
                box.m_x0 = std::min( box.m_x0, rect.m_x0 );
                box.m_y0 = std::min( box.m_y0, rect.m_y0 );
                box.m_x1 = std::max( box.m_x1, rect.m_x1 );
                box.m_y1 = std::max( box.m_y1, rect.m_y1 );
            }
        }

        for( const SIDE_BOX& box : sides )
        {
            if( box.m_used )
                parts.push_back( LAND_RECT{ box.m_x0, box.m_y0, box.m_x1, box.m_y1 }.Inflated( excess ) );
        }

        if( aSpec.m_hasExposedPad )
        {
            parts.push_back( LAND_RECT{ -aSpec.m_exposedPadX / 2.0, -aSpec.m_exposedPadY / 2.0,
                                        aSpec.m_exposedPadX / 2.0, aSpec.m_exposedPadY / 2.0 }
                                     .Inflated( excess ) );
        }
    }

    for( LAND_RECT& part : parts )
    {
        part = { RoundToBase( part.m_x0, OUTLINE_STYLE::COURTYARD_GRID ),
                 RoundToBase( part.m_y0, OUTLINE_STYLE::COURTYARD_GRID ),
                 RoundToBase( part.m_x1, OUTLINE_STYLE::COURTYARD_GRID ),
                 RoundToBase( part.m_y1, OUTLINE_STYLE::COURTYARD_GRID ) };
    }

    addClosedOutline( pattern.m_courtyard, unionOutline( parts ) );

    // Silkscreen: the body's outline, offset outward, kept the clearance from every pad
    const double clearance = OUTLINE_STYLE::SILK_PAD_CLEARANCE + OUTLINE_STYLE::SILK_LINE_WIDTH / 2.0;

    std::vector<LAND_RECT> blockers;

    for( const LAND_PAD& pad : pattern.m_pads )
    {
        if( pad.m_kind != LAND_PAD::KIND::PASTE )
            blockers.push_back( padRect( pad ).Inflated( clearance ) );
    }

    const double silkX = bodyX / 2.0 + OUTLINE_STYLE::SILK_BODY_OFFSET;
    const double silkY = bodyY / 2.0 + OUTLINE_STYLE::SILK_BODY_OFFSET;

    addClippedLine( pattern.m_silkscreen, { -silkX, -silkY }, { silkX, -silkY }, blockers,
                    OUTLINE_STYLE::SILK_MINIMUM_LENGTH );
    addClippedLine( pattern.m_silkscreen, { -silkX, silkY }, { silkX, silkY }, blockers,
                    OUTLINE_STYLE::SILK_MINIMUM_LENGTH );
    addClippedLine( pattern.m_silkscreen, { -silkX, -silkY }, { -silkX, silkY }, blockers,
                    OUTLINE_STYLE::SILK_MINIMUM_LENGTH );
    addClippedLine( pattern.m_silkscreen, { silkX, -silkY }, { silkX, silkY }, blockers,
                    OUTLINE_STYLE::SILK_MINIMUM_LENGTH );

    // The pin 1 marker sits just beyond the first land, away from the body's center along the row
    if( !pattern.m_pads.empty() )
    {
        const LAND_PAD& first = pattern.m_pads.front();
        const double    dot = 0.1;
        const double    reach = clearance + dot;

        pattern.m_silkscreenDots.push_back( { { first.m_x, first.m_y - first.m_height / 2.0 - reach }, dot } );
    }

    double minX, minY, maxX, maxY;
    LAND_PATTERN::Bounds( pattern.m_courtyard, minX, minY, maxX, maxY );

    pattern.m_referenceAt = { 0.0, minY - 1.0 };
    pattern.m_valueAt = { 0.0, maxY + 1.0 };
    return pattern;
}


std::vector<CHIP_SIZE> ChipSizes( char aPrefix )
{
    using V = TOLERANCED_VALUE;

    // IPC-SM-782 body sizes of the chip resistors, with the terminal length T. The capacitor table differs from 0603
    // to 1812 (its bodies are bigger and their terminals longer).
    const bool capacitor = aPrefix == 'C';

    std::vector<CHIP_SIZE> sizes;

    sizes.push_back(
            { "0201", "0603", V::PlusMinus( 0.6, 0.05 ), V::PlusMinus( 0.3, 0.05 ), V::PlusMinus( 0.15, 0.05 ) } );

    if( capacitor )
        sizes.push_back( { "0402", "1005", V::Range( 0.9, 1.1 ), V::Range( 0.4, 0.6 ), V::Range( 0.1, 0.3 ) } );
    else
        sizes.push_back( { "0402", "1005", V::Range( 1.0, 1.1 ), V::Range( 0.48, 0.6 ), V::Range( 0.1, 0.3 ) } );

    if( capacitor )
    {
        sizes.push_back( { "0603", "1608", V::Range( 1.45, 1.75 ), V::Range( 0.65, 0.95 ), V::Range( 0.2, 0.5 ) } );
        sizes.push_back( { "0805", "2012", V::Range( 1.8, 2.2 ), V::Range( 1.05, 1.45 ), V::Range( 0.25, 0.55 ) } );
        sizes.push_back( { "1206", "3216", V::Range( 3.0, 3.4 ), V::Range( 1.4, 1.8 ), V::Range( 0.25, 0.75 ) } );
        sizes.push_back( { "1210", "3225", V::Range( 3.0, 3.4 ), V::Range( 2.3, 2.7 ), V::Range( 0.25, 0.75 ) } );
        sizes.push_back( { "1812", "4532", V::Range( 4.2, 4.8 ), V::Range( 3.0, 3.4 ), V::Range( 0.25, 0.95 ) } );
    }
    else
    {
        sizes.push_back( { "0603", "1608", V::Range( 1.5, 1.7 ), V::Range( 0.7, 0.95 ), V::Range( 0.15, 0.4 ) } );
        sizes.push_back( { "0805", "2012", V::Range( 1.85, 2.15 ), V::Range( 1.1, 1.4 ), V::Range( 0.15, 0.65 ) } );
        sizes.push_back( { "1206", "3216", V::Range( 3.05, 3.35 ), V::Range( 1.45, 1.75 ), V::Range( 0.25, 0.75 ) } );
        sizes.push_back( { "1210", "3225", V::Range( 3.05, 3.35 ), V::Range( 2.34, 2.64 ), V::Range( 0.25, 0.75 ) } );
        sizes.push_back(
                { "1812", "4532", V::PlusMinus( 4.5, 0.2 ), V::PlusMinus( 3.2, 0.2 ), V::PlusMinus( 0.5, 0.2 ) } );
    }

    sizes.push_back( { "2010", "5025", V::Range( 4.85, 5.15 ), V::Range( 2.35, 2.65 ), V::Range( 0.35, 0.85 ) } );
    sizes.push_back( { "2512", "6332", V::Range( 6.15, 6.45 ), V::Range( 3.05, 3.35 ), V::Range( 0.35, 0.85 ) } );

    return sizes;
}

} // namespace IPC7351
