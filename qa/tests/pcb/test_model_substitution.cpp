/*
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

// Which STEP file stands for a missing WRL model

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <3d_cache/model_substitution_helpers.h>
#include <gestfich.h>
#include <pgm_base.h>
#include <settings/common_settings.h>

#include <filesystem>
#include <fstream>
#include <vector>


namespace
{
// A tree of model files, searched from the given directories as a user's own 3D search directories
struct MODEL_TREE
{
    KI_TEST::SCOPED_TEMP_DIR m_dir{ wxS( "model_substitution" ) };
    std::vector<wxString>    m_searchDirsBefore;

    MODEL_TREE() { m_searchDirsBefore = Pgm().GetCommonSettings()->m_Extra3DSearchDirs; }

    ~MODEL_TREE() { Pgm().GetCommonSettings()->m_Extra3DSearchDirs = m_searchDirsBefore; }

    void Add( const std::string& aFile )
    {
        const std::filesystem::path path = m_dir.Path() / aFile;

        std::filesystem::create_directories( path.parent_path() );
        std::ofstream( path ) << "model";
    }

    wxString Match( const std::vector<std::string>& aSearchDirs, const wxString& aMissingWrl )
    {
        std::vector<wxString>& searchDirs = Pgm().GetCommonSettings()->m_Extra3DSearchDirs;
        searchDirs.clear();

        for( const std::string& dir : aSearchDirs )
            searchDirs.push_back( FromFsPath( m_dir.Path() / dir ) );

        MODEL_SUBSTITUTION::STEP_CATALOG catalog;
        catalog.Build( wxEmptyString, nullptr );

        return catalog.FindUniqueMatchFor( aMissingWrl );
    }
};
} // namespace


BOOST_AUTO_TEST_SUITE( ModelSubstitution )


// Directories differing only in case are two directories where the file system says so, and a name found in both is
// no match to apply without asking
BOOST_AUTO_TEST_CASE( OnlyAUniqueStepFileIsAMatch )
{
    MODEL_TREE tree;
    tree.Add( "models/Resistor.step" );
    tree.Add( "Models/Resistor.step" );
    tree.Add( "models/Capacitor.step" );
    tree.Add( "models/a/Inductor.3dshapes/Inductor.step" );
    tree.Add( "models/b/Other.3dshapes/Inductor.step" );

    // One file, reached through a directory and one above it
    BOOST_CHECK( !tree.Match( { "models", "models/a" }, wxS( "x/Capacitor.wrl" ) ).IsEmpty() );

    // Two files of the same name
    BOOST_CHECK_EQUAL( tree.Match( { "models" }, wxS( "x/Inductor.wrl" ) ), wxEmptyString );

    // Of those, the one under a directory named as the missing model's is meant
    BOOST_CHECK( tree.Match( { "models" }, wxS( "x/Inductor.3dshapes/Inductor.wrl" ) )
                         .Contains( wxS( "Inductor.3dshapes" ) ) );

    // On a file system which ignores case the two directories are one, and hold one file
    const bool isCaseKept = !std::filesystem::equivalent( tree.m_dir.Path() / "models", tree.m_dir.Path() / "Models" );

    BOOST_CHECK_EQUAL( tree.Match( { "models", "Models" }, wxS( "x/Resistor.wrl" ) ).IsEmpty(), isCaseKept );
}


BOOST_AUTO_TEST_SUITE_END()
