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

// Schematics and symbol libraries that KiCad 11.0.0-rc1 saved (qa/data/sch/kicad11) open, and saving them again
// changes nothing but the program's own version (#1117).

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <schematic_utils/schematic_file_util.h>

#include <base_units.h>
#include <eeschema_helpers.h>
#include <lib_symbol.h>
#include <plotters/plotters_pslike.h>
#include <qa_utils/file_utils.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <sch_pin.h>
#include <sch_plotter.h>
#include <sch_render_settings.h>
#include <sch_screen.h>
#include <sch_shape.h>
#include <sch_sheet.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <settings/settings_manager.h>

#include <google/protobuf/any.pb.h>
#include <wx/ffile.h>
#include <wx/filename.h>


namespace
{

wxString fixtureDir()
{
    return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "kicad11/" );
}


/// Every polygon and chain of lines the plotter is asked to draw
class POLYLINE_RECORDER : public SVG_PLOTTER
{
public:
    using SVG_PLOTTER::PlotPoly;

    void PlotPoly( const std::vector<VECTOR2I>& aCornerList, FILL_T, int, void* ) override
    {
        m_lines.push_back( aCornerList );
    }

    std::vector<std::vector<VECTOR2I>> m_lines;
};


// The file without the line that names the program version which wrote it, and without the '\r' which the lines of a
// checkout on Windows may end in
wxString contentOf( const wxString& aPath )
{
    wxFFile  file( aPath, wxS( "rb" ) );
    wxString content;

    BOOST_REQUIRE_MESSAGE( file.IsOpened() && file.ReadAll( &content, wxConvUTF8 ), "cannot read " << aPath );

    wxString      result;
    wxArrayString lines = wxSplit( content, '\n', '\0' );

    for( wxString& line : lines )
    {
        if( line.EndsWith( wxS( "\r" ) ) )
            line.RemoveLast();

        if( !line.Contains( wxS( "(generator_version " ) ) )
            result << line << '\n';
    }

    return result;
}


SCH_PIN* pinNamed( const LIB_SYMBOL& aSymbol, const wxString& aName )
{
    for( SCH_PIN* pin : aSymbol.GetGraphicalPins() )
    {
        if( pin->GetName() == aName )
            return pin;
    }

    BOOST_FAIL( "no pin named " << aName );
    return nullptr;
}


void checkStackDisplays( const LIB_SYMBOL& aSymbol )
{
    const std::vector<std::tuple<wxString, PIN_NUMBER_DISPLAY, bool>> expected = {
        { wxS( "ALL" ), PIN_NUMBER_DISPLAY::ALL, false },
        { wxS( "FIRST" ), PIN_NUMBER_DISPLAY::FIRST, false },
        { wxS( "ICON" ), PIN_NUMBER_DISPLAY::FIRST_AND_ICON, false },
        { wxS( "COUNT" ), PIN_NUMBER_DISPLAY::FIRST_AND_COUNT, true },
        { wxS( "ONLY" ), PIN_NUMBER_DISPLAY::ICON_ONLY, false },
        { wxS( "NAMEICON" ), PIN_NUMBER_DISPLAY::ALL, true },
        { wxS( "PLAIN" ), PIN_NUMBER_DISPLAY::ALL, false },
    };

    for( const auto& [name, display, isIconOnName] : expected )
    {
        BOOST_TEST_CONTEXT( "pin " << name )
        {
            const SCH_PIN* pin = pinNamed( aSymbol, name );

            BOOST_CHECK( pin->GetNumberDisplay() == display );
            BOOST_CHECK_EQUAL( pin->GetStackIconOnName(), isIconOnName );
        }
    }
}


SCH_SHAPE* ellipseArcOf( LIB_SYMBOL& aSymbol )
{
    for( SCH_ITEM& item : aSymbol.GetDrawItems() )
    {
        if( item.Type() == SCH_SHAPE_T && static_cast<SCH_SHAPE&>( item ).GetShape() == SHAPE_T::ELLIPSE_ARC )
            return static_cast<SCH_SHAPE*>( &item );
    }

    BOOST_FAIL( "no elliptical arc" );
    return nullptr;
}


void checkArrows( const SCH_SHAPE& aArc )
{
    BOOST_CHECK( aArc.GetStartEndingStyle() == LINE_ENDING_STYLE::ARROW );
    BOOST_CHECK( aArc.GetEndEndingStyle() == LINE_ENDING_STYLE::ARROW_OPEN );
}

} // namespace


BOOST_AUTO_TEST_SUITE( SchKicad11 )


