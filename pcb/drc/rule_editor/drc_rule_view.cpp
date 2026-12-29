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

#include "drc_rule_view.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <regex>
#include <set>

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_rule.h>
#include <eda_units.h>
#include <i18n_utility.h>
#include <netclass.h>
#include <project/net_settings.h>
#include <wx/intl.h>

#include "drc_re_loaded_rule.h"
#include "drc_re_numeric_input_constraint_data.h"
#include "drc_rule_document.h"
#include "drc_rule_editor_utils.h"
#include "drc_rules_parse.h"

using KIND_ID = DRC_RULE_KIND_ID;


// ---------------------------------------------------------------------------------------------------------------------
// Scopes
// ---------------------------------------------------------------------------------------------------------------------

namespace
{

bool isIdentifierChar( wxUniChar aChar )
{
    return aChar == '_' || wxIsalnum( aChar );
}


/// The top-level terms of a condition, each exactly as written but for the whitespace around it
struct CONDITION_TERMS
{
    std::vector<wxString> m_terms;
    bool                  m_isSplittable = true; ///< False for a top-level `||` or an empty term
};


CONDITION_TERMS scanTerms( const wxString& aCondition )
{
    CONDITION_TERMS result;

    wxString trimmed = aCondition;

    if( trimmed.Trim().Trim( false ).IsEmpty() )
        return result;

    int       depth = 0;
    wxUniChar quote = 0;
    size_t    termStart = 0;

    auto pushTerm = [&]( size_t aEnd )
    {
        wxString term = aCondition.Mid( termStart, aEnd - termStart ).Trim().Trim( false );

        if( term.IsEmpty() )
            result.m_isSplittable = false;
        else
            result.m_terms.push_back( term );
    };

    for( size_t i = 0; i < aCondition.length(); ++i )
    {
        wxUniChar c = aCondition[i];

        if( quote )
        {
            if( c == '\\' )
                ++i;
            else if( c == quote )
                quote = 0;

            continue;
        }

        if( c == '\'' || c == '"' )
        {
            quote = c;
        }
        else if( c == '(' || c == '[' )
        {
            ++depth;
        }
        else if( c == ')' || c == ']' )
        {
            --depth;
        }
        else if( depth == 0 && i + 1 < aCondition.length() )
        {
            wxUniChar next = aCondition[i + 1];

            if( c == '&' && next == '&' )
            {
                pushTerm( i );
                ++i;
                termStart = i + 1;
            }
            else if( c == '|' && next == '|' )
            {
                result.m_isSplittable = false;
                ++i;
            }
        }
    }

    pushTerm( aCondition.length() );

    return result;
}


enum SIDE_BITS
{
    SIDE_A = 1,
    SIDE_B = 2
};


/// Which of the two objects, `A` and `B`, a term mentions
int sidesMentioned( const wxString& aTerm )
{
    int       sides = 0;
    wxUniChar quote = 0;

    for( size_t i = 0; i < aTerm.length(); ++i )
    {
        wxUniChar c = aTerm[i];

        if( quote )
        {
            if( c == '\\' )
                ++i;
            else if( c == quote )
                quote = 0;

            continue;
        }

        if( c == '\'' || c == '"' )
        {
            quote = c;
            continue;
        }

        bool startsWord =
                isIdentifierChar( c ) && ( i == 0 || ( !isIdentifierChar( aTerm[i - 1] ) && aTerm[i - 1] != '.' ) );

        if( !startsWord )
            continue;

        size_t end = i;

        while( end < aTerm.length() && isIdentifierChar( aTerm[end] ) )
            ++end;

        wxString word = aTerm.Mid( i, end - i );
        size_t   after = end;

        while( after < aTerm.length() && aTerm[after] == ' ' )
            ++after;

        if( after < aTerm.length() && aTerm[after] == '.' )
        {
            if( word == wxS( "A" ) )
                sides |= SIDE_A;
            else if( word == wxS( "B" ) )
                sides |= SIDE_B;
        }

        i = end - 1;
    }

    return sides;
}


/// aTerm is `X.NetName == 'name'`, `X.hasNetclass('name')`, `X.NetClass == 'name'` or `B.existsOnLayer('name')`
enum class TERM_SHAPE
{
    NET,
    NET_CLASS,
    LAYER,
    OTHER
};


TERM_SHAPE recognize( const wxString& aTerm, char aSide, wxString* aValue )
{
    static const std::regex netName( "^\\s*([AB])\\.NetName\\s*==\\s*(['\"])(.*?)\\2\\s*$" );
    static const std::regex hasNetclass( "^\\s*([AB])\\.hasNetclass\\(\\s*(['\"])(.*?)\\2\\s*\\)\\s*$" );
    static const std::regex netClass( "^\\s*([AB])\\.NetClass\\s*==\\s*(['\"])(.*?)\\2\\s*$" );
    static const std::regex onLayer( "^\\s*B\\.existsOnLayer\\(\\s*(['\"])(.*?)\\1\\s*\\)\\s*$" );

    std::string text = aTerm.utf8_string();
    std::smatch match;

    auto sideMatches = [&]()
    {
        return match[1].str()[0] == aSide;
    };

    if( std::regex_match( text, match, netName ) && sideMatches() )
    {
        *aValue = wxString::FromUTF8( match[3].str() );
        return TERM_SHAPE::NET;
    }

    if( ( std::regex_match( text, match, hasNetclass ) || std::regex_match( text, match, netClass ) ) && sideMatches() )
    {
        *aValue = wxString::FromUTF8( match[3].str() );
        return TERM_SHAPE::NET_CLASS;
    }

    if( aSide == 'B' && std::regex_match( text, match, onLayer ) )
    {
        *aValue = wxString::FromUTF8( match[2].str() );
        return TERM_SHAPE::LAYER;
    }

    return TERM_SHAPE::OTHER;
}


void addTerm( DRC_RULE_SCOPE& aScope, const wxString& aTerm, char aSide )
{
    wxString value;

    switch( recognize( aTerm, aSide, &value ) )
    {
    case TERM_SHAPE::NET:
        if( !aScope.m_netName )
        {
            aScope.m_netName = value;
            return;
        }
        break;

    case TERM_SHAPE::NET_CLASS:
        if( !aScope.m_netClass )
        {
            aScope.m_netClass = value;
            return;
        }
        break;

    case TERM_SHAPE::LAYER:
        if( !aScope.m_layer )
        {
            aScope.m_layer = value;
            return;
        }
        break;

    case TERM_SHAPE::OTHER: break;
    }

    aScope.m_customTerms.push_back( aTerm );
}


wxString quoted( const wxString& aValue )
{
    return wxS( "'" ) + aValue + wxS( "'" );
}

} // namespace


DRC_SCOPE_CHOICE DRC_RULE_SCOPE::Choice() const
{
    bool hasNet = m_netName.has_value();
    bool hasClass = m_netClass.has_value();
    bool hasLayer = m_layer.has_value();

    if( !m_customTerms.empty() || ( hasNet && hasClass ) || ( hasClass && hasLayer ) )
        return DRC_SCOPE_CHOICE::CUSTOM_QUERY;

    if( hasNet && hasLayer )
        return DRC_SCOPE_CHOICE::NET_AND_LAYER;

    if( hasNet )
        return DRC_SCOPE_CHOICE::NET;

    if( hasClass )
        return DRC_SCOPE_CHOICE::NET_CLASS;

    if( hasLayer )
        return DRC_SCOPE_CHOICE::LAYER;

    return DRC_SCOPE_CHOICE::ALL;
}


