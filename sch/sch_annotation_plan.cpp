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


#include "sch_annotation_plan.h"

#include <algorithm>
#include <map>
#include <optional>
#include <limits>

#include <refdes_tracker.h>
#include <refdes_utils.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <schematic_settings.h>
#include <scoped_set_reset.h>
#include <string_utils.h>

#include <wx/filename.h>
#include <wx/tokenzr.h>
#include <wx/intl.h>


namespace
{
/// One symbol instance as it is before a trial annotation, to put it back afterwards.
struct SYMBOL_STATE
{
    SCH_SYMBOL*    symbol;
    SCH_SHEET_PATH path;
    wxString       baseReference;
    int            unit;
    int            unitSelection;
};


std::vector<SYMBOL_STATE> captureStates( const SCH_SHEET_LIST& aSheets )
{
    std::vector<SYMBOL_STATE> states;

    for( const SCH_SHEET_PATH& path : aSheets )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            states.push_back( { symbol, path, symbol->GetBaseRef( &path ), symbol->GetUnit(),
                                symbol->GetUnitSelection( &path ) } );
        }
    }

    return states;
}


void restoreStates( const std::vector<SYMBOL_STATE>& aStates )
{
    for( const SYMBOL_STATE& state : aStates )
    {
        state.symbol->SetRef( &state.path, state.baseReference );
        state.symbol->SetUnit( state.unit );
        state.symbol->SetUnitSelection( &state.path, state.unitSelection );
    }
}


wxString sheetFile( const SCH_SHEET_PATH& aPath )
{
    if( SCH_SCREEN* screen = aPath.LastScreen() )
        return wxFileName( screen->GetFileName() ).GetFullName();

    return wxEmptyString;
}


/// The designator with its unit letter, as the list shows it: U1A.
wxString designatorOf( const SCH_SYMBOL& aSymbol, const SCH_SHEET_PATH& aPath )
{
    return aSymbol.GetRef( &aPath, true );
}


bool isUnannotated( const wxString& aReference )
{
    return aReference.IsEmpty() || aReference.EndsWith( wxS( "?" ) );
}


bool isLeftAlone( const SCH_SYMBOL& aSymbol, const SCH_SHEET_PATH& aPath, const SCH_ANNOTATE_OPTIONS& aOptions )
{
    return ( aOptions.m_isProtectingLocked && aSymbol.IsLocked() ) || aOptions.m_ignoredSheets.contains( aPath.Path() );
}


SCH_ANNOTATION_CHANGE makeChange( const SCH_SYMBOL& aSymbol, const SCH_SHEET_PATH& aPath )
{
    SCH_ANNOTATION_CHANGE change;

    change.m_sheetPath = aPath.Path();
    change.m_symbolId = aSymbol.m_Uuid;
    change.m_sheetName = sheetFile( aPath );
    change.m_currentDesignator = designatorOf( aSymbol, aPath );
    return change;
}


SCH_ANNOTATION_CHANGE makeResetChange( const SCH_SYMBOL& aSymbol, const SCH_SHEET_PATH& aPath )
{
    SCH_ANNOTATION_CHANGE change = makeChange( aSymbol, aPath );

    change.m_isReset = true;
    change.m_proposedBaseReference = UTIL::GetRefDesUnannotated( aSymbol.GetBaseRef( &aPath ) );
    change.m_proposedDesignator = change.m_proposedBaseReference;

    if( aSymbol.GetUnitCount() > 1 )
        change.m_proposedDesignator += aSymbol.SubReference( aSymbol.GetUnitSelection( &aPath ), false );

    return change;
}


/// Every non-power symbol instance of the hierarchy in sheet order and, on a sheet, in position order.
/// Where annotation takes a symbol to be: the symbol, or its designator (#230)
VECTOR2I annotationPosition( const SCH_SYMBOL& aSymbol, bool aIsByDesignatorLocation )
{
    if( aIsByDesignatorLocation )
    {
        if( const SCH_FIELD* designator = aSymbol.GetField( FIELD_T::REFERENCE ) )
            return designator->GetPosition();
    }

    return aSymbol.GetPosition();
}


