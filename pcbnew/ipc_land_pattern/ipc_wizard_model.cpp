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

#include "ipc_wizard_model.h"

#include <cmath>

using namespace IPC7351;

namespace
{

void checkRange( std::vector<std::string>& aErrors, const std::string& aLabel, const TOLERANCED_VALUE& aValue,
                 bool aMayBeZero = false )
{
    if( !( aValue.m_min >= 0.0 ) || !( aValue.m_max >= 0.0 ) || ( !aMayBeZero && aValue.m_min <= 0.0 ) )
        aErrors.push_back( aLabel + " must be bigger than zero." );
    else if( aValue.m_min > aValue.m_max )
        aErrors.push_back( aLabel + ": the minimum is bigger than the maximum." );
}

}  // anonymous namespace


const std::vector<IPC_WIZARD_FAMILY>& IpcWizardFamilies()
{
    static const std::vector<IPC_WIZARD_FAMILY> families = {
        { PACKAGE_FAMILY::CHIP, "Chip", "Two-terminal resistors and capacitors", "0201 to 2512" },
        { PACKAGE_FAMILY::SOIC, "SOIC / SOP", "Gull-wing leads on two sides",
          "SOIC, SOP, SSOP, TSSOP" },
        { PACKAGE_FAMILY::QFN, "QFN / DFN", "No-lead, terminals on four sides", "QFN, VQFN, WQFN, DFN" },
        { PACKAGE_FAMILY::QFP, "QFP", "Gull-wing leads on four sides",
          "QFP, LQFP, TQFP, VQFP" } };

    return families;
}


IPC_WIZARD_MODEL IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY aFamily )
{
    IPC_WIZARD_MODEL model;
    model.m_family = aFamily;

    // A 0603 resistor (IPC-SM-782 page 72)
    model.m_chip.m_prefix = "R";
    model.m_chip.m_imperialCode = "0603";
    model.m_chip.m_metricCode = "1608";
    model.m_chip.m_bodyLength = TOLERANCED_VALUE::Range( 1.5, 1.7 );
    model.m_chip.m_bodyWidth = TOLERANCED_VALUE::Range( 0.7, 0.95 );
    model.m_chip.m_terminalLength = TOLERANCED_VALUE::Range( 0.15, 0.4 );

    LEADED_SPEC& leaded = model.m_leaded;
    leaded.m_family = aFamily;

    switch( aFamily )
    {
    case PACKAGE_FAMILY::SOIC:
        // JEDEC MS-012AA, the 8-pin narrow body
        leaded.m_package = "SOIC";
        leaded.m_pinsX = 0;
        leaded.m_pinsY = 4;
        leaded.m_pitch = 1.27;
        leaded.m_bodyX = TOLERANCED_VALUE::PlusMinus( 3.9, 0.1 );
        leaded.m_bodyY = TOLERANCED_VALUE::Range( 4.8, 5.0 );
        leaded.m_overallX = TOLERANCED_VALUE::PlusMinus( 6.0, 0.2 );
        leaded.m_overallY = leaded.m_overallX;
        leaded.m_leadLength = TOLERANCED_VALUE::Range( 0.4, 1.27 );
        leaded.m_leadWidth = TOLERANCED_VALUE::Range( 0.31, 0.51 );
        break;

    case PACKAGE_FAMILY::QFN:
        // A 32-pin 5 mm package with a 3.1 mm exposed pad
        leaded.m_package = "QFN";
        leaded.m_pinsX = 8;
        leaded.m_pinsY = 8;
        leaded.m_pitch = 0.5;
        leaded.m_bodyX = TOLERANCED_VALUE::PlusMinus( 5.0, 0.1 );
        leaded.m_bodyY = leaded.m_bodyX;
        leaded.m_leadLength = TOLERANCED_VALUE::Range( 0.3, 0.5 );
        leaded.m_leadWidth = TOLERANCED_VALUE::Range( 0.18, 0.3 );
        leaded.m_hasExposedPad = true;
        leaded.m_exposedPadX = 3.1;
        leaded.m_exposedPadY = 3.1;
        break;

    case PACKAGE_FAMILY::QFP:
        // JEDEC MS-026, the 48-pin 7 mm package
        leaded.m_package = "LQFP";
        leaded.m_pinsX = 12;
        leaded.m_pinsY = 12;
        leaded.m_pitch = 0.5;
        leaded.m_bodyX = TOLERANCED_VALUE::Exact( 7.0 );
        leaded.m_bodyY = leaded.m_bodyX;
        leaded.m_overallX = TOLERANCED_VALUE::Exact( 9.0 );
        leaded.m_overallY = leaded.m_overallX;
        leaded.m_leadLength = TOLERANCED_VALUE::Range( 0.45, 0.75 );
        leaded.m_leadWidth = TOLERANCED_VALUE::Range( 0.17, 0.27 );
        break;

    case PACKAGE_FAMILY::CHIP: break;
    }

    return model;
}