std::vector<wxString> DRC_RULE_SCOPE::ConditionTerms( bool aIsSecond ) const
{
    const wxString side = aIsSecond ? wxS( "B" ) : wxS( "A" );

    std::vector<wxString> terms;

    if( m_netName )
        terms.push_back( side + wxS( ".NetName == " ) + quoted( *m_netName ) );

    if( m_netClass )
        terms.push_back( side + wxS( ".hasNetclass(" ) + quoted( *m_netClass ) + wxS( ")" ) );

    if( m_layer && aIsSecond )
        terms.push_back( wxS( "B.existsOnLayer(" ) + quoted( *m_layer ) + wxS( ")" ) );

    terms.insert( terms.end(), m_customTerms.begin(), m_customTerms.end() );
    return terms;
}


wxString DRC_RULE_SCOPE::Text( bool aIsSecond ) const
{
    DRC_SCOPE_CHOICE choice = Choice();

    if( choice == DRC_SCOPE_CHOICE::ALL )
        return wxS( "All" );

    std::vector<wxString> parts;

    if( choice == DRC_SCOPE_CHOICE::CUSTOM_QUERY )
    {
        wxString expression;

        for( const wxString& term : ConditionTerms( aIsSecond ) )
            expression += ( expression.IsEmpty() ? wxS( "" ) : wxS( " && " ) ) + term;

        // The first object's layer is the rule's layer clause, not a term of the expression
        if( m_layer && !aIsSecond )
            expression += wxString( expression.IsEmpty() ? wxS( "" ) : wxS( " And " ) ) + wxS( "OnLayer(" )
                          + quoted( *m_layer ) + wxS( ")" );

        return expression;
    }

    if( m_netName )
        parts.push_back( wxS( "InNet(" ) + quoted( *m_netName ) + wxS( ")" ) );

    if( m_netClass )
        parts.push_back( wxS( "InNetClass(" ) + quoted( *m_netClass ) + wxS( ")" ) );

    if( m_layer )
        parts.push_back( wxS( "OnLayer(" ) + quoted( *m_layer ) + wxS( ")" ) );

    wxString text;

    for( const wxString& part : parts )
        text += ( text.IsEmpty() ? wxS( "" ) : wxS( " And " ) ) + part;

    return text;
}


DRC_RULE_SCOPES DRC_RULE_SCOPES::Split( const wxString& aCondition, const wxString& aFirstLayer )
{
    DRC_RULE_SCOPES scopes;
    CONDITION_TERMS scanned = scanTerms( aCondition );

    auto makeFullQuery = [&]()
    {
        DRC_RULE_SCOPES whole;
        whole.m_isFullQuery = true;
        whole.m_fullQuery = aCondition;
        return whole;
    };

    if( !scanned.m_isSplittable )
        return makeFullQuery();

    if( !aFirstLayer.IsEmpty() )
        scopes.m_first.m_layer = aFirstLayer;

    for( const wxString& term : scanned.m_terms )
    {
        int sides = sidesMentioned( term );

        if( sides == ( SIDE_A | SIDE_B ) )
            return makeFullQuery();

        if( sides == SIDE_B )
            addTerm( scopes.m_second, term, 'B' );
        else
            addTerm( scopes.m_first, term, 'A' );
    }

    return scopes;
}


wxString DRC_RULE_SCOPES::Compose( const DRC_RULE_SCOPES& aScopes )
{
    if( aScopes.m_isFullQuery )
        return aScopes.m_fullQuery;

    wxString condition;

    for( bool isSecond : { false, true } )
    {
        const DRC_RULE_SCOPE& scope = isSecond ? aScopes.m_second : aScopes.m_first;

        for( const wxString& term : scope.ConditionTerms( isSecond ) )
            condition += ( condition.IsEmpty() ? wxS( "" ) : wxS( " && " ) ) + term;
    }

    return condition;
}


wxString DRC_RULE_SCOPES::Join( const DRC_RULE_SCOPES& aScopes, const wxString& aOriginal, const wxString& aFirstLayer )
{
    if( aScopes == Split( aOriginal, aFirstLayer ) )
        return aOriginal;

    return Compose( aScopes );
}


// ---------------------------------------------------------------------------------------------------------------------
// Rows
// ---------------------------------------------------------------------------------------------------------------------

