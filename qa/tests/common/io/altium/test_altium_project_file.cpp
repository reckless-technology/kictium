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
 * @file test_altium_project_file.cpp
 *
 * The project file the schematic and the board exports share: documents are added once, in order, to a file that is
 * made when it is missing, and the loss report adds up what the exports lose.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <common/io/altium/altium_export_report.h>
#include <common/io/altium/altium_project_file.h>

#include <wx/filefn.h>
#include <wx/filename.h>


BOOST_AUTO_TEST_SUITE( AltiumProjectFile )


BOOST_AUTO_TEST_CASE( DocumentsAreAddedOnceInOrder )
{
    wxFileName project( wxFileName::GetTempDir(), wxS( "kictium_project_file_test.PrjPcb" ) );
    wxRemoveFile( project.GetFullPath() );

    BOOST_CHECK( ALTIUM_PROJECT_FILE::ReadDocuments( project.GetFullPath() ).empty() );

    ALTIUM_PROJECT_FILE::AddDocuments( project.GetFullPath(), { wxS( "a.SchDoc" ), wxS( "a.SchLib" ) } );
    ALTIUM_PROJECT_FILE::AddDocuments( project.GetFullPath(), { wxS( "a.PcbDoc" ), wxS( "A.SCHDOC" ) } );
    ALTIUM_PROJECT_FILE::AddDocuments( project.GetFullPath(), { wxS( "a.PcbDoc" ) } );

    std::vector<wxString> documents = ALTIUM_PROJECT_FILE::ReadDocuments( project.GetFullPath() );
    BOOST_REQUIRE_EQUAL( documents.size(), 3u );
    BOOST_CHECK_EQUAL( documents[0], wxS( "a.SchDoc" ) );
    BOOST_CHECK_EQUAL( documents[1], wxS( "a.SchLib" ) );
    BOOST_CHECK_EQUAL( documents[2], wxS( "a.PcbDoc" ) );

    wxRemoveFile( project.GetFullPath() );
}


BOOST_AUTO_TEST_CASE( TextListsEveryDocument )
{
    std::string text = ALTIUM_PROJECT_FILE::Text( { wxS( "x.SchDoc" ), wxS( "x.PcbDoc" ) } );

    BOOST_CHECK( text.find( "[Document1]\r\nDocumentPath=x.SchDoc" ) != std::string::npos );
    BOOST_CHECK( text.find( "[Document2]\r\nDocumentPath=x.PcbDoc" ) != std::string::npos );
}


BOOST_AUTO_TEST_CASE( ReportAddsLossesAndDropsZeroCounts )
{
    ALTIUM_EXPORT_REPORT first;
    first.AddLosses( std::map<wxString, int>{ { wxS( "zone" ), 2 }, { wxS( "nothing" ), 0 } }, wxS( "PcbDoc" ) );
    first.AddFile( wxS( "a" ) );

    ALTIUM_EXPORT_REPORT second;
    second.AddLosses( std::map<std::string, int>{ { "image", 1 } }, wxS( "SchDoc" ) );
    second.AddLosses( std::map<wxString, int>{ { wxS( "zone" ), 3 } }, wxS( "PcbDoc" ) );
    second.AddFile( wxS( "b" ) );

    first.Merge( second );

    BOOST_CHECK_EQUAL( first.m_filesWritten.size(), 2u );
    BOOST_CHECK_EQUAL( first.m_losses.size(), 2u );
    BOOST_CHECK_EQUAL( first.m_losses.at( wxS( "PcbDoc: zone" ) ), 5 );
    BOOST_CHECK_EQUAL( first.m_losses.at( wxS( "SchDoc: image" ) ), 1 );
    BOOST_CHECK_EQUAL( first.LossCount(), 6 );
}


BOOST_AUTO_TEST_CASE( ReportKeepsFailuresThroughMerge )
{
    ALTIUM_EXPORT_REPORT first;
    first.AddFile( wxS( "a" ) );
    BOOST_CHECK( !first.HasFailures() );
    BOOST_CHECK( first.Summary().Contains( wxS( "nothing left out" ) ) );

    ALTIUM_EXPORT_REPORT second;
    second.AddFailure( wxS( "PcbLib" ), wxS( "Cannot write x.PcbLib" ) );
    second.AddFailure( wxS( "SchLib" ), wxS( "Cannot write x.SchLib" ) );

    first.Merge( second );

    BOOST_CHECK( first.HasFailures() );
    BOOST_REQUIRE_EQUAL( first.m_failures.size(), 2u );
    BOOST_CHECK_EQUAL( first.m_failures[0], wxS( "PcbLib: Cannot write x.PcbLib" ) );
    BOOST_CHECK( first.Summary().Contains( wxS( "2 writes failed" ) ) );
    BOOST_CHECK( !first.Summary().Contains( wxS( "nothing left out" ) ) );
    BOOST_CHECK( first.Details().Contains( wxS( "SchLib: Cannot write x.SchLib" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()
