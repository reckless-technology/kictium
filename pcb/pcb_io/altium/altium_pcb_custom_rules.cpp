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

#include "altium_pcb_custom_rules.h"

#include "altium_pcb_losses.h"
#include "altium_pcb_writing.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

#include <board.h>
#include <common.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_condition.h>
#include <drc/drc_rule_parser.h>
#include <ki_exception.h>
#include <richio.h>
#include <widgets/report_severity.h>

#include <wx/crt.h>
#include <wx/ffile.h>
#include <wx/filename.h>

namespace ALTIUM_PCB_WRITING
{

namespace
{

    /**
 * A node of a rule condition.  libeval compiles a condition to code and keeps no tree, so the condition is read here
 * again, in the part of its grammar that a scope of Altium can say; anything else is a failure to read.
 */
    struct NODE
    {
        enum class TYPE
        {
            AND,
            OR,
            NOT,
            COMPARE,   ///< a property of A or of B with a value, or a test of it such as A.hasNetclass()
            SAME_NETS, ///< A.NetName == B.NetName
        };

        TYPE              type = TYPE::AND;
        wxString          object; ///< "A" or "B", for COMPARE
        wxString          field;  ///< lower case, without underscores and spaces
        wxString          value;
        std::vector<NODE> children;
    };


    class CONDITION_READER
    {
    public:
        explicit CONDITION_READER( const wxString& aText ) :
                m_text( aText )
        {
            next();
        }

        /// The tree, or nothing when the condition says something this reader does not know
        std::optional<NODE> Read()
        {
            std::optional<NODE> node = readOr();

            if( !m_token.IsEmpty() || m_failed )
                return std::nullopt;

            return node;
        }

    private:
        void next()
        {
            m_token.clear();
            m_isString = false;

            while( m_position < m_text.length() && wxIsspace( m_text[m_position] ) )
                m_position++;

            if( m_position >= m_text.length() )
                return;

            const wxUniChar first = m_text[m_position];

            if( first == '\'' || first == '"' )
            {
                m_isString = true;

                for( m_position++; m_position < m_text.length(); m_position++ )
                {
                    wxUniChar at = m_text[m_position];

                    if( at == '\\' && m_position + 1 < m_text.length() && m_text[m_position + 1] == first )
                    {
                        at = m_text[++m_position];
                    }
                    else if( at == first )
                    {
                        m_position++;
                        return;
                    }

                    m_token += at;
                }

                m_failed = true;
                return;
            }

            const wxString pair = m_text.Mid( m_position, 2 );

            if( pair == wxS( "&&" ) || pair == wxS( "||" ) || pair == wxS( "==" ) || pair == wxS( "!=" ) )
            {
                m_token = pair;
                m_position += 2;
                return;
            }

            if( first == '(' || first == ')' || first == '!' )
            {
                m_token = wxString( first );
                m_position++;

                return;
            }

            while( m_position < m_text.length()
                   && ( wxIsalnum( m_text[m_position] ) || m_text[m_position] == '_' || m_text[m_position] == '.' ) )
            {
                m_token += m_text[m_position++];
            }

            m_failed = m_failed || m_token.IsEmpty();
        }

        bool take( const wxString& aToken )
        {
            if( m_isString || m_token != aToken )
                return false;

            next();
            return true;
        }

        NODE joined( NODE::TYPE aType, NODE aFirst, NODE aSecond )
        {
            if( aFirst.type == aType )
            {
                aFirst.children.push_back( std::move( aSecond ) );
                return aFirst;
            }

            NODE node;
            node.type = aType;
            node.children = { std::move( aFirst ), std::move( aSecond ) };
            return node;
        }

        NODE readOr()
        {
            NODE node = readAnd();

            while( !m_failed && take( wxS( "||" ) ) )
                node = joined( NODE::TYPE::OR, std::move( node ), readAnd() );

            return node;
        }

        NODE readAnd()
        {
            NODE node = readNot();

            while( !m_failed && take( wxS( "&&" ) ) )
                node = joined( NODE::TYPE::AND, std::move( node ), readNot() );

            return node;
        }

        NODE readNot()
        {
            NODE node;

            if( take( wxS( "!" ) ) )
            {
                node.type = NODE::TYPE::NOT;
                node.children.push_back( readNot() );
                return node;
            }

            if( take( wxS( "(" ) ) )
            {
                node = readOr();
                m_failed = m_failed || !take( wxS( ")" ) );
                return node;
            }

            if( !property( node.object, node.field ) )
            {
                m_failed = true;
                return node;
            }

            // "A.hasNetclass('x')"
            if( take( wxS( "(" ) ) )
            {
                node.type = NODE::TYPE::COMPARE;
                node.value = m_token;
                m_failed = m_failed || !m_isString;
                next();
                m_failed = m_failed || !take( wxS( ")" ) );
                return node;
            }

            const bool isNegated = take( wxS( "!=" ) );

            // Only of a net does "is not" say what "not is" does: other properties are undefined on some objects
            if( ( isNegated && node.field != wxS( "netname" ) && node.field != wxS( "type" ) )
                || ( !isNegated && !take( wxS( "==" ) ) ) )
            {
                m_failed = true;
                return node;
            }

            node.type = NODE::TYPE::COMPARE;

            if( m_isString )
            {
                node.value = m_token;
                next();

                if( isNegated )
                {
                    NODE negation;
                    negation.type = NODE::TYPE::NOT;
                    negation.children.push_back( std::move( node ) );
                    return negation;
                }

                return node;
            }

            wxString other, otherField;

            if( !isNegated && property( other, otherField ) && node.field == wxS( "netname" )
                && otherField == node.field && other != node.object )
            {
                node.type = NODE::TYPE::SAME_NETS;
            }
            else
            {
                m_failed = true;
            }

            return node;
        }

        /// "A.Some_Field", as the object and the field's name in one spelling
        bool property( wxString& aObject, wxString& aField )
        {
            if( m_isString || !( m_token.StartsWith( wxS( "A." ) ) || m_token.StartsWith( wxS( "B." ) ) ) )
                return false;

            aObject = m_token.Left( 1 );
            aField = m_token.Mid( 2 ).Lower();
            aField.Replace( wxS( "_" ), wxEmptyString );
            next();
            return true;
        }

        wxString m_text;
        wxString m_token;
        size_t   m_position = 0;
        bool     m_isString = false;
        bool     m_failed = false;
    };


    bool hasWildcard( const wxString& aText )
    {
        return aText.Contains( wxS( "*" ) ) || aText.Contains( wxS( "?" ) );
    }


