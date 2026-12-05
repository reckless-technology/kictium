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

#ifndef IPC_LAND_PATTERN_H
#define IPC_LAND_PATTERN_H

#include <string>
#include <vector>

/**
 * IPC-7351 land patterns (#303, piece 2): the solder-fillet model that turns a package's toleranced body and lead
 * dimensions into pads, and the courtyard, silkscreen and fabrication outlines drawn around them. Everything here is
 * plain numbers in millimeters, with no board or window, so the unit tests build land patterns and compare them with
 * KiCad's official footprint library, and the IPC Compliant Footprint Wizard turns the result into a footprint.
 *
 * The model (IPC-7351B, section 3), for a lead span L, an inside lead gap S and a lead width W, each with a min and a
 * max, a fabrication tolerance F and a placement tolerance P:
 *
 *   Zmax = Lmin + 2 Jt + sqrt( CL^2 + F^2 + P^2 )   outside edge of the land pair (toe fillet Jt)
 *   Gmin = Smax - 2 Jh - sqrt( CS^2 + F^2 + P^2 )   inside edge of the land pair (heel fillet Jh)
 *   Xmax = Wmin + 2 Js + sqrt( CW^2 + F^2 + P^2 )   land width (side fillet Js)
 *
 * where C is the tolerance (max - min) of each dimension. A dimension built from others, as S is from the lead span and
 * the lead length T (S = L - 2 T), has a root-sum-square tolerance rather than the sum of the parts, and its minimum
 * and maximum are pulled in by half of the difference. Z, G and X are rounded to the grid of the lead style. The land
 * is then (Zmax - Gmin) / 2 long, centered at (Zmax + Gmin) / 4 from the center of the package.
 *
 * The fillet goals and the rounding grids are the IPC-7351B tables as KiCad's footprint generator
 * (kicad-footprint-generator) applies them, since that is what the official library was made with.
 */
namespace IPC7351
{

/// The three density levels of the standard: Level C, B and A.
enum class DENSITY_LEVEL
{
    LEAST,   ///< smallest land, for the densest boards
    NOMINAL, ///< the default
    MOST     ///< biggest land, for the most robust solder joint
};

/// The families of package the wizard has.
enum class PACKAGE_FAMILY
{
    CHIP, ///< two-terminal chip resistors and capacitors
    SOIC, ///< small outline packages with gull-wing leads on two sides (SOIC, SOP, SSOP, TSSOP)
    QFN,  ///< flat no-lead packages with pads on four sides (QFN, DFN with an exposed pad)
    QFP   ///< quad flat packages with gull-wing leads on four sides (QFP, LQFP, TQFP)
};

/// The lead styles of the standard that the families use; each has its own fillet goals and rounding grid.
enum class LEAD_STYLE
{
    CHIP_SMALL,             ///< rectangular end terminations of chips smaller than 0603 (1608 metric)
    CHIP,                   ///< rectangular end terminations of 0603 and bigger chips
    GULL_WING_LARGE_PITCH,  ///< gull wing, pitch of 0.625 mm and more
    GULL_WING_SMALL_PITCH,  ///< gull wing, a pitch under 0.625 mm
    FLAT_NO_LEAD            ///< flat no-lead (QFN, DFN) terminals with a toe fillet
};

/// A dimension with a minimum, a nominal and a maximum, in millimeters.
struct TOLERANCED_VALUE
{
    double m_min = 0.0;
    double m_nominal = 0.0;
    double m_max = 0.0;

    /// A value with no tolerance.
    static TOLERANCED_VALUE Exact( double aValue ) { return { aValue, aValue, aValue }; }

    /// aNominal plus and minus aTolerance.
    static TOLERANCED_VALUE PlusMinus( double aNominal, double aTolerance )
    {
        return { aNominal - aTolerance, aNominal, aNominal + aTolerance };
    }

    /// From a minimum and a maximum, the nominal being their middle.
    static TOLERANCED_VALUE Range( double aMin, double aMax ) { return { aMin, ( aMin + aMax ) / 2.0, aMax }; }