std::vector<std::string> IPC_WIZARD_MODEL::Validate() const
{
    std::vector<std::string> errors;

    if( m_options.m_process.m_fabrication < 0.0 || m_options.m_process.m_placement < 0.0 )
        errors.push_back( "The fabrication and placement tolerances cannot be negative." );

    if( m_options.m_overrideCourtyardExcess && m_options.m_courtyardExcess < 0.0 )
        errors.push_back( "The courtyard excess cannot be negative." );

    if( m_family == PACKAGE_FAMILY::CHIP )
    {
        checkRange( errors, "L, the body length", m_chip.m_bodyLength );
        checkRange( errors, "W, the body width", m_chip.m_bodyWidth );
        checkRange( errors, "T, the terminal length", m_chip.m_terminalLength );

        if( errors.empty() && m_chip.m_terminalLength.m_max * 2.0 >= m_chip.m_bodyLength.m_min )
            errors.push_back( "T, the terminal length, is more than half of the body length." );

        if( m_chip.m_imperialCode.empty() )
            errors.push_back( "The size code is empty." );

        return errors;
    }

    const LEADED_SPEC& leaded = m_leaded;
    const bool         gullWing = m_family != PACKAGE_FAMILY::QFN;

    checkRange( errors, "D, the body length", leaded.m_bodyY );
    checkRange( errors, "E1, the body width", leaded.m_bodyX );
    checkRange( errors, "L, the lead length", leaded.m_leadLength );
    checkRange( errors, "b, the lead width", leaded.m_leadWidth );

    if( gullWing )
    {
        checkRange( errors, "E, the lead span across", leaded.m_overallX );

        if( m_family == PACKAGE_FAMILY::QFP )
            checkRange( errors, "D1, the lead span down", leaded.m_overallY );
    }

    if( !( leaded.m_pitch > 0.0 ) )
        errors.push_back( "e, the pitch, must be bigger than zero." );

    if( m_family == PACKAGE_FAMILY::SOIC )
    {
        if( leaded.m_pinsY < 1 || leaded.m_pinsX != 0 )
            errors.push_back( "A small outline package has at least two pins, half on each side." );
    }
    else if( leaded.m_pinsX < 1 || leaded.m_pinsY < 1 )
    {
        errors.push_back( "A quad package has pins on all four sides." );
    }

    if( leaded.m_hasExposedPad && ( !( leaded.m_exposedPadX > 0.0 ) || !( leaded.m_exposedPadY > 0.0 ) ) )
        errors.push_back( "The exposed pad's size must be bigger than zero." );

    if( !errors.empty() )
        return errors;

    if( gullWing && leaded.m_overallX.m_min <= leaded.m_bodyX.m_max )
        errors.push_back( "E, the lead span, is not bigger than the body width." );

    if( gullWing && leaded.m_pinsX > 0 && leaded.m_overallY.m_min <= leaded.m_bodyY.m_max )
        errors.push_back( "D1, the lead span down, is not bigger than the body length." );

    {
        const TOLERANCED_VALUE& span = gullWing ? leaded.m_overallX : leaded.m_bodyX;

        if( leaded.m_leadLength.m_max * 2.0 >= span.m_min )
            errors.push_back( "L, the lead length, is more than half of the lead span: the leads would meet." );
    }

    // The pins of a row run along the body
    if( leaded.m_pinsY > 0 && ( leaded.m_pinsY - 1 ) * leaded.m_pitch + leaded.m_leadWidth.m_max > leaded.m_bodyY.m_max )
        errors.push_back( "The pins on a left or right side do not fit along D, the body length." );

    if( leaded.m_pinsX > 0 && ( leaded.m_pinsX - 1 ) * leaded.m_pitch + leaded.m_leadWidth.m_max > leaded.m_bodyX.m_max )
        errors.push_back( "The pins on the top or bottom do not fit along E1, the body width." );

    if( leaded.m_leadWidth.m_max > leaded.m_pitch )
        errors.push_back( "b, the lead width, is bigger than the pitch." );

    if( errors.empty() )
    {
        // The model has to leave a land with a length
        LAND_PATTERN_OPTIONS options = m_options;

        const LEAD_STYLE style = gullWing ? GullWingStyleForPitch( leaded.m_pitch ) : LEAD_STYLE::FLAT_NO_LEAD;
        const LAND_EXTENT extent = CalculateLandExtent( style, options.m_density, options.m_process,
                                                        gullWing ? leaded.m_overallX : leaded.m_bodyX,
                                                        leaded.m_leadLength, leaded.m_leadWidth );

        if( extent.Length() <= 0.0 )
            errors.push_back( "The dimensions leave no land: the lead length is too long for the lead span." );
    }

    return errors;
}


LAND_PATTERN IPC_WIZARD_MODEL::Build() const
{
    LAND_PATTERN pattern;

    if( m_family == PACKAGE_FAMILY::CHIP )
        pattern = GenerateChipLandPattern( m_chip, m_options );
    else
        pattern = GenerateLeadedLandPattern( m_leaded, m_options );

    if( !m_nameOverride.empty() )
        pattern.m_name = m_nameOverride;

    return pattern;
}
