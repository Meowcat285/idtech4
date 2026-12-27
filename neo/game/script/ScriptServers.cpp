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

SCRIPT_FUNCTION( void, SearchServers, ( void ) ) { networkSystem->SearchServers(); }
SCRIPT_FUNCTION( bool, QueryServer, ( const idStr &address ) ) { return networkSystem->QueryServer( address ); }
SCRIPT_FUNCTION( bool, IsSearchingServers, ( void ) ) { return networkSystem->IsSearchingServers(); }
SCRIPT_FUNCTION( int, GetNumServers, ( void ) ) { return networkSystem->GetNumServers(); }
SCRIPT_FUNCTION( idStr, GetServerAddress, ( int server ) ) { return NeedServer( server ).address; }
SCRIPT_FUNCTION( int, GetServerPing, ( int server ) ) { return NeedServer( server ).ping; }
SCRIPT_FUNCTION( idDict, GetServerInfo, ( int server ) ) { return NeedServer( server ).serverInfo; }
SCRIPT_FUNCTION( int, GetNumServerPlayers, ( int server ) ) { return NeedServer( server ).clients; }
SCRIPT_FUNCTION( idStr, GetServerPlayerName, ( int server, int player ) ) { return NeedServerPlayer( server, player ).nickname[ player ]; }
SCRIPT_FUNCTION( int, GetServerPlayerPing, ( int server, int player ) ) { return NeedServerPlayer( server, player ).pings[ player ]; }

SCRIPT_FUNCTION( bool, IsConnecting, ( void ) ) { return networkSystem->IsConnecting(); }
SCRIPT_FUNCTION( connectionError_t, GetConnectionError, ( void ) ) { return networkSystem->GetConnectionError(); }
SCRIPT_FUNCTION( idStr, GetConnectionErrorText, ( void ) ) { return networkSystem->GetConnectionErrorText(); }
SCRIPT_FUNCTION( void, ClearConnectionError, ( void ) ) { networkSystem->ClearConnectionError(); }

#define ERROR_VALUE( name )				Script_CheckResult( engine->RegisterEnumValue( "connectionError_t", #name, name ), #name )

/*
================
Script_RegisterServerTypes
================
*/
void Script_RegisterServerTypes( asIScriptEngine *engine ) {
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
}
