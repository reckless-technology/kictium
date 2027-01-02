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

/**
 * @file test_altium_schdoc_writer.cpp
 *
 * Schematics read with SCH_IO_ALTIUM, written as schematic documents with ALTIUM_SCHDOC_WRITER, and read back, sheet
 * by sheet and net by net.
 *
 * Nothing here opens the files in Altium Designer: that the importer reads back what the writer wrote shows the
 * writer and the reader agree, not that Altium agrees with either.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <schematic_utils/schematic_file_util.h>
#include <settings/settings_manager.h>

#include <sch/altium_export.h>
#include <sch/sch_io/altium/altium_case_names.h>
#include <sch/sch_io/altium/altium_schdoc_writer.h>
#include <sch/sch_io/altium/altium_schematic_links.h>
#include <sch/sch_io/altium/altium_sheet_nets.h>
#include <sch/sch_io/altium/altium_writer_common.h>
#include <sch/altium_export.h>
#include <sch/sch_io/altium/sch_io_altium.h>

#include <connection_graph.h>
#include <qa_utils/file_utils.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <drawing_sheet/ds_data_model.h>
#include <eeschema_helpers.h>
#include <compoundfilereader.h>
#include <io/altium/altium_binary_parser.h>
#include <io/altium/compound_file_writer.h>
#include <io/altium/altium_design_links.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <page_info.h>
#include <project.h>
#include <reporter.h>
#include <sch_bus_entry.h>
#include <sch_field.h>
#include <sch_junction.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_no_connect.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_shape.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <bus_alias.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <sch_textbox.h>
#include <schematic.h>
#include <schematic_settings.h>
#include <settings/settings_manager.h>
#include <title_block.h>

#include <wx/crt.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/fileconf.h>
#include <wx/filename.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <sstream>


namespace
{

/// What a comparison of two schematics found, by kind, so a run over many files reports counts and never names
struct SCH_COMPARISON
{
    int                        m_files = 0;
    int                        m_sheets = 0;
    int                        m_components = 0;
    int                        m_wires = 0;
    int                        m_labels = 0;
    int                        m_pinsOnNets = 0;
    int                        m_netsCompared = 0;
    int                        m_netlistsEqual = 0;
    int                        m_netlistsDiffer = 0;
    std::map<std::string, int> m_differences;

    void Differ( const std::string& aKind, int aCount = 1 ) { m_differences[aKind] += aCount; }

    /// Counts the differences of the kinds that begin with one of \a aKinds as a signal harness's own
    void MarkAsHarness( const std::vector<std::string>& aKinds )
    {
        std::map<std::string, int> differences;

        for( const auto& [kind, count] : m_differences )
        {
            bool isHarness = std::any_of( aKinds.begin(), aKinds.end(),
                                          [&]( const std::string& aKind )
                                          {
                                              return kind.rfind( aKind, 0 ) == 0;
                                          } );

            differences[isHarness ? "harness." + kind : kind] += count;
        }

        m_differences = std::move( differences );
    }

    int DifferenceCount() const
    {
        int total = 0;

        for( const auto& [kind, count] : m_differences )
            total += count;

        return total;
    }

    void Add( const SCH_COMPARISON& aOther )
    {
        m_files += aOther.m_files;
        m_sheets += aOther.m_sheets;
        m_components += aOther.m_components;
        m_wires += aOther.m_wires;
        m_labels += aOther.m_labels;
        m_pinsOnNets += aOther.m_pinsOnNets;
        m_netsCompared += aOther.m_netsCompared;
        m_netlistsEqual += aOther.m_netlistsEqual;
        m_netlistsDiffer += aOther.m_netlistsDiffer;

        for( const auto& [kind, count] : aOther.m_differences )
            m_differences[kind] += count;
    }
};


/// A position to the micrometre: the importer reads Altium's units rounded to ten of its own
std::string pointText( const VECTOR2I& aPoint )
{
    auto rounded = []( int aValue )
    {
        return static_cast<int>( std::lround( aValue / 10.0 ) ) * 10;
    };

    return std::to_string( rounded( aPoint.x ) ) + "," + std::to_string( rounded( aPoint.y ) );
}


std::string textPointText( const VECTOR2I& aPoint )
{
    return pointText( aPoint );
}


std::string transformText( const TRANSFORM& aTransform )
{
    return std::to_string( aTransform.x1 ) + "," + std::to_string( aTransform.y1 ) + ","
           + std::to_string( aTransform.x2 ) + "," + std::to_string( aTransform.y2 );
}


std::string utf8( const wxString& aText )
{
    return std::string( aText.utf8_str() );
}


/// Facts about every sheet of a schematic, one text per fact, grouped by category so a difference has a kind
struct SNAPSHOT
{
    /// category -> key -> value; a category's keys with differing values are differences of that kind
    std::map<std::string, std::map<std::string, std::string>> m_facts;

    /// category -> the items of the category, as text, each counted
    std::map<std::string, std::multiset<std::string>> m_items;

    std::map<std::string, std::string> m_pinNets;
    int                                m_components = 0;
    int                                m_sheets = 0;
    int                                m_wires = 0;
    int                                m_labels = 0;
};


std::string stripLeadingSlash( const wxString& aNet )
{
    wxString net = aNet;

    if( net.StartsWith( wxS( "/" ) ) )
        net = net.Mid( 1 );

    return utf8( net );
}


/// A name of a sheet that does not depend on how the sheet's file came to be called
std::string sheetKeyOf( const SCH_SHEET_PATH& aPath )
{
    std::string key;

    for( size_t i = 1; i < aPath.size(); i++ )
        key += "/" + utf8( aPath.at( i )->GetName() );

    return key;
}


SNAPSHOT takeSnapshot( SCHEMATIC& aSchematic )
{
    SNAPSHOT snapshot;

    SCH_SHEET_LIST hierarchy = aSchematic.BuildSheetListSortedByPageNumbers();

    CONNECTION_GRAPH graph;
    graph.SetSchematic( &aSchematic );
    graph.Recalculate( hierarchy, true );

    std::set<const SCH_SCREEN*> seenScreens;

    for( const SCH_SHEET_PATH& path : hierarchy )
    {
        SCH_SCREEN* screen = path.LastScreen();
        std::string sheet = sheetKeyOf( path );

        snapshot.m_sheets++;

        const PAGE_INFO& page = screen->GetPageSettings();
        snapshot.m_facts["page.size"][sheet] =
                std::to_string( page.GetWidthMils() ) + "x" + std::to_string( page.GetHeightMils() );

        const TITLE_BLOCK& titleBlock = screen->GetTitleBlock();
        snapshot.m_facts["titleBlock.title"][sheet] = utf8( titleBlock.GetTitle() );
        snapshot.m_facts["titleBlock.revision"][sheet] = utf8( titleBlock.GetRevision() );
        snapshot.m_facts["titleBlock.date"][sheet] = utf8( titleBlock.GetDate() );
        snapshot.m_facts["titleBlock.company"][sheet] = utf8( titleBlock.GetCompany() );
        // An unnumbered sheet is "#" to the importer
        snapshot.m_facts["sheet.pageNumber"][sheet] =
                path.GetPageNumber() == wxS( "#" ) ? "" : utf8( path.GetPageNumber() );

        // A screen shared by several sheets is described once
        if( !seenScreens.insert( screen ).second )
            continue;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() )
            {
                snapshot.m_items["power"].insert( sheet + "|" + utf8( symbol->GetField( FIELD_T::VALUE )->GetText() )
                                                  + "|" + pointText( symbol->GetPosition() ) + "|"
                                                  + transformText( symbol->GetTransform() ) );
                continue;
            }

            snapshot.m_components++;

            std::string key = sheet + "|" + utf8( symbol->GetRef( &path, false ) ) + "|"
                              + std::to_string( symbol->GetUnit() ) + "|" + pointText( symbol->GetPosition() );

            snapshot.m_facts["component.libId"][key] = utf8( symbol->GetLibId().Format() );
            snapshot.m_facts["component.orientation"][key] = transformText( symbol->GetTransform() );
            snapshot.m_facts["component.bodyStyle"][key] = std::to_string( std::max( 1, symbol->GetBodyStyle() ) );

            for( const SCH_FIELD& field : symbol->GetFields() )
            {
                if( field.GetId() == FIELD_T::REFERENCE )
                    continue;

                std::string name = utf8( field.GetName().Upper() );

                // Altium has no datasheet field of its own: it is a parameter like the others
                if( field.GetId() == FIELD_T::DATASHEET )
                    name = "DATASHEET";

                if( field.GetText().IsEmpty() && !field.IsVisible() )
                    continue;

                snapshot.m_facts["component.field.text"][key + "|" + name] = utf8( field.GetText() );
                snapshot.m_facts["component.field.position"][key + "|" + name] = textPointText( field.GetPosition() );
                snapshot.m_facts["component.field.visible"][key + "|" + name] = field.IsVisible() ? "1" : "0";
            }

            const SCH_FIELD* reference = symbol->GetField( FIELD_T::REFERENCE );
            snapshot.m_facts["component.reference.position"][key] = textPointText( reference->GetPosition() );
            snapshot.m_facts["component.reference.visible"][key] = reference->IsVisible() ? "1" : "0";

            std::multiset<std::string> pins;

            for( SCH_PIN* pin : symbol->GetPins( &path ) )
            {
                // Altium connects nothing to a hidden pin: one that can be on a net comes back shown, with no length
                // or mark, and that is what is expected of the schematic it was written from
                const bool isShownToConnect = !pin->IsVisible() && pin->GetType() != ELECTRICAL_PINTYPE::PT_NC;
                const int  shape = static_cast<int>( isShownToConnect ? GRAPHIC_PINSHAPE::LINE : pin->GetShape() );

                std::string pinText = utf8( pin->GetNumber() ) + "|" + utf8( pin->GetName() ) + "|"
                                      + std::to_string( static_cast<int>( pin->GetType() ) ) + "|"
                                      + std::to_string( shape ) + "|" + pointText( pin->GetPosition() ) + "|"
                                      + std::to_string( isShownToConnect ? 0 : pin->GetLength() );

                if( !pin->IsVisible() && !isShownToConnect )
                    pinText += "|hidden";

                pins.insert( pinText );

                if( CONNECTION_SUBGRAPH* subgraph = graph.GetSubgraphForItem( pin ) )
                {
                    snapshot.m_pinNets[key + "|" + utf8( pin->GetNumber() )] =
                            stripLeadingSlash( subgraph->GetNetName() );
                }
            }

            std::string pinList;

            for( const std::string& pin : pins )
                pinList += pin + ";";

            snapshot.m_facts["component.pins"][key] = pinList;

            std::multiset<std::string> graphics;

            if( const std::unique_ptr<LIB_SYMBOL>& library = symbol->GetLibSymbolRef() )
            {
                // Altium has no part for a graphic every part draws: the writer gives each part a copy, and the
                // importer reads one back for each unit
                auto unitsOf = [&]( const SCH_ITEM& aItem )
                {
                    std::vector<int> units;

                    for( int unit = 1; unit <= std::max( 1, library->GetUnitCount() ); unit++ )
                    {
                        if( aItem.GetUnit() == 0 || aItem.GetUnit() == unit )
                            units.push_back( unit );
                    }

                    return units;
                };

                for( const SCH_ITEM& drawn : library->GetDrawItems()[SCH_SHAPE_T] )
                {
                    const SCH_SHAPE& shape = static_cast<const SCH_SHAPE&>( drawn );
                    VECTOR2I         start = shape.GetStart();
                    VECTOR2I         end = shape.GetEnd();

                    // A rectangle is the same rectangle whichever two opposite corners state it
                    if( shape.GetShape() == SHAPE_T::RECTANGLE )
                    {
                        start = VECTOR2I( std::min( shape.GetStart().x, shape.GetEnd().x ),
                                          std::min( shape.GetStart().y, shape.GetEnd().y ) );
                        end = VECTOR2I( std::max( shape.GetStart().x, shape.GetEnd().x ),
                                        std::max( shape.GetStart().y, shape.GetEnd().y ) );
                    }

                    for( int unit : unitsOf( shape ) )
                    {
                        std::string text = std::to_string( static_cast<int>( shape.GetShape() ) ) + "|"
                                           + std::to_string( unit ) + "|" + pointText( start ) + "|" + pointText( end );

                        // An arc that ends where it starts is a whole circle, which the importer reads as a circle
                        if( shape.GetShape() == SHAPE_T::ARC && shape.GetStart() == shape.GetEnd() )
                            text = std::to_string( static_cast<int>( SHAPE_T::CIRCLE ) ) + "|" + std::to_string( unit );
                        else if( shape.GetShape() == SHAPE_T::CIRCLE )
                            text = std::to_string( static_cast<int>( SHAPE_T::CIRCLE ) ) + "|" + std::to_string( unit );

                        graphics.insert( text );
                    }
                }

                for( const SCH_ITEM& drawn : library->GetDrawItems()[SCH_TEXT_T] )
                {
                    const SCH_TEXT& text = static_cast<const SCH_TEXT&>( drawn );

                    for( int unit : unitsOf( text ) )
                    {
                        graphics.insert( "text|" + std::to_string( unit ) + "|" + utf8( text.GetText() ) + "|"
                                         + textPointText( text.GetPosition() ) );
                    }
                }
            }

            std::string graphicList;

            for( const std::string& graphic : graphics )
                graphicList += graphic + ";";

            snapshot.m_facts["component.graphics"][key] = graphicList;
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
        {
            SCH_LINE* line = static_cast<SCH_LINE*>( item );
            VECTOR2I  start = line->GetStartPoint();
            VECTOR2I  end = line->GetEndPoint();

            if( end.x < start.x || ( end.x == start.x && end.y < start.y ) )
                std::swap( start, end );

            std::string kind = line->IsWire() ? "wire" : line->IsBus() ? "bus" : "graphicLine";

            if( line->IsWire() )
                snapshot.m_wires++;

            snapshot.m_items[kind].insert( sheet + "|" + pointText( start ) + "|" + pointText( end ) );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_JUNCTION_T ) )
            snapshot.m_items["junction"].insert( sheet + "|" + pointText( item->GetPosition() ) );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_NO_CONNECT_T ) )
            snapshot.m_items["noConnect"].insert( sheet + "|" + pointText( item->GetPosition() ) );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_BUS_WIRE_ENTRY_T ) )
        {
            SCH_BUS_WIRE_ENTRY* entry = static_cast<SCH_BUS_WIRE_ENTRY*>( item );
            snapshot.m_items["busEntry"].insert( sheet + "|" + pointText( entry->GetPosition() ) + "|"
                                                 + pointText( entry->GetSize() ) );
        }

        // Altium's port is one record for what KiCad calls a global label and a hierarchical label: what the
        // importer makes of it depends on the sheet's place in the project
        for( KICAD_T type : { SCH_LABEL_T, SCH_GLOBAL_LABEL_T, SCH_HIER_LABEL_T } )
        {
            for( SCH_ITEM* item : screen->Items().OfType( type ) )
            {
                SCH_LABEL_BASE* label = static_cast<SCH_LABEL_BASE*>( item );
                std::string     kind = type == SCH_LABEL_T ? "label.local" : "label.port";

                snapshot.m_labels++;
                // A net label has no shape; the importer leaves it at its default
                std::string shape = type == SCH_LABEL_T ? "" : std::to_string( static_cast<int>( label->GetShape() ) );

                snapshot.m_items[kind].insert(
                        sheet + "|" + utf8( label->GetText() ) + "|" + pointText( label->GetPosition() ) + "|"
                        + std::to_string( static_cast<int>( label->GetSpinStyle() ) ) + "|" + shape );
                snapshot.m_items["label.kind"].insert( sheet + "|" + utf8( label->GetText() ) + "|"
                                                       + pointText( label->GetPosition() ) + "|"
                                                       + std::to_string( static_cast<int>( type ) ) );
            }
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET*  subsheet = static_cast<SCH_SHEET*>( item );
            std::string key = sheet + "|" + utf8( subsheet->GetName() );

            snapshot.m_facts["sheetSymbol.position"][key] = pointText( subsheet->GetPosition() );
            snapshot.m_facts["sheetSymbol.size"][key] = pointText( subsheet->GetSize() );
            snapshot.m_facts["sheetSymbol.file"][key] = utf8( wxFileName( subsheet->GetFileName() ).GetName().Lower() );

            std::multiset<std::string> pins;

            for( SCH_SHEET_PIN* pin : subsheet->GetPins() )
            {
                pins.insert( utf8( pin->GetText() ) + "|" + pointText( pin->GetPosition() ) + "|"
                             + std::to_string( static_cast<int>( pin->GetSide() ) ) + "|"
                             + std::to_string( static_cast<int>( pin->GetShape() ) ) );
            }

            std::string pinList;

            for( const std::string& pin : pins )
                pinList += pin + ";";

            snapshot.m_facts["sheetSymbol.pins"][key] = pinList;
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXT_T ) )
        {
            SCH_TEXT* text = static_cast<SCH_TEXT*>( item );
            snapshot.m_items["text"].insert( sheet + "|" + utf8( text->GetText() ) + "|"
                                             + textPointText( text->GetPosition() ) + "|"
                                             + ( text->GetTextAngle().IsVertical() ? "v" : "h" ) );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXTBOX_T ) )
        {
            SCH_TEXTBOX* box = static_cast<SCH_TEXTBOX*>( item );
            snapshot.m_items["textBox"].insert( sheet + "|" + utf8( box->GetText() ) + "|"
                                                + pointText( box->GetStart() ) + "|" + pointText( box->GetEnd() ) );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHAPE_T ) )
        {
            SCH_SHAPE* shape = static_cast<SCH_SHAPE*>( item );
            VECTOR2I   start = shape->GetStart();
            VECTOR2I   end = shape->GetEnd();

            // A rectangle is the same rectangle whichever two opposite corners state it
            if( shape->GetShape() == SHAPE_T::RECTANGLE )
            {
                start = VECTOR2I( std::min( shape->GetStart().x, shape->GetEnd().x ),
                                  std::min( shape->GetStart().y, shape->GetEnd().y ) );
                end = VECTOR2I( std::max( shape->GetStart().x, shape->GetEnd().x ),
                                std::max( shape->GetStart().y, shape->GetEnd().y ) );
            }

            snapshot.m_items["shape"].insert( sheet + "|" + std::to_string( static_cast<int>( shape->GetShape() ) )
                                              + "|" + pointText( start ) + "|" + pointText( end ) );
        }
    }

    return snapshot;
}


/// Only these differences are known losses of the writer or the reader, each with its reason
const std::map<std::string, std::string> KNOWN_LOSSES = {
    // Altium's port is one record for both: a global label is written as a port, which the importer makes a global
    // label on a project's top-level sheets and a hierarchical label on a sheet below a sheet symbol
    { "label.kind", "global and hierarchical labels are both Altium ports" },

    // The importer decides which end of a port is its anchor, and which way it reads, by the wire that ends on it; a
    // port with no wire has no side to keep
    { "label.port", "an unconnected port reads back from its other end" },

    // A net label the importer made global (it joins the sheets of a flat project) is written as a port; the importer
    // gives a port on the middle of a wire a junction and splits the wire there, as it would for any port
    { "junction", "a global label on a wire's middle is a port, which the importer puts a junction at" },
    { "wire", "the wire a port's junction splits" },

    // A curve on a sheet is a Bezier record; the importer draws it as line segments, and draws an ellipse of four
    // Beziers the same way
    { "shape", "the importer draws a sheet's Bezier curves as line segments" },
    { "graphicLine", "the line segments of a sheet's Bezier curves" },

    // A project's documents are numbered by their order in the project, which the writer chooses
    { "sheet.pageNumber", "the importer numbers a project's top-level sheets by their place in the project" },

    // A group bus is written as a signal harness, which the importer draws with buses, entries and labels of its own.
    // Only a design with harnesses has these counted here, and its netlist is compared as any other
    { "harness.bus", "the buses the importer draws for a signal harness" },
    { "harness.busEntry", "the bus entries the importer draws for a signal harness" },
    { "harness.label.local", "the labels the importer names a signal harness's buses with" },
};

/// The test data whose nets are named otherwise, and joined otherwise, once written: its signal harnesses are read as
/// buses with aliases made from the harness's entries, and nothing is written for an alias
const std::set<std::string> NETLISTS_KNOWN_TO_DIFFER = { "3_mpcie.SchDoc" };


/// KICTIUM_SCHDOC_VERBOSE=1 prints every difference in full: for the repository's own files, never for private ones
bool isVerbose()
{
    return std::getenv( "KICTIUM_SCHDOC_VERBOSE" ) != nullptr;
}


void compareSnapshots( const SNAPSHOT& aBefore, const SNAPSHOT& aAfter, SCH_COMPARISON& aResult )
{
    aResult.m_sheets += aBefore.m_sheets;
    aResult.m_components += aBefore.m_components;
    aResult.m_wires += aBefore.m_wires;
    aResult.m_labels += aBefore.m_labels;

    for( const auto& [category, before] : aBefore.m_facts )
    {
        auto afterCategory = aAfter.m_facts.find( category );

        for( const auto& [key, value] : before )
        {
            if( afterCategory == aAfter.m_facts.end() )
            {
                aResult.Differ( category + ".missing" );
                continue;
            }

            auto found = afterCategory->second.find( key );

            if( found == afterCategory->second.end() )
            {
                aResult.Differ( category + ".missing" );

                if( isVerbose() )
                    std::cout << "  " << category << " missing " << key << std::endl;
            }
            else if( found->second != value )
            {
                aResult.Differ( category );

                if( isVerbose() )
                    std::cout << "  " << category << " " << key << "\n    before " << value << "\n    after  "
                              << found->second << std::endl;
            }
        }

        if( afterCategory != aAfter.m_facts.end() )
        {
            for( const auto& [key, value] : afterCategory->second )
            {
                if( !before.count( key ) )
                {
                    aResult.Differ( category + ".extra" );

                    if( isVerbose() )
                        std::cout << "  " << category << " extra " << key << std::endl;
                }
            }
        }
    }

    for( const auto& [category, after] : aAfter.m_facts )
    {
        if( !aBefore.m_facts.count( category ) )
            aResult.Differ( category + ".extra", static_cast<int>( after.size() ) );
    }

    std::set<std::string> categories;

    for( const auto& [category, items] : aBefore.m_items )
        categories.insert( category );

    for( const auto& [category, items] : aAfter.m_items )
        categories.insert( category );

    for( const std::string& category : categories )
    {
        static const std::multiset<std::string> none;

        auto                              beforeIt = aBefore.m_items.find( category );
        auto                              afterIt = aAfter.m_items.find( category );
        const std::multiset<std::string>& before = beforeIt == aBefore.m_items.end() ? none : beforeIt->second;
        const std::multiset<std::string>& after = afterIt == aAfter.m_items.end() ? none : afterIt->second;

        std::multiset<std::string> onlyBefore;
        std::multiset<std::string> onlyAfter;
        std::set_difference( before.begin(), before.end(), after.begin(), after.end(),
                             std::inserter( onlyBefore, onlyBefore.end() ) );
        std::set_difference( after.begin(), after.end(), before.begin(), before.end(),
                             std::inserter( onlyAfter, onlyAfter.end() ) );

        if( isVerbose() )
        {
            for( const std::string& item : onlyBefore )
                std::cout << "  " << category << " lost  " << item << std::endl;

            for( const std::string& item : onlyAfter )
                std::cout << "  " << category << " extra " << item << std::endl;
        }

        if( !onlyBefore.empty() )
            aResult.Differ( category + ".lost", static_cast<int>( onlyBefore.size() ) );

        if( !onlyAfter.empty() )
            aResult.Differ( category + ".extra", static_cast<int>( onlyAfter.size() ) );
    }

    // The netlist: the pins the schematic had, joined as they were joined. The names of nets are compared too, except
    // those the importer makes from a symbol's identity, which a written file cannot keep
    aResult.m_pinsOnNets += static_cast<int>( aBefore.m_pinNets.size() );

    auto isMade = []( const std::string& aNet )
    {
        // "unconnected-(R?-1a2b3c4d-Pad1)", "Net-(C?-1a2b3c4d-Pad2)": made from a symbol with no designator and the
        // symbol's identity, which a written file does not keep
        return ( aNet.rfind( "unconnected-(", 0 ) == 0 || aNet.rfind( "Net-(", 0 ) == 0 )
               && aNet.find( "?-" ) != std::string::npos;
    };

    auto groups = []( const std::map<std::string, std::string>& aPinNets )
    {
        std::map<std::string, std::set<std::string>> byNet;

        for( const auto& [pin, net] : aPinNets )
            byNet[net].insert( pin );

        std::set<std::set<std::string>> partition;

        for( const auto& [net, pins] : byNet )
            partition.insert( pins );

        return partition;
    };

    std::set<std::string> netNames;
    int                   netlistDifferences = 0;

    for( const auto& [pin, net] : aBefore.m_pinNets )
    {
        netNames.insert( net );

        auto found = aAfter.m_pinNets.find( pin );

        if( found == aAfter.m_pinNets.end() )
        {
            aResult.Differ( "netlist.pinMissing" );
            netlistDifferences++;

            if( isVerbose() )
                std::cout << "  pin missing " << pin << " on " << net << std::endl;
        }
        else if( found->second != net && !( isMade( net ) && isMade( found->second ) ) )
        {
            aResult.Differ( "netlist.netName" );

            if( isVerbose() )
                std::cout << "  pin " << pin << " on " << net << " then " << found->second << std::endl;
        }
    }

    for( const auto& [pin, net] : aAfter.m_pinNets )
    {
        if( !aBefore.m_pinNets.count( pin ) )
        {
            aResult.Differ( "netlist.pinExtra" );
            netlistDifferences++;
        }
    }

    if( groups( aBefore.m_pinNets ) != groups( aAfter.m_pinNets ) )
    {
        aResult.Differ( "netlist.joinsDiffer" );
        netlistDifferences++;
    }

    aResult.m_netsCompared += static_cast<int>( netNames.size() );

    if( netlistDifferences == 0 )
        aResult.m_netlistsEqual++;
    else
        aResult.m_netlistsDiffer++;
}


void report( const std::string& aLabel, const SCH_COMPARISON& aResult )
{
    std::ostringstream text;
    text << aLabel << ": " << aResult.m_files << " files, " << aResult.m_sheets << " sheets, " << aResult.m_components
         << " components, " << aResult.m_wires << " wires, " << aResult.m_labels << " labels, " << aResult.m_pinsOnNets
         << " pins on " << aResult.m_netsCompared << " nets; netlists equal " << aResult.m_netlistsEqual << ", differ "
         << aResult.m_netlistsDiffer << "; " << aResult.DifferenceCount() << " differences";

    for( const auto& [kind, count] : aResult.m_differences )
        text << "\n    " << kind << " x" << count;

    std::cout << text.str() << std::endl;
}


/// The synthetic design loses nothing but what the labels' kinds say
void checkNothingLost( const SCH_COMPARISON& aResult )
{
    for( const auto& [kind, count] : aResult.m_differences )
        BOOST_CHECK_MESSAGE( false, "difference " << kind << " x" << count );

    BOOST_CHECK_EQUAL( aResult.m_netlistsDiffer, 0 );
}


struct SCHDOC_FIXTURE
{
    SCHDOC_FIXTURE() :
            m_loadInfoScope( &NULL_REPORTER::GetInstance() )
    {
    }

    /// Altium's project text read for the documents it lists
    static std::vector<wxString> documentsOf( const wxString& aProjectFile )
    {
        wxFileConfig config( wxEmptyString, wxEmptyString, wxEmptyString, aProjectFile,
                             wxCONFIG_USE_NO_ESCAPE_CHARACTERS );

        std::vector<std::pair<long, wxString>> found;
        wxString                               group;
        long                                   index;

        for( bool more = config.GetFirstGroup( group, index ); more; more = config.GetNextGroup( group, index ) )
        {
            long number;

            if( !group.StartsWith( wxS( "Document" ) ) || !group.Mid( 8 ).ToLong( &number ) )
                continue;

            wxFileName path( config.Read( group + wxS( "/DocumentPath" ), wxEmptyString ), wxPATH_WIN );
            path.MakeAbsolute( wxFileName( aProjectFile ).GetPath() );

            if( !path.GetExt().CmpNoCase( wxS( "SchDoc" ) ) )
                found.push_back( { number, path.GetFullPath() } );
        }

        std::sort( found.begin(), found.end() );

        std::vector<wxString> files;

        for( const auto& [number, path] : found )
            files.push_back( path );

        return files;
    }

    /// Read the schematic of one document, or the documents of a project
    std::unique_ptr<SCHEMATIC> load( const wxString& aFile, SETTINGS_MANAGER& aSettings, bool aIsProject )
    {
        aSettings.LoadProject( "" );

        auto schematic = std::make_unique<SCHEMATIC>( nullptr );
        schematic->SetProject( &aSettings.Prj() );
        schematic->Reset();

        SCH_IO_ALTIUM reader;

        if( aIsProject )
        {
            std::map<std::string, UTF8> properties;
            properties["project_file"] = aFile.ToStdString();

            int index = 0;

            for( const wxString& document : documentsOf( aFile ) )
                properties["sch" + std::to_string( index++ )] = document.ToStdString();

            // as the program's import does
            wxFileName annotation( aFile );
            annotation.SetExt( wxS( "Annotation" ) );

            if( annotation.FileExists() )
                properties["annotation_file"] = annotation.GetFullPath().ToStdString();

            reader.LoadSchematicFile( wxEmptyString, schematic.get(), nullptr, &properties );
        }
        else
        {
            reader.LoadSchematicFile( aFile, schematic.get() );
        }

        // as the program does on opening a schematic: the writer asks it for nets
        schematic->RebuildConnectivity();

        return schematic;
    }

    /// Read, write, read back and compare
    SCH_COMPARISON roundTrip( const wxString& aFile, bool aIsProject,
                              const ALTIUM_SCHDOC_WRITER::OPTIONS& aOptions = {},
                              ALTIUM_SCHDOC_WRITER::OMISSIONS*     aOmissions = nullptr )
    {
        SCH_COMPARISON result;
        result.m_files = 1;

        SETTINGS_MANAGER           firstSettings;
        std::unique_ptr<SCHEMATIC> first = load( aFile, firstSettings, aIsProject );
        SNAPSHOT                   before = takeSnapshot( *first );

        wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc" ) );
        wxRemoveFile( directory );
        wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

        wxFileName root( directory, wxS( "written.SchDoc" ) );

        // A project's top-level sheets are written one project at a time: each is a root of its own
        std::vector<SCH_SHEET*> roots;

        for( SCH_SHEET* sheet : first->GetTopLevelSheets() )
            roots.push_back( sheet );

        std::vector<wxString> documents;
        bool                  hasHarnesses = false;

        for( size_t i = 0; i < roots.size(); i++ )
        {
            // A top-level sheet is named after its document, and its nets after the sheet
            wxFileName target( directory, wxFileName( roots[i]->GetFileName() ).GetName() + wxS( ".SchDoc" ) );

            if( !aIsProject )
                target.SetName( wxS( "top0" ) );

            std::vector<wxString> written =
                    ALTIUM_SCHDOC_WRITER( aOptions )
                            .WriteHierarchy( target.GetFullPath(), roots[i], *first, aOmissions );

            for( const wxString& file : written )
            {
                if( !wxFileName( file ).GetExt().CmpNoCase( wxS( "SchDoc" ) ) )
                    documents.push_back( file );

                hasHarnesses = hasHarnesses || !wxFileName( file ).GetExt().CmpNoCase( wxS( "Harness" ) );
            }

            // One project file for all roots: the first is kept and the others' documents added to it
            if( i > 0 )
                wxRemoveFile( wxFileName( target.GetFullPath() ).GetPath() + wxFileName::GetPathSeparator()
                              + target.GetName() + wxS( ".PrjPcb" ) );
        }

        wxFileName  project( directory, wxS( "written.PrjPcb" ) );
        std::string text;

        {
            std::vector<wxString> names;

            for( const wxString& document : documents )
                names.push_back( wxFileName( document ).GetFullName() );

            text = ALTIUM_SCHDOC_WRITER::ProjectText( names );
        }

        wxFFile projectFile( project.GetFullPath(), wxS( "wb" ) );
        projectFile.Write( text.data(), text.size() );
        projectFile.Close();

        SETTINGS_MANAGER           secondSettings;
        std::unique_ptr<SCHEMATIC> second =
                load( aIsProject ? project.GetFullPath() : wxFileName( directory, wxS( "top0.SchDoc" ) ).GetFullPath(),
                      secondSettings, aIsProject );
        SNAPSHOT after = takeSnapshot( *second );

        // KICTIUM_SCHDOC_KEEP=<directory> keeps the files written, to look at them
        if( const char* keep = std::getenv( "KICTIUM_SCHDOC_KEEP" ) )
        {
            wxString target = wxString::FromUTF8( keep ) + wxS( "/" ) + wxFileName( directory ).GetName();
            wxFileName::Mkdir( target, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

            wxArrayString written;
            wxDir::GetAllFiles( directory, &written, wxEmptyString, wxDIR_FILES );

            for( const wxString& file : written )
                wxCopyFile( file, target + wxS( "/" ) + wxFileName( file ).GetFullName() );
        }

        wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );

        compareSnapshots( before, after, result );

        // A group bus comes back drawn as the importer draws a signal harness, not as it was drawn
        if( hasHarnesses )
            result.MarkAsHarness( { "bus.", "busEntry.", "label.local." } );

        // These two designs have power objects on a sheet whose port is on their net: Altium keeps such a name to its
        // sheet, and the import joins it over all of them. The export writes what the import made, and joins it in
        // Altium by sheet entries, which come back as sheet pins. altium_net_case_harness is a copy of issue16903 with
        // names that differ in case
        if( aFile.Contains( wxS( "issue16903" ) ) || aFile.Contains( wxS( "issue19" ) )
            || aFile.Contains( wxS( "altium_net_case_harness" ) ) )
        {
            result.m_differences.erase( "sheetSymbol.pins" );
            result.m_differences.erase( "power.extra" );
        }

        return result;
    }

    /// Write a schematic that is already built, read it back and compare the two
    SCH_COMPARISON roundTripBuilt( SCHEMATIC& aSchematic, const wxString& aDirectory,
                                   const ALTIUM_SCHDOC_WRITER::OPTIONS& aOptions = {} )
    {
        SCH_COMPARISON result;
        result.m_files = 1;

        SNAPSHOT before = takeSnapshot( aSchematic );

        wxFileName root( aDirectory, wxS( "synthetic.SchDoc" ) );
        ALTIUM_SCHDOC_WRITER( aOptions )
                .WriteHierarchy( root.GetFullPath(), aSchematic.GetTopLevelSheets()[0], aSchematic );

        // The project the writer made, read as an import reads a project
        wxFileName project( root );
        project.SetExt( wxS( "PrjPcb" ) );

        SETTINGS_MANAGER           settings;
        std::unique_ptr<SCHEMATIC> second = load( project.GetFullPath(), settings, true );
        SNAPSHOT                   after = takeSnapshot( *second );

        compareSnapshots( before, after, result );
        return result;
    }

    LOAD_INFO_REPORTER_SCOPE m_loadInfoScope;
};


/// The design's two global labels of one name, on wires apart, are written as two ports with a net label on each wire,
/// as Altium joins ports to nothing by name alone: they come back as local labels beside the ports' (#1241)
void takeJoinLabels( SCH_COMPARISON& aResult )
{
    for( const char* kind : { "label.local.extra", "label.kind.extra" } )
    {
        BOOST_CHECK_EQUAL( aResult.m_differences[kind], 2 );
        aResult.m_differences.erase( kind );
    }
}


/// Builds the synthetic design: one of every element the writer carries, in a hierarchy of three sheets
class SYNTHETIC_DESIGN
{
public:
    static constexpr int GRID = 12700; // 50 mil

    SYNTHETIC_DESIGN( SETTINGS_MANAGER& aSettings, const wxString& aDirectory )
    {
        aSettings.LoadProject( "" );
        m_schematic = std::make_unique<SCHEMATIC>( nullptr );
        m_schematic->SetProject( &aSettings.Prj() );
        m_schematic->Reset();

        m_integratedCircuit = makeIntegratedCircuit();
        m_resistor = makeResistor();
        m_vcc = makePower( wxS( "VCC" ) );
        m_ground = makePower( wxS( "GND" ) );

        SCH_SHEET* root = m_schematic->GetTopLevelSheets()[0];
        root->GetScreen()->SetFileName( aDirectory + wxS( "/root.kicad_sch" ) );
        root->SetFileName( wxS( "root.kicad_sch" ) );

        SCH_SHEET_PATH rootPath;
        rootPath.push_back( root );

        SCH_SHEET* sub = makeSheet( root, wxS( "Sub" ), wxS( "sub.kicad_sch" ), aDirectory, VECTOR2I( 1524000, 838200 ),
                                    VECTOR2I( 254000, 190500 ) );
        SCH_SHEET_PATH subPath = rootPath;
        subPath.push_back( sub );

        SCH_SHEET*     leaf = makeSheet( sub, wxS( "Leaf" ), wxS( "leaf.kicad_sch" ), aDirectory,
                                         VECTOR2I( 1016000, 1016000 ), VECTOR2I( 254000, 127000 ) );
        SCH_SHEET_PATH leafPath = subPath;
        leafPath.push_back( leaf );

        rootPath.SetPageNumber( wxS( "1" ) );
        subPath.SetPageNumber( wxS( "2" ) );
        leafPath.SetPageNumber( wxS( "3" ) );

        fillRoot( root, rootPath, sub );
        fillSub( sub, subPath, leaf );
        fillLeaf( leaf, leafPath );

        m_schematic->RefreshHierarchy();
    }

    SCHEMATIC& Schematic() { return *m_schematic; }

private:
    static SCH_SHAPE* makeShape( SHAPE_T aKind, LIB_SYMBOL* aSymbol, int aUnit )
    {
        SCH_SHAPE* shape = new SCH_SHAPE( aKind, LAYER_DEVICE );
        shape->SetUnit( aUnit );
        shape->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID, KIGFX::COLOR4D( 0.5, 0, 0, 1 ) ) );
        aSymbol->AddDrawItem( shape, false );
        return shape;
    }

    static void addPin( LIB_SYMBOL* aSymbol, const wxString& aNumber, const wxString& aName, const VECTOR2I& aPosition,
                        PIN_ORIENTATION aOrientation, ELECTRICAL_PINTYPE aType, int aUnit,
                        GRAPHIC_PINSHAPE aShape = GRAPHIC_PINSHAPE::LINE )
    {
        SCH_PIN* pin = new SCH_PIN( aSymbol );
        pin->SetNumber( aNumber );
        pin->SetName( aName );
        pin->SetPosition( aPosition );
        pin->SetOrientation( aOrientation );
        pin->SetType( aType );
        pin->SetShape( aShape );
        pin->SetLength( 2 * GRID );
        pin->SetUnit( aUnit );
        aSymbol->AddDrawItem( pin, false );
    }

    static std::unique_ptr<LIB_SYMBOL> makeIntegratedCircuit()
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "IC" ) );
        symbol->SetUnitCount( 2, true );
        symbol->SetDescription( wxS( "A two unit part" ) );
        symbol->GetReferenceField().SetText( wxS( "U" ) );
        symbol->GetValueField().SetText( wxS( "IC" ) );
        symbol->GetFootprintField().SetText( wxS( "Package:SOIC-8" ) );
        symbol->GetDatasheetField().SetText( wxS( "http://example.invalid/ic.pdf" ) );

        SCH_FIELD* manufacturerPart = new SCH_FIELD( symbol.get(), FIELD_T::USER, wxS( "MPN" ) );
        manufacturerPart->SetText( wxS( "X-1" ) );
        symbol->AddField( manufacturerPart );

        addPin( symbol.get(), wxS( "1" ), wxS( "IN" ), VECTOR2I( -5 * GRID, -GRID ), PIN_ORIENTATION::PIN_RIGHT,
                ELECTRICAL_PINTYPE::PT_INPUT, 1 );
        addPin( symbol.get(), wxS( "2" ), wxS( "~{OUT}" ), VECTOR2I( -5 * GRID, GRID ), PIN_ORIENTATION::PIN_RIGHT,
                ELECTRICAL_PINTYPE::PT_OUTPUT, 1, GRAPHIC_PINSHAPE::INVERTED );
        addPin( symbol.get(), wxS( "3" ), wxS( "IO" ), VECTOR2I( 5 * GRID, -GRID ), PIN_ORIENTATION::PIN_LEFT,
                ELECTRICAL_PINTYPE::PT_BIDI, 1 );
        addPin( symbol.get(), wxS( "4" ), wxS( "PASS" ), VECTOR2I( 5 * GRID, GRID ), PIN_ORIENTATION::PIN_LEFT,
                ELECTRICAL_PINTYPE::PT_PASSIVE, 1 );
        addPin( symbol.get(), wxS( "5" ), wxS( "VDD" ), VECTOR2I( 0, -5 * GRID ), PIN_ORIENTATION::PIN_DOWN,
                ELECTRICAL_PINTYPE::PT_POWER_IN, 2 );
        addPin( symbol.get(), wxS( "6" ), wxS( "VSS" ), VECTOR2I( 0, 5 * GRID ), PIN_ORIENTATION::PIN_UP,
                ELECTRICAL_PINTYPE::PT_POWER_IN, 2 );

        SCH_SHAPE* body = makeShape( SHAPE_T::RECTANGLE, symbol.get(), 1 );
        body->SetPosition( VECTOR2I( -3 * GRID, -3 * GRID ) );
        body->SetEnd( VECTOR2I( 3 * GRID, 3 * GRID ) );

        SCH_SHAPE* body2 = makeShape( SHAPE_T::RECTANGLE, symbol.get(), 2 );
        body2->SetPosition( VECTOR2I( -3 * GRID, -3 * GRID ) );
        body2->SetEnd( VECTOR2I( 3 * GRID, 3 * GRID ) );

        SCH_SHAPE* circle = makeShape( SHAPE_T::CIRCLE, symbol.get(), 1 );
        circle->SetPosition( VECTOR2I( 0, 0 ) );
        circle->SetEnd( VECTOR2I( GRID, 0 ) );

        SCH_SHAPE* arc = makeShape( SHAPE_T::ARC, symbol.get(), 1 );
        arc->SetArcGeometry( VECTOR2I( 2 * GRID, 0 ), VECTOR2I( 0, -2 * GRID ), VECTOR2I( -2 * GRID, 0 ) );

        SCH_SHAPE* polyline = makeShape( SHAPE_T::POLY, symbol.get(), 0 );
        polyline->AddPoint( VECTOR2I( -3 * GRID, 4 * GRID ) );
        polyline->AddPoint( VECTOR2I( 0, 3 * GRID ) );
        polyline->AddPoint( VECTOR2I( 3 * GRID, 4 * GRID ) );

        SCH_TEXT* text = new SCH_TEXT( VECTOR2I( -2 * GRID, 2 * GRID ), wxS( "IC" ), LAYER_DEVICE );
        text->SetUnit( 1 );
        symbol->AddDrawItem( text, false );

        return symbol;
    }

    static std::unique_ptr<LIB_SYMBOL> makeResistor()
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "R" ) );
        symbol->GetReferenceField().SetText( wxS( "R" ) );
        symbol->GetValueField().SetText( wxS( "R" ) );

        addPin( symbol.get(), wxS( "1" ), wxS( "~" ), VECTOR2I( 0, -4 * GRID ), PIN_ORIENTATION::PIN_DOWN,
                ELECTRICAL_PINTYPE::PT_PASSIVE, 0 );
        addPin( symbol.get(), wxS( "2" ), wxS( "~" ), VECTOR2I( 0, 4 * GRID ), PIN_ORIENTATION::PIN_UP,
                ELECTRICAL_PINTYPE::PT_PASSIVE, 0 );

        SCH_SHAPE* body = makeShape( SHAPE_T::RECTANGLE, symbol.get(), 0 );
        body->SetPosition( VECTOR2I( -GRID, -2 * GRID ) );
        body->SetEnd( VECTOR2I( GRID, 2 * GRID ) );

        return symbol;
    }

    static std::unique_ptr<LIB_SYMBOL> makePower( const wxString& aName )
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( aName );
        symbol->SetGlobalPower();
        symbol->GetReferenceField().SetText( wxS( "#PWR" ) );
        symbol->GetReferenceField().SetVisible( false );
        symbol->GetValueField().SetText( aName );

        SCH_PIN* pin = new SCH_PIN( symbol.get() );
        pin->SetNumber( wxS( "1" ) );
        pin->SetName( aName );
        pin->SetPosition( VECTOR2I( 0, 0 ) );
        pin->SetOrientation( PIN_ORIENTATION::PIN_UP );
        pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_IN );
        pin->SetLength( 0 );
        pin->SetVisible( false );
        symbol->AddDrawItem( pin, false );

        return symbol;
    }

    SCH_SHEET* makeSheet( SCH_SHEET* aParent, const wxString& aName, const wxString& aFile, const wxString& aDirectory,
                          const VECTOR2I& aPosition, const VECTOR2I& aSize )
    {
        SCH_SHEET*  sheet = new SCH_SHEET( aParent, aPosition, aSize );
        SCH_SCREEN* screen = new SCH_SCREEN( m_schematic.get() );
        sheet->SetScreen( screen );
        sheet->GetField( FIELD_T::SHEET_NAME )->SetText( aName );
        sheet->GetField( FIELD_T::SHEET_FILENAME )->SetText( aFile );
        screen->SetFileName( aDirectory + wxS( "/" ) + aFile );
        aParent->GetScreen()->Append( sheet );
        return sheet;
    }

    SCH_SYMBOL* place( SCH_SCREEN* aScreen, const SCH_SHEET_PATH& aPath, LIB_SYMBOL& aLibrary,
                       const wxString& aReference, int aUnit, const VECTOR2I& aPosition,
                       int aOrientation = SYM_ORIENT_0 )
    {
        LIB_ID      libId( wxS( "synthetic" ), aLibrary.GetName() );
        SCH_SYMBOL* symbol = new SCH_SYMBOL( aLibrary, libId, &aPath, aUnit );
        symbol->SetPosition( aPosition );
        symbol->SetOrientation( aOrientation );
        symbol->SetRef( &aPath, aReference );
        symbol->SetUnit( aUnit );
        aScreen->Append( symbol );
        return symbol;
    }

    static VECTOR2I pinAt( SCH_SYMBOL* aSymbol, const SCH_SHEET_PATH& aPath, const wxString& aNumber )
    {
        for( SCH_PIN* pin : aSymbol->GetPins( &aPath ) )
        {
            if( pin->GetNumber() == aNumber )
                return pin->GetPosition();
        }

        BOOST_FAIL( "no pin " << aNumber );
        return {};
    }

    static void wire( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        SCH_LINE* line = new SCH_LINE( aStart, LAYER_WIRE );
        line->SetEndPoint( aEnd );
        aScreen->Append( line );
    }

    static void label( SCH_SCREEN* aScreen, SCH_LABEL_BASE* aLabel, SPIN_STYLE aSpin, LABEL_FLAG_SHAPE aShape )
    {
        aLabel->SetSpinStyle( aSpin );
        aLabel->SetShape( aShape );
        aScreen->Append( aLabel );
    }

    void fillRoot( SCH_SHEET* aRoot, const SCH_SHEET_PATH& aPath, SCH_SHEET* aSub )
    {
        SCH_SCREEN* screen = aRoot->GetScreen();

        TITLE_BLOCK titleBlock;
        titleBlock.SetTitle( wxS( "Synthetic" ) );
        titleBlock.SetRevision( wxS( "B" ) );
        titleBlock.SetCompany( wxS( "Example Co" ) );
        titleBlock.SetDate( wxS( "2026-11-30" ) );
        screen->SetTitleBlock( titleBlock );

        SCH_SYMBOL* ic1 = place( screen, aPath, *m_integratedCircuit, wxS( "U1" ), 1, VECTOR2I( 1016000, 889000 ) );
        SCH_SYMBOL* ic2 = place( screen, aPath, *m_integratedCircuit, wxS( "U1" ), 2, VECTOR2I( 1016000, 1397000 ) );
        SCH_SYMBOL* r1 = place( screen, aPath, *m_resistor, wxS( "R1" ), 1, VECTOR2I( 508000, 889000 ), SYM_ORIENT_90 );
        SCH_SYMBOL* r2 = place( screen, aPath, *m_resistor, wxS( "R2" ), 1, VECTOR2I( 381000, 1397000 ),
                                SYM_ORIENT_270 + SYM_MIRROR_Y );
        SCH_SYMBOL* r3 = place( screen, aPath, *m_resistor, wxS( "R3" ), 1, VECTOR2I( 1905000, 508000 ) );

        ic1->GetField( FIELD_T::VALUE )->SetText( wxS( "IC-A" ) );

        VECTOR2I u1In = pinAt( ic1, aPath, wxS( "1" ) );
        VECTOR2I u1Out = pinAt( ic1, aPath, wxS( "2" ) );
        VECTOR2I u1Io = pinAt( ic1, aPath, wxS( "3" ) );
        VECTOR2I u1Pass = pinAt( ic1, aPath, wxS( "4" ) );
        VECTOR2I u1Vdd = pinAt( ic2, aPath, wxS( "5" ) );
        VECTOR2I u1Vss = pinAt( ic2, aPath, wxS( "6" ) );

        // R1 across the input, with a junction where a stub leaves the run, and a local label
        VECTOR2I r1Left = pinAt( r1, aPath, wxS( "1" ) );
        VECTOR2I r1Right = pinAt( r1, aPath, wxS( "2" ) );
        wire( screen, r1Right, VECTOR2I( u1In.x, r1Right.y ) );
        wire( screen, VECTOR2I( u1In.x, r1Right.y ), u1In );
        wire( screen, VECTOR2I( r1Right.x + 4 * GRID, r1Right.y ),
              VECTOR2I( r1Right.x + 4 * GRID, r1Right.y - 4 * GRID ) );
        screen->Append( new SCH_JUNCTION( VECTOR2I( r1Right.x + 4 * GRID, r1Right.y ) ) );
        label( screen, new SCH_LABEL( VECTOR2I( r1Right.x + 4 * GRID, r1Right.y - 4 * GRID ), wxS( "SIG" ) ),
               SPIN_STYLE::UP, LABEL_FLAG_SHAPE::L_UNSPECIFIED );
        label( screen, new SCH_LABEL( r1Left, wxS( "SIG" ) ), SPIN_STYLE::LEFT, LABEL_FLAG_SHAPE::L_UNSPECIFIED );

        // The inverted output leaves through a global label, as does R3
        wire( screen, u1Out, VECTOR2I( u1Out.x - 2 * GRID, u1Out.y ) );
        label( screen, new SCH_GLOBALLABEL( VECTOR2I( u1Out.x - 2 * GRID, u1Out.y ), wxS( "GLOBAL1" ) ),
               SPIN_STYLE::LEFT, LABEL_FLAG_SHAPE::L_OUTPUT );
        VECTOR2I r3Top = pinAt( r3, aPath, wxS( "1" ) );
        label( screen, new SCH_GLOBALLABEL( r3Top, wxS( "GLOBAL1" ) ), SPIN_STYLE::RIGHT, LABEL_FLAG_SHAPE::L_INPUT );

        // The bidirectional pin goes to the sub sheet; a no-connect marks the passive one
        wire( screen, u1Io, VECTOR2I( 1524000, u1Io.y ) );
        screen->Append( new SCH_NO_CONNECT( u1Pass ) );

        // Supplies: VCC on the second unit's top pin, ground on its bottom
        wire( screen, u1Vdd, VECTOR2I( u1Vdd.x, u1Vdd.y - 2 * GRID ) );
        place( screen, aPath, *m_vcc, wxS( "#PWR01" ), 1, VECTOR2I( u1Vdd.x, u1Vdd.y - 2 * GRID ) );
        wire( screen, u1Vss, VECTOR2I( u1Vss.x, u1Vss.y + 2 * GRID ) );
        place( screen, aPath, *m_ground, wxS( "#PWR02" ), 1, VECTOR2I( u1Vss.x, u1Vss.y + 2 * GRID ), SYM_ORIENT_180 );

        // R2 on a bus member
        VECTOR2I  r2Top = pinAt( r2, aPath, wxS( "1" ) );
        SCH_LINE* bus = new SCH_LINE( VECTOR2I( 127000, 1143000 ), LAYER_BUS );
        bus->SetEndPoint( VECTOR2I( 635000, 1143000 ) );
        screen->Append( bus );
        label( screen, new SCH_LABEL( VECTOR2I( 127000, 1143000 ), wxS( "D[0..1]" ) ), SPIN_STYLE::UP,
               LABEL_FLAG_SHAPE::L_UNSPECIFIED );
        SCH_BUS_WIRE_ENTRY* entry = new SCH_BUS_WIRE_ENTRY( VECTOR2I( 254000, 1143000 ) );
        entry->SetSize( VECTOR2I( 2 * GRID, 2 * GRID ) );
        screen->Append( entry );
        wire( screen, VECTOR2I( 254000 + 2 * GRID, 1143000 + 2 * GRID ), VECTOR2I( r2Top.x, 1143000 + 2 * GRID ) );
        wire( screen, VECTOR2I( r2Top.x, 1143000 + 2 * GRID ), r2Top );
        label( screen, new SCH_LABEL( VECTOR2I( 254000 + 2 * GRID, 1143000 + 2 * GRID ), wxS( "D0" ) ),
               SPIN_STYLE::RIGHT, LABEL_FLAG_SHAPE::L_UNSPECIFIED );

        // Annotations
        SCH_TEXT* note = new SCH_TEXT( VECTOR2I( 127000, 254000 ), wxS( "A note" ) );
        screen->Append( note );

        SCH_TEXTBOX* box = new SCH_TEXTBOX( SCH_LAYER_ID::LAYER_NOTES );
        box->SetStart( VECTOR2I( 127000, 381000 ) );
        box->SetEnd( VECTOR2I( 635000, 508000 ) );
        box->SetText( wxS( "A text box\nof two lines" ) );
        screen->Append( box );

        SCH_SHAPE* frame = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_NOTES );
        frame->SetPosition( VECTOR2I( 2286000, 254000 ) );
        frame->SetEnd( VECTOR2I( 2667000, 635000 ) );
        screen->Append( frame );

        SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_NOTES );
        circle->SetPosition( VECTOR2I( 2540000, 889000 ) );
        circle->SetEnd( VECTOR2I( 2540000 + 127000, 889000 ) );
        screen->Append( circle );

        SCH_LINE* graphicLine = new SCH_LINE( VECTOR2I( 2286000, 1016000 ), LAYER_NOTES );
        graphicLine->SetEndPoint( VECTOR2I( 2667000, 1143000 ) );
        screen->Append( graphicLine );

        // The sub sheet: IN comes from U1's bidirectional pin, OUT leaves to a label
        SCH_SHEET_PIN* in = new SCH_SHEET_PIN( aSub, VECTOR2I( 1524000, u1Io.y ), wxS( "IN" ) );
        in->SetSide( SHEET_SIDE::LEFT );
        in->SetShape( LABEL_FLAG_SHAPE::L_INPUT );
        aSub->AddPin( in );

        VECTOR2I       outPosition( 1524000 + 254000, u1Io.y - 12700 * 2 );
        SCH_SHEET_PIN* out = new SCH_SHEET_PIN( aSub, outPosition, wxS( "OUT" ) );
        out->SetSide( SHEET_SIDE::RIGHT );
        out->SetShape( LABEL_FLAG_SHAPE::L_OUTPUT );
        aSub->AddPin( out );

        wire( screen, outPosition, VECTOR2I( outPosition.x + 4 * GRID, outPosition.y ) );
        label( screen, new SCH_LABEL( VECTOR2I( outPosition.x + 4 * GRID, outPosition.y ), wxS( "FROM_SUB" ) ),
               SPIN_STYLE::RIGHT, LABEL_FLAG_SHAPE::L_UNSPECIFIED );
    }

    void fillSub( SCH_SHEET* aSub, const SCH_SHEET_PATH& aPath, SCH_SHEET* aLeaf )
    {
        SCH_SCREEN* screen = aSub->GetScreen();

        SCH_SYMBOL* r4 = place( screen, aPath, *m_resistor, wxS( "R4" ), 1, VECTOR2I( 508000, 508000 ) );
        VECTOR2I    top = pinAt( r4, aPath, wxS( "1" ) );
        VECTOR2I    bottom = pinAt( r4, aPath, wxS( "2" ) );

        label( screen, new SCH_HIERLABEL( VECTOR2I( top.x, top.y - 2 * GRID ), wxS( "IN" ) ), SPIN_STYLE::UP,
               LABEL_FLAG_SHAPE::L_INPUT );
        wire( screen, VECTOR2I( top.x, top.y - 2 * GRID ), top );
        label( screen, new SCH_HIERLABEL( VECTOR2I( bottom.x, bottom.y + 2 * GRID ), wxS( "OUT" ) ), SPIN_STYLE::BOTTOM,
               LABEL_FLAG_SHAPE::L_OUTPUT );
        wire( screen, bottom, VECTOR2I( bottom.x, bottom.y + 2 * GRID ) );

        // The leaf's pin X is the sub sheet's IN
        SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( aLeaf, VECTOR2I( 1016000, 1016000 + 63500 ), wxS( "X" ) );
        pin->SetSide( SHEET_SIDE::LEFT );
        pin->SetShape( LABEL_FLAG_SHAPE::L_BIDI );
        aLeaf->AddPin( pin );

        VECTOR2I inLabel( top.x, top.y - 2 * GRID );
        wire( screen, inLabel, VECTOR2I( 203200, inLabel.y ) );
        wire( screen, VECTOR2I( 203200, inLabel.y ), VECTOR2I( 203200, pin->GetPosition().y ) );
        wire( screen, VECTOR2I( 203200, pin->GetPosition().y ), pin->GetPosition() );
        screen->Append( new SCH_JUNCTION( inLabel ) );
    }

    void fillLeaf( SCH_SHEET* aLeaf, const SCH_SHEET_PATH& aPath )
    {
        SCH_SCREEN* screen = aLeaf->GetScreen();

        SCH_SYMBOL* r5 = place( screen, aPath, *m_resistor, wxS( "R5" ), 1, VECTOR2I( 508000, 508000 ) );
        VECTOR2I    top = pinAt( r5, aPath, wxS( "1" ) );

        wire( screen, VECTOR2I( top.x, top.y - 2 * GRID ), top );
        label( screen, new SCH_HIERLABEL( VECTOR2I( top.x, top.y - 2 * GRID ), wxS( "X" ) ), SPIN_STYLE::UP,
               LABEL_FLAG_SHAPE::L_BIDI );
    }

    std::unique_ptr<SCHEMATIC>  m_schematic;
    std::unique_ptr<LIB_SYMBOL> m_integratedCircuit;
    std::unique_ptr<LIB_SYMBOL> m_resistor;
    std::unique_ptr<LIB_SYMBOL> m_vcc;
    std::unique_ptr<LIB_SYMBOL> m_ground;
};


/// Every project in \a aDirectory read together, then each document no project lists on its own; prints the totals
SCH_COMPARISON roundTripDirectory( SCHDOC_FIXTURE& aFixture, const wxString& aDirectory, const std::string& aLabel )
{
    wxArrayString projects;
    wxDir::GetAllFiles( aDirectory, &projects, wxS( "*.PrjPcb" ), wxDIR_FILES | wxDIR_DIRS );
    projects.Sort();

    wxArrayString documents;
    wxDir::GetAllFiles( aDirectory, &documents, wxS( "*.SchDoc" ), wxDIR_FILES | wxDIR_DIRS );
    documents.Sort();

    std::set<wxString> listed;

    SCH_COMPARISON                  total;
    int                             projectsRead = 0;
    int                             loneDocuments = 0;
    int                             unreadable = 0;
    int                             unwritable = 0;
    std::string                     countsByProject;
    ALTIUM_SCHDOC_WRITER::OMISSIONS omissions;

    for( const wxString& project : projects )
    {
        for( const wxString& document : SCHDOC_FIXTURE::documentsOf( project ) )
            listed.insert( wxFileName( document ).GetFullPath().Lower() );

        try
        {
            SCH_COMPARISON result = aFixture.roundTrip( project, true, {}, &omissions );
            projectsRead++;
            total.Add( result );
            countsByProject += std::to_string( projectsRead ) + ":" + std::to_string( result.DifferenceCount() ) + " ";
        }
        catch( const IO_ERROR& )
        {
            unreadable++;
        }
        catch( const std::exception& )
        {
            unwritable++;
        }
    }

    for( const wxString& document : documents )
    {
        if( listed.count( wxFileName( document ).GetFullPath().Lower() ) )
            continue;

        try
        {
            total.Add( aFixture.roundTrip( document, false, {}, &omissions ) );
            loneDocuments++;
        }
        catch( const IO_ERROR& )
        {
            unreadable++;
        }
        catch( const std::exception& )
        {
            unwritable++;
        }
    }

    std::cout << aLabel << ": " << projects.size() << " projects, " << projectsRead << " round-tripped, "
              << loneDocuments << " lone documents, " << unreadable << " not read, " << unwritable << " not written"
              << std::endl;
    std::cout << "differences per project: " << countsByProject << std::endl;
    report( aLabel + " total", total );

    for( const auto& [kind, count] : omissions )
        std::cout << "    omitted " << kind << " x" << count << std::endl;

    BOOST_CHECK_EQUAL( unwritable, 0 );
    BOOST_CHECK_EQUAL( unreadable, 0 );
    return total;
}

} // namespace


BOOST_FIXTURE_TEST_SUITE( AltiumSchDocWriter, SCHDOC_FIXTURE )


BOOST_AUTO_TEST_CASE( ProjectTextListsTheDocuments )
{
    std::string text = ALTIUM_SCHDOC_WRITER::ProjectText( { wxS( "a.SchDoc" ), wxS( "b.SchDoc" ) } );

    BOOST_CHECK( text.find( "[Document1]\r\nDocumentPath=a.SchDoc" ) != std::string::npos );
    BOOST_CHECK( text.find( "[Document2]\r\nDocumentPath=b.SchDoc" ) != std::string::npos );
    BOOST_CHECK( text.find( "[Design]" ) == 0 );
    // the hierarchical scope, whatever the sheets hold
    BOOST_CHECK( text.find( "\r\nHierarchyMode=2\r\n" ) != std::string::npos );

    // and nets named by their sheet path, as KiCad names them: Altium otherwise gives some nets of a design with
    // several sheets another net's name. A project of one sheet says the same
    BOOST_CHECK( text.find( "\r\nNameNetsHierarchically=1\r\n" ) != std::string::npos );
    BOOST_CHECK( ALTIUM_SCHDOC_WRITER::ProjectText( { wxS( "a.SchDoc" ) } ).find( "\r\nNameNetsHierarchically=1\r\n" )
                 != std::string::npos );
}


BOOST_AUTO_TEST_CASE( SyntheticSheetsWithEveryElementKind )
{
    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_syn" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    SETTINGS_MANAGER settings;
    SYNTHETIC_DESIGN design( settings, directory );

    SCH_COMPARISON result = roundTripBuilt( design.Schematic(), directory );
    report( "synthetic design", result );
    takeJoinLabels( result );

    // The files the writer made: one document per sheet and a project
    BOOST_CHECK( wxFileExists( directory + wxS( "/synthetic.SchDoc" ) ) );
    BOOST_CHECK( wxFileExists( directory + wxS( "/synthetic.PrjPcb" ) ) );
    BOOST_CHECK( wxFileExists( directory + wxS( "/sub.SchDoc" ) ) );
    BOOST_CHECK( wxFileExists( directory + wxS( "/leaf.SchDoc" ) ) );

    std::vector<wxString> listed = documentsOf( directory + wxS( "/synthetic.PrjPcb" ) );
    BOOST_CHECK_EQUAL( listed.size(), 3u );

    BOOST_CHECK_GT( result.m_components, 5 );
    BOOST_CHECK_GT( result.m_netsCompared, 4 );
    BOOST_CHECK_EQUAL( result.m_sheets, 3 );
    checkNothingLost( result );

    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
}


BOOST_AUTO_TEST_CASE( SyntheticSheetsWithANamedFont )
{
    // With a face named for the document's fonts the importer places text by the face's metrics, and the writer has
    // to undo them
    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_font" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    SETTINGS_MANAGER settings;
    SYNTHETIC_DESIGN design( settings, directory );

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_fontFace = wxS( "Times New Roman" );

    SCH_COMPARISON result = roundTripBuilt( design.Schematic(), directory, options );
    report( "synthetic design, font face named", result );
    takeJoinLabels( result );

    checkNothingLost( result );
    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
}


namespace
{

using SCHDOC_RECORD = std::map<wxString, wxString>;


/// The records of a document the writer made, in the order of the file: the header is the first
std::vector<SCHDOC_RECORD> recordsOf( const wxString& aFile )
{
    ALTIUM_COMPOUND_FILE            file( aFile );
    const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "FileHeader" } );
    BOOST_REQUIRE( entry );

    ALTIUM_BINARY_PARSER       reader( file, entry );
    std::vector<SCHDOC_RECORD> records;

    while( reader.GetRemainingBytes() > 0 )
        records.push_back( reader.ReadProperties() );

    return records;
}


wxString valueOf( const SCHDOC_RECORD& aRecord, const wxString& aKey )
{
    auto found = aRecord.find( aKey );
    return found == aRecord.end() ? wxString( wxS( "<none>" ) ) : found->second;
}


/// The records of a kind, in order
std::vector<SCHDOC_RECORD> recordsOfKind( const std::vector<SCHDOC_RECORD>& aRecords, int aKind )
{
    std::vector<SCHDOC_RECORD> found;

    for( const SCHDOC_RECORD& record : aRecords )
    {
        if( valueOf( record, wxS( "RECORD" ) ) == wxString::Format( wxS( "%d" ), aKind ) )
            found.push_back( record );
    }

    return found;
}


/// A synthetic design written to a directory of its own, whose files the test reads
struct WRITTEN_DESIGN
{
    explicit WRITTEN_DESIGN( const ALTIUM_SCHDOC_WRITER::OPTIONS& aOptions = {},
                             const wxString&                      aRootName = wxEmptyString,
                             std::function<void( SCHEMATIC& )>    aPrepare = nullptr )
    {
        m_directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_sheet" ) );
        wxRemoveFile( m_directory );
        wxFileName::Mkdir( m_directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

        m_design = std::make_unique<SYNTHETIC_DESIGN>( m_settings, m_directory );

        SCH_SHEET* root = m_design->Schematic().GetTopLevelSheets()[0];

        if( !aRootName.IsEmpty() )
            root->SetName( aRootName );

        if( aPrepare )
            aPrepare( m_design->Schematic() );

        m_written = ALTIUM_SCHDOC_WRITER( aOptions )
                            .WriteHierarchy( m_directory + wxS( "/synthetic.SchDoc" ), root, m_design->Schematic(),
                                             &m_omissions );
    }

    ~WRITTEN_DESIGN() { wxFileName::Rmdir( m_directory, wxPATH_RMDIR_RECURSIVE ); }

    std::vector<SCHDOC_RECORD> Records( const wxString& aName ) const
    {
        return recordsOf( m_directory + wxS( "/" ) + aName );
    }

    SCH_SCREEN& RootScreen() { return *m_design->Schematic().GetTopLevelSheets()[0]->GetScreen(); }

    SETTINGS_MANAGER                  m_settings;
    wxString                          m_directory;
    std::unique_ptr<SYNTHETIC_DESIGN> m_design;
    std::vector<wxString>             m_written;
    ALTIUM_SCHDOC_WRITER::OMISSIONS   m_omissions;
};


/// Place a symbol of one pin, \a aLibrary, as \a aReference on the schematic's first sheet
SCH_SYMBOL* placeOnePinSymbol( SCHEMATIC& aSchematic, const LIB_SYMBOL& aLibrary, const wxString& aReference,
                               const VECTOR2I& aPosition )
{
    SCH_SHEET_PATH path;
    path.push_back( aSchematic.GetTopLevelSheets()[0] );

    SCH_SYMBOL* symbol = new SCH_SYMBOL( aLibrary, LIB_ID( wxS( "synthetic" ), aLibrary.GetName() ), &path, 1 );
    symbol->SetPosition( aPosition );
    symbol->SetRef( &path, aReference );
    path.LastScreen()->Append( symbol );
    return symbol;
}


/// The values of \a aKey in the component records, by the component's library reference
std::map<wxString, wxString> componentValues( const std::vector<SCHDOC_RECORD>& aRecords, const wxString& aKey )
{
    std::map<wxString, wxString> values;

    for( const SCHDOC_RECORD& record : recordsOfKind( aRecords, 1 ) )
        values[valueOf( record, wxS( "LIBREFERENCE" ) )] = valueOf( record, aKey );

    return values;
}


/// The sheet's drawing sheet of an Altium border: two rectangles 200 mil apart, the names of two columns and two rows
/// between them, and a title block of a title and a border line, in a page of 297 by 210 mm
wxString altiumFramedDrawingSheet()
{
    return wxS( "(kicad_wks (version 20231118) (generator \"altium_import\")"
                "(setup(textsize 1.5 1.5)(linewidth 0)(textlinewidth 0)(left_margin 0)(right_margin 0)(top_margin 0)"
                "(bottom_margin 0))"
                "(rect(name \"\")(start 0 210 ltcorner)(end 297 0 ltcorner)(linewidth 0.042))"
                "(rect(name \"\")(start 5.08 204.92 ltcorner)(end 291.92 5.08 ltcorner)(linewidth 0.042))"
                "(tbtext \"1\"(name \"\")(pos 74 2.5 ltcorner)(font(size 1.8 1.8))(justify center))"
                "(tbtext \"2\"(name \"\")(pos 222 2.5 ltcorner)(font(size 1.8 1.8))(justify center))"
                "(tbtext \"A\"(name \"\")(pos 2.5 52 ltcorner)(font(size 1.8 1.8))(justify center))"
                "(tbtext \"B\"(name \"\")(pos 2.5 157 ltcorner)(font(size 1.8 1.8))(justify center))"
                "(line(name \"\")(start 148.5 0 ltcorner)(end 148.5 5.08 ltcorner)(linewidth 0.025))"
                "(line(name \"\")(start 150 150 ltcorner)(end 290 150 ltcorner)(linewidth 0.0254))"
                "(tbtext \"${TITLE}\"(name \"\")(pos 160 160 ltcorner)(font(size 2.5 2.5))(justify bottom))"
                "(tbtext \"${COMMENT1}\"(name \"\")(pos 160 170 ltcorner)(font(size 2.5 2.5))(justify bottom))"
                "(tbtext \"${COMPANY}\"(name \"\")(pos 160 180 ltcorner)(font(size 2.5 2.5))(justify bottom)))" );
}


/// Leaves the drawing sheet as it was found
struct DRAWING_SHEET_GUARD
{
    ~DRAWING_SHEET_GUARD() { DS_DATA_MODEL::GetTheInstance().SetEmptyLayout(); }
};

} // namespace


/// The sheet's border is Altium's own where the drawing sheet has Altium's frame, and its zones are said
BOOST_AUTO_TEST_CASE( SheetBorderIsAltiumsWhereTheFrameIsAltiums )
{
    DRAWING_SHEET_GUARD guard;
    DS_DATA_MODEL::GetTheInstance().SetPageLayout( altiumFramedDrawingSheet().utf8_str() );

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isDrawingSheetWritten = true;

    WRITTEN_DESIGN             written( options );
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );
    const SCHDOC_RECORD&       sheet = records[1];

    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "RECORD" ) ), wxS( "31" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "BORDERON" ) ), wxS( "T" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "CUSTOMXZONES" ) ), wxS( "2" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "CUSTOMYZONES" ) ), wxS( "2" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "CUSTOMMARGINWIDTH" ) ), wxS( "20" ) );

    // A page of 297 mm is none of Altium's standard sizes, so it is a custom one
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "SHEETSTYLE" ) ), wxS( "12" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "USECUSTOMSHEET" ) ), wxS( "T" ) );

    // The border's own items are not written again; the title block is, as the records of a template
    std::vector<SCHDOC_RECORD> templates = recordsOfKind( records, 39 );
    BOOST_REQUIRE_EQUAL( templates.size(), 1u );

    std::vector<SCHDOC_RECORD> labels = recordsOfKind( records, 4 );
    std::set<wxString>         texts;

    for( const SCHDOC_RECORD& label : labels )
    {
        if( valueOf( label, wxS( "OWNERINDEX" ) ) == wxS( "1" ) )
            texts.insert( valueOf( label, wxS( "TEXT" ) ) );
    }

    for( const wxString& text : texts )
        BOOST_TEST_MESSAGE( "template text: " << text );

    BOOST_CHECK( texts.count( wxS( "=TITLE" ) ) );
    BOOST_CHECK( texts.count( wxS( "=DOCUMENTNUMBER" ) ) );
    BOOST_CHECK( texts.count( wxS( "=ORGANIZATION" ) ) );
    BOOST_CHECK( !texts.count( wxS( "1" ) ) && !texts.count( wxS( "A" ) ) );

    // Four tick and name items and the two rectangles of the border are out; the title block's line is in
    int templateLines = 0;

    for( const SCHDOC_RECORD& line : recordsOfKind( records, 6 ) )
    {
        if( valueOf( line, wxS( "OWNERINDEX" ) ) == wxS( "1" ) )
            templateLines++;
    }

    BOOST_CHECK_EQUAL( templateLines, 1 );
}


/// A frame that is not Altium's is drawn whole, with the border off
BOOST_AUTO_TEST_CASE( SheetFrameOfAnotherKindIsDrawnWhole )
{
    DRAWING_SHEET_GUARD guard;
    DS_DATA_MODEL::GetTheInstance().SetDefaultLayout();

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isDrawingSheetWritten = true;

    WRITTEN_DESIGN             written( options );
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    BOOST_CHECK_EQUAL( valueOf( records[1], wxS( "BORDERON" ) ), wxS( "<none>" ) );
    BOOST_CHECK_EQUAL( recordsOfKind( records, 39 ).size(), 1u );

    int templateLines = 0;

    for( const SCHDOC_RECORD& line : recordsOfKind( records, 6 ) )
    {
        if( valueOf( line, wxS( "OWNERINDEX" ) ) == wxS( "1" ) )
            templateLines++;
    }

    BOOST_CHECK_GT( templateLines, 4 );

    // Not written, the sheet has no frame
    ALTIUM_SCHDOC_WRITER::OPTIONS plain;
    WRITTEN_DESIGN                unframed( plain );
    std::vector<SCHDOC_RECORD>    bare = unframed.Records( wxS( "synthetic.SchDoc" ) );
    BOOST_CHECK_EQUAL( recordsOfKind( bare, 39 ).size(), 0u );
}


/// The title block and the project's text variables are the sheet's parameters, with no owner and in their own case
BOOST_AUTO_TEST_CASE( SheetParametersAreAllTheTitleBlockAndTextVariables )
{
    WRITTEN_DESIGN written( {}, wxEmptyString,
                            []( SCHEMATIC& aSchematic )
                            {
                                SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();
                                TITLE_BLOCK titleBlock = screen->GetTitleBlock();
                                titleBlock.SetCompany( wxS( "Example Co" ) );
                                titleBlock.SetComment( 0, wxS( "DOC-1" ) );
                                titleBlock.SetComment( 1, wxS( "Street 1" ) );
                                titleBlock.SetComment( 5, wxS( "A Drawer" ) );
                                screen->SetTitleBlock( titleBlock );

                                aSchematic.Project().GetTextVars()[wxS( "Text Field1" )] = wxS( "F008" );
                            } );

    std::map<wxString, SCHDOC_RECORD> parameters;

    for( const SCHDOC_RECORD& record : recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 41 ) )
    {
        if( valueOf( record, wxS( "OWNERINDEX" ) ) == wxS( "<none>" ) )
            parameters[valueOf( record, wxS( "NAME" ) )] = record;
    }

    // Every one is a sheet's, owned by nothing
    for( const std::string& name : { "Title", "Revision", "Organization", "DocumentNumber", "Address1", "DrawnBy",
                                     "Date", "SheetNumber", "SheetTotal", "Text Field1", "CompanyName" } )
    {
        BOOST_CHECK_MESSAGE( parameters.count( wxString::FromUTF8( name ) ), "no parameter " << name );
    }

    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "Organization" )], wxS( "TEXT" ) ), wxS( "Example Co" ) );
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "DocumentNumber" )], wxS( "TEXT" ) ), wxS( "DOC-1" ) );
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "Address1" )], wxS( "TEXT" ) ), wxS( "Street 1" ) );
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "DrawnBy" )], wxS( "TEXT" ) ), wxS( "A Drawer" ) );
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "Text Field1" )], wxS( "TEXT" ) ), wxS( "F008" ) );
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "SheetTotal" )], wxS( "TEXT" ) ), wxS( "3" ) );

    // Altium's own are "*" until a sheet has a value
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "CurrentDate" )], wxS( "TEXT" ) ), wxS( "*" ) );
    BOOST_CHECK_EQUAL( valueOf( parameters[wxS( "Engineer" )], wxS( "TEXT" ) ), wxS( "*" ) );

    // None carries an owner or a position
    for( const auto& [name, record] : parameters )
        BOOST_CHECK_EQUAL( valueOf( record, wxS( "LOCATION.X" ) ), wxS( "<none>" ) );
}


/// A sheet snaps to the project's connection grid, in units of 10 mil
BOOST_AUTO_TEST_CASE( SheetSnapGridIsTheConnectionGrid )
{
    {
        WRITTEN_DESIGN written;
        BOOST_CHECK_EQUAL( valueOf( written.Records( wxS( "synthetic.SchDoc" ) )[1], wxS( "SNAPGRIDSIZE" ) ),
                           wxS( "5" ) );
    }

    WRITTEN_DESIGN wider( {}, wxEmptyString,
                          []( SCHEMATIC& aSchematic )
                          {
                              aSchematic.Settings().m_ConnectionGridSize =
                                      static_cast<int>( 100 * schIUScale.IU_PER_MILS );
                          } );

    BOOST_CHECK_EQUAL( valueOf( wider.Records( wxS( "synthetic.SchDoc" ) )[1], wxS( "SNAPGRIDSIZE" ) ), wxS( "10" ) );
}


/// A page of one of Altium's own sizes is that sheet style; any other is a custom sheet
BOOST_AUTO_TEST_CASE( SheetStyleIsAltiumsWherePageSizeIs )
{
    WRITTEN_DESIGN standard( {}, wxEmptyString,
                             []( SCHEMATIC& aSchematic )
                             {
                                 SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();
                                 PAGE_INFO   page = screen->GetPageSettings();
                                 page.SetWidthMils( 15500 );
                                 page.SetHeightMils( 11100 );
                                 screen->SetPageSettings( page );
                             } );

    SCHDOC_RECORD sheet = standard.Records( wxS( "synthetic.SchDoc" ) )[1];
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "CUSTOMX" ) ), wxS( "1550" ) );

    // 1550 by 1110 is Altium's A3
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "USECUSTOMSHEET" ) ), wxS( "<none>" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "SHEETSTYLE" ) ), wxS( "1" ) );
}


/// Ports and the entries of a sheet symbol are outlined and filled, not left without colors
BOOST_AUTO_TEST_CASE( PortsAndSheetEntriesKeepTheirFill )
{
    WRITTEN_DESIGN             written;
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    std::vector<SCHDOC_RECORD> ports = recordsOfKind( records, 18 );
    std::vector<SCHDOC_RECORD> entries = recordsOfKind( records, 16 );

    BOOST_REQUIRE_GT( ports.size(), 0u );
    BOOST_REQUIRE_GT( entries.size(), 0u );

    for( const SCHDOC_RECORD& port : ports )
    {
        BOOST_CHECK_EQUAL( valueOf( port, wxS( "AREACOLOR" ) ), wxS( "8454143" ) );
        BOOST_CHECK_EQUAL( valueOf( port, wxS( "COLOR" ) ), wxS( "128" ) );
    }

    for( const SCHDOC_RECORD& entry : entries )
    {
        BOOST_CHECK_EQUAL( valueOf( entry, wxS( "AREACOLOR" ) ), wxS( "8454143" ) );
        BOOST_CHECK_EQUAL( valueOf( entry, wxS( "COLOR" ) ), wxS( "128" ) );
    }
}


/// A symbol whose library symbol hides its pin names and numbers writes them hidden
BOOST_AUTO_TEST_CASE( PinNamesAndNumbersFollowTheSymbol )
{
    WRITTEN_DESIGN written( {}, wxEmptyString,
                            []( SCHEMATIC& aSchematic )
                            {
                                for( SCH_ITEM* item :
                                     aSchematic.GetTopLevelSheets()[0]->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
                                {
                                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                                    // the resistor hides both, the circuit shows both
                                    if( symbol->GetLibId().GetLibItemName().wx_str() == wxS( "R" ) )
                                    {
                                        symbol->GetLibSymbolRef()->SetShowPinNames( false );
                                        symbol->GetLibSymbolRef()->SetShowPinNumbers( false );
                                    }
                                    else
                                    {
                                        symbol->GetLibSymbolRef()->SetShowPinNames( true );
                                        symbol->GetLibSymbolRef()->SetShowPinNumbers( true );
                                    }
                                }
                            } );

    std::vector<SCHDOC_RECORD> pins = recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 2 );
    int                        hidden = 0;
    int                        shown = 0;

    for( const SCHDOC_RECORD& pin : pins )
    {
        long conglomerate = 0;
        valueOf( pin, wxS( "PINCONGLOMERATE" ) ).ToLong( &conglomerate );

        // the circuit's pins are named; the resistor's are not and say "~" which shows nothing in either case
        bool isCircuit = valueOf( pin, wxS( "DESIGNATOR" ) ) != wxS( "<none>" )
                         && valueOf( pin, wxS( "NAME" ) ) != wxS( "<none>" )
                         && valueOf( pin, wxS( "NAME" ) ) != wxS( "~" );

        if( isCircuit )
        {
            BOOST_CHECK( conglomerate & 0x08 );
            BOOST_CHECK( conglomerate & 0x10 );
            shown++;
        }
        else
        {
            BOOST_CHECK( !( conglomerate & 0x08 ) );
            BOOST_CHECK( !( conglomerate & 0x10 ) );
            hidden++;
        }
    }

    BOOST_CHECK_GT( shown, 0 );
    BOOST_CHECK_GT( hidden, 0 );
}


/// The designator and value of a part read as KiCad draws them: a field of a quarter-turned part turns with it, unless
/// its stored angle already stands it up
BOOST_AUTO_TEST_CASE( FieldsOfTurnedPartsKeepTheirDrawnOrientation )
{
    WRITTEN_DESIGN written( {}, wxEmptyString,
                            []( SCHEMATIC& aSchematic )
                            {
                                SCH_SHEET_PATH path;
                                path.push_back( aSchematic.GetTopLevelSheets()[0] );

                                for( SCH_ITEM* item :
                                     aSchematic.GetTopLevelSheets()[0]->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
                                {
                                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                                    // R1 is a quarter turn: stored vertical is drawn upright; R2 keeps the angle it has
                                    if( symbol->GetRef( &path, false ) == wxS( "R1" ) )
                                    {
                                        symbol->GetField( FIELD_T::REFERENCE )->SetTextAngle( ANGLE_VERTICAL );
                                        symbol->GetField( FIELD_T::VALUE )->SetTextAngle( ANGLE_VERTICAL );
                                    }
                                }
                            } );

    std::vector<SCHDOC_RECORD>        records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::map<wxString, SCHDOC_RECORD> designators;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 34 ) )
        designators[valueOf( record, wxS( "TEXT" ) )] = record;

    BOOST_REQUIRE( designators.count( wxS( "R1" ) ) );
    BOOST_REQUIRE( designators.count( wxS( "R2" ) ) );
    BOOST_REQUIRE( designators.count( wxS( "R3" ) ) );

    // R1 is a quarter turn with a stored angle that stands its text up: it reads across
    BOOST_CHECK_EQUAL( valueOf( designators[wxS( "R1" )], wxS( "ORIENTATION" ) ), wxS( "<none>" ) );

    // R2 is a quarter turn too, with the angle it was given: its text turns with it
    BOOST_CHECK_EQUAL( valueOf( designators[wxS( "R2" )], wxS( "ORIENTATION" ) ), wxS( "1" ) );

    // R3 is not turned
    BOOST_CHECK_EQUAL( valueOf( designators[wxS( "R3" )], wxS( "ORIENTATION" ) ), wxS( "<none>" ) );

    // and the value of R1 is written alike
    int upright = 0;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 41 ) )
    {
        if( valueOf( record, wxS( "NAME" ) ) == wxS( "Comment" ) && valueOf( record, wxS( "TEXT" ) ) == wxS( "R" )
            && valueOf( record, wxS( "ORIENTATION" ) ) == wxS( "<none>" ) )
        {
            upright++;
        }
    }

    BOOST_CHECK_GE( upright, 1 );
}


/// A part's field is written with the alignment KiCad draws it in, which for a turned or mirrored part is not the one
/// it is stored with
BOOST_AUTO_TEST_CASE( FieldAlignmentIsTheDrawnOne )
{
    std::map<wxString, int> expected;
    int                     differing = 0;

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                SCH_SHEET_PATH path;
                                path.push_back( aSchematic.GetTopLevelSheets()[0] );

                                for( SCH_ITEM* item :
                                     aSchematic.GetTopLevelSheets()[0]->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
                                {
                                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
                                    wxString    reference = symbol->GetRef( &path, false );

                                    if( !reference.StartsWith( wxS( "R" ) ) )
                                        continue;

                                    SCH_FIELD* field = symbol->GetField( FIELD_T::REFERENCE );
                                    field->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT );
                                    field->SetVertJustify( GR_TEXT_V_ALIGN_TOP );
                                    field->SetPosition( symbol->GetPosition() + VECTOR2I( 1270000, 635000 ) );

                                    int horizontal = field->GetEffectiveHorizJustify() == GR_TEXT_H_ALIGN_RIGHT  ? 2
                                                     : field->GetEffectiveHorizJustify() == GR_TEXT_H_ALIGN_LEFT ? 0
                                                                                                                 : 1;
                                    int vertical = field->GetEffectiveVertJustify() == GR_TEXT_V_ALIGN_TOP      ? 2
                                                   : field->GetEffectiveVertJustify() == GR_TEXT_V_ALIGN_BOTTOM ? 0
                                                                                                                : 1;

                                    expected[reference] = vertical * 3 + horizontal;

                                    if( vertical * 3 + horizontal != 8 )
                                        differing++;
                                }
                            } );

    // At least one of the turned or mirrored parts is drawn in an alignment other than the stored one
    BOOST_CHECK_GT( differing, 0 );

    int checked = 0;

    for( const SCHDOC_RECORD& record : recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 34 ) )
    {
        auto found = expected.find( valueOf( record, wxS( "TEXT" ) ) );

        if( found == expected.end() )
            continue;

        wxString justification = valueOf( record, wxS( "JUSTIFICATION" ) );
        BOOST_CHECK_EQUAL( justification, found->second ? wxString::Format( wxS( "%d" ), found->second )
                                                        : wxString( wxS( "<none>" ) ) );
        checked++;
    }

    BOOST_CHECK_GE( checked, 3 );
}


/// Every pin type of KiCad's is the Altium type that behaves as it does in the checks of a net: an output is an output
/// whether it is a signal's or a supply's, and the types Altium has no name for are passive
BOOST_AUTO_TEST_CASE( PinElectricalTypesMapToAltiums )
{
    using ALTIUM_WRITING::altiumElectricalType;

    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_INPUT ), 0 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_BIDI ), 1 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_OUTPUT ), 2 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_OPENCOLLECTOR ), 3 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_PASSIVE ), 4 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_TRISTATE ), 5 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_OPENEMITTER ), 6 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_POWER_IN ), 7 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_POWER_OUT ), 2 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_UNSPECIFIED ), 4 );
    BOOST_CHECK_EQUAL( altiumElectricalType( ELECTRICAL_PINTYPE::PT_NIC ), 4 );
}


/// A no-connect flag is a No-ERC directive on the pin's end, which keeps the net of one pin from being reported
BOOST_AUTO_TEST_CASE( NoConnectFlagsAreNoErcDirectivesAtPinEnds )
{
    int flags = 0;

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

                                for( const SCH_ITEM* item : screen->Items().OfType( SCH_NO_CONNECT_T ) )
                                {
                                    (void) item;
                                    flags++;
                                }
                            } );

    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::vector<SCHDOC_RECORD> directives = recordsOfKind( records, 22 );

    BOOST_REQUIRE_GT( flags, 0 );
    BOOST_CHECK_EQUAL( static_cast<int>( directives.size() ), flags );

    // each lies where a pin of a part ends, in Altium's units and its y up
    std::set<std::pair<long, long>> pinEnds;

    for( const SCHDOC_RECORD& pin : recordsOfKind( records, 2 ) )
    {
        long x, y, length, conglomerate;
        valueOf( pin, wxS( "LOCATION.X" ) ).ToLong( &x );
        valueOf( pin, wxS( "LOCATION.Y" ) ).ToLong( &y );
        valueOf( pin, wxS( "PINLENGTH" ) ).ToLong( &length );
        valueOf( pin, wxS( "PINCONGLOMERATE" ) ).ToLong( &conglomerate );

        switch( conglomerate & 3 )
        {
        case 0: pinEnds.insert( { x + length, y } ); break;
        case 1: pinEnds.insert( { x, y + length } ); break;
        case 2: pinEnds.insert( { x - length, y } ); break;
        default: pinEnds.insert( { x, y - length } ); break;
        }
    }

    for( const SCHDOC_RECORD& directive : directives )
    {
        long x, y;
        valueOf( directive, wxS( "LOCATION.X" ) ).ToLong( &x );
        valueOf( directive, wxS( "LOCATION.Y" ) ).ToLong( &y );
        BOOST_CHECK_MESSAGE( pinEnds.count( { x, y } ), "a No-ERC directive off every pin" );
        BOOST_CHECK_EQUAL( valueOf( directive, wxS( "SUPPRESSALL" ) ), wxS( "T" ) );
    }
}


/// Altium joins crossing wires only by a junction that is locked, and writes every junction of its own so (#1230).
/// Our importer takes any junction, so the netlist read back cannot tell and the record is what is checked
BOOST_AUTO_TEST_CASE( JunctionsAreLockedAsAltiumsAre )
{
    int junctions = 0;

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

                                for( const SCH_ITEM* item : screen->Items().OfType( SCH_JUNCTION_T ) )
                                {
                                    (void) item;
                                    junctions++;
                                }
                            } );

    std::vector<SCHDOC_RECORD> records = recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 29 );

    BOOST_REQUIRE_GT( junctions, 0 );
    BOOST_REQUIRE_EQUAL( static_cast<int>( records.size() ), junctions );

    for( const SCHDOC_RECORD& record : records )
    {
        BOOST_CHECK_EQUAL( valueOf( record, wxS( "SIZE" ) ), wxS( "1" ) );
        BOOST_CHECK_EQUAL( valueOf( record, wxS( "COLOR" ) ), wxS( "128" ) );
        BOOST_CHECK_EQUAL( valueOf( record, wxS( "LOCKED" ) ), wxS( "T" ) );
    }
}


/// A name is saved with some characters escaped, a slash as "{slash}", and Altium takes what the file says for the
/// name: two labels that are one net here, one typed and one saved plain, were two nets there (#1227)
BOOST_AUTO_TEST_CASE( NamesAreWrittenAsTheyReadNotAsTheyAreSaved )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    std::unique_ptr<LIB_SYMBOL> library = std::make_unique<LIB_SYMBOL>( wxS( "Odd{colon}part" ) );
    library->GetReferenceField().SetText( wxS( "U" ) );

    for( int number = 1; number <= 3; number++ )
    {
        SCH_PIN* pin = new SCH_PIN( library.get() );
        pin->SetNumber( number == 3 ? wxString( wxS( "3{slash}4" ) ) : wxString::Format( wxS( "%d" ), number ) );
        pin->SetName( number == 3 ? wxString( wxS( "RD{slash}~{WR}" ) ) : wxString( wxS( "~" ) ) );
        pin->SetPosition( VECTOR2I( 0, number * 4 * GRID ) );
        pin->SetOrientation( PIN_ORIENTATION::PIN_RIGHT );
        pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE );
        pin->SetLength( 2 * GRID );
        library->AddDrawItem( pin, false );
    }

    auto prepare = [&]( SCHEMATIC& aSchematic )
    {
        SCH_SHEET*  root = aSchematic.GetTopLevelSheets()[0];
        SCH_SCREEN* screen = root->GetScreen();

        SCH_SHEET_PATH path;
        path.push_back( root );

        SCH_SYMBOL* symbol = new SCH_SYMBOL( *library, LIB_ID( wxS( "synthetic" ), library->GetName() ), &path, 1 );
        symbol->SetPosition( VECTOR2I( 40 * GRID, 160 * GRID ) );
        symbol->SetRef( &path, wxS( "U9" ) );
        symbol->GetField( FIELD_T::VALUE )->SetText( wxS( "V{slash}W {as typed}" ) );
        screen->Append( symbol );

        // a wire from each pin to a label: two spellings of one name, and a name with a bar in an escaped text
        const wxString names[] = { wxS( "A{slash}B" ), wxS( "A/B" ), wxS( "~{C{slash}D}" ) };

        for( SCH_PIN* pin : symbol->GetPins( &path ) )
        {
            long number = 0;
            pin->GetNumber().BeforeFirst( '{' ).ToLong( &number );

            VECTOR2I   end = pin->GetPosition() - VECTOR2I( 6 * GRID, 0 );
            SCH_LINE*  line = new SCH_LINE( pin->GetPosition(), LAYER_WIRE );
            SCH_LABEL* label = new SCH_LABEL( end, names[number - 1] );

            line->SetEndPoint( end );
            label->SetSpinStyle( SPIN_STYLE::LEFT );
            screen->Append( line );
            screen->Append( label );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );
            sheet->GetField( FIELD_T::SHEET_NAME )->SetText( wxS( "In{slash}Out" ) );

            for( SCH_SHEET_PIN* pin : sheet->GetPins() )
                pin->SetText( pin->GetText() + wxS( "{slash}E" ) );

            for( SCH_ITEM* inner : sheet->GetScreen()->Items().OfType( SCH_HIER_LABEL_T ) )
            {
                SCH_HIERLABEL* label = static_cast<SCH_HIERLABEL*>( inner );
                label->SetText( label->GetText() + wxS( "{slash}E" ) );
            }
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* power = static_cast<SCH_SYMBOL*>( item );

            if( power->IsPower() )
                power->GetField( FIELD_T::VALUE )
                        ->SetText( power->GetField( FIELD_T::VALUE )->GetText() + wxS( "{slash}P" ) );
        }

        aSchematic.RefreshHierarchy();
    };

    WRITTEN_DESIGN written( {}, wxEmptyString, prepare );

    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::multiset<std::string> texts;

    for( const SCHDOC_RECORD& record : records )
    {
        for( const wxString& key : { wxS( "TEXT" ), wxS( "NAME" ), wxS( "DESIGNATOR" ), wxS( "LIBREFERENCE" ) } )
        {
            wxString value = valueOf( record, key );

            if( value.Contains( wxS( "{slash}" ) ) || value.Contains( wxS( "{colon}" ) ) )
                BOOST_ERROR( "an escaped character in " << utf8( key ) << "=" << utf8( value ) );

            texts.insert( utf8( key + wxS( "=" ) + value ) );
        }
    }

    BOOST_CHECK_EQUAL( texts.count( "TEXT=A/B" ), 2u );
    BOOST_CHECK_EQUAL( texts.count( "TEXT=~{C/D}" ), 1u );
    BOOST_CHECK_EQUAL( texts.count( "TEXT=In/Out" ), 1u );
    BOOST_CHECK_EQUAL( texts.count( "TEXT=V/W {as typed}" ), 1u );
    BOOST_CHECK_EQUAL( texts.count( "NAME=RD/~{WR}" ), 1u );
    BOOST_CHECK_EQUAL( texts.count( "DESIGNATOR=3/4" ), 1u );
    BOOST_CHECK_EQUAL( texts.count( "LIBREFERENCE=Odd:part" ), 1u );

    // Read back, the pins are on the nets they were on
    SNAPSHOT before = takeSnapshot( written.m_design->Schematic() );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> second = load( written.m_directory + wxS( "/synthetic.PrjPcb" ), settings, true );
    SNAPSHOT                   after = takeSnapshot( *second );

    int checked = 0;

    for( const auto& [pin, net] : before.m_pinNets )
    {
        if( pin.find( "|U9|" ) == std::string::npos )
            continue;

        // The pin's number too comes back as it reads
        std::string key = pin;
        size_t      escaped = key.find( "{slash}" );

        if( escaped != std::string::npos )
            key.replace( escaped, 7, "/" );

        BOOST_CHECK_EQUAL( after.m_pinNets[key], net );
        checked++;
    }

    BOOST_CHECK_EQUAL( checked, 3 );
}


/// A hidden power input pin of an ordinary part makes a global net of its name here and none in Altium, where a power
/// port of that name at its end does (#1228). Our importer joins the hidden pins by itself, so the netlist read back
/// cannot tell and the records are checked
BOOST_AUTO_TEST_CASE( HiddenPowerPinsGetAPowerPort )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    std::unique_ptr<LIB_SYMBOL> library = std::make_unique<LIB_SYMBOL>( wxS( "7400" ) );
    library->SetUnitCount( 2, false );
    library->GetReferenceField().SetText( wxS( "U" ) );

    auto addPowerPin = [&]( const wxString& aNumber, const wxString& aName, const VECTOR2I& aAt,
                            PIN_ORIENTATION aOrientation, bool aIsVisible )
    {
        SCH_PIN* pin = new SCH_PIN( library.get() );
        pin->SetNumber( aNumber );
        pin->SetName( aName );
        pin->SetPosition( aAt );
        pin->SetOrientation( aOrientation );
        pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_IN );
        pin->SetLength( 2 * GRID );
        pin->SetVisible( aIsVisible );
        pin->SetUnit( 0 );
        library->AddDrawItem( pin, false );
    };

    addPowerPin( wxS( "14" ), wxS( "HVCC" ), VECTOR2I( 0, -6 * GRID ), PIN_ORIENTATION::PIN_DOWN, false );
    addPowerPin( wxS( "7" ), wxS( "H{slash}GND" ), VECTOR2I( 0, 6 * GRID ), PIN_ORIENTATION::PIN_UP, false );
    addPowerPin( wxS( "8" ), wxS( "SEEN" ), VECTOR2I( 6 * GRID, 0 ), PIN_ORIENTATION::PIN_LEFT, true );

    // passive pins stacked under a visible one, and a hidden pin of no connection
    auto addStacked = [&]( const wxString& aNumber, ELECTRICAL_PINTYPE aType, const VECTOR2I& aAt, bool aIsVisible )
    {
        addPowerPin( aNumber, wxS( "STACK" ), aAt, PIN_ORIENTATION::PIN_RIGHT, aIsVisible );
        SCH_PIN* pin = static_cast<SCH_PIN*>( &library->GetDrawItems()[SCH_PIN_T].back() );
        pin->SetType( aType );
        pin->SetShape( GRAPHIC_PINSHAPE::INVERTED_CLOCK );
    };

    addStacked( wxS( "1" ), ELECTRICAL_PINTYPE::PT_PASSIVE, VECTOR2I( -6 * GRID, 0 ), true );
    addStacked( wxS( "2" ), ELECTRICAL_PINTYPE::PT_PASSIVE, VECTOR2I( -6 * GRID, 0 ), false );
    addStacked( wxS( "3" ), ELECTRICAL_PINTYPE::PT_PASSIVE, VECTOR2I( -6 * GRID, 0 ), false );
    addStacked( wxS( "4" ), ELECTRICAL_PINTYPE::PT_NC, VECTOR2I( -6 * GRID, 2 * GRID ), false );

    // two units as they are, and a part turned and mirrored
    const std::pair<int, int> placements[] = { { 1, SYM_ORIENT_0 },
                                               { 2, SYM_ORIENT_90 },
                                               { 1, SYM_ORIENT_180 + SYM_MIRROR_Y } };

    auto prepare = [&]( SCHEMATIC& aSchematic )
    {
        SCH_SHEET*  root = aSchematic.GetTopLevelSheets()[0];
        SCH_SCREEN* screen = root->GetScreen();

        SCH_SHEET_PATH path;
        path.push_back( root );

        int column = 0;

        for( const auto& [unit, orientation] : placements )
        {
            SCH_SYMBOL* symbol =
                    new SCH_SYMBOL( *library, LIB_ID( wxS( "synthetic" ), library->GetName() ), &path, unit );
            symbol->SetPosition( VECTOR2I( ( 40 + 30 * column ) * GRID, 160 * GRID ) );
            symbol->SetOrientation( orientation );
            symbol->SetRef( &path, column < 2 ? wxS( "U7" ) : wxS( "U8" ) );
            symbol->SetUnit( unit );
            screen->Append( symbol );

            // the last part's supply pin is wired to a label of another name, which names the net
            if( ++column == 3 )
            {
                SCH_PIN*         pin = symbol->GetPins( &path ).front();
                VECTOR2I         end = pin->GetPosition() + VECTOR2I( 6 * GRID, 0 );
                SCH_LINE*        line = new SCH_LINE( pin->GetPosition(), LAYER_WIRE );
                SCH_GLOBALLABEL* label = new SCH_GLOBALLABEL( end, wxS( "STRONGER" ) );

                line->SetEndPoint( end );
                screen->Append( line );
                screen->Append( label );
            }
        }

        aSchematic.RefreshHierarchy();
    };

    WRITTEN_DESIGN written( {}, wxEmptyString, prepare );

    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    auto numberOf = []( const SCHDOC_RECORD& aRecord, const wxString& aKey )
    {
        long value = 0;
        valueOf( aRecord, aKey ).ToLong( &value );
        return value;
    };

    // where each hidden pin of these parts ends, and which way it points out of its part
    std::multiset<std::tuple<std::string, long, long, long>> pins;
    std::multiset<std::tuple<std::string, long, long, long>> ports;

    for( const SCHDOC_RECORD& pin : recordsOfKind( records, 2 ) )
    {
        wxString name = valueOf( pin, wxS( "NAME" ) );

        if( name != wxS( "HVCC" ) && name != wxS( "H/GND" ) )
            continue;

        long x = numberOf( pin, wxS( "LOCATION.X" ) );
        long y = numberOf( pin, wxS( "LOCATION.Y" ) );
        long length = numberOf( pin, wxS( "PINLENGTH" ) );
        long direction = numberOf( pin, wxS( "PINCONGLOMERATE" ) ) & 3;

        x += direction == 0 ? length : direction == 2 ? -length : 0;
        y += direction == 1 ? length : direction == 3 ? -length : 0;
        pins.insert( { utf8( name ), x, y, direction } );
    }

    for( const SCHDOC_RECORD& port : recordsOfKind( records, 17 ) )
    {
        wxString name = valueOf( port, wxS( "TEXT" ) );

        BOOST_CHECK( name != wxS( "SEEN" ) );

        if( name != wxS( "HVCC" ) && name != wxS( "H/GND" ) )
            continue;

        long orientation =
                valueOf( port, wxS( "ORIENTATION" ) ) == wxS( "<none>" ) ? 0 : numberOf( port, wxS( "ORIENTATION" ) );

        ports.insert( { utf8( name ), numberOf( port, wxS( "LOCATION.X" ) ), numberOf( port, wxS( "LOCATION.Y" ) ),
                        orientation } );
    }

    BOOST_CHECK_EQUAL( pins.size(), 6u );
    BOOST_CHECK( pins == ports );

    // The pins themselves: shown, with nothing to draw, and their connecting end where it was. The stacked pins lie on
    // the connecting end of the visible one; the pin of no connection stays hidden
    std::map<std::pair<long, long>, int> ends;
    int                                  shown = 0;
    int                                  leftHidden = 0;

    for( const SCHDOC_RECORD& pin : recordsOfKind( records, 2 ) )
    {
        wxString name = valueOf( pin, wxS( "NAME" ) );
        wxString number = valueOf( pin, wxS( "DESIGNATOR" ) );

        if( name != wxS( "HVCC" ) && name != wxS( "H/GND" ) && name != wxS( "STACK" ) )
            continue;

        long conglomerate = numberOf( pin, wxS( "PINCONGLOMERATE" ) );
        long length = numberOf( pin, wxS( "PINLENGTH" ) );
        long direction = conglomerate & 3;
        long x = numberOf( pin, wxS( "LOCATION.X" ) );
        long y = numberOf( pin, wxS( "LOCATION.Y" ) );

        x += direction == 0 ? length : direction == 2 ? -length : 0;
        y += direction == 1 ? length : direction == 3 ? -length : 0;

        if( name == wxS( "STACK" ) && number != wxS( "4" ) )
            ends[{ x, y }]++;

        if( number == wxS( "1" ) )
            continue;

        if( number == wxS( "4" ) )
        {
            BOOST_CHECK( conglomerate & 0x04 );
            BOOST_CHECK_GT( length, 0 );
            leftHidden++;
            continue;
        }

        BOOST_CHECK_EQUAL( conglomerate & 0x1C, 0 );
        BOOST_CHECK_EQUAL( length, 0 );
        BOOST_CHECK_EQUAL( valueOf( pin, wxS( "SYMBOL_INNEREDGE" ) ), wxS( "<none>" ) );
        BOOST_CHECK_EQUAL( valueOf( pin, wxS( "SYMBOL_OUTEREDGE" ) ), wxS( "<none>" ) );
        shown++;
    }

    BOOST_CHECK_EQUAL( shown, 12 );
    BOOST_CHECK_EQUAL( leftHidden, 3 );
    BOOST_CHECK_EQUAL( ends.size(), 3u );

    for( const auto& [end, count] : ends )
        BOOST_CHECK_EQUAL( count, 3 );

    // The wire's stronger name takes the whole of the supply's net here; in Altium the port at the wired pin joins the
    // other ports of the pin's name to that wire, so the pins are joined alike
    SNAPSHOT before = takeSnapshot( written.m_design->Schematic() );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> second = load( written.m_directory + wxS( "/synthetic.PrjPcb" ), settings, true );
    SNAPSHOT                   after = takeSnapshot( *second );

    int stronger = 0;
    int checked = 0;

    for( const auto& [pin, net] : before.m_pinNets )
    {
        if( pin.find( "|U7|" ) == std::string::npos && pin.find( "|U8|" ) == std::string::npos )
            continue;

        BOOST_CHECK_EQUAL( after.m_pinNets[pin], net );
        stronger += net == "STRONGER";
        checked++;
    }

    BOOST_CHECK_GE( checked, 18 );
    BOOST_CHECK_EQUAL( stronger, 3 );
}


/// Altium draws a label turned by a half upside down, and writes its own leftward labels as rightward ones justified
/// to the right (and downward ones as upward ones so). They come back reading the way they read (#1229)
BOOST_AUTO_TEST_CASE( LabelsAreNeverTurnedUpsideDown )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    const std::pair<wxString, SPIN_STYLE> labels[] = { { wxS( "TO_RIGHT" ), SPIN_STYLE::RIGHT },
                                                       { wxS( "TO_TOP" ), SPIN_STYLE::UP },
                                                       { wxS( "TO_LEFT" ), SPIN_STYLE::LEFT },
                                                       { wxS( "TO_BOTTOM" ), SPIN_STYLE::BOTTOM } };

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();
                                int         column = 0;

                                for( const auto& [name, spin] : labels )
                                {
                                    VECTOR2I   at( ( 40 + 20 * column++ ) * GRID, 160 * GRID );
                                    SCH_LINE*  line = new SCH_LINE( at, LAYER_WIRE );
                                    SCH_LABEL* label = new SCH_LABEL( at, name );

                                    line->SetEndPoint( at + VECTOR2I( 0, 6 * GRID ) );
                                    label->SetSpinStyle( spin );
                                    screen->Append( line );
                                    screen->Append( label );
                                }
                            } );

    std::map<wxString, std::pair<wxString, wxString>> placed;

    for( const SCHDOC_RECORD& record : recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 25 ) )
    {
        placed[valueOf( record, wxS( "TEXT" ) )] = { valueOf( record, wxS( "ORIENTATION" ) ),
                                                     valueOf( record, wxS( "JUSTIFICATION" ) ) };
    }

    const wxString none = wxS( "<none>" );

    BOOST_CHECK( placed[wxS( "TO_RIGHT" )] == std::make_pair( none, none ) );
    BOOST_CHECK( placed[wxS( "TO_TOP" )] == std::make_pair( wxString( wxS( "1" ) ), none ) );
    BOOST_CHECK( placed[wxS( "TO_LEFT" )] == std::make_pair( none, wxString( wxS( "2" ) ) ) );
    BOOST_CHECK( placed[wxS( "TO_BOTTOM" )] == std::make_pair( wxString( wxS( "1" ) ), wxString( wxS( "2" ) ) ) );

    SETTINGS_MANAGER               settings;
    std::unique_ptr<SCHEMATIC>     second = load( written.m_directory + wxS( "/synthetic.PrjPcb" ), settings, true );
    std::map<wxString, SPIN_STYLE> read;

    for( const SCH_SHEET_PATH& path : second->Hierarchy() )
    {
        for( const SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_LABEL_T ) )
        {
            const SCH_LABEL* label = static_cast<const SCH_LABEL*>( item );
            read[label->GetText()] = label->GetSpinStyle();
        }
    }

    for( const auto& [name, spin] : labels )
        BOOST_CHECK_MESSAGE( read.count( name ) && read.at( name ) == spin, "the label " << utf8( name ) );
}


/// The project the writer makes carries Altium's electrical rules, so that it is checked as the originals are
BOOST_AUTO_TEST_CASE( ProjectCarriesTheElectricalRules )
{
    std::string text = ALTIUM_SCHDOC_WRITER::ProjectText( { wxS( "a.SchDoc" ) } );

    BOOST_CHECK( text.find( "[Electrical Rules Check]\r\nType1=1\r\n" ) != std::string::npos );
    BOOST_CHECK( text.find( "Type100=2\r\n" ) != std::string::npos );
    BOOST_CHECK( text.find( "[ERC Connection Matrix]\r\nL1=" ) != std::string::npos );
    BOOST_CHECK( text.find( "L17=" ) != std::string::npos );
}


/// A part with no footprint carries an implementation that names none, as Altium writes it, so that validation does not
/// look for a footprint it was never given
BOOST_AUTO_TEST_CASE( PartWithoutAFootprintHasAnEmptyImplementation )
{
    WRITTEN_DESIGN             written;
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    int components = recordsOfKind( records, 1 ).size();
    int namedModels = 0;
    int emptyModels = 0;

    for( const SCHDOC_RECORD& model : recordsOfKind( records, 45 ) )
    {
        if( valueOf( model, wxS( "MODELNAME" ) ) == wxS( "<none>" ) )
        {
            emptyModels++;
            BOOST_CHECK_EQUAL( valueOf( model, wxS( "MODELTYPE" ) ), wxS( "PCBLIB" ) );
        }
        else
        {
            namedModels++;
        }
    }

    BOOST_CHECK_GT( emptyModels, 0 );
    BOOST_CHECK_EQUAL( emptyModels + namedModels, components );
}


/// The top sheet keeps the name the project records for it
BOOST_AUTO_TEST_CASE( TopSheetKeepsItsRecordedName )
{
    WRITTEN_DESIGN named( {}, wxS( "Original_5_3.0" ) );

    BOOST_CHECK( wxFileExists( named.m_directory + wxS( "/Original_5_3.0.SchDoc" ) ) );
    BOOST_CHECK( !wxFileExists( named.m_directory + wxS( "/synthetic.SchDoc" ) ) );

    // and the project, which is named after the project, lists it
    std::vector<wxString> listed = SCHDOC_FIXTURE::documentsOf( named.m_directory + wxS( "/synthetic.PrjPcb" ) );
    BOOST_REQUIRE_EQUAL( listed.size(), 3u );
    BOOST_CHECK_EQUAL( wxFileName( listed[0] ).GetFullName(), wxS( "Original_5_3.0.SchDoc" ) );

    // A sheet with no name of its own is written under the name it was given
    WRITTEN_DESIGN unnamed;
    BOOST_CHECK( wxFileExists( unnamed.m_directory + wxS( "/synthetic.SchDoc" ) ) );
}


/**
 * Every .SchDoc the repository's test data holds: read, written, read back and compared. Sheets that lead to others
 * are read with the sheets they name.
 */