namespace
{

/// One value a net class can carry for a kind
struct CLASS_VALUE
{
    const wxChar*                                  m_attribute;
    std::function<std::optional<int>( NETCLASS& )> m_get;
    std::function<void( NETCLASS&, int )>          m_set;
};


/// One board setting that is the default of a kind
struct DEFAULT_VALUE
{
    const wxChar*                      m_attribute;
    std::function<int( BOARD& )>       m_get;
    std::function<void( BOARD&, int )> m_set;
};


struct CARRIER
{
    KIND_ID                    m_kind;
    std::vector<CLASS_VALUE>   m_classValues;
    std::vector<DEFAULT_VALUE> m_defaults;
};


DEFAULT_VALUE setting( const wxChar* aAttribute, int BOARD_DESIGN_SETTINGS::* aMember )
{
    return { aAttribute,
             [aMember]( BOARD& aBoard )
             {
                 return aBoard.GetDesignSettings().*aMember;
             },
             [aMember]( BOARD& aBoard, int aValue )
             {
                 aBoard.GetDesignSettings().*aMember = aValue;
             } };
}


const std::vector<CARRIER>& carriers()
{
    static const std::vector<CARRIER> table = []()
    {
        std::vector<CARRIER> result;

        DEFAULT_VALUE defaultClearance = { _HKI( "Clearance" ),
                                           []( BOARD& aBoard )
                                           {
                                               std::shared_ptr<NETCLASS> defaultClass =
                                                       aBoard.GetDesignSettings().m_NetSettings->GetDefaultNetclass();
                                               return defaultClass ? defaultClass->GetClearance() : -1;
                                           },
                                           []( BOARD& aBoard, int aValue )
                                           {
                                               std::shared_ptr<NETCLASS> defaultClass =
                                                       aBoard.GetDesignSettings().m_NetSettings->GetDefaultNetclass();

                                               if( defaultClass )
                                                   defaultClass->SetClearance( aValue );
                                           } };

        result.push_back( { KIND_ID::CLEARANCE,
                            { { _HKI( "Clearance" ),
                                []( NETCLASS& aClass )
                                {
                                    return aClass.GetClearanceOpt();
                                },
                                []( NETCLASS& aClass, int aValue )
                                {
                                    aClass.SetClearance( aValue );
                                } } },
                            { defaultClearance } } );

        result.push_back( { KIND_ID::WIDTH,
                            { { _HKI( "Preferred width" ),
                                []( NETCLASS& aClass )
                                {
                                    return aClass.GetTrackWidthOpt();
                                },
                                []( NETCLASS& aClass, int aValue )
                                {
                                    aClass.SetTrackWidth( aValue );
                                } } },
                            { setting( _HKI( "Minimum width" ), &BOARD_DESIGN_SETTINGS::m_TrackMinWidth ) } } );

        result.push_back( { KIND_ID::ROUTING_VIA_STYLE,
                            { { _HKI( "Via diameter" ),
                                []( NETCLASS& aClass )
                                {
                                    return aClass.GetViaDiameterOpt();
                                },
                                []( NETCLASS& aClass, int aValue )
                                {
                                    aClass.SetViaDiameter( aValue );
                                } },
                              { _HKI( "Via hole size" ),
                                []( NETCLASS& aClass )
                                {
                                    return aClass.GetViaDrillOpt();
                                },
                                []( NETCLASS& aClass, int aValue )
                                {
                                    aClass.SetViaDrill( aValue );
                                } } },
                            { setting( _HKI( "Minimum via diameter" ), &BOARD_DESIGN_SETTINGS::m_ViasMinSize ),
                              setting( _HKI( "Minimum hole size" ), &BOARD_DESIGN_SETTINGS::m_MinThroughDrill ) } } );

        result.push_back( { KIND_ID::DIFF_PAIRS_ROUTING,
                            { { _HKI( "Pair width" ),
                                []( NETCLASS& aClass )
                                {
                                    return aClass.GetDiffPairWidthOpt();
                                },
                                []( NETCLASS& aClass, int aValue )
                                {
                                    aClass.SetDiffPairWidth( aValue );
                                } },
                              { _HKI( "Pair gap" ),
                                []( NETCLASS& aClass )
                                {
                                    return aClass.GetDiffPairGapOpt();
                                },
                                []( NETCLASS& aClass, int aValue )
                                {
                                    aClass.SetDiffPairGap( aValue );
                                } } },
                            {} } );

        result.push_back( { KIND_ID::HOLE_CLEARANCE,
                            {},
                            { setting( _HKI( "Minimum clearance" ), &BOARD_DESIGN_SETTINGS::m_HoleClearance ) } } );
        result.push_back( { KIND_ID::SOLDER_MASK_EXPANSION,
                            {},
                            { setting( _HKI( "Expansion" ), &BOARD_DESIGN_SETTINGS::m_SolderMaskExpansion ) } } );
        result.push_back( { KIND_ID::PASTE_MASK_EXPANSION,
                            {},
                            { setting( _HKI( "Expansion" ), &BOARD_DESIGN_SETTINGS::m_SolderPasteMargin ) } } );
        result.push_back( { KIND_ID::MINIMUM_ANNULAR_RING,
                            {},
                            { setting( _HKI( "Minimum ring" ), &BOARD_DESIGN_SETTINGS::m_ViasMinAnnularWidth ) } } );
        result.push_back( { KIND_ID::HOLE_SIZE,
                            {},
                            { setting( _HKI( "Minimum hole size" ), &BOARD_DESIGN_SETTINGS::m_MinThroughDrill ) } } );
        result.push_back( { KIND_ID::HOLE_TO_HOLE_CLEARANCE,
                            {},
                            { setting( _HKI( "Minimum clearance" ), &BOARD_DESIGN_SETTINGS::m_HoleToHoleMin ) } } );
        result.push_back( { KIND_ID::MINIMUM_SOLDER_MASK_SLIVER,
                            {},
                            { setting( _HKI( "Minimum web" ), &BOARD_DESIGN_SETTINGS::m_SolderMaskMinWidth ) } } );
        result.push_back( { KIND_ID::SILK_TO_SILK_CLEARANCE,
                            {},
                            { setting( _HKI( "Minimum clearance" ), &BOARD_DESIGN_SETTINGS::m_SilkClearance ) } } );
        result.push_back(
                { KIND_ID::BOARD_OUTLINE_CLEARANCE,
                  {},
                  { setting( _HKI( "Minimum clearance" ), &BOARD_DESIGN_SETTINGS::m_CopperEdgeClearance ) } } );
        result.push_back( { KIND_ID::TEXT_HEIGHT_AND_THICKNESS,
                            {},
                            { setting( _HKI( "Minimum height" ), &BOARD_DESIGN_SETTINGS::m_MinSilkTextHeight ),
                              setting( _HKI( "Minimum thickness" ), &BOARD_DESIGN_SETTINGS::m_MinSilkLineWidth ) } } );

        return result;
    }();

    return table;
}


const CARRIER* carrierFor( KIND_ID aKind )
{
    for( const CARRIER& carrier : carriers() )
    {
        if( carrier.m_kind == aKind )
            return &carrier;
    }

    return nullptr;
}


/// A length in the editor's units, spelled with its unit and no space, as Altium's tables do: `0.3mm`, `12mil`
wxString formatLength( int aValue, EDA_UNITS aUnits )
{
    wxString text = EDA_UNIT_UTILS::UI::StringFromValue( pcbIUScale, aUnits, aValue, true );

    text.Replace( wxS( " " ), wxEmptyString );

    // Altium writes `mil`, not `mils`
    if( text.EndsWith( wxS( "mils" ) ) )
        text.RemoveLast();

    return text;
}


/// One form for every attribute list: `Name = value`, joined by commas
wxString summarize( const std::vector<DRC_RULE_ROW_VALUE>& aValues, EDA_UNITS aUnits )
{
    wxString text;

    for( const DRC_RULE_ROW_VALUE& value : aValues )
        text += ( text.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) + value.m_attribute + wxS( " = " )
                + formatLength( value.m_value, aUnits );

    return text;
}


wxString collapseWhitespace( const wxString& aText )
{
    wxString result;
    bool     wasSpace = false;

    for( wxUniChar c : aText )
    {
        bool isSpace = c == ' ' || c == '\t' || c == '\n' || c == '\r';

        if( isSpace )
        {
            wasSpace = true;
            continue;
        }

        if( wasSpace && !result.IsEmpty() )
            result += ' ';

        wasSpace = false;
        result += c;
    }

    return result;
}


/// The `(constraint ...)` clauses of a rule's text, comments and quoted strings skipped
std::vector<wxString> constraintClauses( const wxString& aRuleText )
{
    std::vector<wxString> clauses;
    wxUniChar             quote = 0;

    for( size_t i = 0; i < aRuleText.length(); ++i )
    {
        wxUniChar c = aRuleText[i];

        if( quote )
        {
            if( c == '\\' )
                ++i;
            else if( c == quote )
                quote = 0;

            continue;
        }

        if( c == '#' )
        {
            while( i < aRuleText.length() && aRuleText[i] != '\n' )
                ++i;

            continue;
        }

        if( c == '"' || c == '\'' )
        {
            quote = c;
            continue;
        }

        if( c != '(' )
            continue;

        size_t word = i + 1;

        while( word < aRuleText.length() && ( aRuleText[word] == ' ' || aRuleText[word] == '\t' ) )
            ++word;

        if( aRuleText.Mid( word, 10 ) != wxS( "constraint" ) )
            continue;

        size_t    end = i;
        int       depth = 0;
        wxUniChar innerQuote = 0;

        for( ; end < aRuleText.length(); ++end )
        {
            wxUniChar d = aRuleText[end];

            if( innerQuote )
            {
                if( d == '\\' )
                    ++end;
                else if( d == innerQuote )
                    innerQuote = 0;
            }
            else if( d == '"' || d == '\'' )
            {
                innerQuote = d;
            }
            else if( d == '(' )
            {
                ++depth;
            }
            else if( d == ')' && --depth == 0 )
            {
                break;
            }
        }

        if( end >= aRuleText.length() )
            break;

        clauses.push_back( aRuleText.Mid( i, end - i + 1 ) );
        i = end;
    }

    return clauses;
}


/// The constraint a clause sets, or NULL_CONSTRAINT when it does not parse alone
DRC_CONSTRAINT_T clauseConstraint( const wxString& aClause )
{
    DRC_RULES_PARSE_RESULT parsed =
            ParseDrcRulesText( wxS( "(rule \"clause\" " ) + aClause + wxS( ")\n" ), wxS( "Rule View" ) );

    if( !parsed.isParsed || parsed.rules.empty() || parsed.rules.front()->m_Constraints.empty() )
        return NULL_CONSTRAINT;

    return parsed.rules.front()->m_Constraints.front().m_Type;
}


/// The rule as text: as read, until it is edited, then as the page would write it
wxString ruleTextOf( const DRC_RE_LOADED_PANEL_ENTRY& aEntry )
{
    if( !aEntry.wasEdited && !aEntry.originalRuleText.IsEmpty() )
        return aEntry.originalRuleText;

    if( !aEntry.constraintData )
        return wxEmptyString;

    RULE_GENERATION_CONTEXT ctx;
    ctx.ruleName = aEntry.ruleName.IsEmpty() ? wxString( wxS( "rule" ) ) : aEntry.ruleName;
    ctx.constraintCode = aEntry.constraintData->GetConstraintCode();

    return aEntry.constraintData->GenerateRule( ctx );
}


wxString commentOf( const wxString& aRuleText )
{
    wxString comment;
    bool     isFirstLine = true;

    for( const wxString& rawLine : wxSplit( aRuleText, '\n', '\0' ) )
    {
        wxString line = rawLine;
        line.Trim().Trim( false );

        // The first line is the rule's own opening, which a comment after it still belongs to the rule
        if( !isFirstLine && line.StartsWith( wxS( "#" ) ) )
        {
            line = line.Mid( 1 );

            if( line.StartsWith( wxS( " " ) ) )
                line = line.Mid( 1 );

            comment += ( comment.IsEmpty() ? wxS( "" ) : wxS( "\n" ) ) + line;
        }

        isFirstLine = false;
    }

    return comment;
}


bool kindUses( const DRC_RULE_KIND& aKind, DRC_CONSTRAINT_T aConstraint )
{
    return std::find( aKind.m_ownedConstraints.begin(), aKind.m_ownedConstraints.end(), aConstraint )
                   != aKind.m_ownedConstraints.end()
           || std::find( aKind.m_sharedConstraints.begin(), aKind.m_sharedConstraints.end(), aConstraint )
                      != aKind.m_sharedConstraints.end();
}


/// A value of a clause in the editor's units when it carries a length unit (`0.3mm`, `12 mil`), else as written
wxString clauseValue( const wxString& aValue, EDA_UNITS aUnits )
{
    static const std::wregex lengthPattern( L"^-?[0-9]*\\.?[0-9]+ *(mm|mil|mils|in|inch)$" );

    if( !std::regex_match( aValue.ToStdWstring(), lengthPattern ) )
        return aValue;

    double value = EDA_UNIT_UTILS::UI::DoubleValueFromString( pcbIUScale, EDA_UNITS::MM, aValue );

    return formatLength( KiROUND( value ), aUnits );
}


/// `track_width` is `Track width`: sentence case, as the net class and default rows spell their attributes
wxString constraintLabel( const wxString& aName )
{
    wxString label = aName;

    label.Replace( wxS( "_" ), wxS( " " ) );

    if( !label.IsEmpty() )
        label = label.Left( 1 ).Upper() + label.Mid( 1 );

    return label;
}


/**
 * One clause, `clearance (min 0.3mm)`, in the one form every row uses: `Clearance = 0.3mm` for a lone minimum,
 * `Min = 0.2mm, Pref = 0.25mm, Max = 1mm` when there are several, and `Zone Connection = solid` for a keyword.
 */
wxString altiumForm( const wxString& aClause, EDA_UNITS aUnits )
{
    size_t position = 0;

    auto skipSpace = [&]()
    {
        while( position < aClause.length() && aClause[position] == ' ' )
            ++position;
    };

    skipSpace();

    size_t nameStart = position;

    while( position < aClause.length() && aClause[position] != ' ' && aClause[position] != '(' )
        ++position;

    wxString label = constraintLabel( aClause.Mid( nameStart, position - nameStart ) );

    struct ARGUMENT
    {
        wxString m_key; ///< Empty for a bare word
        wxString m_text;
    };

    std::vector<ARGUMENT> arguments;

    while( true )
    {
        skipSpace();

        if( position >= aClause.length() )
            break;

        if( aClause[position] == '(' )
        {
            size_t close = position;
            int    depth = 0;

            for( ; close < aClause.length(); ++close )
            {
                if( aClause[close] == '(' )
                    ++depth;
                else if( aClause[close] == ')' && --depth == 0 )
                    break;
            }

            wxString inner = aClause.Mid( position + 1, close - position - 1 );
            inner.Trim().Trim( false );

            size_t   split = inner.find( ' ' );
            wxString key = split == wxString::npos ? inner : inner.Left( split );
            wxString text = split == wxString::npos ? wxString() : inner.Mid( split + 1 );

            text.Trim( false );
            arguments.push_back( { key, text } );
            position = close + 1;
        }
        else
        {
            size_t start = position;

            while( position < aClause.length() && aClause[position] != ' ' && aClause[position] != '(' )
                ++position;

            arguments.push_back( { wxString(), aClause.Mid( start, position - start ) } );
        }
    }

    bool isNumeric = !arguments.empty();

    for( const ARGUMENT& argument : arguments )
        isNumeric = isNumeric
                    && ( argument.m_key == wxS( "min" ) || argument.m_key == wxS( "opt" )
                         || argument.m_key == wxS( "max" ) );

    if( isNumeric && arguments.size() == 1 && arguments[0].m_key == wxS( "min" ) )
        return label + wxS( " = " ) + clauseValue( arguments[0].m_text, aUnits );

    wxString text;

    if( isNumeric )
    {
        for( const wxChar* key : { wxS( "min" ), wxS( "opt" ), wxS( "max" ) } )
        {
            for( const ARGUMENT& argument : arguments )
            {
                if( argument.m_key != key )
                    continue;

                wxString name = argument.m_key == wxS( "min" )   ? wxString( wxS( "Min" ) )
                                : argument.m_key == wxS( "opt" ) ? wxString( wxS( "Pref" ) )
                                                                 : wxString( wxS( "Max" ) );

                text += ( text.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) + name + wxS( " = " )
                        + clauseValue( argument.m_text, aUnits );
            }
        }

        return text;
    }

    for( const ARGUMENT& argument : arguments )
    {
        wxString part = argument.m_key.IsEmpty() ? argument.m_text : argument.m_key + wxS( " " ) + argument.m_text;

        part.Trim();
        text += ( text.IsEmpty() ? wxS( "" ) : wxS( " " ) ) + part;
    }

    return text.IsEmpty() ? label : label + wxS( " = " ) + text;
}


/// The clauses of the rule that belong to a kind, each in the one attribute form
wxString summaryOf( const DRC_RULE_KIND& aKind, const wxString& aRuleText, EDA_UNITS aUnits )
{
    wxString summary;

    for( const wxString& clause : constraintClauses( aRuleText ) )
    {
        // A kind with no constraint of its own, and a variant, takes every clause; a rule split across kinds only its own
        bool isFor = aKind.m_ownedConstraints.empty() && aKind.m_sharedConstraints.empty();

        if( !isFor )
        {
            DRC_CONSTRAINT_T type = clauseConstraint( clause );
            isFor = kindUses( aKind, type )
                    || ( aKind.IsVariant() && kindUses( DRC_RULE_KINDS::Get( aKind.m_variantOf ), type ) );
        }

        if( !isFor )
            continue;

        wxString text = clause.Mid( 1, clause.length() - 2 );
        text = collapseWhitespace( text );
        text = text.Mid( wxString( wxS( "constraint" ) ).length() );
        text.Trim( false );

        summary += ( summary.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) + altiumForm( text, aUnits );
    }

    return summary;
}

} // namespace


