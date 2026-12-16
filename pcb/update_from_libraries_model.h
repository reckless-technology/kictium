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
#ifndef UPDATE_FROM_LIBRARIES_MODEL_H
#define UPDATE_FROM_LIBRARIES_MODEL_H

#include <functional>
#include <memory>
#include <vector>

#include <wx/string.h>

#include "footprint_library_diff.h"

class BOARD;
class FOOTPRINT;
class LIB_ID;
class UNITS_PROVIDER;

/// One row of Update From PCB Libraries' parts list: a component on the board against its library footprint.
struct UPDATE_FROM_LIBRARIES_ROW
{
    FOOTPRINT*                 m_footprint; ///< the component's footprint on the board
    wxString                   m_designator;
    wxString                   m_footprintName;    ///< the board's footprint
    wxString                   m_libraryFootprint; ///< the library footprint it is compared against
    wxString                   m_path;             ///< the library it was found in, or the library it names
    bool                       m_isFound;          ///< the library footprint could be read
    bool                       m_isUpdate;         ///< ticked for an update; a mismatch starts ticked
    FOOTPRINT_LIBRARY_DIFF     m_diff;
    std::shared_ptr<FOOTPRINT> m_library; ///< the library footprint read, for the preview and the update

    bool IsMatch() const { return m_isFound && m_diff.IsMatch(); }
};

/// Reads a library footprint; null when it cannot be found or read.
using LIBRARY_FOOTPRINT_READER = std::function<std::unique_ptr<FOOTPRINT>( const LIB_ID& aFootprint )>;

/// The file or folder of a footprint library, by its nickname; empty when the library is not in the tables.
using LIBRARY_PATH_READER = std::function<wxString( const wxString& aNickname )>;

/**
 * Compare every component on the board that names a library footprint with that footprint, by its library and name
 * (the footprint's LIB_ID). A footprint that cannot be read is a mismatch whose differences are every primitive of the
 * board's copy, as Altium shows a component whose library is missing. Rows are in designator order.
 */
std::vector<UPDATE_FROM_LIBRARIES_ROW> CompareBoardWithLibraries( BOARD& aBoard, const FOOTPRINT_DIFF_LAYERS& aLayers,
                                                                  const LIBRARY_FOOTPRINT_READER& aReadFootprint,
                                                                  const LIBRARY_PATH_READER&      aReadPath,
                                                                  UNITS_PROVIDER&                 aUnits );

/// The parts list's title: how many components do not match their library footprints.
wxString PartsListTitle( const std::vector<UPDATE_FROM_LIBRARIES_ROW>& aRows );

/// A library path as the parts list shows it: the drive or root, "...", the library's folder and the library.
wxString ShortenLibraryPath( const wxString& aPath );

/**
 * The layers the board uses, Altium's rows in Layers To Include: those of its footprints' items, its drawings, tracks
 * and zones, among its enabled layers.
 */
LSET UsedBoardLayers( const BOARD& aBoard );

#endif // UPDATE_FROM_LIBRARIES_MODEL_H