    /// A name quoted as a scope takes it, or nothing when a record cannot hold it or it is a pattern
    std::optional<wxString> quotedName( const wxString& aName )
    {
        if( hasWildcard( aName ) || aName.Contains( wxS( "|" ) ) || aName.Contains( wxS( "\n" ) ) )
            return std::nullopt;

        wxString escaped = aName;
        escaped.Replace( wxS( "'" ), wxS( "''" ) );
        return wxS( "'" ) + escaped + wxS( "'" );
    }


    /// True when \a aScope is an "or": one outside every parenthesis and quoted name
    bool isAlternative( const wxString& aScope )
    {
        bool isQuoted = false;
        int  depth = 0;

        for( size_t i = 0; i < aScope.length(); i++ )
        {
            const wxUniChar c = aScope[i];

            if( c == '\'' )
                isQuoted = !isQuoted; // a quote in a name is doubled, and so leaves this as it was
            else if( !isQuoted && c == '(' )
                depth++;
            else if( !isQuoted && c == ')' )
                depth--;
            else if( !isQuoted && depth == 0 && aScope.Mid( i, 4 ) == wxS( " Or " ) )
                return true;
        }

        return false;
    }


    /// "designator-pad number" when \a aNode is a pad named by both
    std::optional<wxString> namedPad( const NODE& aNode )
    {
        if( aNode.type != NODE::TYPE::AND || aNode.children.size() != 2 )
            return std::nullopt;

        wxString reference, number;

        for( const NODE& child : aNode.children )
        {
            if( child.type != NODE::TYPE::COMPARE )
                return std::nullopt;

            if( child.field == wxS( "reference" ) )
                reference = child.value;
            else if( child.field == wxS( "padnumber" ) )
                number = child.value;
        }

        if( reference.IsEmpty() || number.IsEmpty() || !quotedName( reference ) || !quotedName( number ) )
            return std::nullopt;

        return reference + wxS( "-" ) + number;
    }


    /// The pads of \a aNode when it is a list of pads by name, one or an "or" of them
    std::optional<std::vector<wxString>> namedPads( const NODE& aNode )
    {
        const std::vector<NODE> terms = aNode.type == NODE::TYPE::OR ? aNode.children : std::vector<NODE>{ aNode };
        std::set<wxString>      pads;

        for( const NODE& term : terms )
        {
            std::optional<wxString> pad = namedPad( term );

            if( !pad )
                return std::nullopt;

            pads.insert( *pad );
        }

        return std::vector<wxString>( pads.begin(), pads.end() );
    }


    void objectsOf( const NODE& aNode, std::set<wxString>& aObjects )
    {
        if( aNode.type == NODE::TYPE::COMPARE )
            aObjects.insert( aNode.object );

        if( aNode.type == NODE::TYPE::SAME_NETS )
            aObjects.insert( { wxS( "A" ), wxS( "B" ) } );

        for( const NODE& child : aNode.children )
            objectsOf( child, aObjects );
    }


    /// A condition as the terms each of the two objects has to satisfy; Altium, as KiCad, tests both orders of a pair
    struct SIDES
    {
        std::vector<NODE> first;
        std::vector<NODE> second;
        bool              areNetsSame = false;
    };


    std::optional<SIDES> sidesOf( const wxString& aCondition )
    {
        SIDES sides;

        if( aCondition.IsEmpty() )
            return sides;

        std::optional<NODE> tree = CONDITION_READER( aCondition ).Read();

        if( !tree )
            return std::nullopt;

        const std::vector<NODE> terms = tree->type == NODE::TYPE::AND ? tree->children : std::vector<NODE>{ *tree };

        for( const NODE& term : terms )
        {
            std::set<wxString> objects;
            objectsOf( term, objects );

            if( term.type == NODE::TYPE::SAME_NETS )
                sides.areNetsSame = true;
            else if( objects == std::set<wxString>{ wxS( "A" ) } )
                sides.first.push_back( term );
            else if( objects == std::set<wxString>{ wxS( "B" ) } )
                sides.second.push_back( term );
            else
                return std::nullopt;
        }

        // Which object is called A is of no account
        if( sides.first.empty() )
            std::swap( sides.first, sides.second );

        return sides;
    }


    /// Writes the terms of one object as a scope, and collects the pad classes the scopes name
    class SCOPE_WRITER
    {
    public:
        SCOPE_WRITER( const CUSTOM_RULE_CONTEXT& aContext, wxString aRuleName ) :
                m_context( aContext ),
                m_ruleName( std::move( aRuleName ) )
        {
        }

        /// The scope of an object that satisfies every one of \a aTerms; "All" for none, nothing when Altium cannot say it
        std::optional<wxString> Scope( const std::vector<NODE>& aTerms )
        {
            if( aTerms.empty() )
                return wxString( wxS( "All" ) );

            NODE node;
            node.type = NODE::TYPE::AND;
            node.children = aTerms;

            if( aTerms.size() == 1 )
                node = aTerms.front();

            return expression( node );
        }

        const std::vector<CLASS_RECORD>& PadClasses() const { return m_padClasses; }
        const wxString&                  RuleName() const { return m_ruleName; }

    private:
        std::optional<wxString> expression( const NODE& aNode )
        {
            if( std::optional<std::vector<wxString>> pads = namedPads( aNode ) )
                return padClass( *pads );

            switch( aNode.type )
            {
            case NODE::TYPE::COMPARE: return comparison( aNode );

            case NODE::TYPE::NOT:
            {
                std::optional<wxString> inner = expression( aNode.children.front() );

                if( !inner )
                    return std::nullopt;

                const bool isCompound = inner->Contains( wxS( " And " ) ) || inner->Contains( wxS( " Or " ) )
                                        || inner->StartsWith( wxS( "Not " ) );

                return wxS( "Not " ) + ( isCompound ? wxS( "(" ) + *inner + wxS( ")" ) : *inner );
            }

            case NODE::TYPE::AND: return conjunction( aNode.children );
            case NODE::TYPE::OR: return joined( aNode.children, wxS( " Or " ) );
            default: return std::nullopt;
            }
        }

