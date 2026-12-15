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

#include <functional>
#include <utility>
#include <vector>

#include <wx/datetime.h>
#include <wx/string.h>

#include <kicommon.h>


/**
 * The kinds of change an Engineering Change Order lists, in the order their groups are shown.
 */
enum class ECO_KIND
{
    ADD_COMPONENT,
    REMOVE_COMPONENT,
    CHANGE_DESIGNATOR,
    CHANGE_VALUE,
    CHANGE_FOOTPRINT,
    CHANGE_ATTRIBUTE,
    CHANGE_FIELDS,
    CHANGE_PHYSICAL_FOOTPRINT, ///< a footprint updated from its library (Update From PCB Libraries)
    ADD_NET,
    REMOVE_NET,
    CHANGE_NET_NAME,
    ADD_PIN_TO_NET,
    CHANGE_PIN_NET,
    REMOVE_PIN_FROM_NET,
    UNMATCHED, ///< something that no automatic change can resolve: shown, never enabled
    COUNT_
};


enum class ECO_ACTION
{
    ADD,
    REMOVE,
    MODIFY
};


enum class ECO_STATUS
{
    NOT_RUN,
    OK,
    FAILED
};


/**
 * One row of a change order.
 */
struct KICOMMON_API ECO_CHANGE
{
    ECO_KIND   m_kind = ECO_KIND::UNMATCHED;
    ECO_ACTION m_action = ECO_ACTION::MODIFY;
    wxString   m_affectedObject; ///< "C1 -> C29", "R5", "U1-3 (GND)"
    bool       m_isIn = true;    ///< the In/To column: true is "In", false is "To"
    wxString   m_affectedDocument;

    /// The log line's parameters, in order: Altium's "OldDesignator=C1 NewDesignator=C29".
    std::vector<std::pair<wxString, wxString>> m_logParameters;

    bool       m_isEnabled = true;
    ECO_STATUS m_check = ECO_STATUS::NOT_RUN;
    ECO_STATUS m_done = ECO_STATUS::NOT_RUN;
    wxString   m_message;

    /// Identifies the change across a rebuilt list: the kind, the object and the document.
    wxString GetKey() const;

    /// The component designator the change is about, for cross probing; empty when it has none.
    wxString GetReference() const;
};


/**
 * A change order: the changes an update between the schematic and the board would make, one row each, which the
 * user can enable and disable, validate and execute.
 *
 * Whoever builds the list (a netlist updater on a dry run) calls Propose() for each change it would make. Running the
 * same updater for real, the list is in apply mode, and Propose() says whether the row for that change is enabled,
 * so the updater makes exactly the enabled changes.
 */
class KICOMMON_API ECO_CHANGE_ORDER
{
public:
    enum class MODE
    {
        COLLECT, ///< Propose() adds a row and says yes
        APPLY    ///< Propose() looks the row up and answers with its enabled state
    };

    /// The heading of a kind's group without its count: "Change Component Designators".
    static wxString GetKindTitle( ECO_KIND aKind );

    /// Altium's verb of the log line of a kind: "Change Component Designator".
    static wxString GetLogVerb( ECO_KIND aKind );

    /// The log line of one change: "Change Component Designator: OldDesignator=C1 NewDesignator=C29".
    static wxString FormatLogLine( const ECO_CHANGE& aChange );

    /// "<project> SCH ECO 2026-11-29 14-02-33.LOG" (or "PCB ECO"): the file a run of the order is logged to.
    static wxString GetLogFileName( const wxString& aProjectName, bool aIsSchematic, const wxDateTime& aTime );

    /// Append aLines to the log file aPath (created if it is not there). Returns false when it cannot be written.
    static bool AppendToLog( const wxString& aPath, const std::vector<wxString>& aLines );

    ECO_CHANGE_ORDER() = default;

    MODE GetMode() const { return m_mode; }

    /**
     * Describe a change the updater would make (COLLECT) or is about to make (APPLY).
     *
     * @return whether the updater should make it.
     */
    bool Propose( const ECO_CHANGE& aChange );

    /// A mismatch nothing can resolve automatically: the unmatched components and nets of Altium's match dialogs.
    void AddUnmatched( const wxString& aObject, const wxString& aDocument, const wxString& aMessage );

    const std::vector<ECO_CHANGE>& GetChanges() const { return m_changes; }
    std::vector<ECO_CHANGE>&       GetChanges() { return m_changes; }

    /// Number of changes of one kind.
    int GetCount( ECO_KIND aKind ) const;

    /// The kinds that have changes, in group order.
    std::vector<ECO_KIND> GetKinds() const;

    /// The heading of a group: "Change Component Designators (259)".
    wxString GetGroupTitle( ECO_KIND aKind ) const;

    /// Indexes into GetChanges() of the changes of one kind, in the order they were added.
    std::vector<size_t> GetIndexes( ECO_KIND aKind ) const;

    /// The rows that can be resolved automatically (everything but UNMATCHED).
    int GetResolvableCount() const;

    void SetAllEnabled( bool aIsEnabled );
    void SetKindEnabled( ECO_KIND aKind, bool aIsEnabled );
    void SetEnabled( const std::vector<size_t>& aIndexes, bool aIsEnabled );
    void InvertEnabled( const std::vector<size_t>& aIndexes );

    int GetEnabledCount() const;

    /**
     * Fill the Check column: a change is valid when a fresh build of the list, aFresh, still has it.
     *
     * A row that is not in aFresh is marked failed ("No longer applies"). Unmatched rows always fail with their
     * message.
     */
    void ApplyValidation( const ECO_CHANGE_ORDER& aFresh );

    /**
     * Apply the enabled rows: put the list in apply mode and call aApply, which must run the updater so that it
     * calls Propose() for every change it makes. The Done column is filled in: OK for a row the updater applied,
     * failed for an enabled one it did not reach.
     */
    void Execute( const std::function<void()>& aApply );

    bool HasExecuted() const { return m_hasExecuted; }
    int  GetErrorCount() const;

    /// The log lines of what Execute() applied, one per change.
    std::vector<wxString> GetLogLines() const;

    /// A plain text report: one line per change with its states, grouped like the dialog.
    wxString FormatReport( const wxString& aTitle, bool aOnlyErrors = false ) const;

private:
    MODE                    m_mode = MODE::COLLECT;
    bool                    m_hasExecuted = false;
    std::vector<ECO_CHANGE> m_changes;
    std::vector<bool>       m_isConsumed;
};
