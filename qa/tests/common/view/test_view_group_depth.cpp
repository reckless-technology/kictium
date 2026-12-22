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
 * @file
 * The depths a VIEW_GROUP draws its items' layers at (#849).  A selection of many layers used to come out in front of
 * the overlay layers above its own, and so over the heads-up display.
 */

#include <algorithm>
#include <cmath>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <gal/gal_display_options.h>
#include <gal/graphics_abstraction_layer.h>
#include <gal/painter.h>
#include <layer_ids.h>
#include <view/view.h>
#include <view/view_group.h>

using namespace KIGFX;

namespace
{

/// Where the group's own layer is, and how far in front of it the next layer is
constexpr double GROUP_LAYER_DEPTH = 12.0;
constexpr double LAYER_SPACING = 1.0;


class DEPTH_GAL : public GAL
{
public:
    explicit DEPTH_GAL( GAL_DISPLAY_OPTIONS& aOptions ) :
            GAL( aOptions )
    {
    }

    double GetDepth() const { return m_layerDepth; }
};


/// Notes the depth each layer is drawn at, and can go nearer twice for its own marks as the schematic's painter does
class DEPTH_PAINTER : public PAINTER
{
public:
    DEPTH_PAINTER( DEPTH_GAL& aGal, bool aDoesAdvance ) :
            PAINTER( &aGal ),
            m_depthGal( aGal ),
            m_doesAdvance( aDoesAdvance )
    {
    }

    RENDER_SETTINGS* GetSettings() override { return nullptr; }

    bool Draw( const VIEW_ITEM* aItem [[maybe_unused]], int aLayer [[maybe_unused]] ) override
    {
        m_layerDepths.push_back( m_depthGal.GetDepth() );

        GAL_SCOPED_ATTRS scopedAttrs( m_depthGal, GAL_SCOPED_ATTRS::LAYER_DEPTH );

        if( m_doesAdvance )
        {
            m_depthGal.AdvanceDepth();
            m_depthGal.AdvanceDepth();
        }

        m_nearest = std::min( m_nearest, m_depthGal.GetDepth() );
        return true;
    }

    std::vector<double> m_layerDepths;
    double              m_nearest = GROUP_LAYER_DEPTH;

private:
    DEPTH_GAL& m_depthGal;
    bool       m_doesAdvance;
};


class MANY_LAYER_ITEM : public VIEW_ITEM
{
public:
    explicit MANY_LAYER_ITEM( int aLayerCount ) :
            m_layerCount( aLayerCount )
    {
    }

    wxString GetClass() const override { return wxT( "MANY_LAYER_ITEM" ); }

    const BOX2I ViewBBox() const override { return BOX2I( VECTOR2I( 0, 0 ), VECTOR2I( 100, 100 ) ); }

    std::vector<int> ViewGetLayers() const override
    {
        std::vector<int> layers;

        for( int layer = 0; layer < m_layerCount; ++layer )
            layers.push_back( layer );

        return layers;
    }

private:
    int m_layerCount;
};


/// Draws a group that holds one item of this many layers, and returns the painter with what it noted
DEPTH_PAINTER drawGroup( DEPTH_GAL& aGal, int aLayerCount, bool aDoesAdvance )
{
    DEPTH_PAINTER   painter( aGal, aDoesAdvance );
    VIEW            view;
    MANY_LAYER_ITEM item( aLayerCount );
    VIEW_GROUP      group;

    view.SetGAL( &aGal );
    view.SetPainter( &painter );
    group.Add( &item );

    aGal.SetLayerDepth( GROUP_LAYER_DEPTH );
    group.ViewDraw( LAYER_SELECT_OVERLAY, &view );

    BOOST_TEST( aGal.GetDepth() == GROUP_LAYER_DEPTH );
    return painter;
}

} // namespace


BOOST_AUTO_TEST_SUITE( ViewGroupDepth )


BOOST_AUTO_TEST_CASE( ManyLayersStayBehindTheNextLayer )
{
    GAL_DISPLAY_OPTIONS options;
    DEPTH_GAL           gal( options );

    for( int layerCount : { 1, 7, 8, 23, 40, 60 } )
    {
        for( bool doesAdvance : { false, true } )
        {
            BOOST_TEST_CONTEXT( layerCount << " layers, painter advances: " << doesAdvance )
            {
                const DEPTH_PAINTER painter = drawGroup( gal, layerCount, doesAdvance );

                BOOST_REQUIRE_EQUAL( painter.m_layerDepths.size(), layerCount );

                double previous = GROUP_LAYER_DEPTH;

                for( double depth : painter.m_layerDepths )
                {
                    // Smaller is nearer, and a float has to tell two layers apart
                    BOOST_TEST( static_cast<float>( depth ) < static_cast<float>( previous ) );
                    previous = depth;
                }

                BOOST_TEST( painter.m_nearest > GROUP_LAYER_DEPTH - LAYER_SPACING );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( FewLayersKeepTheirStep )
{
    GAL_DISPLAY_OPTIONS options;
    DEPTH_GAL           gal( options );
    const DEPTH_PAINTER painter = drawGroup( gal, 7, false );

    BOOST_REQUIRE_EQUAL( painter.m_layerDepths.size(), 7 );

    for( size_t ii = 0; ii < painter.m_layerDepths.size(); ++ii )
        BOOST_TEST( std::abs( painter.m_layerDepths[ii] - ( GROUP_LAYER_DEPTH - 0.1 * ( ii + 1 ) ) ) < 1e-9 );
}


BOOST_AUTO_TEST_SUITE_END()
