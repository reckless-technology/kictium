/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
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
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <drc/drc_violation_overlay.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <unordered_map>
#include <vector>

#include <board.h>
#include <board_item.h>
#include <convert_basic_shapes_to_polygon.h>
#include <footprint.h>
#include <font/text_attributes.h>
#include <gal/graphics_abstraction_layer.h>
#include <geometry/eda_angle.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <layer_ids.h>
#include <math/util.h>
#include <pad.h>
#include <pcb_marker.h>
#include <zone.h>
#include <view/view.h>

#include <drc/drc_violation_text.h>
#include <drc/rule_editor/drc_rule_kinds.h>


namespace
{
/// The glyph size of the gap text, in screen pixels, and how wide a character of the overlay text is in glyph sizes
constexpr double GLYPH_HEIGHT = 9.5;
constexpr double CHARACTER_ADVANCE = 0.82;

/// The most symbols or dots drawn on one object, so a huge zone cannot stall a redraw
constexpr int MAXIMUM_MARKS_PER_OBJECT = 6000;

double linearized( double aChannel )
{
    return aChannel <= 0.04045 ? aChannel / 12.92 : std::pow( ( aChannel + 0.055 ) / 1.055, 2.4 );
}


void hashCombine( size_t& aSeed, size_t aValue )
{
    aSeed ^= aValue + 0x9e3779b9 + ( aSeed << 6 ) + ( aSeed >> 2 );
}


/// The shape of an item on a layer, falling back to its box for what has no outline of its own
SHAPE_POLY_SET shapeOf( const BOARD_ITEM& aItem, PCB_LAYER_ID aLayer )
{
    SHAPE_POLY_SET shape;

    // A zone is the copper it filled, not the outline it was drawn with
    if( aItem.Type() == PCB_ZONE_T && static_cast<const ZONE&>( aItem ).HasFilledPolysForLayer( aLayer ) )
        return *static_cast<const ZONE&>( aItem ).GetFilledPolysList( aLayer );

    if( aItem.Type() != PCB_FOOTPRINT_T && aItem.Type() != PCB_GROUP_T )
        aItem.TransformShapeToPolygon( shape, aLayer, 0, ARC_LOW_DEF, ERROR_INSIDE );

    if( shape.OutlineCount() == 0 )
    {
        const BOX2I box = aItem.GetBoundingBox();

        shape.NewOutline();
        shape.Append( box.GetLeft(), box.GetTop() );
        shape.Append( box.GetRight(), box.GetTop() );
        shape.Append( box.GetRight(), box.GetBottom() );
        shape.Append( box.GetLeft(), box.GetBottom() );
    }

    return shape;
}


/**
 * Which points of a shape's horizontal lines are inside it, for the overlay's marks.  Asking the shape point by point
 * walks every edge of a zone's fill for each mark, thousands of times per redraw; here each line's crossings with the
 * edges are found once, and a point is inside when an odd number of them lie to its left (the outlines of a fill or an
 * item do not overlap, and holes are inside their outlines).
 */
class ROW_CROSSINGS
{
public:
    explicit ROW_CROSSINGS( const SHAPE_POLY_SET& aShape ) :
            m_shape( aShape )
    {
    }

    bool IsInside( const VECTOR2D& aPoint )
    {
        const std::vector<double>& crossings = at( aPoint.y );
        const auto                 left = std::lower_bound( crossings.begin(), crossings.end(), aPoint.x );

        return ( left - crossings.begin() ) % 2 == 1;
    }

private:
    const std::vector<double>& at( double aY )
    {
        auto found = m_rows.find( aY );

        if( found != m_rows.end() )
            return found->second;

        std::vector<double>& crossings = m_rows[aY];

        for( int outline = 0; outline < m_shape.OutlineCount(); ++outline )
        {
            for( int ring = 0; ring < m_shape.HoleCount( outline ) + 1; ++ring )
            {
                const SHAPE_LINE_CHAIN& chain =
                        ring == 0 ? m_shape.COutline( outline ) : m_shape.CHole( outline, ring - 1 );
                const int count = chain.PointCount();

                for( int ii = 0; ii < count; ++ii )
                {
                    const VECTOR2I& from = chain.CPoint( ii );
                    const VECTOR2I& to = chain.CPoint( ( ii + 1 ) % count );

                    if( ( from.y > aY ) != ( to.y > aY ) )
                        crossings.push_back( from.x + ( aY - from.y ) * ( to.x - from.x ) / double( to.y - from.y ) );
                }
            }
        }

        std::sort( crossings.begin(), crossings.end() );
        return crossings;
    }

