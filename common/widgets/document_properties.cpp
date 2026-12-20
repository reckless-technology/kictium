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


std::optional<long long> DocumentLengthFromString( const EDA_IU_SCALE& aIuScale, EDA_UNITS aUnits,
                                                   const wxString& aText )
{
    const wxString text = aText.Strip( wxString::both );

    // DoubleValueFromString reads the leading run of digits, signs and decimal points; without a digit in that run
    // it reads 0, and the text is not a length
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

    const double length = EDA_UNIT_UTILS::UI::DoubleValueFromString( aIuScale, aUnits, text, EDA_DATA_TYPE::DISTANCE );

    if( !std::isfinite( length ) || length < static_cast<double>( std::numeric_limits<int>::min() )
        || length > static_cast<double>( std::numeric_limits<int>::max() ) )
    {
        return std::nullopt;
    }

    return std::llround( length );
}
