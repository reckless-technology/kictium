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
 * You should have received a copy of the GNU General Public License along with this program.
 * If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * What the Excellon and Gerber drill files say about the board's holes.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <filesystem>
#include <map>

#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>
#include <exporters/gendrill_excellon_writer.h>
#include <exporters/gendrill_gerber_writer.h>
#include <qa_utils/file_utils.h>

#include "fab_output_test_utils.h"

BOOST_AUTO_TEST_SUITE( FabOutputDrill )


/// A 4-layer board in a temporary folder
struct DRILL_BOARD
{
    DRILL_BOARD() :
            m_dir( wxT( "kicad_fab_drill" ) )
    {
        m_board.SetCopperLayerCount( 4 );
        m_board.SetFileName( wxFileName( m_dir.PathStr(), wxT( "drill.kicad_pcb" ) ).GetFullPath() );
        m_footprint = new FOOTPRINT( &m_board );
        m_footprint->SetReference( wxT( "J1" ) );
        m_board.Add( m_footprint );
    }

    PAD* AddPad( PAD_ATTRIB aAttribute, double aX, double aHole )
    {
        PAD* pad = new PAD( m_footprint );
        pad->SetAttribute( aAttribute );
        pad->SetLayerSet( aAttribute == PAD_ATTRIB::NPTH ? PAD::UnplatedHoleMask() : PAD::PTHMask() );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 3 ), pcbIUScale.mmToIU( 3 ) ) );
        pad->SetDrillSize( VECTOR2I( pcbIUScale.mmToIU( aHole ), pcbIUScale.mmToIU( aHole ) ) );
        pad->SetPosition( VECTOR2I( pcbIUScale.mmToIU( aX ), pcbIUScale.mmToIU( 10 ) ) );
        m_footprint->Add( pad );
        return pad;
    }

    /// A backdrill from the front down to In1, of the given size
    static void Backdrill( PADSTACK& aPadstack, double aSize )
    {
        PADSTACK::DRILL_PROPS& drill = aPadstack.SecondaryDrill();
        drill.size = VECTOR2I( pcbIUScale.mmToIU( aSize ), pcbIUScale.mmToIU( aSize ) );
        drill.shape = PAD_DRILL_SHAPE::CIRCLE;
        drill.start = F_Cu;
        drill.end = In1_Cu;
    }

    /// Write one format and return the text of every file written, by file name
    std::map<wxString, std::string> Write( bool aGerber )
    {
        std::vector<wxString> created;

        if( aGerber )
        {
            GERBER_WRITER writer( &m_board );
            writer.SetOptions( VECTOR2I( 0, 0 ) );
            writer.SetFormat( 6 );
            BOOST_REQUIRE( writer.CreateDrillandMapFilesSet( m_dir.PathStr(), true, false, false, nullptr ) );
            created = writer.GetCreatedFiles();
        }
        else
        {
            EXCELLON_WRITER writer( &m_board );
            writer.SetOptions( false, false, VECTOR2I( 0, 0 ), false );
            writer.SetFormat( true );
            BOOST_REQUIRE( writer.CreateDrillandMapFilesSet( m_dir.PathStr(), true, false, nullptr ) );
            created = writer.GetCreatedFiles();
        }

        std::map<wxString, std::string> files;

        for( const wxString& path : created )
            files[wxFileName( path ).GetFullName()] = FAB_TEST::ReadAndRemove( path );

        return files;
    }

    KI_TEST::SCOPED_TEMP_DIR m_dir;
    BOARD                    m_board;
    FOOTPRINT*               m_footprint;
};


BOOST_FIXTURE_TEST_CASE( PadBackdrillIsInBothDrillFormats, DRILL_BOARD )
{
    PAD* pad = AddPad( PAD_ATTRIB::PTH, 10, 0.8 );
    Backdrill( pad->Padstack(), 1.2 );

    std::map<wxString, std::string> excellon = Write( false );
    BOOST_REQUIRE_EQUAL( excellon.count( wxT( "drill_Backdrills_Drill_1_2.drl" ) ), 1 );
    const std::string& nc = excellon[wxT( "drill_Backdrills_Drill_1_2.drl" )];
    BOOST_CHECK( nc.find( "\nT1C1.200\n" ) != std::string::npos );
    BOOST_CHECK( nc.find( "\nX10.0Y-10.0\n" ) != std::string::npos );
    BOOST_CHECK( nc.find( "; Backdrill stub " ) != std::string::npos );

    std::map<wxString, std::string> gerber = Write( true );
    BOOST_REQUIRE_EQUAL( gerber.count( wxT( "drill_Backdrills_Drill_1_2-drl.gbr" ) ), 1 );
    const std::string& x2 = gerber[wxT( "drill_Backdrills_Drill_1_2-drl.gbr" )];
    BOOST_CHECK( x2.find( "C,1.200000*%" ) != std::string::npos );
    BOOST_CHECK( x2.find( "X10000000Y-10000000D03*" ) != std::string::npos );
}


