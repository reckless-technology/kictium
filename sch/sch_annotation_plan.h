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
#include <map>
#include <set>
#include <utility>
#include <vector>

#include <kiid.h>
#include <wx/string.h>

#include <eco/eco_change_order.h>
#include <sch_reference_list.h>

class SCH_SCREEN;
class SCH_SYMBOL;
class SCHEMATIC;


/**
 * How the schematic is annotated, as the Annotate dialog sets it (Altium's Tools > Annotation > Annotate Schematics).
 */
struct SCH_ANNOTATE_OPTIONS
{
    ANNOTATE_ORDER_T m_order = SORT_BY_Y_POSITION; ///< the processing order
    ANNOTATE_ALGO_T  m_numbering = INCREMENTAL_BY_REF;
    int              m_startIndex = 1; ///< the first number given, as Altium's Start Index

    /// Which existing packages a new unit of a multi-unit symbol may complete (Altium's Complete Existing Packages)
    PACKAGE_COMPLETION m_packageCompletion = PACKAGE_COMPLETION::WHOLE_PROJECT;

    /// The first number on a sheet, by its instance path, as Altium's per-sheet Start Index. It wins over the
    /// numbering method; a sheet not listed takes the method's start (#230).
    std::map<KIID_PATH, int> m_sheetStartIndexes;

    /// Sheets (by their instance paths) left alone: their symbols keep their designators and no other takes them.
    std::set<KIID_PATH> m_ignoredSheets;

    /// A locked symbol keeps its designator, and no other symbol takes it.
    bool m_isProtectingLocked = true;

    /// Order the symbols by where their designators are, not where the symbols are (Altium's "by designator location"
    /// against "by part location"). Part location is the default, as annotation was before; the capture of Altium's
    /// dialog names both but does not give its default (#230).
    bool m_isByDesignatorLocation = false;
};


/// The per-sheet start indexes as the project keeps them: "<instance path> <index>", one a sheet.
std::vector<wxString> SheetStartIndexesForProject( const std::map<KIID_PATH, int>& aStarts );

/// The per-sheet start indexes the project keeps, for the sheets still in the hierarchy.
std::map<KIID_PATH, int> SheetStartIndexesFromProject( const std::vector<wxString>&  aStored,
                                                       const std::vector<KIID_PATH>& aHierarchy );


/**
 * One line of the proposed change list: a symbol instance and the designator it would get.
 */
struct SCH_ANNOTATION_CHANGE
{
    KIID_PATH m_sheetPath; ///< the instance path of the sheet the symbol is on
    KIID      m_symbolId;
    wxString  m_sheetName;         ///< the sheet's file, for the change order and the list
    wxString  m_currentDesignator; ///< with the unit of a multi-unit symbol: "U1A"
    wxString  m_proposedDesignator;

    wxString m_proposedBaseReference; ///< what SetRef() takes: no unit, no sheet suffix
    int      m_proposedUnit = 0;      ///< 0 keeps the symbol's unit
    bool     m_isReset = false;       ///< the change clears the designator (R1 -> R?)
};


/**
 * The sheets left out of annotation as the project file keeps them: one instance path each, so the Annotate dialog
 * and the quiet annotations find the same sheets left out next time (#230).
 */
std::vector<wxString> IgnoredSheetsForProject( const std::set<KIID_PATH>& aIgnored );

/**
 * The sheets left out that the project file names, of those still in the schematic: a sheet since deleted is dropped.
 *
 * @param aStored the project file's list.
 * @param aHierarchy the instance paths of the schematic's sheets.
 */
std::set<KIID_PATH> IgnoredSheetsFromProject( const std::vector<wxString>&  aStored,
                                              const std::vector<KIID_PATH>& aHierarchy );


/// The changes Annotate would make to a schematic, without making them. Annotation keeps the designators it finds
/// and numbers the symbols that have none; Reset All and Reset Duplicates are the other two ways to propose. What is
/// wrong with the designator ranges goes to aProblems; where sheets clash over a start nothing is proposed (#1363).
std::vector<SCH_ANNOTATION_CHANGE> PlanAnnotation( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions,
                                                   std::vector<SCH_RANGE_PROBLEM>* aProblems = nullptr );

/// The per-sheet start indexes of the schematic's project, for the sheets it has.
std::map<KIID_PATH, int> ProjectSheetStartIndexes( const SCHEMATIC& aSchematic );

/// What the user is told about a problem with the designator ranges, with the sheets by name.
wxString RangeProblemText( const SCHEMATIC& aSchematic, const SCH_RANGE_PROBLEM& aProblem );


/// The problems as a few lines: those which block first, then "and N more".
wxString RangeProblemsText( const SCHEMATIC& aSchematic, std::vector<SCH_RANGE_PROBLEM> aProblems );


/// The per-sheet starts which give each copy of a repeated sheet a range of its own.
struct SCH_MODULE_STARTS
{
    std::map<KIID_PATH, int> m_starts;              ///< every sheet's start: those given, and the copies'
    bool                     m_isReplacing = false; ///< starts which copies had could not stay
    wxString                 m_refusal;             ///< why there is no proposal; empty where there is one
};


/**
 * Give each copy of a repeated sheet, with the sheets below it, one start of its own: 100, 1000 or 10000 apart, as the
 * largest count of one prefix needs. Starts which copies have stay where they are apart and large enough.
 */
SCH_MODULE_STARTS ProposeModuleStarts( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions );

/**
 * A new copy of a sheet whose copies have starts gets the next free one, kept in the project.
 *
 * @param aNewSheets the instance paths just made, which have no numbers of their own yet.
 * @return whether a start was given.
 */
bool GiveNewCopiesStarts( SCHEMATIC& aSchematic, const std::vector<SCH_SHEET_PATH>& aNewSheets );

/// Every designator cleared (R1 -> R?), except the locked and those on ignored sheets.
std::vector<SCH_ANNOTATION_CHANGE> PlanResetAll( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions );

/// Every designator that another symbol has too cleared. The first symbol keeps it (a locked one first of all).
std::vector<SCH_ANNOTATION_CHANGE> PlanResetDuplicates( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions );

/// Parse a record file (one `OLD NEW` line per change, as Positional Re-Annotate writes): the pairs, in order.
std::vector<std::pair<wxString, wxString>> ParseAnnotationRecord( const wxString& aText );

/// The changes that give each symbol the designator a record file says it has been renamed to. Records whose old
/// designator is on no symbol, or that name a designator twice, are put in aSkipped (with the reason).
std::vector<SCH_ANNOTATION_CHANGE>
PlanBackAnnotationFromRecord( SCHEMATIC& aSchematic, const std::vector<std::pair<wxString, wxString>>& aRecord,
                              std::vector<wxString>* aSkipped );

/// The change order that makes the changes: a "Change Component Designator" row each.
ECO_CHANGE_ORDER BuildAnnotationChangeOrder( const std::vector<SCH_ANNOTATION_CHANGE>& aChanges );

/**
 * Make the changes that are enabled in the order (aOrder in apply mode, see ECO_CHANGE_ORDER::Execute()).
 *
 * @param aBeforeModify is called for each symbol and its screen before it is changed (for the undo record).
 * @return the number of symbols changed.
 */
int ApplyAnnotationChanges( SCHEMATIC& aSchematic, const std::vector<SCH_ANNOTATION_CHANGE>& aChanges,
                            ECO_CHANGE_ORDER*                                      aOrder,
                            const std::function<void( SCH_SYMBOL*, SCH_SCREEN* )>& aBeforeModify );
