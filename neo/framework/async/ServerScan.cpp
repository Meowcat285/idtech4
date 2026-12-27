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
#include "idlib/LangDict.h"
#include "framework/async/AsyncNetwork.h"
#include "framework/Common.h"
#include "framework/DeclManager.h"
#include "framework/DeclEntityDef.h"

#include "framework/async/ServerScan.h"

/*
================
idServerScan::idServerScan
================
*/
idServerScan::idServerScan( ) {
	lastChallenge = 0;
}

/*
================
idServerScan::Clear
================
*/
void idServerScan::Clear( ) {
	searches.Clear();
	idList<networkServer_t>::Clear();
}

/*
================
idServerScan::StartSearch
================
*/
int idServerScan::StartSearch( ) {
	search_t search;

	if ( searches.Num() >= MAX_SEARCHES ) {
		searches.RemoveIndex( 0 );
	}
	search.challenge = ++lastChallenge;
	search.startTime = Sys_Milliseconds();
	searches.Append( search );
	return search.challenge;
}

/*
================
idServerScan::StartLANScan
================
*/
int idServerScan::StartLANScan( ) {
	Clear();
	return StartSearch();
}

/*
================
idServerScan::StartQuery
================
*/
int idServerScan::StartQuery( ) {
	return StartSearch();
}

/*
================
idServerScan::InfoResponse
================
*/
int idServerScan::InfoResponse( networkServer_t &server ) {
	int i;

	for ( i = 0; i < searches.Num(); i++ ) {
		if ( searches[ i ].challenge == server.challenge ) {
			break;
		}
	}
	server.address = Sys_NetAdrToString( server.adr );
	if ( i == searches.Num() ) {
		common->DPrintf( "ignoring response from %s, wrong challenge %d\n", server.address.c_str(), server.challenge );
		return -1;
	}
	server.ping = Sys_Milliseconds() - searches[ i ].startTime;

	const char *si_map = server.serverInfo.GetString( "si_map" );
	const idDeclEntityDef *mapDef = static_cast<const idDeclEntityDef *>( declManager->FindType( idDeclMapDef::DeclType(), si_map, false ) );
	server.serverInfo.Set( "si_mapName", mapDef ? common->GetLanguageDict()->GetString( mapDef->dict.GetString( "name", si_map ) ) : si_map );

	for ( i = 0; i < Num(); i++ ) {
		if ( (*this)[ i ].address == server.address ) {
			// a server answers a search only once, so this is newer
			if ( (*this)[ i ].challenge != server.challenge ) {
				(*this)[ i ] = server;
			}
			return i;
		}
	}
	if ( Num() >= MAX_SERVERS ) {
		return -1;
	}
	return Append( server );
}

/*
===============
idServerScan::RunFrame
===============
*/
void idServerScan::RunFrame( ) {
	for ( int i = searches.Num() - 1; i >= 0; i-- ) {
		// signed, because the engine may have run for less than the timeout
		const int elapsed = Sys_Milliseconds() - searches[ i ].startTime;
		if ( elapsed > REPLY_TIMEOUT ) {
			searches.RemoveIndex( i );
		}
	}
}
