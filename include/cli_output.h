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

#ifndef CLI_OUTPUT_H
#define CLI_OUTPUT_H

#include <cstdio>

#include <kicommon.h>
#include <wx/string.h>

/**
 * Write \a aText to \a aStream as the command-line program's output (#978).
 *
 * A C stream takes the orientation of its first write, wide or byte, and the C library may refuse every later write of
 * the other kind (glibc does, with nothing shown). wx's log target writes bytes, and so do the libraries the program
 * loads, so off Windows the text goes as UTF-8 bytes (fputs): no write the program makes is lost after one of theirs,
 * and none of theirs after one of the program's. Windows' C library does not enforce orientation, and a byte write
 * there goes through the ANSI code page, which loses characters a translated message needs, so on Windows the text goes
 * as a wide write (wxFprintf), as before.
 *
 * @return a negative number when the write failed.
 */
KICOMMON_API int CliWrite( FILE* aStream, const wxString& aText );


/**
 * wxFprintf() for the command-line program: format as wxString::Format() does, then write with CliWrite(). Every
 * message the program writes to stdout or stderr goes through this or CliWrite() (tools/reckless/check_cli_output.py).
 */
template <typename... ARGUMENTS>
int CliPrintf( FILE* aStream, const wxFormatString& aFormat, const ARGUMENTS&... aArguments )
{
    return CliWrite( aStream, wxString::Format( aFormat, aArguments... ) );
}

#endif // CLI_OUTPUT_H