std::vector<std::pair<const SCH_SYMBOL*, SCH_SHEET_PATH>> instancesInOrder( const SCH_SHEET_LIST& aSheets,
                                                                            bool aIsByDesignatorLocation )
{
    std::vector<std::pair<const SCH_SYMBOL*, SCH_SHEET_PATH>> instances;

    for( const SCH_SHEET_PATH& path : aSheets )
    {
        std::vector<const SCH_SYMBOL*> onSheet;

        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            if( !symbol->IsPower() )
                onSheet.push_back( symbol );
        }

        std::sort( onSheet.begin(), onSheet.end(),
                   [aIsByDesignatorLocation]( const SCH_SYMBOL* aLeft, const SCH_SYMBOL* aRight )
                   {
                       const VECTOR2I left = annotationPosition( *aLeft, aIsByDesignatorLocation );
                       const VECTOR2I right = annotationPosition( *aRight, aIsByDesignatorLocation );

                       if( left.y != right.y )
                           return left.y < right.y;

                       if( left.x != right.x )
                           return left.x < right.x;

                       return aLeft->m_Uuid < aRight->m_Uuid;
                   } );

        for( const SCH_SYMBOL* symbol : onSheet )
            instances.emplace_back( symbol, path );
    }

    return instances;
}


/// What a designator is taken as for duplicates: the unit counts only on a symbol that has several.
wxString duplicateKey( const SCH_SYMBOL& aSymbol, const SCH_SHEET_PATH& aPath )
{
    wxString key = aSymbol.GetRef( &aPath, false );

    if( aSymbol.GetUnitCount() > 1 )
        key << wxS( "|" ) << aSymbol.GetUnitSelection( &aPath );

    return key;
}
} // namespace


std::vector<wxString> IgnoredSheetsForProject( const std::set<KIID_PATH>& aIgnored )
{
    std::vector<wxString> stored;

    for( const KIID_PATH& path : aIgnored )
        stored.push_back( path.AsString() );

    std::sort( stored.begin(), stored.end() );
    return stored;
}


std::vector<wxString> SheetStartIndexesForProject( const std::map<KIID_PATH, int>& aStarts )
{
    std::vector<wxString> stored;

    for( const auto& [path, start] : aStarts )
        stored.push_back( wxString::Format( wxT( "%s %d" ), path.AsString(), start ) );

    return stored;
}


std::set<KIID_PATH> IgnoredSheetsFromProject( const std::vector<wxString>&  aStored,
                                              const std::vector<KIID_PATH>& aHierarchy )
{
    std::set<KIID_PATH> ignored;

    for( const KIID_PATH& path : aHierarchy )
    {
        if( std::find( aStored.begin(), aStored.end(), path.AsString() ) != aStored.end() )
            ignored.insert( path );
    }

    return ignored;
}


std::map<KIID_PATH, int> SheetStartIndexesFromProject( const std::vector<wxString>&  aStored,
                                                       const std::vector<KIID_PATH>& aHierarchy )
{
    std::map<KIID_PATH, int> starts;

    for( const wxString& entry : aStored )
    {
        wxString path = entry.BeforeLast( ' ' );
        long     start = 0;

        if( !entry.AfterLast( ' ' ).ToLong( &start ) || start < 1 )
            continue;

        for( const KIID_PATH& sheet : aHierarchy )
        {
            if( sheet.AsString() == path )
                starts[sheet] = static_cast<int>( start );
        }
    }

    return starts;
}