DRC_RULE_VIEW::DRC_RULE_VIEW( BOARD* aBoard, DRC_RULE_DOCUMENT* aDocument ) :
        m_board( aBoard ),
        m_document( aDocument )
{
    Rebuild();
}


void DRC_RULE_VIEW::SetUnits( EDA_UNITS aUnits )
{
    if( aUnits == m_units )
        return;

    m_units = aUnits;
    Rebuild();
}


void DRC_RULE_VIEW::Rebuild()
{
    m_rows.clear();
    addDocumentRows();
    addCarrierRows();
    numberPriorities();
}


KIND_ID DRC_RULE_VIEW::classify( KIND_ID aBase, const DRC_RE_LOADED_PANEL_ENTRY& aEntry ) const
{
    auto isOnPlanes = [&]()
    {
        if( !m_board || aEntry.layerCondition.none() )
            return false;

        for( PCB_LAYER_ID layer : aEntry.layerCondition.Seq() )
        {
            if( !IsCopperLayer( layer ) || m_board->GetLayerType( layer ) != LT_POWER )
                return false;
        }

        return true;
    };

    switch( aBase )
    {
    case KIND_ID::CLEARANCE: return isOnPlanes() ? KIND_ID::POWER_PLANE_CLEARANCE : aBase;

    case KIND_ID::POLYGON_CONNECT_STYLE: return isOnPlanes() ? KIND_ID::POWER_PLANE_CONNECT_STYLE : aBase;

    case KIND_ID::SILK_TO_SILK_CLEARANCE:
        // The importer's silk to solder mask rule is silk against pads
        if( aEntry.condition.Contains( wxS( "'Pad'" ) ) || aEntry.condition.Contains( wxS( "\"Pad\"" ) ) )
            return KIND_ID::SILK_TO_SOLDER_MASK_CLEARANCE;

        return aBase;

    default: return aBase;
    }
}


