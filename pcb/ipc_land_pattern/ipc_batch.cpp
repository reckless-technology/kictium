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

#include "ipc_batch.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <set>

#include <wx/string.h>

using namespace IPC7351;


namespace
{
/// The fields of one CSV line: commas separate them, quotes keep a comma in one, and "" is a quote inside quotes.
std::vector<std::string> splitCsvLine( const std::string& aLine )
{
    std::vector<std::string> fields;
    std::string              field;
    bool                     isQuoted = false;

    for( size_t index = 0; index < aLine.size(); ++index )
    {
        const char character = aLine[index];

        if( isQuoted )
        {
            if( character == '"' && index + 1 < aLine.size() && aLine[index + 1] == '"' )
            {
                field += '"';
                ++index;
            }
            else if( character == '"' )
            {
                isQuoted = false;
            }
            else
            {
                field += character;
            }
        }
        else if( character == '"' )
        {
            isQuoted = true;
        }
        else if( character == ',' )
        {
            fields.push_back( field );
            field.clear();
        }
        else
        {
            field += character;
        }
    }

    fields.push_back( field );
    return fields;
}


std::string trimmed( const std::string& aText )
{
    const size_t first = aText.find_first_not_of( " \t\r" );

    if( first == std::string::npos )
        return {};

    return aText.substr( first, aText.find_last_not_of( " \t\r" ) - first + 1 );
}


std::string lowered( std::string aText )
{
    std::transform( aText.begin(), aText.end(), aText.begin(),
                    []( unsigned char aCharacter )
                    {
                        return static_cast<char>( std::tolower( aCharacter ) );
                    } );
    return aText;
}


/// One footprint's fields by column name, with what goes wrong while reading them
class ROW_READER
{
public:
    ROW_READER( const std::vector<std::string>& aHeader, const std::vector<std::string>& aFields,
                std::vector<std::string>& aErrors ) :
            m_errors( aErrors )
    {
        for( size_t column = 0; column < aHeader.size(); ++column )
        {
            if( column < aFields.size() )
                m_values[aHeader[column]] = trimmed( aFields[column] );
        }
    }

    /// The column's text, empty when the column is missing or blank
    std::string Text( const std::string& aColumn ) const
    {
        auto it = m_values.find( aColumn );
        return it == m_values.end() ? std::string() : it->second;
    }

    bool Has( const std::string& aColumn ) const { return !Text( aColumn ).empty(); }

    /// A number in millimeters in the C form ("0.5"), whatever the locale
    std::optional<double> Number( const std::string& aColumn, bool aIsRequired )
    {
        const std::string text = Text( aColumn );

        if( text.empty() )
        {
            if( aIsRequired )
                m_errors.push_back( "The column " + aColumn + " is missing or empty." );

            return std::nullopt;
        }

        double value = 0.0;

        if( !wxString::FromUTF8( text ).ToCDouble( &value ) || !std::isfinite( value ) )
        {
            m_errors.push_back( aColumn + " is not a number: " + text + "." );
            return std::nullopt;
        }

        return value;
    }

    /// A whole number of pins
    void Count( const std::string& aColumn, int& aCount )
    {
        std::optional<double> value = Number( aColumn, true );

        if( !value )
            return;

        if( *value < 0 || *value >= 1000 || *value != std::floor( *value ) )
        {
            m_errors.push_back( aColumn + " is not a whole number of pins: " + Text( aColumn ) + "." );
            return;
        }

        aCount = static_cast<int>( *value );
    }

    /// A toleranced dimension from its <letter>_min and <letter>_max columns
    void Range( const std::string& aLetter, TOLERANCED_VALUE& aValue )
    {
        std::optional<double> minimum = Number( aLetter + "_min", true );
        std::optional<double> maximum = Number( aLetter + "_max", true );

        if( !minimum || !maximum )
            return;

        if( *minimum > *maximum )
        {
            m_errors.push_back( aLetter + "_min is greater than " + aLetter + "_max." );
            return;
        }

        aValue = TOLERANCED_VALUE::Range( *minimum, *maximum );
    }

