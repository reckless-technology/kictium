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
            COMPARE,   ///< a property of A or of B with a value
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

            if( pair == wxS( "&&" ) || pair == wxS( "||" ) || pair == wxS( "==" ) )
            {
                m_token = pair;
                m_position += 2;
                return;
            }

            if( first == '(' || first == ')' || first == '!' )
            {
                m_token = wxString( first );
                m_position++;

                // "!=" is not read
                m_failed = m_failed || ( first == '!' && m_position < m_text.length() && m_text[m_position] == '=' );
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

            if( !property( node.object, node.field ) || !take( wxS( "==" ) ) )
            {
                m_failed = true;
                return node;
            }

            node.type = NODE::TYPE::COMPARE;

            if( m_isString )
            {
                node.value = m_token;
                next();
                return node;
            }

            wxString other, otherField;

            if( property( other, otherField ) && node.field == wxS( "netname" ) && otherField == node.field
                && other != node.object )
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
        explicit SCOPE_WRITER( wxString aRuleName ) :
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

    private:
        std::optional<wxString> expression( const NODE& aNode )
        {
            if( std::optional<std::vector<wxString>> pads = namedPads( aNode ) )
                return padClass( *pads );

            if( aNode.type == NODE::TYPE::COMPARE )
                return comparison( aNode );

            return std::nullopt;
        }

        std::optional<wxString> comparison( const NODE& aNode )
        {
            std::optional<wxString> name = quotedName( aNode.value );

            if( name && aNode.field == wxS( "reference" ) )
                return wxS( "InComponent(" ) + *name + wxS( ")" );

            return std::nullopt;
        }

        /// The same pads make one class, whichever side names them
        wxString padClass( const std::vector<wxString>& aPads )
        {
            for( const CLASS_RECORD& existing : m_padClasses )
            {
                if( existing.members == aPads )
                    return wxS( "InPadClass(" ) + *quotedName( existing.name ) + wxS( ")" );
            }

            wxString base = m_ruleName;

            base.StartsWith( wxS( "Altium Clearance " ), &base );
            base.Replace( wxS( "|" ), wxS( "_" ) );
            base.Replace( wxS( "*" ), wxS( "_" ) );
            base.Replace( wxS( "?" ), wxS( "_" ) );
            base += wxS( " pads" );

            CLASS_RECORD record;
            record.name =
                    m_padClasses.empty() ? base : base + wxString::Format( wxS( " %zu" ), m_padClasses.size() + 1 );
            record.kind = 3;
            record.members = aPads;
            m_padClasses.push_back( record );

            return wxS( "InPadClass(" ) + *quotedName( record.name ) + wxS( ")" );
        }

        wxString                  m_ruleName;
        std::vector<CLASS_RECORD> m_padClasses;
    };


    std::string utf8( const wxString& aText )
    {
        return std::string( aText.utf8_str() );
    }


    /// Makes the records of one rule's constraints
    class RULE_TRANSLATOR
    {
    public:
        explicit RULE_TRANSLATOR( CUSTOM_RULES& aResult ) :
                m_result( aResult )
        {
        }

        void Translate( const DRC_RULE& aRule )
        {
            std::set<ALTIUM_PCB_LOSS> lost;

            for( const DRC_CONSTRAINT& constraint : aRule.m_Constraints )
            {
                if( std::optional<ALTIUM_PCB_LOSS> loss = translate( aRule, constraint ) )
                    lost.insert( *loss );
            }

            for( ALTIUM_PCB_LOSS loss : lost )
                m_result.losses[AltiumPcbLossText( loss ) + wxS( ": " ) + aRule.m_Name]++;
        }

    private:
        std::optional<ALTIUM_PCB_LOSS> translate( const DRC_RULE& aRule, const DRC_CONSTRAINT& aConstraint )
        {
            if( aRule.m_Severity == RPT_SEVERITY_IGNORE || aRule.m_Severity == RPT_SEVERITY_EXCLUSION )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_IGNORED;

            if( aRule.m_LayerCondition != LSET::AllLayersMask() )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_ON_LAYERS;

            if( aConstraint.m_Type != CLEARANCE_CONSTRAINT )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONSTRAINT;

            std::optional<SIDES> sides = sidesOf( aRule.m_Condition ? aRule.m_Condition->GetExpression() : wxString() );

            if( !sides || sides->areNetsSame || !aConstraint.GetValue().HasMin() || aConstraint.GetValue().Min() < 0 )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            SCOPE_WRITER            writer( aRule.m_Name );
            std::optional<wxString> first = writer.Scope( sides->first );
            std::optional<wxString> second = writer.Scope( sides->second );

            if( !first || !second )
                return ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION;

            const std::string gap = milText( aConstraint.GetValue().Min() );

            add( writer, "Clearance", *first, *second,
                 "|GAP=" + gap + "|GENERICCLEARANCE=" + gap
                         + "|IGNOREPADTOPADCLEARANCEINFOOTPRINT=FALSE|OBJECTCLEARANCES=",
                 "DifferentNets" );
            return std::nullopt;
        }

        void add( const SCOPE_WRITER& aWriter, const std::string& aKind, const wxString& aScope1,
                  const wxString& aScope2, const std::string& aExtra, const std::string& aNetScope )
        {
            for( const CLASS_RECORD& padClass : aWriter.PadClasses() )
            {
                const bool isKnown = std::any_of( m_result.padClasses.begin(), m_result.padClasses.end(),
                                                  [&]( const CLASS_RECORD& aOther )
                                                  {
                                                      return aOther.name == padClass.name;
                                                  } );

                if( !isKnown )
                    m_result.padClasses.push_back( padClass );
            }

            m_result.records.push_back( { aKind, utf8( aScope1 ), utf8( aScope2 ), aExtra, aNetScope } );
        }

        CUSTOM_RULES& m_result;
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
                wxString read = aBoard.ConvertCrossReferencesToKIIDs( wxString( line ) );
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


CUSTOM_RULES customRules( const BOARD& aBoard )
{
    CUSTOM_RULES result;

    std::optional<std::vector<std::shared_ptr<DRC_RULE>>> rules = readRules( aBoard );

    if( !rules )
    {
        result.losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULES_UNREADABLE )]++;
        return result;
    }

    RULE_TRANSLATOR translator( result );

    for( auto it = rules->rbegin(); it != rules->rend(); ++it )
    {
        // DRC ignores a rule it rejects, and so does the file; it is named, for DRC does not say it there
        if( ( *it )->IsRejected() )
            result.losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULE_REJECTED ) + wxS( ": " ) + ( *it )->m_Name]++;
        else
            translator.Translate( **it );
    }

    return result;
}

} // namespace ALTIUM_PCB_WRITING