std::vector<SCH_ANNOTATION_CHANGE> PlanAnnotation( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions,
                                                   std::vector<SCH_RANGE_PROBLEM>* aProblems )
{
    SCH_SHEET_LIST sheets = aSchematic.Hierarchy();

    aSchematic.SetSheetNumberAndCount();

    SCH_REFERENCE_LIST           references;
    SCH_MULTI_UNIT_REFERENCE_MAP lockedUnits;

    sheets.GetSymbols( references, SYMBOL_FILTER_NON_POWER );
    sheets.GetMultiUnitSymbols( lockedUnits, SYMBOL_FILTER_NON_POWER );

    // What is left alone takes no part, and its designators stay taken
    std::set<const SCH_SYMBOL*> leftAlone;

    for( size_t index = references.GetCount(); index > 0; --index )
    {
        const SCH_REFERENCE& reference = references[static_cast<int>( index - 1 )];

        if( isLeftAlone( *reference.GetSymbol(), reference.GetSheetPath(), aOptions ) )
        {
            leftAlone.insert( reference.GetSymbol() );
            references.RemoveItem( static_cast<unsigned>( index - 1 ) );
        }
    }

    if( !leftAlone.empty() )
    {
        for( auto& [designator, group] : lockedUnits )
        {
            for( size_t index = group.GetCount(); index > 0; --index )
            {
                if( leftAlone.contains( group[static_cast<int>( index - 1 )].GetSymbol() ) )
                    group.RemoveItem( static_cast<unsigned>( index - 1 ) );
            }
        }

        std::erase_if( lockedUnits,
                       []( const auto& aEntry )
                       {
                           return aEntry.second.GetCount() == 0;
                       } );
    }

    // Annotation orders the references by where each is taken to be
    if( aOptions.m_isByDesignatorLocation )
    {
        for( size_t index = 0; index < references.GetCount(); ++index )
        {
            SCH_REFERENCE& reference = references[static_cast<int>( index )];
            reference.SetSymbolPos( annotationPosition( *reference.GetSymbol(), true ) );
        }
    }

    std::vector<SYMBOL_STATE> before = captureStates( sheets );

    references.SetPackageCompletion( aOptions.m_packageCompletion );
    references.SetSheetStartIndexes( aOptions.m_sheetStartIndexes );

    // A proposal uses up no number: annotation works on a copy of the project's tracker, and what is accepted is
    // recorded when it is applied (#1364)
    std::shared_ptr<REFDES_TRACKER>& tracker = aSchematic.Settings().m_refDesTracker;

    SCOPED_SET_RESET<std::shared_ptr<REFDES_TRACKER>> trialTracker( tracker, tracker ? tracker->Clone() : nullptr );

    // The scope only decides whether the symbols outside the list count as taken, which they do when some are left out
    AnnotateReferences( references, std::move( lockedUnits ), aSchematic,
                        leftAlone.empty() ? ANNOTATE_ALL : ANNOTATE_CURRENT_SHEET, aOptions.m_order,
                        aOptions.m_numbering, std::max( 0, aOptions.m_startIndex - 1 ), false );

    // What annotation left on each symbol is the proposal
    std::vector<SCH_ANNOTATION_CHANGE> proposals;

    for( const SYMBOL_STATE& state : before )
    {
        SCH_ANNOTATION_CHANGE proposal = makeChange( *state.symbol, state.path );

        proposal.m_proposedDesignator = proposal.m_currentDesignator;
        proposal.m_proposedBaseReference = state.symbol->GetBaseRef( &state.path );
        proposal.m_proposedUnit = state.symbol->GetUnitSelection( &state.path );
        proposals.push_back( proposal );
    }

    // Put every symbol back, and keep the proposals whose designators differ from the old ones
    restoreStates( before );

    std::vector<SCH_ANNOTATION_CHANGE> result;

    if( aProblems )
        *aProblems = references.RangeProblems();

    // Two unrelated sheets at one start: there is no numbering to propose
    if( std::any_of( references.RangeProblems().begin(), references.RangeProblems().end(),
                     []( const SCH_RANGE_PROBLEM& aProblem )
                     {
                         return aProblem.m_kind == SCH_RANGE_PROBLEM::KIND::SAME_START;
                     } ) )
    {
        return result;
    }

    for( size_t index = 0; index < before.size(); ++index )
    {
        SCH_ANNOTATION_CHANGE& proposal = proposals[index];

        proposal.m_currentDesignator = designatorOf( *before[index].symbol, before[index].path );

        if( proposal.m_currentDesignator != proposal.m_proposedDesignator )
            result.push_back( proposal );
    }

    // The list reads by sheet, and on a sheet by the designator it proposes
    std::stable_sort( result.begin(), result.end(),
                      []( const SCH_ANNOTATION_CHANGE& aLeft, const SCH_ANNOTATION_CHANGE& aRight )
                      {
                          if( aLeft.m_sheetName != aRight.m_sheetName )
                              return aLeft.m_sheetName < aRight.m_sheetName;

                          return StrNumCmp( aLeft.m_proposedDesignator, aRight.m_proposedDesignator ) < 0;
                      } );

    return result;
}


std::vector<SCH_ANNOTATION_CHANGE> PlanResetAll( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions )
{
    std::vector<SCH_ANNOTATION_CHANGE> changes;
    SCH_SHEET_LIST                     sheets = aSchematic.Hierarchy();

    for( const auto& [symbol, path] : instancesInOrder( sheets, aOptions.m_isByDesignatorLocation ) )
    {
        if( isLeftAlone( *symbol, path, aOptions ) || isUnannotated( symbol->GetRef( &path, false ) ) )
            continue;

        changes.push_back( makeResetChange( *symbol, path ) );
    }

    return changes;
}