BOOST_AUTO_TEST_CASE( EverySchDocInTheTestData )
{
    wxArrayString files;
    wxDir::GetAllFiles( wxString::FromUTF8( KI_TEST::GetTestDataRootDir() ), &files, wxS( "*.SchDoc" ),
                        wxDIR_FILES | wxDIR_DIRS );
    files.Sort();

    SCH_COMPARISON                  total;
    int                             unreadable = 0;
    ALTIUM_SCHDOC_WRITER::OMISSIONS omissions;
    std::set<std::string>           differingNetlists;

    for( const wxString& file : files )
    {
        try
        {
            if( isVerbose() )
                std::cout << "FILE " << wxFileName( file ).GetFullName() << std::endl;

            SCH_COMPARISON result = roundTrip( file, false, {}, &omissions );

            if( result.m_netlistsDiffer )
                differingNetlists.insert( utf8( wxFileName( file ).GetFullName() ) );

            total.Add( result );
        }
        catch( const IO_ERROR& error )
        {
            unreadable++;
            std::cout << "not read: " << wxFileName( file ).GetFullName() << ": " << error.What() << std::endl;
        }
    }

    report( "test data SchDocs", total );

    for( const auto& [kind, count] : omissions )
        std::cout << "    omitted " << kind << " x" << count << std::endl;

    BOOST_CHECK_GT( total.m_files, 20 );
    BOOST_CHECK_EQUAL( unreadable, 0 );

    for( const std::string& name : differingNetlists )
        BOOST_CHECK_MESSAGE( NETLISTS_KNOWN_TO_DIFFER.count( name ), "netlist differs in " << name );

    for( const auto& [kind, count] : total.m_differences )
    {
        bool isNetlist = kind.rfind( "netlist.", 0 ) == 0;
        BOOST_CHECK_MESSAGE( isNetlist || KNOWN_LOSSES.count( kind )
                                     || KNOWN_LOSSES.count( kind.substr( 0, kind.rfind( '.' ) ) ),
                             "difference " << kind << " x" << count );
    }
}


