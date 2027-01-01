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

#ifndef ALTIUM_PCBDOC_WRITER_H_
#define ALTIUM_PCBDOC_WRITER_H_

#include <ctime>
#include <optional>
#include <io/altium/altium_design_links.h>
#include <cstdint>
#include <map>
#include <vector>

#include <wx/string.h>

class BOARD;


/**
 * Writes a board as an Altium PCB document (.PcbDoc, "PCB 6.0 Binary File"): the core of one, in the terms
 * PCB_IO_ALTIUM_DESIGNER reads back.
 *
 * What is written: the board record with its layer stack (copper layer count, names, copper thickness and the
 * dielectric between each pair of layers) and its outline, the nets, the components (designator, footprint name,
 * position, rotation, side, locked) with the pads, graphics and text they own, and the free tracks, arcs, vias,
 * graphics and text; the copper pours (a polygon on each layer of a zone, with its net, order and hatching, and the
 * poured copper as regions on it) and keep-outs; the net classes and the component classes; the design rules the
 * reader turns back into the board's minimums, net classes, masks and zone connection (clearance, width, routing vias,
 * hole size, hole to hole, board outline clearance, solder and paste mask expansion, polygon connect, plane
 * clearance); the 3D models with their placement, a linked one's STEP file embedded; and aligned, radial and center
 * dimensions.
 * Unions, orthogonal and leader dimensions, microvias (written as blind vias), text boxes, tables, groups, teardrop
 * zones and the other settings of a zone are not written; they are counted as losses.
 *
 * The streams carry what Altium Designer 21 reads without a load error, as the files Altium itself writes show them:
 * the one empty record of UnionNames, the 3D bodies with an outline after their properties, the board's own region
 * (BoardRegions), every vertex of the outline with an arc ending on the vertex after it and the closing vertex, the
 * layer stack in its V9 and V8 forms with the layer sets, and the numbers that open the rule records. Streams Altium
 * writes and this does not: the shape based copy of the 3D bodies, the connection primitives of the pours, the DRC,
 * pin swap and placer option streams, the version table and the embedded fonts.
 *
 * Primitives are written with the record writers of ALTIUM_PCBLIB_WRITER.
 */
class ALTIUM_PCBDOC_WRITER
{
public:
    ALTIUM_PCBDOC_WRITER() = default;

    /// The date the file says it was written, in place of the moment of writing it
    void SetDate( time_t aDate ) { m_date = aDate; }

    /// The parts of the board's schematic, by which each component is tied to its part there
    void SetLinks( const ALTIUM_BOARD_LINKS& aLinks ) { m_links = aLinks; }

    /**
     * The document as the bytes of its compound file.
     *
     * @throw IO_ERROR for a board that cannot be written.
     */
    std::vector<uint8_t> Serialize( BOARD& aBoard ) const;

    /// @throw IO_ERROR if the file cannot be written
    void Write( const wxString& aFilePath, BOARD& aBoard ) const;

    /// What the most recent Serialize() left out or changed, by reason, with the number of items.
    const std::map<wxString, int>& GetLosses() const { return m_losses; }

private:
    ALTIUM_BOARD_LINKS              m_links;
    std::optional<time_t>           m_date;
    mutable std::map<wxString, int> m_losses;
};

#endif // ALTIUM_PCBDOC_WRITER_H_