std::vector<SCH_ANNOTATION_CHANGE> PlanResetDuplicates( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions )
{
    std::vector<SCH_ANNOTATION_CHANGE> changes;
    SCH_SHEET_LIST                     sheets = aSchematic.Hierarchy();
    auto                               instances = instancesInOrder( sheets, aOptions.m_isByDesignatorLocation );
    std::set<wxString>                 taken;

    // What is left alone owns its designators, whatever the order
    for( const auto& [symbol, path] : instances )
    {
        if( isLeftAlone( *symbol, path, aOptions ) && !isUnannotated( symbol->GetRef( &path, false ) ) )
            taken.insert( duplicateKey( *symbol, path ) );
    }

    for( const auto& [symbol, path] : instances )
    {
        if( isLeftAlone( *symbol, path, aOptions ) || isUnannotated( symbol->GetRef( &path, false ) ) )
            continue;

        if( !taken.insert( duplicateKey( *symbol, path ) ).second )
            changes.push_back( makeResetChange( *symbol, path ) );
    }

    return changes;
}


std::vector<std::pair<wxString, wxString>> ParseAnnotationRecord( const wxString& aText )
{
    std::vector<std::pair<wxString, wxString>> record;
    wxStringTokenizer                          lines( aText, wxS( "\r\n" ), wxTOKEN_STRTOK );

    while( lines.HasMoreTokens() )
    {
        wxStringTokenizer words( lines.GetNextToken(), wxS( " \t" ), wxTOKEN_STRTOK );

        if( words.CountTokens() != 2 )
            continue;

        wxString oldDesignator = words.GetNextToken();
        wxString newDesignator = words.GetNextToken();

        record.emplace_back( oldDesignator, newDesignator );
    }

    return record;
}


std::vector<SCH_ANNOTATION_CHANGE>
PlanBackAnnotationFromRecord( SCHEMATIC& aSchematic, const std::vector<std::pair<wxString, wxString>>& aRecord,
                              std::vector<wxString>* aSkipped )
{
    std::vector<SCH_ANNOTATION_CHANGE> changes;
    SCH_SHEET_LIST                     sheets = aSchematic.Hierarchy();
    auto                               instances = instancesInOrder( sheets, false );
    std::set<wxString>                 renamed;

    for( const auto& [oldDesignator, newDesignator] : aRecord )
    {
        bool isFound = false;

        for( const auto& [symbol, path] : instances )
        {
            if( symbol->GetRef( &path, false ) != oldDesignator )
                continue;

            if( !renamed.insert( symbol->m_Uuid.AsString() + path.Path().AsString() ).second )
                continue;

            isFound = true;

            SCH_ANNOTATION_CHANGE change = makeChange( *symbol, path );

            change.m_proposedBaseReference = newDesignator;
            change.m_proposedDesignator = newDesignator;

            if( symbol->GetUnitCount() > 1 )
                change.m_proposedDesignator += symbol->SubReference( symbol->GetUnitSelection( &path ), false );

            if( change.m_proposedDesignator != change.m_currentDesignator )
                changes.push_back( change );
        }

        if( !isFound && aSkipped )
            aSkipped->push_back( wxString::Format( _( "%s is on no symbol" ), oldDesignator ) );
    }

    return changes;
}


namespace
{
ECO_CHANGE makeOrderRow( const SCH_ANNOTATION_CHANGE& aChange )
{
    ECO_CHANGE row;

    row.m_kind = ECO_KIND::CHANGE_DESIGNATOR;
    row.m_action = ECO_ACTION::MODIFY;
    row.m_affectedObject = aChange.m_currentDesignator + wxS( " -> " ) + aChange.m_proposedDesignator;
    row.m_isIn = true;
    row.m_affectedDocument = aChange.m_sheetName;
    row.m_logParameters = { { wxS( "OldDesignator" ), aChange.m_currentDesignator },
                            { wxS( "NewDesignator" ), aChange.m_proposedDesignator } };
    return row;
}
} // namespace


ECO_CHANGE_ORDER BuildAnnotationChangeOrder( const std::vector<SCH_ANNOTATION_CHANGE>& aChanges )
{
    ECO_CHANGE_ORDER order;

    for( const SCH_ANNOTATION_CHANGE& change : aChanges )
        order.Propose( makeOrderRow( change ) );

    return order;
}


