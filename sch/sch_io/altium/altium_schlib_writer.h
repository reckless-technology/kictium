/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic library and the
 * binary pin record, re-implemented here from reading its SchLib writer.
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

#ifndef ALTIUM_SCHLIB_WRITER_H_
#define ALTIUM_SCHLIB_WRITER_H_

#include <cstdint>
#include <map>
#include <vector>

#include <wx/string.h>

class LIB_SYMBOL;


/**
 * Writes symbols as an Altium schematic library (.SchLib, "Protel for Windows - Schematic Library
 * Editor Binary File Version 5.0").
 *
 * What is written is what SCH_IO_ALTIUM reads back: the component record, binary pins with their
 * fractional coordinates, rectangles, lines, polylines, polygons, circles, arcs, text, the
 * designator, parameters (the value as the Comment and the other fields by name) and the
 * footprint as an implementation. Anything else a symbol holds is left out; the library's
 * round-trip test lists what.
 */
class ALTIUM_SCHLIB_WRITER
{
public:
    struct OPTIONS
    {
        /**
         * The face every font of the library's font table names. Empty names none: the importer
         * then draws text where the file says and does not emulate the face's metrics, which is
         * what makes text positions round trip exactly. Altium's own files always name a face.
         */
        wxString m_fontFace;
    };

    ALTIUM_SCHLIB_WRITER() = default;
    explicit ALTIUM_SCHLIB_WRITER( const OPTIONS& aOptions ) :
            m_options( aOptions )
    {
    }

    /// The library as the bytes of its compound file; @throw IO_ERROR for a symbol that cannot be written.
    std::vector<uint8_t> Serialize( const std::vector<const LIB_SYMBOL*>& aSymbols ) const;

    /// @throw IO_ERROR if the file cannot be written
    void Write( const wxString& aFilePath, const std::vector<const LIB_SYMBOL*>& aSymbols ) const;

    /// What the last Serialize() or Write() left out, by reason, with how many items
    const std::map<wxString, int>& GetLosses() const { return m_losses; }

private:
    OPTIONS                         m_options;
    mutable std::map<wxString, int> m_losses;
};

#endif // ALTIUM_SCHLIB_WRITER_H_
