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

#include <kictium_update_feed.h>


BOOST_AUTO_TEST_SUITE( KictiumUpdateFeed )


static const std::string goodFeed = R"({"version": "1.1.0", "released": "2026-12-01", "summary": "Faster.",
                                        "page": "https://recklesstechnology.com/kictium/download/"})";


BOOST_AUTO_TEST_CASE( FeedIsOnTheRecklessWebsite )
{
    BOOST_CHECK_EQUAL( GetKictiumUpdateFeedUrl(),
                       wxString( wxS( "https://recklesstechnology.com/updates/kictium.json" ) ) );
}


BOOST_AUTO_TEST_CASE( VersionsParse )
{
    BOOST_CHECK( ( ParseKictiumVersion( "1.0.57" ) == std::vector<int>{ 1, 0, 57 } ) );
    BOOST_CHECK( ( ParseKictiumVersion( "1.0" ) == std::vector<int>{ 1, 0 } ) );
    BOOST_CHECK( ( ParseKictiumVersion( "1.0.57-untagged" ) == std::vector<int>{ 1, 0, 57 } ) );
    BOOST_CHECK( ParseKictiumVersion( "" ).empty() );
    BOOST_CHECK( ParseKictiumVersion( "1" ).empty() );
    BOOST_CHECK( ParseKictiumVersion( "1.0.0.0" ).empty() );
    BOOST_CHECK( ParseKictiumVersion( "1.x" ).empty() );
    BOOST_CHECK( ParseKictiumVersion( "1..2" ).empty() );
    BOOST_CHECK( ParseKictiumVersion( "10.99.0 beta" ).empty() );
}


BOOST_AUTO_TEST_CASE( VersionsCompareNumerically )
{
    BOOST_CHECK_LT( CompareKictiumVersions( "1.0.9", "1.0.10" ), 0 );
    BOOST_CHECK_GT( CompareKictiumVersions( "1.10", "1.9.99" ), 0 );
    BOOST_CHECK_GT( CompareKictiumVersions( "2.0", "1.99.99" ), 0 );
    BOOST_CHECK_EQUAL( CompareKictiumVersions( "1.0", "1.0.0" ), 0 );
    BOOST_CHECK_EQUAL( CompareKictiumVersions( "1.0.57-untagged", "1.0.57" ), 0 );
    BOOST_CHECK_EQUAL( CompareKictiumVersions( "garbage", "1.0.57" ), 0 );
}


BOOST_AUTO_TEST_CASE( NewerReleaseIsOffered )
{
    std::optional<KICTIUM_FEED_RELEASE> release = FindKictiumUpdate( 200, goodFeed, "1.0.57" );

    BOOST_REQUIRE( release.has_value() );
    BOOST_CHECK_EQUAL( release->version, wxString( wxS( "1.1.0" ) ) );
    BOOST_CHECK_EQUAL( release->released, wxString( wxS( "2026-12-01" ) ) );
    BOOST_CHECK_EQUAL( release->summary, wxString( wxS( "Faster." ) ) );
    BOOST_CHECK_EQUAL( release->page, wxString( wxS( "https://recklesstechnology.com/kictium/download/" ) ) );
}


BOOST_AUTO_TEST_CASE( SameOrOlderReleaseIsNotOffered )
{
    BOOST_CHECK( !FindKictiumUpdate( 200, goodFeed, "1.1.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, goodFeed, "1.1" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, goodFeed, "1.1.4" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, goodFeed, "2.0.0" ).has_value() );
}


BOOST_AUTO_TEST_CASE( KiCadBaseVersionIsNotWhatIsCompared )
{
    // A base version such as 10.99.0 must never be mistaken for the Kictium version: it would hide every update.
    BOOST_CHECK( FindKictiumUpdate( 200, goodFeed, "1.0.57" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, goodFeed, "10.99.0" ).has_value() );
}


BOOST_AUTO_TEST_CASE( MissingFeedSaysNothing )
{
    BOOST_CHECK( !FindKictiumUpdate( 404, "<html>Not found</html>", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 404, goodFeed, "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 0, "", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 500, "", "1.0.0" ).has_value() );
}


BOOST_AUTO_TEST_CASE( MalformedFeedSaysNothing )
{
    BOOST_CHECK( !FindKictiumUpdate( 200, "", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, "not json", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, "[1, 2]", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, R"({"page": "https://recklesstechnology.com/x"})", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, R"({"version": "1.1.0"})", "1.0.0" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, R"({"version": 2, "page": "https://recklesstechnology.com/x"})", "1.0.0" )
                          .has_value() );
    BOOST_CHECK(
            !FindKictiumUpdate( 200, R"({"version": "banana", "page": "https://recklesstechnology.com/x"})", "1.0.0" )
                     .has_value() );
}


BOOST_AUTO_TEST_CASE( PageOffTheRecklessWebsiteIsRefused )
{
    BOOST_CHECK( !FindKictiumUpdate( 200, R"({"version": "1.1.0", "page": "https://example.com/kictium"})", "1.0.0" )
                          .has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200,
                                     R"({"version": "1.1.0", "page": "https://recklesstechnology.com.evil.example/"})",
                                     "1.0.0" )
                          .has_value() );
}


BOOST_AUTO_TEST_CASE( OptionalFieldsMayBeMissing )
{
    std::optional<KICTIUM_FEED_RELEASE> release = FindKictiumUpdate(
            200, R"({"version": "1.1", "page": "https://recklesstechnology.com/kictium/"})", "1.0.3" );

    BOOST_REQUIRE( release.has_value() );
    BOOST_CHECK( release->released.IsEmpty() );
    BOOST_CHECK( release->summary.IsEmpty() );
}


BOOST_AUTO_TEST_CASE( UntaggedBuildIsStillCompared )
{
    BOOST_CHECK( FindKictiumUpdate( 200, goodFeed, "1.0.57-untagged" ).has_value() );
    BOOST_CHECK( !FindKictiumUpdate( 200, goodFeed, "unknown" ).has_value() );
}


BOOST_AUTO_TEST_SUITE_END()