/**
 * The projects (.PrjPcb) the repository's test data holds: a project's documents are read together, as an import reads
 * them, and the documents no project lists are read on their own.
 */
BOOST_AUTO_TEST_CASE( ProjectsInTheTestData )
{
    SCH_COMPARISON result =
            roundTripDirectory( *this, wxString::FromUTF8( KI_TEST::GetTestDataRootDir() ), "test data" );

    BOOST_CHECK_GE( result.m_files, 3 );

    // Each power object drawn for Altium comes back with the net label of its short wire. Two of the projects have a
    // global label GND on a top sheet with no power object of its own, four such sheets; one has four nets on two
    // top-level sheets, which only power objects join
    BOOST_CHECK_EQUAL( result.m_differences["label.local.extra"], 16 );
    BOOST_CHECK_EQUAL( result.m_differences["power.extra"], 8 );
    result.m_differences.erase( "label.local.extra" );
    result.m_differences.erase( "power.extra" );

    for( const auto& [kind, count] : result.m_differences )
    {
        bool isNetlist = kind.rfind( "netlist.", 0 ) == 0;
        BOOST_CHECK_MESSAGE( isNetlist || KNOWN_LOSSES.count( kind )
                                     || KNOWN_LOSSES.count( kind.substr( 0, kind.rfind( '.' ) ) ),
                             "difference " << kind << " x" << count );
    }
}