    const SHAPE_POLY_SET&                           m_shape;
    std::unordered_map<double, std::vector<double>> m_rows;
};
} // namespace


double DRC_VIOLATION_OVERLAY::RelativeLuminance( const KIGFX::COLOR4D& aColor )
{
    return 0.2126 * linearized( aColor.r ) + 0.7152 * linearized( aColor.g ) + 0.0722 * linearized( aColor.b );
}


double DRC_VIOLATION_OVERLAY::ContrastRatio( const KIGFX::COLOR4D& aFirst, const KIGFX::COLOR4D& aSecond )
{
    const double first = RelativeLuminance( aFirst );
    const double second = RelativeLuminance( aSecond );

    return ( std::max( first, second ) + 0.05 ) / ( std::min( first, second ) + 0.05 );
}


KIGFX::COLOR4D DRC_VIOLATION_OVERLAY::PatternColor( const KIGFX::COLOR4D& aDrcColor, const KIGFX::COLOR4D& aBackground )
{
    if( ContrastRatio( aDrcColor, aBackground ) >= MINIMUM_CONTRAST )
        return aBackground.WithAlpha( 1.0 );

    return ContrastRatio( aDrcColor, KIGFX::COLOR4D::BLACK ) >= ContrastRatio( aDrcColor, KIGFX::COLOR4D::WHITE )
                   ? KIGFX::COLOR4D::BLACK
                   : KIGFX::COLOR4D::WHITE;
}


std::vector<KIID> DRC_VIOLATION_OVERLAY::ViolatorsOf( const DRC_VIOLATION_INDEX& aIndex )
{
    std::vector<KIID> violators;
    std::set<KIID>    seen;

    for( const PCB_MARKER* marker : aIndex.Markers() )
    {
        std::shared_ptr<DRC_ITEM> record = DRC_VIOLATION_INDEX::RecordOf( marker );

        // Only geometric violations are shown on the board; the others stay in the Messages panel and as the glyph
        if( !record || !DRC_RULE_KINDS::IsGeometricViolation( record->GetErrorCode() ) )
            continue;

        for( const KIID& id : record->GetIDs() )
        {
            if( id != niluuid && seen.insert( id ).second )
                violators.push_back( id );
        }
    }

    return violators;
}


std::optional<wxString> DRC_VIOLATION_OVERLAY::GapText( const DRC_ITEM& aViolation, EDA_UNITS aUnits )
{
    if( !aViolation.GetMeasurement().has_value() )
        return std::nullopt;

    const DRC_MEASUREMENT& measurement = *aViolation.GetMeasurement();

    if( measurement.m_type != DRC_MEASUREMENT::TYPE::DISTANCE )
        return std::nullopt;

    // A gap lies between two objects
    int objects = 0;

    for( const KIID& id : aViolation.GetIDs() )
        objects += id != niluuid ? 1 : 0;

    if( objects < 2 )
        return std::nullopt;

    return wxString( measurement.m_actual > measurement.m_required ? wxS( "> " ) : wxS( "< " ) )
           + DRC_VIOLATION_TEXT::FormatLength( measurement.m_required, aUnits );
}


DRC_VIOLATION_OVERLAY::PATTERN DRC_VIOLATION_OVERLAY::PatternFor( double aWidthPixels, double aHeightPixels )
{
    return std::min( aWidthPixels, aHeightPixels ) >= LARGE_OBJECT_PIXELS ? PATTERN::CIRCLES_WITH_CROSSES
                                                                          : PATTERN::DOTS_AND_OUTLINE;
}


