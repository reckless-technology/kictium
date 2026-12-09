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
 * The rules editor's OK rebuilds every pad and via only when a setting their mask or paste drawing reads has changed
 * (#491). These cases pin which settings count.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <netclass.h>
#include <pad_via_drawing_key.h>
#include <project/net_settings.h>


namespace
{

/// A fresh board, and whether the key changed since it was last asked
struct KEY_FIXTURE
{
    KEY_FIXTURE() :
            m_settings( m_board.GetDesignSettings() ),
            m_key( PadViaDrawingKey( m_board ) )
    {
    }

    bool hasKeyChanged()
    {
        std::optional<std::string> key = PadViaDrawingKey( m_board );
        const bool                 hasChanged = key != m_key;

        m_key = std::move( key );
        return hasChanged;
    }

    BOARD                      m_board;
    BOARD_DESIGN_SETTINGS&     m_settings;
    std::optional<std::string> m_key;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( PadViaDrawingKeyTests, KEY_FIXTURE )


BOOST_AUTO_TEST_CASE( BoardWithoutConditionalRulesHasAKey )
{
    BOOST_CHECK( m_key.has_value() );
    BOOST_CHECK( !hasKeyChanged() );
}


BOOST_AUTO_TEST_CASE( MaskAndPasteSettingsChangeTheKey )
{
    m_settings.m_SolderMaskExpansion += 10000;
    BOOST_CHECK( hasKeyChanged() );

    m_settings.m_SolderMaskMinWidth += 10000;
    BOOST_CHECK( hasKeyChanged() );

    m_settings.m_SolderMaskToCopperClearance += 10000;
    BOOST_CHECK( hasKeyChanged() );

    m_settings.m_SolderPasteMargin -= 10000;
    BOOST_CHECK( hasKeyChanged() );

    m_settings.m_SolderPasteMarginRatio -= 0.05;
    BOOST_CHECK( hasKeyChanged() );

    m_settings.m_AllowSoldermaskBridgesInFPs = !m_settings.m_AllowSoldermaskBridgesInFPs;
    BOOST_CHECK( hasKeyChanged() );
}


BOOST_AUTO_TEST_CASE( ViaProtectionDefaultsChangeTheKey )
{
    for( bool* setting : { &m_settings.m_TentViasFront, &m_settings.m_TentViasBack, &m_settings.m_CoverViasFront,
                           &m_settings.m_CoverViasBack, &m_settings.m_PlugViasFront, &m_settings.m_PlugViasBack,
                           &m_settings.m_CapVias, &m_settings.m_FillVias } )
    {
        *setting = !*setting;
        BOOST_CHECK( hasKeyChanged() );
    }
}


BOOST_AUTO_TEST_CASE( NetClassColorChangesTheKey )
{
    // With net colors shown, a pad or via draws in its net class's color (the default class has none of its own)
    std::shared_ptr<NETCLASS> power = std::make_shared<NETCLASS>( wxS( "Power" ) );
    m_settings.m_NetSettings->SetNetclass( power->GetName(), power );
    BOOST_CHECK( hasKeyChanged() );

    power->SetPcbColor( KIGFX::COLOR4D( 0.2, 0.4, 0.6, 1.0 ) );
    BOOST_CHECK( hasKeyChanged() );
}


BOOST_AUTO_TEST_CASE( BoardMinimumsLeaveTheKey )
{
    // The case of #491: a Board Minimum is not drawn on any mask or paste layer
    m_settings.m_MinClearance += 10000;
    m_settings.m_TrackMinWidth += 10000;
    m_settings.m_HoleClearance += 10000;
    BOOST_CHECK( !hasKeyChanged() );
}


BOOST_AUTO_TEST_SUITE_END()
