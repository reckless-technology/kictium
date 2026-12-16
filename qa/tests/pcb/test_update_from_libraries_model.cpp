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
#include <map>
#include <memory>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <footprint.h>
#include <lib_id.h>
#include <pad.h>
#include <pcb_shape.h>
#include <units_provider.h>
#include <update_from_libraries_model.h>

// Update From PCB Libraries' parts list (#303, Altium's T L): each component on the board against the footprint of
// the same library and name, with whether it matches and the differences.

namespace
{

FOOTPRINT* addFootprint( BOARD& aBoard, const wxString& aReference, const wxString& aLibId, int aX )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    LIB_ID     id;
    id.Parse( aLibId );
    footprint->SetFPID( id );
    footprint->SetReference( aReference );

    for( int ii = 0; ii < 2; ++ii )
    {
        PAD* pad = new PAD( footprint );
        pad->SetNumber( wxString::Format( wxS( "%d" ), ii + 1 ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
        pad->SetFPRelativePosition( VECTOR2I( pcbIUScale.mmToIU( 2 * ii ), 0 ) );
        footprint->Add( pad );
    }

    footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( aX ), 0 ) );
    aBoard.Add( footprint );
    return footprint;
}


struct MODEL_FIXTURE
{
    MODEL_FIXTURE() :
            m_board( std::make_unique<BOARD>() ),
            m_units( pcbIUScale, EDA_UNITS::MM )
    {
        // R10 and R2 match and differ; U1's library footprint cannot be read; the graphic has no library at all
        FOOTPRINT* matching = addFootprint( *m_board, wxS( "R10" ), wxS( "parts:R_0805" ), 0 );
        FOOTPRINT* moved = addFootprint( *m_board, wxS( "R2" ), wxS( "parts:C_0805" ), 10 );
        addFootprint( *m_board, wxS( "U1" ), wxS( "gone:SOIC-8" ), 20 );
        addFootprint( *m_board, wxS( "LOGO1" ), wxS( "" ), 30 );

        m_library[wxS( "parts:R_0805" )] = clone( *matching );
        m_library[wxS( "parts:C_0805" )] = clone( *moved );

        // The board's C_0805 has its second pad moved since it was placed
        PAD* pad = moved->Pads().back();
        pad->SetFPRelativePosition( pad->GetFPRelativePosition() + VECTOR2I( pcbIUScale.mmToIU( 0.5 ), 0 ) );
    }

    static std::shared_ptr<FOOTPRINT> clone( const FOOTPRINT& aFootprint )
    {
        std::shared_ptr<FOOTPRINT> copy( static_cast<FOOTPRINT*>( aFootprint.Clone() ) );
        copy->SetParent( nullptr );
        copy->SetPosition( VECTOR2I( 0, 0 ) );
        return copy;
    }

    std::vector<UPDATE_FROM_LIBRARIES_ROW> rows()
    {
        auto read = [this]( const LIB_ID& aId ) -> std::unique_ptr<FOOTPRINT>
        {
            auto found = m_library.find( aId.Format().wx_str() );

            if( found == m_library.end() )
                return nullptr;

            return std::unique_ptr<FOOTPRINT>( static_cast<FOOTPRINT*>( found->second->Clone() ) );
        };

        auto path = []( const wxString& aNickname )
        {
            return wxString::Format( wxS( "/home/maker/libraries/%s.pretty" ), aNickname );
        };

        return CompareBoardWithLibraries( *m_board, FOOTPRINT_DIFF_LAYERS(), read, path, m_units );
    }

