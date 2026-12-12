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

#ifndef STACKUP_VALIDATION_H
#define STACKUP_VALIDATION_H

#include <wx/string.h>

/**
 * @file stackup_validation.h
 *
 * The one rule for the values of a stackup layer, and the one text for each refusal, for Board Setup's Physical
 * Stackup page, the Stackup tab and its Modify Layer dialog alike (#247).
 */

/// A value a stackup layer carries that Board Setup checks
enum class STACKUP_VALUE
{
    EPSILON_R,
    LOSS_TANGENT,
    SPECIFIED_FREQUENCY,
    THICKNESS
};


/// Whether a layer may have this value: none of them may be negative (0 stands for "not used")
bool IsValidStackupValue( STACKUP_VALUE aKind, double aValue );

/// The text shown when a value of this kind is refused, as Board Setup has always shown it
wxString StackupValueError( STACKUP_VALUE aKind );

/// Read a number typed in a stackup field: in the locale's form, else in the C form ("4.5" where the locale writes "4,5")
bool ParseStackupNumber( const wxString& aText, double* aValue );

#endif // STACKUP_VALIDATION_H