void DRC_RULE_VIEW::addDocumentRows()
{
    if( !m_document )
        return;

    const std::vector<DRC_RE_LOADED_PANEL_ENTRY>& entries = m_document->Entries();

    for( size_t index = 0; index < entries.size(); ++index )
    {
        const DRC_RE_LOADED_PANEL_ENTRY& entry = entries[index];

        // The kinds the entry is a row of: its page's, or for a rule kept as custom text, that of each constraint
        std::vector<KIND_ID> kinds;

        auto addKind = [&]( KIND_ID aKind )
        {
            if( std::find( kinds.begin(), kinds.end(), aKind ) == kinds.end() )
                kinds.push_back( aKind );
        };

        if( entry.panelType != CUSTOM_RULE )
        {
            addKind( classify( DRC_RULE_KINDS::ForPanelType( entry.panelType ).m_id, entry ) );
        }
        else
        {
            for( DRC_CONSTRAINT_T constraint : DRC_RULE_DOCUMENT::ConstraintsOf( entry ) )
                addKind( classify( DRC_RULE_KINDS::ForConstraint( constraint ).m_id, entry ) );

            if( kinds.empty() )
                addKind( KIND_ID::CUSTOM );
        }

        wxString layerText = entry.layerSource;

        if( layerText.IsEmpty() )
        {
            for( PCB_LAYER_ID layer : entry.layerCondition.Seq() )
                layerText += ( layerText.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) + LSET::Name( layer );
        }

        wxString ruleText = ruleTextOf( entry );

        for( KIND_ID kindId : kinds )
        {
            const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( kindId );

            DRC_RULE_ROW row;
            row.m_kind = kindId;
            row.m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;
            row.m_name = entry.ruleName;
            row.m_comment = commentOf( ruleText );
            row.m_scopes = DRC_RULE_SCOPES::Split( entry.condition, layerText );
            row.m_firstScopeText = row.m_scopes.m_isFullQuery ? row.m_scopes.m_fullQuery : row.m_scopes.m_first.Text();

            if( !kind.m_isUnary && !row.m_scopes.m_isFullQuery )
                row.m_secondScopeText = row.m_scopes.m_second.Text( true );

            row.m_attributeSummary = summaryOf( kind, ruleText, m_units );
            row.m_documentIndex = (int) index;
            m_rows.push_back( std::move( row ) );
        }
    }
}


void DRC_RULE_VIEW::addCarrierRows()
{
    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        wxString stem = DRC_RULE_KINDS::RuleNameStem( kind );

        if( kind.m_isFixedRow )
        {
            DRC_RULE_ROW row;
            row.m_kind = kind.m_id;
            row.m_source = DRC_RULE_ROW_SOURCE::FIXED;
            row.m_name = stem;
            row.m_scopes.m_first = DRC_RULE_SCOPE();
            row.m_firstScopeText = wxS( "All" );
            row.m_secondScopeText = kind.m_isUnary ? wxString() : wxString( wxS( "All" ) );
            row.m_attributeSummary = kind.m_id == KIND_ID::SHORT_CIRCUIT ? wxString( _( "Not Allowed" ) )
                                                                         : wxString( _( "Always checked" ) );
            row.m_sourceNote = _( "Checked on every run; it has nothing to set." );
            m_rows.push_back( std::move( row ) );
            continue;
        }

        const CARRIER* carrier = carrierFor( kind.m_id );

        if( !carrier || !m_board )
            continue;

        if( !carrier->m_classValues.empty() && m_board->GetDesignSettings().m_NetSettings )
        {
            for( const auto& [className, netClass] : m_board->GetDesignSettings().m_NetSettings->GetNetclasses() )
            {
                DRC_RULE_ROW row;
                row.m_kind = kind.m_id;
                row.m_source = DRC_RULE_ROW_SOURCE::NET_CLASS;
                row.m_name = stem + wxS( "_" ) + className;
                row.m_netClassName = className;
                row.m_scopes.m_first.m_netClass = className;
                row.m_firstScopeText = row.m_scopes.m_first.Text();
                row.m_secondScopeText = kind.m_isUnary ? wxString() : wxString( wxS( "All" ) );
                row.m_sourceNote = wxString::Format( _( "Value of net class %s" ), className );

                for( size_t valueIndex = 0; valueIndex < carrier->m_classValues.size(); ++valueIndex )
                {
                    const CLASS_VALUE& classValue = carrier->m_classValues[valueIndex];
                    std::optional<int> value = classValue.m_get( *netClass );

                    if( value )
                        row.m_values.push_back( { wxGetTranslation( classValue.m_attribute ), *value, valueIndex } );
                }

                if( row.m_values.empty() )
                    continue;

                row.m_attributeSummary = summarize( row.m_values, m_units );
                m_rows.push_back( std::move( row ) );
            }
        }

        if( !carrier->m_defaults.empty() )
        {
            DRC_RULE_ROW row;
            row.m_kind = kind.m_id;
            row.m_source = DRC_RULE_ROW_SOURCE::BOARD_DEFAULT;
            row.m_name = stem;
            row.m_firstScopeText = wxS( "All" );
            row.m_secondScopeText = kind.m_isUnary ? wxString() : wxString( wxS( "All" ) );
            row.m_sourceNote = kind.m_id == KIND_ID::CLEARANCE ? wxString( _( "Value of the default net class" ) )
                                                               : wxString( _( "Value of the board setup" ) );

            for( size_t valueIndex = 0; valueIndex < carrier->m_defaults.size(); ++valueIndex )
            {
                const DEFAULT_VALUE& defaultValue = carrier->m_defaults[valueIndex];
                row.m_values.push_back(
                        { wxGetTranslation( defaultValue.m_attribute ), defaultValue.m_get( *m_board ), valueIndex } );
            }

            row.m_attributeSummary = summarize( row.m_values, m_units );
            m_rows.push_back( std::move( row ) );
        }
    }
}


