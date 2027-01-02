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

#ifndef ALTIUM_COMPONENT_KIND_H_
#define ALTIUM_COMPONENT_KIND_H_

#include <map>
#include <utility>
#include <vector>

#include <wx/string.h>

#include <io/altium/altium_props_utils.h>

/**
 * Altium's ComponentKind, the kind of a part in a schematic and on a board, and what Kictium makes of each. The numbers
 * are Altium's published list of kinds. What each is to Altium 21.7.2 (2027-01-01), which wrote the fields of Fields():
 *
 * | kind                  | in its parts list | in its netlist |
 * |-----------------------|-------------------|----------------|
 * | 0 Standard            | yes               | yes            |
 * | 1 Mechanical          | yes               | yes            |
 * | 2 Graphical           | no                | no             |
 * | 3 Net Tie (In BOM)    | yes               | yes            |
 * | 4 Net Tie             | no                | yes            |
 * | 5 Standard (No BOM)   | no                | yes            |
 * | 6 Jumper              | yes               | yes            |
 */
namespace ALTIUM_COMPONENT_KIND
{
constexpr int STANDARD = 0;
constexpr int MECHANICAL = 1; ///< in the bill of materials, no electrical part of the design
constexpr int GRAPHICAL = 2;  ///< not in the bill of materials, compared with no board
constexpr int NET_TIE_IN_BOM = 3;
constexpr int NET_TIE = 4; ///< not in the bill of materials
constexpr int STANDARD_NO_BOM = 5;
constexpr int JUMPER = 6;

/// The parameter which says that a mechanical or graphical part of ours is one kept off the board: Altium's own parts
/// of those kinds may have footprints on its board
constexpr const char* OFF_BOARD_PARAMETER = "KiCad_ExcludedFromBoard";


/// The kind a component record says. Altium added kinds in later fields and leaves the earlier ones at a kind an older
/// Altium knows, so the latest field present counts. The keys are in upper case
inline int Read( const std::map<wxString, wxString>& aProperties )
{
    for( const wxChar* key : { wxS( "COMPONENTKINDVERSION3" ), wxS( "COMPONENTKINDVERSION2" ) } )
    {
        if( aProperties.count( key ) )
            return ALTIUM_PROPS_UTILS::ReadInt( aProperties, key, STANDARD );
    }

    return ALTIUM_PROPS_UTILS::ReadInt( aProperties, wxS( "COMPONENTKIND" ), STANDARD );
}


inline bool IsLeftOutOfBom( int aKind )
{
    return aKind == GRAPHICAL || aKind == NET_TIE || aKind == STANDARD_NO_BOM;
}


/// A graphical part is in none of Altium's nets, and yet may have a footprint on its board, as a logo does, which an
/// update of the board must not take for one with no part. One that names no footprint has none there
inline bool IsLeftOffBoard( int aKind, bool aNamesFootprint )
{
    return aKind == GRAPHICAL && !aNamesFootprint;
}


inline bool IsNetTie( int aKind )
{
    return aKind == NET_TIE_IN_BOM || aKind == NET_TIE;
}


/// The kind of a part of ours
inline int Of( bool aIsNetTie, bool aIsExcludedFromBoard, bool aIsExcludedFromBom )
{
    if( aIsExcludedFromBoard )
        return aIsExcludedFromBom ? GRAPHICAL : MECHANICAL;

    if( aIsNetTie )
        return aIsExcludedFromBom ? NET_TIE : NET_TIE_IN_BOM;

    return aIsExcludedFromBom ? STANDARD_NO_BOM : STANDARD;
}


/// The field a record says a kind in, as Altium writes it: none for a standard part, and the kinds it added later in
/// the field of the version which added them alone
inline std::vector<std::pair<const char*, int>> Fields( int aKind )
{
    if( aKind == STANDARD )
        return {};

    if( aKind == STANDARD_NO_BOM )
        return { { "ComponentKindVersion2", aKind } };

    if( aKind == JUMPER )
        return { { "ComponentKindVersion3", aKind } };

    return { { "ComponentKind", aKind } };
}
} // namespace ALTIUM_COMPONENT_KIND

#endif // ALTIUM_COMPONENT_KIND_H_