BOOST_AUTO_TEST_CASE( SymbolLibraryOpensAndSavesUnchanged )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_kicad11_sym" ) );
    const wxString           source = fixtureDir() + wxS( "kicad11.kicad_sym" );
    const wxString           copy = wxString::FromUTF8( ( dir.Path() / "kicad11.kicad_sym" ).string() );

    BOOST_REQUIRE( wxCopyFile( source, copy ) );

    {
        SCH_IO_KICAD_SEXPR io;
        LIB_SYMBOL*        symbol = io.LoadSymbol( copy, wxS( "Stacked" ) );

        BOOST_REQUIRE( symbol );
        checkStackDisplays( *symbol );
        checkArrows( *ellipseArcOf( *symbol ) );

        // Saving a copy of the symbol is what the symbol editor does, so the copy must carry everything
        io.SaveSymbol( copy, std::make_unique<LIB_SYMBOL>( *symbol ) );
        io.SaveLibrary( copy );
    }

    BOOST_CHECK_EQUAL( contentOf( copy ), contentOf( source ) );
}


BOOST_AUTO_TEST_CASE( SchematicOpensAndSavesUnchanged )
{
    KI_TEST::SCOPED_TEMP_DIR   dir( wxS( "qa_kicad11_sch" ) );
    SETTINGS_MANAGER           settingsManager;
    std::unique_ptr<SCHEMATIC> schematic;

    KI_TEST::LoadSchematic( settingsManager, wxS( "kicad11/kicad11" ), schematic );

    SCH_SHEET*  sheet = schematic->GetTopLevelSheets().front();
    SCH_SCREEN* screen = sheet->GetScreen();

    BOOST_REQUIRE_EQUAL( screen->GetLibSymbols().count( wxS( "kicad11:Stacked" ) ), 1 );
    checkStackDisplays( *screen->GetLibSymbols().at( wxS( "kicad11:Stacked" ) ) );

    int arcCount = 0;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SHAPE_T ) )
    {
        if( static_cast<SCH_SHAPE*>( item )->GetShape() == SHAPE_T::ELLIPSE_ARC )
        {
            checkArrows( *static_cast<SCH_SHAPE*>( item ) );
            ++arcCount;
        }
    }

    BOOST_CHECK_EQUAL( arcCount, 1 );

    const wxString saved = wxString::FromUTF8( ( dir.Path() / "kicad11.kicad_sch" ).string() );

    SCH_IO_KICAD_SEXPR().SaveSchematicFile( saved, sheet, schematic.get() );

    // KiCad 11's command line, which wrote the file, leaves out this line of the top sheet, which its editor and ours
    // write
    wxString ours = contentOf( saved );

    BOOST_CHECK_EQUAL( ours.Replace( wxS( "\t(embedded_fonts no)\n)" ), wxS( ")" ) ), 1 );
    BOOST_CHECK_EQUAL( ours, contentOf( fixtureDir() + wxS( "kicad11.kicad_sch" ) ) );
}


BOOST_AUTO_TEST_CASE( StackedPinDisplayIsKeptByCopyAndUndo )
{
    LIB_SYMBOL symbol( wxS( "copies" ) );
    SCH_PIN    pin( &symbol );

    pin.SetNumber( wxS( "[1,2,3]" ) );
    pin.SetNumberDisplay( PIN_NUMBER_DISPLAY::ICON_ONLY );
    pin.SetStackIconOnName( true );

    const SCH_PIN copy( pin );

    BOOST_CHECK( copy.GetNumberDisplay() == PIN_NUMBER_DISPLAY::ICON_ONLY );
    BOOST_CHECK( copy.GetStackIconOnName() );
    BOOST_CHECK( copy == pin );

    SCH_PIN assigned( &symbol );
    assigned = pin;

    BOOST_CHECK( assigned.GetNumberDisplay() == PIN_NUMBER_DISPLAY::ICON_ONLY );
    BOOST_CHECK( assigned.GetStackIconOnName() );

    // Undo swaps the data of the item with that of its saved copy
    SCH_PIN edited( pin );
    edited.SetNumberDisplay( PIN_NUMBER_DISPLAY::FIRST );
    edited.SetStackIconOnName( false );

    SCH_PIN before( pin );
    edited.SwapItemData( &before );

    BOOST_CHECK( edited.GetNumberDisplay() == PIN_NUMBER_DISPLAY::ICON_ONLY );
    BOOST_CHECK( edited.GetStackIconOnName() );
    BOOST_CHECK( before.GetNumberDisplay() == PIN_NUMBER_DISPLAY::FIRST );

    // A schematic symbol's pin shows what its library pin says
    SCH_SYMBOL parent;
    SCH_PIN    instance( &parent, &pin );

    BOOST_CHECK( instance.GetNumberDisplay() == PIN_NUMBER_DISPLAY::ICON_ONLY );
    BOOST_CHECK( instance.GetStackIconOnName() );
}


