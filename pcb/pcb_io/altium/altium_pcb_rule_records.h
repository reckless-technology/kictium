/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a PCB library, the primitive record
 * layouts and the fixed tails of the pad and text records, re-implemented here from reading its
 * PcbLib writer.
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

#ifndef ALTIUM_PCB_RULE_RECORDS_H
#define ALTIUM_PCB_RULE_RECORDS_H

#include "altium_pcb_writing.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <wx/string.h>

/// The parts of the Altium PCB writers (altium_pcblib_writer.cpp, altium_pcbdoc_writer.cpp) that more
/// than one of their files uses (#867); internal to them.
namespace ALTIUM_PCB_WRITING
{

/// The rules of a board as the records of Rules6, which number their priorities a kind at a time
class RULE_RECORDS
{
public:
    /// \a aExtra holds the properties of the kind, each led by a bar
    void Add( const std::string& aKind, const std::string& aScope, const std::string& aExtra,
              const std::string& aNetScope = "AnyNet", bool aIsEnabled = true, const std::string& aScope2 = "All" )
    {
        const int         priority = ++m_priorities[aKind];
        const std::string name = aKind + ( priority > 1 ? "_" + std::to_string( priority - 1 ) : "" );

        std::string properties = "|SELECTION=FALSE|LAYER=TOP|LOCKED=FALSE|POLYGONOUTLINE=FALSE|USERROUTED=TRUE"
                                 "|KEEPOUT=FALSE|UNIONINDEX=0|RULEKIND="
                                 + aKind + "|NETSCOPE=" + aNetScope + "|LAYERKIND=SameLayer"
                                 + longTextProperty( "SCOPE1EXPRESSION", wxString::FromUTF8( aScope ) )
                                 + longTextProperty( "SCOPE2EXPRESSION", wxString::FromUTF8( aScope2 ) )
                                 + "|NAME=" + name + "|ENABLED=" + ( aIsEnabled ? "TRUE" : "FALSE" )
                                 + "|PRIORITY=" + std::to_string( priority ) + "|COMMENT=|UNIQUEID="
                                 + uniqueIdText( name + aScope + aScope2 ) + "|DEFINEDBYLOGICALDOCUMENT=FALSE" + aExtra;

        m_bytes.U16( kindNumber( aKind ) ).Raw( propertyBlock( properties ) );
        m_count++;
    }

    const std::vector<uint8_t>& Data() const { return m_bytes.Data(); }
    uint32_t                    Count() const { return m_count; }

    /**
     * The number each record starts with, which names its kind: Altium writes it before the property text and
     * the kinds this writer emits have the numbers its own files give them. BoardOutlineClearance (63) and
     * MinimumSolderMaskSliver (53) were checked against boards Altium Designer wrote with those rules.
     */
    static uint16_t kindNumber( const std::string& aKind )
    {
        static const std::map<std::string, uint16_t> numbers = { { "Clearance", 0 },
                                                                 { "Width", 2 },
                                                                 { "ShortCircuit", 15 },
                                                                 { "MinimumAnnularRing", 19 },
                                                                 { "PlaneConnect", 6 },
                                                                 { "RoutingVias", 11 },
                                                                 { "PlaneClearance", 12 },
                                                                 { "SolderMaskExpansion", 13 },
                                                                 { "PasteMaskExpansion", 14 },
                                                                 { "PolygonConnect", 20 },
                                                                 { "ComponentClearance", 24 },
                                                                 { "HoleSize", 42 },
                                                                 { "HoleToHoleClearance", 52 },
                                                                 { "MinimumSolderMaskSliver", 53 },
                                                                 { "SilkToSolderMaskClearance", 54 },
                                                                 { "SilkToSilkClearance", 55 },
                                                                 { "UnpouredPolygon", 62 },
                                                                 { "BoardOutlineClearance", 63 } };

        auto found = numbers.find( aKind );
        return found == numbers.end() ? 0 : found->second;
    }

private:
    BYTES                      m_bytes;
    uint32_t                   m_count = 0;
    std::map<std::string, int> m_priorities;
};


/// The properties of a board outline clearance of \a aGap, with the matrix of the objects the outline is measured to,
/// as Altium writes it
std::string outlineClearanceProperties( int aGap );


/// The objects an annular ring rule of the board's own is for: all but the unplated holes, which DRC asks no ring of
inline constexpr const char* PLATED_SCOPE = "Not (IsPad And (PadIsPlated = 'False'))";


/// The gap of a courtyard rule that lets parts touch and not overlap: Altium takes a gap of 0 for no check at all, and
/// with this one reports courtyards which overlap or touch exactly, the latter of which DRC lets pass
inline constexpr const char* TOUCHING_COURTYARD_GAP = "0.001mil";


/// The smallest width of a width rule: Altium shows one of 0 as 99999 mil
std::string minimumWidthText( int aWidth );


/// What the file says of a net class or a component class: a name and its members
struct CLASS_RECORD
{
    wxString              name;
    int                   kind = 0; ///< 0 for a net class, 1 for a component class
    bool                  isSuper = false;
    std::vector<wxString> members;
};


std::vector<uint8_t> classRecord( const CLASS_RECORD& aClass );

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_RULE_RECORDS_H
