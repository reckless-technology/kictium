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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <qa_utils/wx_utils/latin1_locale.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <find_similar.h>
#include <footprint.h>
#include <lib_id.h>
#include <lseq.h>
#include <netinfo.h>
#include <pad.h>
#include <properties/property.h>
#include <properties/property_mgr.h>
#include <pcb_track.h>
#include <tools/pcb_find_similar.h>

#include <algorithm>
#include <memory>
#include <set>


namespace
{
/// A small board: two resistors and a capacitor, three tracks, and a via.
struct FIND_SIMILAR_BOARD
{
    FIND_SIMILAR_BOARD()
    {
        footprintR1 = addFootprint( wxS( "R1" ), LIB_ID( wxS( "Resistor_SMD" ), wxS( "R_0603" ) ), F_Cu );
        footprintR2 = addFootprint( wxS( "R2" ), LIB_ID( wxS( "Resistor_SMD" ), wxS( "R_0603" ) ), F_Cu );
        footprintC1 = addFootprint( wxS( "C1" ), LIB_ID( wxS( "Capacitor_SMD" ), wxS( "C_0603" ) ), B_Cu );

        trackFrontThin = addTrack( F_Cu, pcbIUScale.mmToIU( 0.25 ) );
        trackFrontThin2 = addTrack( F_Cu, pcbIUScale.mmToIU( 0.25 ) );
        trackBackThin = addTrack( B_Cu, pcbIUScale.mmToIU( 0.25 ) );
        trackFrontWide = addTrack( F_Cu, pcbIUScale.mmToIU( 0.5 ) );

        via = new PCB_VIA( &board );
        via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 5 ) ) );
        board.Add( via );
    }

    FOOTPRINT* addFootprint( const wxString& aReference, const LIB_ID& aId, PCB_LAYER_ID aLayer )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetReference( aReference );
        footprint->SetFPID( aId );
        footprint->SetLayer( aLayer );
        board.Add( footprint );
        return footprint;
    }

    PCB_TRACK* addTrack( PCB_LAYER_ID aLayer, int aWidth )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 10 ), 0 ) );
        track->SetLayer( aLayer );
        track->SetWidth( aWidth );
        board.Add( track );
        return track;
    }

    std::vector<EDA_ITEM*> candidates() { return CollectFindSimilarCandidates( &board ); }

    static bool contains( const std::vector<EDA_ITEM*>& aItems, const EDA_ITEM* aItem )
    {
        return std::find( aItems.begin(), aItems.end(), aItem ) != aItems.end();
    }

    BOARD      board;
    FOOTPRINT* footprintR1 = nullptr;
    FOOTPRINT* footprintR2 = nullptr;
    FOOTPRINT* footprintC1 = nullptr;
    PCB_TRACK* trackFrontThin = nullptr;
    PCB_TRACK* trackFrontThin2 = nullptr;
    PCB_TRACK* trackBackThin = nullptr;
    PCB_TRACK* trackFrontWide = nullptr;
    PCB_VIA*   via = nullptr;
};
} // namespace


namespace
{
/// The small board with pads, nets and an arc added, so the expression has several kinds to select among
struct FIND_SIMILAR_EXPRESSION_BOARD : public FIND_SIMILAR_BOARD
{
    FIND_SIMILAR_EXPRESSION_BOARD()
    {
        board.Add( new NETINFO_ITEM( &board, wxS( "GND" ), 1 ) );
        board.Add( new NETINFO_ITEM( &board, wxS( "VCC" ), 2 ) );
        board.BuildListOfNets();

        trackFrontThin->SetNetCode( 1 );
        trackFrontThin2->SetNetCode( 1 );
        trackBackThin->SetNetCode( 2 );
        trackFrontWide->SetNetCode( 2 );
        via->SetNetCode( 1 );
        via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 0.8 ) );