BOOST_AUTO_TEST_CASE( StackedPinDisplayIsCompared )
{
    LIB_SYMBOL symbol( wxS( "compared" ) );
    SCH_PIN    pin( &symbol );

    pin.SetNumber( wxS( "[1,2,3]" ) );

    for( int setting = 0; setting < 2; ++setting )
    {
        BOOST_TEST_CONTEXT( "setting " << setting )
        {
            // A copy has the same identity, which alone would make the two alike
            SCH_PIN other( pin );
            const_cast<KIID&>( other.m_Uuid ) = KIID();

            if( setting == 0 )
                other.SetNumberDisplay( PIN_NUMBER_DISPLAY::FIRST );
            else
                other.SetStackIconOnName( true );

            BOOST_CHECK( !( other == pin ) );
            BOOST_CHECK_NE( pin.ComparisonData().Compare( other.ComparisonData(), 0 ), 0 );
            BOOST_CHECK_LT( pin.Similarity( other ), 1.0 );
            BOOST_CHECK( !( pin.ComparisonData() == other.ComparisonData() ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( StackedPinDisplayPassesThroughTheApi )
{
    LIB_SYMBOL symbol( wxS( "api" ) );
    SCH_PIN    pin( &symbol );

    pin.SetNumber( wxS( "[1,2,3]" ) );
    pin.SetNumberDisplay( PIN_NUMBER_DISPLAY::FIRST_AND_COUNT );
    pin.SetStackIconOnName( true );

    google::protobuf::Any message;
    pin.Serialize( message );

    SCH_PIN read( &symbol );
    BOOST_REQUIRE( read.Deserialize( message ) );

    BOOST_CHECK( read.GetNumberDisplay() == PIN_NUMBER_DISPLAY::FIRST_AND_COUNT );
    BOOST_CHECK( read.GetStackIconOnName() );
}


// The arrows belong to the ends of the arc, which a mirrored arc runs through the other way round
BOOST_AUTO_TEST_CASE( MirroredEllipticalArcKeepsItsArrowsOnTheirPoints )
{
    for( int axis = 0; axis < 2; ++axis )
    {
        BOOST_TEST_CONTEXT( "axis " << axis )
        {
            SCH_SHAPE arc( SHAPE_T::ELLIPSE_ARC );
            arc.SetEllipseCenter( VECTOR2I( 0, 0 ) );
            arc.SetEllipseMajorRadius( 1000 );
            arc.SetEllipseMinorRadius( 500 );
            arc.SetEllipseStartAngle( EDA_ANGLE( 10.0, DEGREES_T ) );
            arc.SetEllipseEndAngle( EDA_ANGLE( 100.0, DEGREES_T ) );
            arc.SetStartEndingStyle( LINE_ENDING_STYLE::ARROW );
            arc.SetEndEndingStyle( LINE_ENDING_STYLE::SQUARE );

            const VECTOR2I arrowPoint = arc.GetStart();
            const VECTOR2I expected =
                    axis == 0 ? VECTOR2I( -arrowPoint.x, arrowPoint.y ) : VECTOR2I( arrowPoint.x, -arrowPoint.y );

            if( axis == 0 )
                arc.MirrorHorizontally( 0 );
            else
                arc.MirrorVertically( 0 );

            const bool     isArrowAtStart = arc.GetStartEndingStyle() == LINE_ENDING_STYLE::ARROW;
            const VECTOR2I arrowNow = isArrowAtStart ? arc.GetStart() : arc.GetEnd();

            BOOST_CHECK_LE( ( arrowNow - expected ).EuclideanNorm(), 2 );
        }
    }
}


// A symbol is plotted through its transform, so the arrows of an elliptical arc have to turn with the points they
// stand on
BOOST_AUTO_TEST_CASE( EllipticalArcArrowsTurnWithThePlottedSymbol )
{
    SCH_SHAPE arc( SHAPE_T::ELLIPSE_ARC, LAYER_DEVICE );
    arc.SetEllipseCenter( VECTOR2I( 0, 0 ) );
    arc.SetEllipseMajorRadius( 100000 );
    arc.SetEllipseMinorRadius( 40000 );
    arc.SetEllipseStartAngle( EDA_ANGLE( 10.0, DEGREES_T ) );
    arc.SetEllipseEndAngle( EDA_ANGLE( 100.0, DEGREES_T ) );
    arc.SetStartEndingStyle( LINE_ENDING_STYLE::ARROW );
    arc.SetEndEndingStyle( LINE_ENDING_STYLE::ARROW );

    auto plot = [&]( const TRANSFORM& aTransform )
    {
        SCH_RENDER_SETTINGS settings;
        settings.m_Transform = aTransform;

        POLYLINE_RECORDER plotter;
        SCH_PLOT_OPTS     options;

        plotter.SetRenderSettings( &settings );
        arc.Plot( &plotter, false, options, 0, 0, VECTOR2I( 0, 0 ), false );
        return plotter.m_lines;
    };

    const std::vector<std::vector<VECTOR2I>> upright = plot( TRANSFORM( 1, 0, 0, 1 ) );

    // A quarter turn, both mirrors, and a quarter turn of a mirrored symbol
    for( const TRANSFORM& transform :
         { TRANSFORM( 0, 1, -1, 0 ), TRANSFORM( -1, 0, 0, 1 ), TRANSFORM( 1, 0, 0, -1 ), TRANSFORM( 0, -1, -1, 0 ) } )
    {
        BOOST_TEST_CONTEXT( "transform " << transform.x1 << " " << transform.y1 << " " << transform.x2 << " "
                                         << transform.y2 )
        {
            const std::vector<std::vector<VECTOR2I>> turned = plot( transform );

            BOOST_REQUIRE_EQUAL( turned.size(), upright.size() );

            // The body first, then one outline for each arrow
            for( size_t line = upright.size() - 2; line < upright.size(); ++line )
            {
                BOOST_REQUIRE_EQUAL( turned[line].size(), upright[line].size() );

                // A mirror swaps the two sides of an outline, so the points are matched and not their order
                for( const VECTOR2I& point : upright[line] )
                {
                    const VECTOR2I expected = transform.TransformCoordinate( point );

                    BOOST_CHECK( std::any_of( turned[line].begin(), turned[line].end(),
                                              [&]( const VECTOR2I& aPoint )
                                              {
                                                  return ( aPoint - expected ).EuclideanNorm() <= 2;
                                              } ) );
                }
            }
        }
    }
}


// Only a file older than the numbers shared with KiCad 11 may be short of junctions.  One that a Kictium of before this
// change saved, or that KiCad 11 saved, is taken as it is: a wire which ends on another stays unconnected to it
BOOST_AUTO_TEST_CASE( JunctionsAreAddedOnlyToOldFiles )
{
    auto junctionCount = []( int aVersion )
    {
        KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_kicad11_junctions" ) );
        const wxString           path = wxString::FromUTF8( ( dir.Path() / "tee.kicad_sch" ).string() );
        wxFFile                  file( path, wxS( "wb" ) );

        BOOST_REQUIRE( file.Write(
                wxString::Format( wxS( "(kicad_sch (version %d) (generator \"eeschema\") (generator_version \"9.99\")"
                                       " (uuid \"6d7f8c52-1c5b-4d0e-9a57-0b3b1a1d2f10\") (paper \"A4\")"
                                       " (wire (pts (xy 50.8 50.8) (xy 76.2 50.8)) (stroke (width 0) (type default))"
                                       " (uuid \"6d7f8c52-1c5b-4d0e-9a57-0b3b1a1d2f11\"))"
                                       " (wire (pts (xy 63.5 50.8) (xy 63.5 63.5)) (stroke (width 0) (type default))"
                                       " (uuid \"6d7f8c52-1c5b-4d0e-9a57-0b3b1a1d2f12\"))"
                                       " (sheet_instances (path \"/\" (page \"1\"))))" ),
                                  aVersion ) ) );
        file.Close();

        std::unique_ptr<SCHEMATIC> schematic( EESCHEMA_HELPERS::LoadSchematic( path, false, true ) );

        BOOST_REQUIRE( schematic );

        auto junctions = schematic->RootScreen()->Items().OfType( SCH_JUNCTION_T );

        return std::distance( junctions.begin(), junctions.end() );
    };

    BOOST_CHECK_EQUAL( junctionCount( 20260830 ), 1 );
    BOOST_CHECK_EQUAL( junctionCount( 20261113 ), 0 );
    BOOST_CHECK_EQUAL( junctionCount( 20261130 ), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