/**
 * The same over every project in the directory named by KICTIUM_SCHDOC_ROUNDTRIP_DIR, for schematics that are not in
 * the repository. Prints totals and the differences by kind, and no names.
 */
BOOST_AUTO_TEST_CASE( ProjectsInADirectory )
{
    const char* directory = std::getenv( "KICTIUM_SCHDOC_ROUNDTRIP_DIR" );

    if( !directory )
        return;

    roundTripDirectory( *this, wxString::FromUTF8( directory ), "private run" );
}


namespace
{

/// Turns and mirrors the first unit of every integrated circuit the synthetic design places
std::function<void( SCHEMATIC& )> placeCircuitAs( int aOrientation )
{
    return [aOrientation]( SCHEMATIC& aSchematic )
    {
        for( SCH_ITEM* item : aSchematic.GetTopLevelSheets()[0]->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->GetLibId().GetLibItemName().wx_str() == wxS( "IC" ) )
                symbol->SetOrientation( aOrientation );
        }
    };
}


} // namespace


/// A symbol's graphics are written before its pins, because Altium draws in record order and a filled body drawn
/// over a pin hides its name
BOOST_AUTO_TEST_CASE( SymbolGraphicsAreWrittenBeforeTheirPins )
{
    WRITTEN_DESIGN             written;
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    int pinsChecked = 0;

    for( size_t component = 0; component < records.size(); component++ )
    {
        if( valueOf( records[component], wxS( "RECORD" ) ) != wxS( "1" ) )
            continue;

        int lastGraphic = -1;
        int firstPin = static_cast<int>( records.size() );

        for( size_t i = 0; i < records.size(); i++ )
        {
            // the header is the first of the records, and Altium's indices start at the sheet
            if( valueOf( records[i], wxS( "OWNERINDEX" ) ) != wxString::Format( wxS( "%zu" ), component - 1 ) )
                continue;

            wxString kind = valueOf( records[i], wxS( "RECORD" ) );

            if( kind == wxS( "2" ) )
                firstPin = std::min( firstPin, static_cast<int>( i ) ), pinsChecked++;
            else if( kind == wxS( "14" ) || kind == wxS( "12" ) || kind == wxS( "8" ) || kind == wxS( "6" )
                     || kind == wxS( "7" ) || kind == wxS( "13" ) || kind == wxS( "4" ) )
                lastGraphic = std::max( lastGraphic, static_cast<int>( i ) );
        }

        if( lastGraphic >= 0 )
            BOOST_CHECK_MESSAGE( lastGraphic < firstPin, "a graphic of component " << component << " follows a pin" );
    }

    BOOST_CHECK_GT( pinsChecked, 0 );
}


/// An arc is written with the angles of the half circle the placed symbol draws, for each of the four turns, mirrored
/// or not: the half is the one the placed middle point is on, and on a mirrored placement the other one, because a
/// symbol's arc keeps its direction about its centre when the placement mirrors its ends
BOOST_AUTO_TEST_CASE( ArcsKeepTheirHalfOnEveryPlacement )
{
    const int turns[4] = { SYM_ORIENT_0, SYM_ORIENT_90, SYM_ORIENT_180, SYM_ORIENT_270 };
    int       checked = 0;

    for( int mirror = 0; mirror < 2; mirror++ )
    {
        for( int turn : turns )
        {
            int            orientation = turn + ( mirror ? SYM_MIRROR_Y : 0 );
            WRITTEN_DESIGN written( {}, wxEmptyString, placeCircuitAs( orientation ) );

            std::vector<SCHDOC_RECORD> arcs = recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 12 );
            BOOST_REQUIRE_GT( arcs.size(), 0u );

            // The symbol the arc belongs to, as placed
            SCH_SYMBOL* symbol = nullptr;

            for( SCH_ITEM* item : written.RootScreen().Items().OfType( SCH_SYMBOL_T ) )
            {
                SCH_SYMBOL* candidate = static_cast<SCH_SYMBOL*>( item );

                if( candidate->GetLibId().GetLibItemName().wx_str() == wxS( "IC" ) && candidate->GetUnit() == 1 )
                    symbol = candidate;
            }

            BOOST_REQUIRE( symbol );

            const SCH_SHAPE* arc = nullptr;

            for( const SCH_ITEM& item : symbol->GetLibSymbolRef()->GetDrawItems()[SCH_SHAPE_T] )
            {
                if( static_cast<const SCH_SHAPE&>( item ).GetShape() == SHAPE_T::ARC )
                    arc = static_cast<const SCH_SHAPE*>( &item );
            }

            BOOST_REQUIRE( arc );

            // Where the middle of the arc is, from the centre, as the placement puts it
            const TRANSFORM& placement = symbol->GetTransform();
            VECTOR2D         toMiddle = placement.TransformCoordinate( arc->GetArcMid() )
                                        - placement.TransformCoordinate( arc->GetCenter() );
            double           wanted = std::atan2( -toMiddle.y, toMiddle.x ) * 180.0 / M_PI + ( mirror ? 180.0 : 0.0 );

            double start = 0;
            double end = 0;
            valueOf( arcs[0], wxS( "STARTANGLE" ) ).ToDouble( &start );
            valueOf( arcs[0], wxS( "ENDANGLE" ) ).ToDouble( &end );

            // The arc runs counterclockwise from the start angle to the end angle, so its middle is half way
            double span = std::fmod( end - start + 720.0, 360.0 );
            double middle = start + span / 2.0;
            double difference = std::fmod( middle - wanted + 1080.0, 360.0 );

            BOOST_CHECK_MESSAGE( difference < 0.5 || difference > 359.5,
                                 "orientation " << orientation << ": arc " << start << " to " << end << ", middle "
                                                << middle << ", wanted " << wanted );
            BOOST_CHECK_CLOSE( span, 180.0, 0.1 );
            checked++;
        }
    }

    BOOST_CHECK_EQUAL( checked, 8 );
}


/// Altium turns a symbol's text with it and keeps it turned: text of a half-turned part is written with its real
/// orientation, at the anchor the placement gives it
BOOST_AUTO_TEST_CASE( TextOfAHalfTurnedPartKeepsItsOrientationAndAnchor )
{
    auto textOf = [&]( int aOrientation, int& aOrientationWritten, double& aX )
    {
        WRITTEN_DESIGN             written( {}, wxEmptyString, placeCircuitAs( aOrientation ) );
        std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

        SCH_SYMBOL* symbol = nullptr;

        for( SCH_ITEM* item : written.RootScreen().Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* candidate = static_cast<SCH_SYMBOL*>( item );

            if( candidate->GetLibId().GetLibItemName().wx_str() == wxS( "IC" ) && candidate->GetUnit() == 1 )
                symbol = candidate;
        }

        BOOST_REQUIRE( symbol );

        // The label the symbol holds, "IC", as the placement puts it on the sheet (Altium's x: 10 mil units)
        VECTOR2I libraryPosition( -2 * SYNTHETIC_DESIGN::GRID, 2 * SYNTHETIC_DESIGN::GRID );
        VECTOR2I onSheet = symbol->GetTransform().TransformCoordinate( libraryPosition ) + symbol->GetPosition();
        aX = onSheet.x / 2540.0;

        int found = 0;

        for( const SCHDOC_RECORD& record : recordsOfKind( records, 4 ) )
        {
            if( valueOf( record, wxS( "TEXT" ) ) != wxS( "IC" )
                || valueOf( record, wxS( "OWNERINDEX" ) ) == wxS( "<none>" ) )
                continue;

            long orientation = 0;

            if( valueOf( record, wxS( "ORIENTATION" ) ) != wxS( "<none>" ) )
                valueOf( record, wxS( "ORIENTATION" ) ).ToLong( &orientation );

            aOrientationWritten = static_cast<int>( orientation );
            double x = 0;
            valueOf( record, wxS( "LOCATION.X" ) ).ToDouble( &x );
            BOOST_CHECK_SMALL( x - aX, 1.01 );
            found++;
        }

        BOOST_CHECK_GE( found, 1 );
    };

    int    orientation = -1;
    double x = 0;

    textOf( SYM_ORIENT_0, orientation, x );
    BOOST_CHECK_EQUAL( orientation, 0 );

    textOf( SYM_ORIENT_180, orientation, x );
    BOOST_CHECK_EQUAL( orientation, 2 );

    // a quarter turn is vertical text, as before
    textOf( SYM_ORIENT_90, orientation, x );
    BOOST_CHECK_EQUAL( orientation, 1 );
}


/// Altium's power ports carry no font, so that they are drawn in the sheet's system font, and every font of the table
/// has a name
BOOST_AUTO_TEST_CASE( PowerPortsHaveNoFontAndEveryFontHasAName )
{
    WRITTEN_DESIGN             written;
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    std::vector<SCHDOC_RECORD> powerPorts = recordsOfKind( records, 17 );
    BOOST_REQUIRE_GT( powerPorts.size(), 0u );

    for( const SCHDOC_RECORD& port : powerPorts )
        BOOST_CHECK_EQUAL( valueOf( port, wxS( "FONTID" ) ), wxS( "<none>" ) );

    // the sheet record is the second, after the header
    const SCHDOC_RECORD& sheet = records[1];
    long                 fontCount = 0;
    valueOf( sheet, wxS( "FONTIDCOUNT" ) ).ToLong( &fontCount );
    BOOST_REQUIRE_GT( fontCount, 0 );

    for( long font = 1; font <= fontCount; font++ )
    {
        BOOST_CHECK_MESSAGE( valueOf( sheet, wxString::Format( wxS( "FONTNAME%ld" ), font ) ) != wxS( "<none>" ),
                             "font " << font << " has no name" );
    }

    // the system font is the first, which is Arial
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "SYSTEMFONT" ) ), wxS( "1" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "FONTNAME1" ) ), wxS( "Arial" ) );
}


/// A power port whose value text is larger than the sheet's system font carries the font it is drawn in, and one in the
/// system font carries none
BOOST_AUTO_TEST_CASE( PowerPortInAnotherFontCarriesItsFontId )
{
    int enlarged = 0;

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&enlarged]( SCHEMATIC& aSchematic )
                            {
                                SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

                                for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
                                {
                                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                                    if( symbol->IsPower() && enlarged == 0 )
                                    {
                                        SCH_FIELD* value = symbol->GetField( FIELD_T::VALUE );
                                        value->SetTextSize( value->GetTextSize() * 3 / 2 );
                                        enlarged++;
                                    }
                                }
                            } );

    BOOST_REQUIRE_EQUAL( enlarged, 1 );

    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::vector<SCHDOC_RECORD> powerPorts = recordsOfKind( records, 17 );

    int withFont = 0;
    int withoutFont = 0;

    for( const SCHDOC_RECORD& port : powerPorts )
    {
        wxString fontId = valueOf( port, wxS( "FONTID" ) );

        if( fontId == wxS( "<none>" ) )
        {
            withoutFont++;
            continue;
        }

        withFont++;

        long number = 0;
        fontId.ToLong( &number );
        BOOST_CHECK_GT( number, 1 );

        // the font is in the sheet's table and larger than the system font's cell
        long   cell = 0;
        double cellMils = 0.0;
        valueOf( records[1], wxString::Format( wxS( "SIZE%ld" ), number ) ).ToDouble( &cellMils );
        valueOf( records[1], wxS( "SIZE1" ) ).ToLong( &cell );
        BOOST_CHECK_GT( cellMils, static_cast<double>( cell ) );
    }

    BOOST_CHECK_EQUAL( withFont, 1 );
    BOOST_CHECK_GT( withoutFont, 0 );
}


/// The sheet is Altium's default cream, has its hot-spot grid on, and shows its grid as the editor does
BOOST_AUTO_TEST_CASE( SheetSettingsAreTheOriginalsAndTheGridFollowsTheEditor )
{
    {
        WRITTEN_DESIGN written;
        SCHDOC_RECORD  sheet = written.Records( wxS( "synthetic.SchDoc" ) )[1];

        BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "AREACOLOR" ) ), wxS( "16317695" ) );
        BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "HOTSPOTGRIDON" ) ), wxS( "T" ) );
        BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "HOTSPOTGRIDSIZE" ) ), wxS( "4" ) );
        BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "VISIBLEGRIDON" ) ), wxS( "T" ) );
    }

    // The color and the hot-spot grid are the writer's options: a caller that knows them states them
    {
        ALTIUM_SCHDOC_WRITER::OPTIONS stated;
        stated.m_sheetColor = 16777215;
        stated.m_hotSpotGridSize = 5;

        WRITTEN_DESIGN written( stated );
        SCHDOC_RECORD  sheet = written.Records( wxS( "synthetic.SchDoc" ) )[1];

        BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "AREACOLOR" ) ), wxS( "16777215" ) );
        BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "HOTSPOTGRIDSIZE" ) ), wxS( "5" ) );
    }

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isGridVisible = false;

    WRITTEN_DESIGN hidden( options );
    SCHDOC_RECORD  sheet = hidden.Records( wxS( "synthetic.SchDoc" ) )[1];

    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "VISIBLEGRIDON" ) ), wxS( "<none>" ) );
    BOOST_CHECK_EQUAL( valueOf( sheet, wxS( "HOTSPOTGRIDON" ) ), wxS( "T" ) );
}


/// A date that is set is written, and one that is not is "*", the project's own; the company is the Organization and
/// CompanyName stays "*", as in the originals; a sheet whose page number is KiCad's placeholder is given the number
/// the others leave free
BOOST_AUTO_TEST_CASE( DateCompanyAndSheetNumberParameters )
{
    WRITTEN_DESIGN written( {}, wxEmptyString,
                            []( SCHEMATIC& aSchematic )
                            {
                                SCH_SHEET_PATH subPath;

                                for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
                                {
                                    if( path.size() == 2 )
                                        subPath = path;
                                }

                                subPath.SetPageNumber( wxS( "#" ) );
                            } );

    auto parametersOf = [&]( const wxString& aFile )
    {
        std::map<wxString, wxString> parameters;

        for( const SCHDOC_RECORD& record : recordsOfKind( written.Records( aFile ), 41 ) )
        {
            if( valueOf( record, wxS( "OWNERINDEX" ) ) == wxS( "<none>" ) )
                parameters[valueOf( record, wxS( "NAME" ) )] = valueOf( record, wxS( "TEXT" ) );
        }

        return parameters;
    };

    std::map<wxString, wxString> root = parametersOf( wxS( "synthetic.SchDoc" ) );

    BOOST_CHECK_EQUAL( root[wxS( "Date" )], wxS( "2026-11-30" ) );
    BOOST_CHECK_EQUAL( root[wxS( "Organization" )], wxS( "Example Co" ) );
    BOOST_CHECK_EQUAL( root[wxS( "CompanyName" )], wxS( "*" ) );

    // The other sheets have no title block of their own
    BOOST_REQUIRE_GE( written.m_written.size(), 3u );
    std::map<wxString, wxString> sub = parametersOf( wxFileName( written.m_written[1] ).GetFullName() );

    BOOST_CHECK_EQUAL( sub[wxS( "Date" )], wxS( "*" ) );
    BOOST_CHECK_EQUAL( sub[wxS( "CompanyName" )], wxS( "*" ) );

    // pages 1 and 3 are taken: the sheet with "#" is 2
    BOOST_CHECK_EQUAL( root[wxS( "SheetNumber" )], wxS( "1" ) );
    BOOST_CHECK_EQUAL( sub[wxS( "SheetNumber" )], wxS( "2" ) );
    BOOST_CHECK_EQUAL( parametersOf( wxFileName( written.m_written[2] ).GetFullName() )[wxS( "SheetNumber" )],
                       wxS( "3" ) );
}


/// A drawing sheet of an Altium legacy template is drawn in blue, and one that lost its template's name keeps the
/// template its sheet size says
BOOST_AUTO_TEST_CASE( LegacyTemplateLinesAreBlueAndATemporaryNameIsRecovered )
{
    DRAWING_SHEET_GUARD guard;
    DS_DATA_MODEL::GetTheInstance().SetPageLayout(
            "(kicad_wks (version 20231118) (generator \"altium_import\")"
            "(setup(textsize 1.5 1.5)(linewidth 0)(textlinewidth 0)(left_margin 0)(right_margin 0)(top_margin 0)"
            "(bottom_margin 0))"
            "(line(name \"\")(start 150 150 ltcorner)(end 290 150 ltcorner)(linewidth 0.0254)))" );

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isDrawingSheetWritten = true;

    // 1550 by 1110 is Altium's A3
    WRITTEN_DESIGN written( options, wxEmptyString,
                            []( SCHEMATIC& aSchematic )
                            {
                                aSchematic.Settings().m_SchDrawingSheetFileName = wxS( "protel-Pro3C.kicad_wks" );

                                SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();
                                PAGE_INFO   page = screen->GetPageSettings();
                                page.SetWidthMils( 15500 );
                                page.SetHeightMils( 11100 );
                                screen->SetPageSettings( page );
                            } );

    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    BOOST_CHECK_EQUAL( valueOf( records[1], wxS( "TEMPLATEFILENAME" ) ), wxS( "a3.dot" ) );

    int blue = 0;

    for( const SCHDOC_RECORD& line : recordsOfKind( records, 6 ) )
    {
        if( valueOf( line, wxS( "OWNERINDEX" ) ) != wxS( "<none>" )
            && valueOf( line, wxS( "COLOR" ) ) == wxS( "16711680" ) )
        {
            blue++;
        }
    }

    BOOST_CHECK_GT( blue, 0 );
}


/// The project's rules report a net of one pin and a pin left unconnected as errors, as Altium's own default does
BOOST_AUTO_TEST_CASE( ProjectReportsSinglePinNetsAndUnconnectedPinsAsErrors )
{
    std::string text = ALTIUM_SCHDOC_WRITER::ProjectText( { wxS( "a.SchDoc" ) } );

    BOOST_CHECK( text.find( "Type59=2\r\n" ) != std::string::npos );
    BOOST_CHECK( text.find( "Type69=2\r\n" ) != std::string::npos );
    BOOST_CHECK( text.find( "Type58=1\r\n" ) != std::string::npos );
    BOOST_CHECK( text.find( "Type70=2\r\n" ) != std::string::npos );
}


/// The unconnected-pin rule takes the level of the project's "pin not connected" severity, and a net of one pin, which
/// KiCad has no rule for, keeps Altium's own level
BOOST_AUTO_TEST_CASE( ProjectErcLevelsFollowTheProjectsSeverities )
{
    BOOST_CHECK_EQUAL( ALTIUM_PROJECT_FILE::ErcLevelOf( RPT_SEVERITY_ERROR ), 2 );
    BOOST_CHECK_EQUAL( ALTIUM_PROJECT_FILE::ErcLevelOf( RPT_SEVERITY_WARNING ), 1 );
    BOOST_CHECK_EQUAL( ALTIUM_PROJECT_FILE::ErcLevelOf( RPT_SEVERITY_IGNORE ), 0 );

    const std::pair<SEVERITY, const char*> cases[] = { { RPT_SEVERITY_ERROR, "Type69=2\r\n" },
                                                       { RPT_SEVERITY_WARNING, "Type69=1\r\n" },
                                                       { RPT_SEVERITY_IGNORE, "Type69=0\r\n" } };

    for( const auto& [caseSeverity, expected] : cases )
    {
        const SEVERITY applied = caseSeverity;
        WRITTEN_DESIGN written( {}, wxEmptyString,
                                [applied]( SCHEMATIC& aSchematic )
                                {
                                    aSchematic.ErcSettings().SetSeverity( ERCE_PIN_NOT_CONNECTED, applied );
                                } );

        std::string text;
        wxFFile     file( written.m_directory + wxS( "/synthetic.PrjPcb" ), wxS( "rb" ) );
        wxString    content;
        BOOST_REQUIRE( file.IsOpened() && file.ReadAll( &content, wxConvUTF8 ) );
        text = std::string( content.utf8_str() );

        BOOST_CHECK_MESSAGE( text.find( expected ) != std::string::npos, "expected " << expected );
        BOOST_CHECK( text.find( "Type59=2\r\n" ) != std::string::npos );
        BOOST_CHECK( text.find( "Type70=2\r\n" ) != std::string::npos );
    }
}


/**
 * The anchor of a text has to survive the grid the importer reads coordinates on.  The importer
 * reduces the anchor to that grid and then adds the offset of the face's metrics back without
 * reducing it, so an anchor written as position - offset returns up to half a step out, and a
 * position near a step boundary moves a whole step.  That is what #311 was: a Cambria label whose
 * macOS metrics put it over the boundary, where the same label on Linux fell clear of it.
 */
BOOST_AUTO_TEST_CASE( AnchorSurvivesTheImportGrid )
{
    using ALTIUM_WRITING::anchorOnGrid;
    using ALTIUM_WRITING::onImportGrid;

    // the grid: rounded away from zero at a half step, as the importer rounds
    BOOST_CHECK_EQUAL( onImportGrid( 1784844 ), 1784840 );
    BOOST_CHECK_EQUAL( onImportGrid( 1784845 ), 1784850 );
    BOOST_CHECK_EQUAL( onImportGrid( -1784845 ), -1784850 );

    // what the importer makes of an anchor we wrote, given the offset it measures for itself
    auto reimported = []( int aAnchor, int aOffset )
    {
        return onImportGrid( aAnchor ) + aOffset;
    };

    // #311 itself, with the numbers the round trip gave: the offset is not a multiple of the grid
    BOOST_CHECK_EQUAL( onImportGrid( reimported( anchorOnGrid( 1784844, 5167 ), 5167 ) ), onImportGrid( 1784844 ) );

    // Offsets exactly half a step out are the case a plain rounding cannot place, since every grid
    // point plus such an offset lands on a half step.  Solving for the anchor must still return each
    // position to the grid point it reduces to now, whichever way the halves fall.
    for( int position = 1784830; position <= 1784869; ++position )
    {
        for( int offset : { 5165, 5175, -5165, -5175, 5, -5, 0, 5167, -5167 } )
        {
            BOOST_CHECK_EQUAL( onImportGrid( reimported( anchorOnGrid( position, offset ), offset ) ),
                               onImportGrid( position ) );
        }
    }
}


/*
 * Against Altium's own document (#942). Altium Designer 21.7.2 opened the writer's documents, but drew no symbol's
 * body, and its title block showed special strings by name. Each test below holds one property of the writer's
 * records to what Altium wrote in a document of its own.
 */


namespace
{

/// Altium's own document: the symbol of its reference library placed once, and one wire, made in Altium Designer
/// 21.7.2 from its defaults
std::vector<SCHDOC_RECORD> altiumReferenceRecords()
{
    return recordsOf( wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() )
                      + wxS( "/plugins/altium/altium-authored/ref-one-symbol.SchDoc" ) );
}


/// True for the records that draw a symbol's body
bool isGraphic( const SCHDOC_RECORD& aRecord )
{
    static const std::set<wxString> graphics = { wxS( "5" ),  wxS( "6" ),  wxS( "7" ),  wxS( "8" ), wxS( "10" ),
                                                 wxS( "11" ), wxS( "12" ), wxS( "13" ), wxS( "14" ) };
    return graphics.count( valueOf( aRecord, wxS( "RECORD" ) ) ) > 0;
}


/// The component records of a document, by the index the records they own name them by (the header has none)
std::map<wxString, const SCHDOC_RECORD*> componentsOf( const std::vector<SCHDOC_RECORD>& aRecords )
{
    std::map<wxString, const SCHDOC_RECORD*> components;

    for( size_t i = 1; i < aRecords.size(); i++ )
    {
        if( valueOf( aRecords[i], wxS( "RECORD" ) ) == wxS( "1" ) )
            components[wxString::Format( wxS( "%d" ), static_cast<int>( i ) - 1 )] = &aRecords[i];
    }

    return components;
}


/// A coordinate with its fraction, in Altium's units
double coordinateOf( const SCHDOC_RECORD& aRecord, const wxString& aKey )
{
    auto number = [&]( const wxString& aName )
    {
        wxString text = valueOf( aRecord, aName );
        return text == wxS( "<none>" ) ? 0.0 : wxAtof( text );
    };

    return number( aKey ) + number( aKey + wxS( "_FRAC" ) ) / 100000.0;
}


/// The sheet's own parameters, by name in upper case: the parameter records that no record owns
std::map<wxString, SCHDOC_RECORD> sheetParametersOf( const std::vector<SCHDOC_RECORD>& aRecords )
{
    std::map<wxString, SCHDOC_RECORD> parameters;

    for( const SCHDOC_RECORD& record : recordsOfKind( aRecords, 41 ) )
    {
        if( valueOf( record, wxS( "OWNERINDEX" ) ) == wxS( "<none>" ) )
            parameters[valueOf( record, wxS( "NAME" ) ).Upper()] = record;
    }

    return parameters;
}


