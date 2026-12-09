/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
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

/**
 * @file i18n_utility.h
 * @brief Some functions to handle hotkeys in KiCad
 */

#ifndef I18N_UTILITY_H
#define I18N_UTILITY_H

#include <wx/string.h>
#include <kicommon.h>

// A define to allow translation of strings which must be stored in English (for instance
// because they are used both as keywords and as messages in dialogs
// We do not want to use the _( x ) usual macro from wxWidgets, which calls wxGetTranslation(),
// because the English string is used in key file configuration
// The translated string is used only when displaying the help window.
// Therefore translation tools have to use the "_" and the "_HKI" prefix to extract
// strings to translate
#define _HKI( x ) wxT( x )

/**
 * Replace the {product} token in a translated string with the product name (GetProductName(): "KiCad" or "Kictium").
 *
 * @return aText with every {product} replaced, or aText itself when it has none
 */
KICOMMON_API wxString SubstituteProductName( const wxString& aText );

/**
 * Translate a string that names the program the user is running, which is written with {product} where the name goes.
 * The token is part of the message id, so a translation keeps it, and the name is put in after the lookup. Do not
 * write the product name itself in a user-facing string: tools/reckless/product_names.py checks that.
 *
 * This header does not include <wx/intl.h>, which defines the macro _(): a header that is included widely must not
 * define _() before every file that has a template parameter of that name (Boost.Test's data sets) is through.
 * A file that uses _PRODUCT() has _() from wx, as it would for _().
 */
#define _PRODUCT( x ) SubstituteProductName( _( x ) )

#endif // I18N_UTILITY_H