int ApplyAnnotationChanges( SCHEMATIC& aSchematic, const std::vector<SCH_ANNOTATION_CHANGE>& aChanges,
                            ECO_CHANGE_ORDER*                                      aOrder,
                            const std::function<void( SCH_SYMBOL*, SCH_SCREEN* )>& aBeforeModify )
{
    SCH_SHEET_LIST                                   sheets = aSchematic.Hierarchy();
    std::map<std::pair<wxString, KIID>, SCH_SYMBOL*> symbols;
    std::map<wxString, SCH_SHEET_PATH>               paths;

    for( const SCH_SHEET_PATH& path : sheets )
    {
        paths.emplace( path.Path().AsString(), path );

        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
            symbols.emplace( std::make_pair( path.Path().AsString(), item->m_Uuid ), static_cast<SCH_SYMBOL*>( item ) );
    }

    int count = 0;

    for( const SCH_ANNOTATION_CHANGE& change : aChanges )
    {
        if( aOrder && !aOrder->Propose( makeOrderRow( change ) ) )
            continue;

        auto symbolIt = symbols.find( { change.m_sheetPath.AsString(), change.m_symbolId } );
        auto pathIt = paths.find( change.m_sheetPath.AsString() );

        if( symbolIt == symbols.end() || pathIt == paths.end() )
            continue;

        SCH_SYMBOL*           symbol = symbolIt->second;
        const SCH_SHEET_PATH& path = pathIt->second;

        if( aBeforeModify )
            aBeforeModify( symbol, path.LastScreen() );

        if( change.m_isReset )
        {
            symbol->ClearAnnotation( &path, false );
        }
        else
        {
            symbol->SetRef( &path, change.m_proposedBaseReference );

            if( const std::shared_ptr<REFDES_TRACKER>& tracker = aSchematic.Settings().m_refDesTracker )
                tracker->Insert( change.m_proposedBaseReference.ToStdString() );

            if( change.m_proposedUnit > 0 )
            {
                symbol->SetUnit( change.m_proposedUnit );
                symbol->SetUnitSelection( &path, change.m_proposedUnit );
            }
        }

        ++count;
    }

    return count;
}


std::map<KIID_PATH, int> ProjectSheetStartIndexes( const SCHEMATIC& aSchematic )
{
    std::vector<KIID_PATH> hierarchy;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
        hierarchy.push_back( path.Path() );

    return SheetStartIndexesFromProject( aSchematic.Settings().m_AnnotateSheetStartIndexes, hierarchy );
}


namespace
{
bool isBelow( const KIID_PATH& aSheet, const KIID_PATH& aTop )
{
    return aSheet.size() >= aTop.size() && std::equal( aTop.begin(), aTop.end(), aSheet.begin() );
}


/// The sheet and the sheets below it
std::vector<KIID_PATH> sheetsWithin( const SCH_SHEET_LIST& aSheets, const KIID_PATH& aTop )
{
    std::vector<KIID_PATH> within;

    for( const SCH_SHEET_PATH& path : aSheets )
    {
        if( isBelow( path.Path(), aTop ) )
            within.push_back( path.Path() );
    }

    return within;
}


std::vector<SCH_REFERENCE> splitReferences( const SCH_SHEET_LIST& aSheets )
{
    SCH_REFERENCE_LIST references;

    aSheets.GetSymbols( references, SYMBOL_FILTER_NON_POWER );
    references.SplitReferences();

    return std::vector<SCH_REFERENCE>( references.begin(), references.end() );
}


/// The distance between the starts of copies which have aNeeded parts of one prefix
int rangeStep( int aNeeded )
{
    int step = 100;

    while( step < aNeeded && step < 100000000 )
        step *= 10;

    return step;
}


/// The first start above aUsed on a boundary of aStep: 101, 201 and so on
int startAbove( int aUsed, int aStep )
{
    return std::max( 1, ( aUsed + aStep - 1 ) / aStep ) * aStep + 1;
}
} // namespace