        padRound = addPad( footprintR1, wxS( "1" ), PAD_SHAPE::CIRCLE, 0.8, 0.8, 1 );
        padRound2 = addPad( footprintR2, wxS( "1" ), PAD_SHAPE::CIRCLE, 0.8, 0.8, 1 );
        padRect = addPad( footprintR1, wxS( "2" ), PAD_SHAPE::RECTANGLE, 0.9, 0.95, 2 );
        padBack = addPad( footprintC1, wxS( "1" ), PAD_SHAPE::OVAL, 1.2, 0.6, 2 );
        padBack->SetLayerSet( PAD::SMDMask().FlipStandardLayers() );
    }

    PAD* addPad( FOOTPRINT* aFootprint, const wxString& aNumber, PAD_SHAPE aShape, double aWidthMm, double aHeightMm,
                 int aNetCode )
    {
        PAD* pad = new PAD( aFootprint );
        pad->SetNumber( aNumber );
        pad->SetShape( PADSTACK::ALL_LAYERS, aShape );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( aWidthMm ), pcbIUScale.mmToIU( aHeightMm ) ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNetCode( aNetCode );
        aFootprint->Add( pad );
        return pad;
    }

    PAD* padRound = nullptr;
    PAD* padRound2 = nullptr;
    PAD* padRect = nullptr;
    PAD* padBack = nullptr;
};


std::set<const EDA_ITEM*> asSet( const std::vector<EDA_ITEM*>& aItems )
{
    return std::set<const EDA_ITEM*>( aItems.begin(), aItems.end() );
}
} // namespace


BOOST_AUTO_TEST_SUITE( FindSimilar )


BOOST_FIXTURE_TEST_CASE( RowsComeFromThePropertySystem, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    for( const wxString& name : { wxS( "Type" ), wxS( "Layer" ), wxS( "Width" ), wxS( "Start X" ), wxS( "Locked" ) } )
        BOOST_CHECK_MESSAGE( criteria.FindRow( name ), "a track has a row for " << name );

    // The row is the property the track has, not a copy of it
    FIND_SIMILAR::ROW* width = criteria.FindRow( wxS( "Width" ) );
    BOOST_REQUIRE( width );
    BOOST_CHECK( width->m_property == PROPERTY_MANAGER::Instance().GetProperty( trackFrontThin, wxS( "Width" ) ) );

    // A footprint has the footprint's own, which a track does not
    FIND_SIMILAR footprintCriteria( footprintR1 );
    BOOST_CHECK( footprintCriteria.FindRow( wxS( "Reference" ) ) );
    BOOST_CHECK( !criteria.FindRow( wxS( "Reference" ) ) );
}


BOOST_FIXTURE_TEST_CASE( GroupsFollowTheNote, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    const std::pair<wxString, FIND_SIMILAR::GROUP> expected[] = {
        { wxS( "Type" ), FIND_SIMILAR::GROUP::KIND },        { wxS( "Layer" ), FIND_SIMILAR::GROUP::OBJECT_SPECIFIC },
        { wxS( "Width" ), FIND_SIMILAR::GROUP::GRAPHICAL },  { wxS( "Start X" ), FIND_SIMILAR::GROUP::GRAPHICAL },
        { wxS( "Locked" ), FIND_SIMILAR::GROUP::GRAPHICAL },
    };

    for( const auto& [name, group] : expected )
    {
        FIND_SIMILAR::ROW* row = criteria.FindRow( name );

        BOOST_REQUIRE_MESSAGE( row, "a track has a row for " << name );
        BOOST_CHECK_MESSAGE( row->m_group == group, name << " is in the group the note gives it" );
    }
}


BOOST_FIXTURE_TEST_CASE( KindIsPresetToSameAndTheRestToAny, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    for( const FIND_SIMILAR::ROW& row : criteria.Rows() )
    {
        if( row.m_group == FIND_SIMILAR::GROUP::KIND )
            BOOST_CHECK( row.m_mode == FIND_SIMILAR::MODE::SAME );
        else
            BOOST_CHECK( row.m_mode == FIND_SIMILAR::MODE::ANY );
    }

    // Kind alone: every track, and nothing else
    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 4u );

    for( const EDA_ITEM* item : matches )
        BOOST_CHECK( item->Type() == PCB_TRACE_T );
}