void DRC_RULE_VIEW::numberPriorities()
{
    // The rows of a kind in the order the engine reads them: the document's rules from the last in the file, then the
    // net classes, then the default
    auto rank = []( const DRC_RULE_ROW& aRow )
    {
        switch( aRow.m_source )
        {
        case DRC_RULE_ROW_SOURCE::DOCUMENT_RULE: return 0;
        case DRC_RULE_ROW_SOURCE::NET_CLASS: return 1;
        default: return 2;
        }
    };

    std::stable_sort( m_rows.begin(), m_rows.end(),
                      [&]( const DRC_RULE_ROW& aLeft, const DRC_RULE_ROW& aRight )
                      {
                          if( aLeft.m_kind != aRight.m_kind )
                              return (int) aLeft.m_kind < (int) aRight.m_kind;

                          if( rank( aLeft ) != rank( aRight ) )
                              return rank( aLeft ) < rank( aRight );

                          if( aLeft.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
                              return aLeft.m_documentIndex > aRight.m_documentIndex;

                          return false;
                      } );

    std::map<KIND_ID, int> counts;

    for( DRC_RULE_ROW& row : m_rows )
        row.m_priority = ++counts[row.m_kind];
}


std::vector<int> DRC_RULE_VIEW::RowsOfKind( KIND_ID aKind ) const
{
    std::vector<int> indices;

    for( size_t i = 0; i < m_rows.size(); ++i )
    {
        if( m_rows[i].m_kind == aKind )
            indices.push_back( (int) i );
    }

    return indices;
}


bool DRC_RULE_VIEW::SetValue( int aRow, size_t aAttribute, int aValue )
{
    if( !m_board || aRow < 0 || aRow >= (int) m_rows.size() )
        return false;

    const DRC_RULE_ROW& row = m_rows[aRow];

    if( aAttribute >= row.m_values.size() )
        return false;

    const CARRIER* carrier = carrierFor( row.m_kind );

    if( !carrier )
        return false;

    size_t carrierIndex = row.m_values[aAttribute].m_carrierIndex;

    if( row.m_source == DRC_RULE_ROW_SOURCE::NET_CLASS )
    {
        const auto& classes = m_board->GetDesignSettings().m_NetSettings->GetNetclasses();
        auto        found = classes.find( row.m_netClassName );

        if( found == classes.end() || carrierIndex >= carrier->m_classValues.size() )
            return false;

        carrier->m_classValues[carrierIndex].m_set( *found->second, aValue );
    }
    else if( row.m_source == DRC_RULE_ROW_SOURCE::BOARD_DEFAULT )
    {
        if( carrierIndex >= carrier->m_defaults.size() )
            return false;

        carrier->m_defaults[carrierIndex].m_set( *m_board, aValue );
    }
    else
    {
        return false;
    }

    Rebuild();
    return true;
}


std::optional<int> DRC_RULE_VIEW::MinimumOf( const wxString& aRuleText, DRC_CONSTRAINT_T aConstraint )
{
    DRC_RULES_PARSE_RESULT parsed = ParseDrcRulesText( aRuleText + wxS( "\n" ), wxS( "Rule View" ) );

    if( !parsed.isParsed )
        return std::nullopt;

    std::optional<int> smallest;

    for( const std::shared_ptr<DRC_RULE>& rule : parsed.rules )
    {
        for( const DRC_CONSTRAINT& constraint : rule->m_Constraints )
        {
            if( constraint.m_Type != aConstraint || !constraint.m_Value.HasMin() )
                continue;

            smallest = smallest ? std::min( *smallest, constraint.m_Value.Min() ) : constraint.m_Value.Min();
        }
    }

    return smallest;
}


std::vector<DRC_FLOOR_CHANGE> DRC_RULE_VIEW::FloorChanges( const BOARD_DESIGN_SETTINGS& aSettings ) const
{
    struct FLOOR
    {
        DRC_CONSTRAINT_T m_constraint;
        const wxChar*    m_name;
        int              m_current;
    };

    const FLOOR floors[] = { { CLEARANCE_CONSTRAINT, _HKI( "Minimum clearance" ), aSettings.m_MinClearance },
                             { HOLE_CLEARANCE_CONSTRAINT, _HKI( "Minimum hole clearance" ),
                               aSettings.m_HoleClearance } };

    std::vector<DRC_FLOOR_CHANGE> changes;

    if( !m_document )
        return changes;

    for( const FLOOR& floor : floors )
    {
        std::optional<int> smallest;

        for( const DRC_RE_LOADED_PANEL_ENTRY& entry : m_document->Entries() )
        {
            if( !entry.enabled )
                continue;

            std::optional<int> value = MinimumOf( ruleTextOf( entry ), floor.m_constraint );

            if( value )
                smallest = smallest ? std::min( *smallest, *value ) : *value;
        }

        if( smallest && *smallest < floor.m_current )
            changes.push_back( { wxGetTranslation( floor.m_name ), floor.m_current, *smallest } );
    }

    return changes;
}


std::vector<DRC_FLOOR_CHANGE> DRC_RULE_VIEW::ApplyFloors( BOARD_DESIGN_SETTINGS& aSettings ) const
{
    std::vector<DRC_FLOOR_CHANGE> changes = FloorChanges( aSettings );

    for( const DRC_FLOOR_CHANGE& change : changes )
    {
        if( change.m_name == wxGetTranslation( _HKI( "Minimum clearance" ) ) )
            aSettings.m_MinClearance = change.m_lowered;
        else
            aSettings.m_HoleClearance = change.m_lowered;
    }

    return changes;
}


// ---------------------------------------------------------------------------------------------------------------------
// The clearance matrix
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
const wxChar* const CELL_RULE_MIDDLE = wxS( " (matrix " );

/// Every pair, first kind never after the second, in matrix order
std::vector<DRC_CLEARANCE_MATRIX::PAIR> allPairs()
{
    std::vector<DRC_CLEARANCE_MATRIX::PAIR> pairs;

    for( int first = 0; first < DRC_CLEARANCE_MATRIX::OBJECT_COUNT; ++first )
    {
        for( int second = first; second < DRC_CLEARANCE_MATRIX::OBJECT_COUNT; ++second )
            pairs.push_back( { static_cast<DRC_MATRIX_OBJECT>( first ), static_cast<DRC_MATRIX_OBJECT>( second ) } );
    }

    return pairs;
}


/// The rule's own condition as the left side of an `&&`: an `||` in it must not take the cell terms with it
wxString scopeConditionOf( const wxString& aCondition )
{
    if( aCondition.Contains( wxS( "||" ) ) )
        return wxS( "(" ) + aCondition + wxS( ")" );

    return aCondition;
}


wxString cellRuleCondition( const wxString& aBaseCondition, const DRC_CLEARANCE_MATRIX::GROUP& aGroup )
{
    wxString cells = DRC_CLEARANCE_MATRIX::GroupCondition( aGroup );

    if( aBaseCondition.IsEmpty() )
        return cells;

    return scopeConditionOf( aBaseCondition ) + wxS( " && " ) + cells;
}


/// The number in `<name> (matrix <n>)`, or 0 when aName is not that name for aBaseName
int cellRuleNumber( const wxString& aName, const wxString& aBaseName )
{
    wxString prefix = aBaseName + CELL_RULE_MIDDLE;

    if( !aName.StartsWith( prefix ) || !aName.EndsWith( wxS( ")" ) ) )
        return 0;

    wxString digits = aName.Mid( prefix.length(), aName.length() - prefix.length() - 1 );
    long     number = 0;

    if( digits.IsEmpty() || !digits.IsNumber() || !digits.ToLong( &number ) || number <= 0 )
        return 0;

    return (int) number;
}


int valueOf( const DRC_RE_LOADED_PANEL_ENTRY& aEntry )
{
    auto* numeric = dynamic_cast<DRC_RE_NUMERIC_INPUT_CONSTRAINT_DATA*>( aEntry.constraintData.get() );

    return numeric ? pcbIUScale.mmToIU( numeric->GetNumericInputValue() ) : 0;
}


/// The pairs of the cell rule of aBase held by aEntry, or nothing when it is not one
std::optional<std::vector<DRC_CLEARANCE_MATRIX::PAIR>> cellRulePairs( const DRC_RE_LOADED_PANEL_ENTRY& aBase,
                                                                      const DRC_RE_LOADED_PANEL_ENTRY& aEntry )
{
    if( aEntry.panelType != MINIMUM_CLEARANCE || !aEntry.constraintData
        || !cellRuleNumber( aEntry.ruleName, aBase.ruleName ) || aEntry.layerSource != aBase.layerSource
        || aEntry.layerCondition != aBase.layerCondition )
    {
        return std::nullopt;
    }

    wxString cells = aEntry.condition;

    if( !aBase.condition.IsEmpty() )
    {
        wxString prefix = scopeConditionOf( aBase.condition ) + wxS( " && " );

        if( !cells.StartsWith( prefix ) )
            return std::nullopt;

        cells = cells.Mid( prefix.length() );
    }

    return DRC_CLEARANCE_MATRIX::ParseGroupCondition( cells );
}
} // namespace