wxString RangeProblemText( const SCHEMATIC& aSchematic, const SCH_RANGE_PROBLEM& aProblem )
{
    const SCH_SHEET_LIST               sheets = aSchematic.Hierarchy();
    std::map<const SCH_SCREEN*, int>   uses;
    std::map<wxString, SCH_SHEET_PATH> byPath;

    for( const SCH_SHEET_PATH& path : sheets )
    {
        uses[path.LastScreen()]++;
        byPath.emplace( path.Path().AsString(), path );
    }

    bool hasRepeated = false;

    auto names = [&]( const std::vector<KIID_PATH>& aPaths )
    {
        wxString text;

        for( const KIID_PATH& sheet : aPaths )
        {
            auto found = byPath.find( sheet.AsString() );

            if( found == byPath.end() )
                continue;

            hasRepeated = hasRepeated || uses[found->second.LastScreen()] > 1;

            wxString name = found->second.PathHumanReadable( true, false );

            if( !text.IsEmpty() )
                text << wxS( ", " );

            text << ( name.IsEmpty() ? wxString( wxS( "/" ) ) : name );
        }

        return text;
    };

    const wxString sheetNames = names( aProblem.m_sheets );
    const wxString range = aProblem.m_last == std::numeric_limits<int>::max()
                                   ? wxString::Format( _( "from %d" ), aProblem.m_first )
                                   : wxString::Format( _( "%d to %d" ), aProblem.m_first, aProblem.m_last );
    wxString       text;

    switch( aProblem.m_kind )
    {
    case SCH_RANGE_PROBLEM::KIND::SAME_START:
        return wxString::Format( _( "Sheets %s all start at %d. Only a sheet and the sheets below it can share a "
                                    "start." ),
                                 sheetNames, aProblem.m_first );

    case SCH_RANGE_PROBLEM::KIND::DOES_NOT_FIT:
        text = wxString::Format( wxPLURAL( "%d part with prefix %s on %s does not fit the range %s.",
                                           "%d parts with prefix %s on %s do not fit the range %s.", aProblem.m_count ),
                                 aProblem.m_count, aProblem.m_prefix, sheetNames, range );

        if( !aProblem.m_holders.empty() )
            text << wxS( " " ) << wxString::Format( _( "Numbers of it are on %s." ), names( aProblem.m_holders ) );

        if( aProblem.m_retired > 0 )
        {
            text << wxS( " " )
                 << wxString::Format( _( "%d numbers of it were used before and are not used again." ),
                                      aProblem.m_retired );
        }

        return text;

    case SCH_RANGE_PROBLEM::KIND::OUTSIDE_RANGE:
    {
        constexpr size_t SHOWN = 12;
        wxString         designators;

        for( size_t i = 0; i < std::min( SHOWN, aProblem.m_designators.size() ); ++i )
            designators << ( i == 0 ? wxS( "" ) : wxS( ", " ) ) << aProblem.m_designators[i];

        if( aProblem.m_designators.size() > SHOWN )
        {
            designators << wxS( " " )
                        << wxString::Format( _( "and %d more" ),
                                             static_cast<int>( aProblem.m_designators.size() - SHOWN ) );
        }

        return wxString::Format( _( "Outside the range %s of %s, or inside it from another sheet: %s." ), range,
                                 sheetNames, designators );
    }

    case SCH_RANGE_PROBLEM::KIND::SHARED_PAGE:
        text = wxString::Format( _( "Sheets %s have one page number, so their %s designators share the range %s." ),
                                 sheetNames, aProblem.m_prefix, range );
        break;

    case SCH_RANGE_PROBLEM::KIND::OVER_PAGE:
        text = wxString::Format( _( "%s designators on %s run past the page's range %s." ), aProblem.m_prefix,
                                 sheetNames, range );
        break;
    }

    if( hasRepeated )
        text << wxS( " " ) << _( "\"Give Each Copy a Start\" sets this right." );

    return text;
}


wxString RangeProblemsText( const SCHEMATIC& aSchematic, std::vector<SCH_RANGE_PROBLEM> aProblems )
{
    constexpr size_t SHOWN = 5;

    std::stable_partition( aProblems.begin(), aProblems.end(),
                           []( const SCH_RANGE_PROBLEM& aProblem )
                           {
                               return aProblem.IsBlocking();
                           } );

    wxString text;

    for( size_t i = 0; i < std::min( SHOWN, aProblems.size() ); ++i )
        text << ( i == 0 ? wxS( "" ) : wxS( "\n" ) ) << RangeProblemText( aSchematic, aProblems[i] );

    if( aProblems.size() > SHOWN )
        text << wxS( "\n" ) << wxString::Format( _( "and %d more" ), static_cast<int>( aProblems.size() - SHOWN ) );

    return text;
}


