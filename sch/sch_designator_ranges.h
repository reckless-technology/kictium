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

#include <limits>
#include <map>
#include <memory>
#include <vector>

#include <kiid.h>
#include <wx/string.h>

class REFDES_TRACKER;
class SCH_REFERENCE;


/// Something about designator ranges which the user should know (#1363)
struct SCH_RANGE_PROBLEM
{
    enum class KIND
    {
        SAME_START,    ///< sheets which are not one module start at one number
        DOES_NOT_FIT,  ///< parts of a sheet with a start do not fit its range, and stay unannotated
        SHARED_PAGE,   ///< numbering by sheet number: two sheets have one page number
        OVER_PAGE,     ///< numbering by sheet number: a sheet has run past its page's numbers
        OUTSIDE_RANGE, ///< a designator which existed is outside its sheet's range, or inside another's
    };

    KIND                   m_kind = KIND::SAME_START;
    std::vector<KIID_PATH> m_sheets;
    wxString               m_prefix;
    int                    m_count = 0;                              ///< parts which do not fit
    int                    m_first = 0;                              ///< the range
    int                    m_last = std::numeric_limits<int>::max(); ///< max() where the range has no end
    std::vector<KIID_PATH> m_holders;                                ///< other sheets holding numbers of it
    int                    m_retired = 0;                            ///< numbers of it used before (reuse off)
    std::vector<wxString>  m_designators;                            ///< for OUTSIDE_RANGE

    /// A change list with such a problem is not to be accepted
    bool IsBlocking() const { return m_kind == KIND::SAME_START || m_kind == KIND::DOES_NOT_FIT; }
};


/**
 * The ranges of designators which per-sheet start indexes make (#1363).
 *
 * A range runs from a sheet's start to the next higher start, for every prefix. The highest has no end for its own
 * sheets; others keep out of the larger of what its own sheets need and the gap before it (100 where it is the only
 * start). Numbering by sheet number, the next page start above it of a sheet without a start ends it instead of that
 * gap. Sheets with one start are one range where one of them is above all the others (a module). A sheet without a
 * start takes no number of any range.
 */
class SCH_DESIGNATOR_RANGES
{
public:
    /**
     * @param aStarts the per-sheet start indexes, by sheet instance path.
     * @param aReferences every symbol instance of the design, split: those to be numbered are "new".
     * @param aTracker the designators used before, which count where they may not be used again.
     * @param aPageStep the numbers of a page where numbering goes by sheet number; 0 where it is continuous.
     */
    SCH_DESIGNATOR_RANGES( const std::map<KIID_PATH, int>& aStarts, const std::vector<SCH_REFERENCE>& aReferences,
                           const REFDES_TRACKER* aTracker, int aPageStep = 0 );

    /// Whether a sheet may give the number, whatever its prefix
    bool Allows( const KIID_PATH& aSheet, int aNumber ) const;

    /// The highest number the sheet may give; max() where nothing ends it
    int LastNumber( const KIID_PATH& aSheet ) const;

    /// A part of a sheet for which no number of its range was free
    void AddMisfit( const KIID_PATH& aSheet, const wxString& aPrefix );

    std::vector<SCH_RANGE_PROBLEM> Problems() const;

    /**
     * The most packages of one prefix on the given sheets: every single-unit symbol, and of each multi-unit symbol the
     * most of one unit.
     */
    static int LargestCount( const std::vector<KIID_PATH>& aSheets, const std::vector<SCH_REFERENCE>& aReferences );

private:
    struct RANGE
    {
        int                    m_first = 0;
        int                    m_last = 0;     ///< for its own sheets
        int                    m_keptUpTo = 0; ///< others keep out up to here
        std::vector<KIID_PATH> m_sheets;
    };

    const RANGE* rangeOf( const KIID_PATH& aSheet ) const;

    std::vector<RANGE>             m_ranges; ///< by first number
    std::vector<SCH_RANGE_PROBLEM> m_problems;

    /// The designators as they were before numbering, which adds its own to the tracker; only where none is used again
    std::shared_ptr<const REFDES_TRACKER> m_usedBefore;

    /// The numbers which were there before, by prefix, and the sheet of each
    std::map<wxString, std::map<int, KIID_PATH>> m_held;
};