    std::unique_ptr<BOARD>                         m_board;
    std::map<wxString, std::shared_ptr<FOOTPRINT>> m_library;
    UNITS_PROVIDER                                 m_units;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( UpdateFromLibrariesModel, MODEL_FIXTURE )


BOOST_AUTO_TEST_CASE( EveryComponentNamingALibraryFootprintIsListedInDesignatorOrder )
{
    std::vector<UPDATE_FROM_LIBRARIES_ROW> list = rows();

    BOOST_REQUIRE_EQUAL( list.size(), 3u );
    BOOST_CHECK_EQUAL( list[0].m_designator, wxString( wxS( "R2" ) ) );
    BOOST_CHECK_EQUAL( list[1].m_designator, wxString( wxS( "R10" ) ) );
    BOOST_CHECK_EQUAL( list[2].m_designator, wxString( wxS( "U1" ) ) );
    BOOST_CHECK_EQUAL( list[0].m_footprintName, wxString( wxS( "C_0805" ) ) );
    BOOST_CHECK_EQUAL( list[0].m_path, wxString( wxS( "/home/maker/libraries/parts.pretty" ) ) );
}


BOOST_AUTO_TEST_CASE( AMismatchStartsTickedForUpdateAndAMatchDoesNot )
{
    std::vector<UPDATE_FROM_LIBRARIES_ROW> list = rows();

    BOOST_CHECK( !list[0].IsMatch() );
    BOOST_CHECK( list[0].m_isUpdate );
    BOOST_CHECK_EQUAL( list[0].m_diff.m_primitives.size(), 2u );

    BOOST_CHECK( list[1].IsMatch() );
    BOOST_CHECK( !list[1].m_isUpdate );
}


BOOST_AUTO_TEST_CASE( AFootprintThatCannotBeReadListsEveryBoardPrimitive )
{
    std::vector<UPDATE_FROM_LIBRARIES_ROW> list = rows();
    const UPDATE_FROM_LIBRARIES_ROW&       missing = list[2];

    BOOST_CHECK( !missing.m_isFound );
    BOOST_CHECK( !missing.IsMatch() );
    BOOST_CHECK( missing.m_isUpdate );
    BOOST_REQUIRE_EQUAL( missing.m_diff.m_primitives.size(), 2u );

    for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : missing.m_diff.m_primitives )
        BOOST_CHECK( primitive.m_side == FOOTPRINT_DIFF_SIDE::BOARD );
}


BOOST_AUTO_TEST_CASE( TheTitleCountsTheMismatches )
{
    BOOST_CHECK_EQUAL(
            PartsListTitle( rows() ),
            wxString( wxS( "Parts List (2 Components Footprints do not match their Library Footprints.)" ) ) );
}


BOOST_AUTO_TEST_CASE( ALongLibraryPathKeepsItsRootFolderAndName )
{
    BOOST_CHECK_EQUAL( ShortenLibraryPath( wxS( "/home/maker/libraries/parts.pretty" ) ),
                       wxString( wxS( "/.../libraries/parts.pretty" ) ) );
    BOOST_CHECK_EQUAL( ShortenLibraryPath( wxS( "/parts.pretty" ) ), wxString( wxS( "/parts.pretty" ) ) );
    BOOST_CHECK_EQUAL( ShortenLibraryPath( wxS( "/libraries/parts.pretty" ) ),
                       wxString( wxS( "/libraries/parts.pretty" ) ) );

    // A path keeps its own separators on every platform: a Windows path, and a table's / with a drive
    BOOST_CHECK_EQUAL( ShortenLibraryPath( wxS( "C:\\Users\\maker\\libraries\\parts.pretty" ) ),
                       wxString( wxS( "C:\\...\\libraries\\parts.pretty" ) ) );
    BOOST_CHECK_EQUAL( ShortenLibraryPath( wxS( "C:/Users/maker/libraries/parts.pretty" ) ),
                       wxString( wxS( "C:/.../libraries/parts.pretty" ) ) );
    BOOST_CHECK_EQUAL( ShortenLibraryPath( wxS( "C:\\libraries\\parts.pretty" ) ),
                       wxString( wxS( "C:\\libraries\\parts.pretty" ) ) );
}


BOOST_AUTO_TEST_CASE( TheLayersToIncludeAreTheBoardsUsedLayers )
{
    BOARD board;
    board.SetEnabledLayers( LSET::AllCuMask( 2 ) | LSET::AllTechMask() | LSET::UserMask() | LSET( { Edge_Cuts } ) );

    FOOTPRINT* footprint = new FOOTPRINT( &board );
    PAD*       pad = new PAD( footprint );
    pad->SetLayerSet( PAD::PTHMask() );
    footprint->Add( pad );

    PCB_SHAPE* silk = new PCB_SHAPE( footprint, SHAPE_T::SEGMENT );
    silk->SetLayer( F_SilkS );
    footprint->Add( silk );
    board.Add( footprint );

    PCB_SHAPE* outline = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
    outline->SetLayer( Edge_Cuts );
    board.Add( outline );

    LSET used = UsedBoardLayers( board );

    // The through-hole pad's every copper layer is the board's two
    BOOST_CHECK( used.Contains( F_Cu ) && used.Contains( B_Cu ) );
    BOOST_CHECK( !used.Contains( In1_Cu ) );
    BOOST_CHECK( used.Contains( F_SilkS ) && used.Contains( Edge_Cuts ) );
    BOOST_CHECK( used.Contains( F_Mask ) && used.Contains( B_Mask ) );
    BOOST_CHECK( !used.Contains( F_Adhes ) && !used.Contains( Dwgs_User ) && !used.Contains( F_Paste ) );
}


BOOST_AUTO_TEST_SUITE_END()
