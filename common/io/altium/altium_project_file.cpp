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

#include <io/altium/altium_project_file.h>

#include <ki_exception.h>

#include <wx/crt.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>

#include <set>


std::string ALTIUM_PROJECT_FILE::UniqueId( const std::string& aSeed )
{
    uint32_t hash = 2166136261u;

    for( char ch : aSeed )
        hash = ( hash ^ static_cast<uint8_t>( ch ) ) * 16777619u;

    std::string id;

    for( int i = 0; i < 8; i++ )
    {
        id.push_back( 'A' + hash % 26 );
        hash = hash / 26 + ( hash << 5 ) * 7 + i;
    }

    return id;
}


static std::string rulesText( const ALTIUM_PROJECT_FILE::ERC_LEVELS& aLevels );


static std::string headerText( const ALTIUM_PROJECT_FILE::ERC_LEVELS& aLevels )
{
    std::string text;

    auto line = [&text]( const std::string& aLine )
    {
        text += aLine;
        text += "\r\n";
    };

    line( "[Design]" );
    line( "Version=1.0" );
    // hierarchical: labels and ports stay on their sheet. Automatic takes a flat scope for a design without sheet
    // entries, which joins names that KiCad keeps apart and loads a sheet used twice only once
    line( "HierarchyMode=2" );
    line( "ChannelRoomNamingStyle=0" );
    line( "OpenOutputs=1" );
    line( "ArchiveProject=0" );
    line( "TimestampOutput=0" );
    line( "SeparateFolders=0" );
    line( "AllowPortNetNames=0" );
    line( "AllowSheetEntryNetNames=1" );
    line( "AppendSheetNumberToLocalNets=0" );
    line( "NetlistSinglePinNets=0" );
    line( "DefaultConfiguration=Default Configuration" );
    line( "UserID=0xFFFFFFFF" );
    line( "DefaultPcbProtel=1" );
    line( "ReorderDocumentsOnCompile=1" );
    // nets by their sheet path: otherwise Altium gives some nets of a hierarchy another net's name
    line( "NameNetsHierarchically=1" );
    line( "PowerPortNamesTakePriority=0" );
    line( "" );
    line( "[Preferences]" );
    line( "PrefsVaultGUID=" );
    line( "PrefsRevisionGUID=" );
    line( "" );
    return text + rulesText( aLevels );
}


/**
 * The project's electrical rules as Altium writes them when it saves a project it has not been told otherwise about:
 * the level of each violation (0 no report, 1 warning, 2 error, 3 fatal) and the connection matrix of pin types.
 * A project that lacks them is compiled by other rules than the original's: pins that go unconnected, outputs that
 * share a net and nets of one pin were reported by the original and not by the export, or the other way round.
 *
 * Type59 (a net of one pin) is written at 2, an error, as the newer originals have
 * them: Altium's own default for a project with no section is an error too, and the six older originals that turn
 * them off turn off checks KiCad keeps no level for, so no export can say whether a design meant it. A design that
 * has a net of one pin is therefore reported, which is safer than a silence the original never asked for.
 */
static std::string rulesText( const ALTIUM_PROJECT_FILE::ERC_LEVELS& aLevels )
{
    static const int levels[100] = { 1, 1, 2, 1, 2, 2, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2,
                                     2, 2, 1, 1, 1, 1, 2, 2, 2, 1, 2, 1, 2, 2, 2, 0, 2, 1, 1, 2, 1, 2, 2, 1, 2,
                                     1, 1, 1, 1, 1, 2, 1, 1, 2, 1, 2, 2, 1, 0, 2, 3, 2, 2, 2, 2, 2, 2, 2, 1, 2,
                                     1, 1, 1, 1, 2, 3, 3, 3, 3, 3, 2, 2, 2, 1, 1, 3, 3, 2, 2, 2, 2, 2, 0, 1, 2 };
    static const char* const matrix[17] = { "NNNNNNNNNNNWNNNWW", "NNWNNNNWWWNWNWNWN", "NWEENEEEENEWNEEWN",
                                            "NNENNNWEENNWNENWN", "NNNNNNNNNNNNNNNNN", "NNENNNNEENNWNENWN",
                                            "NNEWNNWEENNWNENWN", "NWEENEENEEENNEENN", "NWEENEEEENEWNEEWW",
                                            "NWNNNNNENNEWNNEWN", "NNENNNNEEENWNENWN", "WWWWNWWNWWWNWWWNN",
                                            "NNNNNNNNNNNWNNNWW", "NWEENEEEENEWNEEWW", "NNENNNNEEENWNENWW",
                                            "WWWWNWWNWWWNWWWNW", "WNNNNNNNWNNNWWWWN" };

    std::string text = "[Electrical Rules Check]\r\n";

    for( int i = 0; i < 100; i++ )
    {
        auto level = aLevels.find( i + 1 );
        text += "Type" + std::to_string( i + 1 ) + "="
                + std::to_string( level == aLevels.end() ? levels[i] : level->second ) + "\r\n";
    }

    text += "\r\n[ERC Connection Matrix]\r\n";

    for( int i = 0; i < 17; i++ )
        text += "L" + std::to_string( i + 1 ) + "=" + matrix[i] + "\r\n";

    return text + "\r\n";
}