/// The names an Altium special string reads: "='Rev: '+REVISION" reads REVISION, a text that is not one none
std::vector<wxString> specialStringNamesOf( const wxString& aText )
{
    std::vector<wxString> names;

    if( !aText.StartsWith( wxS( "=" ) ) )
        return names;

    bool isQuoted = false;

    for( const wxString& part : wxSplit( aText.Mid( 1 ), '+', '\0' ) )
    {
        if( !isQuoted && !part.StartsWith( wxS( "'" ) ) && !part.IsEmpty() )
            names.push_back( part );

        // A quoted text with a "+" in it is split too: count the quotes to know where it ends
        if( part.Freq( '\'' ) % 2 == 1 )
            isQuoted = !isQuoted;
    }

    return names;
}

} // namespace


/// Every graphic of Altium's placed symbol belongs to part 1, the part it shows. The writer gave a graphic KiCad draws
/// in every unit an OwnerPartId of -1, which Altium never writes and does not draw.
BOOST_AUTO_TEST_CASE( ComponentGraphicsBelongToAPartAsAltiumsDo )
{
    std::vector<SCHDOC_RECORD>               altium = altiumReferenceRecords();
    std::map<wxString, const SCHDOC_RECORD*> altiumComponents = componentsOf( altium );
    std::map<wxString, int>                  altiumParts;

    for( const SCHDOC_RECORD& record : altium )
    {
        if( isGraphic( record ) && altiumComponents.count( valueOf( record, wxS( "OWNERINDEX" ) ) ) )
            altiumParts[valueOf( record, wxS( "OWNERPARTID" ) )]++;
    }

    BOOST_CHECK( altiumParts == ( std::map<wxString, int>{ { wxS( "1" ), 4 } } ) );

    // The synthetic design's resistor has its body in every unit of one; its circuit, of two units, a polyline in both
    WRITTEN_DESIGN                           written;
    std::vector<SCHDOC_RECORD>               records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::map<wxString, const SCHDOC_RECORD*> components = componentsOf( records );
    std::map<wxString, std::set<wxString>>   partsByKind;
    int                                      graphics = 0;

    for( const SCHDOC_RECORD& record : records )
    {
        auto owner = components.find( valueOf( record, wxS( "OWNERINDEX" ) ) );

        if( !isGraphic( record ) || owner == components.end() )
            continue;

        graphics++;
        wxString part = valueOf( record, wxS( "OWNERPARTID" ) );
        int      partCount = wxAtoi( valueOf( *owner->second, wxS( "PARTCOUNT" ) ) ) - 1;

        BOOST_CHECK_MESSAGE( wxAtoi( part ) >= 1 && wxAtoi( part ) <= partCount,
                             "a graphic of " << valueOf( *owner->second, wxS( "LIBREFERENCE" ) ) << " in part "
                                             << part );

        partsByKind[valueOf( *owner->second, wxS( "LIBREFERENCE" ) ) + wxS( "/" ) + valueOf( record, wxS( "RECORD" ) )]
                .insert( part );
    }

    BOOST_CHECK_GT( graphics, 0 );
    BOOST_CHECK( partsByKind[wxS( "R/14" )] == std::set<wxString>( { wxS( "1" ) } ) );
    BOOST_CHECK( partsByKind[wxS( "IC/6" )] == std::set<wxString>( { wxS( "1" ), wxS( "2" ) } ) );
}


/// Altium's rectangle runs from its location, the lower left corner, to its corner, the upper right
BOOST_AUTO_TEST_CASE( ComponentRectanglesRunFromLowerLeftToUpperRightAsAltiumsDo )
{
    auto check = []( const std::vector<SCHDOC_RECORD>& aRecords, const std::string& aWho )
    {
        std::vector<SCHDOC_RECORD> rectangles = recordsOfKind( aRecords, 14 );
        BOOST_CHECK_GT( rectangles.size(), 0u );

        for( const SCHDOC_RECORD& rectangle : rectangles )
        {
            BOOST_CHECK_MESSAGE( coordinateOf( rectangle, wxS( "LOCATION.X" ) )
                                                 <= coordinateOf( rectangle, wxS( "CORNER.X" ) )
                                         && coordinateOf( rectangle, wxS( "LOCATION.Y" ) )
                                                    <= coordinateOf( rectangle, wxS( "CORNER.Y" ) ),
                                 aWho << ": a rectangle from " << coordinateOf( rectangle, wxS( "LOCATION.X" ) ) << ","
                                      << coordinateOf( rectangle, wxS( "LOCATION.Y" ) ) << " to "
                                      << coordinateOf( rectangle, wxS( "CORNER.X" ) ) << ","
                                      << coordinateOf( rectangle, wxS( "CORNER.Y" ) ) );
        }
    };

    check( altiumReferenceRecords(), "Altium" );

    WRITTEN_DESIGN written;
    check( written.Records( wxS( "synthetic.SchDoc" ) ), "writer" );
}


/// Every one of the sheet's parameters Altium writes has a text, "*" until it is given a value. The writer left the
/// text out of one with no value, and Altium showed a special string naming it, "=ORGANIZATION", as it is written.
BOOST_AUTO_TEST_CASE( SheetParametersAllCarryATextAsAltiumsDo )
{
    std::map<wxString, SCHDOC_RECORD> altium = sheetParametersOf( altiumReferenceRecords() );
    BOOST_CHECK_EQUAL( altium.size(), 27u );

    for( const auto& [name, record] : altium )
        BOOST_CHECK_MESSAGE( valueOf( record, wxS( "TEXT" ) ) == wxS( "*" ), "Altium's " << name );

    WRITTEN_DESIGN                    written;
    std::map<wxString, SCHDOC_RECORD> ours = sheetParametersOf( written.Records( wxS( "synthetic.SchDoc" ) ) );

    for( const auto& [name, record] : altium )
        BOOST_CHECK_MESSAGE( ours.count( name ), "no parameter " << name );

    for( const auto& [name, record] : ours )
        BOOST_CHECK_MESSAGE( valueOf( record, wxS( "TEXT" ) ) != wxS( "<none>" ), name << " has no text" );

    // Where the title block has no value, the parameter says what Altium's own say
    const TITLE_BLOCK&                 titleBlock = written.RootScreen().GetTitleBlock();
    const std::map<wxString, wxString> fields = {
        { wxS( "ORGANIZATION" ), titleBlock.GetCompany() }, { wxS( "DOCUMENTNUMBER" ), titleBlock.GetComment( 0 ) },
        { wxS( "ADDRESS1" ), titleBlock.GetComment( 1 ) },  { wxS( "ADDRESS2" ), titleBlock.GetComment( 2 ) },
        { wxS( "ADDRESS3" ), titleBlock.GetComment( 3 ) },  { wxS( "ADDRESS4" ), titleBlock.GetComment( 4 ) }
    };
    int unset = 0;

    for( const auto& [name, value] : fields )
    {
        if( !value.IsEmpty() )
            continue;

        unset++;
        BOOST_CHECK_EQUAL( valueOf( ours[name], wxS( "TEXT" ) ), valueOf( altium[name], wxS( "TEXT" ) ) );
    }

    BOOST_CHECK_GT( unset, 0 );
}


/// A title block text is a special string only where the sheet has a parameter for every name in it: Altium showed
/// "=KICAD_VERSION" as it is written. KiCad's own variables are written as KiCad shows them.
BOOST_AUTO_TEST_CASE( TitleBlockSpecialStringsNameOnlyTheSheetsParameters )
{
    DRAWING_SHEET_GUARD guard;
    DS_DATA_MODEL::GetTheInstance().SetDefaultLayout(); // KiCad's own, which names ${KICAD_VERSION} and ${PAPER}

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isDrawingSheetWritten = true;

    WRITTEN_DESIGN                    written( options );
    std::vector<SCHDOC_RECORD>        records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::map<wxString, SCHDOC_RECORD> parameters = sheetParametersOf( records );

    BOOST_REQUIRE_EQUAL( recordsOfKind( records, 39 ).size(), 1u );

    int specialStrings = 0;
    int plainTexts = 0;

    for( const SCHDOC_RECORD& label : recordsOfKind( records, 4 ) )
    {
        if( valueOf( label, wxS( "OWNERINDEX" ) ) != wxS( "1" ) )
            continue;

        wxString              text = valueOf( label, wxS( "TEXT" ) );
        std::vector<wxString> names = specialStringNamesOf( text );

        if( names.empty() )
            plainTexts++;
        else
            specialStrings++;

        for( const wxString& name : names )
            BOOST_CHECK_MESSAGE( parameters.count( name.Upper() ), "\"" << text << "\" names no parameter" );
    }

    // The title, the date and the like stay special strings; the version and the paper size are text
    BOOST_CHECK_GT( specialStrings, 0 );
    BOOST_CHECK_GT( plainTexts, 0 );
}


/// A port and a net label of one name on wires that do not touch are one net to KiCad and two to Altium, which joins
/// by name only net labels among themselves: the port's wire gets a net label too (#1241)
BOOST_AUTO_TEST_CASE( PortsJoinedByNameGetANetLabel )
{
    constexpr int MIL_100 = 25400;

    auto prepare = []( SCHEMATIC& aSchematic )
    {
        SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

        // far from what the synthetic sheet holds
        auto at = []( int aX, int aY )
        {
            return VECTOR2I( ( 200 + aX ) * MIL_100, ( 100 + aY ) * MIL_100 );
        };

        auto wire = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd )
        {
            SCH_LINE* line = new SCH_LINE( aStart, LAYER_WIRE );
            line->SetEndPoint( aEnd );
            screen->Append( line );
        };

        auto hierarchical = [&]( const VECTOR2I& aAt, const wxString& aName )
        {
            screen->Append( new SCH_HIERLABEL( aAt, aName ) );
        };

        auto local = [&]( const VECTOR2I& aAt, const wxString& aName )
        {
            screen->Append( new SCH_LABEL( aAt, aName ) );
        };

        // a port and a label apart: the port's wire is labelled
        wire( at( 0, 0 ), at( 10, 0 ) );
        hierarchical( at( 0, 0 ), wxS( "APART" ) );
        wire( at( 0, 2 ), at( 10, 2 ) );
        local( at( 10, 2 ), wxS( "APART" ) );

        // a port and a label on one wire: nothing to add
        wire( at( 0, 4 ), at( 10, 4 ) );
        hierarchical( at( 0, 4 ), wxS( "TOGETHER" ) );
        local( at( 10, 4 ), wxS( "TOGETHER" ) );

        // two ports of one name: each wire is labelled
        wire( at( 0, 6 ), at( 10, 6 ) );
        hierarchical( at( 0, 6 ), wxS( "TWICE" ) );
        wire( at( 0, 8 ), at( 10, 8 ) );
        hierarchical( at( 0, 8 ), wxS( "TWICE" ) );

        // a port with no wire, lying on nothing: the label is at its own point
        hierarchical( at( 0, 10 ), wxS( "BARE" ) );
        wire( at( 0, 12 ), at( 10, 12 ) );
        local( at( 0, 12 ), wxS( "BARE" ) );

        // a port alone, and a label alone
        wire( at( 0, 14 ), at( 10, 14 ) );
        hierarchical( at( 0, 14 ), wxS( "LONELY" ) );

        // a port and a sheet entry of one name are two nets to KiCad as well: nothing to add
        wire( at( 0, 18 ), at( 10, 18 ) );
        hierarchical( at( 0, 18 ), wxS( "ENTRY_PORT" ) );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET*     sheet = static_cast<SCH_SHEET*>( item );
            const VECTOR2I entry( sheet->GetPosition().x + sheet->GetSize().x, sheet->GetPosition().y + 419100 );

            SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( sheet, entry, wxS( "ENTRY_PORT" ) );
            pin->SetSide( SHEET_SIDE::RIGHT );
            pin->SetPosition( entry );
            sheet->AddPin( pin );
            wire( entry, entry + VECTOR2I( 4 * MIL_100, 0 ) );
        }

        // a sheet entry and a label apart are two nets to KiCad as well: nothing to add
        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET*     sheet = static_cast<SCH_SHEET*>( item );
            const VECTOR2I entry( sheet->GetPosition().x + sheet->GetSize().x, sheet->GetPosition().y + 165100 );

            SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( sheet, entry, wxS( "ENTRY" ) );
            pin->SetSide( SHEET_SIDE::RIGHT );
            pin->SetPosition( entry );
            sheet->AddPin( pin );
            wire( entry, entry + VECTOR2I( 4 * MIL_100, 0 ) );
        }

        wire( at( 0, 16 ), at( 10, 16 ) );
        local( at( 0, 16 ), wxS( "ENTRY" ) );

        // a global label and a net label of one name on a sheet are one net to KiCad
        wire( at( 0, 18 ), at( 10, 18 ) );
        screen->Append( new SCH_GLOBALLABEL( at( 0, 18 ), wxS( "BOTH_KINDS" ) ) );
        wire( at( 0, 20 ), at( 10, 20 ) );
        local( at( 0, 20 ), wxS( "BOTH_KINDS" ) );

        aSchematic.RebuildConnectivity();
    };

    WRITTEN_DESIGN             written( {}, wxEmptyString, prepare );
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    auto numberOf = []( const SCHDOC_RECORD& aRecord, const wxString& aKey )
    {
        long value = 0;
        valueOf( aRecord, aKey ).ToLong( &value );
        return value;
    };

    std::multimap<wxString, std::pair<long, long>> labels;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 25 ) )
    {
        wxString text = valueOf( record, wxS( "TEXT" ) );

        if( text == wxS( "APART" ) || text == wxS( "TOGETHER" ) || text == wxS( "TWICE" ) || text == wxS( "BARE" )
            || text == wxS( "LONELY" ) || text == wxS( "ENTRY" ) || text == wxS( "BOTH_KINDS" )
            || text == wxS( "ENTRY_PORT" ) )
        {
            labels.emplace( text, std::make_pair( numberOf( record, wxS( "LOCATION.X" ) ),
                                                  numberOf( record, wxS( "LOCATION.Y" ) ) ) );
        }
    }

    BOOST_CHECK_EQUAL( labels.count( wxS( "ENTRY_PORT" ) ), 0u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "APART" ) ), 2u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "TOGETHER" ) ), 1u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "TWICE" ) ), 2u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "BARE" ) ), 2u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "LONELY" ) ), 0u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "ENTRY" ) ), 1u );
    BOOST_CHECK_EQUAL( labels.count( wxS( "BOTH_KINDS" ) ), 2u );

    // Each label is on a line of its own name's wires: no two of one name at one height
    for( const wxString& name : { wxString( wxS( "APART" ) ), wxString( wxS( "TWICE" ) ), wxString( wxS( "BARE" ) ) } )
    {
        std::set<long> heights;

        for( auto [it, end] = labels.equal_range( name ); it != end; ++it )
            heights.insert( it->second.second );

        BOOST_CHECK_EQUAL( heights.size(), 2u );
    }
}


namespace
{

void addLine( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd, SCH_LAYER_ID aLayer )
{
    SCH_LINE* added = new SCH_LINE( aStart, aLayer );
    added->SetEndPoint( aEnd );
    aScreen->Append( added );
}


/**
 * A member drawn off a bus: an entry, a wire with the net's name, and the first pin of a copy of R3 at its end. The
 * name is a net label, or with \a aIsPort a hierarchical label.
 */
void addTap( SCHEMATIC& aSchematic, SCH_SCREEN* aScreen, const SCH_SHEET_PATH& aPath, const VECTOR2I& aOnBus,
             const wxString& aNet, const wxString& aReference, bool aIsPort = false )
{
    constexpr int G = SYNTHETIC_DESIGN::GRID;

    SCH_SHEET_PATH topPath;
    topPath.push_back( aSchematic.GetTopLevelSheets()[0] );
    SCH_SYMBOL* resistor = nullptr;

    for( SCH_ITEM* item : aSchematic.GetTopLevelSheets()[0]->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
    {
        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

        if( symbol->GetRef( &topPath, false ) == wxS( "R3" ) )
            resistor = symbol;
    }

    BOOST_REQUIRE( resistor );
    aScreen->Append( new SCH_BUS_WIRE_ENTRY( aOnBus, 1 ) );

    const VECTOR2I start = aOnBus + VECTOR2I( 2 * G, -2 * G );
    const VECTOR2I end = start + VECTOR2I( 20 * G, 0 );
    addLine( aScreen, start, end, LAYER_WIRE );

    if( aIsPort )
        aScreen->Append( new SCH_HIERLABEL( start, aNet ) );
    else
        aScreen->Append( new SCH_LABEL( start, aNet ) );

    SCH_SYMBOL* copy = new SCH_SYMBOL( *resistor );
    const_cast<KIID&>( copy->m_Uuid ) = KIID();

    for( const std::unique_ptr<SCH_PIN>& pin : copy->GetRawPins() )
        const_cast<KIID&>( pin->m_Uuid ) = KIID();

    copy->AddHierarchicalReference( aPath.Path(), aReference, 1 );
    copy->GetField( FIELD_T::REFERENCE )->SetText( aReference );

    for( SCH_PIN* pin : copy->GetPins( &aPath ) )
    {
        if( pin->GetNumber() == wxS( "1" ) )
            copy->Move( end - pin->GetPosition() );
    }

    aScreen->Append( copy );
}


void addBusAlias( SCHEMATIC& aSchematic, const wxString& aName, const std::vector<wxString>& aMembers )
{
    std::shared_ptr<BUS_ALIAS> alias = std::make_shared<BUS_ALIAS>();
    alias->SetName( aName );

    for( const wxString& member : aMembers )
        alias->AddMember( member );

    aSchematic.AddBusAlias( alias );
}


/**
 * A group bus of an alias through a sheet entry of "Sub", tapped on both sheets by a resistor on one net of it, and on
 * "Sub" a group bus of listed members which stays there.
 */
void addGroupBuses( SCHEMATIC& aSchematic )
{
    constexpr int G = SYNTHETIC_DESIGN::GRID;

    addBusAlias( aSchematic, wxS( "DPHY" ), { wxS( "CLK" ), wxS( "D0" ) } );

    SCH_SHEET*  root = aSchematic.GetTopLevelSheets()[0];
    SCH_SCREEN* top = root->GetScreen();
    SCH_SHEET*  sub = nullptr;

    for( SCH_ITEM* item : top->Items().OfType( SCH_SHEET_T ) )
        sub = static_cast<SCH_SHEET*>( item );

    BOOST_REQUIRE( sub );

    SCH_SHEET_PATH topPath;
    topPath.push_back( root );
    SCH_SHEET_PATH subPath = topPath;
    subPath.push_back( sub );

    const VECTOR2I entry( 1778000, 1003300 );

    SCH_SHEET_PIN* sheetPin = new SCH_SHEET_PIN( sub, entry, wxS( "DP0{DPHY}" ) );
    sheetPin->SetSide( SHEET_SIDE::RIGHT );
    sheetPin->SetPosition( entry );
    sub->AddPin( sheetPin );
    addLine( top, entry, entry + VECTOR2I( 30 * G, 0 ), LAYER_BUS );
    addTap( aSchematic, top, topPath, entry + VECTOR2I( 20 * G, 0 ), wxS( "DP0.CLK" ), wxS( "R90" ) );

    SCH_SCREEN*    child = sub->GetScreen();
    const VECTOR2I port( 200 * G, 200 * G );

    child->Append( new SCH_HIERLABEL( port, wxS( "DP0{DPHY}" ) ) );
    addLine( child, port, port + VECTOR2I( 40 * G, 0 ), LAYER_BUS );
    addTap( aSchematic, child, subPath, port + VECTOR2I( 10 * G, 0 ), wxS( "DP0.CLK" ), wxS( "R91" ) );

    // a second group bus, drawn off the 50 mil grid
    const VECTOR2I offGrid( 200 * G + 1778, 280 * G + 1778 );

    child->Append( new SCH_HIERLABEL( offGrid, wxS( "DP1{DPHY}" ) ) );
    addLine( child, offGrid, offGrid + VECTOR2I( 40 * G, 0 ), LAYER_BUS );
    addTap( aSchematic, child, subPath, offGrid + VECTOR2I( 10 * G, 0 ), wxS( "DP1.CLK" ), wxS( "R92" ) );

    const VECTOR2I local( 200 * G, 240 * G );
    addLine( child, local, local + VECTOR2I( 40 * G, 0 ), LAYER_BUS );
    child->Append( new SCH_LABEL( local, wxS( "SPI{SCK MOSI}" ) ) );

    aSchematic.RebuildConnectivity();
}


/**
 * One bus under several names: on the top sheet an alias's group joined to a sheet entry that lists the nets, on "Sub"
 * the port, a bus label that lists them the other way round, and a member whose wire is named by a hierarchical label
 * alone.
 */
void addRenamedGroupBus( SCHEMATIC& aSchematic )
{
    constexpr int G = SYNTHETIC_DESIGN::GRID;

    addBusAlias( aSchematic, wxS( "I2C" ), { wxS( "SCL" ), wxS( "SDA" ) } );

    SCH_SHEET*  root = aSchematic.GetTopLevelSheets()[0];
    SCH_SCREEN* top = root->GetScreen();
    SCH_SHEET*  sub = nullptr;

    for( SCH_ITEM* item : top->Items().OfType( SCH_SHEET_T ) )
        sub = static_cast<SCH_SHEET*>( item );

    BOOST_REQUIRE( sub );

    SCH_SHEET_PATH topPath;
    topPath.push_back( root );
    SCH_SHEET_PATH subPath = topPath;
    subPath.push_back( sub );

    const VECTOR2I entry( 1778000, 1003300 );

    SCH_SHEET_PIN* sheetPin = new SCH_SHEET_PIN( sub, entry, wxS( "BUS{SCL SDA}" ) );
    sheetPin->SetSide( SHEET_SIDE::RIGHT );
    sheetPin->SetPosition( entry );
    sub->AddPin( sheetPin );
    addLine( top, entry, entry + VECTOR2I( 30 * G, 0 ), LAYER_BUS );
    top->Append( new SCH_LABEL( entry + VECTOR2I( 30 * G, 0 ), wxS( "SENSOR{I2C}" ) ) );
    addTap( aSchematic, top, topPath, entry + VECTOR2I( 20 * G, 0 ), wxS( "SENSOR.SDA" ), wxS( "R90" ) );

    SCH_SCREEN*    child = sub->GetScreen();
    const VECTOR2I port( 200 * G, 200 * G );

    child->Append( new SCH_HIERLABEL( port, wxS( "BUS{SCL SDA}" ) ) );
    addLine( child, port, port + VECTOR2I( 80 * G, 0 ), LAYER_BUS );
    child->Append( new SCH_LABEL( port + VECTOR2I( 80 * G, 0 ), wxS( "BUS{SDA SCL}" ) ) );
    addTap( aSchematic, child, subPath, port + VECTOR2I( 10 * G, 0 ), wxS( "BUS.SCL" ), wxS( "R91" ), true );
    addTap( aSchematic, child, subPath, port + VECTOR2I( 40 * G, 0 ), wxS( "BUS.SDA" ), wxS( "R92" ) );

    aSchematic.RebuildConnectivity();
}


/// A group bus whose members "Sub" uses only as a vector bus of the same names
void addGroupBusUsedAsAVector( SCHEMATIC& aSchematic )
{
    constexpr int G = SYNTHETIC_DESIGN::GRID;

    SCH_SHEET*  root = aSchematic.GetTopLevelSheets()[0];
    SCH_SCREEN* top = root->GetScreen();
    SCH_SHEET*  sub = nullptr;

    for( SCH_ITEM* item : top->Items().OfType( SCH_SHEET_T ) )
        sub = static_cast<SCH_SHEET*>( item );

    BOOST_REQUIRE( sub );

    const VECTOR2I entry( 1778000, 1003300 );

    SCH_SHEET_PIN* sheetPin = new SCH_SHEET_PIN( sub, entry, wxS( "A{D0 D1}" ) );
    sheetPin->SetSide( SHEET_SIDE::RIGHT );
    sheetPin->SetPosition( entry );
    sub->AddPin( sheetPin );
    addLine( top, entry, entry + VECTOR2I( 30 * G, 0 ), LAYER_BUS );

    SCH_SCREEN*    child = sub->GetScreen();
    const VECTOR2I port( 200 * G, 200 * G );

    child->Append( new SCH_HIERLABEL( port, wxS( "A{D0 D1}" ) ) );
    addLine( child, port, port + VECTOR2I( 40 * G, 0 ), LAYER_BUS );

    const VECTOR2I vector( 200 * G, 240 * G );
    addLine( child, vector, vector + VECTOR2I( 40 * G, 0 ), LAYER_BUS );
    child->Append( new SCH_LABEL( vector, wxS( "A.D[0..1]" ) ) );

    aSchematic.RebuildConnectivity();
}


/// The records of the stream that holds a document's signal harnesses, the header first
std::vector<SCHDOC_RECORD> harnessRecordsOf( const wxString& aFile )
{
    ALTIUM_COMPOUND_FILE            file( aFile );
    const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Additional" } );
    BOOST_REQUIRE( entry );

    ALTIUM_BINARY_PARSER       reader( file, entry );
    std::vector<SCHDOC_RECORD> records;

    while( reader.GetRemainingBytes() > 0 )
        records.push_back( reader.ReadProperties() );

    return records;
}

} // namespace


/// Altium carries a group of differently named nets from sheet to sheet as a signal harness: connectors, typed ports
/// and sheet entries, harness lines and the project's file of the types (#1240)
BOOST_AUTO_TEST_CASE( GroupBusesAreWrittenAsSignalHarnesses )
{
    WRITTEN_DESIGN written( {}, wxEmptyString, addGroupBuses );

    wxString harnessFile = written.m_directory + wxS( "/synthetic.Harness" );
    BOOST_REQUIRE( wxFileExists( harnessFile ) );

    wxFFile  file( harnessFile, wxS( "rb" ) );
    wxString text;
    BOOST_REQUIRE( file.ReadAll( &text ) );
    BOOST_CHECK_EQUAL( text, wxS( "DPHY=CLK,D0\r\n" ) );

    wxFFile  project( written.m_directory + wxS( "/synthetic.PrjPcb" ), wxS( "rb" ) );
    wxString listed;
    BOOST_REQUIRE( project.ReadAll( &listed ) );
    BOOST_CHECK( listed.Contains( wxS( "DocumentPath=synthetic.Harness\r\n" ) ) );

    for( const wxString& name : { wxString( wxS( "synthetic.SchDoc" ) ), wxString( wxS( "sub.SchDoc" ) ) } )
    {
        BOOST_TEST_CONTEXT( name )
        {
            std::vector<SCHDOC_RECORD> harness = harnessRecordsOf( written.m_directory + wxS( "/" ) + name );

            BOOST_CHECK_EQUAL( valueOf( harness[0], wxS( "WEIGHT" ) ),
                               wxString::Format( wxS( "%zu" ), harness.size() - 1 ) );

            std::vector<SCHDOC_RECORD> connectors = recordsOfKind( harness, 215 );
            std::vector<SCHDOC_RECORD> entries = recordsOfKind( harness, 216 );
            std::vector<SCHDOC_RECORD> types = recordsOfKind( harness, 217 );

            const size_t buses = name == wxS( "sub.SchDoc" ) ? 2 : 1;

            BOOST_REQUIRE_EQUAL( connectors.size(), buses );
            BOOST_REQUIRE_EQUAL( entries.size(), 2 * buses );
            BOOST_REQUIRE_EQUAL( types.size(), buses );

            // a harness line turns at right angles, whatever grid its bus is drawn on
            for( const SCHDOC_RECORD& bundle : recordsOfKind( harness, 218 ) )
            {
                long count = 0;
                valueOf( bundle, wxS( "LOCATIONCOUNT" ) ).ToLong( &count );

                for( long i = 1; i < count; i++ )
                {
                    const wxString here = wxString::Format( wxS( "%ld" ), i );
                    const wxString next = wxString::Format( wxS( "%ld" ), i + 1 );

                    BOOST_CHECK( ( valueOf( bundle, wxS( "X" ) + here ) == valueOf( bundle, wxS( "X" ) + next )
                                   && valueOf( bundle, wxS( "X" ) + here + wxS( "_FRAC" ) )
                                              == valueOf( bundle, wxS( "X" ) + next + wxS( "_FRAC" ) ) )
                                 || ( valueOf( bundle, wxS( "Y" ) + here ) == valueOf( bundle, wxS( "Y" ) + next )
                                      && valueOf( bundle, wxS( "Y" ) + here + wxS( "_FRAC" ) )
                                                 == valueOf( bundle, wxS( "Y" ) + next + wxS( "_FRAC" ) ) ) );
                }
            }
            BOOST_CHECK_GE( recordsOfKind( harness, 218 ).size(), 2u );
            BOOST_CHECK_EQUAL( valueOf( connectors[0], wxS( "HARNESSCONNECTORSIDE" ) ), wxS( "1" ) );
            BOOST_CHECK_EQUAL( valueOf( entries[0], wxS( "NAME" ) ), wxS( "CLK" ) );
            BOOST_CHECK_EQUAL( valueOf( entries[1], wxS( "NAME" ) ), wxS( "D0" ) );
            BOOST_CHECK_EQUAL( valueOf( entries[1], wxS( "DISTANCEFROMTOP" ) ), wxS( "2" ) );
            BOOST_CHECK_EQUAL( valueOf( types[0], wxS( "TEXT" ) ), wxS( "DPHY" ) );

            std::vector<SCHDOC_RECORD> records = written.Records( name );
            std::set<wxString>         labels;

            for( const SCHDOC_RECORD& label : recordsOfKind( records, 25 ) )
                labels.insert( valueOf( label, wxS( "TEXT" ) ) );

            // the entries' nets, the tapped wire's name, and the harness named after the bus
            BOOST_CHECK( labels.count( wxS( "DP0.CLK" ) ) );
            BOOST_CHECK( labels.count( wxS( "DP0.D0" ) ) );
            BOOST_CHECK( labels.count( wxS( "DP0" ) ) );
            BOOST_CHECK( !labels.count( wxS( "DP0{DPHY}" ) ) );
        }
    }

    std::vector<SCHDOC_RECORD> entries = recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 16 );
    std::vector<SCHDOC_RECORD> ports = recordsOfKind( written.Records( wxS( "sub.SchDoc" ) ), 18 );
    int                        typed = 0;

    for( const std::vector<SCHDOC_RECORD>* records : { &entries, &ports } )
    {
        for( const SCHDOC_RECORD& record : *records )
        {
            if( valueOf( record, wxS( "NAME" ) ) == wxS( "DP0" ) )
            {
                BOOST_CHECK_EQUAL( valueOf( record, wxS( "HARNESSTYPE" ) ), wxS( "DPHY" ) );
                typed++;
            }
        }
    }

    BOOST_CHECK_EQUAL( typed, 2 );

    // on "Sub" the tap's entry is not drawn onto the harness, and the bus which stays on its sheet is drawn as before
    std::vector<SCHDOC_RECORD> child = written.Records( wxS( "sub.SchDoc" ) );
    BOOST_CHECK( recordsOfKind( child, 37 ).empty() );
    BOOST_CHECK_EQUAL( recordsOfKind( child, 26 ).size(), 1u );
}


BOOST_AUTO_TEST_CASE( OneGroupBusUnderSeveralNamesIsOneHarnessType )
{
    WRITTEN_DESIGN written( {}, wxEmptyString, addRenamedGroupBus );

    wxFFile  file( written.m_directory + wxS( "/synthetic.Harness" ), wxS( "rb" ) );
    wxString text;
    BOOST_REQUIRE( file.ReadAll( &text ) );

    // one type, whichever name it was given first, and both the entry and the port are of it
    BOOST_CHECK_EQUAL( text.Freq( '\n' ), 1 );
    const wxString type = text.BeforeFirst( '=' );

    std::vector<SCHDOC_RECORD> entries = recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 16 );
    std::vector<SCHDOC_RECORD> ports = recordsOfKind( written.Records( wxS( "sub.SchDoc" ) ), 18 );
    int                        typed = 0;

    for( const std::vector<SCHDOC_RECORD>* records : { &entries, &ports } )
    {
        for( const SCHDOC_RECORD& record : *records )
        {
            if( valueOf( record, wxS( "NAME" ) ) == wxS( "BUS" ) )
            {
                BOOST_CHECK_EQUAL( valueOf( record, wxS( "HARNESSTYPE" ) ), type );
                typed++;
            }
        }
    }

    BOOST_CHECK_EQUAL( typed, 2 );

    // the wire named by a hierarchical label alone has a net label of its own, besides that on the connector's entry
    int labels = 0;

    for( const SCHDOC_RECORD& label : recordsOfKind( written.Records( wxS( "sub.SchDoc" ) ), 25 ) )
        labels += valueOf( label, wxS( "TEXT" ) ) == wxS( "BUS.SCL" );

    BOOST_CHECK_EQUAL( labels, 2 );
}


BOOST_AUTO_TEST_CASE( OneGroupBusUnderSeveralNamesReadsBackWithItsNets )
{
    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_renamed" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    SETTINGS_MANAGER settings;
    SYNTHETIC_DESIGN design( settings, directory );
    addRenamedGroupBus( design.Schematic() );

    SCH_COMPARISON result = roundTripBuilt( design.Schematic(), directory );
    report( "renamed group bus", result );

    BOOST_CHECK_GT( result.m_netsCompared, 4 );
    BOOST_CHECK_EQUAL( result.m_netlistsDiffer, 0 );

    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
}


BOOST_AUTO_TEST_CASE( GroupBusUsedAsAVectorBusIsBrokenOut )
{
    WRITTEN_DESIGN written( {}, wxEmptyString, addGroupBusUsedAsAVector );

    // without the connector the vector bus has nothing to be joined to the harness by
    std::vector<SCHDOC_RECORD> harness = harnessRecordsOf( written.m_directory + wxS( "/sub.SchDoc" ) );
    BOOST_CHECK_EQUAL( recordsOfKind( harness, 215 ).size(), 1u );

    std::set<wxString> labels;

    for( const SCHDOC_RECORD& label : recordsOfKind( written.Records( wxS( "sub.SchDoc" ) ), 25 ) )
        labels.insert( valueOf( label, wxS( "TEXT" ) ) );

    BOOST_CHECK( labels.count( wxS( "A.D0" ) ) );
    BOOST_CHECK( labels.count( wxS( "A.D1" ) ) );
}


