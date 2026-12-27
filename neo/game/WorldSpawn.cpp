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
#include "framework/DeclEnvironment.h"
#include "framework/FileSystem.h"

#include "gamesys/SysCvar.h"

#include "Player.h"
#include "WorldSpawn.h"

const idEventDef EV_World_AllowPlayer( "allowPlayer", "ss", 's' );
const idEventDef EV_World_PlayerJoined( "playerJoined", "e" );
const idEventDef EV_World_PlayerLeft( "playerLeft", "e" );
const idEventDef EV_World_PlayerKilled( "playerKilled", "eE" );
const idEventDef EV_World_CanDamagePlayer( "canDamagePlayer", "eE", 'd' );
const idEventDef EV_World_SelectSpawnPoint( "selectSpawnPoint", "e", 'E' );

/*
================
idWorldspawn

Worldspawn class.  Each map has one worldspawn which handles global spawnargs.
Every map should have exactly one worldspawn.
================
*/
FIELD_TABLE( idWorldspawn )
	FIELD(			"gravity",			FIELD_FLOAT,	"1066",			"gravity of the map" )
	FIELD(			"sendDistance",		FIELD_FLOAT,	"0",			"in multiplayer, players don't get what is farther away than this. 0 = no limit" )
	FIELD(			"wakeDistance",		FIELD_FLOAT,	"0",			"AI and other expensive entities rest while no player is this close. 0 = no limit" )
	FIELD_OPTIONS(	"environment",		FIELD_DECL,		"",				"brightness, bloom and colors of the picture", "environment" )
	FIELD(			"inlineAllStatics",	FIELD_BOOL,		"0",			"the map compiler makes all static entities a part of the map" )
END_FIELD_TABLE

CLASS_DECLARATION( idEntity, idWorldspawn )
	EVENT( EV_Remove,				idWorldspawn::Event_Remove )
	EVENT( EV_SafeRemove,			idWorldspawn::Event_Remove )
	EVENT( EV_World_AllowPlayer,	idWorldspawn::Event_AllowPlayer )
	EVENT( EV_World_PlayerJoined,	idWorldspawn::Event_PlayerJoined )
	EVENT( EV_World_PlayerLeft,		idWorldspawn::Event_PlayerLeft )
	EVENT( EV_World_PlayerKilled,	idWorldspawn::Event_PlayerKilled )
	EVENT( EV_World_CanDamagePlayer, idWorldspawn::Event_CanDamagePlayer )
	EVENT( EV_World_SelectSpawnPoint, idWorldspawn::Event_SelectSpawnPoint )
END_CLASS

/*
================
idWorldspawn::idWorldspawn
================
*/
idWorldspawn::idWorldspawn() {
	sendDistance = 0.0f;
	wakeDistance = 0.0f;
	environment = NULL;
}

/*
================
idWorldspawn::ReadSettings
================
*/
void idWorldspawn::ReadSettings( void ) {
	g_gravity.SetFloat( spawnArgs.GetFloat( "gravity", va( "%f", DEFAULT_GRAVITY ) ) );
	sendDistance = spawnArgs.GetFloat( "sendDistance" );
	wakeDistance = spawnArgs.GetFloat( "wakeDistance" );

	const char *environmentName = spawnArgs.GetString( "environment" );
	environment = environmentName[0] ? static_cast<const idDeclEnvironment *>( declManager->FindType( DECL_ENVIRONMENT, environmentName ) ) : NULL;
	gameRenderWorld->SetEnvironment( environment );
}

/*
================
idWorldspawn::Spawn
================
*/
void idWorldspawn::Spawn( void ) {
	assert( gameLocal.world == NULL );
	gameLocal.world = this;

	ReadSettings();
}

/*
=================
idWorldspawn::Save
=================
*/
void idWorldspawn::Save( idRestoreGame *savefile ) {
}

/*
=================
idWorldspawn::Restore
=================
*/
void idWorldspawn::Restore( idRestoreGame *savefile ) {
	assert( gameLocal.world == this );

	ReadSettings();
}

/*
================
idWorldspawn::~idWorldspawn
================
*/
idWorldspawn::~idWorldspawn() {
	if ( gameLocal.world == this ) {
		gameLocal.world = NULL;
	}
}

/*
================
idWorldspawn::Event_Remove
================
*/
void idWorldspawn::Event_Remove( void ) {
	gameLocal.Error( "Tried to remove world" );
}

/*
================
idWorldspawn::Event_AllowPlayer

Returns why somebody may not join, or an empty text if they may
================
*/
void idWorldspawn::Event_AllowPlayer( const char *address, const char *password ) {
	if ( si_usePass.GetBool() ) {
		if ( !g_password.GetString()[ 0 ] ) {
			// avoids silent misconfigured state
			gameLocal.Warning( "si_usePass is set but g_password is empty" );
			idScriptSystem::ReturnString( "The server is misconfigured" );
			return;
		}
		if ( idStr::Cmp( g_password.GetString(), password ) != 0 ) {
			idScriptSystem::ReturnString( "Invalid password" );
			return;
		}
	}
	idScriptSystem::ReturnString( "" );
}

/*
================
idWorldspawn::Event_PlayerJoined

The player doesn't have a place in the map yet. Also called for all players after the map started again
================
*/
void idWorldspawn::Event_PlayerJoined( idEntity *player ) {
}

/*
================
idWorldspawn::Event_PlayerLeft

The player is removed afterwards
================
*/
void idWorldspawn::Event_PlayerLeft( idEntity *player ) {
}

/*
================
idWorldspawn::Event_PlayerKilled
================
*/
void idWorldspawn::Event_PlayerKilled( idEntity *player, idEntity *attacker ) {
}

/*
================
idWorldspawn::Event_CanDamagePlayer
================
*/
void idWorldspawn::Event_CanDamagePlayer( idEntity *player, idEntity *attacker ) {
	idScriptSystem::ReturnInt( true );
}

/*
================
idWorldspawn::Event_SelectSpawnPoint
================
*/
void idWorldspawn::Event_SelectSpawnPoint( idEntity *player ) {
	if ( !player->IsType( idPlayer::Type ) ) {
		gameLocal.Error( "'%s' isn't a player", player->GetName() );
	}
	idScriptSystem::ReturnEntity( gameLocal.SelectInitialSpawnPoint( static_cast<idPlayer *>( player ) ) );
}