DRC_CLEARANCE_MATRIX::DRC_CLEARANCE_MATRIX( int aValue )
{
    Fill( aValue );
}


int DRC_CLEARANCE_MATRIX::Get( DRC_MATRIX_OBJECT aFirst, DRC_MATRIX_OBJECT aSecond ) const
{
    return m_cells[static_cast<int>( aFirst )][static_cast<int>( aSecond )];
}


void DRC_CLEARANCE_MATRIX::Set( DRC_MATRIX_OBJECT aFirst, DRC_MATRIX_OBJECT aSecond, int aValue )
{
    m_cells[static_cast<int>( aFirst )][static_cast<int>( aSecond )] = aValue;
    m_cells[static_cast<int>( aSecond )][static_cast<int>( aFirst )] = aValue;
}


void DRC_CLEARANCE_MATRIX::Fill( int aValue )
{
    for( auto& row : m_cells )
    {
        for( int& cell : row )
            cell = aValue;
    }
}


void DRC_CLEARANCE_MATRIX::Follow( int aOld, int aNew )
{
    for( auto& row : m_cells )
    {
        for( int& cell : row )
        {
            if( cell == aOld )
                cell = aNew;
        }
    }
}


std::vector<DRC_CLEARANCE_MATRIX::GROUP> DRC_CLEARANCE_MATRIX::Groups( int aBase ) const
{
    std::vector<GROUP> groups;

    for( const PAIR& pair : allPairs() )
    {
        int value = Get( pair.first, pair.second );

        if( value == aBase )
            continue;

        auto it = std::find_if( groups.begin(), groups.end(),
                                [&]( const GROUP& aGroup )
                                {
                                    return aGroup.m_value == value;
                                } );

        if( it == groups.end() )
        {
            groups.push_back( { value, {} } );
            it = groups.end() - 1;
        }

        it->m_pairs.push_back( pair );
    }

    std::sort( groups.begin(), groups.end(),
               []( const GROUP& aLeft, const GROUP& aRight )
               {
                   return aLeft.m_value < aRight.m_value;
               } );

    return groups;
}


wxString DRC_CLEARANCE_MATRIX::ObjectName( DRC_MATRIX_OBJECT aObject )
{
    switch( aObject )
    {
    case DRC_MATRIX_OBJECT::TRACK: return _( "Track" );
    case DRC_MATRIX_OBJECT::SMD_PAD: return _( "SMD Pad" );
    case DRC_MATRIX_OBJECT::TH_PAD: return _( "TH Pad" );
    case DRC_MATRIX_OBJECT::VIA: return _( "Via" );
    case DRC_MATRIX_OBJECT::COPPER: return _( "Copper" );
    case DRC_MATRIX_OBJECT::TEXT: return _( "Text" );
    }

    return wxEmptyString;
}


wxString DRC_CLEARANCE_MATRIX::ObjectTerm( DRC_MATRIX_OBJECT aObject, const wxString& aVariable )
{
    switch( aObject )
    {
    case DRC_MATRIX_OBJECT::TRACK: return aVariable + wxS( ".Type == 'Track'" );
    case DRC_MATRIX_OBJECT::SMD_PAD:
        return wxString::Format( wxS( "(%s.Type == 'Pad' && %s.Pad_Type == 'SMD')" ), aVariable, aVariable );
    case DRC_MATRIX_OBJECT::TH_PAD:
        return wxString::Format( wxS( "(%s.Type == 'Pad' && %s.Pad_Type == 'Through-hole')" ), aVariable, aVariable );
    case DRC_MATRIX_OBJECT::VIA: return aVariable + wxS( ".Type == 'Via'" );
    case DRC_MATRIX_OBJECT::COPPER: return aVariable + wxS( ".Type == 'Zone'" );
    case DRC_MATRIX_OBJECT::TEXT: return aVariable + wxS( ".Type == 'Text'" );
    }

    return wxEmptyString;
}


wxString DRC_CLEARANCE_MATRIX::PairTerm( const PAIR& aPair )
{
    return wxS( "(" ) + ObjectTerm( aPair.first, wxS( "A" ) ) + wxS( " && " ) + ObjectTerm( aPair.second, wxS( "B" ) )
           + wxS( ")" );
}


wxString DRC_CLEARANCE_MATRIX::GroupCondition( const GROUP& aGroup )
{
    wxString condition;

    for( const PAIR& pair : aGroup.m_pairs )
        condition += ( condition.IsEmpty() ? wxS( "" ) : wxS( " || " ) ) + PairTerm( pair );

    return wxS( "(" ) + condition + wxS( ")" );
}


std::optional<std::vector<DRC_CLEARANCE_MATRIX::PAIR>>
DRC_CLEARANCE_MATRIX::ParseGroupCondition( const wxString& aCondition )
{
    if( !aCondition.StartsWith( wxS( "(" ) ) || !aCondition.EndsWith( wxS( ")" ) ) )
        return std::nullopt;

    wxString inner = aCondition.Mid( 1, aCondition.length() - 2 );

    std::vector<PAIR> pairs;
    wxString          rest = inner;

    while( true )
    {
        size_t   separator = rest.find( wxS( " || " ) );
        wxString term = separator == wxString::npos ? rest : rest.Left( separator );
        bool     isKnown = false;

        for( const PAIR& pair : allPairs() )
        {
            if( term == PairTerm( pair ) )
            {
                pairs.push_back( pair );
                isKnown = true;
                break;
            }
        }

        if( !isKnown )
            return std::nullopt;

        if( separator == wxString::npos )
            break;

        rest = rest.Mid( separator + 4 );
    }

    return pairs;
}


std::vector<int> DRC_CLEARANCE_MATRIX::FindRules( const DRC_RULE_DOCUMENT& aDocument, int aBaseIndex )
{
    std::vector<int> found;

    const std::vector<DRC_RE_LOADED_PANEL_ENTRY>& entries = aDocument.Entries();

    if( aBaseIndex < 0 || aBaseIndex >= (int) entries.size() || entries[aBaseIndex].panelType != MINIMUM_CLEARANCE )
        return found;

    for( size_t i = 0; i < entries.size(); ++i )
    {
        if( (int) i != aBaseIndex && cellRulePairs( entries[aBaseIndex], entries[i] ) )
            found.push_back( (int) i );
    }

    return found;
}