BOOST_FIXTURE_TEST_CASE( SameOnALayer, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 3u );
    BOOST_CHECK( contains( matches, trackFrontThin ) );
    BOOST_CHECK( contains( matches, trackFrontThin2 ) );
    BOOST_CHECK( contains( matches, trackFrontWide ) );
    BOOST_CHECK( !contains( matches, trackBackThin ) );
}


BOOST_FIXTURE_TEST_CASE( DifferentOnAWidth, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 1u );
    BOOST_CHECK( contains( matches, trackFrontWide ) );
}


BOOST_FIXTURE_TEST_CASE( SameAndDifferentTogether, FIND_SIMILAR_BOARD )
{
    // Thin tracks, on a layer other than the template's
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_REQUIRE_EQUAL( matches.size(), 1u );
    BOOST_CHECK( matches.front() == trackBackThin );
}


BOOST_FIXTURE_TEST_CASE( AnyIgnoresTheRow, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;
    BOOST_CHECK_EQUAL( criteria.Filter( candidates() ).size(), 3u );

    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    BOOST_CHECK_EQUAL( criteria.Filter( candidates() ).size(), 4u );
}


BOOST_FIXTURE_TEST_CASE( FootprintsByLibraryLink, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( footprintR1 );

    BOOST_REQUIRE( criteria.FindRow( wxS( "Library Link" ) ) );

    criteria.FindRow( wxS( "Library Link" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> same = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( same.size(), 2u );
    BOOST_CHECK( contains( same, footprintR1 ) );
    BOOST_CHECK( contains( same, footprintR2 ) );

    criteria.FindRow( wxS( "Library Link" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> different = criteria.Filter( candidates() );

    BOOST_REQUIRE_EQUAL( different.size(), 1u );
    BOOST_CHECK( different.front() == footprintC1 );
}


BOOST_FIXTURE_TEST_CASE( AnyKindMatchesAcrossKinds, FIND_SIMILAR_BOARD )
{
    // Layer Same with the kind left open finds every kind of object on the front copper layer
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Type" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK( contains( matches, trackFrontThin ) );
    BOOST_CHECK( contains( matches, footprintR1 ) );
    BOOST_CHECK( contains( matches, footprintR2 ) );
    BOOST_CHECK( !contains( matches, footprintC1 ) );
    BOOST_CHECK( !contains( matches, trackBackThin ) );
}


BOOST_FIXTURE_TEST_CASE( AnObjectWithoutTheRowsPropertyIsNeitherSameNorDifferent, FIND_SIMILAR_BOARD )
{
    // A footprint has no track width, so it can be neither the same nor different in it
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Type" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    BOOST_CHECK( !criteria.Matches( footprintR1 ) );

    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    BOOST_CHECK( !criteria.Matches( footprintR1 ) );
}


BOOST_FIXTURE_TEST_CASE( TheCandidatesIncludeWhatSitsInsideFootprints, FIND_SIMILAR_BOARD )
{
    PAD* pad = new PAD( footprintR1 );
    footprintR1->Add( pad );

    std::vector<EDA_ITEM*> all = candidates();

    BOOST_CHECK( contains( all, pad ) );
    BOOST_CHECK( contains( all, footprintR1->GetField( FIELD_T::REFERENCE ) ) );
    BOOST_CHECK( contains( all, via ) );
}


BOOST_FIXTURE_TEST_CASE( TrackTemplateIsInTheCapturesOrder, FIND_SIMILAR_EXPRESSION_BOARD )
{
    // Altium's track template: Layer, Net, the solder mask expansion, X1 Y1 X2 Y2, Width, Locked.  KiCad has no
    // Keepout, paste, propagation delay or Selected on a track, so those rows are not there.
    FIND_SIMILAR criteria( trackFrontThin );

    const wxString expected[] = { wxS( "Layer" ),      wxS( "Net" ),     wxS( "Soldermask Margin Override" ),
                                  wxS( "Soldermask" ), wxS( "Start X" ), wxS( "Start Y" ),
                                  wxS( "End X" ),      wxS( "End Y" ),   wxS( "Width" ),
                                  wxS( "Locked" ) };

    // The kind is a row of its own, in the Kind group, and the rest follow in the capture's order
    std::vector<wxString> names;

    for( const FIND_SIMILAR::ROW& row : criteria.Rows() )
    {
        if( row.m_group != FIND_SIMILAR::GROUP::KIND )
            names.push_back( row.m_name );
    }

    BOOST_REQUIRE_GE( names.size(), std::size( expected ) );

    for( size_t index = 0; index < std::size( expected ); ++index )
        BOOST_CHECK_EQUAL( names[index], expected[index] );
}


BOOST_FIXTURE_TEST_CASE( PadTemplateHasWhatTheCaptureListsAndKiCadHas, FIND_SIMILAR_EXPRESSION_BOARD )
{
    FIND_SIMILAR criteria( padRound );

    // The component the pad is on and whether it is locked, which a pad has from its footprint
    FIND_SIMILAR::ROW* component = criteria.FindRow( wxS( "Reference" ) );

    BOOST_REQUIRE( component );
    BOOST_CHECK_EQUAL( component->DisplayName(), wxString( wxS( "Component" ) ) );
    BOOST_CHECK_EQUAL( component->m_templateValue.GetString(), wxString( wxS( "R1" ) ) );
    BOOST_CHECK( criteria.FindRow( wxS( "Locked" ) ) );

    // A round pad has no height or corner radius of its own, but the capture lists both
    for( const wxString& name :
         { wxS( "Pad Number" ), wxS( "Size X" ), wxS( "Size Y" ), wxS( "Corner Radius Ratio" ), wxS( "Hole Size X" ),
           wxS( "Hole Size Y" ), wxS( "Pad Shape" ), wxS( "Orientation" ), wxS( "Position X" ), wxS( "Position Y" ),
           wxS( "Pad To Die Delay" ), wxS( "Soldermask Margin Override" ), wxS( "Solderpaste Margin Override" ) } )
    {
        BOOST_CHECK_MESSAGE( criteria.FindRow( name ), "a pad has a row for " << name );
    }

    // Each row once: the property manager lists some of a pad's twice
    std::set<wxString> seen;

    for( const FIND_SIMILAR::ROW& row : criteria.Rows() )
        BOOST_CHECK_MESSAGE( seen.insert( row.m_name ).second, row.m_name << " is listed once" );
}


BOOST_FIXTURE_TEST_CASE( ComponentSelectsThePadsOfOneFootprint, FIND_SIMILAR_EXPRESSION_BOARD )
{
    FIND_SIMILAR criteria( padRound );
    criteria.FindRow( wxS( "Reference" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 2u );
    BOOST_CHECK( contains( matches, padRound ) );
    BOOST_CHECK( contains( matches, padRect ) );
    BOOST_CHECK( !contains( matches, padRound2 ) );

    BOOST_CHECK_EQUAL( BuildFindSimilarExpression( criteria ).m_text,
                       wxString( wxS( "A.Reference == 'R1' && A.Type == 'Pad'" ) ) );
}


BOOST_FIXTURE_TEST_CASE( ExpressionIsWrittenInTheRulesLanguage, FIND_SIMILAR_EXPRESSION_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;
    criteria.FindRow( wxS( "Locked" ) )->m_mode = FIND_SIMILAR::MODE::SAME;
    criteria.FindRow( wxS( "Net" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    // In the rows' order, lengths in millimeters whatever the editor shows, a net by its name, a yes or no as the
    // property or its negation, and the kind where the rows put it
    FIND_SIMILAR_EXPRESSION expression = BuildFindSimilarExpression( criteria );

    BOOST_CHECK( expression.m_skippedRows.empty() );
    BOOST_CHECK( expression.m_text.Contains( wxS( "A.Layer != 'F.Cu' && A.Layer != null" ) ) );
    BOOST_CHECK( expression.m_text.Contains( wxS( "A.NetName == 'GND'" ) ) );
    BOOST_CHECK( expression.m_text.Contains( wxS( "A.Width == 0.25mm" ) ) );
    BOOST_CHECK( expression.m_text.Contains( wxS( "!A.Locked && A.Locked != null" ) ) );
    BOOST_CHECK( expression.m_text.EndsWith( wxS( "A.Type == 'Track'" ) ) );
}


BOOST_FIXTURE_TEST_CASE( ExpressionWithNoRowsSelectsEverything, FIND_SIMILAR_EXPRESSION_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Type" ) )->m_mode = FIND_SIMILAR::MODE::ANY;

    FIND_SIMILAR_EXPRESSION expression = BuildFindSimilarExpression( criteria );

    BOOST_CHECK_EQUAL( expression.m_text, wxString( wxS( "true" ) ) );
}


// A query by expression finds a net whose name holds other than ASCII letters, whatever the locale converts a narrow
// string by (#1192)
BOOST_FIXTURE_TEST_CASE( AnExpressionNamingANonAsciiNetFindsIt, FIND_SIMILAR_EXPRESSION_BOARD )
{
    board.FindNet( 1 )->SetNetname( wxString::FromUTF8( "Gr\xC3\xB6\xC3\x9F"
                                                        "e" ) );

    const KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    std::vector<EDA_ITEM*> found;
    wxString               error;

    BOOST_REQUIRE( SelectByExpression( wxString::FromUTF8( "A.NetName == 'Gr\xC3\xB6\xC3\x9F"
                                                           "e'" ),
                                       candidates(), found, error ) );
    BOOST_CHECK( contains( found, trackFrontThin ) );
}


BOOST_FIXTURE_TEST_CASE( ExpressionKeepsAnOddWidthExactly, FIND_SIMILAR_EXPRESSION_BOARD )
{
    // A width that is not a round number of micrometers must come back as the same width
    trackBackThin->SetWidth( 123457 );

    FIND_SIMILAR criteria( trackBackThin );
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    FIND_SIMILAR_EXPRESSION expression = BuildFindSimilarExpression( criteria );

    BOOST_CHECK( expression.m_text.Contains( wxS( "A.Width == 0.123457mm" ) ) );

    std::vector<EDA_ITEM*> found;
    wxString               error;

    BOOST_REQUIRE( SelectByExpression( expression.m_text, candidates(), found, error ) );
    BOOST_REQUIRE_EQUAL( found.size(), 1u );
    BOOST_CHECK( found.front() == trackBackThin );
}


// An angle the board holds in tenths of a degree is written into the expression in degrees (#1192)
BOOST_FIXTURE_TEST_CASE( ExpressionWritesACountersinkAngleInDegrees, FIND_SIMILAR_EXPRESSION_BOARD )
{
    for( PAD* pad : { padRound, padRound2 } )
    {
        pad->SetAttribute( PAD_ATTRIB::PTH );
        pad->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
        pad->SetDrillSize( VECTOR2I( pcbIUScale.mmToIU( 0.4 ), pcbIUScale.mmToIU( 0.4 ) ) );
        pad->SetFrontPostMachining( PAD_DRILL_POST_MACHINING_MODE::COUNTERSINK );
    }

    padRound->SetFrontPostMachiningAngle( 825 );
    padRound2->SetFrontPostMachiningAngle( 900 );

    FIND_SIMILAR       criteria( padRound );
    FIND_SIMILAR::ROW* row = criteria.FindRow( wxS( "Top Countersink Angle" ) );

    BOOST_REQUIRE( row );
    row->m_mode = FIND_SIMILAR::MODE::SAME;

    FIND_SIMILAR_EXPRESSION expression = BuildFindSimilarExpression( criteria );

    BOOST_CHECK_MESSAGE( expression.m_text.Contains( wxS( "A.Top_Countersink_Angle == 82.5deg" ) ), expression.m_text );

    std::vector<EDA_ITEM*> found;
    wxString               error;

    BOOST_REQUIRE( SelectByExpression( expression.m_text, candidates(), found, error ) );
    BOOST_REQUIRE_EQUAL( found.size(), 1u );
    BOOST_CHECK( found.front() == padRound );
}


BOOST_FIXTURE_TEST_CASE( AnExpressionThatDoesNotCompileIsRefused, FIND_SIMILAR_EXPRESSION_BOARD )
{
    std::vector<EDA_ITEM*> found;
    wxString               error;

    BOOST_CHECK( !SelectByExpression( wxS( "A.Width ==" ), candidates(), found, error ) );
    BOOST_CHECK( !error.IsEmpty() );
    BOOST_CHECK( found.empty() );

    BOOST_CHECK( !SelectByExpression( wxS( "A.NoSuchProperty == 1mm" ), candidates(), found, error ) );
}


BOOST_AUTO_TEST_CASE( MaskIsDarkerThanDimAndDimThanNormal )
{
    const double normal = FIND_SIMILAR::KeepFractionFor( FIND_SIMILAR::DISPLAY_MODE::NORMAL );
    const double dim = FIND_SIMILAR::KeepFractionFor( FIND_SIMILAR::DISPLAY_MODE::DIM );
    const double mask = FIND_SIMILAR::KeepFractionFor( FIND_SIMILAR::DISPLAY_MODE::MASK );

    BOOST_CHECK_EQUAL( normal, 1.0 );
    BOOST_CHECK_LT( dim, 0.5 );
    BOOST_CHECK_LT( mask, 0.1 );
    BOOST_CHECK_LT( mask, dim );
    BOOST_CHECK_GT( mask, 0.0 );
}


/// Every row of every kind of template, Same and Different, with the kind kept and with the kind left open: the
/// expression selects exactly what the rows select.
BOOST_FIXTURE_TEST_CASE( ExpressionSelectsWhatTheRowsSelect, FIND_SIMILAR_EXPRESSION_BOARD )
{
    const std::vector<EDA_ITEM*> everything = candidates();
    int                          checked = 0;

    for( EDA_ITEM* item : std::vector<EDA_ITEM*>{ trackFrontThin, trackBackThin, via, padRound, padRect, padBack,
                                                  footprintR1, footprintC1 } )
    {
        for( FIND_SIMILAR::MODE kindMode : { FIND_SIMILAR::MODE::SAME, FIND_SIMILAR::MODE::ANY } )
        {
            FIND_SIMILAR base( item );

            for( size_t index = 0; index < base.Rows().size(); ++index )
            {
                if( base.Rows()[index].m_group == FIND_SIMILAR::GROUP::KIND )
                    continue;

                for( FIND_SIMILAR::MODE mode : { FIND_SIMILAR::MODE::SAME, FIND_SIMILAR::MODE::DIFFERENT } )
                {
                    FIND_SIMILAR criteria( item );
                    criteria.FindRow( wxS( "Type" ) )->m_mode = kindMode;
                    criteria.Rows()[index].m_mode = mode;

                    const wxString where =
                            wxString::Format( "%s, %s %s, kind %s", item->GetClass(), criteria.Rows()[index].m_name,
                                              mode == FIND_SIMILAR::MODE::SAME ? "Same" : "Different",
                                              kindMode == FIND_SIMILAR::MODE::SAME ? "Same" : "Any" );

                    FIND_SIMILAR_EXPRESSION expression = BuildFindSimilarExpression( criteria );

                    // The language cannot ask for a property whose name has a hyphen; the expression leaves it out
                    if( !expression.m_skippedRows.empty() )
                    {
                        BOOST_CHECK_MESSAGE( criteria.Rows()[index].m_name.Contains( wxS( "-" ) ),
                                             where << ": a row was left out" );
                        continue;
                    }

                    std::vector<EDA_ITEM*> found;
                    wxString               error;

                    BOOST_REQUIRE_MESSAGE( SelectByExpression( expression.m_text, everything, found, error ),
                                           where << ": '" << expression.m_text << "' does not compile: " << error );

                    BOOST_CHECK_MESSAGE( asSet( found ) == asSet( criteria.Filter( everything ) ),
                                         where << ": '" << expression.m_text << "' selected " << found.size()
                                               << " and the rows " << criteria.Filter( everything ).size() );
                    ++checked;
                }
            }
        }
    }

    BOOST_CHECK_GT( checked, 100 );
}


BOOST_AUTO_TEST_SUITE_END()