        /// The parts of an "and" or an "or", each said once: the importer names a track for Altium's track and again
        /// for its arc, so that without this a scope would grow with every export and import
        std::optional<wxString> joined( const std::vector<NODE>& aNodes, const wxString& aWord )
        {
            const bool            isOr = aWord == wxS( " Or " );
            std::vector<wxString> parts;

            std::function<bool( const std::vector<NODE>& )> add = [&]( const std::vector<NODE>& aChildren )
            {
                for( const NODE& child : aChildren )
                {
                    if( isOr && child.type == NODE::TYPE::OR && !namedPads( child ) )
                    {
                        if( !add( child.children ) )
                            return false;

                        continue;
                    }

                    std::optional<wxString> part = expression( child );

                    if( !part )
                        return false;

                    if( std::find( parts.begin(), parts.end(), *part ) == parts.end() )
                        parts.push_back( *part );
                }

                return true;
            };

            if( !add( aNodes ) )
                return std::nullopt;

            wxString result;

            for( const wxString& part : parts )
            {
                if( !result.IsEmpty() )
                    result += aWord;

                // "And" binds before "Or", so an "or" that goes into an "and" is put in parentheses.  The text says
                // what it is, not the node it came of: an "and" of one part may be an "or"
                result += !isOr && isAlternative( part ) ? wxS( "(" ) + part + wxS( ")" ) : part;
            }

            return result;
        }

        /// The terms of an "and"; a zone's name, and a pad's reference and number, make one test between them
        std::optional<wxString> conjunction( std::vector<NODE> aTerms )
        {
            auto find = [&]( const wxString& aField )
            {
                return std::find_if( aTerms.begin(), aTerms.end(),
                                     [&]( const NODE& aTerm )
                                     {
                                         return aTerm.type == NODE::TYPE::COMPARE && aTerm.field == aField;
                                     } );
            };

            wxString combined;

            if( auto name = find( wxS( "name" ) ); name != aTerms.end() )
            {
                auto type = find( wxS( "type" ) );

                if( type == aTerms.end() || !type->value.IsSameAs( wxS( "Zone" ), false ) )
                    return std::nullopt;

                std::optional<wxString> quoted = quotedName( name->value );

                if( !quoted )
                    return std::nullopt;

                combined = wxS( "InNamedPolygon(" ) + *quoted + wxS( ")" );
                aTerms.erase( type );
                aTerms.erase( find( wxS( "name" ) ) );
            }
            else if( find( wxS( "padnumber" ) ) != aTerms.end() )
            {
                auto reference = find( wxS( "reference" ) );

                if( reference == aTerms.end() )
                    return std::nullopt;

                NODE pad;
                pad.type = NODE::TYPE::AND;
                pad.children = { *reference, *find( wxS( "padnumber" ) ) };

                std::optional<std::vector<wxString>> pads = namedPads( pad );

                if( !pads )
                    return std::nullopt;

                combined = padClass( *pads );
                aTerms.erase( reference );
                aTerms.erase( find( wxS( "padnumber" ) ) );
            }

            if( aTerms.empty() )
                return combined;

            std::optional<wxString> rest = joined( aTerms, wxS( " And " ) );

            if( !rest || combined.IsEmpty() )
                return rest;

            return combined + wxS( " And " ) + *rest;
        }

        std::optional<wxString> call( const wxString& aFunction, const std::map<wxString, wxString>& aNames,
                                      const wxString& aValue )
        {
            auto found = aNames.find( aValue.Lower() );

            if( found == aNames.end() )
                return std::nullopt;

            std::optional<wxString> name = quotedName( found->second );

            if( !name || hasWildcard( aValue ) )
                return std::nullopt;

            return aFunction + wxS( "(" ) + *name + wxS( ")" );
        }

        /// One test of a property; a name that is not on the board is not written, for it cannot be told what it means
        std::optional<wxString> comparison( const NODE& aNode )
        {
            const wxString& field = aNode.field;
            const wxString& value = aNode.value;

            if( field == wxS( "netname" ) )
                return call( wxS( "InNet" ), m_context.nets, value );

            if( field == wxS( "netclass" ) || field == wxS( "hasnetclass" ) )
                return call( wxS( "InNetClass" ), m_context.netClasses, value );

            if( field == wxS( "componentclass" ) || field == wxS( "hascomponentclass" ) )
                return call( wxS( "InComponentClass" ), m_context.componentClasses, value );

            if( field == wxS( "reference" ) )
            {
                std::optional<wxString> name = quotedName( value );

                if( !name )
                    return std::nullopt;

                return wxS( "InComponent(" ) + *name + wxS( ")" );
            }

            if( field == wxS( "librarylink" ) )
                return footprint( value );

            if( field == wxS( "type" ) )
            {
                static const std::map<wxString, wxString> types = {
                    { wxS( "pad" ), wxS( "IsPad" ) },
                    { wxS( "via" ), wxS( "IsVia" ) },
                    { wxS( "zone" ), wxS( "InPolygon" ) },
                    { wxS( "text" ), wxS( "IsText" ) },
                    { wxS( "footprint" ), wxS( "IsComponent" ) },
                    { wxS( "track" ), wxS( "(IsTrack Or IsArc)" ) },
                };

                auto found = types.find( value.Lower() );
                return found == types.end() ? std::nullopt : std::optional<wxString>( found->second );
            }

            if( field == wxS( "layer" ) )
                return call( wxS( "OnLayer" ), m_context.copperLayers, value );

            if( field == wxS( "padtype" ) && value.IsSameAs( wxS( "NPTH, mechanical" ), false ) )
                return wxString( wxS( "(PadIsPlated = 'False')" ) );

            return std::nullopt;
        }

        /// "*:name", or "library:name" when no other library has a footprint of the name on the board: Altium's
        /// HasFootprint() looks at the name alone, which is what the file's footprints are called
        std::optional<wxString> footprint( const wxString& aLibraryLink )
        {
            const wxString library = aLibraryLink.BeforeFirst( ':' );
            const wxString name = aLibraryLink.AfterFirst( ':' );
            auto           found = m_context.footprints.find( name.Lower() );

            if( !aLibraryLink.Contains( wxS( ":" ) ) || found == m_context.footprints.end() || hasWildcard( name ) )
                return std::nullopt;

            if( library != wxS( "*" ) )
            {
                const std::set<wxString>& libraries = found->second.libraries;

                if( libraries.size() != 1 || !libraries.begin()->IsSameAs( library, false ) )
                    return std::nullopt;
            }

            std::optional<wxString> quoted = quotedName( found->second.name );

            if( !quoted )
                return std::nullopt;

            return wxS( "HasFootprint(" ) + *quoted + wxS( ")" );
        }

        /// The same pads make one class, whichever side names them
        wxString padClass( const std::vector<wxString>& aPads )
        {
            for( const CLASS_RECORD& existing : m_padClasses )
            {
                if( existing.members == aPads )
                    return wxS( "InPadClass(" ) + *quotedName( existing.name ) + wxS( ")" );
            }

            // A stand-in which says the members: the record that is written gives the class its name
            CLASS_RECORD record;
            record.name = wxS( "\x01" );

            for( const wxString& pad : aPads )
                record.name += pad + wxS( "," );

            record.kind = 3;
            record.members = aPads;
            m_padClasses.push_back( record );

            return wxS( "InPadClass(" ) + *quotedName( record.name ) + wxS( ")" );
        }

