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

#include <set>
#include <string>

#include <boost/test/unit_test.hpp>

#include <pcbexpr_evaluator.h>
#include <router/pns_clearance_cache_choice.h>

#include <wx/arrstr.h>
#include <wx/string.h>

// Which cache the router's rule resolver keeps a clearance in (#895), and the expression functions whose registration
// decides whether a rule reads an item's geometry, which that choice depends on.

namespace
{
/// The facts about a pair and the rules, one combination of them
struct FACTS
{
    bool hasBothItems;
    bool doBothLiveInNode;
    bool isEitherHeldCopy;
    bool isEitherInBranch;
    bool hasGeometryDependentRules;
    bool doClearanceRulesReadGeometry;
};


constexpr CLEARANCE_CACHE_CHOICE choose( const FACTS& aFacts )
{
    return ChooseClearanceCache(
            aFacts.hasBothItems, aFacts.doBothLiveInNode,
            [&]()
            {
                return aFacts.isEitherHeldCopy;
            },
            [&]()
            {
                return aFacts.isEitherInBranch;
            },
            [&]()
            {
                return aFacts.hasGeometryDependentRules;
            },
            aFacts.doClearanceRulesReadGeometry );
}


/**
 * The rules, stated apart from the function as the issue states them, to check it against:
 *  - a pair of items that live in the world itself is cached by address;
 *  - a pair with an item in a branch is cached by properties, as a held copy is, unless a rule depends on geometry,
 *    and then by address;
 *  - a pair with a held copy and a rule that depends on geometry is not cached;
 *  - any other pair of two items is cached by properties;
 *  - a clearance of one item alone is not cached;
 *  - the property key holds geometry exactly when a clearance rule reads it.
 */
CLEARANCE_CACHE_CHOICE expected( const FACTS& aFacts )
{
    const CLEARANCE_CACHE_CHOICE byProperties{ CLEARANCE_CACHE::BY_PROPERTIES, aFacts.doClearanceRulesReadGeometry };
    const CLEARANCE_CACHE_CHOICE byAddress{ CLEARANCE_CACHE::BY_ADDRESS, false };
    const CLEARANCE_CACHE_CHOICE none{ CLEARANCE_CACHE::NONE, false };

    if( !aFacts.hasBothItems )
        return none;

    if( aFacts.doBothLiveInNode && !aFacts.isEitherInBranch )
        return byAddress;

    if( aFacts.doBothLiveInNode )
        return aFacts.hasGeometryDependentRules ? byAddress : byProperties;

    if( aFacts.isEitherHeldCopy && aFacts.hasGeometryDependentRules )
        return none;

    return byProperties;
}


std::string describe( const FACTS& aFacts )
{
    return std::string( "both " ) + ( aFacts.hasBothItems ? "1" : "0" ) + ", in node "
           + ( aFacts.doBothLiveInNode ? "1" : "0" ) + ", held " + ( aFacts.isEitherHeldCopy ? "1" : "0" ) + ", branch "
           + ( aFacts.isEitherInBranch ? "1" : "0" ) + ", geometry rules "
           + ( aFacts.hasGeometryDependentRules ? "1" : "0" ) + ", clearance reads geometry "
           + ( aFacts.doClearanceRulesReadGeometry ? "1" : "0" );
}


// The named cases, checked as the program compiles
constexpr FACTS heldCopyUnderGeometryRules{ true, false, true, false, true, true };
static_assert( choose( heldCopyUnderGeometryRules ) == CLEARANCE_CACHE_CHOICE{ CLEARANCE_CACHE::NONE, false } );

constexpr FACTS branchPair{ true, true, false, true, false, false };
static_assert( choose( branchPair ) == CLEARANCE_CACHE_CHOICE{ CLEARANCE_CACHE::BY_PROPERTIES, false } );

constexpr FACTS branchPairUnderGeometryRules{ true, true, false, true, true, true };
static_assert( choose( branchPairUnderGeometryRules ) == CLEARANCE_CACHE_CHOICE{ CLEARANCE_CACHE::BY_ADDRESS, false } );

constexpr FACTS worldPair{ true, true, false, false, true, true };
static_assert( choose( worldPair ) == CLEARANCE_CACHE_CHOICE{ CLEARANCE_CACHE::BY_ADDRESS, false } );

constexpr FACTS heldCopyReadByClearanceRules{ true, false, true, false, false, true };
static_assert( choose( heldCopyReadByClearanceRules )
               == CLEARANCE_CACHE_CHOICE{ CLEARANCE_CACHE::BY_PROPERTIES, true } );


/**
 * The expression functions whose answer for an item can change with the item's own geometry (its position, shape or
 * size) while its properties stay the same. These must be registered as geometry dependent.
 */
const std::set<wxString> READS_ITEM_GEOMETRY = {
    wxS( "insidecourtyard" ),     wxS( "insidefrontcourtyard" ),     wxS( "insidebackcourtyard" ),
    wxS( "intersectscourtyard" ), wxS( "intersectsfrontcourtyard" ), wxS( "intersectsbackcourtyard" ),
    wxS( "insidearea" ),          wxS( "intersectsarea" ),           wxS( "intersectskeepout" ),
    wxS( "enclosedbyarea" ),
};


/**
 * The expression functions whose answer does not depend on the item's own geometry: names, nets, layers, kinds and
 * fields, and what the board itself holds. isStackedVia() reads the board's set of stacked microvias, which is found
 * from the vias' positions but is keyed by the board's own via and does not change while the router runs; a via the
 * router makes is not in it. fromTo() reads the board's from-to paths, found from its connections.
 */
const std::set<wxString> READS_NO_ITEM_GEOMETRY = {
    wxS( "existsonlayer" ),    wxS( "isplated" ),          wxS( "ismicrovia" ),     wxS( "isblindvia" ),
    wxS( "isburiedvia" ),      wxS( "isblindburiedvia" ),  wxS( "isstackedvia" ),   wxS( "memberof" ),
    wxS( "memberofgroup" ),    wxS( "memberoffootprint" ), wxS( "memberofsheet" ),  wxS( "memberofsheetorchildren" ),
    wxS( "fromto" ),           wxS( "iscoupleddiffpair" ), wxS( "indiffpair" ),     wxS( "innetchain" ),
    wxS( "hasnetchain" ),      wxS( "innetchainclass" ),   wxS( "getfield" ),       wxS( "hasnetclass" ),
    wxS( "hasexactnetclass" ), wxS( "hascomponentclass" ), wxS( "customproperty" ), wxS( "hascustomproperty" ),
};
} // namespace