std::optional<DRC_CLEARANCE_MATRIX> DRC_CLEARANCE_MATRIX::Read( const DRC_RULE_DOCUMENT& aDocument, int aBaseIndex,
                                                                int aBaseValue )
{
    DRC_CLEARANCE_MATRIX matrix( aBaseValue );
    std::vector<int>     rules = FindRules( aDocument, aBaseIndex );

    if( rules.empty() )
        return std::nullopt;

    const std::vector<DRC_RE_LOADED_PANEL_ENTRY>& entries = aDocument.Entries();

    // Later in the file wins, as it does in the engine
    for( int index : rules )
    {
        std::optional<std::vector<PAIR>> pairs = cellRulePairs( entries[aBaseIndex], entries[index] );

        for( const PAIR& pair : *pairs )
            matrix.Set( pair.first, pair.second, valueOf( entries[index] ) );
    }

    return matrix;
}


int DRC_CLEARANCE_MATRIX::Write( DRC_RULE_DOCUMENT& aDocument, int aBaseIndex, const std::vector<int>& aOldRules,
                                 const DRC_CLEARANCE_MATRIX* aMatrix, int aBaseValue )
{
    if( aBaseIndex < 0 || aBaseIndex >= (int) aDocument.Entries().size() )
        return aBaseIndex;

    std::vector<int> removals = aOldRules;

    std::sort( removals.begin(), removals.end(), std::greater<int>() );

    for( int index : removals )
    {
        if( index < aBaseIndex )
            --aBaseIndex;

        aDocument.Remove( index );
    }

    if( !aMatrix )
        return aBaseIndex;

    const DRC_RE_LOADED_PANEL_ENTRY base = aDocument.Entries()[aBaseIndex];

    int number = 0;
    int at = aBaseIndex + 1;

    // A rule that has a cell's name and was not removed above is the user's own (one whose condition was edited by
    // hand): it stays, and no cell rule is given its name
    auto isNameTaken = [&aDocument]( const wxString& aName )
    {
        const std::vector<DRC_RE_LOADED_PANEL_ENTRY>& entries = aDocument.Entries();

        return std::any_of( entries.begin(), entries.end(),
                            [&aName]( const DRC_RE_LOADED_PANEL_ENTRY& aEntry )
                            {
                                return aEntry.ruleName == aName;
                            } );
    };

    for( const GROUP& group : aMatrix->Groups( aBaseValue ) )
    {
        wxString name;

        do
        {
            name = wxString::Format( wxS( "%s%s%d)" ), base.ruleName, CELL_RULE_MIDDLE, ++number );
        } while( isNameTaken( name ) );

        wxString condition = cellRuleCondition( base.condition, group );

        DRC_RE_BASE_CONSTRAINT_DATA                  identity( aDocument.NextId(), name );
        std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data =
                DRC_RULE_EDITOR_UTILS::CreateConstraintData( MINIMUM_CLEARANCE, identity );

        data->CopyFrom( *base.constraintData );
        data->SetRuleName( name );
        data->SetRuleCondition( condition );
        data->SetComment( wxEmptyString );
        data->SetIsNew( false );
        data->SetGeneratedRule( wxEmptyString );

        if( auto* numeric = dynamic_cast<DRC_RE_NUMERIC_INPUT_CONSTRAINT_DATA*>( data.get() ) )
            numeric->SetNumericInputValue( pcbIUScale.IUTomm( group.m_value ) );

        DRC_RE_LOADED_PANEL_ENTRY entry( MINIMUM_CLEARANCE, data, name, condition, base.severity, base.layerCondition );

        entry.layerSource = base.layerSource;
        entry.wasEdited = true;
        entry.enabled = base.enabled;

        aDocument.Insert( at++, entry );
    }

    return aBaseIndex;
}


bool DRC_CLEARANCE_MATRIX::IsCellRuleName( const wxString& aName )
{
    size_t middle = aName.rfind( CELL_RULE_MIDDLE );

    return middle != wxString::npos && middle > 0 && cellRuleNumber( aName, aName.Left( middle ) ) > 0;
}


int DRC_CLEARANCE_MATRIX::ValueOf( const DRC_RULE_DOCUMENT& aDocument, int aIndex )
{
    const std::vector<DRC_RE_LOADED_PANEL_ENTRY>& entries = aDocument.Entries();

    if( aIndex < 0 || aIndex >= (int) entries.size() || entries[aIndex].panelType != MINIMUM_CLEARANCE )
        return 0;

    return valueOf( entries[aIndex] );
}


int DRC_CLEARANCE_MATRIX::CopyCellRules( DRC_RULE_DOCUMENT& aDocument, int aSourceIndex, int aCopyIndex )
{
    int                                 value = ValueOf( aDocument, aSourceIndex );
    std::optional<DRC_CLEARANCE_MATRIX> matrix = Read( aDocument, aSourceIndex, value );

    if( !matrix )
        return aCopyIndex;

    return Write( aDocument, aCopyIndex, {}, &*matrix, value );
}


DRC_PRIORITY_RESULT DRC_RULE_VIEW::SetPriority( int aDocumentIndex, DRC_RULE_KIND_ID aKind, int aPriority )
{
    DRC_PRIORITY_RESULT result;

    if( !m_document || aDocumentIndex < 0 || aDocumentIndex >= (int) m_document->Entries().size() )
        return result;

    // The priority the rule has now, as a row of its kind, and the count of the kind's rules
    auto priorityOf = [this, aKind]( int aIndex )
    {
        for( const DRC_RULE_ROW& row : m_rows )
        {
            if( row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && row.m_documentIndex == aIndex
                && row.m_kind == aKind )
            {
                return row.m_priority;
            }
        }

        return 0;
    };

    int current = priorityOf( aDocumentIndex );

    if( current == 0 )
        return result;

    for( int row : RowsOfKind( aKind ) )
    {
        if( m_rows[row].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
            ++result.m_ruleCount;
    }

    if( aPriority < 1 || aPriority > result.m_ruleCount )
    {
        result.m_status = DRC_PRIORITY_RESULT::STATUS::OUT_OF_RANGE;
        return result;
    }

    const std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data = m_document->Entries()[aDocumentIndex].constraintData;
    const DRC_RULE_EDITOR_CONSTRAINT_NAME              panel = m_document->Entries()[aDocumentIndex].panelType;

    // Priority 1 is the last in the file, so a step to a better priority is a step down the file. Each step moves the
    // rule a place among the document's rules of its panel, so no walk needs more steps than the document has entries.
    int       index = aDocumentIndex;
    const int stepLimit = (int) m_document->Entries().size();

    for( int step = 0; step < stepLimit && current != aPriority; ++step )
    {
        int delta = aPriority < current ? 1 : -1;

        if( !m_document->Move( index, delta, panel ) )
            break;

        // Moving swaps entries, so the rule is found again by its data
        index = -1;

        for( size_t i = 0; i < m_document->Entries().size(); ++i )
        {
            if( m_document->Entries()[i].constraintData == data )
                index = (int) i;
        }

        Rebuild();

        if( index < 0 )
            break;

        current = priorityOf( index );

        if( current == 0 )
            break;
    }

    result.m_status = DRC_PRIORITY_RESULT::STATUS::DONE;
    result.m_documentIndex = index;
    return result;
}
