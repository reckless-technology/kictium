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

#include <hotkey_defaults.h>
#include <hotkeys_basic.h>
#include <paths.h>
#include <tool/tool_action.h>
#include <wildcards_and_files_ext.h>

#include <wx/filename.h>

/// The default table, from common/interaction/default.hotkeys.
static const char s_defaultHotKeyTable[] =
#include "default_hotkeys.h"
        ;


wxString UserHotKeyFileName()
{
    // Built as text: wxFileName::SetExt() would replace the "kictium" of user.kictium as an extension
    return wxString( wxS( "user.kictium." ) ) + wxString( FILEEXT::HotkeyFileExtension );
}


wxString EarlierUserHotKeyFileName()
{
    return wxString( wxS( "user.altium." ) ) + wxString( FILEEXT::HotkeyFileExtension );
}


wxString UserHotKeyFilePath( const wxString& aDirectory )
{
    wxFileName fileName( aDirectory.IsEmpty() ? PATHS::GetUserSettingsPath() : aDirectory, UserHotKeyFileName() );

    return fileName.GetFullPath();
}


wxString UserHotKeyFileToRead( const wxString& aDirectory )
{
    const wxString present = UserHotKeyFilePath( aDirectory );

    if( wxFileName::FileExists( present ) )
        return present;

    // The file under its earlier name, until the next save writes it under the present one (#899)
    wxFileName earlier( wxFileName( present ).GetPath(), EarlierUserHotKeyFileName() );

    return earlier.FileExists() ? earlier.GetFullPath() : present;
}


void ParseHotKeyTable( const std::string& aText, HOTKEY_BINDING_MAP& aBindings )
{
    std::string uncommented;
    size_t      lineStart = 0;

    while( lineStart <= aText.size() )
    {
        size_t lineEnd = aText.find( '\n', lineStart );

        if( lineEnd == std::string::npos )
            lineEnd = aText.size();

        if( aText.compare( lineStart, 1, "#" ) != 0 )
            uncommented.append( aText, lineStart, lineEnd - lineStart ).push_back( '\n' );

        lineStart = lineEnd + 1;
    }

    ParseHotKeyConfig( wxString::FromUTF8( PlatformKeyNames( uncommented ) ), aBindings );
}


std::string MacKeyNames( const std::string& aTableText )
{
    std::string text = aTableText;

    for( const auto& [tableName, macName] : { std::pair<std::string, std::string>( "Ctrl+", "Cmd+" ),
                                              std::pair<std::string, std::string>( "Alt+", "Option+" ) } )
    {
        for( size_t at = text.find( tableName ); at != std::string::npos;
             at = text.find( tableName, at + macName.size() ) )
            text.replace( at, tableName.size(), macName );
    }

    return text;
}


std::string PlatformKeyNames( const std::string& aTableText )
{
#ifdef __WXMAC__
    return MacKeyNames( aTableText );
#else
    return aTableText;
#endif
}


DEFAULT_HOTKEY_LAYER BuildHotKeyLayerFromText( const std::string& aTableText )
{
    DEFAULT_HOTKEY_LAYER layer;

    ParseHotKeyTable( aTableText, layer.m_bindings );

    for( const auto& [name, keys] : layer.m_bindings )
    {
        std::set<int>& takenInScope = layer.m_takenKeysByScope[HotKeyScopeOf( name )];

        for( int key : { keys.first, keys.second } )
        {
            if( key > 0 )
            {
                layer.m_takenKeys.insert( key );
                takenInScope.insert( key );
            }
        }
    }

    return layer;
}


std::string HotKeyScopeOf( const std::string& aActionName )
{
    size_t dot = aActionName.find( '.' );

    return dot == std::string::npos ? std::string() : aActionName.substr( 0, dot + 1 );
}


std::pair<int, int> ApplyHotKeyLayer( const DEFAULT_HOTKEY_LAYER& aLayer, const std::string& aActionName,
                                      std::pair<int, int> aBaseKeys, const std::string& aEditorScope,
                                      bool aIsContextAction )
{
    // Only real actions have defaults: the editor's read-only gesture and platform entries have no name
    if( aActionName.empty() )
        return aBaseKeys;

    auto binding = aLayer.m_bindings.find( aActionName );

    if( binding != aLayer.m_bindings.end() )
        return binding->second;

    if( aIsContextAction )
        return aBaseKeys;

    // The keys the table takes from this action: those its own scope binds, and those `common.` binds (in every
    // editor). An action that is in every editor also loses the keys of the editor it is resolved for, or of every
    // editor when that is not known.
    static const std::string commonScope = "common.";

    std::string actionScope = HotKeyScopeOf( aActionName );

    auto isTakenIn = [&]( const std::string& aScope, int aKey )
    {
        auto taken = aLayer.m_takenKeysByScope.find( aScope );

        return taken != aLayer.m_takenKeysByScope.end() && taken->second.count( aKey );
    };

    auto isTaken = [&]( int aKey )
    {
        if( aKey <= 0 )
            return false;

        if( isTakenIn( commonScope, aKey ) )
            return true;

        if( actionScope != commonScope )
            return isTakenIn( actionScope, aKey );

        if( !aEditorScope.empty() )
            return isTakenIn( aEditorScope, aKey );

        return aLayer.m_takenKeys.count( aKey ) > 0;
    };

    if( isTaken( aBaseKeys.first ) )
        aBaseKeys.first = 0;

    if( isTaken( aBaseKeys.second ) )
        aBaseKeys.second = 0;

    return aBaseKeys;
}


std::vector<std::string> UnregisteredActionNames( const DEFAULT_HOTKEY_LAYER&      aLayer,
                                                  const std::vector<TOOL_ACTION*>& aActions,
                                                  const std::vector<std::string>&  aNamePrefixes )
{
    std::set<std::string> registeredNames;

    for( const TOOL_ACTION* action : aActions )
        registeredNames.insert( action->GetName() );

    std::vector<std::string> unregistered;

    for( const auto& [name, keys] : aLayer.m_bindings )
    {
        bool isChecked = false;

        for( const std::string& prefix : aNamePrefixes )
            isChecked = isChecked || name.compare( 0, prefix.size(), prefix ) == 0;

        if( isChecked && !registeredNames.count( name ) )
            unregistered.push_back( name );
    }

    return unregistered;
}


DEFAULT_HOTKEY_LAYER BuildDefaultHotKeyLayer()
{
    return BuildHotKeyLayerFromText( DefaultHotKeyTableText() );
}


std::string DefaultHotKeyTableText()
{
    return std::string( s_defaultHotKeyTable );
}
