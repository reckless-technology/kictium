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

#ifndef DRC_RULE_VIEW_H
#define DRC_RULE_VIEW_H

#include <optional>
#include <utility>
#include <vector>

#include <eda_units.h>
#include <wx/string.h>

#include <drc/drc_constraint_types.h>

#include "drc_rule_kinds.h"

class BOARD;
class BOARD_DESIGN_SETTINGS;
class DRC_RULE_DOCUMENT;
struct DRC_RE_LOADED_PANEL_ENTRY;


/// What an Altium scope choice a side of a rule's condition amounts to
enum class DRC_SCOPE_CHOICE
{
    ALL,
    NET,
    NET_CLASS,
    LAYER,
    NET_AND_LAYER,
    CUSTOM_QUERY
};


/**
 * One side of a rule's scope: the first object (KiCad's `A`) or the second (`B`).
 *
 * The recognized shapes are held as values, anything else as verbatim terms. The first object's layer is not part of
 * the condition (it is the rule's layer clause), the second object's is `B.existsOnLayer()`.
 */
struct DRC_RULE_SCOPE
{
    std::optional<wxString> m_netName;
    std::optional<wxString> m_netClass;
    std::optional<wxString> m_layer;
    std::vector<wxString>   m_customTerms; ///< Terms of the condition no shape recognizes, verbatim

    bool operator==( const DRC_RULE_SCOPE& aOther ) const = default;

    /// The scope choice that shows this side. Combinations the choices have no name for are a Custom Query.
    DRC_SCOPE_CHOICE Choice() const;

    /**
     * The text the tables show: `All`, `InNet('GND')`, `InNetClass('HV')`, `OnLayer('F.Cu')`, `InNet('GND') And
     * OnLayer('F.Cu')`, or the expression of a Custom Query.
     *
     * @param aIsSecond is true for the second object, whose layer is a term of the condition.
     */
    wxString Text( bool aIsSecond = false ) const;

    /// The terms of the condition this side stands for, canonically spelled, in the order Compose() joins them
    std::vector<wxString> ConditionTerms( bool aIsSecond ) const;

    bool IsAll() const { return Choice() == DRC_SCOPE_CHOICE::ALL; }
};


/**
 * A rule's condition seen as two scopes (design section 3.4), and back.
 */
struct DRC_RULE_SCOPES
{
    DRC_RULE_SCOPE m_first;
    DRC_RULE_SCOPE m_second;

    /// True when the condition cannot be split: it is shown whole in #m_fullQuery and the two scopes are empty
    bool     m_isFullQuery = false;
    wxString m_fullQuery;

    bool operator==( const DRC_RULE_SCOPES& aOther ) const = default;

    /**
     * Split a condition at its top-level `&&`. A top-level `||`, or a term that mentions both `A` and `B`, makes it a
     * Full Query.
     *
     * @param aCondition is the rule's condition text, possibly empty.
     * @param aFirstLayer is the layer clause of the rule (a layer name or "inner" or "outer"), or empty.
     */
    static DRC_RULE_SCOPES Split( const wxString& aCondition, const wxString& aFirstLayer = wxEmptyString );

    /**
     * The condition the scopes stand for, in the canonical spelling: net, net class, layer, then the verbatim terms,
     * first object before second, joined by ` && `. The first object's layer is left out; it is the layer clause.
     */
    static wxString Compose( const DRC_RULE_SCOPES& aScopes );

    /**
     * Join the scopes back into a condition. When the scopes are what Split() gives for aOriginal, the answer is
     * aOriginal itself, byte for byte; otherwise it is Compose().
     */
    static wxString Join( const DRC_RULE_SCOPES& aScopes, const wxString& aOriginal,
                          const wxString& aFirstLayer = wxEmptyString );
};


/// The kinds of object the clearance matrix names, in the order Altium lists them
enum class DRC_MATRIX_OBJECT
{
    TRACK,
    SMD_PAD,
    TH_PAD,
    VIA,
    COPPER,
    TEXT
};


/**
 * The clearance matrix of a Clearance rule (design sections 3.2 and 6, decision 17): the clearance for each pair of
 * object kinds. The matrix is symmetric, so a cell is a pair taken either way round.
 *
 * It is not stored. A cell that differs from the rule's own value is written as a rule of its own, placed straight
 * after the rule so that it wins: named `<rule> (matrix <n>)`, with the rule's scope and layer, and a condition that
 * adds the pairs of object kinds (`A.Type == 'Track' && B.Type == 'Via'`). Cells of equal value share one such rule,
 * their pairs joined by `||`; cells of different values are different rules; a cell equal to the rule's value has no
 * rule. Reading is the reverse, so a matrix reads back as the cells that were written.
 */
class DRC_CLEARANCE_MATRIX
{
public:
    static constexpr int OBJECT_COUNT = 6;

    /// One pair of object kinds, the first of which is never after the second in the list of kinds
    using PAIR = std::pair<DRC_MATRIX_OBJECT, DRC_MATRIX_OBJECT>;

    /// The cells that are equal, other than the rule's own value, and what they are set to
    struct GROUP
    {
        int               m_value = 0;
        std::vector<PAIR> m_pairs;
    };