    /// A number with no tolerance, kept as it is when the column is optional and empty
    void Exact( const std::string& aColumn, double& aValue, bool aIsRequired )
    {
        if( std::optional<double> value = Number( aColumn, aIsRequired ) )
            aValue = *value;
    }

private:
    std::map<std::string, std::string> m_values;
    std::vector<std::string>&          m_errors;
};


std::optional<PACKAGE_FAMILY> familyFromName( const std::string& aName )
{
    const std::string name = lowered( aName );

    if( name == "chip" )
        return PACKAGE_FAMILY::CHIP;

    if( name == "soic" )
        return PACKAGE_FAMILY::SOIC;

    if( name == "qfn" )
        return PACKAGE_FAMILY::QFN;

    if( name == "qfp" )
        return PACKAGE_FAMILY::QFP;

    return std::nullopt;
}


/// One footprint's row, read into the model of its family
IPC_BATCH_ROW readRow( int aLine, const std::vector<std::string>& aHeader, const std::vector<std::string>& aFields )
{
    IPC_BATCH_ROW row;
    row.m_line = aLine;

    ROW_READER reader( aHeader, aFields, row.m_errors );

    std::optional<PACKAGE_FAMILY> family = familyFromName( reader.Text( "Family" ) );

    if( !family )
    {
        row.m_errors.push_back( "Family must be Chip, SOIC, QFN or QFP, not \"" + reader.Text( "Family" ) + "\"." );
        return row;
    }

    row.m_model = IPC_WIZARD_MODEL::ForFamily( *family );
    row.m_model.m_nameOverride = reader.Text( "Name" );

    // What every family has: the density level, the process tolerances and the courtyard
    if( reader.Has( "Density" ) )
    {
        const std::string density = lowered( reader.Text( "Density" ) );

        if( density == "least" )
            row.m_model.m_options.m_density = DENSITY_LEVEL::LEAST;
        else if( density == "nominal" )
            row.m_model.m_options.m_density = DENSITY_LEVEL::NOMINAL;
        else if( density == "most" )
            row.m_model.m_options.m_density = DENSITY_LEVEL::MOST;
        else
            row.m_errors.push_back( "Density must be Least, Nominal or Most, not \"" + reader.Text( "Density" )
                                    + "\"." );
    }

    reader.Exact( "F", row.m_model.m_options.m_process.m_fabrication, false );
    reader.Exact( "P", row.m_model.m_options.m_process.m_placement, false );

    if( reader.Has( "Courtyard" ) )
    {
        row.m_model.m_options.m_overrideCourtyardExcess = true;
        reader.Exact( "Courtyard", row.m_model.m_options.m_courtyardExcess, true );
    }

    if( *family == PACKAGE_FAMILY::CHIP )
    {
        CHIP_SPEC& chip = row.m_model.m_chip;

        if( reader.Has( "Type" ) )
        {
            const std::string type = lowered( reader.Text( "Type" ) );

            if( type == "r" || type == "c" )
                chip.m_prefix = type == "r" ? "R" : "C";
            else
                row.m_errors.push_back( "Type must be R or C, not \"" + reader.Text( "Type" ) + "\"." );
        }

        // The size codes name the footprint, so a row without them must name it itself
        chip.m_imperialCode = reader.Text( "Imperial" );
        chip.m_metricCode = reader.Text( "Metric" );

        if( row.m_model.m_nameOverride.empty() && ( chip.m_imperialCode.empty() || chip.m_metricCode.empty() ) )
            row.m_errors.push_back( "A chip needs Imperial and Metric, or a Name." );

        reader.Range( "L", chip.m_bodyLength );
        reader.Range( "W", chip.m_bodyWidth );
        reader.Range( "T", chip.m_terminalLength );
    }
    else
    {
        LEADED_SPEC& leaded = row.m_model.m_leaded;

        if( reader.Has( "Package" ) )
            leaded.m_package = reader.Text( "Package" );

        if( *family == PACKAGE_FAMILY::SOIC )
        {
            leaded.m_pinsX = 0;
            reader.Count( "Pins", leaded.m_pinsY );
        }
        else
        {
            reader.Count( "PinsAcross", leaded.m_pinsX );
            reader.Count( "PinsDown", leaded.m_pinsY );
        }

        reader.Exact( "e", leaded.m_pitch, true );
        reader.Range( "D", leaded.m_bodyY );
        reader.Range( "E1", leaded.m_bodyX );

        if( *family != PACKAGE_FAMILY::QFN )
        {
            reader.Range( "E", leaded.m_overallX );

            // A dual package has the same lead span down as across
            if( *family == PACKAGE_FAMILY::QFP )
                reader.Range( "D1", leaded.m_overallY );
            else
                leaded.m_overallY = leaded.m_overallX;
        }

        reader.Range( "L", leaded.m_leadLength );
        reader.Range( "b", leaded.m_leadWidth );

        if( *family == PACKAGE_FAMILY::QFN )
        {
            // An exposed pad when its size is given, unless EP says no
            const std::string exposed = lowered( reader.Text( "EP" ) );
            const bool        isSaidNo = exposed == "no" || exposed == "0" || exposed == "false";

            leaded.m_hasExposedPad = !isSaidNo && ( reader.Has( "D2" ) || reader.Has( "E2" ) || !exposed.empty() );

            if( leaded.m_hasExposedPad )
            {
                reader.Exact( "D2", leaded.m_exposedPadX, true );
                reader.Exact( "E2", leaded.m_exposedPadY, true );
            }
        }
    }

    // The wizard's own checks, once the row's values are all read
    if( row.m_errors.empty() )
    {
        for( const std::string& error : row.m_model.Validate() )
            row.m_errors.push_back( error );
    }

    return row;
}
} // namespace