SCH_MODULE_STARTS ProposeModuleStarts( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions )
{
    SCH_MODULE_STARTS result;
    result.m_starts = aOptions.m_sheetStartIndexes;

    if( aSchematic.Settings().m_AnnotateReusedSheetSuffixes )
    {
        result.m_refusal = _( "With reused sheet suffixes the copies of a sheet share one number." );
        return result;
    }

    const SCH_SHEET_LIST             sheets = aSchematic.Hierarchy();
    std::map<const SCH_SCREEN*, int> uses;

    for( const SCH_SHEET_PATH& path : sheets )
        uses[path.LastScreen()]++;

    // A copy is an outermost repeated sheet with everything below it
    struct COPY
    {
        KIID_PATH              top;
        const SCH_SCREEN*      screen;
        std::vector<KIID_PATH> members;
        int                    need = 0;
        int                    start = 0; ///< the start it has; 0 where it has none
    };

    const std::vector<SCH_REFERENCE> references = splitReferences( sheets );
    std::vector<COPY>                copies;
    std::set<KIID_PATH>              inCopies;
    int                              need = 0;

    // Sheets come before the sheets below them in this order
    std::vector<SCH_SHEET_PATH> byDepth( sheets.begin(), sheets.end() );

    std::stable_sort( byDepth.begin(), byDepth.end(),
                      []( const SCH_SHEET_PATH& aLeft, const SCH_SHEET_PATH& aRight )
                      {
                          return aLeft.size() < aRight.size();
                      } );

    for( const SCH_SHEET_PATH& path : byDepth )
    {
        if( uses[path.LastScreen()] < 2 || inCopies.contains( path.Path() ) )
            continue;

        COPY copy;
        copy.top = path.Path();
        copy.screen = path.LastScreen();
        copy.members = sheetsWithin( sheets, copy.top );
        copy.need = SCH_DESIGNATOR_RANGES::LargestCount( copy.members, references );
        need = std::max( need, copy.need );
        inCopies.insert( copy.members.begin(), copy.members.end() );
        copies.push_back( copy );
    }

    if( copies.empty() )
    {
        result.m_refusal = _( "No sheet is used more than once." );
        return result;
    }

    // The copies of one sheet one after another, by page
    std::vector<const SCH_SCREEN*> screens;
    std::map<KIID_PATH, int>       pages;

    for( const SCH_SHEET_PATH& path : sheets )
        pages[path.Path()] = path.GetPageNumberAsInt();

    std::stable_sort( copies.begin(), copies.end(),
                      [&pages]( const COPY& aLeft, const COPY& aRight )
                      {
                          return pages[aLeft.top] < pages[aRight.top];
                      } );

    for( const COPY& copy : copies )
    {
        if( std::find( screens.begin(), screens.end(), copy.screen ) == screens.end() )
            screens.push_back( copy.screen );
    }

    std::stable_sort( copies.begin(), copies.end(),
                      [&screens]( const COPY& aLeft, const COPY& aRight )
                      {
                          return std::find( screens.begin(), screens.end(), aLeft.screen )
                                 < std::find( screens.begin(), screens.end(), aRight.screen );
                      } );

    // The starts of the other sheets, and whether those the copies have can stay
    std::set<int> others;
    bool          canKeep = true;

    for( const auto& [sheet, start] : result.m_starts )
    {
        if( !inCopies.contains( sheet ) )
            others.insert( start );
    }

    std::set<int> kept;

    for( COPY& copy : copies )
    {
        for( const KIID_PATH& sheet : copy.members )
        {
            if( auto found = result.m_starts.find( sheet ); found != result.m_starts.end() )
            {
                if( copy.start != 0 && copy.start != found->second )
                    canKeep = false;

                copy.start = found->second;
            }
        }

        if( copy.start != 0 && ( !kept.insert( copy.start ).second || others.contains( copy.start ) ) )
            canKeep = false;
    }

    std::set<int> taken = others;
    taken.insert( kept.begin(), kept.end() );

    for( const COPY& copy : copies )
    {
        if( copy.start == 0 )
            continue;

        auto next = taken.upper_bound( copy.start );

        if( next != taken.end() && *next - copy.start < copy.need )
            canKeep = false;
    }

    const int step = rangeStep( need );
    int       used = 0;

    if( !canKeep )
    {
        result.m_isReplacing = true;
        taken = others;

        for( COPY& copy : copies )
            copy.start = 0;

        for( const KIID_PATH& sheet : inCopies )
            result.m_starts.erase( sheet );
    }

    const bool hasKept = canKeep && !kept.empty();

    if( hasKept )
    {
        for( const COPY& copy : copies )
        {
            if( copy.start != 0 )
                used = std::max( used, copy.start + std::max( 1, copy.need ) - 1 );
        }
    }
    else
    {
        // Above what the sheets which are no copies hold, and what they are still to be given
        std::vector<KIID_PATH> rest;

        for( const SCH_SHEET_PATH& path : sheets )
        {
            if( !inCopies.contains( path.Path() ) )
                rest.push_back( path.Path() );
        }

        used = std::max( 0, aOptions.m_startIndex - 1 ) + SCH_DESIGNATOR_RANGES::LargestCount( rest, references );

        for( const SCH_REFERENCE& reference : references )
        {
            if( !inCopies.contains( reference.GetSheetPath().Path() ) && !reference.IsNew() )
                used = std::max( used, reference.GetRefNumberValue() );
        }
    }

    int candidate = startAbove( used, step );

    for( const COPY& copy : copies )
    {
        int start = copy.start;

        if( start == 0 )
        {
            auto isTaken = [&taken, step]( int aStart )
            {
                auto above = taken.lower_bound( aStart - step + 1 );

                return above != taken.end() && *above < aStart + step;
            };

            while( isTaken( candidate ) )
                candidate += step;

            start = candidate;
            candidate += step;
        }

        for( const KIID_PATH& sheet : copy.members )
            result.m_starts[sheet] = start;
    }

    return result;
}


