/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <find_similar.h>
#include <properties/property_mgr.h>
#include <schematic.h>
#include <sch_field.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <settings/settings_manager.h>
#include <tools/sch_find_similar.h>

#include <algorithm>
#include <memory>


namespace
{
/// A sheet with three texts (two alike), a label with the same words, and two wires of different widths.
struct FIND_SIMILAR_SHEET
{
    FIND_SIMILAR_SHEET()
    {
        m_mgr.LoadProject( "" );
        m_schematic = std::make_unique<SCHEMATIC>( &m_mgr.Prj() );
        m_schematic->Reset();

        m_screen = new SCH_SCREEN( m_schematic.get() );
        m_sheet = new SCH_SHEET( m_schematic.get() );
        m_sheet->SetScreen( m_screen );
        m_schematic->AddTopLevelSheet( m_sheet );

        textAlpha = addText( wxS( "Alpha" ), 0 );
        textAlpha2 = addText( wxS( "Alpha" ), 100000 );
        textBeta = addText( wxS( "Beta" ), 200000 );

        label = new SCH_LABEL( VECTOR2I( 300000, 0 ), wxS( "Alpha" ) );
        m_screen->Append( label );

        wireThin = addWire( 0 );
        wireThick = addWire( 20000 );
        wireThick->SetLineWidth( 300 );
    }

    SCH_TEXT* addText( const wxString& aText, int aX )
    {
        SCH_TEXT* text = new SCH_TEXT( VECTOR2I( aX, 0 ), aText );
        m_screen->Append( text );
        return text;
    }

    SCH_LINE* addWire( int aY )
    {
        SCH_LINE* wire = new SCH_LINE( VECTOR2I( 0, aY ), LAYER_WIRE );
        wire->SetEndPoint( VECTOR2I( 10000, aY ) );
        m_screen->Append( wire );
        return wire;
    }

    std::vector<EDA_ITEM*> candidates() { return CollectSchFindSimilarCandidates( m_screen, nullptr ); }

    static bool contains( const std::vector<EDA_ITEM*>& aItems, const EDA_ITEM* aItem )
    {
        return std::find( aItems.begin(), aItems.end(), aItem ) != aItems.end();
    }

    SETTINGS_MANAGER           m_mgr;
    std::unique_ptr<SCHEMATIC> m_schematic;
    SCH_SCREEN*                m_screen = nullptr;
    SCH_SHEET*                 m_sheet = nullptr;
    SCH_TEXT*                  textAlpha = nullptr;
    SCH_TEXT*                  textAlpha2 = nullptr;
    SCH_TEXT*                  textBeta = nullptr;
    SCH_LABEL*                 label = nullptr;
    SCH_LINE*                  wireThin = nullptr;
    SCH_LINE*                  wireThick = nullptr;
};
} // namespace


BOOST_AUTO_TEST_SUITE( SchFindSimilar )


BOOST_FIXTURE_TEST_CASE( KindIsPresetToSame, FIND_SIMILAR_SHEET )
{
    FIND_SIMILAR criteria( textAlpha );

    BOOST_REQUIRE( criteria.FindRow( wxS( "Type" ) ) );
    BOOST_CHECK( criteria.FindRow( wxS( "Type" ) )->m_mode == FIND_SIMILAR::MODE::SAME );

    // The three texts and no label or wire
    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 3u );
    BOOST_CHECK( !contains( matches, label ) );
}


BOOST_FIXTURE_TEST_CASE( SameAndDifferentText, FIND_SIMILAR_SHEET )
{
    FIND_SIMILAR criteria( textAlpha );

    BOOST_REQUIRE( criteria.FindRow( wxS( "Text" ) ) );

    criteria.FindRow( wxS( "Text" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> same = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( same.size(), 2u );
    BOOST_CHECK( contains( same, textAlpha ) );
    BOOST_CHECK( contains( same, textAlpha2 ) );

    criteria.FindRow( wxS( "Text" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> different = criteria.Filter( candidates() );

    BOOST_REQUIRE_EQUAL( different.size(), 1u );
    BOOST_CHECK( different.front() == textBeta );
}


BOOST_FIXTURE_TEST_CASE( AnyKindMatchesTheSameWordsInALabel, FIND_SIMILAR_SHEET )
{
    FIND_SIMILAR criteria( textAlpha );
    criteria.FindRow( wxS( "Type" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    criteria.FindRow( wxS( "Text" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK( contains( matches, textAlpha ) );
    BOOST_CHECK( contains( matches, textAlpha2 ) );
    BOOST_CHECK( contains( matches, label ) );
    BOOST_CHECK( !contains( matches, textBeta ) );
}


BOOST_FIXTURE_TEST_CASE( WiresByWidth, FIND_SIMILAR_SHEET )
{
    FIND_SIMILAR criteria( wireThin );

    FIND_SIMILAR::ROW* width = criteria.FindRow( wxS( "Line Width" ) );
    BOOST_REQUIRE( width );
    BOOST_CHECK( width->m_group == FIND_SIMILAR::GROUP::GRAPHICAL );

    width->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_REQUIRE_EQUAL( matches.size(), 1u );
    BOOST_CHECK( matches.front() == wireThick );
}


BOOST_AUTO_TEST_SUITE_END()