std::string IPC_BATCH_ROW::Name() const
{
    if( !m_model.m_nameOverride.empty() )
        return m_model.m_nameOverride;

    return IsValid() ? m_model.Build().m_name : std::string();
}


int IPC_BATCH::ValidCount() const
{
    return static_cast<int>( std::count_if( m_rows.begin(), m_rows.end(),
                                            []( const IPC_BATCH_ROW& aRow )
                                            {
                                                return aRow.IsValid();
                                            } ) );
}


IPC_BATCH ReadIpcBatch( const std::string& aText )
{
    IPC_BATCH                  batch;
    std::vector<std::string>   header;
    std::map<std::string, int> nameLines;
    int                        lineNumber = 0;
    size_t                     start = 0;

    while( start <= aText.size() )
    {
        size_t end = aText.find( '\n', start );

        if( end == std::string::npos )
            end = aText.size();

        const std::string line = trimmed( aText.substr( start, end - start ) );
        start = end + 1;
        ++lineNumber;

        if( line.empty() || line.front() == '#' )
            continue;

        std::vector<std::string> fields = splitCsvLine( line );

        if( header.empty() )
        {
            for( const std::string& field : fields )
                header.push_back( trimmed( field ) );

            if( std::find( header.begin(), header.end(), "Family" ) == header.end() )
            {
                batch.m_errors.push_back( "The first line must name the columns, Family among them." );
                return batch;
            }

            continue;
        }

        IPC_BATCH_ROW row = readRow( lineNumber, header, fields );

        // Two rows may not make footprints of one name
        if( row.IsValid() )
        {
            const std::string name = row.Name();
            auto [it, isNew] = nameLines.emplace( name, lineNumber );

            if( !isNew )
            {
                row.m_errors.push_back( "The name " + name + " is already given by line " + std::to_string( it->second )
                                        + "." );
            }
        }

        batch.m_rows.push_back( std::move( row ) );
    }

    if( header.empty() )
        batch.m_errors.push_back( "The file is empty: its first line must name the columns." );

    return batch;
}