bool GiveNewCopiesStarts( SCHEMATIC& aSchematic, const std::vector<SCH_SHEET_PATH>& aNewSheets )
{
    if( aSchematic.Settings().m_AnnotateReusedSheetSuffixes || aNewSheets.empty() )
        return false;

    const SCH_SHEET_LIST             sheets = aSchematic.Hierarchy();
    const std::vector<SCH_REFERENCE> references = splitReferences( sheets );
    std::map<KIID_PATH, int>         starts = ProjectSheetStartIndexes( aSchematic );
    std::set<KIID_PATH>              fresh;
    bool                             isGiven = false;

    for( const SCH_SHEET_PATH& path : aNewSheets )
    {
        for( const KIID_PATH& sheet : sheetsWithin( sheets, path.Path() ) )
            fresh.insert( sheet );
    }

    // A sheet before the sheets below it, so that a new module takes one start
    std::vector<SCH_SHEET_PATH> newSheets = aNewSheets;

    std::stable_sort( newSheets.begin(), newSheets.end(),
                      []( const SCH_SHEET_PATH& aLeft, const SCH_SHEET_PATH& aRight )
                      {
                          return aLeft.size() < aRight.size();
                      } );

    for( const SCH_SHEET_PATH& path : newSheets )
    {
        if( starts.contains( path.Path() ) )
            continue;

        // A copy of this sheet which has a start
        std::optional<KIID_PATH> sibling;

        for( const SCH_SHEET_PATH& other : sheets )
        {
            if( other.LastScreen() == path.LastScreen() && !fresh.contains( other.Path() )
                && starts.contains( other.Path() ) )
            {
                sibling = other.Path();
            }
        }

        if( !sibling )
            continue;

        const std::vector<KIID_PATH> members = sheetsWithin( sheets, path.Path() );
        const int                    need =
                std::max( SCH_DESIGNATOR_RANGES::LargestCount( members, references ),
                          SCH_DESIGNATOR_RANGES::LargestCount( sheetsWithin( sheets, *sibling ), references ) );
        int used = 0;

        for( const auto& [sheet, start] : starts )
        {
            std::vector<KIID_PATH> atStart;

            for( const auto& [other, otherStart] : starts )
            {
                if( otherStart == start )
                    atStart.push_back( other );
            }

            used = std::max( used,
                             start + std::max( 1, SCH_DESIGNATOR_RANGES::LargestCount( atStart, references ) ) - 1 );
        }

        // The new copies still carry the designators they were copied with
        for( const SCH_REFERENCE& reference : references )
        {
            if( !fresh.contains( reference.GetSheetPath().Path() ) && !reference.IsNew() )
                used = std::max( used, reference.GetRefNumberValue() );
        }

        const int start = startAbove( used, rangeStep( need ) );

        for( const KIID_PATH& sheet : members )
            starts[sheet] = start;

        isGiven = true;
    }

    if( isGiven )
        aSchematic.Settings().m_AnnotateSheetStartIndexes = SheetStartIndexesForProject( starts );

    return isGiven;
}
