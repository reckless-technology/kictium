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

#include <refdes_tracker.h>
#include <refdes_utils.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <schematic_settings.h>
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


std::vector<SCH_ANNOTATION_CHANGE> PlanAnnotation( SCHEMATIC& aSchematic, const SCH_ANNOTATE_OPTIONS& aOptions )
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
    std::shared_ptr<REFDES_TRACKER> tracker = aSchematic.Settings().m_refDesTracker;

    if( tracker )
        aSchematic.Settings().m_refDesTracker = tracker->Clone();

    // The scope only decides whether the symbols outside the list count as taken, which they do when some are left out
    AnnotateReferences( references, std::move( lockedUnits ), aSchematic,
                        leftAlone.empty() ? ANNOTATE_ALL : ANNOTATE_CURRENT_SHEET, aOptions.m_order,
                        aOptions.m_numbering, std::max( 0, aOptions.m_startIndex - 1 ), false );

    aSchematic.Settings().m_refDesTracker = tracker;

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
