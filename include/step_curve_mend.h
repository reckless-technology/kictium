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

#ifndef STEP_CURVE_MEND_H
#define STEP_CURVE_MEND_H

/**
 * OpenCASCADE's STEP reader makes a curve periodic when the file calls it closed and its ends meet.  One with fewer
 * periodic poles than its degree needs is then read outside its knot and multiplicity arrays, by the reader itself and
 * by what follows (7.6.3 and 8.0.1; #1375).  Mend the file's entities after ReadFile() and before Transfer(): without
 * the flag such a curve stays as the file gives it, the same curve, not periodic.
 *
 * Call it wherever a STEP file is read.  The reader's files which a file refers to are read inside Transfer() and are
 * not reached.
 */

#include <algorithm>
#include <cmath>
#include <vector>

#include <BSplCLib.hxx>
#include <NCollection_Array1.hxx>
#include <Precision.hxx>
#include <StepData_Logical.hxx>
#include <StepData_StepModel.hxx>
#include <StepGeom_BSplineCurve.hxx>
#include <StepGeom_BSplineCurveWithKnots.hxx>
#include <StepGeom_BSplineCurveWithKnotsAndRationalBSplineCurve.hxx>
#include <StepGeom_UniformCurve.hxx>
#include <StepGeom_UniformCurveAndRationalBSplineCurve.hxx>

namespace STEP_CURVE_MEND
{

/**
 * The multiplicities of the distinct knots of a curve as the reader builds it, none above the degree and one.  Empty
 * for a curve whose end knots are full, which always has poles enough, and for one with no knots to tell.
 */
inline std::vector<int> multiplicities( const Handle( StepGeom_BSplineCurve ) & aCurve )
{
    std::vector<int> mults;
    Handle( StepGeom_BSplineCurveWithKnots ) withKnots = Handle( StepGeom_BSplineCurveWithKnots )::DownCast( aCurve );

    Handle( StepGeom_BSplineCurveWithKnotsAndRationalBSplineCurve ) rational =
            Handle( StepGeom_BSplineCurveWithKnotsAndRationalBSplineCurve )::DownCast( aCurve );

    if( !rational.IsNull() )
        withKnots = rational->BSplineCurveWithKnots();

    if( !withKnots.IsNull() )
    {
        double last = 0.0;

        for( int i = 1; i <= withKnots->NbKnotMultiplicities(); ++i )
        {
            const double knot = withKnots->KnotsValue( i );

            if( mults.empty() || knot - last > Epsilon( std::abs( last ) ) )
            {
                mults.push_back( withKnots->KnotMultiplicitiesValue( i ) );
                last = knot;
            }
            else
            {
                mults.back() += withKnots->KnotMultiplicitiesValue( i );
            }
        }
    }
    else if( aCurve->IsKind( STANDARD_TYPE( StepGeom_UniformCurve ) )
             || aCurve->IsKind( STANDARD_TYPE( StepGeom_UniformCurveAndRationalBSplineCurve ) ) )
    {
        // as the reader gives them knots
        mults.assign( aCurve->NbControlPointsList() + aCurve->Degree() + 1, 1 );
    }

    for( int& mult : mults )
        mult = std::min( mult, aCurve->Degree() + 1 );

    return mults;
}


/**
 * True when Geom_BSplineCurve::SetPeriodic() would leave a curve of these knot multiplicities with fewer poles than
 * OpenCASCADE's routines need: they walk back over degree + 1 knots from either end, less the end's own.
 */
inline bool isTooShortToBePeriodic( int aDegree, const std::vector<int>& aMults )
{
    if( aDegree < 2 || aMults.size() < 2 )
        return false;

    NCollection_Array1<int> mults( 1, static_cast<int>( aMults.size() ) );

    for( int i = 0; i < mults.Length(); ++i )
        mults( i + 1 ) = aMults[i];

    // SetPeriodic() keeps the knots of the curve's own range
    const int first = BSplCLib::FirstUKnotIndex( aDegree, mults );
    const int last = BSplCLib::LastUKnotIndex( aDegree, mults );

    if( first >= last )
        return true;

    const int end = std::min( aDegree, std::max( mults( first ), mults( last ) ) );
    int       poles = end;

    for( int i = first + 1; i < last; ++i )
        poles += mults( i );

    return poles + end < aDegree + 1;
}


/// Returns the number of curves mended
inline int Mend( const Handle( StepData_StepModel ) & aModel )
{
    int mended = 0;

    for( int i = 1; i <= aModel->NbEntities(); ++i )
    {
        Handle( StepGeom_BSplineCurve ) curve = Handle( StepGeom_BSplineCurve )::DownCast( aModel->Value( i ) );

        if( !curve.IsNull() && curve->ClosedCurve() != StepData_LFalse
            && isTooShortToBePeriodic( curve->Degree(), multiplicities( curve ) ) )
        {
            curve->SetClosedCurve( StepData_LFalse );
            ++mended;
        }
    }

    return mended;
}

} // namespace STEP_CURVE_MEND

#endif // STEP_CURVE_MEND_H