BOOST_AUTO_TEST_SUITE( PnsClearanceCacheChoice )


BOOST_AUTO_TEST_CASE( EveryCombinationFollowsTheRules )
{
    int checked = 0;

    for( int bits = 0; bits < 64; ++bits )
    {
        FACTS facts{ ( bits & 1 ) != 0, ( bits & 2 ) != 0,  ( bits & 4 ) != 0,
                     ( bits & 8 ) != 0, ( bits & 16 ) != 0, ( bits & 32 ) != 0 };

        // Both items live in a node only when there are two
        if( facts.doBothLiveInNode && !facts.hasBothItems )
            continue;

        BOOST_TEST_CONTEXT( describe( facts ) )
        {
            BOOST_CHECK( choose( facts ) == expected( facts ) );
        }

        checked++;
    }

    BOOST_CHECK_EQUAL( checked, 48 );
}


BOOST_AUTO_TEST_CASE( AFactIsFoundOnlyWhenTheChoiceDependsOnIt )
{
    int heldAsked = 0;
    int branchAsked = 0;
    int geometryAsked = 0;

    auto run = [&]( bool aHasBothItems, bool aDoBothLiveInNode, bool aIsEitherHeldCopy, bool aIsEitherInBranch )
    {
        heldAsked = branchAsked = geometryAsked = 0;

        return ChooseClearanceCache(
                aHasBothItems, aDoBothLiveInNode,
                [&]()
                {
                    heldAsked++;
                    return aIsEitherHeldCopy;
                },
                [&]()
                {
                    branchAsked++;
                    return aIsEitherInBranch;
                },
                [&]()
                {
                    geometryAsked++;
                    return true;
                },
                false );
    };

    // A pair in the world: only whether either is in a branch
    run( true, true, false, false );
    BOOST_CHECK_EQUAL( heldAsked, 0 );
    BOOST_CHECK_EQUAL( branchAsked, 1 );
    BOOST_CHECK_EQUAL( geometryAsked, 0 );

    // A pair in a branch: then the rules too
    run( true, true, false, true );
    BOOST_CHECK_EQUAL( heldAsked, 0 );
    BOOST_CHECK_EQUAL( branchAsked, 1 );
    BOOST_CHECK_EQUAL( geometryAsked, 1 );

    // One item alone: nothing
    run( false, false, true, false );
    BOOST_CHECK_EQUAL( heldAsked + branchAsked + geometryAsked, 0 );

    // A pair outside a node with no held copy: never the rules
    run( true, false, false, false );
    BOOST_CHECK_EQUAL( heldAsked, 1 );
    BOOST_CHECK_EQUAL( branchAsked, 0 );
    BOOST_CHECK_EQUAL( geometryAsked, 0 );

    // With a held copy: the rules
    run( true, false, true, false );
    BOOST_CHECK_EQUAL( geometryAsked, 1 );
}


BOOST_AUTO_TEST_CASE( EveryExpressionFunctionIsClassifiedByWhetherItReadsGeometry )
{
    // A function added to the expression language is listed in one of the two sets above before this passes, so
    // whether it reads an item's geometry, which decides how the router caches clearances, is a decision and not a
    // flag left out
    PCBEXPR_BUILTIN_FUNCTIONS& functions = PCBEXPR_BUILTIN_FUNCTIONS::Instance();
    std::set<wxString>         registered;

    for( const wxString& signature : functions.GetSignatures() )
    {
        wxString name = signature.BeforeFirst( '(' ).Lower();
        registered.insert( name );

        BOOST_TEST_CONTEXT( name.ToStdString() )
        {
            bool isListedAsGeometry = READS_ITEM_GEOMETRY.count( name ) > 0;
            bool isListedAsNoGeometry = READS_NO_ITEM_GEOMETRY.count( name ) > 0;

            BOOST_CHECK_MESSAGE( isListedAsGeometry != isListedAsNoGeometry,
                                 "list the function in exactly one of READS_ITEM_GEOMETRY and READS_NO_ITEM_GEOMETRY" );
            BOOST_CHECK_EQUAL( functions.IsGeometryDependent( name ), isListedAsGeometry );
        }
    }

    // Nothing listed is gone from the language
    for( const std::set<wxString>* listed : { &READS_ITEM_GEOMETRY, &READS_NO_ITEM_GEOMETRY } )
    {
        for( const wxString& name : *listed )
        {
            BOOST_TEST_CONTEXT( name.ToStdString() )
            {
                BOOST_CHECK( registered.count( name ) > 0 );
            }
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