static std::string documentText( size_t aNumber, const wxString& aDocument )
{
    std::string text;
    std::string path( aDocument.utf8_str() );

    auto line = [&text]( const std::string& aLine )
    {
        text += aLine;
        text += "\r\n";
    };

    line( "[Document" + std::to_string( aNumber ) + "]" );
    line( "DocumentPath=" + path );
    line( "AnnotationEnabled=1" );
    line( "AnnotateStartValue=1" );
    line( "AnnotationIndexControlEnabled=0" );
    line( "AnnotateSuffix=" );
    line( "AnnotateScope=All" );
    line( "AnnotateOrder=-1" );
    line( "DoLibraryUpdate=1" );
    line( "DoDatabaseUpdate=1" );
    line( "ClassGenCCAutoEnabled=1" );
    line( "ClassGenCCAutoRoomEnabled=1" );
    line( "ClassGenNCAutoScope=None" );
    line( "DItemRevisionGUID=" );
    line( "GenerateClassCluster=0" );
    line( "DocumentUniqueId=" + ALTIUM_PROJECT_FILE::UniqueId( path ) );
    line( "" );
    return text;
}


int ALTIUM_PROJECT_FILE::ErcLevelOf( SEVERITY aSeverity )
{
    switch( aSeverity )
    {
    case RPT_SEVERITY_IGNORE: return 0;
    case RPT_SEVERITY_WARNING: return 1;
    default: return 2;
    }
}


std::string ALTIUM_PROJECT_FILE::Text( const std::vector<wxString>& aDocuments, const ERC_LEVELS& aLevels )
{
    std::string text = headerText( aLevels );

    for( size_t i = 0; i < aDocuments.size(); i++ )
        text += documentText( i + 1, aDocuments[i] );

    return text;
}


static bool readFile( const wxString& aPath, std::string& aContent )
{
    if( !wxFileName::FileExists( aPath ) )
        return false;

    wxFFile file( aPath, wxS( "rb" ) );

    if( !file.IsOpened() )
        return false;

    wxString content;

    if( !file.ReadAll( &content, wxConvUTF8 ) )
        return false;

    aContent = std::string( content.utf8_str() );
    return true;
}


std::vector<wxString> ALTIUM_PROJECT_FILE::ReadDocuments( const wxString& aProjectPath )
{
    std::vector<wxString> documents;
    std::string           content;

    if( !readFile( aProjectPath, content ) )
        return documents;

    wxStringTokenizer lines( wxString::FromUTF8( content.c_str() ), wxS( "\r\n" ) );

    while( lines.HasMoreTokens() )
    {
        wxString line = lines.GetNextToken();

        if( line.StartsWith( wxS( "DocumentPath=" ) ) )
            documents.push_back( line.Mid( 13 ) );
    }

    return documents;
}


void ALTIUM_PROJECT_FILE::AddDocuments( const wxString& aProjectPath, const std::vector<wxString>& aDocuments,
                                        const ERC_LEVELS& aLevels )
{
    std::string text;

    if( !readFile( aProjectPath, text ) )
        text = headerText( aLevels );

    if( text.find( "[Electrical Rules Check]" ) == std::string::npos )
        text += rulesText( aLevels );

    std::vector<wxString> present = ReadDocuments( aProjectPath );
    std::set<wxString>    names;

    for( const wxString& document : present )
        names.insert( document.Lower() );

    size_t number = present.size();

    for( const wxString& document : aDocuments )
    {
        if( !names.insert( document.Lower() ).second )
            continue;

        text += documentText( ++number, document );
    }

    wxFFile file( aProjectPath, wxS( "wb" ) );

    if( !file.IsOpened() || file.Write( text.data(), text.size() ) != text.size() || !file.Close() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aProjectPath ) );
}