    /// A matrix with every cell at aValue
    explicit DRC_CLEARANCE_MATRIX( int aValue = 0 );

    int  Get( DRC_MATRIX_OBJECT aFirst, DRC_MATRIX_OBJECT aSecond ) const;
    void Set( DRC_MATRIX_OBJECT aFirst, DRC_MATRIX_OBJECT aSecond, int aValue );

    /// Set every cell
    void Fill( int aValue );

    /// Every cell that is aOld becomes aNew: the cells that follow the rule's own value
    void Follow( int aOld, int aNew );

    bool operator==( const DRC_CLEARANCE_MATRIX& aOther ) const = default;

    /// The cells that differ from aBase, grouped by value, smallest value first, each group's pairs in matrix order
    std::vector<GROUP> Groups( int aBase ) const;

    /// "Track", "SMD Pad", "TH Pad", "Via", "Copper" or "Text"
    static wxString ObjectName( DRC_MATRIX_OBJECT aObject );

    /// The term of a condition that selects one kind of object, aVariable being "A" or "B"
    static wxString ObjectTerm( DRC_MATRIX_OBJECT aObject, const wxString& aVariable );

    /// The term for a pair: the first kind as `A`, the second as `B`. The engine reads a condition both ways round.
    static wxString PairTerm( const PAIR& aPair );

    /// `(pair || pair ...)`
    static wxString GroupCondition( const GROUP& aGroup );

    /**
     * The pairs a group condition names, or nothing when it is not one this class writes.
     *
     * @param aCondition is what GroupCondition() gives, with nothing else.
     */
    static std::optional<std::vector<PAIR>> ParseGroupCondition( const wxString& aCondition );

    /// True when aName is a cell rule's name, `<rule> (matrix <n>)`: such a rule is edited through its rule's matrix
    static bool IsCellRuleName( const wxString& aName );

    /// The clearance of a Clearance rule of the document in internal units, 0 when it is not one
    static int ValueOf( const DRC_RULE_DOCUMENT& aDocument, int aIndex );

    /**
     * Give the rule at aCopyIndex, a copy of the rule at aSourceIndex, the cell rules of the original.
     *
     * @return the index of the copy
     */
    static int CopyCellRules( DRC_RULE_DOCUMENT& aDocument, int aSourceIndex, int aCopyIndex );

    /**
     * The rules of the document that are the cells of the rule at aBaseIndex: its name, its scope and layer, and a
     * condition of pairs. Indices into the document's entries, in file order.
     */
    static std::vector<int> FindRules( const DRC_RULE_DOCUMENT& aDocument, int aBaseIndex );

    /**
     * The matrix of the rule at aBaseIndex as the document holds it: every cell the rule's value, except those the
     * cell rules set. Nothing when the document holds no cell rule for it (the rule is Simple).
     *
     * Whether there are cells is part of what is returned, not an out parameter: a flag set by this call and passed to
     * the same function as its result was read before it was set by compilers that evaluate arguments right to left
     * (#1132), and the rule then showed as Simple and lost its cells at the next Apply.
     *
     * @param aBaseValue is the rule's clearance in internal units.
     */
    static std::optional<DRC_CLEARANCE_MATRIX> Read( const DRC_RULE_DOCUMENT& aDocument, int aBaseIndex,
                                                     int aBaseValue );

    /**
     * Replace the cell rules of the rule at aBaseIndex with those of aMatrix, straight after the rule. Call it after
     * the rule itself is written, with the indices FindRules() gave before: the rule may have been renamed or
     * re-scoped since, which is why the old ones are named by index.
     *
     * @param aOldRules are the cell rules the document held, from FindRules() before the rule was written.
     * @param aMatrix is the matrix to write, or nothing to leave the rule with no cell rules (Simple).
     * @param aBaseValue is the rule's clearance in internal units.
     * @return the index of the rule now: removing a cell rule above it moves it up.
     */
    static int Write( DRC_RULE_DOCUMENT& aDocument, int aBaseIndex, const std::vector<int>& aOldRules,
                      const DRC_CLEARANCE_MATRIX* aMatrix, int aBaseValue );

private:
    int m_cells[OBJECT_COUNT][OBJECT_COUNT];
};


/// Where a row's values live
enum class DRC_RULE_ROW_SOURCE
{
    DOCUMENT_RULE, ///< An entry of the rules document (the `.kicad_dru`)
    NET_CLASS,     ///< A value of a net class
    BOARD_DEFAULT, ///< A board setting, or the default net class
    FIXED          ///< A row the engine always has, with nothing to edit
};


/// One value of a net class or default row, in internal units
struct DRC_RULE_ROW_VALUE
{
    wxString m_attribute;
    int      m_value = 0;
    size_t   m_carrierIndex = 0; ///< Which value of its source this is; SetValue() takes the index in the row
};


/**
 * A row of the editor's tables: a rule of the document, a net class value or a board default, presented alike.
 */
struct DRC_RULE_ROW
{
    DRC_RULE_KIND_ID    m_kind = DRC_RULE_KIND_ID::CUSTOM;
    DRC_RULE_ROW_SOURCE m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;

