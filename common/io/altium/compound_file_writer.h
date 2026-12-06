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

#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <wx/string.h>


/**
 * Writer for Microsoft compound files (OLE structured storage, [MS-CFB] version 3 with 512-byte
 * sectors), the container every Altium binary document is stored in.
 *
 * Storages and streams are collected in memory and laid out when the file is written: directory
 * sectors, mini FAT and mini stream for streams under 4096 bytes, FAT and DIFAT sectors. The
 * directory tree is written as a balanced red-black tree, children ordered as [MS-CFB] 2.6.4 says.
 * Reading is done by ALTIUM_COMPOUND_FILE.
 */
class COMPOUND_FILE_WRITER
{
public:
    COMPOUND_FILE_WRITER();
    ~COMPOUND_FILE_WRITER();

    COMPOUND_FILE_WRITER( const COMPOUND_FILE_WRITER& ) = delete;
    COMPOUND_FILE_WRITER& operator=( const COMPOUND_FILE_WRITER& ) = delete;

    /**
     * Add a storage (a directory) at \a aPath, "/"-separated and relative to the root. The parents
     * must exist. Adding a storage that exists is not an error.
     *
     * @throw std::invalid_argument for a name over 31 UTF-16 units, a duplicate stream or a missing parent.
     */
    void AddStorage( const std::string& aPath );

    /**
     * Add a stream at \a aPath, whose parent storage must exist.
     */
    void AddStream( const std::string& aPath, const std::vector<uint8_t>& aData );

    /// The whole file as bytes
    std::vector<uint8_t> ToBuffer() const;

    /// Write the file; @throw std::runtime_error if it cannot be written.
    void Write( const wxString& aFilePath ) const;

private:
    struct NODE;

    NODE* findNode( const std::string& aPath ) const;
    NODE* findParent( const std::string& aPath, std::string& aLeafName ) const;

    std::unique_ptr<NODE> m_root;
};


/**
 * The names a compound file's storages are keyed by for a library whose items have names of their own (an Altium
 * symbol or footprint library).
 *
 * A storage name is at most 31 UTF-16 units, may not be empty and may not contain / \ : ! or ;, two names that differ
 * only in case are one name, and none may be a name the file uses itself. An item whose own name does not fit
 * is keyed by a shortened one and the pair is listed in the file's SectionKeys stream, which is how Altium does it.
 * Every key made here is unique, so two names that shorten to the same text stay distinct.
 */
class COMPOUND_STORAGE_KEYS
{
public:
    /// @param aReservedNames names of the file's own root entries (FileHeader, SectionKeys...), which no key may take
    /// @param aAsciiOnly     replace every character outside printable ASCII
    explicit COMPOUND_STORAGE_KEYS( const std::vector<std::string>& aReservedNames, bool aAsciiOnly = false );

    /// The key for the item named \a aName, different from every key made before
    std::string KeyFor( const wxString& aName );

    /// The name made storable, with no uniqueness: the text KeyFor starts from
    static wxString Sanitize( const wxString& aName, bool aAsciiOnly = false );

private:
    std::set<std::string> m_taken; ///< upper-cased keys, which is how the format compares names
    bool                  m_asciiOnly;
};
