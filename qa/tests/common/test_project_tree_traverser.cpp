/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file
 * Tests for PROJECT_TREE_TRAVERSER as a template's duplication runs it, with no project manager.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <project_tree_traverser.h>

#include <wx/dir.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;


namespace
{
void writeFile( const fs::path& aPath )
{
    fs::create_directories( aPath.parent_path() );
    std::ofstream( aPath ) << "content";
}


wxString duplicate( const fs::path& aSource, const fs::path& aDestination )
{
    fs::create_directories( aDestination );

    const wxString source = KI_TEST::ToWxPath( aSource );

    PROJECT_TREE_TRAVERSER traverser( nullptr, source, KI_TEST::ToWxPath( aSource.filename() ),
                                      KI_TEST::ToWxPath( aDestination ), KI_TEST::ToWxPath( aDestination.filename() ) );
    wxDir( source ).Traverse( traverser );

    return traverser.GetErrors();
}
} // namespace


BOOST_AUTO_TEST_SUITE( ProjectTreeTraverser )


BOOST_AUTO_TEST_CASE( DuplicateToASiblingNamedByPrefix )
{
    KI_TEST::SCOPED_TEMP_DIR temporary( wxS( "kicad-qa-tree-traverser" ) );
    const fs::path           source = temporary.Path() / "Board_copy";
    const fs::path           destination = temporary.Path() / "Board";

    writeFile( source / "sheet.kicad_sch" );
    writeFile( source / "sheets" / "other.kicad_sch" );

    BOOST_CHECK( duplicate( source, destination ).IsEmpty() );
    BOOST_CHECK( fs::exists( destination / "sheet.kicad_sch" ) );
    BOOST_CHECK( fs::exists( destination / "sheets" / "other.kicad_sch" ) );
}


BOOST_AUTO_TEST_CASE( MetaFilesKeepTheirNames )
{
    KI_TEST::SCOPED_TEMP_DIR temporary( wxS( "kicad-qa-tree-traverser" ) );
    const fs::path           source = temporary.Path() / "info";
    const fs::path           destination = temporary.Path() / "mine";

    writeFile( source / "meta" / "info.html" );
    writeFile( source / "info.kicad_sch" );

    BOOST_CHECK( duplicate( source, destination ).IsEmpty() );
    BOOST_CHECK( fs::exists( destination / "meta" / "info.html" ) );
    BOOST_CHECK( fs::exists( destination / "mine.kicad_sch" ) );
}


BOOST_AUTO_TEST_CASE( DuplicateOfAReadOnlyFileIsWritable )
{
    KI_TEST::SCOPED_TEMP_DIR temporary( wxS( "kicad-qa-tree-traverser" ) );
    const fs::path           source = temporary.Path() / "packaged";
    const fs::path           destination = temporary.Path() / "mine";

    writeFile( source / "packaged.kicad_sch" );
    fs::permissions( source / "packaged.kicad_sch", fs::perms::owner_read, fs::perm_options::replace );

    BOOST_CHECK( duplicate( source, destination ).IsEmpty() );

    const fs::perms permissions = fs::status( destination / "mine.kicad_sch" ).permissions();

    BOOST_CHECK( ( permissions & fs::perms::owner_write ) != fs::perms::none );
    fs::permissions( source / "packaged.kicad_sch", fs::perms::owner_write, fs::perm_options::add );
}


BOOST_AUTO_TEST_SUITE_END()