    wxString m_name;
    wxString m_comment;

    /// 1 is the rule that wins; the numbers run over the kind's rows in the order the engine reads them
    int m_priority = 0;

    DRC_RULE_SCOPES m_scopes;
    wxString        m_firstScopeText;
    wxString        m_secondScopeText; ///< Empty for a unary kind

    /// The constraint text of a rule, or the values of a net class or default row
    wxString m_attributeSummary;

    /// Index in DRC_RULE_DOCUMENT::Entries() for a document rule, else -1
    int m_documentIndex = -1;

    /// The net class a net class row writes to
    wxString m_netClassName;

    std::vector<DRC_RULE_ROW_VALUE> m_values;

    /// "Value of net class HV", or an empty string for a rule of the document
    wxString m_sourceNote;

    /// A net class, default or fixed row cannot be deleted, disabled, renamed or re-scoped
    bool CanBeRemoved() const { return m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE; }
};


/// A board minimum that a rule below it would make a lie (design decision 11), and what it is lowered to
struct DRC_FLOOR_CHANGE
{
    wxString m_name;    ///< "Minimum clearance" or "Minimum hole clearance"
    int      m_current; ///< The board's minimum, in internal units
    int      m_lowered; ///< The smallest value of an enabled rule of the kind, below m_current
};


/// What DRC_RULE_VIEW::SetPriority() did
struct DRC_PRIORITY_RESULT
{
    enum class STATUS
    {
        DONE,         ///< The rule has the priority it was given, or as near as the document allows
        OUT_OF_RANGE, ///< The priority is not one of the kind's rules': nothing moved
        NOT_FOUND     ///< No rule of the kind at that index of the document: nothing moved
    };

    STATUS m_status = STATUS::NOT_FOUND;
    int    m_ruleCount = 0;      ///< The kind's rules in the document, so the highest priority one can give
    int    m_documentIndex = -1; ///< Where the rule sits in the document now, for DONE
};


/**
 * The rows the editor shows, built from the rules document, the net classes and the board's defaults, with no GUI.
 *
 * Within a kind the rows are the document's rules (the last in the file has priority 1), then the net class rows, then
 * the default row, which is the order the engine reads them in. Editing a net class or default value writes the class
 * or the board settings; the document is never touched by it.
 */
class DRC_RULE_VIEW
{
public:
    DRC_RULE_VIEW( BOARD* aBoard, DRC_RULE_DOCUMENT* aDocument );

    /// Build the rows again, after the document, the net classes or the settings changed
    void Rebuild();

    /// The units the attribute summaries are written in. The default is millimeters.
    void SetUnits( EDA_UNITS aUnits );

    /**
     * The smallest `min` a rule's text gives to one constraint, or nothing when it sets none.
     *
     * @param aRuleText is the text of one rule, as the rules file holds it.
     */
    static std::optional<int> MinimumOf( const wxString& aRuleText, DRC_CONSTRAINT_T aConstraint );

    /**
     * The board minimums that an enabled rule of the document undercuts (clearance and hole clearance), each with the
     * value it would be lowered to. A minimum is never raised.
     */
    std::vector<DRC_FLOOR_CHANGE> FloorChanges( const BOARD_DESIGN_SETTINGS& aSettings ) const;

    /// Lower the board minimums that FloorChanges() lists. Returns what was changed.
    std::vector<DRC_FLOOR_CHANGE> ApplyFloors( BOARD_DESIGN_SETTINGS& aSettings ) const;

    const std::vector<DRC_RULE_ROW>& Rows() const { return m_rows; }

    /// Indices into Rows() of the rows of one kind, in priority order
    std::vector<int> RowsOfKind( DRC_RULE_KIND_ID aKind ) const;

    /**
     * Write one value of a net class or default row to its source. Returns false for any other row, an unknown
     * attribute or a value no larger than zero.
     */
    bool SetValue( int aRow, size_t aAttribute, int aValue );

    /**
     * Give the rule at \a aDocumentIndex the priority \a aPriority among the kind's rules (1 wins), by moving it in
     * the document. Rules of other kinds may sit between two of this one in the file, so it is moved a place at a time
     * until the number is right; the rows are built again at each step and stay current after.
     *
     * @return OUT_OF_RANGE, with the kind's rule count, for a priority below 1 or above the count; NOT_FOUND when no
     *         row of \a aKind is the rule at \a aDocumentIndex.
     */
    DRC_PRIORITY_RESULT SetPriority( int aDocumentIndex, DRC_RULE_KIND_ID aKind, int aPriority );

private:
    void addDocumentRows();
    void addCarrierRows();
    void numberPriorities();

    DRC_RULE_KIND_ID classify( DRC_RULE_KIND_ID aBase, const DRC_RE_LOADED_PANEL_ENTRY& aEntry ) const;

    BOARD*             m_board;
    DRC_RULE_DOCUMENT* m_document;
    EDA_UNITS          m_units = EDA_UNITS::MM;

    std::vector<DRC_RULE_ROW> m_rows;
};

#endif // DRC_RULE_VIEW_H