    double Tolerance() const { return m_max - m_min; }
};

/// The solder fillet goals of one lead style at one density level, and the courtyard excess, in millimeters.
struct FILLET_GOALS
{
    double m_toe = 0.0;
    double m_heel = 0.0;
    double m_side = 0.0;
    double m_courtyardExcess = 0.0;
};

/// The grids to which the toe (Z), heel (G) and side (X) dimensions of a land are rounded.
struct LAND_ROUNDING
{
    double m_toe = 0.05;
    double m_heel = 0.05;
    double m_side = 0.05;
};

/// The fillet goals of \a aStyle at \a aDensity.
FILLET_GOALS GetFilletGoals( LEAD_STYLE aStyle, DENSITY_LEVEL aDensity );

/// The rounding grids of \a aStyle.
LAND_ROUNDING GetLandRounding( LEAD_STYLE aStyle );

/// The gull-wing style for \a aPitch.
LEAD_STYLE GullWingStyleForPitch( double aPitch );

/// The chip style for a chip of \a aBodyLength: parts shorter than a 0603 (1.6 mm) are the small style.
LEAD_STYLE ChipStyleForBodyLength( double aBodyLength );

/// The tolerances of the board house and of the assembly line, which the land has to absorb.
struct PROCESS_TOLERANCES
{
    double m_fabrication = 0.1; ///< F, IPC-7351B default for a board house
    double m_placement = 0.05;  ///< P, IPC-7351B default for a placement machine
};

/// The result of the fillet model for one land pair, before it is turned into pads.
struct LAND_EXTENT
{
    double m_zMax = 0.0; ///< outside edge to outside edge of the pair, rounded
    double m_gMin = 0.0; ///< inside edge to inside edge of the pair, rounded
    double m_xMax = 0.0; ///< width, rounded

    double Length() const { return ( m_zMax - m_gMin ) / 2.0; }
    double Center() const { return ( m_zMax + m_gMin ) / 4.0; }
};

/**
 * The land extent of one lead pair by the model above.
 *
 * @param aLeadSpan the outside to outside span of the leads, L.
 * @param aLeadLength the length of a lead, T, from which the inside gap S = L - 2 T is made.
 * @param aLeadWidth the width of a lead, W.
 */
LAND_EXTENT CalculateLandExtent( LEAD_STYLE aStyle, DENSITY_LEVEL aDensity, const PROCESS_TOLERANCES& aProcess,
                                 const TOLERANCED_VALUE& aLeadSpan, const TOLERANCED_VALUE& aLeadLength,
                                 const TOLERANCED_VALUE& aLeadWidth );

/// round( aValue / aBase ) * aBase, with halves rounded away from zero and a ties-tolerant comparison (so that
/// 2.455 / 0.01, which a double holds as 245.49999999999997, rounds to 246).
double RoundToBase( double aValue, double aBase );

// -------------------------------------------------------------------------------------------------------------------
// Land patterns
// -------------------------------------------------------------------------------------------------------------------

struct LAND_POINT
{
    double m_x = 0.0;
    double m_y = 0.0;
};

/// A straight line of a silkscreen, fabrication or courtyard outline.
struct LAND_LINE
{
    LAND_POINT m_start;
    LAND_POINT m_end;
};

/// A filled circle (the pin 1 marker).
struct LAND_DOT
{
    LAND_POINT m_center;
    double     m_radius = 0.0;
};

struct LAND_PAD
{
    enum class KIND
    {
        SIGNAL, ///< a numbered pad on the copper, mask and paste layers
        EXPOSED, ///< the thermal pad of a QFN or an exposed-pad gull-wing, on the copper and mask layers
        PASTE   ///< a paste-only pad that splits the paste of the exposed pad
    };

    KIND        m_kind = KIND::SIGNAL;
    std::string m_number;
    double      m_x = 0.0;
    double      m_y = 0.0;
    double      m_width = 0.0;
    double      m_height = 0.0;
};

/// What the wizard builds a footprint from.
struct LAND_PATTERN
{
    std::string m_name;
    std::string m_description;
    std::string m_keywords;

    std::vector<LAND_PAD>  m_pads;
    std::vector<LAND_LINE> m_courtyard; ///< a closed outline, 0.05 mm
    std::vector<LAND_LINE> m_silkscreen; ///< 0.12 mm
    std::vector<LAND_LINE> m_fabrication; ///< the package body, 0.1 mm
    std::vector<LAND_DOT>  m_silkscreenDots; ///< the pin 1 marker
    LAND_POINT             m_referenceAt; ///< above the courtyard
    LAND_POINT             m_valueAt;     ///< below the courtyard
    double                 m_bodyWidth = 0.0;  ///< the nominal body, for the size of the fabrication text
    double                 m_bodyHeight = 0.0;