        const CUSTOM_RULE_CONTEXT& m_context;

        wxString                  m_ruleName;
        std::vector<CLASS_RECORD> m_padClasses;
    };


    std::string utf8( const wxString& aText )
    {
        return std::string( aText.utf8_str() );
    }


    /// The sides of a rule's condition, or nothing when it cannot be read
    std::optional<SIDES> sidesOf( const DRC_RULE& aRule )
    {
        return sidesOf( aRule.m_Condition ? aRule.m_Condition->GetExpression() : wxString() );
    }


    /// Removes the test that the first object is a via, which a via rule needs not say; true when there was one
    bool takeViaTest( SIDES& aSides )
    {
        auto found = std::find_if( aSides.first.begin(), aSides.first.end(),
                                   []( const NODE& aTerm )
                                   {
                                       return aTerm.type == NODE::TYPE::COMPARE && aTerm.field == wxS( "type" )
                                              && aTerm.value.IsSameAs( wxS( "Via" ), false );
                                   } );

        if( found == aSides.first.end() )
            return false;

        aSides.first.erase( found );

        if( aSides.first.empty() )
            std::swap( aSides.first, aSides.second );

        return true;
    }


    /// Whether \a aNode is "on a silkscreen", as the importer writes it
    bool isOnSilk( const std::vector<NODE>& aTerms )
    {
        if( aTerms.size() != 1 || aTerms.front().type != NODE::TYPE::OR || aTerms.front().children.size() != 2 )
            return false;

        std::set<wxString> layers;

        for( const NODE& term : aTerms.front().children )
        {
            if( term.type != NODE::TYPE::COMPARE || term.field != wxS( "layer" ) )
                return false;

            layers.insert( term.value.Lower() );
        }

        return layers == std::set<wxString>{ wxS( "b.silks" ), wxS( "f.silks" ) };
    }


    bool isPadTest( const std::vector<NODE>& aTerms )
    {
        return aTerms.size() == 1 && aTerms.front().type == NODE::TYPE::COMPARE && aTerms.front().field == wxS( "type" )
               && aTerms.front().value.IsSameAs( wxS( "Pad" ), false );
    }


    /// Whether the terms can only be true of a zone, which is the second object of a polygon connect rule
    bool isOfZones( const std::vector<NODE>& aTerms )
    {
        return std::any_of( aTerms.begin(), aTerms.end(),
                            []( const NODE& aTerm )
                            {
                                return aTerm.type == NODE::TYPE::COMPARE && aTerm.field == wxS( "type" )
                                       && aTerm.value.IsSameAs( wxS( "Zone" ), false );
                            } );
    }


    bool namesLayers( const std::vector<NODE>& aTerms )
    {
        return std::any_of( aTerms.begin(), aTerms.end(),
                            []( const NODE& aTerm )
                            {
                                return ( aTerm.type == NODE::TYPE::COMPARE && aTerm.field == wxS( "layer" ) )
                                       || namesLayers( aTerm.children );
                            } );
    }


    /// The terms of an "or", with those of the "or"s inside it
    void alternatives( const NODE& aNode, std::vector<const NODE*>& aTerms )
    {
        if( aNode.type != NODE::TYPE::OR )
        {
            aTerms.push_back( &aNode );
            return;
        }

        for( const NODE& child : aNode.children )
            alternatives( child, aTerms );
    }


    /// The values \a aNode allows of \a aField, when it is that test or an "or" of such tests; empty otherwise
    std::set<wxString> valuesOf( const NODE& aNode, const wxString& aField )
    {
        std::vector<const NODE*> terms;
        std::set<wxString>       values;
        alternatives( aNode, terms );

        for( const NODE* term : terms )
        {
            if( term->type != NODE::TYPE::COMPARE || term->field != aField )
                return {};

            values.insert( term->value.Lower() );
        }

        return values;
    }


    /**
     * True when \a aTerms name the copper as the importer names the scope of the board outline clearance this writer
     * gives the board: pads, vias, and the tracks and zones on every copper layer.
     */
    bool isWholeCopper( const std::vector<NODE>& aTerms, const std::map<wxString, wxString>& aCopperLayers )
    {
        if( aTerms.size() != 1 )
            return false;

        std::set<wxString> allLayers;

        for( const auto& [name, written] : aCopperLayers )
            allLayers.insert( written );

        std::vector<const NODE*> terms;
        std::set<wxString>       objects;
        std::set<wxString>       layers;
        alternatives( aTerms.front(), terms );

        for( const NODE* term : terms )
        {
            if( term->type == NODE::TYPE::COMPARE && term->field == wxS( "type" ) )
            {
                if( !term->value.IsSameAs( wxS( "Pad" ), false ) && !term->value.IsSameAs( wxS( "Via" ), false ) )
                    return false;

                objects.insert( term->value.Lower() );
                continue;
            }

            if( term->type != NODE::TYPE::AND || term->children.size() != 2 )
                return false;

            const std::set<wxString> types = valuesOf( term->children[0], wxS( "type" ) );

            if( types != std::set<wxString>{ wxS( "track" ), wxS( "zone" ) } )
                return false;

            for( const wxString& layer : valuesOf( term->children[1], wxS( "layer" ) ) )
            {
                auto found = aCopperLayers.find( layer );

                if( found == aCopperLayers.end() )
                    return false;

                layers.insert( found->second );
            }

            objects.insert( types.begin(), types.end() );
        }

        return objects.size() == 4 && layers == allLayers;
    }


    bool hasConstraint( const DRC_RULE& aRule, DRC_CONSTRAINT_T aType )
    {
        return std::any_of( aRule.m_Constraints.begin(), aRule.m_Constraints.end(),
                            [&]( const DRC_CONSTRAINT& aConstraint )
                            {
                                return aConstraint.m_Type == aType;
                            } );
    }


    bool isWrittenAsRule( const DRC_RULE& aRule )
    {
        return aRule.m_Severity != RPT_SEVERITY_IGNORE && aRule.m_Severity != RPT_SEVERITY_EXCLUSION
               && aRule.m_LayerCondition == LSET::AllLayersMask();
    }


    /// Makes the records of one rule's constraints, the rules in the order of their priority
    class RULE_TRANSLATOR
    {
    public:
        RULE_TRANSLATOR( const CUSTOM_RULE_CONTEXT& aContext, std::vector<const DRC_RULE*> aRules,
                         CUSTOM_RULES& aResult ) :
                m_context( aContext ),
                m_rules( std::move( aRules ) ),
                m_result( aResult )
        {
            pairHoleSizes();
        }