BOOST_AUTO_TEST_CASE( ABusIsTiedToItsWiresByANetLabel )
{
    constexpr int MIL_100 = 25400;

    auto prepare = []( SCHEMATIC& aSchematic )
    {
        SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

        // far from what the synthetic sheet holds
        auto at = []( int aX, int aY )
        {
            return VECTOR2I( ( 200 + aX ) * MIL_100, ( 100 + aY ) * MIL_100 );
        };

        auto bus = [&]( int aY, const wxString& aPort )
        {
            addLine( screen, at( 0, aY ), at( 10, aY ), LAYER_BUS );
            screen->Append( new SCH_HIERLABEL( at( 0, aY ), aPort ) );
        };

        auto busLabel = [&]( int aY, const wxString& aName )
        {
            screen->Append( new SCH_LABEL( at( 10, aY ), aName ) );
        };

        // a wire of one member, which joins the bus of its sheet by its name
        auto member = [&]( int aY, const wxString& aName )
        {
            addLine( screen, at( 20, aY ), at( 25, aY ), LAYER_WIRE );
            screen->Append( new SCH_LABEL( at( 20, aY ), aName ) );
        };

        bus( 0, wxS( "ADR[2..6]" ) );
        member( 0, wxS( "ADR3" ) );

        // a bus whose members the sheet does not use only passes through
        bus( 2, wxS( "PASS[0..3]" ) );

        bus( 4, wxS( "NAMED[0..7]" ) );
        busLabel( 4, wxS( "NAMED[0..7]" ) );
        member( 4, wxS( "NAMED1" ) );

        // the wires are named by the bus's label, whatever the port is called and wherever its range starts
        bus( 6, wxS( "OUTER[0..7]" ) );
        busLabel( 6, wxS( "INNER[8..15]" ) );
        member( 6, wxS( "INNER9" ) );

        // Altium matches members first to first, so a reversed range is written ascending
        bus( 8, wxS( "BACK[7..0]" ) );
        busLabel( 8, wxS( "BACK[7..0]" ) );

        // a port on no bus whose members the sheet uses gets a short bus and a label on it; one whose members it does
        // not use gets neither
        screen->Append( new SCH_HIERLABEL( at( 0, 10 ), wxS( "BARE[0..3]" ) ) );
        member( 10, wxS( "BARE1" ) );
        screen->Append( new SCH_HIERLABEL( at( 0, 14 ), wxS( "LONE[0..3]" ) ) );

        // two names on one bus join by position, which only lengths that differ can spoil
        bus( 16, wxS( "TWIN[0..3]" ) );
        busLabel( 16, wxS( "TWIN[0..3]" ) );
        screen->Append( new SCH_LABEL( at( 5, 16 ), wxS( "OTHER[4..7]" ) ) );
        bus( 18, wxS( "LONG[0..3]" ) );
        busLabel( 18, wxS( "LONG[0..3]" ) );
        screen->Append( new SCH_LABEL( at( 5, 18 ), wxS( "SHORT[0..1]" ) ) );

        // a bus from a sheet entry to wires of its members. The sheets first: appending would upset the walk
        std::vector<SCH_SHEET*> sheets;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
            sheets.push_back( static_cast<SCH_SHEET*>( item ) );

        for( SCH_SHEET* sheet : sheets )
        {
            const VECTOR2I entry( sheet->GetPosition().x + sheet->GetSize().x, sheet->GetPosition().y + 152400 );

            SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( sheet, entry, wxS( "ENTRY[0..1]" ) );
            pin->SetSide( SHEET_SIDE::RIGHT );
            pin->SetPosition( entry );
            sheet->AddPin( pin );
            addLine( screen, entry, entry + VECTOR2I( 4 * MIL_100, 0 ), LAYER_BUS );
        }

        member( 12, wxS( "ENTRY0" ) );

        aSchematic.RebuildConnectivity();
    };

    WRITTEN_DESIGN             written( {}, wxEmptyString, prepare );
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    std::multiset<wxString> labels;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 25 ) )
    {
        // the synthetic sheet has a bus of its own, D[0..1]
        if( const wxString text = valueOf( record, wxS( "TEXT" ) );
            text.Contains( wxS( ".." ) ) && !text.StartsWith( wxS( "D[" ) ) )
        {
            labels.insert( text );
        }
    }

    const std::multiset<wxString> expected = { wxS( "ADR[2..6]" ),   wxS( "BACK[0..7]" ),   wxS( "BARE[0..3]" ),
                                               wxS( "ENTRY[0..1]" ), wxS( "INNER[8..15]" ), wxS( "LONG[0..3]" ),
                                               wxS( "NAMED[0..7]" ), wxS( "OTHER[4..7]" ),  wxS( "SHORT[0..1]" ),
                                               wxS( "TWIN[0..3]" ) };

    BOOST_CHECK_EQUAL_COLLECTIONS( labels.begin(), labels.end(), expected.begin(), expected.end() );

    // the short bus runs from the port to the label
    auto point = []( const SCHDOC_RECORD& aRecord, const wxString& aX, const wxString& aY )
    {
        return valueOf( aRecord, aX ) + wxS( "." ) + valueOf( aRecord, aX + wxS( "_FRAC" ) ) + wxS( "," )
               + valueOf( aRecord, aY ) + wxS( "." ) + valueOf( aRecord, aY + wxS( "_FRAC" ) );
    };

    wxString portAt;
    wxString labelAt;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 18 ) )
    {
        if( valueOf( record, wxS( "NAME" ) ) == wxS( "BARE[0..3]" ) )
            portAt = point( record, wxS( "LOCATION.X" ), wxS( "LOCATION.Y" ) );
    }

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 25 ) )
    {
        if( valueOf( record, wxS( "TEXT" ) ) == wxS( "BARE[0..3]" ) )
            labelAt = point( record, wxS( "LOCATION.X" ), wxS( "LOCATION.Y" ) );
    }

    int stubs = 0;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 26 ) )
    {
        const wxString first = point( record, wxS( "X1" ), wxS( "Y1" ) );
        const wxString second = point( record, wxS( "X2" ), wxS( "Y2" ) );

        if( ( first == portAt && second == labelAt ) || ( first == labelAt && second == portAt ) )
            stubs++;
    }

    BOOST_CHECK_EQUAL( stubs, 1 );

    std::set<wxString> ports;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 18 ) )
        ports.insert( valueOf( record, wxS( "NAME" ) ) );

    BOOST_CHECK( ports.count( wxS( "BACK[0..7]" ) ) );

    std::vector<wxString> warned;

    for( const auto& [what, count] : written.m_omissions )
    {
        if( const wxString text = wxString::FromUTF8( what ); text.Contains( wxS( "two names" ) ) )
            warned.push_back( text );
    }

    BOOST_REQUIRE_EQUAL( warned.size(), 1u );
    BOOST_CHECK( warned[0].Contains( wxS( "LONG[0..3], SHORT[0..1]" ) ) );
}


BOOST_AUTO_TEST_CASE( ASheetEntryIsWrittenOnItsWire )
{
    // Altium's coordinates are finer than KiCad's, so an entry placed by its distance from the top of the symbol
    // must take that distance between the two coordinates as they are written, or it misses its wire
    auto prepare = []( SCHEMATIC& aSchematic )
    {
        SCH_SCREEN*             screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();
        std::vector<SCH_SHEET*> sheets;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
            sheets.push_back( static_cast<SCH_SHEET*>( item ) );

        for( SCH_SHEET* sheet : sheets )
        {
            // off the mil grid, as a drawing in millimeters is
            sheet->Move( VECTOR2I( 1230, 770 ) );

            // distances which rounding by themselves would put a step off
            const std::vector<int> distances = { 1320, 2490, 11480, 12650, 21640, 22810, 31800, 32970 };

            for( int i = 1; i <= 8; i++ )
            {
                const VECTOR2I entry( sheet->GetPosition().x + sheet->GetSize().x,
                                      sheet->GetPosition().y + distances[i - 1] );

                SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( sheet, entry, wxString::Format( wxS( "OFFGRID%d" ), i ) );
                pin->SetSide( SHEET_SIDE::RIGHT );
                pin->SetPosition( entry );
                sheet->AddPin( pin );
                addLine( screen, entry, entry + VECTOR2I( 25400, 0 ), LAYER_WIRE );
            }
        }

        aSchematic.RebuildConnectivity();
    };

    WRITTEN_DESIGN             written( {}, wxEmptyString, prepare );
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    // in hundred-thousandths of an Altium unit, exact
    auto number = []( const SCHDOC_RECORD& aRecord, const wxString& aKey, const wxString& aFraction )
    {
        long whole = 0;
        long fraction = 0;
        valueOf( aRecord, aKey ).ToLong( &whole );
        valueOf( aRecord, aKey + aFraction ).ToLong( &fraction );
        return int64_t( whole ) * 100000 + fraction;
    };

    std::set<std::pair<int64_t, int64_t>> ends;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 27 ) )
    {
        for( const wxString& end : { wxString( wxS( "1" ) ), wxString( wxS( "2" ) ) } )
        {
            ends.emplace( number( record, wxS( "X" ) + end, wxS( "_FRAC" ) ),
                          number( record, wxS( "Y" ) + end, wxS( "_FRAC" ) ) );
        }
    }

    int entries = 0;

    for( const SCHDOC_RECORD& symbol : recordsOfKind( records, 15 ) )
    {
        for( const SCHDOC_RECORD& entry : recordsOfKind( records, 16 ) )
        {
            if( !valueOf( entry, wxS( "NAME" ) ).StartsWith( wxS( "OFFGRID" ) ) )
                continue;

            long whole = 0;
            long fraction = 0;
            valueOf( entry, wxS( "DISTANCEFROMTOP" ) ).ToLong( &whole );
            valueOf( entry, wxS( "DISTANCEFROMTOP_FRAC1" ) ).ToLong( &fraction );

            const int64_t x = number( symbol, wxS( "LOCATION.X" ), wxS( "_FRAC" ) )
                              + number( symbol, wxS( "XSIZE" ), wxS( "_FRAC" ) );
            const int64_t y =
                    number( symbol, wxS( "LOCATION.Y" ), wxS( "_FRAC" ) ) - ( int64_t( whole ) * 1000000 + fraction );

            entries++;
            BOOST_CHECK_MESSAGE( ends.count( { x, y } ), "no wire ends at entry " << valueOf( entry, wxS( "NAME" ) ) );
        }
    }

    BOOST_CHECK_EQUAL( entries, 8 );
}


BOOST_AUTO_TEST_CASE( AShortBusKeepsClearOfTheOthersAndOfPorts )
{
    constexpr int MIL_50 = 12700;

    auto prepare = []( SCHEMATIC& aSchematic )
    {
        SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

        // far from what the synthetic sheet holds, in steps of 50 mil
        auto at = []( int aX, int aY )
        {
            return VECTOR2I( ( 400 + aX ) * MIL_50, ( 200 + aY ) * MIL_50 );
        };

        auto port = [&]( const VECTOR2I& aAt, const wxString& aName, SPIN_STYLE::SPIN aSpin )
        {
            SCH_HIERLABEL* label = new SCH_HIERLABEL( aAt, aName );
            label->SetSpinStyle( aSpin );
            screen->Append( label );
        };

        auto member = [&]( int aY, const wxString& aName )
        {
            addLine( screen, at( 60, aY ), at( 66, aY ), LAYER_WIRE );
            screen->Append( new SCH_LABEL( at( 60, aY ), aName ) );
        };

        // LEFT_ONE's bus runs rightwards from it, and DOWN_ONE's upwards would end in the middle of that one
        port( at( 0, 0 ), wxS( "LEFT_ONE[0..1]" ), SPIN_STYLE::LEFT );
        port( at( 1, 2 ), wxS( "DOWN_ONE[0..1]" ), SPIN_STYLE::BOTTOM );
        member( 0, wxS( "LEFT_ONE0" ) );
        member( 2, wxS( "DOWN_ONE0" ) );

        // two wires pass where FAR's bus would end, so that it runs 200 mil, and CROSSED's name would end it on that
        port( at( 0, 20 ), wxS( "FAR[0..1]" ), SPIN_STYLE::LEFT );
        addLine( screen, at( 1, 17 ), at( 1, 22 ), LAYER_WIRE );
        addLine( screen, at( 2, 17 ), at( 2, 22 ), LAYER_WIRE );
        port( at( 3, 34 ), wxS( "CROSSED" ), SPIN_STYLE::UP );
        addLine( screen, at( 3, 34 ), at( 3, 40 ), LAYER_WIRE );
        member( 20, wxS( "FAR0" ) );

        aSchematic.RebuildConnectivity();
    };

    WRITTEN_DESIGN             written( {}, wxEmptyString, prepare );
    std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    // in hundred-thousandths of an Altium unit
    auto number = []( const SCHDOC_RECORD& aRecord, const wxString& aKey )
    {
        long whole = 0;
        long fraction = 0;
        valueOf( aRecord, aKey ).ToLong( &whole );
        valueOf( aRecord, aKey + wxS( "_FRAC" ) ).ToLong( &fraction );
        return int64_t( whole ) * 100000 + fraction;
    };

    using PLACE = std::pair<int64_t, int64_t>;

    auto isOn = []( const PLACE& aStart, const PLACE& aEnd, const PLACE& aPoint )
    {
        return aPoint.first >= std::min( aStart.first, aEnd.first )
               && aPoint.first <= std::max( aStart.first, aEnd.first )
               && aPoint.second >= std::min( aStart.second, aEnd.second )
               && aPoint.second <= std::max( aStart.second, aEnd.second )
               && ( aStart.first == aEnd.first || aStart.second == aEnd.second );
    };

    std::vector<std::pair<PLACE, PLACE>> buses;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 26 ) )
    {
        buses.push_back( { { number( record, wxS( "X1" ) ), number( record, wxS( "Y1" ) ) },
                           { number( record, wxS( "X2" ) ), number( record, wxS( "Y2" ) ) } } );
    }

    // no end of one bus is on another
    for( size_t i = 0; i < buses.size(); i++ )
    {
        for( size_t j = 0; j < buses.size(); j++ )
        {
            if( i == j )
                continue;

            BOOST_CHECK( !isOn( buses[j].first, buses[j].second, buses[i].first ) );
            BOOST_CHECK( !isOn( buses[j].first, buses[j].second, buses[i].second ) );
        }
    }

    int crossed = 0;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 18 ) )
    {
        if( valueOf( record, wxS( "NAME" ) ) != wxS( "CROSSED" ) )
            continue;

        crossed++;

        const PLACE anchor{ number( record, wxS( "LOCATION.X" ) ), number( record, wxS( "LOCATION.Y" ) ) };
        const PLACE end{ anchor.first, anchor.second + number( record, wxS( "WIDTH" ) ) };

        for( const auto& [first, second] : buses )
            BOOST_CHECK_MESSAGE( !isOn( first, second, end ), "the far end of CROSSED is on a bus" );
    }

    BOOST_CHECK_EQUAL( crossed, 1 );
}


/**
 * Altium joins a port only to a sheet entry of its name, and a power object whose net has a port on it stays on its
 * sheet. A global label or such a power net on several sheets is joined by entries up to the sheet they share.
 */
BOOST_AUTO_TEST_CASE( GlobalNamesGetSheetEntries )
{
    // the entries, ports and power objects of each sheet as written, and that the design is left as it was
    auto write = []( const wxString& aDesign )
    {
        SETTINGS_MANAGER           settings;
        std::unique_ptr<SCHEMATIC> schematic;
        KI_TEST::LoadSchematic( settings, aDesign, schematic );

        auto countOf = [&]()
        {
            size_t count = 0;

            for( const SCH_SHEET_PATH& path : schematic->Hierarchy() )
            {
                for( const SCH_ITEM* item : path.LastScreen()->Items() )
                {
                    count++;

                    if( item->Type() == SCH_SHEET_T )
                        count += static_cast<const SCH_SHEET*>( item )->GetPins().size();
                }
            }

            return count;
        };

        const size_t before = countOf();

        wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_links" ) );
        wxRemoveFile( directory );
        wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

        const std::vector<wxString> written = ALTIUM_SCHDOC_WRITER().WriteHierarchy(
                directory + wxS( "/top.SchDoc" ), schematic->GetTopLevelSheets()[0], *schematic );

        BOOST_CHECK_EQUAL( countOf(), before );

        std::map<wxString, std::multiset<wxString>> sheets;

        for( const wxString& file : written )
        {
            if( wxFileName( file ).GetExt() != wxS( "SchDoc" ) )
                continue;

            std::multiset<wxString>& names = sheets[wxFileName( file ).GetName()];

            for( const SCHDOC_RECORD& record : recordsOf( file ) )
            {
                const wxString kind = valueOf( record, wxS( "RECORD" ) );

                if( kind == wxS( "16" ) )
                    names.insert( wxS( "entry " ) + valueOf( record, wxS( "NAME" ) ) );
                else if( kind == wxS( "18" ) )
                    names.insert( wxS( "port " ) + valueOf( record, wxS( "NAME" ) ) );
                else if( kind == wxS( "17" ) )
                    names.insert( wxS( "power " ) + valueOf( record, wxS( "TEXT" ) ) );
            }
        }

        wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
        return sheets;
    };

    // two levels, the middle sheet used twice: SIG is a global label at the top and the bottom, +5V a power net that
    // a port makes local at the bottom
    auto sheets = write( wxS( "altium_global_links/global_links" ) );

    const std::multiset<wxString>& top = sheets.begin()->second;

    BOOST_CHECK_EQUAL( sheets["mid"].count( wxS( "entry SIG" ) ), 1u );
    BOOST_CHECK_EQUAL( sheets["mid"].count( wxS( "entry +5V" ) ), 1u );
    BOOST_CHECK_EQUAL( sheets["mid"].count( wxS( "port SIG" ) ), 1u );
    BOOST_CHECK_EQUAL( sheets["mid"].count( wxS( "port +5V" ) ), 1u );
    BOOST_CHECK_EQUAL( sheets["leaf"].count( wxS( "port +5V" ) ), 1u );
    BOOST_CHECK_EQUAL( sheets["leaf"].count( wxS( "port SIG" ) ), 1u );

    size_t entries = 0;
    size_t power = 0;

    for( const auto& [name, names] : sheets )
    {
        if( name != wxS( "mid" ) && name != wxS( "leaf" ) )
        {
            entries += names.count( wxS( "entry SIG" ) ) + names.count( wxS( "entry +5V" ) );
            power += names.count( wxS( "power +5V" ) );
        }
    }

    BOOST_CHECK_EQUAL( entries, 4u );
    BOOST_CHECK_EQUAL( power, 1u );
    BOOST_CHECK( !top.empty() );

    // a global label on two sheets side by side
    sheets = write( wxS( "issue22694/issue22694" ) );
    size_t linked = 0;

    for( const auto& [name, names] : sheets )
        linked += names.count( wxS( "entry Global Label" ) );

    BOOST_CHECK_EQUAL( linked, 2u );

    // a power net with a port on one of its sheets
    sheets = write( wxS( "issue15792/bustests" ) );
    linked = 0;

    for( const auto& [name, names] : sheets )
        linked += names.count( wxS( "entry GND" ) );

    BOOST_CHECK_EQUAL( linked, 1u );
}


/**
 * Altium keeps the parameter Comment for what it shows as the part's value, and Designator for its reference: a field
 * of either name is written under another, which the import turns back.
 */
BOOST_AUTO_TEST_CASE( FieldsNamedAsAltiumsOwnParametersKeepTheirNames )
{
    wxString reference;

    // give the first part of the design's top sheet fields of those names
    auto addUserFields = [&]( SCHEMATIC& aSchematic )
    {
        SCH_SHEET* root = aSchematic.GetTopLevelSheets()[0];

        SCH_SHEET_PATH path;
        path.push_back( root );

        SCH_SYMBOL* symbol = nullptr;

        for( SCH_ITEM* item : root->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* candidate = static_cast<SCH_SYMBOL*>( item );

            if( !candidate->GetRef( &path ).StartsWith( wxS( "#" ) )
                && ( !symbol || candidate->GetRef( &path ) < symbol->GetRef( &path ) ) )
            {
                symbol = candidate;
            }
        }

        BOOST_REQUIRE( symbol );
        reference = symbol->GetRef( &path );
        symbol->GetField( FIELD_T::VALUE )->SetText( wxS( "0R" ) );

        for( const auto& [name, text] : { std::pair( "Comment", "JUMPER" ), std::pair( "designator", "R1A" ) } )
        {
            SCH_FIELD field( symbol, FIELD_T::USER, wxString::FromUTF8( name ) );
            field.SetText( wxString::FromUTF8( text ) );
            symbol->AddField( field );
        }
    };

    WRITTEN_DESIGN design( {}, wxEmptyString, addUserFields );

    std::map<wxString, wxString> parameters;
    bool                         isPart = false;

    for( const SCHDOC_RECORD& record : design.Records( wxS( "synthetic.SchDoc" ) ) )
    {
        const wxString kind = valueOf( record, wxS( "RECORD" ) );

        if( kind == wxS( "1" ) )
            isPart = false;
        else if( kind == wxS( "34" ) )
            isPart = valueOf( record, wxS( "TEXT" ) ) == reference;
        else if( kind == wxS( "41" ) && isPart )
            BOOST_CHECK(
                    parameters.emplace( valueOf( record, wxS( "NAME" ) ), valueOf( record, wxS( "TEXT" ) ) ).second );
    }

    BOOST_CHECK_EQUAL( parameters["Comment"], wxS( "0R" ) );
    BOOST_CHECK_EQUAL( parameters["KiCad_Comment"], wxS( "JUMPER" ) );
    BOOST_CHECK_EQUAL( parameters["KiCad_designator"], wxS( "R1A" ) );
    BOOST_CHECK_EQUAL( design.m_omissions["field.renamed"], 2 );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> back = load( design.m_directory + wxS( "/synthetic.SchDoc" ), settings, false );
    bool                       isFound = false;

    for( const SCH_SHEET_PATH& path : back->Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->GetRef( &path ) != reference )
                continue;

            isFound = true;
            BOOST_CHECK_EQUAL( symbol->GetField( FIELD_T::VALUE )->GetText(), wxS( "0R" ) );
            BOOST_REQUIRE( symbol->GetField( wxS( "Comment" ) ) );
            BOOST_REQUIRE( symbol->GetField( wxS( "designator" ) ) );
            BOOST_CHECK_EQUAL( symbol->GetField( wxS( "Comment" ) )->GetText(), wxS( "JUMPER" ) );
            BOOST_CHECK_EQUAL( symbol->GetField( wxS( "designator" ) )->GetText(), wxS( "R1A" ) );
        }
    }

    BOOST_CHECK( isFound );
}


/**
 * The sheet entries, ports and power objects each sheet of a design is written with, and what the export says it did
 * not keep. The design's screens are to be as they were: nothing appended, their stamps and revisions unmoved.
 */
struct LINKED_EXPORT
{
    explicit LINKED_EXPORT( SCHEMATIC& aSchematic )
    {
        // as the editor has it after whatever the test has drawn
        aSchematic.RebuildConnectivity();

        auto stateOf = [&]()
        {
            std::vector<uint64_t> state;

            for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
            {
                const SCH_SCREEN* screen = path.LastScreen();
                uint64_t          items = 0;

                for( const SCH_ITEM* item : screen->Items() )
                {
                    items++;

                    if( item->Type() == SCH_SHEET_T )
                        items += static_cast<const SCH_SHEET*>( item )->GetPins().size();
                }

                state.insert( state.end(), { items, screen->GetContentStamp(), screen->ConnectivityRevision(),
                                             screen->GetLibSymbols().size() } );
            }

            return state;
        };

        const std::vector<uint64_t> before = stateOf();

        wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_links" ) );
        wxRemoveFile( directory );
        wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

        std::vector<wxString>         written;
        const std::vector<SCH_SHEET*> tops = aSchematic.GetTopLevelSheets();

        // as the exporter does: a call for each top-level sheet, the first as "top"
        for( SCH_SHEET* top : tops )
        {
            const wxString name = top == tops.front() ? wxString( wxS( "top" ) ) : top->GetName();

            for( const wxString& file : ALTIUM_SCHDOC_WRITER().WriteHierarchy(
                         directory + wxS( "/" ) + name + wxS( ".SchDoc" ), top, aSchematic, &m_omissions ) )
            {
                written.push_back( file );
            }
        }

        BOOST_CHECK( stateOf() == before );

        for( const wxString& file : written )
        {
            if( wxFileName( file ).GetExt() == wxS( "SchDoc" ) )
                m_records[wxFileName( file ).GetName()] = recordsOf( file );
        }

        wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
    }

    /// How many entries ("16"), ports ("18"), power objects ("17") or net labels ("25") of a name a sheet has
    size_t Count( const wxString& aSheet, const wxString& aKind, const wxString& aName ) const
    {
        size_t count = 0;
        auto   found = m_records.find( aSheet );

        if( found == m_records.end() )
            return 0;

        for( const SCHDOC_RECORD& record : found->second )
        {
            if( valueOf( record, wxS( "RECORD" ) ) == aKind
                && valueOf( record, aKind == wxS( "17" ) || aKind == wxS( "25" ) ? wxS( "TEXT" ) : wxS( "NAME" ) )
                           == aName )
            {
                count++;
            }
        }

        return count;
    }

    /// How many ports of a name are on the drawn wire of a power object of that name, which Altium then makes local
    size_t PortsOnObjectWires( const wxString& aSheet, const wxString& aName, wxString aText = wxString() ) const
    {
        if( aText.IsEmpty() )
            aText = aName;

        using PLACE = std::pair<long long, long long>;

        const auto coordinate = []( const SCHDOC_RECORD& aRecord, const wxString& aKey )
        {
            long long whole = 0;
            long long part = 0;
            valueOf( aRecord, aKey ).ToLongLong( &whole );
            valueOf( aRecord, aKey + wxS( "_FRAC" ) ).ToLongLong( &part );
            return whole * 100000 + part;
        };

        const auto location = [&]( const SCHDOC_RECORD& aRecord )
        {
            return PLACE( coordinate( aRecord, wxS( "LOCATION.X" ) ), coordinate( aRecord, wxS( "LOCATION.Y" ) ) );
        };

        std::set<PLACE>                      reached;
        std::vector<std::pair<PLACE, PLACE>> segments;
        std::vector<const SCHDOC_RECORD*>    ports;

        for( const SCHDOC_RECORD& record : m_records.at( aSheet ) )
        {
            const wxString kind = valueOf( record, wxS( "RECORD" ) );

            if( kind == wxS( "17" ) && valueOf( record, wxS( "TEXT" ) ) == aText )
                reached.insert( location( record ) );

            if( kind == wxS( "18" ) && valueOf( record, wxS( "NAME" ) ) == aName )
                ports.push_back( &record );

            if( kind == wxS( "27" ) )
            {
                long count = 0;
                valueOf( record, wxS( "LOCATIONCOUNT" ) ).ToLong( &count );

                for( int ii = 1; ii < count; ii++ )
                {
                    const auto at = [&]( int aCorner )
                    {
                        return PLACE( coordinate( record, wxString::Format( wxS( "X%d" ), aCorner ) ),
                                      coordinate( record, wxString::Format( wxS( "Y%d" ), aCorner ) ) );
                    };

                    segments.emplace_back( at( ii ), at( ii + 1 ) );
                }
            }
        }

        const auto isOn = []( const PLACE& aPoint, const std::pair<PLACE, PLACE>& aSegment )
        {
            const auto& [first, second] = aSegment;

            return ( second.first - first.first ) * ( aPoint.second - first.second )
                           == ( second.second - first.second ) * ( aPoint.first - first.first )
                   && aPoint >= std::min( first, second ) && aPoint <= std::max( first, second );
        };

        for( size_t before = 0; before != reached.size(); )
        {
            before = reached.size();

            for( const auto& segment : segments )
            {
                if( std::any_of( reached.begin(), reached.end(),
                                 [&]( const PLACE& aPoint )
                                 {
                                     return isOn( aPoint, segment );
                                 } ) )
                {
                    reached.insert( segment.first );
                    reached.insert( segment.second );
                }
            }
        }

        // a port connects at either end
        return std::count_if( ports.begin(), ports.end(),
                              [&]( const SCHDOC_RECORD* aPort )
                              {
                                  const PLACE     from = location( *aPort );
                                  const long long width = coordinate( *aPort, wxS( "WIDTH" ) );
                                  long            style = 0;
                                  valueOf( *aPort, wxS( "STYLE" ) ).ToLong( &style );

                                  const PLACE to = style >= 4 ? PLACE( from.first, from.second + width )
                                                              : PLACE( from.first + width, from.second );

                                  return reached.count( from ) || reached.count( to );
                              } );
    }

    bool Reports( const wxString& aText ) const
    {
        return std::any_of( m_omissions.begin(), m_omissions.end(),
                            [&]( const auto& aEntry )
                            {
                                return wxString::FromUTF8( aEntry.first.c_str() ).Contains( aText );
                            } );
    }

    std::map<wxString, std::vector<SCHDOC_RECORD>> m_records;
    ALTIUM_SCHDOC_WRITER::OMISSIONS                m_omissions;
};


namespace
{
constexpr int LINKS_G = 25400; // the test design's step of 100 mil


SCH_SHEET_PATH linksPath( SCHEMATIC& aSchematic, const wxString& aSheetName )
{
    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        if( path.Last()->GetName() == aSheetName )
            return path;
    }

    return aSchematic.Hierarchy()[0];
}


void addWire( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd )
{
    SCH_LINE* wire = new SCH_LINE( aStart, LAYER_WIRE );
    wire->SetEndPoint( aEnd );
    aScreen->Append( wire );
}
} // namespace


/**
 * A stub is not drawn where its far end would lie on a wire or a pin: Altium joins an end to what it lies on.
 */
BOOST_AUTO_TEST_CASE( AnEntrysWireEndsOnNothing )
{
    for( bool isPin : { false, true } )
    {
        SETTINGS_MANAGER           settings;
        std::unique_ptr<SCHEMATIC> schematic;
        KI_TEST::LoadSchematic( settings, wxS( "altium_global_links/global_links" ), schematic );

        SCH_SHEET_PATH root = schematic->Hierarchy()[0];
        SCH_SCREEN*    screen = root.LastScreen();
        SCH_SYMBOL*    resistor = nullptr;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->GetRef( &root ) == wxS( "R1" ) )
                resistor = symbol;
        }

        BOOST_REQUIRE( resistor );

        std::vector<SCH_SHEET*> sheets;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
            sheets.push_back( static_cast<SCH_SHEET*>( item ) );

        // the far ends of the first two stubs on the left of each sheet symbol, three steps of 100 mil long
        for( SCH_SHEET* sheet : sheets )
        {
            const VECTOR2I end = sheet->GetPosition() + VECTOR2I( -3 * LINKS_G, LINKS_G );

            if( isPin )
            {
                for( int row : { 0, 1 } )
                {
                    // a part of its own, whose ids and those of whose pins are no other's
                    SCH_SYMBOL* copy = new SCH_SYMBOL( *resistor->GetLibSymbolRef(), resistor->GetLibId(), &root, 1 );
                    copy->SetRef( &root, wxString::Format( wxS( "R9%d%d" ), row, sheet == sheets[0] ? 0 : 1 ) );
                    copy->SetOrientation( resistor->GetOrientation() );
                    copy->SetPosition( resistor->GetPosition() );
                    const VECTOR2I pin = copy->GetPins( &root )[0]->GetPosition();

                    copy->SetPosition( copy->GetPosition() + end + VECTOR2I( 0, row * LINKS_G ) - pin );
                    screen->Append( copy );
                }
            }
            else
            {
                addWire( screen, end - VECTOR2I( 0, LINKS_G ), end + VECTOR2I( 0, 6 * LINKS_G ) );
            }
        }

        LINKED_EXPORT written( *schematic );
        int           entries = 0;

        for( const SCHDOC_RECORD& record : written.m_records["top"] )
        {
            if( valueOf( record, wxS( "RECORD" ) ) != wxS( "16" ) )
                continue;

            entries++;

            // on the right side, or on the left below what is in the way
            const bool isRight = valueOf( record, wxS( "SIDE" ) ) == wxS( "1" );
            const int  down = wxAtoi( valueOf( record, wxS( "DISTANCEFROMTOP" ) ) );
            BOOST_CHECK_MESSAGE( isRight || down > 2, "an entry on the left, " << down << " down" );
        }

        BOOST_CHECK_EQUAL( entries, 4 );
    }
}


/**
 * A stub's net label joins in Altium a local label of its name, so a sheet that has one on another net gets none.
 */
BOOST_AUTO_TEST_CASE( ALocalLabelOfTheNameKeepsItsNet )
{
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;
    KI_TEST::LoadSchematic( settings, wxS( "altium_global_links/global_links" ), schematic );

    SCH_SCREEN*    mid = linksPath( *schematic, wxS( "first" ) ).LastScreen();
    const VECTOR2I at( 20 * LINKS_G, 60 * LINKS_G );

    addWire( mid, at, at + VECTOR2I( 10 * LINKS_G, 0 ) );
    mid->Append( new SCH_LABEL( at, wxS( "SIG" ) ) );

    LINKED_EXPORT written( *schematic );

    BOOST_CHECK( written.Reports( wxS( "label of that name on another net" ) ) );
    BOOST_CHECK_EQUAL( written.Count( wxS( "mid" ), wxS( "16" ), wxS( "SIG" ) ), 0u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "16" ), wxS( "SIG" ) ), 0u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "mid" ), wxS( "18" ), wxS( "SIG" ) ), 0u );

    // what the export draws has no direction: Altium reports ports and entries of one net that differ in it
    size_t drawn = 0;

    for( const SCHDOC_RECORD& record : written.m_records["mid"] )
    {
        const wxString kind = valueOf( record, wxS( "RECORD" ) );

        if( kind == wxS( "16" ) || kind == wxS( "18" ) )
        {
            drawn++;
            const wxString direction = valueOf( record, wxS( "IOTYPE" ) );
            BOOST_CHECK_MESSAGE( direction.IsEmpty() || direction == wxS( "0" ), "direction " << direction );
        }
    }

    BOOST_CHECK_GT( drawn, 0u );

    // the other name is joined all the same
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "16" ), wxS( "+5V" ) ), 2u );
}


/**
 * An entry the sheet symbol has already is a loss only where it is not on the net of the name.
 */
BOOST_AUTO_TEST_CASE( AnEntryThatIsThereAndWiredIsNoLoss )
{
    for( bool isWired : { true, false } )
    {
        SETTINGS_MANAGER           settings;
        std::unique_ptr<SCHEMATIC> schematic;
        KI_TEST::LoadSchematic( settings, wxS( "altium_global_links/global_links" ), schematic );

        SCH_SHEET_PATH leafPath = linksPath( *schematic, wxS( "leaf" ) );
        SCH_SHEET*     leaf = leafPath.Last();
        SCH_SCREEN*    mid = linksPath( *schematic, wxS( "first" ) ).LastScreen();
        const VECTOR2I pinAt = leaf->GetPosition() + VECTOR2I( 0, 3 * LINKS_G );
        const VECTOR2I farEnd = pinAt - VECTOR2I( 6 * LINKS_G, 0 );

        SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( leaf, pinAt, wxS( "SIG" ) );
        pin->SetSide( SHEET_SIDE::LEFT );
        pin->SetPosition( pinAt );
        leaf->AddPin( pin );

        if( isWired )
        {
            addWire( mid, farEnd, pinAt );
            mid->Append( new SCH_GLOBALLABEL( farEnd, wxS( "SIG" ) ) );
        }

        // the port below, on the net of the global label there
        for( SCH_ITEM* item : leafPath.LastScreen()->Items().OfType( SCH_GLOBAL_LABEL_T ) )
        {
            const SCH_LABEL_BASE* label = static_cast<const SCH_LABEL_BASE*>( item );

            if( label->GetText() == wxS( "SIG" ) )
            {
                leafPath.LastScreen()->Append( new SCH_HIERLABEL( label->GetPosition(), wxS( "SIG" ) ) );
                break;
            }
        }

        LINKED_EXPORT written( *schematic );

        BOOST_CHECK_EQUAL( written.Reports( wxS( "entry of that name on another net" ) ), !isWired );
    }
}


