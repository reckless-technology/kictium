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

#ifndef QA_UTILS_LATIN1_LOCALE_H
#define QA_UTILS_LATIN1_LOCALE_H

#include <clocale>
#include <string>

#include <wx/strconv.h>

namespace KI_TEST
{

/**
 * For as long as this lives, a narrow string is converted to or from a wxString without a named encoding as Latin-1, in
 * the "C" locale: what a Windows code page does to UTF-8, and what macOS does in "C".  Code which relies on the locale's
 * conversion to carry UTF-8 garbles it here, whatever the system running the test.
 */
class SCOPED_LATIN1_LOCALE
{
public:
    SCOPED_LATIN1_LOCALE() :
            m_locale( std::setlocale( LC_CTYPE, nullptr ) ),
            m_conversion( &wxConvLibc )
    {
        std::setlocale( LC_CTYPE, "C" );
        wxConvLibcPtr = &wxConvISO8859_1;
    }

    ~SCOPED_LATIN1_LOCALE()
    {
        wxConvLibcPtr = m_conversion;
        std::setlocale( LC_CTYPE, m_locale.c_str() );
    }

    SCOPED_LATIN1_LOCALE( const SCOPED_LATIN1_LOCALE& ) = delete;
    SCOPED_LATIN1_LOCALE& operator=( const SCOPED_LATIN1_LOCALE& ) = delete;

private:
    std::string m_locale;
    wxMBConv*   m_conversion;
};

} // namespace KI_TEST

#endif // QA_UTILS_LATIN1_LOCALE_H