        void TranslateAll()
        {
            for( m_index = 0; m_index < m_rules.size(); m_index++ )
            {
                const DRC_RULE&           rule = *m_rules[m_index];
                std::set<ALTIUM_PCB_LOSS> lost;

                if( rule.m_Severity == RPT_SEVERITY_IGNORE || rule.m_Severity == RPT_SEVERITY_EXCLUSION )
                {
                    lost.insert( ALTIUM_PCB_LOSS::CUSTOM_RULE_IGNORED );
                }
                else if( rule.m_LayerCondition != LSET::AllLayersMask() )
                {
                    lost.insert( ALTIUM_PCB_LOSS::CUSTOM_RULE_ON_LAYERS );
                }
                else
                {
                    for( const DRC_CONSTRAINT& constraint : rule.m_Constraints )
                    {
                        if( std::optional<ALTIUM_PCB_LOSS> loss = translate( rule, constraint ) )
                            lost.insert( *loss );
                    }
                }

                for( ALTIUM_PCB_LOSS loss : lost )
                    m_result.losses[AltiumPcbLossText( loss ) + wxS( ": " ) + rule.m_Name]++;
            }
        }

    private:
        using LOSS = std::optional<ALTIUM_PCB_LOSS>;

        /// The hole size rules of vias that a via diameter rule of the same vias takes into its own record.  Only a
        /// record which is written takes one: any other hole size rule is written, or named, by itself
        void pairHoleSizes()
        {
            for( size_t i = 0; i < m_rules.size(); i++ )
            {
                const DRC_RULE& rule = *m_rules[i];

                if( !isWrittenAsRule( rule ) || !hasConstraint( rule, HOLE_SIZE_CONSTRAINT ) )
                    continue;

                std::optional<SIDES> sides = sidesOf( rule );

                if( !sides || sides->areNetsSame || !takeViaTest( *sides ) || !sides->second.empty() )
                    continue;

                SCOPE_WRITER            writer( m_context, rule.m_Name );
                std::optional<wxString> scope = writer.Scope( sides->first );

                if( !scope )
                    continue;

                for( const DRC_CONSTRAINT& constraint : rule.m_Constraints )
                {
                    if( constraint.m_Type == HOLE_SIZE_CONSTRAINT
                        && !isLimitLeftToAnother( i, HOLE_SIZE_CONSTRAINT, constraint.GetValue() ) )
                    {
                        m_viaHoles.emplace( *scope, std::make_pair( &rule, constraint.GetValue() ) );
                    }
                }
            }

            for( size_t i = 0; i < m_rules.size(); i++ )
            {
                const DRC_RULE& rule = *m_rules[i];

                if( !isWrittenAsRule( rule ) )
                    continue;

                for( const DRC_CONSTRAINT& constraint : rule.m_Constraints )
                {
                    if( constraint.m_Type != VIA_DIAMETER_CONSTRAINT )
                        continue;

                    std::optional<SIDES> sides = sidesOf( rule );

                    if( !sides || sides->areNetsSame )
                        continue;

                    takeViaTest( *sides );

                    SCOPE_WRITER            writer( m_context, rule.m_Name );
                    std::optional<wxString> scope = writer.Scope( sides->first );

                    if( !scope || !sides->second.empty()
                        || isLimitLeftToAnother( i, VIA_DIAMETER_CONSTRAINT, constraint.GetValue() ) )
                    {
                        continue;
                    }

                    if( auto found = m_viaHoles.find( *scope ); found != m_viaHoles.end() )
                        m_takenHoles.insert( found->second.first );
                }
            }
        }

        /// Whether a rule of lower priority sets a limit of \a aType that \a aValue lacks: DRC would take each limit from
        /// the rule that last sets it, and an Altium rule sets them all
        bool isLimitLeftToAnother( size_t aIndex, DRC_CONSTRAINT_T aType, const MINOPTMAX<int>& aValue ) const
        {
            for( size_t i = aIndex + 1; i < m_rules.size(); i++ )
            {
                for( const DRC_CONSTRAINT& other : m_rules[i]->m_Constraints )
                {
                    if( other.m_Type == aType
                        && ( ( other.GetValue().HasMin() && !aValue.HasMin() )
                             || ( other.GetValue().HasMax() && !aValue.HasMax() ) ) )
                    {
                        return true;
                    }
                }
            }

            return false;
        }

        LOSS translate( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint )
        {
            const DRC_CONSTRAINT_T type = aConstraint.m_Type;

            // Written with the zone connection, or with the via diameter
            if( ( type == THERMAL_RELIEF_GAP_CONSTRAINT || type == THERMAL_SPOKE_WIDTH_CONSTRAINT )
                && hasConstraint( aRule, ZONE_CONNECTION_CONSTRAINT ) )
            {
                return std::nullopt;
            }

            if( type == HOLE_SIZE_CONSTRAINT && m_takenHoles.count( &aRule ) )
                return std::nullopt;

            std::optional<SIDES> sides = sidesOf( aRule );

            if( !sides )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            // A clearance is never asked of two objects of one net, so only a physical one can name them
            if( sides->areNetsSame && type != PHYSICAL_CLEARANCE_CONSTRAINT )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            switch( type )
            {
            case CLEARANCE_CONSTRAINT:
            case PHYSICAL_CLEARANCE_CONSTRAINT: return clearance( aRule, aConstraint, *sides );
            case TRACK_WIDTH_CONSTRAINT: return trackWidth( aRule, aConstraint, *sides );
            case VIA_DIAMETER_CONSTRAINT: return viaSize( aRule, aConstraint, *sides );
            case HOLE_SIZE_CONSTRAINT: return holeSize( aRule, aConstraint, *sides );
            case HOLE_TO_HOLE_CONSTRAINT: return pairGap( aRule, aConstraint, *sides, "HoleToHoleClearance" );
            case ANNULAR_WIDTH_CONSTRAINT: return annularRing( aRule, aConstraint, *sides );
            case COURTYARD_CLEARANCE_CONSTRAINT: return courtyard( aRule, aConstraint, *sides );
            case EDGE_CLEARANCE_CONSTRAINT: return pairGap( aRule, aConstraint, *sides, "BoardOutlineClearance" );
            case SILK_CLEARANCE_CONSTRAINT: return silkClearance( aRule, aConstraint, *sides );
            case ZONE_CONNECTION_CONSTRAINT: return polygonConnect( aRule, aConstraint, std::move( *sides ) );

            case SOLDER_MASK_EXPANSION_CONSTRAINT:
                return value( aRule, aConstraint, *sides, "SolderMaskExpansion", "|EXPANSION=", "|ISTENTINGTOP=FALSE" );

            case SOLDER_PASTE_ABS_MARGIN_CONSTRAINT:
                return value( aRule, aConstraint, *sides, "PasteMaskExpansion", "|EXPANSION=", "" );

            case SOLDER_MASK_SLIVER_CONSTRAINT:
                return value( aRule, aConstraint, *sides, "MinimumSolderMaskSliver", "|MINSOLDERMASKWIDTH=", "" );
            default: return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONSTRAINT;
            }
        }

