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

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/unit_test.hpp>

#include <pgm_base.h>

#include <wx/file.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/tokenzr.h>
#include <wx/translation.h>

#include <cstdint>
#include <vector>


namespace
{
// A catalog of one entry, the empty message's, which is all that wxWidgets needs to take it for one
void writeCatalog( const wxString& aPath )
{
    const std::string header = "Content-Type: text/plain; charset=UTF-8\n";

    // magic, revision, entries, table of originals, table of translations, hash size, hash table; then the two tables
    // of length and offset, and the strings
    const std::vector<uint32_t> words = { 0x950412de, 0,  1, 28, 36,
                                          0,          44, 0, 44, static_cast<uint32_t>( header.size() ),
                                          45 };

    wxFile file( aPath, wxFile::write );
    BOOST_REQUIRE( file.IsOpened() );
    file.Write( words.data(), words.size() * sizeof( uint32_t ) );
    file.Write( "", 1 );
    file.Write( header.c_str(), header.size() + 1 );
}
} // namespace


BOOST_AUTO_TEST_SUITE( TranslationLookup )


BOOST_AUTO_TEST_CASE( EveryLanguageOfLinguasIsFoundByTheProgram )
{
    wxString root = wxFileName::CreateTempFileName( wxS( "qa_translation" ) );
    wxRemoveFile( root );
    BOOST_REQUIRE( wxFileName::Mkdir( root ) );

    // Each language's catalog has a name of its own, which no catalog of the machine has
    std::vector<std::pair<wxString, wxString>> languages;
    wxStringTokenizer                          folders( wxS( QA_TRANSLATION_FOLDERS ), wxS( "," ) );

    while( folders.HasMoreTokens() )
    {
        const wxString pair = folders.GetNextToken();
        const wxString code = pair.BeforeFirst( ':' );
        const wxString folder = root + wxFileName::GetPathSeparator() + pair.AfterFirst( ':' );

        BOOST_REQUIRE( wxFileName::Mkdir( folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );
        writeCatalog( folder + wxFileName::GetPathSeparator() + wxS( "qa_lookup_" ) + code + wxS( ".mo" ) );
        languages.emplace_back( code, pair.AfterFirst( ':' ) );
    }

    BOOST_REQUIRE( languages.size() > 40 );
    wxFileTranslationsLoader::AddCatalogLookupPathPrefix( root );

    for( const auto& [code, folder] : languages )
    {
        // The messages are English as they are: no catalog is looked for
        if( code == wxS( "en" ) )
            continue;

        bool isFound = false;

        for( unsigned ii = 0; LanguagesList[ii].m_KI_Lang_Identifier != 0 && !isFound; ii++ )
        {
            const int language = LanguagesList[ii].m_WX_Lang_Identifier;

            if( language == wxLANGUAGE_DEFAULT || language == wxLANGUAGE_ENGLISH )
                continue;

            wxTranslations translations;
            translations.SetLanguage( static_cast<wxLanguage>( language ) );
            isFound = translations.AddCatalog( wxS( "qa_lookup_" ) + code );
        }

        BOOST_CHECK_MESSAGE( isFound, "no language of the menu finds the catalog of " << code << " in " << folder );
    }

    wxFileName::Rmdir( root, wxPATH_RMDIR_RECURSIVE );
}


BOOST_AUTO_TEST_SUITE_END()
