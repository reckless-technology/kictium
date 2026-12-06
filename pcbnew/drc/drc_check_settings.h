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

#ifndef DRC_CHECK_SETTINGS_H
#define DRC_CHECK_SETTINGS_H

#include <optional>
#include <string>
#include <vector>

#include <wx/string.h>

#include <widgets/report_severity.h>

#include <drc/rule_editor/drc_rule_kinds.h>

class BOARD_DESIGN_SETTINGS;
class PCBNEW_SETTINGS;


/// The pages of the Design Rule Checker's Rules To Check, in the order they are listed (design section 5.1)
enum class DRC_CHECK_PAGE
{
    ELECTRICAL,
    ROUTING,
    MASK,
    PLANE,
    MANUFACTURING,
    HIGH_SPEED,
    PLACEMENT,
    SCHEMATIC_PARITY,
    MISCELLANEOUS
};


/**
 * One row of the checker's Rules To Check: a kind of rule (or a group of violation codes no kind reports), with what
 * the Online, Batch and Severity columns show for it.
 */
struct DRC_CHECK_ROW_STATE
{
    wxString         m_name;
    DRC_CHECK_PAGE   m_page = DRC_CHECK_PAGE::MISCELLANEOUS;
    std::vector<int> m_violationCodes;

    /// The key of the kind's on-line flag in the board settings; empty for a row with no kind
    std::string m_key;

    /// True when the kind's provider can run on an item scope, so that its Online box can be ticked
    bool m_canRunOnline = false;

    bool m_isOnline = false;

    /// Batch: at least one of the row's codes has a severity that is not Ignore
    bool m_isBatch = true;

    /// Error or Warning: what a Batch row reports with. An unticked row keeps it, ready for the box to be ticked again.
    SEVERITY m_severity = RPT_SEVERITY_ERROR;
};


/**
 * The Report Options of the checker (design section 5.1) and the three options of KiCad's own that stay with them.
 * They belong to the person, not to the board, and live in the editor's settings.
 */
struct DRC_BATCH_OPTIONS
{
    bool m_refillZones = true;           ///< Refill all pours before checking
    bool m_testParity = true;            ///< Test for parity between the board and the schematic
    bool m_reportAllTrackErrors = false; ///< Report all errors for each track
    bool m_createViolations = true;      ///< Off: report only, leave no markers on the board
    bool m_createReportFile = false;     ///< Write the text report beside the project after the run
    int  m_violationLimit = 500;         ///< Stop reporting one kind of violation after this many

    /// The options the editor's settings hold, or the defaults for none
    static DRC_BATCH_OPTIONS FromSettings( const PCBNEW_SETTINGS* aSettings );

    void ToSettings( PCBNEW_SETTINGS* aSettings ) const;
};


/**
 * What the Design Rule Checker dialog edits: which kinds the batch run checks, which run on-line and with what
 * severity, held in the board's design settings (the severities of every violation code and the `rule_online` map).
 *
 * The dialog works on a list of rows and writes it back with Apply(), so the rules of the list are testable without a
 * window.
 */
class DRC_CHECK_SETTINGS
{
public:
    /// The pages, in the order the dialog lists them
    static const std::vector<DRC_CHECK_PAGE>& Pages();

    static wxString PageName( DRC_CHECK_PAGE aPage );

    /// The page a rule kind's category belongs to
    static DRC_CHECK_PAGE PageForCategory( DRC_RULE_CATEGORY aCategory );

    /**
     * True when the checks of a kind can run on-line: the kinds whose violations come from a test provider that takes
     * an item scope (copper clearance, track width, via diameter, annular ring and hole size).
     */
    static bool CanRunOnline( DRC_RULE_KIND_ID aKind );

    /// True when the kind runs on-line: it can, and the person has not turned it off (a kind never set is on)
    static bool IsOnline( const BOARD_DESIGN_SETTINGS& aSettings, DRC_RULE_KIND_ID aKind );

    /// Every row of every page, in page order, read from \a aSettings
    static std::vector<DRC_CHECK_ROW_STATE> BuildRows( const BOARD_DESIGN_SETTINGS& aSettings );

    /// Write \a aRows to \a aSettings: a Batch row gets its severity, an unticked row Ignore, and an Online flag is set
    static void Apply( const std::vector<DRC_CHECK_ROW_STATE>& aRows, BOARD_DESIGN_SETTINGS& aSettings );

    /// The kinds the batch run checks: those with a violation code whose severity is not Ignore
    static std::vector<DRC_RULE_KIND_ID> BatchKinds( const BOARD_DESIGN_SETTINGS& aSettings );

    /// The kinds the on-line run checks
    static std::vector<DRC_RULE_KIND_ID> OnlineKinds( const BOARD_DESIGN_SETTINGS& aSettings );

    /// The key a kind's on-line flag has in the board settings
    static std::string OnlineKey( DRC_RULE_KIND_ID aKind );
};

#endif // DRC_CHECK_SETTINGS_H
