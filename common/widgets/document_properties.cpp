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

#include <widgets/document_properties.h>

#include <cmath>
#include <limits>

#include <wx/crt.h>


namespace
{
/**
 * The number the text starts with, converted from \a aUnits (or the unit typed after it) as a quantity of \a aType,
 * as DoubleValueFromString reads it; nothing when the text starts with no number, which that function reads as 0, and
 * nothing for a value that is not finite or lies outside [\a aLowest, \a aHighest].
 */
std::optional<long long> quantityFromString( const EDA_IU_SCALE& aIuScale, EDA_UNITS aUnits, const wxString& aText,
                                             EDA_DATA_TYPE aType, double aLowest, double aHighest )
{
    const wxString text = aText.Strip( wxString::both );

    // DoubleValueFromString reads the leading run of digits, signs and decimal points; without a digit in that run
    // it reads 0, and the text is not a quantity
    bool hasDigit = false;

    for( wxUniChar character : text )
    {
        if( character >= '0' && character <= '9' )
            hasDigit = true;
        else if( character != '+' && character != '-' && character != '.' && character != ',' )
            break;
    }

    if( !hasDigit )
        return std::nullopt;

    const double quantity = EDA_UNIT_UTILS::UI::DoubleValueFromString( aIuScale, aUnits, text, aType );

    if( !std::isfinite( quantity ) || quantity < aLowest || quantity > aHighest )
        return std::nullopt;

    return std::llround( quantity );
}
} // namespace


std::optional<long long> DocumentLengthFromString( const EDA_IU_SCALE& aIuScale, EDA_UNITS aUnits,
                                                   const wxString& aText )
{
    // An int's range, where every LENGTH row stores its value
    return quantityFromString( aIuScale, aUnits, aText, EDA_DATA_TYPE::DISTANCE,
                               static_cast<double>( std::numeric_limits<int>::min() ),
                               static_cast<double>( std::numeric_limits<int>::max() ) );
}


std::optional<long long> DocumentAreaFromString( const EDA_IU_SCALE& aIuScale, EDA_UNITS aUnits, const wxString& aText )
{
    // A long long's range, where a zone stores its areas: -2^63 is exact as a double, and the largest double below
    // 2^63 is the highest that llround returns without overflow
    constexpr double TWO_TO_THE_63 = 9223372036854775808.0;
    return quantityFromString( aIuScale, aUnits, aText, EDA_DATA_TYPE::AREA, -TWO_TO_THE_63,
                               std::nextafter( TWO_TO_THE_63, 0.0 ) );
}