DRC_VIOLATION_OVERLAY::DRC_VIOLATION_OVERLAY() :
        m_board( nullptr ),
        m_units( EDA_UNITS::MILS ),
        m_drcColor( KIGFX::COLOR4D::BLACK ),
        m_background( KIGFX::COLOR4D::BLACK ),
        m_signature( 0 )
{
}


size_t DRC_VIOLATION_OVERLAY::signatureOf( const BOARD* aBoard, bool aIsVisible, EDA_UNITS aUnits,
                                           const KIGFX::COLOR4D& aDrcColor, const KIGFX::COLOR4D& aBackground ) const
{
    size_t signature = std::hash<const void*>()( aBoard );

    hashCombine( signature, aIsVisible );
    hashCombine( signature, static_cast<size_t>( aUnits ) );
    hashCombine( signature, std::hash<double>()( aDrcColor.r + 3.0 * aDrcColor.g + 5.0 * aDrcColor.b ) );
    hashCombine( signature, std::hash<double>()( aBackground.r + 3.0 * aBackground.g + 5.0 * aBackground.b ) );

    if( aBoard )
    {
        for( const PCB_MARKER* marker : aBoard->Markers() )
        {
            hashCombine( signature, std::hash<KIID>()( marker->m_Uuid ) );
            hashCombine( signature, marker->IsExcluded() );
            hashCombine( signature, std::hash<const void*>()( marker->GetRCItem().get() ) );
            hashCombine( signature, std::hash<double>()( marker->GetPosition().x * 31.0 + marker->GetPosition().y ) );
        }
    }

    return signature;
}


bool DRC_VIOLATION_OVERLAY::Refresh( const BOARD* aBoard, bool aIsVisible, EDA_UNITS aUnits,
                                     const KIGFX::COLOR4D& aDrcColor, const KIGFX::COLOR4D& aBackground )
{
    const size_t signature = signatureOf( aBoard, aIsVisible, aUnits, aDrcColor, aBackground );

    if( signature == m_signature && aBoard == m_board )
        return false;

    m_signature = signature;
    m_board = aBoard;
    m_units = aUnits;
    m_drcColor = aDrcColor;
    m_background = aBackground;

    m_index.Rebuild( aIsVisible ? aBoard : nullptr );
    m_violatorList.clear();
    m_violators.clear();
    m_shownIds.clear();

    std::set<KIID> seen;

    for( const KIID& id : ViolatorsOf( m_index ) )
    {
        const BOARD_ITEM* item = aBoard ? aBoard->ResolveItem( id, true ) : nullptr;

        if( !item || item->Type() == PCB_MARKER_T )
            continue;

        // A violation of a whole footprint (a library issue, say) is shown on the footprint's pads, the copper it is
        // made of: the same recolor and pattern as any copper object, and no box of dots over its courtyard
        if( item->Type() == PCB_FOOTPRINT_T )
        {
            for( const PAD* pad : static_cast<const FOOTPRINT*>( item )->Pads() )
            {
                if( seen.insert( pad->m_Uuid ).second )
                    m_violatorList.push_back( pad->m_Uuid );

                m_shownIds.insert( id );
            }
        }
        else
        {
            if( seen.insert( id ).second )
                m_violatorList.push_back( id );

            m_shownIds.insert( id );
        }
    }

    m_violators = std::unordered_set<KIID>( m_violatorList.begin(), m_violatorList.end() );

    return true;
}


const BOX2I DRC_VIOLATION_OVERLAY::ViewBBox() const
{
    BOX2I everything;
    everything.SetMaximum();
    return everything;
}


std::vector<int> DRC_VIOLATION_OVERLAY::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


double DRC_VIOLATION_OVERLAY::ViewGetLOD( int aLayer [[maybe_unused]], const KIGFX::VIEW* aView [[maybe_unused]] ) const
{
    return m_violators.empty() ? LOD_HIDE : LOD_SHOW;
}


