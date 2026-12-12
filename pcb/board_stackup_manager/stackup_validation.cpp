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

#include "stackup_validation.h"

#include <wx/translation.h>


bool IsValidStackupValue( STACKUP_VALUE aKind [[maybe_unused]], double aValue )
{
    return aValue >= 0.0;
}


wxString StackupValueError( STACKUP_VALUE aKind )
{
    switch( aKind )
    {
    case STACKUP_VALUE::EPSILON_R:
        return _( "Incorrect value for Epsilon R (Epsilon R must be positive or null if not used)" );

    case STACKUP_VALUE::LOSS_TANGENT:
        return _( "Incorrect value for Loss tg (Loss tg must be positive or null if not used)" );

    case STACKUP_VALUE::SPECIFIED_FREQUENCY:
        return _( "Incorrect value for specified frequency (must be positive or null if not used)" );

    case STACKUP_VALUE::THICKNESS: return _( "A layer thickness is < 0. Fix it" );
    }

    return wxEmptyString;
}


bool ParseStackupNumber( const wxString& aText, double* aValue )
{
    return aText.ToDouble( aValue ) || aText.ToCDouble( aValue );
}