BOOST_AUTO_TEST_CASE( OnlyAPortOnItsOwnWireMakesAPowerObjectLocal )
{
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;
    KI_TEST::LoadSchematic( settings, wxS( "altium_net_scope/net_scope" ), schematic );

    SCH_SCREEN* b = linksPath( *schematic, wxS( "two" ) ).LastScreen();

    SCH_SCREEN* a = linksPath( *schematic, wxS( "one" ) ).LastScreen();

    const auto powerOf = []( SCH_SCREEN* aScreen, const wxString& aName ) -> SCH_SYMBOL*
    {
        for( SCH_ITEM* item : aScreen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() && symbol->GetField( FIELD_T::VALUE )->GetText() == aName )
                return symbol;
        }

        return nullptr;
    };

    const auto addCopy = [&]( SCH_SCREEN* aFrom, const wxString& aName, const VECTOR2I& aAt )
    {
        SCH_SYMBOL* symbol = powerOf( aFrom, aName );
        BOOST_REQUIRE( symbol );

        SCH_SYMBOL* copy = static_cast<SCH_SYMBOL*>( symbol->Duplicate( false ) );
        copy->SetPosition( aAt );
        b->Append( copy );
    };

    // a second object of the sheet's local power on a wire of its own
    const VECTOR2I local( 200 * LINKS_G, 60 * LINKS_G );
    addCopy( b, wxS( "+48V" ), local );
    addWire( b, local, local + VECTOR2I( 5 * LINKS_G, 0 ) );

    // a power object of the design joined by a label alone to the wire of a global label of another name
    const VECTOR2I object( 200 * LINKS_G, 70 * LINKS_G );
    const VECTOR2I other( 200 * LINKS_G, 74 * LINKS_G );
    addCopy( a, wxS( "+5V" ), object );
    addWire( b, object, object + VECTOR2I( 5 * LINKS_G, 0 ) );
    addWire( b, other, other + VECTOR2I( 5 * LINKS_G, 0 ) );

    for( const VECTOR2I& at : { object, other } )
    {
        SCH_LABEL* label = new SCH_LABEL( at + VECTOR2I( LINKS_G, 0 ), wxS( "JOINS" ) );
        label->SetParent( b );
        b->Append( label );
    }

    SCH_GLOBALLABEL* global = new SCH_GLOBALLABEL( other + VECTOR2I( 5 * LINKS_G, 0 ), wxS( "BOTH" ) );
    global->SetParent( b );
    b->Append( global );

    LINKED_EXPORT written( *schematic );

    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "17" ), wxS( "+48V" ) ), 2u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "18" ), wxS( "+48V" ) ), 1u );
    BOOST_CHECK_EQUAL( written.PortsOnObjectWires( wxS( "b" ), wxS( "+48V" ) ), 1u );

    // it stays joined by its name: no port of its net is on its wire
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "16" ), wxS( "+5V" ) ), 0u );
}


/// The export of one of the designs whose net S only power objects can join, or nothing can
static std::unique_ptr<LINKED_EXPORT> exportedFallback( const wxString& aDesign )
{
    // as the command line loads it, which takes all the top-level sheets of the project
    const wxString path = wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "altium_net_fallback/" )
                          + aDesign + wxS( "/" ) + aDesign + wxS( ".kicad_sch" );
    std::unique_ptr<SCHEMATIC> schematic( EESCHEMA_HELPERS::LoadSchematic( path, true, false ) );
    BOOST_REQUIRE( schematic );

    return std::make_unique<LINKED_EXPORT>( *schematic );
}


BOOST_AUTO_TEST_CASE( ASheetSymbolWithNoRoomForAnEntryGivesTheNetPowerObjects )
{
    const auto written = exportedFallback( wxS( "no_room" ) );

    // on every sheet of the net, and no port or entry on any
    BOOST_CHECK_EQUAL( written->Count( wxS( "a" ), wxS( "17" ), wxS( "S" ) ), 1u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "b" ), wxS( "17" ), wxS( "S" ) ), 1u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "a" ), wxS( "18" ), wxS( "S" ) ), 0u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "b" ), wxS( "18" ), wxS( "S" ) ), 0u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "no_room" ), wxS( "16" ), wxS( "S" ) ), 0u );
    BOOST_CHECK( written->Reports( wxS( "global net S (written as power objects" ) ) );
    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );

    // a bar, whatever the name
    for( const SCHDOC_RECORD& record : written->m_records["b"] )
    {
        if( valueOf( record, wxS( "RECORD" ) ) == wxS( "17" ) )
            BOOST_CHECK_EQUAL( valueOf( record, wxS( "STYLE" ) ), wxS( "2" ) );
    }
}


BOOST_AUTO_TEST_CASE( APowerObjectStubKeepsClearOfAPortOfTheNet )
{
    const auto written = exportedFallback( wxS( "no_room_port" ) );

    // the sheet keeps its hierarchical label, and the power object is on a wire of its own
    BOOST_CHECK_EQUAL( written->Count( wxS( "a" ), wxS( "17" ), wxS( "S" ) ), 1u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "a" ), wxS( "18" ), wxS( "H" ) ), 1u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "no_room_port" ), wxS( "16" ), wxS( "H" ) ), 1u );
    BOOST_CHECK_EQUAL( written->PortsOnObjectWires( wxS( "a" ), wxS( "H" ), wxS( "S" ) ), 0u );
    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
}


BOOST_AUTO_TEST_CASE( ANameAnotherNetHasIsNotWrittenAsPowerObjects )
{
    const auto written = exportedFallback( wxS( "no_room_other_net" ) );

    BOOST_CHECK_EQUAL( written->Count( wxS( "a" ), wxS( "17" ), wxS( "S" ) ), 0u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "b" ), wxS( "17" ), wxS( "S" ) ), 0u );
    BOOST_CHECK( written->Reports( wxS( "global net S (cannot be written as power objects: another net has the name "
                                        "in other case)" ) ) );
    BOOST_CHECK( written->Reports( wxS( "net S (Altium does not join all its pins)" ) ) );
}


BOOST_AUTO_TEST_CASE( TwoTopLevelSheetsShareAGlobalNameByPowerObjects )
{
    const auto written = exportedFallback( wxS( "two_tops" ) );

    BOOST_CHECK_EQUAL( written->Count( wxS( "two_tops" ), wxS( "17" ), wxS( "S" ) ), 1u );
    BOOST_CHECK_EQUAL( written->Count( wxS( "second" ), wxS( "17" ), wxS( "S" ) ), 1u );
    BOOST_CHECK( written->Reports( wxS( "global net S (written as power objects" ) ) );
    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
}


BOOST_AUTO_TEST_CASE( ABusWithNoRoomForAnEntryIsJoinedMemberByMember )
{
    const auto written = exportedFallback( wxS( "no_room_bus" ) );

    for( const wxString member : { wxS( "D0" ), wxS( "D1" ) } )
    {
        BOOST_CHECK_EQUAL( written->Count( wxS( "a" ), wxS( "17" ), member ), 1u );
        BOOST_CHECK_EQUAL( written->Count( wxS( "b" ), wxS( "17" ), member ), 1u );
        BOOST_CHECK( written->Reports( wxS( "global net " ) + member + wxS( " (written as power objects" ) ) );
    }

    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
}


BOOST_AUTO_TEST_CASE( ABusIsJoinedWholeByPowerObjectsWhereAMemberHasRoomForAnEntry )
{
    // the sheet symbol of b has room for an entry of a member's name, and none for the bus's
    const auto written = exportedFallback( wxS( "no_room_for_bus" ) );

    for( const wxString member : { wxS( "D0" ), wxS( "D1" ) } )
    {
        BOOST_CHECK_EQUAL( written->Count( wxS( "no_room_for_bus" ), wxS( "16" ), member ), 0u );
        BOOST_CHECK_EQUAL( written->Count( wxS( "b" ), wxS( "17" ), member ), 1u );
    }

    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
}


BOOST_AUTO_TEST_CASE( APowerNetLeftCutByAPortOnItsObjectsWireIsReported )
{
    // a hierarchical label on the wire of b's power object makes +5V that sheet's own, and no entry has room
    const auto written = exportedFallback( wxS( "no_room_ported_power" ) );

    BOOST_CHECK_EQUAL( written->Count( wxS( "b" ), wxS( "17" ), wxS( "+5V" ) ), 1u );
    BOOST_CHECK( written->Reports( wxS( "net +5V (Altium does not join all its pins)" ) ) );
}


BOOST_AUTO_TEST_CASE( HarnessLinesOfOneNameAreOneHarnessInTheReport )
{
    // a sheet entry on a harness line which has no connector, beside a line of the same name which has one
    const wxString             path = wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() )
                                      + wxS( "netlists/bus_connection/bus_connection.kicad_sch" );
    std::unique_ptr<SCHEMATIC> schematic( EESCHEMA_HELPERS::LoadSchematic( path, true, false ) );
    BOOST_REQUIRE( schematic );

    const LINKED_EXPORT written( *schematic );

    BOOST_CHECK( !written.Reports( wxS( "does not join" ) ) );
}


BOOST_AUTO_TEST_CASE( AHarnessEntryIsWiredWithEveryNameOfItsNet )
{
    // one bus under the names {SCL SDA} and G{SCL SDA}, with wires of its nets under both
    const auto written = exportedFallback( wxS( "harness_two_names" ) );

    // a net label on the wire the design has, and one on the connector's
    for( const wxString net : { wxS( "SCL" ), wxS( "SDA" ), wxS( "G.SCL" ), wxS( "G.SDA" ) } )
        BOOST_CHECK_EQUAL( written->Count( wxS( "harness_two_names" ), wxS( "25" ), net ), 2u );

    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
    BOOST_CHECK( !written->Reports( wxS( "are not joined" ) ) );
}


/**
 * The project's scope is hierarchical: what KiCad joins across sheets without an entry is given one, and what it keeps
 * apart stays apart. The design has no sheet pin; its third sheet is used twice.
 */
BOOST_AUTO_TEST_CASE( AHierarchicalScopeKeepsTheNetsOfADesignWithoutEntries )
{
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;
    KI_TEST::LoadSchematic( settings, wxS( "altium_net_scope/net_scope" ), schematic );

    LINKED_EXPORT written( *schematic );

    // a global name on two sheets: an entry on each sheet symbol, and a port on each sheet
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "16" ), wxS( "BOTH" ) ), 2u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "a" ), wxS( "18" ), wxS( "BOTH" ) ), 1u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "18" ), wxS( "BOTH" ) ), 1u );

    // on one sheet it stays a net label, which no port can be reported for
    BOOST_CHECK_EQUAL( written.Count( wxS( "a" ), wxS( "18" ), wxS( "ONE" ) ), 0u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "a" ), wxS( "25" ), wxS( "ONE" ) ), 1u );

    // a global label beside a power object of its name on another sheet gets a power object, and no port
    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "17" ), wxS( "+5V" ) ), 1u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "18" ), wxS( "+5V" ) ), 0u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "16" ), wxS( "+5V" ) ), 0u );

    // a global label on the net of a power object of another name: on the top sheet it is a net label, as a port,
    // with nothing above to match it, would make that power object local
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "18" ), wxS( "ALIAS" ) ), 0u );
    BOOST_CHECK_GE( written.Count( wxS( "top" ), wxS( "25" ), wxS( "ALIAS" ) ), 1u );

    // below the top it has to be a port, which makes the power object local: entries then carry the power net
    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "18" ), wxS( "CARRY" ) ), 1u );
    BOOST_CHECK_GE( written.Count( wxS( "top" ), wxS( "16" ), wxS( "+12V" ) ), 1u );

    // a port on a local power object's own wire makes it local: one that only a label joins to it would not
    BOOST_CHECK_EQUAL( written.Count( wxS( "a" ), wxS( "18" ), wxS( "+48V" ) ), 1u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "b" ), wxS( "18" ), wxS( "+48V" ) ), 1u );
    BOOST_CHECK_EQUAL( written.PortsOnObjectWires( wxS( "a" ), wxS( "+48V" ) ), 1u );
    BOOST_CHECK_EQUAL( written.PortsOnObjectWires( wxS( "b" ), wxS( "+48V" ) ), 1u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "top" ), wxS( "16" ), wxS( "+48V" ) ), 0u );

    // a name that reads differently on each copy: the power object is made local, and neither name gets an entry
    BOOST_CHECK_EQUAL( written.Count( wxS( "c" ), wxS( "18" ), wxS( "V${#}" ) ), 1u );
    BOOST_CHECK_EQUAL( written.PortsOnObjectWires( wxS( "c" ), wxS( "V${#}" ), wxS( "='V'+SHEETNUMBER" ) ), 1u );
    BOOST_CHECK_EQUAL( written.Count( wxS( "c" ), wxS( "25" ), wxS( "='OUT'+SHEETNUMBER" ) ), 1u );
    BOOST_CHECK( written.Reports( wxS( "power net V${#} (a name with a variable" ) ) );

    // its braces are a variable's, not a group bus's: the stubs of that sheet are wires, as a bus (record 26) would
    // leave the port off the net
    BOOST_CHECK_EQUAL( std::count_if( written.m_records["c"].begin(), written.m_records["c"].end(),
                                      []( const SCHDOC_RECORD& aRecord )
                                      {
                                          return valueOf( aRecord, wxS( "RECORD" ) ) == wxS( "26" );
                                      } ),
                       0 );
    BOOST_CHECK( written.Reports( wxS( "global net OUT${#} (a name with a variable" ) ) );

    BOOST_CHECK( written.Reports( wxS( "pins 1 and 2 of U1 (at one point" ) ) );
}


/**
 * Altium joins the members of a bus by name: a stub of a global bus would join a local label of a member, and a stub
 * of a global name the member of a local bus. Neither is drawn; a member that hangs on the global bus is its own net.
 */
BOOST_AUTO_TEST_CASE( BusMembersOfTheNameKeepTheirNets )
{
    enum class CASE
    {
        LOCAL_MEMBER,
        LOCAL_BUS,
        MEMBER_ON_THE_BUS
    };

    for( CASE which : { CASE::LOCAL_MEMBER, CASE::LOCAL_BUS, CASE::MEMBER_ON_THE_BUS } )
    {
        SETTINGS_MANAGER           settings;
        std::unique_ptr<SCHEMATIC> schematic;
        KI_TEST::LoadSchematic( settings, wxS( "altium_global_links/global_links" ), schematic );

        SCH_SCREEN* top = schematic->Hierarchy()[0].LastScreen();
        SCH_SCREEN* mid = linksPath( *schematic, wxS( "first" ) ).LastScreen();
        SCH_SCREEN* leaf = linksPath( *schematic, wxS( "leaf" ) ).LastScreen();

        // a global name at the top and at the bottom, a bus or one of its members: the middle sheet only passes it
        // on, but for the case whose member hangs on the bus there
        const wxString global = which == CASE::LOCAL_BUS ? wxS( "D0" ) : wxS( "D[0..1]" );
        const VECTOR2I at( 20 * LINKS_G, 60 * LINKS_G );
        const VECTOR2I end = at + VECTOR2I( 10 * LINKS_G, 0 );

        std::vector<SCH_SCREEN*> named = { top, leaf };

        if( which == CASE::MEMBER_ON_THE_BUS )
            named.push_back( mid );

        for( SCH_SCREEN* screen : named )
        {
            SCH_LINE* line = new SCH_LINE( at, which == CASE::LOCAL_BUS ? LAYER_WIRE : LAYER_BUS );
            line->SetEndPoint( end );
            screen->Append( line );
            screen->Append( new SCH_GLOBALLABEL( at, global ) );
        }

        // on the middle sheet, what Altium would join to the stub by name
        const VECTOR2I other( 20 * LINKS_G, 70 * LINKS_G );

        if( which == CASE::LOCAL_MEMBER )
        {
            addWire( mid, other, other + VECTOR2I( 10 * LINKS_G, 0 ) );
            mid->Append( new SCH_LABEL( other, wxS( "D0" ) ) );
        }
        else if( which == CASE::LOCAL_BUS )
        {
            SCH_LINE* bus = new SCH_LINE( other, LAYER_BUS );
            bus->SetEndPoint( other + VECTOR2I( 10 * LINKS_G, 0 ) );
            mid->Append( bus );
            mid->Append( new SCH_LABEL( other, wxS( "D[0..1]" ) ) );
        }
        else
        {
            const VECTOR2I      tap = at + VECTOR2I( 4 * LINKS_G, 0 );
            SCH_BUS_WIRE_ENTRY* entry = new SCH_BUS_WIRE_ENTRY( tap );
            mid->Append( entry );

            const VECTOR2I hung = entry->GetEnd();
            addWire( mid, hung, hung + VECTOR2I( 6 * LINKS_G, 0 ) );
            mid->Append( new SCH_LABEL( hung + VECTOR2I( LINKS_G, 0 ), wxS( "D0" ) ) );
        }

        LINKED_EXPORT written( *schematic );
        const bool    isRefused = which != CASE::MEMBER_ON_THE_BUS;

        BOOST_TEST_CONTEXT( "case " << static_cast<int>( which ) )
        {
            BOOST_CHECK_EQUAL( written.Reports( wxS( "label of that name on another net" ) ), isRefused );
            BOOST_CHECK_EQUAL( written.Count( wxS( "mid" ), wxS( "16" ), global ), isRefused ? 0u : 1u );
        }
    }
}


/**
 * Altium does not join the pins a part joins inside itself: a net label of one name on the wire of each does.
 */
BOOST_AUTO_TEST_CASE( JumperedPinsGetANetLabelEach )
{
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;
    KI_TEST::LoadSchematic( settings, wxS( "netlists/jumpers/jumpers" ), schematic );

    LINKED_EXPORT written( *schematic );

    auto labels = [&]( const wxString& aName )
    {
        size_t count = 0;

        for( const auto& [sheet, records] : written.m_records )
        {
            for( const SCHDOC_RECORD& record : records )
            {
                if( valueOf( record, wxS( "RECORD" ) ) == wxS( "25" ) && valueOf( record, wxS( "TEXT" ) ) == aName )
                    count++;
            }
        }

        return count;
    };

    // U1 joins 1 with 3 and 2 with 4; TB1 joins its two pins numbered 1, and its two numbered 2
    BOOST_CHECK_GE( labels( wxS( "+3.3V" ) ), 2u );
    BOOST_CHECK_GE( labels( wxS( "GND" ) ), 4u );
    BOOST_CHECK_GE( labels( wxS( "+2V5" ) ), 2u );
}


BOOST_AUTO_TEST_CASE( PortsKeepClearOfWhatTheyWouldMeet )
{
    constexpr int MIL_100 = 25400;

    auto prepare = []( SCHEMATIC& aSchematic )
    {
        SCH_SCREEN* screen = aSchematic.GetTopLevelSheets()[0]->GetScreen();

        // far from what the synthetic sheet holds
        auto at = []( int aX, int aY )
        {
            return VECTOR2I( ( 200 + aX ) * MIL_100, ( 100 + aY ) * MIL_100 );
        };

        auto port = [&]( const VECTOR2I& aAt, const wxString& aName )
        {
            SCH_HIERLABEL* label = new SCH_HIERLABEL( aAt, aName );
            label->SetSpinStyle( SPIN_STYLE::RIGHT );
            screen->Append( label );
        };

        // two ports end to end: FIRST_PORT takes 900 mil, and SECOND starts there, so it is drawn past
        port( at( 0, 0 ), wxS( "FIRST_PORT" ) );
        addLine( screen, at( -5, 0 ), at( 0, 0 ), LAYER_WIRE );
        port( at( 9, 0 ), wxS( "SECOND" ) );
        addLine( screen, at( 9, 0 ), at( 9, 5 ), LAYER_WIRE );

        // CROSSED takes 700 mil, where a wire runs past
        port( at( 0, 8 ), wxS( "CROSSED" ) );
        addLine( screen, at( -5, 8 ), at( 0, 8 ), LAYER_WIRE );
        addLine( screen, at( 7, 6 ), at( 7, 10 ), LAYER_WIRE );

        // two harness ports of one type end to end: ONE takes 400 mil, and TWO starts there
        port( at( 0, 14 ), wxS( "ONE{SCL SDA}" ) );
        addLine( screen, at( 0, 14 ), at( 0, 18 ), LAYER_BUS );
        port( at( 4, 14 ), wxS( "TWO{SCL SDA}" ) );
        addLine( screen, at( 4, 14 ), at( 4, 18 ), LAYER_BUS );

        // the end of a wire under BODY_CROSSED, which takes 1100 mil: only a port's ends connect, so its name wins
        port( at( 0, 22 ), wxS( "BODY_CROSSED" ) );
        addLine( screen, at( -5, 22 ), at( 0, 22 ), LAYER_WIRE );
        addLine( screen, at( 2, 22 ), at( 2, 26 ), LAYER_WIRE );

        aSchematic.RebuildConnectivity();
    };

    WRITTEN_DESIGN written( {}, wxEmptyString, prepare );

    std::map<wxString, wxString> widths;

    for( const SCHDOC_RECORD& record : recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 18 ) )
        widths[valueOf( record, wxS( "NAME" ) )] = valueOf( record, wxS( "WIDTH" ) );

    // in Altium's units of 10 mil
    BOOST_CHECK_EQUAL( widths[wxS( "BODY_CROSSED" )], wxS( "110" ) );
    BOOST_CHECK_EQUAL( widths[wxS( "FIRST_PORT" )], wxS( "100" ) );
    BOOST_CHECK_EQUAL( widths[wxS( "SECOND" )], wxS( "60" ) );
    BOOST_CHECK_EQUAL( widths[wxS( "CROSSED" )], wxS( "80" ) );
    BOOST_CHECK_EQUAL( widths[wxS( "ONE" )], wxS( "50" ) );
    BOOST_CHECK_EQUAL( widths[wxS( "TWO" )], wxS( "40" ) );
}


BOOST_AUTO_TEST_CASE( HarnessFileWritesOverbarsAsTheRecordsDo )
{
    ALTIUM_HARNESS_TYPES types;
    types.Add( wxS( "SWD" ), { wxS( "~{RST}" ), wxS( "CLK" ) } );

    const wxString path = wxFileName::CreateTempFileName( wxS( "kictium_harness_file" ) );
    ALTIUM_SCHDOC_WRITER::WriteHarnessFile( path, types );

    wxFFile  file( path, wxS( "rb" ) );
    wxString text;
    BOOST_REQUIRE( file.ReadAll( &text ) );
    BOOST_CHECK_EQUAL( text, wxS( "SWD=R\\S\\T\\,CLK\r\n" ) );

    file.Close();
    wxRemoveFile( path );
}


BOOST_AUTO_TEST_CASE( GroupBusesReadBackWithTheirNets )
{
    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_harness" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    SETTINGS_MANAGER settings;
    SYNTHETIC_DESIGN design( settings, directory );
    addGroupBuses( design.Schematic() );

    SCH_COMPARISON result = roundTripBuilt( design.Schematic(), directory );
    report( "group buses", result );

    BOOST_CHECK_GT( result.m_netsCompared, 4 );
    BOOST_CHECK_EQUAL( result.m_netlistsDiffer, 0 );

    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
}


/// The whole export of a design of the test data, as the program makes it, in a directory of its own
struct EXPORTED_PROJECT
{
    EXPORTED_PROJECT( const wxString& aDesign, const wxString& aProjectName )
    {
        const wxString path = wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "altium_net_fallback/" )
                              + aDesign + wxS( "/" ) + aDesign + wxS( ".kicad_sch" );
        m_source.reset( EESCHEMA_HELPERS::LoadSchematic( path, true, false ) );
        BOOST_REQUIRE( m_source );

        m_directory = wxFileName::CreateTempFileName( wxS( "kictium_altium_project" ) );
        wxRemoveFile( m_directory );
        wxFileName::Mkdir( m_directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

        m_report = ExportSchematicToAltium( *m_source, m_directory, aProjectName );
        m_project = m_directory + wxS( "/" ) + aProjectName + wxS( ".PrjPcb" );
    }

    ~EXPORTED_PROJECT() { wxFileName::Rmdir( m_directory, wxPATH_RMDIR_RECURSIVE ); }

    /// The names of the schematic documents the project lists
    std::set<wxString> Documents() const
    {
        std::set<wxString> names;

        for( const wxString& file : SCHDOC_FIXTURE::documentsOf( m_project ) )
            names.insert( wxFileName( file ).GetFullName() );

        return names;
    }

    std::unique_ptr<SCHEMATIC> m_source;
    wxString                   m_directory;
    wxString                   m_project;
    ALTIUM_EXPORT_REPORT       m_report;
};


/// The designator of each part by the ids of Altium its sheets and it are imported with
static std::map<wxString, wxString> partsOf( const SCHEMATIC& aSchematic )
{
    std::map<wxString, wxString> parts;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        for( const SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );
            KIID_PATH         id( path.PathAsString() );
            id.push_back( symbol->m_Uuid );
            parts[id.AsString()] = symbol->GetRef( &path, false );
        }
    }

    return parts;
}


BOOST_AUTO_TEST_CASE( SeveralTopLevelSheetsGetASheetAboveThem )
{
    const EXPORTED_PROJECT exported( wxS( "three_tops" ), wxS( "three_tops" ) );

    BOOST_CHECK( exported.Documents()
                 == std::set<wxString>( { wxS( "alpha.SchDoc" ), wxS( "beta.SchDoc" ), wxS( "gamma.SchDoc" ),
                                          wxS( "channel_top.SchDoc" ), wxS( "three_tops_top.SchDoc" ) } ) );

    const std::vector<SCHDOC_RECORD> records = recordsOf( exported.m_directory + wxS( "/three_tops_top.SchDoc" ) );
    const std::vector<SCHDOC_RECORD> symbols = recordsOfKind( records, 15 );

    BOOST_REQUIRE_EQUAL( symbols.size(), 3u );
    BOOST_CHECK( recordsOfKind( records, 16 ).empty() );

    for( const SCHDOC_RECORD& symbol : symbols )
        BOOST_CHECK( IsAltiumTopSheetId( valueOf( symbol, wxS( "UNIQUEID" ) ) ) );

    std::set<wxString> files;

    for( const SCHDOC_RECORD& record : recordsOfKind( records, 33 ) )
        files.insert( valueOf( record, wxS( "TEXT" ) ) );

    BOOST_CHECK( files
                 == std::set<wxString>( { wxS( "alpha.SchDoc" ), wxS( "beta.SchDoc" ), wxS( "gamma.SchDoc" ) } ) );

    BOOST_CHECK( std::ranges::any_of( exported.m_report.m_losses,
                                      []( const auto& aLoss )
                                      {
                                          return aLoss.first.Contains( wxS( "three_tops_top.SchDoc" ) );
                                      } ) );

    // every part's path begins with the id of the symbol of its top-level sheet, and so does the annotation file
    for( const auto& [footprint, path] : AltiumBoardLinks( *exported.m_source ).m_parts )
        BOOST_CHECK_MESSAGE( IsAltiumTopSheetId( path.Mid( 1 ).BeforeFirst( '\\' ) ), path );

    wxString annotation;
    BOOST_REQUIRE(
            wxFFile( exported.m_directory + wxS( "/three_tops.Annotation" ), wxS( "rb" ) ).ReadAll( &annotation ) );

    for( const ALTIUM_ANNOTATION_ENTRY& entry : ParseAltiumAnnotation( annotation ) )
        BOOST_CHECK( IsAltiumTopSheetId( entry.m_uniqueId.Mid( 1 ).BeforeFirst( '\\' ) ) );
}


BOOST_AUTO_TEST_CASE( TheSheetAboveTakesNoNameTheDesignUses )
{
    // the design has a sheet file channel_top.kicad_sch
    const EXPORTED_PROJECT exported( wxS( "three_tops" ), wxS( "channel" ) );

    BOOST_CHECK( exported.Documents().count( wxS( "channel_top.SchDoc" ) ) );
    BOOST_CHECK( exported.Documents().count( wxS( "channel_top_1.SchDoc" ) ) );
}


BOOST_AUTO_TEST_CASE( OurImportTakesTheSheetAboveAwayAgain )
{
    const EXPORTED_PROJECT exported( wxS( "three_tops" ), wxS( "three_tops" ) );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> back = load( exported.m_project, settings, true );

    std::set<wxString> tops;

    for( const SCH_SHEET* sheet : back->GetTopLevelSheets() )
        tops.insert( wxFileName( sheet->GetFileName() ).GetName() );

    BOOST_CHECK( tops == std::set<wxString>( { wxS( "alpha" ), wxS( "beta" ), wxS( "gamma" ) } ) );
    BOOST_CHECK_EQUAL( back->Hierarchy().size(), exported.m_source->Hierarchy().size() );

    // each part of the board, by its footprint's path from the SOURCEUNIQUEID, has the designator it had
    const std::map<wxString, wxString> parts = partsOf( *back );
    const std::map<wxString, wxString> source = partsOf( *exported.m_source );
    const ALTIUM_BOARD_LINKS           links = AltiumBoardLinks( *exported.m_source );

    BOOST_CHECK_EQUAL( links.m_parts.size(), 7u );

    for( const auto& [footprint, id] : links.m_parts )
    {
        const wxString imported = AltiumFootprintPath( id, wxEmptyString ).AsString();

        BOOST_REQUIRE_MESSAGE( parts.count( imported ) && source.count( footprint ), id );
        BOOST_CHECK_EQUAL( parts.at( imported ), source.at( footprint ) );
    }
}


BOOST_AUTO_TEST_CASE( ASheetOfSymbolsAloneWhichIsNotOursStays )
{
    // its top-level sheet holds two sheet symbols without entries, as the one the export adds does
    const EXPORTED_PROJECT exported( wxS( "no_room" ), wxS( "no_room" ) );

    BOOST_CHECK_EQUAL( exported.Documents().size(), 3u );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> back = load( exported.m_project, settings, true );

    BOOST_REQUIRE_EQUAL( back->GetTopLevelSheets().size(), 1u );
    BOOST_CHECK_EQUAL( back->Hierarchy().size(), 3u );
}


/// Writes a document again with one record more, as if it had been drawn on in Altium
static void appendRecord( const wxString& aDocument, const std::string& aRecord )
{
    std::map<std::string, std::vector<uint8_t>> streams;

    {
        ALTIUM_COMPOUND_FILE file( aDocument );

        for( const std::string name : { "FileHeader", "Storage", "Additional" } )
        {
            const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { name } );

            if( !entry )
                continue;

            std::vector<uint8_t>& bytes = streams[name];
            bytes.resize( file.GetValidatedStreamSize( entry ) );
            file.GetCompoundFileReader().ReadFile( entry, 0, reinterpret_cast<char*>( bytes.data() ), bytes.size() );
        }
    }

    // a record is its length, its text and a closing zero, which the length counts
    std::vector<uint8_t>& records = streams.at( "FileHeader" );
    const uint32_t        length = static_cast<uint32_t>( aRecord.size() + 1 );

    for( int byte = 0; byte < 4; byte++ )
        records.push_back( static_cast<uint8_t>( length >> ( 8 * byte ) ) );

    records.insert( records.end(), aRecord.begin(), aRecord.end() );
    records.push_back( 0 );

    COMPOUND_FILE_WRITER writer;

    for( const auto& [name, bytes] : streams )
        writer.AddStream( name, bytes );

    writer.Write( aDocument );
}


BOOST_AUTO_TEST_CASE( TheSheetAboveWhichWasDrawnOnStays )
{
    const EXPORTED_PROJECT exported( wxS( "three_tops" ), wxS( "three_tops" ) );

    appendRecord( exported.m_directory + wxS( "/three_tops_top.SchDoc" ),
                  "|RECORD=27|OwnerPartId=-1|LineWidth=1|Color=8388608|LocationCount=2|X1=100|Y1=100|X2=200|Y2=100" );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> back = load( exported.m_project, settings, true );

    BOOST_REQUIRE_EQUAL( back->GetTopLevelSheets().size(), 1u );
    BOOST_CHECK_EQUAL( wxFileName( back->GetTopLevelSheets().front()->GetFileName() ).GetName(),
                       wxString( wxS( "three_tops_top" ) ) );

    // every sheet of the design, below the added one
    BOOST_CHECK_EQUAL( back->Hierarchy().size(), exported.m_source->Hierarchy().size() + 1 );

    size_t wires = 0;

    for( const SCH_ITEM* item : back->GetTopLevelSheets().front()->GetScreen()->Items().OfType( SCH_LINE_T ) )
    {
        if( static_cast<const SCH_LINE*>( item )->IsWire() )
            wires++;
    }

    BOOST_CHECK_EQUAL( wires, 1u );
}


/// Altium reports a bus label where the bus turns or branches as placed on a wire
BOOST_AUTO_TEST_CASE( BusLabelsKeepOffTheCornersOfTheirBuses )
{
    // as the command line loads it, with the project's text sizes, which say how much room a label takes
    const wxString path =
            wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "issue21798/issue21798.kicad_sch" );
    std::unique_ptr<SCHEMATIC> schematic( EESCHEMA_HELPERS::LoadSchematic( path, true, false ) );
    BOOST_REQUIRE( schematic );

    const LINKED_EXPORT written( *schematic );

    // a point of a record in 0.0001 mil, which is what a fraction of Altium's unit of 10 mil is a millionth part of
    const auto pointOf = []( const SCHDOC_RECORD& aRecord, const wxString& aX, const wxString& aY )
    {
        const auto value = [&]( const wxString& aKey )
        {
            long whole = 0;
            long fraction = 0;
            valueOf( aRecord, aKey ).ToLong( &whole );
            valueOf( aRecord, aKey + wxS( "_FRAC" ) ).ToLong( &fraction );
            return whole * 100000LL + fraction;
        };

        return std::make_pair( value( aX ), value( aY ) );
    };

    int busLabels = 0;

    for( const auto& [document, records] : written.m_records )
    {
        for( const SCHDOC_RECORD& label : recordsOfKind( records, 25 ) )
        {
            if( valueOf( label, wxS( "TEXT" ) ) != wxS( "D[0..1]" ) )
                continue;

            const auto at = pointOf( label, wxS( "LOCATION.X" ), wxS( "LOCATION.Y" ) );
            bool       isOnHorizontal = false;
            bool       isOnVertical = false;

            for( const SCHDOC_RECORD& bus : recordsOfKind( records, 26 ) )
            {
                const auto start = pointOf( bus, wxS( "X1" ), wxS( "Y1" ) );
                const auto end = pointOf( bus, wxS( "X2" ), wxS( "Y2" ) );

                if( at.first < std::min( start.first, end.first ) || at.first > std::max( start.first, end.first )
                    || at.second < std::min( start.second, end.second )
                    || at.second > std::max( start.second, end.second ) )
                {
                    continue;
                }

                isOnHorizontal = isOnHorizontal || start.second == end.second;
                isOnVertical = isOnVertical || start.first == end.first;
            }

            busLabels++;
            // on its bus, and on a straight piece of it
            BOOST_CHECK_MESSAGE( isOnHorizontal != isOnVertical, document );
        }
    }

    BOOST_CHECK_EQUAL( busLabels, 2 );
}