void DRC_VIOLATION_OVERLAY::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    if( !m_board || m_violators.empty() )
        return;


    KIGFX::GAL* gal = aView->GetGAL();

    // One pixel in world units, and the part of the board in view
    const double pixel = std::abs( aView->ToWorld( VECTOR2D( 1.0, 1.0 ), false ).x );
    const BOX2D  viewport = aView->GetViewport();

    const KIGFX::COLOR4D patternColor = PatternColor( m_drcColor, m_background );

    gal->SetIsFill( false );
    gal->SetIsStroke( true );
    gal->SetStrokeColor( patternColor );
    gal->SetFillColor( patternColor );
    gal->SetLineWidth( static_cast<float>( pixel ) );

    for( const KIID& id : m_violatorList )
    {
        const BOARD_ITEM* item = m_board->ResolveItem( id, true );

        if( !item || item->Type() == PCB_MARKER_T )
            continue;

        PCB_LAYER_ID layer = item->GetLayer();

        if( layer == UNDEFINED_LAYER || !aView->IsLayerVisible( layer ) )
            continue;

        const BOX2I itemBox = item->GetBoundingBox();

        if( !viewport.Intersects( BOX2D( itemBox.GetPosition(), itemBox.GetSize() ) ) )
            continue;

        SHAPE_POLY_SET shape = shapeOf( *item, layer );
        const BOX2I    box = shape.BBox();
        const VECTOR2D centre = box.Centre();

        // Only the part of the object in view needs marks
        const BOX2D area = BOX2D( box.GetPosition(), box.GetSize() ).Intersect( viewport );

        if( area.GetWidth() <= 0 || area.GetHeight() <= 0 )
            continue;

        ROW_CROSSINGS rows( shape );

        auto isInside = [&]( const VECTOR2D& aPoint )
        {
            return rows.IsInside( aPoint );
        };

        bool isDrawn = false;

        if( PatternFor( box.GetWidth() / pixel, box.GetHeight() / pixel ) == PATTERN::CIRCLES_WITH_CROSSES )
        {
            const double cell = CELL_PIXELS * pixel;
            const double radius = CIRCLE_RADIUS_PIXELS * pixel;
            const double arm = radius * 0.7;

            const int minI = static_cast<int>( std::floor( ( area.GetLeft() - centre.x ) / cell ) );
            const int maxI = static_cast<int>( std::ceil( ( area.GetRight() - centre.x ) / cell ) );
            const int minJ = static_cast<int>( std::floor( ( area.GetTop() - centre.y ) / cell ) );
            const int maxJ = static_cast<int>( std::ceil( ( area.GetBottom() - centre.y ) / cell ) );

            int drawn = 0;

            for( int i = minI; i <= maxI && drawn < MAXIMUM_MARKS_PER_OBJECT; ++i )
            {
                for( int j = minJ; j <= maxJ && drawn < MAXIMUM_MARKS_PER_OBJECT; ++j )
                {
                    const VECTOR2D at( centre.x + i * cell, centre.y + j * cell );

                    // The circle is drawn only where all of it is on the object
                    if( !isInside( at ) || !isInside( at + VECTOR2D( radius, 0 ) )
                        || !isInside( at - VECTOR2D( radius, 0 ) ) || !isInside( at + VECTOR2D( 0, radius ) )
                        || !isInside( at - VECTOR2D( 0, radius ) ) )
                    {
                        continue;
                    }

                    gal->DrawCircle( at, radius );
                    gal->DrawLine( at - VECTOR2D( arm, arm ), at + VECTOR2D( arm, arm ) );
                    gal->DrawLine( at - VECTOR2D( arm, -arm ), at + VECTOR2D( arm, -arm ) );
                    ++drawn;
                    isDrawn = true;
                }
            }
        }

        if( !isDrawn )
        {
            // The fine pattern: dots on a lattice, and a background-colored outline one pixel wide
            const double cell = DOT_PIXELS * pixel;

            const int minI = static_cast<int>( std::floor( ( area.GetLeft() - centre.x ) / cell ) );
            const int maxI = static_cast<int>( std::ceil( ( area.GetRight() - centre.x ) / cell ) );
            const int minJ = static_cast<int>( std::floor( ( area.GetTop() - centre.y ) / cell ) );
            const int maxJ = static_cast<int>( std::ceil( ( area.GetBottom() - centre.y ) / cell ) );

            int drawn = 0;

            gal->SetIsFill( true );
            gal->SetIsStroke( false );

            for( int i = minI; i <= maxI && drawn < MAXIMUM_MARKS_PER_OBJECT; ++i )
            {
                for( int j = minJ; j <= maxJ && drawn < MAXIMUM_MARKS_PER_OBJECT; ++j )
                {
                    const VECTOR2D at( centre.x + i * cell, centre.y + j * cell );

                    if( !isInside( at ) )
                        continue;

                    gal->DrawRectangle( at - VECTOR2D( pixel, pixel ) / 2.0, at + VECTOR2D( pixel, pixel ) / 2.0 );
                    ++drawn;
                }
            }

            gal->SetIsFill( false );
            gal->SetIsStroke( true );

            for( int outline = 0; outline < shape.OutlineCount(); ++outline )
            {
                for( int ring = 0; ring < shape.HoleCount( outline ) + 1; ++ring )
                    gal->DrawPolyline( ring == 0 ? shape.COutline( outline ) : shape.CHole( outline, ring - 1 ) );
            }
        }
    }

    // The required value, at the gap, where it is long enough on the screen to read
    const KIGFX::COLOR4D textColor =
            ContrastRatio( m_background, KIGFX::COLOR4D::WHITE ) >= ContrastRatio( m_background, KIGFX::COLOR4D::BLACK )
                    ? KIGFX::COLOR4D::WHITE
                    : KIGFX::COLOR4D::BLACK;

    for( const PCB_MARKER* marker : m_index.Markers() )
    {
        std::shared_ptr<DRC_ITEM> record = DRC_VIOLATION_INDEX::RecordOf( marker );

        if( !record || !record->GetMeasurement().has_value() )
            continue;

        std::optional<wxString> text = GapText( *record, m_units );

        const double width = text ? text->length() * CHARACTER_ADVANCE * GLYPH_HEIGHT * pixel : 0.0;

        // Up close only: the text is written along the gap, so the gap must be as long as the text on the screen
        if( !text || record->GetMeasurement()->m_required < width
            || !viewport.Contains( VECTOR2D( marker->GetPosition() ) ) )
        {
            continue;
        }

        const double   height = GLYPH_HEIGHT * 1.4 * pixel;
        const VECTOR2D at = VECTOR2D( marker->GetPosition() ) - VECTOR2D( width / 2.0, height / 2.0 );

        // A backing in the canvas color keeps the text legible over whatever is under it
        gal->SetIsFill( true );
        gal->SetIsStroke( false );
        gal->SetFillColor( m_background.WithAlpha( 0.85 ) );
        gal->DrawRectangle( at - VECTOR2D( 2 * pixel, 2 * pixel ),
                            at + VECTOR2D( width + 2 * pixel, height + 2 * pixel ) );

        gal->AdvanceDepth();
        gal->ResetTextAttributes();
        gal->SetGlyphSize( VECTOR2I( KiROUND( GLYPH_HEIGHT * pixel ), KiROUND( GLYPH_HEIGHT * pixel ) ) );
        gal->SetHorizontalJustify( GR_TEXT_H_ALIGN_LEFT );
        gal->SetVerticalJustify( GR_TEXT_V_ALIGN_TOP );
        gal->SetFontBold( false );
        gal->SetStrokeColor( textColor );
        gal->SetFillColor( textColor );
        gal->BitmapText( *text, VECTOR2I( KiROUND( at.x ), KiROUND( at.y ) ), ANGLE_HORIZONTAL );
        gal->ResetTextAttributes();
    }
}