    /// The bounding box of the lines of a courtyard.
    static void Bounds( const std::vector<LAND_LINE>& aLines, double& aMinX, double& aMinY, double& aMaxX,
                        double& aMaxY );
};

/// The line widths, offsets and grids of the house footprint style (KiCad library conventions).
struct OUTLINE_STYLE
{
    static constexpr double SILK_LINE_WIDTH = 0.12;
    static constexpr double SILK_PAD_CLEARANCE = 0.2;
    static constexpr double SILK_PAD_CLEARANCE_SMALL_PARTS = 0.1;
    static constexpr double SILK_BODY_OFFSET = 0.11;
    static constexpr double SILK_MINIMUM_LENGTH = 0.2;
    static constexpr double FAB_LINE_WIDTH = 0.1;
    static constexpr double FAB_BEVEL_ABSOLUTE = 1.0;
    static constexpr double FAB_BEVEL_RELATIVE = 0.25;
    static constexpr double COURTYARD_LINE_WIDTH = 0.05;
    static constexpr double COURTYARD_GRID = 0.01;
    static constexpr double CHIP_COURTYARD_GRID = 0.02;
    static constexpr double EXPOSED_PAD_TO_PAD_CLEARANCE = 0.2;
    static constexpr double PASTE_COVERAGE = 0.65;
    static constexpr double PASTE_GAP = 0.2;
};

/// What is common to every family: the density level, the process and optionally a courtyard excess of the user's own.
struct LAND_PATTERN_OPTIONS
{
    DENSITY_LEVEL      m_density = DENSITY_LEVEL::NOMINAL;
    PROCESS_TOLERANCES m_process;
    bool               m_overrideCourtyardExcess = false;
    double             m_courtyardExcess = 0.0; ///< used when m_overrideCourtyardExcess is set
};

/// A two-terminal chip: a resistor or a capacitor.
struct CHIP_SPEC
{
    std::string      m_prefix = "R";         ///< R or C
    std::string      m_imperialCode;         ///< 0603
    std::string      m_metricCode;           ///< 1608
    TOLERANCED_VALUE m_bodyLength;           ///< L, terminal to terminal
    TOLERANCED_VALUE m_bodyWidth;            ///< W
    TOLERANCED_VALUE m_terminalLength;       ///< T
};

/// A package with leads or terminals on two sides (SOIC, SOP, DFN) or four (QFP, QFN).
struct LEADED_SPEC
{
    PACKAGE_FAMILY   m_family = PACKAGE_FAMILY::SOIC;
    std::string      m_package = "SOIC";   ///< the name's first part: SOIC, SOP, TSSOP, QFN, LQFP, ...
    int              m_pinsX = 0;          ///< pins on the top and on the bottom edge each
    int              m_pinsY = 4;          ///< pins on the left and on the right edge each
    double           m_pitch = 1.27;
    TOLERANCED_VALUE m_bodyX;              ///< body size across
    TOLERANCED_VALUE m_bodyY;              ///< body size down
    TOLERANCED_VALUE m_overallX;           ///< gull wing: lead tip to lead tip across (QFN: not used)
    TOLERANCED_VALUE m_overallY;           ///< gull wing: lead tip to lead tip down
    TOLERANCED_VALUE m_leadLength;         ///< T
    TOLERANCED_VALUE m_leadWidth;          ///< W
    bool             m_hasExposedPad = false;
    double           m_exposedPadX = 0.0;
    double           m_exposedPadY = 0.0;
    int              m_pasteColumns = 0;   ///< 0 for what the size gives (about one paste pad per millimeter)
    int              m_pasteRows = 0;

    int PinCount() const { return 2 * ( m_pinsX + m_pinsY ); }
};

/// The pads, courtyard and outlines of a chip.
LAND_PATTERN GenerateChipLandPattern( const CHIP_SPEC& aSpec, const LAND_PATTERN_OPTIONS& aOptions );

/// The pads, courtyard and outlines of a gull-wing (SOIC, QFP) or flat no-lead (QFN) package.
LAND_PATTERN GenerateLeadedLandPattern( const LEADED_SPEC& aSpec, const LAND_PATTERN_OPTIONS& aOptions );

/// "Least", "Nominal" or "Most".
std::string DensityName( DENSITY_LEVEL aDensity );

/// A number as the library's footprint names write it: shortest form, no trailing zeros, "3.9", "0.5", "5".
std::string FormatDimension( double aValue );

/// One entry of the chip size table.
struct CHIP_SIZE
{
    const char*      m_imperial;
    const char*      m_metric;
    TOLERANCED_VALUE m_bodyLength;
    TOLERANCED_VALUE m_bodyWidth;
    TOLERANCED_VALUE m_terminalLength;
};

/// The chip sizes of the wizard, 0201 to 2512, for a resistor ('R') or a capacitor ('C') (IPC-SM-782 body sizes).
std::vector<CHIP_SIZE> ChipSizes( char aPrefix );

}  // namespace IPC7351

#endif