        /// The scopes of the two objects, when Altium can say both
        std::optional<std::pair<wxString, wxString>> scopes( SCOPE_WRITER& aWriter, const SIDES& aSides )
        {
            std::optional<wxString> first = aWriter.Scope( aSides.first );
            std::optional<wxString> second = aWriter.Scope( aSides.second );

            if( !first || !second )
                return std::nullopt;

            return std::make_pair( *first, *second );
        }

        LOSS clearance( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides )
        {
            const bool   isPhysical = aConstraint.m_Type == PHYSICAL_CLEARANCE_CONSTRAINT;
            SCOPE_WRITER writer( m_context, aRule.m_Name );
            auto         scope = scopes( writer, aSides );

            if( !scope )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( !aConstraint.GetValue().HasMin() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            const int minimum = aConstraint.GetValue().Min();

            // A negative clearance is how a short circuit is allowed; Altium keeps the allowance apart from clearance, so
            // one that a clearance rule of higher priority overrides here cannot be written
            if( minimum < 0 && !isPhysical )
            {
                if( m_isClearanceAbove )
                    return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

                add( writer, "ShortCircuit", scope->first, scope->second, "|ALLOWED=TRUE", "DifferentNets" );
                return std::nullopt;
            }

            std::string netScope = "DifferentNets";
            int         gap = std::max( minimum, 0 );

            if( isPhysical )
            {
                if( aSides.areNetsSame )
                    netScope = "SameNet";
                else if( std::optional<std::string> scopeOfPairs = netScopeOfPhysical( gap ) )
                    netScope = *scopeOfPairs;
                else
                    return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;
            }
            else
            {
                m_isClearanceAbove = true;
            }

            add( writer, "Clearance", scope->first, scope->second,
                 "|GAP=" + milText( gap ) + "|GENERICCLEARANCE=" + milText( gap )
                         + "|IGNOREPADTOPADCLEARANCEINFOOTPRINT=FALSE|OBJECTCLEARANCES=",
                 netScope );
            return std::nullopt;
        }

        /**
         * Altium takes one clearance for a pair, the one of highest priority; DRC the larger of the clearance and the
         * physical clearance.  A physical clearance is written for every pair when every clearance Altium tries before
         * it is as large and every one it would hide is no larger, and for the pairs of one net alone when no clearance
         * is smaller, so that the clearance holds every other pair to more.
         */
        std::optional<std::string> netScopeOfPhysical( int aGap ) const
        {
            bool isForAll = true;
            bool isForOneNet = true;

            auto weigh = [&]( int aClearance, bool aIsAbove, bool aIsBelow )
            {
                if( ( aIsAbove && aClearance < aGap ) || ( aIsBelow && aClearance > aGap ) )
                    isForAll = false;

                if( aClearance < aGap )
                    isForOneNet = false;
            };

            for( size_t i = 0; i < m_rules.size(); i++ )
            {
                for( const DRC_CONSTRAINT& other : m_rules[i]->m_Constraints )
                {
                    // A negative clearance allows a short circuit, which Altium keeps apart
                    if( other.m_Type == CLEARANCE_CONSTRAINT && other.GetValue().HasMin()
                        && other.GetValue().Min() >= 0 )
                        weigh( other.GetValue().Min(), i <= m_index, i >= m_index );
                }
            }

            for( int clearanceValue : m_context.otherClearances )
                weigh( clearanceValue, false, true );

            if( isForAll )
                return "AnyNet";

            if( isForOneNet )
                return "SameNet";

            return std::nullopt;
        }

        LOSS trackWidth( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides )
        {
            const MINOPTMAX<int>& value = aConstraint.GetValue();
            SCOPE_WRITER          writer( m_context, aRule.m_Name );
            auto                  scope = scopes( writer, aSides );

            if( !scope || !aSides.second.empty() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( isLimitLeftToAnother( m_index, TRACK_WIDTH_CONSTRAINT, value ) )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            const int minimum = value.HasMin() ? value.Min() : m_context.trackMinimum;
            const int maximum = value.HasMax() ? value.Max() : NO_LIMIT;
            const int preferred = value.HasOpt()
                                          ? value.Opt()
                                          : std::clamp( m_context.trackWidth, minimum, std::max( minimum, maximum ) );

            add( writer, "Width", scope->first, scope->second,
                 "|MAXLIMIT=" + milText( maximum ) + "|MINLIMIT=" + minimumWidthText( minimum )
                         + "|PREFEREDWIDTH=" + milText( preferred ),
                 "AnyNet" );
            return std::nullopt;
        }

        /// A via diameter rule, with the hole sizes the rules give the same vias
        LOSS viaSize( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, SIDES aSides )
        {
            const MINOPTMAX<int>& value = aConstraint.GetValue();
            takeViaTest( aSides );

            SCOPE_WRITER writer( m_context, aRule.m_Name );
            auto         scope = scopes( writer, aSides );

            if( !scope || !aSides.second.empty() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( isLimitLeftToAnother( m_index, VIA_DIAMETER_CONSTRAINT, value ) )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            MINOPTMAX<int> hole;

            if( auto found = m_viaHoles.find( scope->first ); found != m_viaHoles.end() )
                hole = found->second.second;

            const int minimum = value.HasMin() ? value.Min() : m_context.viaMinimum;
            const int maximum = value.HasMax() ? value.Max() : NO_LIMIT;
            const int preferred = value.HasOpt()
                                          ? value.Opt()
                                          : std::clamp( m_context.viaDiameter, minimum, std::max( minimum, maximum ) );
            const int holeMinimum = hole.HasMin() ? hole.Min() : m_context.drillMinimum;
            const int holeMaximum = hole.HasMax() ? hole.Max() : NO_LIMIT;
            const int holePreferred =
                    hole.HasOpt() ? hole.Opt()
                                  : std::clamp( m_context.viaDrill, holeMinimum, std::max( holeMinimum, holeMaximum ) );

            add( writer, "RoutingVias", scope->first, scope->second,
                 "|HOLEWIDTH=" + milText( holePreferred ) + "|WIDTH=" + milText( preferred )
                         + "|VIASTYLE=Through Hole|MINHOLEWIDTH=" + milText( holeMinimum )
                         + "|MINWIDTH=" + milText( minimum ) + "|MAXHOLEWIDTH=" + milText( holeMaximum )
                         + "|MAXWIDTH=" + milText( maximum ),
                 "AnyNet" );
            return std::nullopt;
        }

        LOSS holeSize( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides )
        {
            const MINOPTMAX<int>& value = aConstraint.GetValue();
            SCOPE_WRITER          writer( m_context, aRule.m_Name );
            auto                  scope = scopes( writer, aSides );

            if( !scope || !aSides.second.empty() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( isLimitLeftToAnother( m_index, HOLE_SIZE_CONSTRAINT, value ) )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            add( writer, "HoleSize", scope->first, scope->second,
                 "|ABSOLUTEVALUES=TRUE|MAXLIMIT=" + milText( value.HasMax() ? value.Max() : NO_LIMIT )
                         + "|MINLIMIT=" + milText( value.HasMin() ? value.Min() : m_context.drillMinimum )
                         + "|MAXPERCENT=80.000|MINPERCENT=20.000",
                 "AnyNet" );
            return std::nullopt;
        }

        /// A rule of a single smallest distance between two objects
        LOSS pairGap( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides,
                      const std::string& aKind )
        {
            SCOPE_WRITER writer( m_context, aRule.m_Name );
            auto         scope = scopes( writer, aSides );

            if( !scope )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( !aConstraint.GetValue().HasMin() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            const int gap = aConstraint.GetValue().Min();

            if( aKind == "HoleToHoleClearance" )
            {
                add( writer, aKind, scope->first, scope->second,
                     "|GAP=" + milText( gap ) + "|ALLOWSTACKEDMICROVIAS=TRUE", "AnyNet" );
            }
            else if( aKind == "BoardOutlineClearance" )
            {
                // DRC measures the copper only, and Altium everything a scope takes in.  A rule the importer made of one
                // of Altium's keeps the scope Altium gave it, and a condition which names layers says what it is for
                if( isWholeCopper( aSides.first, m_context.copperLayers ) && aSides.second.empty() )
                {
                    // The general rule as an import gives it back: written as itself, so that it stays one rule
                    scope->first = wxString::FromUTF8( m_context.copperScope );
                }
                else if( !aRule.m_Name.StartsWith( wxS( "Altium BoardOutline " ) ) && !namesLayers( aSides.first )
                         && !namesLayers( aSides.second ) )
                {
                    const wxString copper = wxString::FromUTF8( m_context.copperScope );

                    if( scope->first == wxS( "All" ) )
                        scope->first = copper;
                    else if( scope->first.Contains( wxS( " Or " ) ) )
                        scope->first = wxS( "(" ) + scope->first + wxS( ") And " ) + copper;
                    else
                        scope->first += wxS( " And " ) + copper;
                }

                add( writer, aKind, scope->first, scope->second, outlineClearanceProperties( gap ), "DifferentNets" );
            }
            else
            {
                // DRC asks no ring of an unplated hole.  A rule the importer made of one of Altium's keeps its scope
                if( scope->first == wxS( "All" ) && !aRule.m_Name.StartsWith( wxS( "Altium AnnularRing " ) ) )
                    scope->first = wxString::FromUTF8( PLATED_SCOPE );

                add( writer, aKind, scope->first, scope->second, "|MINIMUMRING=" + milText( gap ), "AnyNet" );
            }

            return std::nullopt;
        }

        LOSS courtyard( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides )
        {
            SCOPE_WRITER writer( m_context, aRule.m_Name );
            auto         scope = scopes( writer, aSides );

            if( !scope )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( !aConstraint.GetValue().HasMin() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            const int         minimum = aConstraint.GetValue().Min();
            const std::string gap = minimum == 0 ? TOUCHING_COURTYARD_GAP : milText( minimum );

            add( writer, "ComponentClearance", scope->first, scope->second,
                 "|GAP=" + gap + "|COLLISIONCHECKMODE=3|VERTICALGAP=" + gap + "|SHOWDISTANCES=FALSE", "AnyNet" );
            return std::nullopt;
        }

        /// A rule of a single value of one object
        LOSS value( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides,
                    const std::string& aKind, const std::string& aKey, const std::string& aRest )
        {
            const MINOPTMAX<int>& values = aConstraint.GetValue();
            SCOPE_WRITER          writer( m_context, aRule.m_Name );
            auto                  scope = scopes( writer, aSides );

            if( !scope || !aSides.second.empty() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( !values.HasOpt() && !values.HasMin() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            add( writer, aKind, scope->first, scope->second,
                 aKey + milText( values.HasOpt() ? values.Opt() : values.Min() ) + aRest, "AnyNet" );
            return std::nullopt;
        }

        /// Altium has silk clearances of silk to silk and of silk to a mask opening, and each of the two is what the
        /// importer writes a rule of its conditions for
        LOSS silkClearance( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides )
        {
            const bool isSilkToSilk = isOnSilk( aSides.first ) && isOnSilk( aSides.second );
            const bool isSilkToPad = isOnSilk( aSides.first ) && isPadTest( aSides.second );

            if( !isSilkToSilk && !isSilkToPad )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            if( !aConstraint.GetValue().HasMin() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            const std::string  gap = milText( aConstraint.GetValue().Min() );
            const SCOPE_WRITER writer( m_context, aRule.m_Name );

            if( isSilkToSilk )
                add( writer, "SilkToSilkClearance", wxS( "All" ), wxS( "All" ), "|SILKTOSILKCLEARANCE=" + gap,
                     "AnyNet" );
            else
                add( writer, "SilkToSolderMaskClearance", wxS( "IsPad" ), wxS( "All" ),
                     "|MINSILKSCREENTOMASKGAP=" + gap + "|CLEARANCETOEXPOSEDCOPPER=TRUE", "AnyNet" );

            return std::nullopt;
        }

        LOSS annularRing( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, const SIDES& aSides )
        {
            // Altium holds a smallest ring and no largest
            if( aConstraint.GetValue().HasMax() || !aSides.second.empty() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;

            return pairGap( aRule, aConstraint, aSides, "MinimumAnnularRing" );
        }

        /// A polygon connect rule, with the thermal relief gap and spoke width of the same custom rule
        LOSS polygonConnect( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint, SIDES aSides )
        {
            std::string style;

            switch( aConstraint.m_ZoneConnection )
            {
            case ZONE_CONNECTION::FULL: style = "Direct"; break;
            case ZONE_CONNECTION::THERMAL: style = "Relief"; break;
            case ZONE_CONNECTION::NONE: style = "NoConnect"; break;
            default: return ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE;
            }

            // The first object of a polygon connect rule is the pad or via and the second the polygon
            if( isOfZones( aSides.first ) && !isOfZones( aSides.second ) )
                std::swap( aSides.first, aSides.second );

            int gap = m_context.thermalGap;
            int spoke = m_context.spokeWidth;

            for( const DRC_CONSTRAINT& other : aRule.m_Constraints )
            {
                const MINOPTMAX<int>& values = other.GetValue();

                if( other.m_Type == THERMAL_RELIEF_GAP_CONSTRAINT && values.HasMin() )
                    gap = values.Min();

                if( other.m_Type == THERMAL_SPOKE_WIDTH_CONSTRAINT && ( values.HasOpt() || values.HasMin() ) )
                    spoke = values.HasOpt() ? values.Opt() : values.Min();
            }

            SCOPE_WRITER writer( m_context, aRule.m_Name );
            auto         scope = scopes( writer, aSides );

            if( !scope )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            add( writer, "PolygonConnect", scope->first, scope->second,
                 "|CONNECTSTYLE=" + style + "|RELIEFCONDUCTORWIDTH=" + milText( spoke )
                         + "|RELIEFENTRIES=4|POLYGONRELIEFANGLE=90 Angle|AIRGAPWIDTH=" + milText( gap ),
                 "AnyNet" );
            return std::nullopt;
        }

        /// The name of the class of \a aMembers: the one those pads already make, or else one after the rule which no
        /// other class of the board has
        wxString padClassName( const std::vector<wxString>& aMembers, const wxString& aRuleName )
        {
            for( const CLASS_RECORD& existing : m_result.padClasses )
            {
                if( existing.members == aMembers )
                    return existing.name;
            }

            wxString base = aRuleName;

            base.StartsWith( wxS( "Altium Clearance " ), &base );
            base.Replace( wxS( "|" ), wxS( "_" ) );
            base.Replace( wxS( "*" ), wxS( "_" ) );
            base.Replace( wxS( "?" ), wxS( "_" ) );
            base += wxS( " pads" );

            auto isTaken = [&]( const wxString& aName )
            {
                return m_context.netClasses.count( aName.Lower() ) || m_context.componentClasses.count( aName.Lower() )
                       || std::any_of( m_result.padClasses.begin(), m_result.padClasses.end(),
                                       [&]( const CLASS_RECORD& aOther )
                                       {
                                           return aOther.name.IsSameAs( aName, false );
                                       } );
            };

            wxString name = base;

            for( int number = 2; isTaken( name ); number++ )
                name = base + wxString::Format( wxS( " %d" ), number );

            return name;
        }

        void add( const SCOPE_WRITER& aWriter, const std::string& aKind, wxString aScope1, wxString aScope2,
                  const std::string& aExtra, const std::string& aNetScope )
        {
            for( CLASS_RECORD padClass : aWriter.PadClasses() )
            {
                const wxString standIn = *quotedName( padClass.name );
                const wxString name = padClassName( padClass.members, aWriter.RuleName() );

                aScope1.Replace( standIn, *quotedName( name ) );
                aScope2.Replace( standIn, *quotedName( name ) );

                padClass.name = name;

                const bool isKnown = std::any_of( m_result.padClasses.begin(), m_result.padClasses.end(),
                                                  [&]( const CLASS_RECORD& aOther )
                                                  {
                                                      return aOther.name == name;
                                                  } );

                if( !isKnown )
                    m_result.padClasses.push_back( padClass );
            }

            m_result.records.push_back( { aKind, utf8( aScope1 ), utf8( aScope2 ), aExtra, aNetScope } );
        }

        const CUSTOM_RULE_CONTEXT&   m_context;
        std::vector<const DRC_RULE*> m_rules; ///< highest priority first
        CUSTOM_RULES&                m_result;
        size_t                       m_index = 0;
        bool                         m_isClearanceAbove = false; ///< a clearance rule of higher priority was written

        std::map<wxString, std::pair<const DRC_RULE*, MINOPTMAX<int>>> m_viaHoles;
        std::set<const DRC_RULE*>                                      m_takenHoles;
    };


    /**
     * The rules of the board's rules file, read as DRC_ENGINE reads them: text variables expanded.  DRC uses none of a file
     * it cannot parse, and then nothing is returned.
     */
    std::optional<std::vector<std::shared_ptr<DRC_RULE>>> readRules( const BOARD& aBoard )
    {
        std::vector<std::shared_ptr<DRC_RULE>> rules;
        if( aBoard.GetFileName().IsEmpty() )
            return rules;

        wxString path = aBoard.GetDesignRulesPath();

        // A board with no project has its rules beside it
        if( path.IsEmpty() )
        {
            wxFileName beside( aBoard.GetFileName() );
            beside.SetExt( wxS( "kicad_dru" ) );
            path = beside.GetFullPath();
        }

        if( !wxFileName::FileExists( path ) )
            return rules;

        FILE* file = wxFopen( path, wxS( "rt" ) );

        if( !file )
            return std::nullopt;

        try
        {
            FILE_LINE_READER lines( file, path ); // closes the file
            wxString         text;

            std::function<bool( wxString* )> resolver = [&]( wxString* aToken ) -> bool
            {
                return !IsComponentClassSelector( *aToken ) && aBoard.ResolveTextVar( aToken, 0 );
            };

            while( char* line = lines.ReadLine() )
            {
                wxString read = aBoard.ConvertCrossReferencesToKIIDs( DrcRulesLine( line ) );
                text << ExpandTextVars( read, &resolver, INTERNAL ) << '\n';
            }

            DRC_RULES_PARSER( text, path ).Parse( rules, nullptr );
        }
        catch( const IO_ERROR& )
        {
            return std::nullopt;
        }

        return rules;
    }

} // namespace


CUSTOM_RULES customRules( const BOARD& aBoard, const CUSTOM_RULE_CONTEXT& aContext )
{
    CUSTOM_RULES result;

    std::optional<std::vector<std::shared_ptr<DRC_RULE>>> rules = readRules( aBoard );

    if( !rules )
    {
        result.losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULES_UNREADABLE )]++;
        return result;
    }

    std::vector<const DRC_RULE*> byPriority;

    for( auto it = rules->rbegin(); it != rules->rend(); ++it )
    {
        // DRC ignores a rule it rejects, and so does the file; it is named, for DRC does not say it there
        if( ( *it )->IsRejected() )
            result.losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULE_REJECTED ) + wxS( ": " ) + ( *it )->m_Name]++;
        else
            byPriority.push_back( it->get() );
    }

    RULE_TRANSLATOR( aContext, std::move( byPriority ), result ).TranslateAll();

    return result;
}

} // namespace ALTIUM_PCB_WRITING