BOOST_FIXTURE_TEST_CASE( BackdrillSpanIsWrittenToOneFile, DRILL_BOARD )
{
    PCB_VIA* via = new PCB_VIA( &m_board );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 10 ) ) );
    via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 0.8 ) );
    via->SetDrill( pcbIUScale.mmToIU( 0.4 ) );
    Backdrill( via->Padstack(), 0.6 );
    m_board.Add( via );

    for( bool gerberFormat : { false, true } )
    {
        std::vector<wxString> backdrillFiles;

        for( const auto& [name, text] : Write( gerberFormat ) )
        {
            if( text.find( gerberFormat ? "C,0.600000*%" : "\nT1C0.600\n" ) != std::string::npos )
                backdrillFiles.push_back( name );
        }

        BOOST_CHECK_EQUAL( backdrillFiles.size(), 1 );
    }
}


BOOST_FIXTURE_TEST_CASE( PadBackdrillIsTaggedAsABackdrill, DRILL_BOARD )
{
    PAD* pad = AddPad( PAD_ATTRIB::PTH, 10, 0.8 );
    pad->SetProperty( PAD_PROP::PRESSFIT );
    Backdrill( pad->Padstack(), 1.2 );

    std::map<wxString, std::string> gerber = Write( true );
    const std::string&              x2 = gerber[wxT( "drill_Backdrills_Drill_1_2-drl.gbr" )];
    BOOST_CHECK( x2.find( "%TA.AperFunction,BackDrill*%" ) != std::string::npos );
    BOOST_CHECK( x2.find( "PressFit" ) == std::string::npos );
}


BOOST_FIXTURE_TEST_CASE( DrillToolFunctionsAreTheSpecifiedNames, DRILL_BOARD )
{
    PAD* castellated = AddPad( PAD_ATTRIB::PTH, 10, 0.8 );
    castellated->SetProperty( PAD_PROP::CASTELLATED );
    AddPad( PAD_ATTRIB::NPTH, 20, 2.0 );

    std::map<wxString, std::string> excellon = Write( false );
    const std::string&              plated = excellon[wxT( "drill-PTH.drl" )];
    const std::string&              unplated = excellon[wxT( "drill-NPTH.drl" )];
    BOOST_CHECK_MESSAGE( plated.find( "; #@! TA.AperFunction,CastellatedDrill\nT1C0.800\n" ) != std::string::npos,
                         plated );
    BOOST_CHECK_MESSAGE( unplated.find( "; #@! TA.AperFunction,MechanicalDrill\nT1C2.000\n" ) != std::string::npos,
                         unplated );

    std::map<wxString, std::string> gerber = Write( true );
    const std::string&              holes = gerber[wxT( "drill-NPTH-drl.gbr" )];
    BOOST_CHECK_MESSAGE( holes.find( "%TA.AperFunction,MechanicalDrill*%" ) != std::string::npos, holes );
    BOOST_CHECK( holes.find( "ComponentDrill" ) == std::string::npos );
}


#ifdef __linux__
BOOST_FIXTURE_TEST_CASE( ExcellonWriteThatDoesNotReachTheDiskFails, DRILL_BOARD )
{
    AddPad( PAD_ATTRIB::PTH, 10, 0.8 );

    // Every write to /dev/full fails as on a full disk, though the open succeeds
    const std::filesystem::path target = std::filesystem::path( m_dir.PathStr().ToStdString() ) / "drill-PTH.drl";
    std::filesystem::create_symlink( "/dev/full", target );

    EXCELLON_WRITER writer( &m_board );
    writer.SetOptions( false, false, VECTOR2I( 0, 0 ), false );
    writer.SetFormat( true );

    BOOST_CHECK( !writer.CreateDrillandMapFilesSet( m_dir.PathStr(), true, false, nullptr ) );

    for( const wxString& path : writer.GetCreatedFiles() )
        BOOST_CHECK( !path.EndsWith( wxT( "drill-PTH.drl" ) ) );
}
#endif


BOOST_AUTO_TEST_SUITE_END()
