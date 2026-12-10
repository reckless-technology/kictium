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

#include <boost/test/unit_test.hpp>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule.h>
#include <footprint.h>
#include <pad.h>

#include <memory>

// An item's own clearance is cached by the DRC engine and must always be the answer of the rules compiled now, however
// early or late it was first asked for (#560). Each case asks once under one rule set, compiles another, and asks
// again: the second answer must be a fresh evaluation of the new rules.

namespace
{
const int BOARD_HOLE_CLEARANCE = pcbIUScale.mmToIU( 0.22 );
const int RULE_HOLE_CLEARANCE = pcbIUScale.mmToIU( 0.5 );


struct OWN_CLEARANCE_FIXTURE
{
    OWN_CLEARANCE_FIXTURE()
    {
        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();
        settings.m_HoleClearance = BOARD_HOLE_CLEARANCE;

        // A mounting hole with no copper around it, as J19's on the Jetson AGX Thor baseboard: its own clearance is
        // the hole clearance
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        m_hole = new PAD( footprint );
        m_hole->SetAttribute( PAD_ATTRIB::NPTH );
        m_hole->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        m_hole->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 0.95 ), pcbIUScale.mmToIU( 0.95 ) ) );
        m_hole->SetDrillSize( VECTOR2I( pcbIUScale.mmToIU( 0.95 ), pcbIUScale.mmToIU( 0.95 ) ) );
        m_hole->SetLayerSet( PAD::UnplatedHoleMask() );
        footprint->Add( m_hole );
        m_board.Add( footprint );

        m_engine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
        settings.m_DRCEngine = m_engine;
    }

    ~OWN_CLEARANCE_FIXTURE() { m_board.GetDesignSettings().m_DRCEngine.reset(); }

    /// A rule set of one rule, which asks every hole for a larger clearance than the board's.
    void compileOneRule()
    {
        std::shared_ptr<DRC_RULE> rule = std::make_shared<DRC_RULE>( wxT( "hole clearance" ) );
        DRC_CONSTRAINT            constraint( HOLE_CLEARANCE_CONSTRAINT );
        constraint.Value().SetMin( RULE_HOLE_CLEARANCE );
        rule->AddConstraint( constraint );
        m_engine->InitEngine( rule );
    }

    int evaluated()
    {
        DRC_CONSTRAINT constraint = m_engine->EvalRules( HOLE_CLEARANCE_CONSTRAINT, m_hole, nullptr, F_Cu );
        return constraint.Value().HasMin() ? constraint.Value().Min() : 0;
    }

    BOARD                       m_board;
    PAD*                        m_hole = nullptr;
    std::shared_ptr<DRC_ENGINE> m_engine;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( DRCOwnClearanceCache, OWN_CLEARANCE_FIXTURE )


// The board's rules (the board minimums alone) give the hole 0.22 mm; a rule set compiled after that gives it 0.5 mm,
// and the entry cached under the board's rules must not answer for it
BOOST_AUTO_TEST_CASE( AnAnswerDoesNotOutliveItsRules )
{
    m_engine->InitEngine( wxFileName() );
    BOOST_CHECK_EQUAL( m_hole->GetOwnClearance( F_Cu ), BOARD_HOLE_CLEARANCE );

    compileOneRule();
    BOOST_CHECK_EQUAL( evaluated(), RULE_HOLE_CLEARANCE );
    BOOST_CHECK_EQUAL( m_hole->GetOwnClearance( F_Cu ), RULE_HOLE_CLEARANCE );
}


// An engine with no rules yet answers 0, as the board's own engine does while a board is loading and the editor first
// draws it; that answer must not stand once rules are compiled
BOOST_AUTO_TEST_CASE( AnAnswerBeforeAnyRulesIsNotKept )
{
    BOOST_CHECK_EQUAL( m_hole->GetOwnClearance( F_Cu ), 0 );

    compileOneRule();
    BOOST_CHECK_EQUAL( m_hole->GetOwnClearance( F_Cu ), RULE_HOLE_CLEARANCE );
}


// The parallel fill at load and a lazy query give the same answer for every layer of the hole
BOOST_AUTO_TEST_CASE( TheLoadFillAnswersAsALazyQueryDoes )
{
    m_engine->InitEngine( wxFileName() );
    m_engine->InitializeClearanceCache();

    LSET copper = m_board.GetEnabledLayers() & LSET::AllCuMask();

    for( PCB_LAYER_ID layer : copper )
    {
        const int filled = m_hole->GetOwnClearance( layer );
        m_engine->ClearClearanceCache();
        BOOST_CHECK_EQUAL( m_hole->GetOwnClearance( layer ), filled );
        BOOST_CHECK_EQUAL( filled, BOARD_HOLE_CLEARANCE );
    }
}


BOOST_AUTO_TEST_SUITE_END()
