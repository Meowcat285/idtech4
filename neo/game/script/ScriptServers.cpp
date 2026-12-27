/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "sys/platform.h"
#include <angelscript.h>

#include "framework/async/NetworkSystem.h"

#include "Game_local.h"
#include "script/ScriptConsole.h"
#include "script/ScriptSystem.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Functions for games that show a list of servers and connect to them

===============================================================================
*/

/*
================
NeedServer
================
*/
static const networkServer_t &NeedServer( int num ) {
	const networkServer_t *server = networkSystem->GetServer( num );
	if ( !server ) {
		throw idScriptException( va( "there is no server with the number %d", num ) );
	}
	return *server;
}

/*
================
NeedServerPlayer
================
*/
static const networkServer_t &NeedServerPlayer( int num, int player ) {
	const networkServer_t &server = NeedServer( num );
	if ( player < 0 || player >= server.clients ) {
		throw idScriptException( va( "server %d has no player with the number %d", num, player ) );
	}
	return server;
}

static void		Api_SearchServers( void ) { networkSystem->SearchServers(); }
static bool		Api_QueryServer( const idStr &address ) { return networkSystem->QueryServer( address ); }
static bool		Api_IsSearchingServers( void ) { return networkSystem->IsSearchingServers(); }
static int		Api_GetNumServers( void ) { return networkSystem->GetNumServers(); }
static idStr	Api_GetServerAddress( int num ) { return NeedServer( num ).address; }
static int		Api_GetServerPing( int num ) { return NeedServer( num ).ping; }
static idDict	Api_GetServerInfo( int num ) { return NeedServer( num ).serverInfo; }
static int		Api_GetNumServerPlayers( int num ) { return NeedServer( num ).clients; }
static idStr	Api_GetServerPlayerName( int num, int player ) { return NeedServerPlayer( num, player ).nickname[ player ]; }
static int		Api_GetServerPlayerPing( int num, int player ) { return NeedServerPlayer( num, player ).pings[ player ]; }

static bool		Api_IsConnecting( void ) { return networkSystem->IsConnecting(); }
static int		Api_GetConnectionError( void ) { return networkSystem->GetConnectionError(); }
static idStr	Api_GetConnectionErrorText( void ) { return networkSystem->GetConnectionErrorText(); }
static void		Api_ClearConnectionError( void ) { networkSystem->ClearConnectionError(); }

#define FUNCTION( decl, function )		Script_CheckResult( engine->RegisterGlobalFunction( decl, SCRIPT_FUNCTION( function ), asCALL_GENERIC ), decl )
#define ERROR_VALUE( name )				Script_CheckResult( engine->RegisterEnumValue( "connectionError_t", #name, name ), #name )

/*
================
Script_RegisterServerApi
================
*/
void Script_RegisterServerApi( asIScriptEngine *engine ) {
	Script_CheckResult( engine->RegisterEnum( "connectionError_t" ), "connectionError_t" );
	ERROR_VALUE( CONNECTION_OK );
	ERROR_VALUE( CONNECTION_BAD_ADDRESS );
	ERROR_VALUE( CONNECTION_NO_ANSWER );
	ERROR_VALUE( CONNECTION_SERVER_FULL );
	ERROR_VALUE( CONNECTION_NOT_READY );
	ERROR_VALUE( CONNECTION_BAD_PASSWORD );
	ERROR_VALUE( CONNECTION_REFUSED );
	ERROR_VALUE( CONNECTION_BAD_VERSION );
	ERROR_VALUE( CONNECTION_KICKED );
	ERROR_VALUE( CONNECTION_CLOSED );
	ERROR_VALUE( CONNECTION_LOST );

	FUNCTION( "void SearchServers()", Api_SearchServers );
	FUNCTION( "bool QueryServer( const idStr &in address )", Api_QueryServer );
	FUNCTION( "bool IsSearchingServers()", Api_IsSearchingServers );
	FUNCTION( "int GetNumServers()", Api_GetNumServers );
	FUNCTION( "idStr GetServerAddress( int server )", Api_GetServerAddress );
	FUNCTION( "int GetServerPing( int server )", Api_GetServerPing );
	FUNCTION( "idDict GetServerInfo( int server )", Api_GetServerInfo );
	FUNCTION( "int GetNumServerPlayers( int server )", Api_GetNumServerPlayers );
	FUNCTION( "idStr GetServerPlayerName( int server, int player )", Api_GetServerPlayerName );
	FUNCTION( "int GetServerPlayerPing( int server, int player )", Api_GetServerPlayerPing );

	FUNCTION( "bool IsConnecting()", Api_IsConnecting );
	FUNCTION( "connectionError_t GetConnectionError()", Api_GetConnectionError );
	FUNCTION( "idStr GetConnectionErrorText()", Api_GetConnectionErrorText );
	FUNCTION( "void ClearConnectionError()", Api_ClearConnectionError );
}