/// The export of the design of issue23840, whose sheet entry LED_B takes its range from a group bus, with texts of
/// its labels and sheet entries written otherwise
static std::unique_ptr<LINKED_EXPORT> exportedRangedEntry( const std::map<wxString, wxString>& aTexts )
{
    const wxString path =
            wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "issue23840/BusAndVectors.kicad_sch" );
    std::unique_ptr<SCHEMATIC> schematic( EESCHEMA_HELPERS::LoadSchematic( path, true, false ) );
    BOOST_REQUIRE( schematic );

    const auto rewrite = [&]( SCH_ITEM* aItem )
    {
        EDA_TEXT* text = dynamic_cast<EDA_TEXT*>( aItem );

        if( auto found = aTexts.find( text->GetText() ); found != aTexts.end() )
            text->SetText( found->second );
    };

    std::set<SCH_SCREEN*> done;

    for( const SCH_SHEET_PATH& sheet : schematic->Hierarchy() )
    {
        SCH_SCREEN* screen = sheet.LastScreen();

        if( !done.insert( screen ).second )
            continue;

        for( SCH_ITEM* item : screen->Items() )
        {
            if( item->Type() == SCH_LABEL_T || item->Type() == SCH_GLOBAL_LABEL_T || item->Type() == SCH_HIER_LABEL_T )
                rewrite( item );

            if( item->Type() == SCH_SHEET_T )
            {
                for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
                    rewrite( pin );
            }
        }
    }

    return std::make_unique<LINKED_EXPORT>( *schematic );
}


/// How many records of a kind, on any document, have a text
static int textsOfKind( const LINKED_EXPORT& aWritten, int aKind, const wxString& aKey, const wxString& aText )
{
    int count = 0;

    for( const auto& [document, records] : aWritten.m_records )
    {
        for( const SCHDOC_RECORD& record : recordsOfKind( records, aKind ) )
        {
            if( valueOf( record, aKey ) == aText )
                count++;
        }
    }

    return count;
}


/// True where one wire of a document has the net labels of both names: they are written at one height
static bool areOnOneWire( const LINKED_EXPORT& aWritten, const wxString& aFirst, const wxString& aSecond )
{
    for( const auto& [document, records] : aWritten.m_records )
    {
        const std::vector<SCHDOC_RECORD> labels = recordsOfKind( records, 25 );

        for( const SCHDOC_RECORD& first : labels )
        {
            for( const SCHDOC_RECORD& second : labels )
            {
                if( valueOf( first, wxS( "TEXT" ) ) == aFirst && valueOf( second, wxS( "TEXT" ) ) == aSecond
                    && valueOf( first, wxS( "LOCATION.Y" ) ) == valueOf( second, wxS( "LOCATION.Y" ) ) )
                {
                    return true;
                }
            }
        }
    }

    return false;
}


/// Altium leaves a sheet entry with a range on a harness line unconnected: the entry gets a bus of its own, with a
/// name that sorts after the nets' own, which get buses too
BOOST_AUTO_TEST_CASE( ASheetEntryWithARangeOnAGroupBusGetsABusOfItsOwn )
{
    const auto written = exportedRangedEntry( {} );

    BOOST_CHECK_EQUAL( textsOfKind( *written, 25, wxS( "TEXT" ), wxS( "ZLEDBLEDs[0..7]" ) ), 1 );
    BOOST_CHECK_EQUAL( textsOfKind( *written, 25, wxS( "TEXT" ), wxS( "CON_B_[1..8]" ) ), 1 );

    // each member's wire has both names, in the order the group lists its members
    const wxString nets[] = { wxS( "CON_B_7" ), wxS( "CON_B_8" ), wxS( "CON_B_1" ), wxS( "CON_B_2" ),
                              wxS( "CON_B_3" ), wxS( "CON_B_4" ), wxS( "CON_B_5" ), wxS( "CON_B_6" ) };

    for( int member = 0; member < 8; member++ )
    {
        const wxString added = wxString::Format( wxS( "ZLEDBLEDs%d" ), member );
        BOOST_CHECK_MESSAGE( areOnOneWire( *written, added, nets[member] ), added + wxS( " beside " ) + nets[member] );
    }

    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
    BOOST_CHECK( !written->Reports( wxS( "net names" ) ) );
}


/// Altium matches the members of an entry and a bus first to first, so a range that counts down must not be written
BOOST_AUTO_TEST_CASE( ARangedSheetEntryThatCountsDownIsWrittenRising )
{
    const auto written = exportedRangedEntry( { { wxS( "LEDs[0..7]" ), wxS( "LEDs[7..0]" ) } } );

    // the two sheet entries, and the port and bus label of their sheet
    BOOST_CHECK_EQUAL( textsOfKind( *written, 16, wxS( "NAME" ), wxS( "LEDs[0..7]" ) ), 2 );
    BOOST_CHECK_EQUAL( textsOfKind( *written, 18, wxS( "NAME" ), wxS( "LEDs[0..7]" ) ), 1 );
    BOOST_CHECK_EQUAL( textsOfKind( *written, 25, wxS( "TEXT" ), wxS( "LEDs[0..7]" ) ), 1 );

    // KiCad gives the first member of the group to LEDs0, however the range is written
    BOOST_CHECK( areOnOneWire( *written, wxS( "ZLEDBLEDs0" ), wxS( "CON_B_7" ) ) );
    BOOST_CHECK( !written->Reports( wxS( "does not join" ) ) );
}


BOOST_AUTO_TEST_CASE( TheAddedBusSortsAfterTheNetNamesAndTheReportSaysWhichItCannotKeep )
{
    const auto written = exportedRangedEntry( { { wxS( "{CON_B_7 CON_B_8 CON_B_[1..3] CON_B_[4..6]}" ),
                                                  wxS( "{ZN_1 ZN_2 CON_B_[1..3] CON_B_4 ALPHA BETA}" ) },
                                                { wxS( "CON_B_7" ), wxS( "ZN_1" ) },
                                                { wxS( "CON_B_8" ), wxS( "ZN_2" ) },
                                                { wxS( "CON_B_5" ), wxS( "ALPHA" ) },
                                                { wxS( "CON_B_6" ), wxS( "BETA" ) } } );

    BOOST_CHECK_EQUAL( textsOfKind( *written, 25, wxS( "TEXT" ), wxS( "ZZLEDBLEDs[0..7]" ) ), 1 );
    BOOST_CHECK_EQUAL( textsOfKind( *written, 25, wxS( "TEXT" ), wxS( "ZN_[1..2]" ) ), 1 );
    BOOST_CHECK_EQUAL( textsOfKind( *written, 25, wxS( "TEXT" ), wxS( "CON_B_[1..4]" ) ), 1 );

    // names that end in no number can be no bus's members
    BOOST_CHECK( written->Reports( wxS( "net names ALPHA, BETA (Altium may name these nets after the bus" ) ) );
}


/// The design's pins are divided into nets while it is renamed for Altium as they are before and after
static void checkSameDivision( SCHEMATIC& aSchematic )
{
    const auto division = [&]()
    {
        std::map<wxString, std::set<wxString>> nets;

        for( const SCH_SHEET_PATH& sheet : aSchematic.Hierarchy() )
        {
            for( const SCH_ITEM* item : sheet.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
            {
                for( const SCH_PIN* pin : static_cast<const SCH_SYMBOL*>( item )->GetPins( &sheet ) )
                {
                    if( const SCH_CONNECTION* connection = pin->Connection( &sheet ) )
                        nets[connection->Name()].insert( sheet.PathAsString() + pin->m_Uuid.AsString() );
                }
            }
        }

        std::set<std::set<wxString>> result;

        for( const auto& [name, pins] : nets )
            result.insert( pins );

        return result;
    };

    aSchematic.ConnectionGraph()->Recalculate( aSchematic.Hierarchy(), true );
    const auto before = division();
    BOOST_REQUIRE( !before.empty() );

    {
        const ALTIUM_CASE_NAMES names( aSchematic );
        BOOST_CHECK( division() == before );
    }

    BOOST_CHECK( division() == before );
}


BOOST_AUTO_TEST_CASE( TheRenamingTellsWhereNetsAreDividedOtherwise )
{
    BOOST_CHECK( !ALTIUM_CASE_NAMES::IsDividedOtherwise(
            { { wxS( "a" ), wxS( "a" ) }, { wxS( "a" ), wxS( "a" ) }, { wxS( "A" ), wxS( "A_2" ) } } ) );

    // one net in two, two in one, and a pin which has lost its net
    BOOST_CHECK(
            ALTIUM_CASE_NAMES::IsDividedOtherwise( { { wxS( "a" ), wxS( "a_2" ) }, { wxS( "a" ), wxS( "a" ) } } ) );
    BOOST_CHECK( ALTIUM_CASE_NAMES::IsDividedOtherwise( { { wxS( "b" ), wxS( "c" ) }, { wxS( "c" ), wxS( "c" ) } } ) );
    BOOST_CHECK( ALTIUM_CASE_NAMES::IsDividedOtherwise( { { wxS( "a" ), wxString() }, { wxS( "a" ), wxString() } } ) );
}


// Altium ignores case in net names: nets which differ in that alone, and would meet, are written under names of their
// own, as a board of the design is to be told (#1349)
BOOST_AUTO_TEST_CASE( NetsWhichDifferInCaseAloneKeepApart )
{
    const EXPORTED_PROJECT exported( wxS( "case_names" ), wxS( "case_names" ) );
    checkSameDivision( *exported.m_source );

    // the names as a document writes them on its net labels, ports, sheet entries and power objects
    const auto namesOf = [&]( const wxString& aDocument )
    {
        std::set<wxString> names;

        for( const SCHDOC_RECORD& record : recordsOf( exported.m_directory + wxS( "/" ) + aDocument ) )
        {
            for( const auto& [kind, key] :
                 { std::make_pair( 25, wxS( "TEXT" ) ), std::make_pair( 17, wxS( "TEXT" ) ),
                   std::make_pair( 18, wxS( "NAME" ) ), std::make_pair( 16, wxS( "NAME" ) ) } )
            {
                if( !recordsOfKind( { record }, kind ).empty() )
                    names.insert( valueOf( record, key ) );
            }
        }

        return names;
    };

    const std::set<wxString> top = namesOf( wxS( "case_names.SchDoc" ) );

    // the power object's before the port's, that before the global label's and the net label's, then the first in order
    for( const wxString& name :
         { wxS( "LOC" ), wxS( "Loc_2" ), wxS( "GBL" ), wxS( "Gbl_2" ), wxS( "PWR" ), wxS( "Pwr_2" ), wxS( "SIG" ),
           wxS( "Sig_2" ), wxS( "D0" ), wxS( "d0" ), wxS( "D[0..1]" ), wxS( "d[0..1]" ), wxS( "pwr_3" ) } )
    {
        BOOST_CHECK_MESSAGE( top.count( name ), name );
    }

    for( const wxString& name : { wxS( "Loc" ), wxS( "Gbl" ), wxS( "Pwr" ), wxS( "Sig" ), wxS( "pwr" ) } )
    {
        BOOST_CHECK_MESSAGE( !top.count( name ), name );
    }

    // a net label of another sheet meets none of them
    BOOST_CHECK( namesOf( wxS( "kid.SchDoc" ) ).count( wxS( "loc" ) ) );

    for( const wxString& net : { wxS( "/Loc" ), wxS( "Gbl" ), wxS( "Pwr" ), wxS( "/Sig" ), wxS( "/pwr" ) } )
    {
        BOOST_CHECK_MESSAGE( std::ranges::any_of( exported.m_report.m_losses,
                                                  [&]( const auto& aLoss )
                                                  {
                                                      return aLoss.first.StartsWith( wxS( "SchDoc: net " ) + net
                                                                                     + wxS( " (written as " ) );
                                                  } ),
                             net );
    }

    // the members of the two vector buses stay one in Altium
    BOOST_CHECK( std::ranges::any_of( exported.m_report.m_losses,
                                      []( const auto& aLoss )
                                      {
                                          return aLoss.first.StartsWith( wxS( "SchDoc: nets /D0 and /d0 are one" ) );
                                      } ) );

    // the design is as it was, and the board is told the names under its own
    const std::map<wxString, wxString> expected = { { wxS( "/Loc" ), wxS( "/Loc_2" ) },
                                                    { wxS( "Gbl" ), wxS( "Gbl_2" ) },
                                                    { wxS( "Pwr" ), wxS( "Pwr_2" ) },
                                                    { wxS( "/Sig" ), wxS( "/Sig_2" ) },
                                                    { wxS( "/pwr" ), wxS( "/pwr_3" ) } };

    for( int turn = 0; turn < 2; turn++ )
    {
        const ALTIUM_CASE_NAMES names( *exported.m_source );

        BOOST_CHECK( names.NetNames() == expected );
    }

    ALTIUM_BOARD_LINKS links;
    links.m_netNames = expected;
    links.m_parts[wxS( "/a/b" )] = wxS( "\\PART" );

    const ALTIUM_BOARD_LINKS back = ALTIUM_BOARD_LINKS::FromText( links.ToText() );

    BOOST_CHECK( back.m_netNames == expected );
    BOOST_CHECK( back.m_parts == links.m_parts );
}


// The members of group buses, with a prefix and through an alias, and a member of a vector bus which the sheet above
// names: none is renamed, and the report says which nets Altium joins (#1349)
BOOST_AUTO_TEST_CASE( BusMembersWhichDifferInCaseAloneAreReported )
{
    const EXPORTED_PROJECT exported( wxS( "case_buses" ), wxS( "case_buses" ) );
    checkSameDivision( *exported.m_source );

    const ALTIUM_CASE_NAMES names( *exported.m_source );

    BOOST_CHECK( names.NetNames().empty() );

    // and parts' hidden power pins cannot be renamed either
    for( const wxString& pair :
         { wxS( "/X.A and /X.a" ), wxS( "/B and /b" ), wxS( "/D0 and /d0" ), wxS( "VCC and vcc" ) } )
    {
        BOOST_TEST_CONTEXT( pair )
        {
            BOOST_CHECK( std::ranges::any_of( exported.m_report.m_losses,
                                              [&]( const auto& aLoss )
                                              {
                                                  return aLoss.first.StartsWith( wxS( "SchDoc: nets " ) + pair
                                                                                 + wxS( " are one net in Altium" ) );
                                              } ) );
        }
    }
}


// Two harness types whose names differ in case alone: which of them Altium takes for one is not known, so each gets a
// name of its own (#1349)
BOOST_AUTO_TEST_CASE( HarnessTypesWhichDifferInCaseAloneGetNamesOfTheirOwn )
{
    ALTIUM_HARNESS_TYPES types;

    BOOST_CHECK_EQUAL( types.Add( wxS( "Harness" ), { wxS( "a" ) } ), wxS( "Harness" ) );
    BOOST_CHECK_EQUAL( types.Add( wxS( "HARNESS" ), { wxS( "b" ) } ), wxS( "HARNESS_1" ) );
    BOOST_CHECK( types.Renamed()
                 == ( std::vector<std::pair<wxString, wxString>>{ { wxS( "HARNESS" ), wxS( "HARNESS_1" ) } } ) );
}


// The rule above all others: where the renaming would change which pins are on which net, nothing is renamed and the
// report says which nets Altium joins.  Here one of the labels of a net is written with a text variable (#1349)
BOOST_AUTO_TEST_CASE( NothingIsRenamedWhereTheRenamingWouldDivideANet )
{
    const EXPORTED_PROJECT exported( wxS( "case_divided" ), wxS( "case_divided" ) );
    checkSameDivision( *exported.m_source );

    const ALTIUM_CASE_NAMES names( *exported.m_source );

    BOOST_CHECK( names.NetNames().empty() );
    BOOST_CHECK( std::ranges::any_of( exported.m_report.m_losses,
                                      []( const auto& aLoss )
                                      {
                                          return aLoss.first.StartsWith(
                                                         wxS( "SchDoc: nets /Net and /net are one net in Altium" ) )
                                                 && aLoss.first.Contains( wxS( "nothing is renamed" ) );
                                      } ) );
}


// The design which the export renames may be the one a user has open: it comes back as it was, after an export and
// after one which fails (#1349)
BOOST_AUTO_TEST_CASE( TheDesignComesBackFromAnExportWhichRenamed )
{
    for( const wxString& design : { wxS( "case_names" ), wxS( "case_bus_range" ), wxS( "case_divided" ) } )
    {
        BOOST_TEST_CONTEXT( design )
        {
            const wxString path = wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() )
                                  + wxS( "altium_net_fallback/" ) + design + wxS( "/" ) + design + wxS( ".kicad_sch" );
            std::unique_ptr<SCHEMATIC> schematic( EESCHEMA_HELPERS::LoadSchematic( path, true, false ) );
            BOOST_REQUIRE( schematic );
            checkSameDivision( *schematic );

            KI_TEST::SCOPED_TEMP_DIR directory( "altium-case-restore" );

            // every sheet as it would be saved, whether it counts as changed, the net of every pin and the bus aliases
            const auto state = [&]()
            {
                std::vector<wxString> all;
                std::set<SCH_SCREEN*> saved;

                for( const SCH_SHEET_PATH& sheet : schematic->Hierarchy() )
                {
                    SCH_SCREEN* screen = sheet.LastScreen();

                    for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
                    {
                        for( const SCH_PIN* pin : static_cast<const SCH_SYMBOL*>( item )->GetPins( &sheet ) )
                        {
                            if( const SCH_CONNECTION* connection = pin->Connection( &sheet ) )
                            {
                                all.push_back( sheet.PathAsString() + pin->m_Uuid.AsString() + wxS( " " )
                                               + connection->Name() );
                            }
                        }
                    }

                    if( !saved.insert( screen ).second )
                        continue;

                    all.push_back( screen->IsContentModified() ? wxS( "modified" ) : wxS( "as loaded" ) );

                    const wxString     file = directory.PathStr() + wxS( "/sheet.kicad_sch" );
                    SCH_IO_KICAD_SEXPR io;
                    io.SaveSchematicFile( file, sheet.Last(), schematic.get() );

                    wxString text;
                    BOOST_REQUIRE( wxFFile( file, wxS( "rb" ) ).ReadAll( &text ) );
                    all.push_back( text );
                }

                for( const std::shared_ptr<BUS_ALIAS>& alias : schematic->GetAllBusAliases() )
                {
                    all.push_back( alias->GetName() );

                    for( const wxString& member : alias->Members() )
                        all.push_back( member );
                }

                std::sort( all.begin(), all.end() );
                return all;
            };

            const std::vector<wxString> before = state();

            KI_TEST::SCOPED_TEMP_DIR out( "altium-case-export" );
            ExportSchematicToAltium( *schematic, out.PathStr(), design );
            BOOST_CHECK( state() == before );

            // a directory where the sheet's document is to be written
            const wxString sheet = design == wxS( "case_bus_range" ) ? wxString( wxS( "left" ) ) : design;

            KI_TEST::SCOPED_TEMP_DIR blocked( "altium-case-blocked" );
            BOOST_REQUIRE( wxFileName::Mkdir( blocked.PathStr() + wxS( "/" ) + sheet + wxS( ".SchDoc" ) ) );
            BOOST_CHECK_THROW( ExportSchematicToAltium( *schematic, blocked.PathStr(), design ), IO_ERROR );
            BOOST_CHECK( state() == before );
        }
    }
}


// A power flag is there for the rule check alone. As a graphical part Altium compares no component, pin or net of it
// with the board, and keeps it drawn; read back it is the power flag it was
BOOST_AUTO_TEST_CASE( PowerFlagsAreGraphicalPartsAndComeBackAsPowerFlags )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    std::unique_ptr<LIB_SYMBOL> flag = std::make_unique<LIB_SYMBOL>( wxS( "PWR_FLAG" ) );
    flag->SetGlobalPower();
    flag->GetReferenceField().SetText( wxS( "#FLG" ) );

    SCH_PIN* pin = new SCH_PIN( flag.get() );
    pin->SetNumber( wxS( "1" ) );
    pin->SetPosition( VECTOR2I( 0, 0 ) );
    pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_OUT );
    pin->SetLength( 0 );
    flag->AddDrawItem( pin, false );

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                placeOnePinSymbol( aSchematic, *flag, wxS( "#FLG01" ),
                                                   VECTOR2I( 60 * GRID, 180 * GRID ) );
                                aSchematic.RefreshHierarchy();
                            } );

    const std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );

    BOOST_CHECK_EQUAL( componentValues( records, wxS( "COMPONENTKIND" ) )[wxS( "PWR_FLAG" )], wxS( "2" ) );
    BOOST_CHECK_EQUAL( componentValues( records, wxS( "COMPONENTKINDVERSION2" ) )[wxS( "PWR_FLAG" )], wxS( "<none>" ) );
    BOOST_CHECK_EQUAL( componentValues( records, wxS( "COMPONENTKINDVERSION3" ) )[wxS( "PWR_FLAG" )], wxS( "<none>" ) );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> read = load( written.m_directory + wxS( "/synthetic.SchDoc" ), settings, false );
    int                        flags = 0;

    for( const SCH_SHEET_PATH& path : read->Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->GetRef( &path, false ) != wxS( "#FLG01" ) )
                continue;

            flags++;
            BOOST_CHECK( symbol->IsPower() );
            BOOST_REQUIRE_EQUAL( symbol->GetLibPins().size(), 1u );
            BOOST_CHECK( symbol->GetLibPins()[0]->GetType() == ELECTRICAL_PINTYPE::PT_POWER_OUT );
        }
    }

    BOOST_CHECK_EQUAL( flags, 1 );
}


// A part kept off the board: mechanical in Altium where it is in the bill of materials, graphical where it is not.
// Both marks come back, and a mechanical part of Altium's own, which has no mark of ours, stays on the board
BOOST_AUTO_TEST_CASE( PartsKeptOffTheBoardKeepBothMarks )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    auto makePart = []( const wxString& aName )
    {
        std::unique_ptr<LIB_SYMBOL> part = std::make_unique<LIB_SYMBOL>( aName );
        part->GetReferenceField().SetText( wxS( "R" ) );

        SCH_PIN* pin = new SCH_PIN( part.get() );
        pin->SetNumber( wxS( "1" ) );
        pin->SetPosition( VECTOR2I( 0, 0 ) );
        pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE );
        part->AddDrawItem( pin, false );
        return part;
    };

    const std::unique_ptr<LIB_SYMBOL> counted = makePart( wxS( "Counted" ) );
    const std::unique_ptr<LIB_SYMBOL> uncounted = makePart( wxS( "Uncounted" ) );
    const std::unique_ptr<LIB_SYMBOL> mounted = makePart( wxS( "Mounted" ) );

    WRITTEN_DESIGN written(
            {}, wxEmptyString,
            [&]( SCHEMATIC& aSchematic )
            {
                SCH_SYMBOL* first =
                        placeOnePinSymbol( aSchematic, *counted, wxS( "R90" ), VECTOR2I( 60 * GRID, 180 * GRID ) );
                first->SetExcludedFromBoard( true );

                SCH_SYMBOL* second =
                        placeOnePinSymbol( aSchematic, *uncounted, wxS( "R91" ), VECTOR2I( 70 * GRID, 180 * GRID ) );
                second->SetExcludedFromBoard( true );
                second->SetExcludedFromBOM( true );

                placeOnePinSymbol( aSchematic, *mounted, wxS( "R92" ), VECTOR2I( 80 * GRID, 180 * GRID ) );
                aSchematic.RefreshHierarchy();
            } );

    const std::vector<SCHDOC_RECORD> records = written.Records( wxS( "synthetic.SchDoc" ) );
    std::map<wxString, wxString>     kinds = componentValues( records, wxS( "COMPONENTKIND" ) );

    BOOST_CHECK_EQUAL( kinds[wxS( "Counted" )], wxS( "1" ) );
    BOOST_CHECK_EQUAL( kinds[wxS( "Uncounted" )], wxS( "2" ) );
    BOOST_CHECK_EQUAL( kinds[wxS( "Mounted" )], wxS( "<none>" ) );
    BOOST_CHECK_EQUAL( written.m_omissions["symbol.offBoard.mechanical"], 1 );
    BOOST_CHECK_EQUAL( written.m_omissions["symbol.offBoard.graphical"], 1 );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> read = load( written.m_directory + wxS( "/synthetic.SchDoc" ), settings, false );
    int                        found = 0;

    for( const SCH_SHEET_PATH& path : read->Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL*    symbol = static_cast<SCH_SYMBOL*>( item );
            const wxString reference = symbol->GetRef( &path, false );

            if( reference != wxS( "R90" ) && reference != wxS( "R91" ) && reference != wxS( "R92" ) )
                continue;

            found++;
            BOOST_CHECK_EQUAL( symbol->GetExcludedFromBoard(), reference != wxS( "R92" ) );
            BOOST_CHECK_EQUAL( symbol->GetExcludedFromBOM(), reference == wxS( "R91" ) );

            for( SCH_FIELD& field : symbol->GetFields() )
                BOOST_CHECK( !field.GetName().StartsWith( wxS( "KiCad_" ) ) );
        }
    }

    BOOST_CHECK_EQUAL( found, 3 );
}


// A part left out of the bill of materials is Standard (No BOM) to Altium, and a net tie keeps a kind of its own in
// and out of the bill; read back, and written again, each is what it was (#1355)
BOOST_AUTO_TEST_CASE( PartsLeftOutOfTheBillOfMaterialsStayOutOfIt )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    auto makePart = []( const wxString& aName )
    {
        std::unique_ptr<LIB_SYMBOL> part = std::make_unique<LIB_SYMBOL>( aName );
        part->GetReferenceField().SetText( wxS( "R" ) );

        SCH_PIN* pin = new SCH_PIN( part.get() );
        pin->SetNumber( wxS( "1" ) );
        pin->SetPosition( VECTOR2I( 0, 0 ) );
        pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE );
        part->AddDrawItem( pin, false );
        return part;
    };

    const std::unique_ptr<LIB_SYMBOL> plain = makePart( wxS( "Plain" ) );
    const std::unique_ptr<LIB_SYMBOL> unbilled = makePart( wxS( "Unbilled" ) );
    const std::unique_ptr<LIB_SYMBOL> tie = makePart( wxS( "Tie" ) );
    tie->SetKeyWords( wxS( "net tie short" ) );
    const std::unique_ptr<LIB_SYMBOL> billedTie = makePart( wxS( "BilledTie" ) );
    billedTie->SetFPFilters( { wxS( "Net*Tie*" ) } );

    WRITTEN_DESIGN written(
            {}, wxEmptyString,
            [&]( SCHEMATIC& aSchematic )
            {
                placeOnePinSymbol( aSchematic, *plain, wxS( "R90" ), VECTOR2I( 60 * GRID, 180 * GRID ) );
                placeOnePinSymbol( aSchematic, *unbilled, wxS( "R91" ), VECTOR2I( 70 * GRID, 180 * GRID ) )
                        ->SetExcludedFromBOM( true );
                placeOnePinSymbol( aSchematic, *tie, wxS( "R92" ), VECTOR2I( 80 * GRID, 180 * GRID ) )
                        ->SetExcludedFromBOM( true );
                placeOnePinSymbol( aSchematic, *billedTie, wxS( "R93" ), VECTOR2I( 90 * GRID, 180 * GRID ) );
                aSchematic.RefreshHierarchy();
            } );

    // Altium writes Standard (No BOM) into the second version's field alone, and a net tie into the first
    auto check = []( const std::vector<SCHDOC_RECORD>& aRecords )
    {
        std::map<wxString, wxString> first = componentValues( aRecords, wxS( "COMPONENTKIND" ) );
        std::map<wxString, wxString> second = componentValues( aRecords, wxS( "COMPONENTKINDVERSION2" ) );

        BOOST_CHECK_EQUAL( second[wxS( "Plain" )], wxS( "<none>" ) );
        BOOST_CHECK_EQUAL( second[wxS( "Unbilled" )], wxS( "5" ) );
        BOOST_CHECK_EQUAL( first[wxS( "Unbilled" )], wxS( "<none>" ) );
        BOOST_CHECK_EQUAL( first[wxS( "Tie" )], wxS( "4" ) );
        BOOST_CHECK_EQUAL( first[wxS( "BilledTie" )], wxS( "3" ) );
        BOOST_CHECK_EQUAL( second[wxS( "Tie" )], wxS( "<none>" ) );
        BOOST_CHECK_EQUAL( second[wxS( "BilledTie" )], wxS( "<none>" ) );
    };

    check( written.Records( wxS( "synthetic.SchDoc" ) ) );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> read = load( written.m_directory + wxS( "/synthetic.SchDoc" ), settings, false );
    int                        found = 0;

    for( const SCH_SHEET_PATH& path : read->Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL*    symbol = static_cast<SCH_SYMBOL*>( item );
            const wxString reference = symbol->GetRef( &path, false );

            if( reference.Len() != 3 || !reference.StartsWith( wxS( "R9" ) ) )
                continue;

            found++;
            BOOST_CHECK_EQUAL( symbol->GetExcludedFromBOM(), reference == wxS( "R91" ) || reference == wxS( "R92" ) );
            BOOST_CHECK( !symbol->GetExcludedFromBoard() );
        }
    }

    BOOST_CHECK_EQUAL( found, 4 );

    WRITTEN_DESIGN again( {}, wxEmptyString,
                          [&]( SCHEMATIC& aSchematic )
                          {
                              for( const SCH_SHEET_PATH& path : read->Hierarchy() )
                              {
                                  for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
                                  {
                                      SCH_SYMBOL*    symbol = static_cast<SCH_SYMBOL*>( item );
                                      const wxString reference = symbol->GetRef( &path, false );

                                      if( reference.Len() != 3 || !reference.StartsWith( wxS( "R9" ) ) )
                                          continue;

                                      SCH_SYMBOL* copy = placeOnePinSymbol( aSchematic, *symbol->GetLibSymbolRef(),
                                                                            reference, symbol->GetPosition() );
                                      copy->SetExcludedFromBOM( symbol->GetExcludedFromBOM() );
                                  }
                              }

                              aSchematic.RefreshHierarchy();
                          } );

    check( again.Records( wxS( "synthetic.SchDoc" ) ) );
}


// A sheet and a library which Altium saved, with parts of Standard (No BOM): they stay out of the bill of materials
BOOST_AUTO_TEST_CASE( AltiumsPartsWithoutABillOfMaterialsComeInLeftOut )
{
    const wxString directory =
            wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "/plugins/altium/issue22943/" );

    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> read = load( directory + wxS( "1_cover.SchDoc" ), settings, false );
    int                        parts = 0;
    int                        leftOut = 0;

    for( const SCH_SHEET_PATH& path : read->Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            parts++;
            leftOut += static_cast<SCH_SYMBOL*>( item )->GetExcludedFromBOM();
        }
    }

    BOOST_CHECK_EQUAL( parts, 13 );
    BOOST_CHECK_EQUAL( leftOut, 13 );

    SCH_IO_ALTIUM            plugin;
    std::vector<LIB_SYMBOL*> symbols;
    plugin.EnumerateSymbolLib( symbols, directory + wxS( "mounting_holes.SchLib" ) );

    BOOST_CHECK_EQUAL( std::count_if( symbols.begin(), symbols.end(),
                                      []( const LIB_SYMBOL* aSymbol )
                                      {
                                          return aSymbol->GetExcludedFromBOM();
                                      } ),
                       2 );
}


// Altium has no "Do not populate" on a part, and no variant is written: the report counts both (#1357)
BOOST_AUTO_TEST_CASE( ExportReportCountsPartsNotToBePopulatedAndVariants )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    std::unique_ptr<LIB_SYMBOL> part = std::make_unique<LIB_SYMBOL>( wxS( "Part" ) );
    part->GetReferenceField().SetText( wxS( "R" ) );

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                placeOnePinSymbol( aSchematic, *part, wxS( "R90" ), VECTOR2I( 60 * GRID, 180 * GRID ) )
                                        ->SetDNPProp( true );
                                placeOnePinSymbol( aSchematic, *part, wxS( "R91" ), VECTOR2I( 70 * GRID, 180 * GRID ) )
                                        ->SetDNPProp( true );
                                placeOnePinSymbol( aSchematic, *part, wxS( "R92" ), VECTOR2I( 80 * GRID, 180 * GRID ) );
                                aSchematic.AddVariant( wxS( "Lite" ) );
                                aSchematic.RefreshHierarchy();
                            } );

    const ALTIUM_EXPORT_REPORT report =
            ExportSchematicToAltium( written.m_design->Schematic(), written.m_directory, wxS( "report" ) );

    auto countOf = [&]( const wxString& aPhrase )
    {
        int count = 0;

        for( const auto& [reason, number] : report.m_losses )
        {
            if( reason.Contains( aPhrase ) )
                count += number;
        }

        return count;
    };

    BOOST_CHECK_EQUAL( countOf( wxS( "marked Do not populate" ) ), 2 );
    BOOST_CHECK_EQUAL( countOf( wxS( "design variants" ) ), 1 );
}


// Altium drops the spaces at the ends of a parameter on its board when it next saves it, so neither document holds any
BOOST_AUTO_TEST_CASE( ParametersHaveNoSpacesAtTheirEnds )
{
    constexpr int GRID = SYNTHETIC_DESIGN::GRID;

    std::unique_ptr<LIB_SYMBOL> part = std::make_unique<LIB_SYMBOL>( wxS( "Padded" ) );
    part->GetReferenceField().SetText( wxS( "R" ) );

    ALTIUM_BOARD_LINKS links;

    WRITTEN_DESIGN written( {}, wxEmptyString,
                            [&]( SCHEMATIC& aSchematic )
                            {
                                SCH_SYMBOL* symbol = placeOnePinSymbol( aSchematic, *part, wxS( "R93" ),
                                                                        VECTOR2I( 60 * GRID, 180 * GRID ) );

                                SCH_FIELD field( symbol, FIELD_T::USER, wxS( "Note" ) );
                                field.SetText( wxS( "  padded\ttext \n" ) );
                                symbol->AddField( field );

                                aSchematic.RefreshHierarchy();
                                links = AltiumBoardLinks( aSchematic );
                            } );

    std::vector<wxString> values;

    for( const SCHDOC_RECORD& record : recordsOfKind( written.Records( wxS( "synthetic.SchDoc" ) ), 41 ) )
    {
        if( valueOf( record, wxS( "NAME" ) ) == wxS( "Note" ) )
            values.push_back( valueOf( record, wxS( "TEXT" ) ) );
    }

    BOOST_REQUIRE_EQUAL( values.size(), 1u );
    BOOST_CHECK_EQUAL( values[0], wxS( "padded\ttext" ) );

    int found = 0;

    for( const auto& [id, source] : links.m_sources )
    {
        for( const auto& [name, value] : source.m_parameters )
        {
            if( name == wxS( "Note" ) )
            {
                found++;
                BOOST_CHECK_EQUAL( value, wxS( "padded\ttext" ) );
            }
        }
    }

    BOOST_CHECK_EQUAL( found, 1 );
}


BOOST_AUTO_TEST_SUITE_END()
