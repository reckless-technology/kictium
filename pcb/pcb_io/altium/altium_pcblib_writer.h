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

#ifndef ALTIUM_PCBLIB_WRITER_H_
#define ALTIUM_PCBLIB_WRITER_H_

#include <ctime>
#include <optional>
#include <cstdint>
#include <map>
#include <vector>

#include <wx/string.h>

class BOARD;
class FOOTPRINT;


/**
 * Writes footprints as an Altium PCB library (.PcbLib, "PCB 6.0 Binary Library File").
 *
 * What is written is what PCB_IO_ALTIUM_DESIGNER reads back: pads (round, rectangular, oval, rounded
 * rectangle, octagon and, as a numbered pad plus a region, any other outline, with plated and
 * unplated round, square and slotted holes, sizes per layer, and mask and paste expansions), tracks,
 * arcs, fills, regions, text, the reference and value as the designator and comment, the description,
 * and the layer table that tells the reader which mechanical layer is a courtyard or an assembly layer.
 * Anything else a footprint holds is left out and counted; the library's round-trip test lists what.
 */
class ALTIUM_PCBLIB_WRITER
{
public:
    ALTIUM_PCBLIB_WRITER() = default;

    /// The date the file says it was written, in place of the moment of writing it
    void SetDate( time_t aDate ) { m_date = aDate; }

    /**
     * Whether \a aFootprint is a free pad: the footprint the reader makes to hold a pad that belongs to no component,
     * which Altium keeps as a primitive of the board and not as a component, so it is not a footprint of the library.
     */
    static bool IsFreePad( const FOOTPRINT& aFootprint );

    /**
     * The eight-letter Unique ID the Rules6 export gives a rule, the same every time for the same rule. The rules editor
     * shows it, so the ID a person reads is the one an exported file carries.
     *
     * @param aName is the rule's name.
     * @param aFirstScope and @param aSecondScope are the scopes as Altium spells them (`All`, `InNetClass('HV')`).
     */
    static wxString RuleUniqueId( const wxString& aName, const wxString& aFirstScope, const wxString& aSecondScope );

    /// The footprints a board uses, once each by name, in the order the board has them, and not its free pads
    static std::vector<const FOOTPRINT*> FootprintsOfBoard( const BOARD& aBoard );

    /**
     * The library as the bytes of its compound file.
     *
     * @throw IO_ERROR for a footprint that cannot be written.
     */
    std::vector<uint8_t> Serialize( const std::vector<const FOOTPRINT*>& aFootprints ) const;

    /// @throw IO_ERROR if the file cannot be written
    void Write( const wxString& aFilePath, const std::vector<const FOOTPRINT*>& aFootprints ) const;

    /**
     * What the most recent Serialize() left out or changed, by reason, with the number of items.
     */
    const std::map<wxString, int>& GetLosses() const { return m_losses; }

private:
    std::optional<time_t>           m_date;
    mutable std::map<wxString, int> m_losses;
};

#endif // ALTIUM_PCBLIB_WRITER_H_
