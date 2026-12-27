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
#include "framework/async/NetworkSystem.h"
#include "framework/DeclEntityDef.h"
#include "renderer/RenderSystem.h"

#include "gamesys/SysCvar.h"
#include "ai/AI.h"
#include "WorldSpawn.h"
#include "Player.h"
#include "Camera.h"
#include "Fx.h"
#include "Misc.h"

/*
===============================================================================

	General purpose player.
	This object handles player movement, the player view and world interaction.
	Anything that is specific to a game belongs in the project.

===============================================================================
*/

// distance between ladder rungs (actually is half that distance, but this sounds better)
const int LADDER_RUNG_DISTANCE = 32;

// minimum speed to bob and play run/walk animations at
const float MIN_BOB_SPEED = 5.0f;

const int MAX_RESPAWN_TIME = 10000;
const int RAGDOLL_DEATH_TIME = 3000;
const int STEPUP_TIME = 200;

// prefix of the inventory keys in the persistent player info
static const char *PERSISTENT_ITEM_PREFIX = "inventory_";

const idEventDef EV_Player_GetButtons( "getButtons", NULL, 'd' );
const idEventDef EV_Player_GetMove( "getMove", NULL, 'v' );
const idEventDef EV_Player_GetViewAngles( "getViewAngles", NULL, 'v' );
const idEventDef EV_Player_GiveItem( "giveItem", "sd" );
const idEventDef EV_Player_RemoveItem( "removeItem", "sd" );
const idEventDef EV_Player_GetItemCount( "getItemCount", "s", 'd' );
const idEventDef EV_Player_SetHudParm( "setHudParm", "ss" );
const idEventDef EV_Player_HudEvent( "hudEvent", "s" );
const idEventDef EV_Player_GetPlayerNum( "getPlayerNum", NULL, 'd' );
const idEventDef EV_Player_GetUserInfo( "getUserInfo", "s", 's' );
const idEventDef EV_Player_IsNewPlayer( "isNewPlayer", NULL, 'd' );
const idEventDef EV_Player_GetPing( "getPing", NULL, 'd' );
const idEventDef EV_Player_GetTeam( "getTeam", NULL, 'd' );
const idEventDef EV_Player_SetTeam( "setTeam", "d" );
const idEventDef EV_Player_Respawn( "respawn" );
const idEventDef EV_Player_UpdateRespawn( "updateRespawn" );
const idEventDef EV_Player_Kick( "kick" );
const idEventDef EV_Player_ExitTeleporter( "exitTeleporter" );

FIELD_TABLE( idPlayer )
	FIELD(			"health",			FIELD_INT,		"100",			"health at the start" )
	FIELD(			"maxhealth",		FIELD_INT,		"100",			"most health that the player can have" )
	FIELD(			"mass",				FIELD_FLOAT,	"100",			"mass in kilograms" )
	FIELD_OPTIONS(	"hud",				FIELD_FILE,		"",				"display that is always on the screen", "gui" )
	FIELD_OPTIONS(	"cursor",			FIELD_FILE,		"",				"crosshair", "gui" )
	FIELD_OPTIONS(	"def_head",			FIELD_DECL,		"",				"entityDef of the head, if it isn't a part of the model", "entityDef" )
	FIELD_RANGE(	"zoomFov",			FIELD_FLOAT,	"45",			"field of view while zooming, in degrees", 1.0f, 179.0f )
	FIELD(			"respawn_delay",	FIELD_FLOAT,	"1",			"seconds until the player can come back in multiplayer games" )
	FIELD(			"pm_*",				FIELD_FLOAT,	"",				"replaces the cvar with this name when the player spawns" )
END_FIELD_TABLE

CLASS_DECLARATION( idActor, idPlayer )
	EVENT( EV_Player_GetButtons,			idPlayer::Event_GetButtons )
	EVENT( EV_Player_GetMove,				idPlayer::Event_GetMove )
	EVENT( EV_Player_GetViewAngles,			idPlayer::Event_GetViewAngles )
	EVENT( EV_Player_GiveItem,				idPlayer::Event_GiveItem )
	EVENT( EV_Player_RemoveItem,			idPlayer::Event_RemoveItem )
	EVENT( EV_Player_GetItemCount,			idPlayer::Event_GetItemCount )
	EVENT( EV_Player_SetHudParm,			idPlayer::Event_SetHudParm )
	EVENT( EV_Player_HudEvent,				idPlayer::Event_HudEvent )
	EVENT( EV_Player_GetPlayerNum,			idPlayer::Event_GetPlayerNum )
	EVENT( EV_Player_GetUserInfo,			idPlayer::Event_GetUserInfo )
	EVENT( EV_Player_IsNewPlayer,			idPlayer::Event_IsNewPlayer )
	EVENT( EV_Player_GetPing,				idPlayer::Event_GetPing )
	EVENT( EV_Player_GetTeam,				idPlayer::Event_GetTeam )
	EVENT( EV_Player_SetTeam,				idPlayer::Event_SetTeam )
	EVENT( EV_Player_Respawn,				idPlayer::Event_Respawn )
	EVENT( EV_Player_UpdateRespawn,			idPlayer::Event_UpdateRespawn )
	EVENT( EV_Player_Kick,					idPlayer::Event_Kick )
	EVENT( EV_Player_ExitTeleporter,		idPlayer::Event_ExitTeleporter )
END_CLASS

/*
==============
WriteInterpolate
==============
*/
static void WriteInterpolate( idSaveGame *savefile, const idInterpolate<float> &interpolate ) {
	savefile->WriteFloat( interpolate.GetStartTime() );
	savefile->WriteFloat( interpolate.GetDuration() );
	savefile->WriteFloat( interpolate.GetStartValue() );
	savefile->WriteFloat( interpolate.GetEndValue() );
}

/*
==============
ReadInterpolate
==============
*/
static void ReadInterpolate( idRestoreGame *savefile, idInterpolate<float> &interpolate ) {
	float set;

	savefile->ReadFloat( set );
	interpolate.SetStartTime( set );
	savefile->ReadFloat( set );
	interpolate.SetDuration( set );
	savefile->ReadFloat( set );
	interpolate.SetStartValue( set );
	savefile->ReadFloat( set );
	interpolate.SetEndValue( set );
}

// bools that the script class of a player can use
const scriptBool_t idPlayer::scriptBools[] = {
	{ "AI_FORWARD",			static_cast<bool idEntity::*>( &idPlayer::AI_FORWARD ) },
	{ "AI_BACKWARD",		static_cast<bool idEntity::*>( &idPlayer::AI_BACKWARD ) },
	{ "AI_STRAFE_LEFT",		static_cast<bool idEntity::*>( &idPlayer::AI_STRAFE_LEFT ) },
	{ "AI_STRAFE_RIGHT",	static_cast<bool idEntity::*>( &idPlayer::AI_STRAFE_RIGHT ) },
	{ "AI_ATTACK_HELD",		static_cast<bool idEntity::*>( &idPlayer::AI_ATTACK_HELD ) },
	{ "AI_JUMP",			static_cast<bool idEntity::*>( &idPlayer::AI_JUMP ) },
	{ "AI_CROUCH",			static_cast<bool idEntity::*>( &idPlayer::AI_CROUCH ) },
	{ "AI_ONGROUND",		static_cast<bool idEntity::*>( &idPlayer::AI_ONGROUND ) },
	{ "AI_ONLADDER",		static_cast<bool idEntity::*>( &idPlayer::AI_ONLADDER ) },
	{ "AI_DEAD",			static_cast<bool idEntity::*>( &idPlayer::AI_DEAD ) },
	{ "AI_RUN",				static_cast<bool idEntity::*>( &idPlayer::AI_RUN ) },
	{ "AI_PAIN",			static_cast<bool idEntity::*>( &idPlayer::AI_PAIN ) },
	{ "AI_HARDLANDING",		static_cast<bool idEntity::*>( &idPlayer::AI_HARDLANDING ) },
	{ "AI_SOFTLANDING",		static_cast<bool idEntity::*>( &idPlayer::AI_SOFTLANDING ) },
	{ "AI_TELEPORT",		static_cast<bool idEntity::*>( &idPlayer::AI_TELEPORT ) },
	{ "AI_TURN_LEFT",		static_cast<bool idEntity::*>( &idPlayer::AI_TURN_LEFT ) },
	{ "AI_TURN_RIGHT",		static_cast<bool idEntity::*>( &idPlayer::AI_TURN_RIGHT ) },
	{ NULL, NULL }
};

/*
==============
idPlayer::idPlayer
==============
*/
idPlayer::idPlayer() {
	memset( &usercmd, 0, sizeof( usercmd ) );

	noclip					= false;
	godmode					= false;

	spawnAnglesSet			= false;
	spawnAngles				= ang_zero;
	viewAngles				= ang_zero;
	cmdAngles				= ang_zero;

	buttonMask				= 0;
	oldButtons				= 0;
	oldFlags				= 0;

	hud						= NULL;
	cursor					= NULL;

	maxHealth				= 0;
	lastDmgTime				= 0;
	respawning				= false;
	forceRespawn			= false;
	minRespawnTime			= 0;
	maxRespawnTime			= 0;

	isLagged				= false;

	teleportEntity			= NULL;
	teleportKiller			= -1;

	firstPersonViewOrigin	= vec3_zero;
	firstPersonViewAxis		= mat3_identity;

	hipJoint				= INVALID_JOINT;
	chestJoint				= INVALID_JOINT;
	headJoint				= INVALID_JOINT;

	bobFoot					= 0;
	bobFrac					= 0.0f;
	bobfracsin				= 0.0f;
	bobCycle				= 0;
	bobCycleFraction		= 0.0f;
	xyspeed					= 0.0f;
	stepUpTime				= 0;
	stepUpDelta				= 0.0f;
	idealLegsYaw			= 0.0f;
	legsYaw					= 0.0f;
	legsForward				= true;
	oldViewYaw				= 0.0f;
	viewBobAngles			= ang_zero;
	viewBob					= vec3_zero;
	landChange				= 0;
	landTime				= 0;

	skin					= NULL;

	privateCameraView		= NULL;

	focusGUIent				= NULL;
	focusUI					= NULL;
	focusTime				= 0;
	focusVehicle			= NULL;

	lastDamageDef			= 0;
	lastDamageDir			= vec3_zero;
	lastDamageLocation		= 0;
	smoothedFrame			= 0;
	smoothedOriginUpdated	= false;
	smoothedOrigin			= vec3_zero;
	smoothedAngles			= ang_zero;
	selfSmooth				= false;
	lastSnapshotSequence	= 0;
}

/*
==============
idPlayer::~idPlayer
==============
*/
idPlayer::~idPlayer() {
}

/*
==============
idPlayer::ClearScriptVariables
==============
*/
void idPlayer::ClearScriptVariables( void ) {
	AI_FORWARD		= false;
	AI_BACKWARD		= false;
	AI_STRAFE_LEFT	= false;
	AI_STRAFE_RIGHT	= false;
	AI_ATTACK_HELD	= false;
	AI_JUMP			= false;
	AI_CROUCH		= false;
	AI_ONGROUND		= true;
	AI_ONLADDER		= false;
	AI_DEAD			= ( health <= 0 );
	AI_RUN			= false;
	AI_PAIN			= false;
	AI_HARDLANDING	= false;
	AI_SOFTLANDING	= false;
	AI_TELEPORT		= false;
	AI_TURN_LEFT	= false;
	AI_TURN_RIGHT	= false;
}

/*
==============
idPlayer::GetOptionalJoint
==============
*/
jointHandle_t idPlayer::GetOptionalJoint( const char *key ) const {
	const char		*jointName;
	jointHandle_t	joint;

	// players are allowed to have no animated model at all
	if ( !spawnArgs.GetString( key, "", &jointName ) || !jointName[ 0 ] ) {
		return INVALID_JOINT;
	}

	joint = animator.GetJointHandle( jointName );
	if ( joint == INVALID_JOINT ) {
		gameLocal.Error( "Joint '%s' not found for '%s' on '%s'", jointName, key, name.c_str() );
	}
	return joint;
}

/*
==============
idPlayer::Init
==============
*/
void idPlayer::Init( void ) {
	const char			*value;
	const idKeyValue	*kv;

	noclip					= false;
	godmode					= false;

	oldButtons				= 0;
	oldFlags				= 0;

	lastDmgTime				= 0;

	bobCycle				= 0;
	bobCycleFraction		= 0.0f;
	bobFrac					= 0.0f;
	landChange				= 0;
	landTime				= 0;
	zoomFov.Init( 0, 0, 0, 0 );
	fovOverride = 0.0f;
	centerView.Init( 0, 0, 0, 0 );

	ClearFocus();
	focusTime				= 0;

	// remove any damage effects
	playerView.ClearEffects();

	// damage values
	fl.takedamage			= true;
	ClearPain();

	// restore persistent data
	RestorePersistantInfo();

	idealLegsYaw			= 0.0f;
	legsYaw					= 0.0f;
	legsForward				= true;
	oldViewYaw				= 0.0f;

	// set the pm_ cvars
	if ( !gameLocal.isMultiplayer || gameLocal.isServer ) {
		kv = spawnArgs.MatchPrefix( "pm_", NULL );
		while( kv ) {
			cvarSystem->SetCVarString( kv->GetKey(), kv->GetValue() );
			kv = spawnArgs.MatchPrefix( "pm_", kv );
		}
	}

	// set the gravity
	physicsObj.SetGravity( gameLocal.GetGravity() );

	// start out standing
	SetEyeHeight( pm_normalviewheight.GetFloat() );

	stepUpTime				= 0;
	stepUpDelta				= 0.0f;
	viewBobAngles.Zero();
	viewBob.Zero();

	value = spawnArgs.GetString( "model" );
	if ( value && ( *value != 0 ) ) {
		SetModel( value );
	}

	if ( cursor ) {
		cursor->SetStateString( "combatcursor", "1" );
		cursor->SetStateString( "guicursor", "0" );
	}

	if ( spawnArgs.GetString( "spawn_skin", NULL, &value ) ) {
		skin = declManager->FindSkin( value );
	}
	if ( skin ) {
		SetSkin( skin );
	}

	hipJoint	= GetOptionalJoint( "bone_hips" );
	chestJoint	= GetOptionalJoint( "bone_chest" );
	headJoint	= GetOptionalJoint( "bone_head" );

	// initialize the script variables
	ClearScriptVariables();

	teleportEntity			= NULL;
	teleportKiller			= -1;

	SetPrivateCameraView( NULL );

	lastSnapshotSequence	= 0;
}

/*
==============
idPlayer::Spawn
==============
*/
void idPlayer::Spawn( void ) {
	idStr		temp;

	if ( entityNumber >= MAX_CLIENTS ) {
		gameLocal.Error( "entityNum > MAX_CLIENTS for player.  Player may only be spawned with a client." );
	}

	// also without scripts that have replicated variables
	fl.networkSync = true;

	// allow thinking during cinematics
	cinematic = true;

	// set our collision model
	physicsObj.SetSelf( this );
	SetClipModel();
	physicsObj.SetMass( spawnArgs.GetFloat( "mass", "100" ) );
	physicsObj.SetContents( CONTENTS_BODY );
	physicsObj.SetClipMask( MASK_PLAYERSOLID );
	SetPhysics( &physicsObj );
	InitAASLocation();

	skin = renderEntity.customSkin;

	// only the local player needs guis
	if ( !gameLocal.isMultiplayer || entityNumber == gameLocal.localClientNum ) {

		// load HUD
		if ( spawnArgs.GetString( "hud", "", temp ) && temp.Length() ) {
			hud = uiManager->FindGui( temp, true, false, true );
		}
		if ( hud ) {
			hud->Activate( true, gameLocal.time );
		}

		// load cursor
		if ( spawnArgs.GetString( "cursor", "", temp ) && temp.Length() ) {
			cursor = uiManager->FindGui( temp, true, gameLocal.isMultiplayer, gameLocal.isMultiplayer );
		}
		if ( cursor ) {
			cursor->Activate( true, gameLocal.time );
		}
	}

	// set up conditions for animation

	animator.RemoveOriginOffset( true );

	// create combat collision hull for exact collision detection
	SetCombatModel();

	// init the damage effects
	playerView.SetPlayerEntity( this );

	// supress model in non-player views, but allow it in mirrors and remote views
	renderEntity.suppressSurfaceInViewID = entityNumber + 1;

	// don't project shadow on self
	renderEntity.noSelfShadow = true;

	idAFAttachment *headEnt = head.GetEntity();
	if ( headEnt ) {
		headEnt->GetRenderEntity()->suppressSurfaceInViewID = entityNumber + 1;
		headEnt->GetRenderEntity()->noSelfShadow = true;
	}

	if ( gameLocal.isClient ) {
		// the server decides where we are
		Init();
	} else if ( gameLocal.isMultiplayer ) {
		// it gets a place in EnterGame
		Init();
		Hide();
		physicsObj.DisableClip();
	} else {
		SpawnFromSpawnSpot();
	}

	// the devmap key will be set on the first devmap, but cleared on any level
	// transitions
	if ( !gameLocal.isMultiplayer && gameLocal.serverInfo.FindKey( "devmap" ) ) {
		// fire a trigger with the name "devmap"
		idEntity *ent = gameLocal.FindEntity( "devmap" );
		if ( ent ) {
			ent->ActivateTargets( this );
		}
	}

	if ( hud ) {
		hud->StateChanged( gameLocal.time );
	}
}

/*
==============
idPlayer::Save
==============
*/
void idPlayer::Save( idSaveGame *savefile ) const {
	int i;

	savefile->WriteUsercmd( usercmd );
	playerView.Save( savefile );

	savefile->WriteBool( noclip );
	savefile->WriteBool( godmode );

	// don't save spawnAnglesSet, since we'll have to reset them after loading the savegame
	savefile->WriteAngles( spawnAngles );
	savefile->WriteAngles( viewAngles );
	savefile->WriteAngles( cmdAngles );

	for( i = 0; scriptBools[ i ].name; i++ ) {
		savefile->WriteBool( this->*scriptBools[ i ].member );
	}

	savefile->WriteInt( buttonMask );
	savefile->WriteInt( oldButtons );
	savefile->WriteInt( oldFlags );

	savefile->WriteUserInterface( hud, false );
	savefile->WriteUserInterface( cursor, false );

	savefile->WriteInt( maxHealth );
	savefile->WriteDict( &inventory );
	savefile->WriteInt( lastDmgTime );
	savefile->WriteBool( respawning );
	savefile->WriteBool( forceRespawn );
	savefile->WriteInt( minRespawnTime );
	savefile->WriteInt( maxRespawnTime );

	teleportEntity.Save( savefile );
	savefile->WriteInt( teleportKiller );

	savefile->WriteVec3( firstPersonViewOrigin );
	savefile->WriteMat3( firstPersonViewAxis );

	// don't bother saving dragEntity, since it's a dev tool

	savefile->WriteJoint( hipJoint );
	savefile->WriteJoint( chestJoint );
	savefile->WriteJoint( headJoint );

	savefile->WriteStaticObject( physicsObj );

	savefile->WriteInt( aasLocation.Num() );
	for( i = 0; i < aasLocation.Num(); i++ ) {
		savefile->WriteInt( aasLocation[ i ].areaNum );
		savefile->WriteVec3( aasLocation[ i ].pos );
	}

	savefile->WriteInt( bobFoot );
	savefile->WriteFloat( bobFrac );
	savefile->WriteFloat( bobfracsin );
	savefile->WriteInt( bobCycle );
	savefile->WriteFloat( xyspeed );
	savefile->WriteInt( stepUpTime );
	savefile->WriteFloat( stepUpDelta );
	savefile->WriteFloat( idealLegsYaw );
	savefile->WriteFloat( legsYaw );
	savefile->WriteBool( legsForward );
	savefile->WriteFloat( oldViewYaw );
	savefile->WriteAngles( viewBobAngles );
	savefile->WriteVec3( viewBob );
	savefile->WriteInt( landChange );
	savefile->WriteInt( landTime );

	savefile->WriteSkin( skin );

	WriteInterpolate( savefile, zoomFov );
	savefile->WriteFloat( fovOverride );
	WriteInterpolate( savefile, centerView );

	savefile->WriteObject( privateCameraView );

	savefile->WriteObject( focusGUIent );
	// can't save focusUI
	savefile->WriteInt( focusTime );
	savefile->WriteObject( focusVehicle );

	savefile->WriteInt( lastDamageDef );
	savefile->WriteVec3( lastDamageDir );
	savefile->WriteInt( lastDamageLocation );
	savefile->WriteInt( smoothedFrame );
	savefile->WriteBool( smoothedOriginUpdated );
	savefile->WriteVec3( smoothedOrigin );
	savefile->WriteAngles( smoothedAngles );

	savefile->WriteFloat( pm_deadviewheight.GetFloat() );
	savefile->WriteFloat( pm_crouchviewheight.GetFloat() );
	savefile->WriteFloat( pm_normalviewheight.GetFloat() );
}

/*
==============
idPlayer::Restore
==============
*/
void idPlayer::Restore( idRestoreGame *savefile ) {
	int		i, num;
	float	set;

	savefile->ReadUsercmd( usercmd );
	playerView.Restore( savefile );

	savefile->ReadBool( noclip );
	savefile->ReadBool( godmode );

	savefile->ReadAngles( spawnAngles );
	savefile->ReadAngles( viewAngles );
	savefile->ReadAngles( cmdAngles );

	memset( usercmd.angles, 0, sizeof( usercmd.angles ) );
	SetViewAngles( viewAngles );
	spawnAnglesSet = true;

	for( i = 0; scriptBools[ i ].name; i++ ) {
		savefile->ReadBool( this->*scriptBools[ i ].member );
	}

	savefile->ReadInt( buttonMask );
	savefile->ReadInt( oldButtons );
	savefile->ReadInt( oldFlags );

	usercmd.flags = 0;
	oldFlags = 0;

	savefile->ReadUserInterface( hud );
	savefile->ReadUserInterface( cursor );

	savefile->ReadInt( maxHealth );
	savefile->ReadDict( &inventory );
	savefile->ReadInt( lastDmgTime );
	savefile->ReadBool( respawning );
	savefile->ReadBool( forceRespawn );
	savefile->ReadInt( minRespawnTime );
	savefile->ReadInt( maxRespawnTime );

	teleportEntity.Restore( savefile );
	savefile->ReadInt( teleportKiller );

	savefile->ReadVec3( firstPersonViewOrigin );
	savefile->ReadMat3( firstPersonViewAxis );

	// don't bother saving dragEntity, since it's a dev tool
	dragEntity.Clear();

	savefile->ReadJoint( hipJoint );
	savefile->ReadJoint( chestJoint );
	savefile->ReadJoint( headJoint );

	savefile->ReadStaticObject( physicsObj );
	RestorePhysics( &physicsObj );

	savefile->ReadInt( num );
	aasLocation.SetGranularity( 1 );
	aasLocation.SetNum( num );
	for( i = 0; i < num; i++ ) {
		savefile->ReadInt( aasLocation[ i ].areaNum );
		savefile->ReadVec3( aasLocation[ i ].pos );
	}

	savefile->ReadInt( bobFoot );
	savefile->ReadFloat( bobFrac );
	savefile->ReadFloat( bobfracsin );
	savefile->ReadInt( bobCycle );
	savefile->ReadFloat( xyspeed );
	savefile->ReadInt( stepUpTime );
	savefile->ReadFloat( stepUpDelta );
	savefile->ReadFloat( idealLegsYaw );
	savefile->ReadFloat( legsYaw );
	savefile->ReadBool( legsForward );
	savefile->ReadFloat( oldViewYaw );
	savefile->ReadAngles( viewBobAngles );
	savefile->ReadVec3( viewBob );
	savefile->ReadInt( landChange );
	savefile->ReadInt( landTime );

	savefile->ReadSkin( skin );

	ReadInterpolate( savefile, zoomFov );
	savefile->ReadFloat( fovOverride );
	ReadInterpolate( savefile, centerView );

	savefile->ReadObject( reinterpret_cast<idClass *&>( privateCameraView ) );

	savefile->ReadObject( reinterpret_cast<idClass *&>( focusGUIent ) );
	// can't save focusUI
	focusUI = NULL;
	savefile->ReadInt( focusTime );
	savefile->ReadObject( reinterpret_cast<idClass *&>( focusVehicle ) );

	savefile->ReadInt( lastDamageDef );
	savefile->ReadVec3( lastDamageDir );
	savefile->ReadInt( lastDamageLocation );
	savefile->ReadInt( smoothedFrame );
	savefile->ReadBool( smoothedOriginUpdated );
	savefile->ReadVec3( smoothedOrigin );
	savefile->ReadAngles( smoothedAngles );

	savefile->ReadFloat( set );
	pm_deadviewheight.SetFloat( set );
	savefile->ReadFloat( set );
	pm_crouchviewheight.SetFloat( set );
	savefile->ReadFloat( set );
	pm_normalviewheight.SetFloat( set );

	// set the pm_ cvars
	const idKeyValue	*kv;
	kv = spawnArgs.MatchPrefix( "pm_", NULL );
	while( kv ) {
		cvarSystem->SetCVarString( kv->GetKey(), kv->GetValue() );
		kv = spawnArgs.MatchPrefix( "pm_", kv );
	}

	// create combat collision hull for exact collision detection
	SetCombatModel();
}

/*
==============
idPlayer::PrepareForRestart
==============
*/
void idPlayer::PrepareForRestart( void ) {
	forceRespawn = true;

	// the scripts start again, and could be compiled again
	ShutdownThreads();
	gameLocal.scriptSystem.DetachEntity( this );

	// the sound world is going to be cleared, don't keep references to emitters
	FreeSoundEmitter( false );
}

/*
==============
idPlayer::Restart
==============
*/
void idPlayer::Restart( void ) {
	idActor::Restart();

	Init();
	ResetScript();
	forceRespawn = false;
	if ( !gameLocal.isClient ) {
		Hide();
		physicsObj.DisableClip();
	}
}

/*
==============
idPlayer::EnterGame

The rules can choose a team before the player gets a place in the map
==============
*/
void idPlayer::EnterGame( void ) {
	assert( !gameLocal.isClient );

	if ( gameLocal.isMultiplayer ) {
		gameLocal.world->ProcessEvent( &EV_World_PlayerJoined, this );
		gameLocal.clientHasPlayed[ entityNumber ] = true;
		SpawnFromSpawnSpot();
	}
}

/*
==============
idPlayer::SelectInitialSpawnPoint
==============
*/
void idPlayer::SelectInitialSpawnPoint( idVec3 &origin, idAngles &angles ) {
	idEntity *spot;
	idStr skin;

	if ( gameLocal.isMultiplayer ) {
		idScriptEventReturn result;
		gameLocal.world->ProcessEvent( &EV_World_SelectSpawnPoint, this );
		spot = Script_EntityForId( result.entityValue );
	} else {
		spot = NULL;
	}
	if ( !spot ) {
		spot = gameLocal.SelectInitialSpawnPoint( this );
	}

	// set the player skin from the spawn location
	if ( spot->spawnArgs.GetString( "skin", NULL, skin ) ) {
		spawnArgs.Set( "spawn_skin", skin );
	}

	// activate the spawn locations targets
	spot->PostEventMS( &EV_ActivateTargets, 0, this );

	origin = spot->GetPhysics()->GetOrigin();
	origin[2] += 4.0f + CM_BOX_EPSILON;		// move up to make sure the player is at least an epsilon above the floor
	angles = spot->GetPhysics()->GetAxis().ToAngles();
}

/*
==============
idPlayer::SpawnFromSpawnSpot
==============
*/
void idPlayer::SpawnFromSpawnSpot( void ) {
	idVec3		spawn_origin;
	idAngles	spawn_angles;

	SelectInitialSpawnPoint( spawn_origin, spawn_angles );
	SpawnToPoint( spawn_origin, spawn_angles );
}

/*
==============
idPlayer::SpawnToPoint
==============
*/
void idPlayer::SpawnToPoint( const idVec3 &spawn_origin, const idAngles &spawn_angles ) {
	assert( !gameLocal.isClient );

	respawning = true;

	Init();

	fl.noknockback = false;

	// stop any ragdolls being used
	StopRagdoll();

	// set back the player physics
	SetPhysics( &physicsObj );

	physicsObj.SetClipModelAxis();
	physicsObj.EnableClip();

	SetCombatContents( true );

	physicsObj.SetLinearVelocity( vec3_origin );

	// setup our initial view
	SetOrigin( spawn_origin );

	// if this is the first spawn of the map, we don't have a usercmd yet,
	// so the delta angles won't be correct.  This will be fixed on the first think.
	viewAngles = ang_zero;
	SetDeltaViewAngles( ang_zero );
	SetViewAngles( spawn_angles );
	spawnAngles = spawn_angles;
	spawnAnglesSet = false;

	legsForward = true;
	legsYaw = 0.0f;
	idealLegsYaw = 0.0f;
	oldViewYaw = viewAngles.yaw;

	Show();

	AI_TELEPORT = gameLocal.isMultiplayer;

	// kill anything at the new position
	physicsObj.SetClipMask( MASK_PLAYERSOLID ); // the clip mask is usually maintained in Move(), but KillBox requires it
	gameLocal.KillBox( this );

	// don't allow full run speed for a bit
	physicsObj.SetKnockBack( 100 );

	// set our respawn time and buttons so that if we're killed we don't respawn immediately
	minRespawnTime = gameLocal.time;
	maxRespawnTime = gameLocal.time;

	// the scripts start again, but not when the player just entered the map
	if ( forceRespawn ) {
		ResetScript();
	}
	forceRespawn = false;

	privateCameraView = NULL;

	BecomeActive( TH_THINK );

	// run a client frame to drop exactly to the floor,
	// initialize animations and other things
	Think();

	respawning = false;
}

/*
==============
idPlayer::SavePersistantInfo
==============
*/
void idPlayer::SavePersistantInfo( void ) {
	int		i;
	idDict	&playerInfo = gameLocal.persistentPlayerInfo[entityNumber];

	playerInfo.Clear();
	playerInfo.SetInt( "health", health );
	for ( i = 0; i < inventory.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = inventory.GetKeyVal( i );
		playerInfo.Set( va( "%s%s", PERSISTENT_ITEM_PREFIX, kv->GetKey().c_str() ), kv->GetValue() );
	}
}

/*
==============
idPlayer::RestorePersistantInfo
==============
*/
void idPlayer::RestorePersistantInfo( void ) {
	const idKeyValue	*kv;
	idStr				itemName;

	if ( gameLocal.isMultiplayer ) {
		gameLocal.persistentPlayerInfo[entityNumber].Clear();
	}

	spawnArgs.Copy( gameLocal.persistentPlayerInfo[entityNumber] );

	maxHealth = spawnArgs.GetInt( "maxhealth", "100" );
	health = spawnArgs.GetInt( "health", "100" );

	inventory.Clear();
	for ( kv = spawnArgs.MatchPrefix( PERSISTENT_ITEM_PREFIX, NULL ); kv != NULL; kv = spawnArgs.MatchPrefix( PERSISTENT_ITEM_PREFIX, kv ) ) {
		itemName = kv->GetKey();
		itemName.StripLeadingOnce( PERSISTENT_ITEM_PREFIX );
		inventory.Set( itemName, kv->GetValue() );
	}
}

/*
==============
idPlayer::GetUserInfo
==============
*/
idDict *idPlayer::GetUserInfo( void ) {
	return &gameLocal.userInfo[ entityNumber ];
}

/*
==============
idPlayer::UserInfoChanged
==============
*/
bool idPlayer::UserInfoChanged( bool canModify ) {
	// projects can react to their own user info here
	return false;
}

/*
==============
idPlayer::UpdateHudStats
==============
*/
void idPlayer::UpdateHudStats( idUserInterface *_hud ) {
	int i;

	assert( _hud );

	_hud->SetStateInt( "player_health", health );
	_hud->SetStateInt( "player_maxhealth", maxHealth );
	for ( i = 0; i < inventory.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = inventory.GetKeyVal( i );
		_hud->SetStateString( va( "%s%s", PERSISTENT_ITEM_PREFIX, kv->GetKey().c_str() ), kv->GetValue() );
	}
}

/*
==============
idPlayer::DrawHUD
==============
*/
void idPlayer::DrawHUD( idUserInterface *_hud ) {
	if ( privateCameraView || gameLocal.GetCamera() || !g_showHud.GetBool() ) {
		return;
	}

	if ( _hud ) {
		UpdateHudStats( _hud );
		_hud->Redraw( gameLocal.realClientTime );
	}

	// crosshair
	if ( cursor && !GuiActive() && health > 0 ) {
		cursor->Redraw( gameLocal.realClientTime );
	}
}

/*
==============
idPlayer::EnterCinematic
==============
*/
void idPlayer::EnterCinematic( void ) {
	Hide();

	physicsObj.SetLinearVelocity( vec3_origin );

	CallOptionalState( "EnterCinematic" );
	ClearScriptVariables();
}

/*
==============
idPlayer::ExitCinematic
==============
*/
void idPlayer::ExitCinematic( void ) {
	Show();

	CallOptionalState( "ExitCinematic" );
}

/*
==============
idPlayer::CallOptionalState
==============
*/
void idPlayer::CallOptionalState( const char *stateName ) {
	// a project doesn't have to handle every state
	if ( gameLocal.scriptSystem.HasEntityFunction( this, stateName ) ) {
		SetState( stateName );
		UpdateScript();
	}
}

/*
==============
idPlayer::UpdateConditions
==============
*/
void idPlayer::UpdateConditions( void ) {
	idVec3	velocity;
	float	forwardspeed;
	float	sidespeed;

	// minus the push velocity to avoid playing the walking animation and sounds when riding a mover
	velocity = physicsObj.GetLinearVelocity() - physicsObj.GetPushedLinearVelocity();

	if ( gameLocal.time - lastDmgTime < 500 ) {
		forwardspeed = velocity * viewAxis[ 0 ];
		sidespeed = velocity * viewAxis[ 1 ];
		AI_FORWARD		= AI_ONGROUND && ( forwardspeed > 20.01f );
		AI_BACKWARD		= AI_ONGROUND && ( forwardspeed < -20.01f );
		AI_STRAFE_LEFT	= AI_ONGROUND && ( sidespeed > 20.01f );
		AI_STRAFE_RIGHT	= AI_ONGROUND && ( sidespeed < -20.01f );
	} else if ( xyspeed > MIN_BOB_SPEED ) {
		AI_FORWARD		= AI_ONGROUND && ( usercmd.forwardmove > 0 );
		AI_BACKWARD		= AI_ONGROUND && ( usercmd.forwardmove < 0 );
		AI_STRAFE_LEFT	= AI_ONGROUND && ( usercmd.rightmove < 0 );
		AI_STRAFE_RIGHT	= AI_ONGROUND && ( usercmd.rightmove > 0 );
	} else {
		AI_FORWARD		= false;
		AI_BACKWARD		= false;
		AI_STRAFE_LEFT	= false;
		AI_STRAFE_RIGHT	= false;
	}

	AI_RUN			= ( usercmd.buttons & BUTTON_RUN ) != 0;
	AI_ATTACK_HELD	= ( usercmd.buttons & BUTTON_ATTACK ) && !GuiActive();
	AI_DEAD			= ( health <= 0 );
}

/*
==============
idPlayer::GiveHealth
==============
*/
bool idPlayer::GiveHealth( int amount ) {
	if ( health <= 0 || health >= maxHealth ) {
		return false;
	}

	health += amount;
	if ( health > maxHealth ) {
		health = maxHealth;
	}
	if ( hud ) {
		hud->HandleNamedEvent( "healthPulse" );
	}
	return true;
}

/*
==============
idPlayer::GiveItem
==============
*/
void idPlayer::GiveItem( const char *itemName, int count ) {
	inventory.SetInt( itemName, GetItemCount( itemName ) + count );
	if ( hud ) {
		hud->SetStateString( "item_name", itemName );
		hud->HandleNamedEvent( "itemPickup" );
	}
}

/*
==============
idPlayer::RemoveItem
==============
*/
bool idPlayer::RemoveItem( const char *itemName, int count ) {
	int oldCount = GetItemCount( itemName );

	if ( oldCount < count ) {
		return false;
	}

	// keep the key when the count drops to zero, so the HUD gets to know about it
	inventory.SetInt( itemName, oldCount - count );
	return true;
}

/*
==============
idPlayer::GetItemCount
==============
*/
int idPlayer::GetItemCount( const char *itemName ) const {
	return inventory.GetInt( itemName, "0" );
}

/*
==============
idPlayer::ActiveGui
==============
*/
idUserInterface *idPlayer::ActiveGui( void ) {
	return focusUI;
}

/*
==============
idPlayer::UpdateGuiInput
==============
*/
void idPlayer::UpdateGuiInput( void ) {
	sysEvent_t		ev;
	const char		*command;
	bool			updateVisuals;
	idUserInterface	*ui;

	ui = ActiveGui();
	if ( !ui ) {
		return;
	}

	// disable click prediction for the GUIs. handy to check the state sync does the right thing
	if ( gameLocal.isClient && !net_clientPredictGUI.GetBool() ) {
		return;
	}

	if ( ( oldButtons ^ usercmd.buttons ) & BUTTON_ATTACK ) {
		updateVisuals = false;
		ev = sys->GenerateMouseButtonEvent( 1, ( usercmd.buttons & BUTTON_ATTACK ) != 0 );
		command = ui->HandleEvent( &ev, gameLocal.time, &updateVisuals );
		if ( updateVisuals && focusGUIent ) {
			focusGUIent->UpdateVisuals();
		}
		if ( gameLocal.isClient ) {
			// we predict enough, but don't want to execute commands
			return;
		}
		if ( focusGUIent ) {
			HandleGuiCommands( focusGUIent, command );
		} else {
			HandleGuiCommands( this, command );
		}
	}
}

/*
==============
idPlayer::Collide
==============
*/
bool idPlayer::Collide( const trace_t &collision, const idVec3 &velocity ) {
	idEntity *other;

	if ( gameLocal.isClient ) {
		return false;
	}

	other = gameLocal.entities[ collision.c.entityNum ];
	if ( other ) {
		other->Signal( SIG_TOUCH );
		if ( other->RespondsTo( EV_Touch ) ) {
			other->ProcessEvent( &EV_Touch, this, &collision );
		}
	}
	return false;
}

/*
==============
idPlayer::UpdateLocation
==============
*/
void idPlayer::UpdateLocation( void ) {
	if ( hud ) {
		idLocationEntity *locationEntity = gameLocal.LocationForPoint( GetEyePosition() );
		if ( locationEntity ) {
			hud->SetStateString( "location", locationEntity->GetLocation() );
		} else {
			hud->SetStateString( "location", "" );
		}
	}
}

/*
==============
idPlayer::ClearFocus
==============
*/
void idPlayer::ClearFocus( void ) {
	focusGUIent		= NULL;
	focusUI			= NULL;
	focusVehicle	= NULL;
}

/*
==============
idPlayer::UpdateFocus
==============
*/
void idPlayer::UpdateFocus( void ) {
	idClipModel *clipModelList[ MAX_GENTITIES ];
	idClipModel *clip;
	int			listedClipModels;
	idEntity	*oldFocus;
	idEntity	*ent;
	idUserInterface *oldUI;
	int			i;
	idVec3		start, end;
	const char *command;
	trace_t		trace;
	guiPoint_t	pt;
	const idKeyValue *kv;
	sysEvent_t	ev;
	idUserInterface *ui;

	if ( gameLocal.inCinematic ) {
		return;
	}

	oldFocus		= focusGUIent;
	oldUI			= focusUI;

	if ( focusTime <= gameLocal.time ) {
		ClearFocus();
	}

	start = GetEyePosition();
	end = start + viewAngles.ToForward() * FOCUS_DISTANCE;

	idBounds bounds( start );
	bounds.AddPoint( end );

	listedClipModels = gameLocal.clip.ClipModelsTouchingBounds( bounds, -1, clipModelList, MAX_GENTITIES );

	// no pretense at sorting here, just assume that there will only be one active
	// gui within range along the trace
	for ( i = 0; i < listedClipModels; i++ ) {
		clip = clipModelList[ i ];
		ent = clip->GetEntity();

		if ( ent->IsHidden() ) {
			continue;
		}

		if ( ent->IsType( idAFEntity_Vehicle::Type ) ) {
			gameLocal.clip.TracePoint( trace, start, end, MASK_SHOT_RENDERMODEL, this );
			if ( ( trace.fraction < 1.0f ) && ( trace.c.entityNum == ent->entityNumber ) ) {
				ClearFocus();
				focusVehicle = static_cast<idAFEntity_Vehicle *>( ent );
				focusTime = gameLocal.time + FOCUS_TIME;
				break;
			}
			continue;
		}

		if ( !ent->GetRenderEntity() || !ent->GetRenderEntity()->gui[ 0 ] || !ent->GetRenderEntity()->gui[ 0 ]->IsInteractive() ) {
			continue;
		}

		pt = gameRenderWorld->GuiTrace( ent->GetModelDefHandle(), start, end );
		if ( pt.x != -1 ) {
			// we have a hit
			if ( pt.guiId < 1 || pt.guiId > MAX_RENDERENTITY_GUI ) {
				continue;
			}

			ui = ent->GetRenderEntity()->gui[ pt.guiId - 1 ];
			if ( ui == NULL ) {
				continue;
			}

			ClearFocus();
			focusGUIent = ent;
			focusUI = ui;

			if ( oldFocus != ent ) {
				// new activation, let the gui know about us
				UpdateHudStats( focusUI );

				kv = focusGUIent->spawnArgs.MatchPrefix( "gui_parm", NULL );
				while ( kv ) {
					focusUI->SetStateString( kv->GetKey(), kv->GetValue() );
					kv = focusGUIent->spawnArgs.MatchPrefix( "gui_parm", kv );
				}
			}

			// clamp the mouse to the corner
			ev = sys->GenerateMouseMoveEvent( -2000, -2000 );
			command = focusUI->HandleEvent( &ev, gameLocal.time );
			HandleGuiCommands( focusGUIent, command );

			// move to an absolute position
			ev = sys->GenerateMouseMoveEvent( pt.x * SCREEN_WIDTH, pt.y * SCREEN_HEIGHT );
			command = focusUI->HandleEvent( &ev, gameLocal.time );
			HandleGuiCommands( focusGUIent, command );
			focusTime = gameLocal.time + FOCUS_GUI_TIME;
			break;
		}
	}

	if ( focusGUIent && focusUI ) {
		if ( !oldFocus || oldFocus != focusGUIent ) {
			// DG: tell the old UI it isn't focused anymore
			if ( oldFocus != NULL && oldUI != NULL ) {
				command = oldUI->Activate( false, gameLocal.time );
			} // DG end
			command = focusUI->Activate( true, gameLocal.time );
			HandleGuiCommands( focusGUIent, command );
			StartSound( "snd_guienter", SND_CHANNEL_ANY, 0, false, NULL );
		}
	} else if ( oldFocus && oldUI ) {
		command = oldUI->Activate( false, gameLocal.time );
		HandleGuiCommands( oldFocus, command );
		StartSound( "snd_guiexit", SND_CHANNEL_ANY, 0, false, NULL );
	}
}

/*
==============
idPlayer::CrashLand
==============
*/
void idPlayer::CrashLand( const idVec3 &oldOrigin, const idVec3 &oldVelocity ) {
	idVec3		origin, velocity;
	idVec3		gravityVector, gravityNormal;
	float		delta;
	float		hardDelta, fatalDelta;
	float		dist;
	float		vel, acc;
	float		t;
	float		a, b, c, den;
	waterLevel_t waterLevel;
	bool		noDamage;

	AI_SOFTLANDING = false;
	AI_HARDLANDING = false;

	// if the player is not on the ground
	if ( !physicsObj.HasGroundContacts() ) {
		return;
	}

	gravityNormal = physicsObj.GetGravityNormal();

	// if the player wasn't going down
	if ( ( oldVelocity * -gravityNormal ) >= 0.0f ) {
		return;
	}

	waterLevel = physicsObj.GetWaterLevel();

	// never take falling damage if completely underwater
	if ( waterLevel == WATERLEVEL_HEAD ) {
		return;
	}

	// no falling damage if touching a nodamage surface
	noDamage = false;
	for ( int i = 0; i < physicsObj.GetNumContacts(); i++ ) {
		const contactInfo_t &contact = physicsObj.GetContact( i );
		if ( contact.material->GetSurfaceFlags() & SURF_NODAMAGE ) {
			noDamage = true;
			StartSound( "snd_land_hard", SND_CHANNEL_ANY, 0, false, NULL );
			break;
		}
	}

	origin = GetPhysics()->GetOrigin();
	gravityVector = physicsObj.GetGravity();

	// calculate the exact velocity on landing
	dist = ( origin - oldOrigin ) * -gravityNormal;
	vel = oldVelocity * -gravityNormal;
	acc = -gravityVector.Length();

	a = acc / 2.0f;
	b = vel;
	c = -dist;

	den = b * b - 4.0f * a * c;
	if ( den < 0 ) {
		return;
	}
	t = ( -b - idMath::Sqrt( den ) ) / ( 2.0f * a );

	delta = vel + t * acc;
	delta = delta * delta * 0.0001;

	// reduce falling damage if there is standing water
	if ( waterLevel == WATERLEVEL_WAIST ) {
		delta *= 0.25f;
	}
	if ( waterLevel == WATERLEVEL_FEET ) {
		delta *= 0.5f;
	}

	if ( delta < 1.0f ) {
		return;
	}

	// allow falling a bit further for multiplayer
	if ( gameLocal.isMultiplayer ) {
		fatalDelta	= 75.0f;
		hardDelta	= 50.0f;
	} else {
		fatalDelta	= 65.0f;
		hardDelta	= 45.0f;
	}

	if ( delta > fatalDelta ) {
		AI_HARDLANDING = true;
		landChange = -32;
		landTime = gameLocal.time;
		if ( !noDamage ) {
			pain_debounce_time = gameLocal.time + pain_delay + 1;  // ignore pain since we'll play our landing anim
			Damage( NULL, NULL, idVec3( 0, 0, -1 ), "damage_fatalfall", 1.0f, 0 );
		}
	} else if ( delta > hardDelta ) {
		AI_HARDLANDING = true;
		landChange	= -24;
		landTime	= gameLocal.time;
		if ( !noDamage ) {
			pain_debounce_time = gameLocal.time + pain_delay + 1;  // ignore pain since we'll play our landing anim
			Damage( NULL, NULL, idVec3( 0, 0, -1 ), "damage_hardfall", 1.0f, 0 );
		}
	} else if ( delta > 30 ) {
		AI_HARDLANDING = true;
		landChange	= -16;
		landTime	= gameLocal.time;
		if ( !noDamage ) {
			pain_debounce_time = gameLocal.time + pain_delay + 1;  // ignore pain since we'll play our landing anim
			Damage( NULL, NULL, idVec3( 0, 0, -1 ), "damage_softfall", 1.0f, 0 );
		}
	} else if ( delta > 7 ) {
		AI_SOFTLANDING = true;
		landChange	= -8;
		landTime	= gameLocal.time;
	} else if ( delta > 3 ) {
		// just walk on
	}
}

/*
==============
idPlayer::BobCycle
==============
*/
void idPlayer::BobCycle( const idVec3 &pushVelocity ) {
	float		bobmove;
	int			old, deltaTime;
	idVec3		vel, gravityDir, velocity;
	idMat3		viewaxis;
	float		bob;
	float		delta;
	float		speed;
	float		f;

	//
	// calculate speed and cycle to be used for
	// all cyclic walking effects
	//
	velocity = physicsObj.GetLinearVelocity() - pushVelocity;

	gravityDir = physicsObj.GetGravityNormal();
	vel = velocity - ( velocity * gravityDir ) * gravityDir;
	xyspeed = vel.LengthFast();

	// do not evaluate the bob for other clients
	if ( gameLocal.isClient && entityNumber != gameLocal.localClientNum ) {
		viewBobAngles.Zero();
		viewBob.Zero();
		return;
	}

	if ( !physicsObj.HasGroundContacts() ) {
		// airborne
		bobCycle = 0;
		bobFoot = 0;
		bobfracsin = 0;
	} else if ( ( !usercmd.forwardmove && !usercmd.rightmove ) || ( xyspeed <= MIN_BOB_SPEED ) ) {
		// start at beginning of cycle again
		bobCycle = 0;
		bobFoot = 0;
		bobfracsin = 0;
	} else {
		if ( physicsObj.IsCrouching() ) {
			bobmove = pm_crouchbob.GetFloat();
			// ducked characters never play footsteps
		} else {
			// vary the bobbing based on the speed of the player
			bobmove = pm_walkbob.GetFloat() * ( 1.0f - bobFrac ) + pm_runbob.GetFloat() * bobFrac;
		}

		// check for footstep / splash sounds
		// the steps have always been whole numbers per 1/60 second
		bobCycleFraction += (int)( bobmove * ( 1000.0f / USERCMD_HZ ) ) * gameLocal.GetFrameScale();
		old = bobCycle;
		bobCycle = ( old + (int)bobCycleFraction ) & 255;
		bobCycleFraction -= (int)bobCycleFraction;
		bobFoot = ( bobCycle & 128 ) >> 7;
		bobfracsin = idMath::Fabs( sin( ( bobCycle & 127 ) / 127.0 * idMath::PI ) );
	}

	// calculate angles for view bobbing
	viewBobAngles.Zero();

	viewaxis = viewAngles.ToMat3() * physicsObj.GetGravityAxis();

	// add angles based on velocity
	delta = velocity * viewaxis[0];
	viewBobAngles.pitch += delta * pm_runpitch.GetFloat();

	delta = velocity * viewaxis[1];
	viewBobAngles.roll -= delta * pm_runroll.GetFloat();

	// add angles based on bob
	// make sure the bob is visible even at low speeds
	speed = xyspeed > 200 ? xyspeed : 200;

	delta = bobfracsin * pm_bobpitch.GetFloat() * speed;
	if ( physicsObj.IsCrouching() ) {
		delta *= 3;		// crouching
	}
	viewBobAngles.pitch += delta;
	delta = bobfracsin * pm_bobroll.GetFloat() * speed;
	if ( physicsObj.IsCrouching() ) {
		delta *= 3;		// crouching accentuates roll
	}
	if ( bobFoot & 1 ) {
		delta = -delta;
	}
	viewBobAngles.roll += delta;

	// calculate position for view bobbing
	viewBob.Zero();

	if ( physicsObj.HasSteppedUp() ) {

		// check for stepping up before a previous step is completed
		deltaTime = gameLocal.time - stepUpTime;
		if ( deltaTime < STEPUP_TIME ) {
			stepUpDelta = stepUpDelta * ( STEPUP_TIME - deltaTime ) / STEPUP_TIME + physicsObj.GetStepUp();
		} else {
			stepUpDelta = physicsObj.GetStepUp();
		}
		if ( stepUpDelta > 2.0f * pm_stepsize.GetFloat() ) {
			stepUpDelta = 2.0f * pm_stepsize.GetFloat();
		}
		stepUpTime = gameLocal.time;
	}

	idVec3 gravity = physicsObj.GetGravityNormal();

	// if the player stepped up recently
	deltaTime = gameLocal.time - stepUpTime;
	if ( deltaTime < STEPUP_TIME ) {
		viewBob += gravity * ( stepUpDelta * ( STEPUP_TIME - deltaTime ) / STEPUP_TIME );
	}

	// add bob height after any movement smoothing
	bob = bobfracsin * xyspeed * pm_bobup.GetFloat();
	if ( bob > 6 ) {
		bob = 6;
	}
	viewBob[2] += bob;

	// add fall height
	delta = gameLocal.time - landTime;
	if ( delta < LAND_DEFLECT_TIME ) {
		f = delta / LAND_DEFLECT_TIME;
		viewBob -= gravity * ( landChange * f );
	} else if ( delta < LAND_DEFLECT_TIME + LAND_RETURN_TIME ) {
		delta -= LAND_DEFLECT_TIME;
		f = 1.0 - ( delta / LAND_RETURN_TIME );
		viewBob -= gravity * ( landChange * f );
	}
}

/*
==============
idPlayer::UpdateDeltaViewAngles
==============
*/
void idPlayer::UpdateDeltaViewAngles( const idAngles &angles ) {
	// set the delta angle
	idAngles delta;
	for( int i = 0; i < 3; i++ ) {
		delta[ i ] = angles[ i ] - SHORT2ANGLE( usercmd.angles[ i ] );
	}
	SetDeltaViewAngles( delta );
}

/*
==============
idPlayer::SetViewAngles
==============
*/
void idPlayer::SetViewAngles( const idAngles &angles ) {
	UpdateDeltaViewAngles( angles );
	viewAngles = angles;
}

/*
==============
idPlayer::UpdateViewAngles
==============
*/
void idPlayer::UpdateViewAngles( void ) {
	int i;
	idAngles delta;

	if ( !noclip && ( gameLocal.inCinematic || privateCameraView || gameLocal.GetCamera() ) ) {
		// no view changes at all, but we still want to update the deltas or else when
		// we get out of this mode, our view will snap to a kind of random angle
		UpdateDeltaViewAngles( viewAngles );
		return;
	}

	// if dead
	if ( health <= 0 ) {
		if ( pm_thirdPersonDeath.GetBool() ) {
			viewAngles.roll = 0.0f;
			viewAngles.pitch = 30.0f;
		} else {
			viewAngles.roll = 40.0f;
			viewAngles.pitch = -15.0f;
		}
		return;
	}

	// circularly clamp the angles with deltas
	for ( i = 0; i < 3; i++ ) {
		cmdAngles[i] = SHORT2ANGLE( usercmd.angles[i] );
		viewAngles[i] = idMath::AngleNormalize180( SHORT2ANGLE( usercmd.angles[i]) + deltaViewAngles[i] );
	}
	if ( !centerView.IsDone( gameLocal.time ) ) {
		viewAngles.pitch = centerView.GetCurrentValue(gameLocal.time);
	}

	// clamp the pitch
	if ( noclip ) {
		if ( viewAngles.pitch > 89.0f ) {
			// don't let the player look down more than 89 degrees while noclipping
			viewAngles.pitch = 89.0f;
		} else if ( viewAngles.pitch < -89.0f ) {
			// don't let the player look up more than 89 degrees while noclipping
			viewAngles.pitch = -89.0f;
		}
	} else {
		if ( viewAngles.pitch > pm_maxviewpitch.GetFloat() ) {
			// don't let the player look down enough to see the shadow of his (non-existant) feet
			viewAngles.pitch = pm_maxviewpitch.GetFloat();
		} else if ( viewAngles.pitch < pm_minviewpitch.GetFloat() ) {
			// don't let the player look up more than 89 degrees
			viewAngles.pitch = pm_minviewpitch.GetFloat();
		}
	}

	UpdateDeltaViewAngles( viewAngles );

	// orient the model towards the direction we're looking
	SetAngles( idAngles( 0, viewAngles.yaw, 0 ) );
}

/*
==============
idPlayer::SetClipModel
==============
*/
void idPlayer::SetClipModel( void ) {
	idBounds bounds;

	bounds[0].Set( -pm_bboxwidth.GetFloat() * 0.5f, -pm_bboxwidth.GetFloat() * 0.5f, 0 );
	bounds[1].Set( pm_bboxwidth.GetFloat() * 0.5f, pm_bboxwidth.GetFloat() * 0.5f, pm_normalheight.GetFloat() );

	// the origin of the clip model needs to be set before calling SetClipModel
	// otherwise our physics object's current origin value gets reset to 0
	idClipModel *newClip;
	if ( pm_usecylinder.GetBool() ) {
		newClip = new idClipModel( idTraceModel( bounds, 8 ) );
		newClip->Translate( physicsObj.PlayerGetOrigin() );
		physicsObj.SetClipModel( newClip, 1.0f );
	} else {
		newClip = new idClipModel( idTraceModel( bounds ) );
		newClip->Translate( physicsObj.PlayerGetOrigin() );
		physicsObj.SetClipModel( newClip, 1.0f );
	}
}

/*
==============
idPlayer::UseVehicle
==============
*/
void idPlayer::UseVehicle( void ) {
	trace_t	trace;
	idVec3 start, end;
	idEntity *ent;

	if ( GetBindMaster() && GetBindMaster()->IsType( idAFEntity_Vehicle::Type ) ) {
		Show();
		static_cast<idAFEntity_Vehicle*>(GetBindMaster())->Use( this );
	} else {
		start = GetEyePosition();
		end = start + viewAngles.ToForward() * FOCUS_DISTANCE;
		gameLocal.clip.TracePoint( trace, start, end, MASK_SHOT_RENDERMODEL, this );
		if ( trace.fraction < 1.0f ) {
			ent = gameLocal.entities[ trace.c.entityNum ];
			if ( ent && ent->IsType( idAFEntity_Vehicle::Type ) ) {
				Hide();
				static_cast<idAFEntity_Vehicle*>(ent)->Use( this );
			}
		}
	}
}

/*
==============
idPlayer::PerformImpulse
==============
*/
void idPlayer::PerformImpulse( int impulse ) {

	if ( gameLocal.isClient ) {
		idBitMsg	msg;
		byte		msgBuf[MAX_EVENT_PARAM_SIZE];

		assert( entityNumber == gameLocal.localClientNum );
		msg.Init( msgBuf, sizeof( msgBuf ) );
		msg.BeginWriting();
		msg.WriteBits( impulse, 6 );
		ClientSendEvent( EVENT_IMPULSE, &msg );
	}

	switch( impulse ) {
		case IMPULSE_18: {
			centerView.Init( gameLocal.time, 200, viewAngles.pitch, 0 );
			break;
		}
		case IMPULSE_40: {
			UseVehicle();
			break;
		}
		default: {
			// all other impulses are up to the project
			if ( !gameLocal.isClient ) {
				gameLocal.scriptSystem.StartEntityFunction( this, va( "impulse_%d", impulse ) );
			}
			break;
		}
	}
}

/*
==============
idPlayer::HandleESC
==============
*/
bool idPlayer::HandleESC( void ) {
	if ( gameLocal.inCinematic ) {
		return SkipCinematic();
	}

	return false;
}

/*
==============
idPlayer::SkipCinematic
==============
*/
bool idPlayer::SkipCinematic( void ) {
	StartSound( "snd_skipcinematic", SND_CHANNEL_ANY, 0, false, NULL );
	return gameLocal.SkipCinematic();
}

/*
==============
idPlayer::EvaluateControls
==============
*/
void idPlayer::EvaluateControls( void ) {
	// check for respawning
	if ( health <= 0 ) {
		ProcessEvent( &EV_Player_UpdateRespawn );
	}

	if ( forceRespawn && !respawning ) {
		if ( gameLocal.isMultiplayer ) {
			SpawnFromSpawnSpot();
		} else {
			// in single player, we let the session handle restarting the level or loading a game
			gameLocal.sessionCommand = "died";
		}
	}

	if ( ( usercmd.flags & UCF_IMPULSE_SEQUENCE ) != ( oldFlags & UCF_IMPULSE_SEQUENCE ) ) {
		PerformImpulse( usercmd.impulse );
	}

	oldFlags = usercmd.flags;

	AdjustSpeed();

	// update the viewangles
	UpdateViewAngles();
}

/*
==============
idPlayer::AdjustSpeed
==============
*/
void idPlayer::AdjustSpeed( void ) {
	float speed;

	bobFrac = 0.0f;
	if ( noclip ) {
		speed = pm_noclipspeed.GetFloat();
	} else if ( !physicsObj.OnLadder() && ( usercmd.buttons & BUTTON_RUN ) && ( usercmd.forwardmove || usercmd.rightmove ) && ( usercmd.upmove >= 0 ) ) {
		speed = pm_runspeed.GetFloat();
		bobFrac = 1.0f;
	} else {
		speed = pm_walkspeed.GetFloat();
	}

	physicsObj.SetSpeed( speed, pm_crouchspeed.GetFloat() );
}

/*
==============
idPlayer::AdjustBodyAngles
==============
*/
void idPlayer::AdjustBodyAngles( void ) {
	idMat3	lookAxis;
	idMat3	legsAxis;
	bool	blend;
	float	diff;
	float	frac;
	float	upBlend;
	float	forwardBlend;
	float	downBlend;

	// players without an animated model have nothing to adjust
	if ( health < 0 || !animator.ModelDef() ) {
		return;
	}

	blend = true;

	if ( !physicsObj.HasGroundContacts() ) {
		idealLegsYaw = 0.0f;
		legsForward = true;
	} else if ( usercmd.forwardmove < 0 ) {
		idealLegsYaw = idMath::AngleNormalize180( idVec3( -usercmd.forwardmove, usercmd.rightmove, 0.0f ).ToYaw() );
		legsForward = false;
	} else if ( usercmd.forwardmove > 0 ) {
		idealLegsYaw = idMath::AngleNormalize180( idVec3( usercmd.forwardmove, -usercmd.rightmove, 0.0f ).ToYaw() );
		legsForward = true;
	} else if ( ( usercmd.rightmove != 0 ) && physicsObj.IsCrouching() ) {
		if ( !legsForward ) {
			idealLegsYaw = idMath::AngleNormalize180( idVec3( idMath::Abs( usercmd.rightmove ), usercmd.rightmove, 0.0f ).ToYaw() );
		} else {
			idealLegsYaw = idMath::AngleNormalize180( idVec3( idMath::Abs( usercmd.rightmove ), -usercmd.rightmove, 0.0f ).ToYaw() );
		}
	} else if ( usercmd.rightmove != 0 ) {
		idealLegsYaw = 0.0f;
		legsForward = true;
	} else {
		legsForward = true;
		diff = idMath::Fabs( idealLegsYaw - legsYaw );
		idealLegsYaw = idealLegsYaw - idMath::AngleNormalize180( viewAngles.yaw - oldViewYaw );
		if ( diff < 0.1f ) {
			legsYaw = idealLegsYaw;
			blend = false;
		}
	}

	if ( !physicsObj.IsCrouching() ) {
		legsForward = true;
	}

	oldViewYaw = viewAngles.yaw;

	AI_TURN_LEFT = false;
	AI_TURN_RIGHT = false;
	if ( idealLegsYaw < -45.0f ) {
		idealLegsYaw = 0;
		AI_TURN_RIGHT = true;
		blend = true;
	} else if ( idealLegsYaw > 45.0f ) {
		idealLegsYaw = 0;
		AI_TURN_LEFT = true;
		blend = true;
	}

	if ( blend ) {
		const float keep = gameLocal.ScaleDamping( 0.9f );
		legsYaw = legsYaw * keep + idealLegsYaw * ( 1.0f - keep );
	}
	legsAxis = idAngles( 0.0f, legsYaw, 0.0f ).ToMat3();
	if ( hipJoint != INVALID_JOINT ) {
		animator.SetJointAxis( hipJoint, JOINTMOD_WORLD, legsAxis );
	}

	// calculate the blending between down, straight, and up
	frac = viewAngles.pitch / 90.0f;
	if ( frac > 0.0f ) {
		downBlend		= frac;
		forwardBlend	= 1.0f - frac;
		upBlend			= 0.0f;
	} else {
		downBlend		= 0.0f;
		forwardBlend	= 1.0f + frac;
		upBlend			= -frac;
	}

	animator.CurrentAnim( ANIMCHANNEL_TORSO )->SetSyncedAnimWeight( 0, downBlend );
	animator.CurrentAnim( ANIMCHANNEL_TORSO )->SetSyncedAnimWeight( 1, forwardBlend );
	animator.CurrentAnim( ANIMCHANNEL_TORSO )->SetSyncedAnimWeight( 2, upBlend );

	animator.CurrentAnim( ANIMCHANNEL_LEGS )->SetSyncedAnimWeight( 0, downBlend );
	animator.CurrentAnim( ANIMCHANNEL_LEGS )->SetSyncedAnimWeight( 1, forwardBlend );
	animator.CurrentAnim( ANIMCHANNEL_LEGS )->SetSyncedAnimWeight( 2, upBlend );
}

/*
==============
idPlayer::InitAASLocation
==============
*/
void idPlayer::InitAASLocation( void ) {
	int		i;
	int		num;
	idVec3	size;
	idBounds bounds;
	idAAS	*aas;
	idVec3	origin;

	GetFloorPos( 64.0f, origin );

	num = gameLocal.NumAAS();
	aasLocation.SetGranularity( 1 );
	aasLocation.SetNum( num );
	for( i = 0; i < aasLocation.Num(); i++ ) {
		aasLocation[ i ].areaNum = 0;
		aasLocation[ i ].pos = origin;
		aas = gameLocal.GetAAS( i );
		if ( aas && aas->GetSettings() ) {
			size = aas->GetSettings()->boundingBoxes[0][1];
			bounds[0] = -size;
			size.z = 32.0f;
			bounds[1] = size;

			aasLocation[ i ].areaNum = aas->PointReachableAreaNum( origin, bounds, AREA_REACHABLE_WALK );
		}
	}
}

/*
==============
idPlayer::SetAASLocation
==============
*/
void idPlayer::SetAASLocation( void ) {
	int		i;
	int		areaNum;
	idVec3	size;
	idBounds bounds;
	idAAS	*aas;
	idVec3	origin;

	if ( !GetFloorPos( 64.0f, origin ) ) {
		return;
	}

	for( i = 0; i < aasLocation.Num(); i++ ) {
		aas = gameLocal.GetAAS( i );
		if ( !aas ) {
			continue;
		}

		size = aas->GetSettings()->boundingBoxes[0][1];
		bounds[0] = -size;
		size.z = 32.0f;
		bounds[1] = size;

		areaNum = aas->PointReachableAreaNum( origin, bounds, AREA_REACHABLE_WALK );
		if ( areaNum ) {
			aasLocation[ i ].pos = origin;
			aasLocation[ i ].areaNum = areaNum;
		}
	}
}

/*
==============
idPlayer::GetAASLocation
==============
*/
void idPlayer::GetAASLocation( idAAS *aas, idVec3 &pos, int &areaNum ) const {
	int i;

	if ( aas != NULL ) {
		for( i = 0; i < aasLocation.Num(); i++ ) {
			if ( aas == gameLocal.GetAAS( i ) ) {
				areaNum = aasLocation[ i ].areaNum;
				pos = aasLocation[ i ].pos;
				return;
			}
		}
	}

	areaNum = 0;
	pos = physicsObj.GetOrigin();
}

/*
==============
idPlayer::Move
==============
*/
void idPlayer::Move( void ) {
	float newEyeOffset;
	idVec3 oldOrigin;
	idVec3 oldVelocity;
	idVec3 pushVelocity;

	// save old origin and velocity for crashlanding
	oldOrigin = physicsObj.GetOrigin();
	oldVelocity = physicsObj.GetLinearVelocity();
	pushVelocity = physicsObj.GetPushedLinearVelocity();

	// set physics variables
	physicsObj.SetMaxStepHeight( pm_stepsize.GetFloat() );
	physicsObj.SetMaxJumpHeight( pm_jumpheight.GetFloat() );

	if ( noclip ) {
		physicsObj.SetContents( 0 );
		physicsObj.SetMovementType( PM_NOCLIP );
	} else if ( health <= 0 ) {
		physicsObj.SetContents( CONTENTS_CORPSE | CONTENTS_MONSTERCLIP );
		physicsObj.SetMovementType( PM_DEAD );
	} else if ( gameLocal.inCinematic || gameLocal.GetCamera() || privateCameraView ) {
		physicsObj.SetContents( CONTENTS_BODY );
		physicsObj.SetMovementType( PM_FREEZE );
	} else {
		physicsObj.SetContents( CONTENTS_BODY );
		physicsObj.SetMovementType( PM_NORMAL );
	}

	if ( health <= 0 ) {
		physicsObj.SetClipMask( MASK_DEADSOLID );
	} else {
		physicsObj.SetClipMask( MASK_PLAYERSOLID );
	}

	physicsObj.SetDebugLevel( g_debugMove.GetBool() );
	physicsObj.SetPlayerInput( usercmd, viewAngles );

	// FIXME: physics gets disabled somehow
	BecomeActive( TH_PHYSICS );
	RunPhysics();

	// update our last valid AAS location for the AI
	SetAASLocation();

	if ( health <= 0 ) {
		newEyeOffset = pm_deadviewheight.GetFloat();
	} else if ( physicsObj.IsCrouching() ) {
		newEyeOffset = pm_crouchviewheight.GetFloat();
	} else if ( GetBindMaster() && GetBindMaster()->IsType( idAFEntity_Vehicle::Type ) ) {
		newEyeOffset = 0.0f;
	} else {
		newEyeOffset = pm_normalviewheight.GetFloat();
	}

	if ( EyeHeight() != newEyeOffset ) {
		// smooth out duck height changes
		const float keep = gameLocal.ScaleDamping( pm_crouchrate.GetFloat() );
		SetEyeHeight( EyeHeight() * keep + newEyeOffset * ( 1.0f - keep ) );
	}

	if ( noclip || gameLocal.inCinematic ) {
		AI_CROUCH	= false;
		AI_ONGROUND	= false;
		AI_ONLADDER	= false;
		AI_JUMP		= false;
	} else {
		AI_CROUCH	= physicsObj.IsCrouching();
		AI_ONGROUND	= physicsObj.HasGroundContacts();
		AI_ONLADDER	= physicsObj.OnLadder();
		AI_JUMP		= physicsObj.HasJumped();

		// check if we're standing on top of an AI character and give a push if we are
		idEntity *groundEnt = physicsObj.GetGroundEntity();
		if ( groundEnt && groundEnt->IsType( idAI::Type ) ) {
			idVec3 vel = physicsObj.GetLinearVelocity();
			if ( vel.ToVec2().LengthSqr() < 0.1f ) {
				vel.ToVec2() = physicsObj.GetOrigin().ToVec2() - groundEnt->GetPhysics()->GetAbsBounds().GetCenter().ToVec2();
				vel.ToVec2().NormalizeFast();
				vel.ToVec2() *= pm_walkspeed.GetFloat();
			} else {
				// give em a push in the direction they're going
				vel *= gameLocal.ScaleDamping( 1.1f );
			}
			physicsObj.SetLinearVelocity( vel );
		}
	}

	if ( physicsObj.OnLadder() && !noclip ) {
		int old_rung = oldOrigin.z / LADDER_RUNG_DISTANCE;
		int new_rung = physicsObj.GetOrigin().z / LADDER_RUNG_DISTANCE;

		if ( old_rung != new_rung ) {
			StartSound( "snd_stepladder", SND_CHANNEL_ANY, 0, false, NULL );
		}
	}

	BobCycle( pushVelocity );
	CrashLand( oldOrigin, oldVelocity );
}

/*
==============
idPlayer::UpdateHud
==============
*/
void idPlayer::UpdateHud( void ) {
	if ( !hud || entityNumber != gameLocal.localClientNum ) {
		return;
	}

	hud->SetStateString( "hudLag", ( isLagged && gameLocal.isMultiplayer ) ? "1" : "0" );
}

/*
==============
idPlayer::StartFxOnBone
==============
*/
void idPlayer::StartFxOnBone( const char *fx, const char *bone ) {
	idVec3 offset;
	idMat3 axis;
	jointHandle_t jointHandle = GetAnimator()->GetJointHandle( bone );

	if ( jointHandle == INVALID_JOINT ) {
		gameLocal.Printf( "Cannot find bone %s\n", bone );
		return;
	}

	if ( GetAnimator()->GetJointTransform( jointHandle, gameLocal.time, offset, axis ) ) {
		offset = GetPhysics()->GetOrigin() + offset * GetPhysics()->GetAxis();
		axis = axis * GetPhysics()->GetAxis();
	}

	idEntityFx::StartFx( fx, &offset, &axis, this, true );
}

/*
==============
idPlayer::UpdateShadowSuppression
==============
*/
void idPlayer::UpdateShadowSuppression( void ) {
	int				viewID;
	renderEntity_t	*headRenderEnt;

	// the local player doesn't see their own shadow, unless asked for
	viewID = ( gameLocal.isMultiplayer || g_showPlayerShadow.GetBool() ) ? 0 : entityNumber + 1;

	renderEntity.suppressShadowInViewID = viewID;
	if ( head.GetEntity() ) {
		headRenderEnt = head.GetEntity()->GetRenderEntity();
		headRenderEnt->suppressShadowInViewID = viewID;
	}
}

/*
==============
idPlayer::Think
==============
*/
void idPlayer::Think( void ) {
	// latch button actions
	oldButtons = usercmd.buttons;

	// grab out usercmd
	usercmd_t oldCmd = usercmd;
	usercmd = gameLocal.usercmds[ entityNumber ];
	buttonMask &= usercmd.buttons;
	usercmd.buttons &= ~buttonMask;

	if ( gameLocal.inCinematic && gameLocal.skipCinematic ) {
		return;
	}

	// clear the ik before we do anything else so the skeleton doesn't get updated twice
	walkIK.ClearJointMods();

	// if this is the very first frame of the map, set the delta view angles
	// based on the usercmd angles
	if ( !spawnAnglesSet && ( gameLocal.GameState() != GAMESTATE_STARTUP ) ) {
		spawnAnglesSet = true;
		SetViewAngles( spawnAngles );
		oldFlags = usercmd.flags;
	}

	if ( gameLocal.inCinematic ) {
		usercmd.forwardmove = 0;
		usercmd.rightmove = 0;
		usercmd.upmove = 0;
	}

	// freelook centering
	if ( ( usercmd.buttons ^ oldCmd.buttons ) & BUTTON_MLOOK ) {
		centerView.Init( gameLocal.time, 200, viewAngles.pitch, 0 );
	}

	// zooming
	if ( ( usercmd.buttons ^ oldCmd.buttons ) & BUTTON_ZOOM ) {
		if ( usercmd.buttons & BUTTON_ZOOM ) {
			zoomFov.Init( gameLocal.time, 200.0f, CalcFov( false ), ZoomFov() );
		} else {
			zoomFov.Init( gameLocal.time, 200.0f, zoomFov.GetCurrentValue( gameLocal.time ), DefaultFov() );
		}
	}

	EvaluateControls();

	if ( !af.IsActive() ) {
		AdjustBodyAngles();
		CopyJointsFromBodyToHead();
	}

	Move();

	if ( !g_stopTime.GetBool() ) {

		if ( !noclip && ( health > 0 ) && !IsHidden() ) {
			TouchTriggers();
		}

		// update GUIs and vehicle interactions
		UpdateFocus();
		UpdateGuiInput();

		UpdateLocation();

		if ( !af.IsActive() && !gameLocal.inCinematic ) {
			UpdateConditions();
		}

		if ( scriptClass ) {
			// update player script
			UpdateScript();

			// service animations
			if ( !af.IsActive() && !gameLocal.inCinematic ) {
				UpdateAnimState();
				CheckBlink();
			}
		}

		if ( g_dragEntity.GetBool() ) {
			dragEntity.Update( this );
		}

		// clear out our pain flag so we can tell if we recieve any damage between now and the next time we think
		AI_PAIN = false;
	}

	// calculate the exact bobbed view position
	CalculateFirstPersonView();

	// this may use firstPersonView, or a thirdPeroson / camera view
	CalculateRenderView();

	UpdateHud();

	UpdateShadowSuppression();

	if ( !g_stopTime.GetBool() ) {
		UpdateAnimation();

		Present();

		UpdateDamageEffects();

		LinkCombat();

		playerView.CalculateShake();
	}

	if ( !( thinkFlags & TH_THINK ) ) {
		gameLocal.Printf( "player %d not thinking?\n", entityNumber );
	}

	if ( g_showEnemies.GetBool() ) {
		idActor *ent;
		int num = 0;
		for( ent = enemyList.Next(); ent != NULL; ent = ent->enemyNode.Next() ) {
			gameLocal.Printf( "enemy (%d)'%s'\n", ent->entityNumber, ent->name.c_str() );
			gameRenderWorld->DebugBounds( colorRed, ent->GetPhysics()->GetBounds().Expand( 2 ), ent->GetPhysics()->GetOrigin() );
			num++;
		}
		gameLocal.Printf( "%d: enemies\n", num );
	}
}

/*
==============
idPlayer::LookAtKiller
==============
*/
void idPlayer::LookAtKiller( idEntity *inflictor, idEntity *attacker ) {
	idVec3 dir;

	if ( attacker && attacker != this ) {
		dir = attacker->GetPhysics()->GetOrigin() - GetPhysics()->GetOrigin();
	} else if ( inflictor && inflictor != this ) {
		dir = inflictor->GetPhysics()->GetOrigin() - GetPhysics()->GetOrigin();
	} else {
		dir = viewAxis[ 0 ];
	}

	idAngles ang( 0, dir.ToYaw(), 0 );
	SetViewAngles( ang );
}

/*
==============
idPlayer::Kill
==============
*/
void idPlayer::Kill( void ) {
	if ( health > 0 ) {
		godmode = false;
		Damage( this, this, vec3_origin, "damage_suicide", 1.0f, INVALID_JOINT );
	}
}

/*
==============
idPlayer::StartDeath
==============
*/
void idPlayer::StartDeath( void ) {
	AI_DEAD = true;
	if ( gameLocal.scriptSystem.HasEntityFunction( this, "Legs_Death" ) ) {
		SetAnimState( ANIMCHANNEL_LEGS, "Legs_Death", 4 );
	}
	if ( gameLocal.scriptSystem.HasEntityFunction( this, "Torso_Death" ) ) {
		SetAnimState( ANIMCHANNEL_TORSO, "Torso_Death", 4 );
	}
	SetWaitState( "" );

	animator.ClearAllJoints();
}

/*
==============
idPlayer::Killed
==============
*/
void idPlayer::Killed( idEntity *inflictor, idEntity *attacker, int damage, const idVec3 &dir, int location ) {
	float delay;

	assert( !gameLocal.isClient );

	// stop taking knockback once dead
	fl.noknockback = true;
	if ( health < -999 ) {
		health = -999;
	}

	if ( AI_DEAD ) {
		AI_PAIN = true;
		return;
	}

	StartDeath();

	if ( StartRagdoll() ) {
		pm_modelView.SetInteger( 0 );
		minRespawnTime = gameLocal.time + RAGDOLL_DEATH_TIME;
	} else {
		// don't allow respawn until the death anim is done
		delay = spawnArgs.GetFloat( "respawn_delay", "1" );
		minRespawnTime = gameLocal.time + SEC2MS( delay );
	}
	maxRespawnTime = minRespawnTime + MAX_RESPAWN_TIME;

	physicsObj.SetMovementType( PM_DEAD );
	StartSound( "snd_death", SND_CHANNEL_VOICE, 0, false, NULL );
	StopSound( SND_CHANNEL_BODY2, false );

	LookAtKiller( inflictor, attacker );

	physicsObj.SetContents( CONTENTS_CORPSE | CONTENTS_MONSTERCLIP );

	UpdateVisuals();

	gameLocal.world->ProcessEvent( &EV_World_PlayerKilled, this, attacker );
}

/*
==============
idPlayer::GetAIAimTargets
==============
*/
void idPlayer::GetAIAimTargets( const idVec3 &lastSightPos, idVec3 &headPos, idVec3 &chestPos ) {
	idVec3 offset;
	idMat3 axis;
	idVec3 origin;

	if ( chestJoint == INVALID_JOINT || headJoint == INVALID_JOINT ) {
		idActor::GetAIAimTargets( lastSightPos, headPos, chestPos );
		return;
	}

	origin = lastSightPos - physicsObj.GetOrigin();

	GetJointWorldTransform( headJoint, gameLocal.time, offset, axis );
	headPos = offset + origin;

	GetJointWorldTransform( chestJoint, gameLocal.time, offset, axis );
	chestPos = offset + origin;
}

/*
==============
idPlayer::CalcDamagePoints
==============
*/
int idPlayer::CalcDamagePoints( idEntity *inflictor, idEntity *attacker, const idDict *damageDef, const float damageScale, const int location ) {
	int damage;

	damageDef->GetInt( "damage", "20", damage );
	damage = GetDamageForLocation( damage, location );
	damage *= damageScale;

	if ( attacker == this ) {
		damage *= damageDef->GetFloat( "selfDamageScale", "1" );
	}

	// check for completely getting out of the damage
	if ( godmode && !damageDef->GetBool( "noGod" ) ) {
		damage = 0;
	}

	// inform the attacker that they hit someone
	attacker->DamageFeedback( this, inflictor, damage );

	return damage;
}

/*
============
idPlayer::Damage

this		entity that is being damaged
inflictor	entity that is causing the damage
attacker	entity that caused the inflictor to damage targ
	example: this=monster, inflictor=rocket, attacker=player

dir			direction of the attack for knockback in global space

damageDef	an idDict with all the options for damage effects

inflictor, attacker, dir, and point can be NULL for environmental effects
============
*/
void idPlayer::Damage( idEntity *inflictor, idEntity *attacker, const idVec3 &dir,
					   const char *damageDefName, const float damageScale, const int location ) {
	idVec3		kick;
	int			damage;
	int			knockback;
	idVec3		damage_from;
	idVec3		localDamageVector;
	float		attackerPushScale;

	// damage is only processed on server
	if ( gameLocal.isClient ) {
		return;
	}

	if ( !fl.takedamage || noclip || gameLocal.inCinematic ) {
		return;
	}

	if ( !inflictor ) {
		inflictor = gameLocal.world;
	}
	if ( !attacker ) {
		attacker = gameLocal.world;
	}

	const idDeclEntityDef *damageDef = gameLocal.FindEntityDef( damageDefName, false );
	if ( !damageDef ) {
		gameLocal.Warning( "Unknown damageDef '%s'", damageDefName );
		return;
	}

	if ( damageDef->dict.GetBool( "ignore_player" ) ) {
		return;
	}

	if ( gameLocal.isMultiplayer ) {
		idScriptEventReturn result;
		gameLocal.world->ProcessEvent( &EV_World_CanDamagePlayer, this, attacker );
		if ( !result.intValue ) {
			return;
		}
	}

	damage = CalcDamagePoints( inflictor, attacker, &damageDef->dict, damageScale, location );

	// determine knockback
	damageDef->dict.GetInt( "knockback", "20", knockback );

	if ( knockback != 0 && !fl.noknockback ) {
		if ( attacker == this ) {
			damageDef->dict.GetFloat( "attackerPushScale", "0", attackerPushScale );
		} else {
			attackerPushScale = 1.0f;
		}

		kick = dir;
		kick.Normalize();
		kick *= g_knockback.GetFloat() * knockback * attackerPushScale / 200.0f;
		physicsObj.SetLinearVelocity( physicsObj.GetLinearVelocity() + kick );

		// set the timer so that the player can't cancel out the movement immediately
		physicsObj.SetKnockBack( idMath::ClampInt( 50, 200, knockback * 2 ) );
	}

	if ( g_debugDamage.GetInteger() ) {
		gameLocal.Printf( "client:%i health:%i damage:%i\n", entityNumber, health, damage );
	}

	// move the world direction vector to local coordinates
	damage_from = dir;
	damage_from.Normalize();

	viewAxis.ProjectVector( damage_from, localDamageVector );

	// add to the damage inflicted on a player this frame
	// the total will be turned into screen blends and view angle kicks
	// at the end of the frame
	if ( health > 0 ) {
		playerView.DamageImpulse( localDamageVector, &damageDef->dict );
	}

	// do the damage
	if ( damage > 0 ) {
		health -= damage;
		lastDmgTime = gameLocal.time;

		if ( health <= 0 ) {
			Killed( inflictor, attacker, damage, dir, location );
		} else {
			// force a blink
			blink_time = 0;

			// let the anim script know we took damage
			AI_PAIN = Pain( inflictor, attacker, damage, dir, location );
		}
	} else {
		// don't accumulate impulses
		if ( af.IsLoaded() ) {
			// clear impacts
			af.Rest();

			// physics is turned off by calling af.Rest()
			BecomeActive( TH_PHYSICS );
		}
	}

	lastDamageDef = damageDef->Index();
	lastDamageDir = damage_from;
	lastDamageLocation = location;
}

/*
==============
idPlayer::Teleport
==============
*/
void idPlayer::Teleport( const idVec3 &origin, const idAngles &angles, idEntity *destination ) {
	idVec3 org;

	SetOrigin( origin + idVec3( 0, 0, CM_CLIP_EPSILON ) );
	if ( !gameLocal.isMultiplayer && GetFloorPos( 16.0f, org ) ) {
		SetOrigin( org );
	}

	// clear the ik heights so model doesn't appear in the wrong place
	walkIK.EnableAll();

	GetPhysics()->SetLinearVelocity( vec3_origin );

	SetViewAngles( angles );

	legsYaw = 0.0f;
	idealLegsYaw = 0.0f;
	oldViewYaw = viewAngles.yaw;

	if ( gameLocal.isMultiplayer ) {
		playerView.Flash( colorWhite, 140 );
	}

	UpdateVisuals();

	teleportEntity = destination;

	if ( !gameLocal.isClient && !noclip ) {
		if ( gameLocal.isMultiplayer ) {
			// kill anything at the new position or mark for kill depending on immediate or delayed teleport
			gameLocal.KillBox( this, destination != NULL );
		} else {
			// kill anything at the new position
			gameLocal.KillBox( this, true );
		}
	}
}

/*
==============
idPlayer::SetPrivateCameraView
==============
*/
void idPlayer::SetPrivateCameraView( idCamera *camView ) {
	privateCameraView = camView;
	if ( camView ) {
		Hide();
	} else {
		Show();
	}
}

/*
==============
idPlayer::DefaultFov
==============
*/
float idPlayer::DefaultFov( void ) const {
	return g_fov.GetFloat();
}

/*
==============
idPlayer::ZoomFov
==============
*/
float idPlayer::ZoomFov( void ) const {
	return spawnArgs.GetFloat( "zoomFov", "45" );
}

/*
==============
idPlayer::CalcFov
==============
*/
float idPlayer::CalcFov( bool honorZoom ) {
	float fov;

	if ( fovOverride > 0.0f ) {
		return idMath::ClampFloat( 1.0f, 179.0f, fovOverride );
	}

	if ( zoomFov.IsDone( gameLocal.time ) ) {
		fov = ( honorZoom && ( usercmd.buttons & BUTTON_ZOOM ) ) ? ZoomFov() : DefaultFov();
	} else {
		fov = zoomFov.GetCurrentValue( gameLocal.time );
	}

	// bound normal viewsize
	return idMath::ClampFloat( 1.0f, 179.0f, fov );
}

/*
==============
idPlayer::OffsetThirdPersonView
==============
*/
void idPlayer::OffsetThirdPersonView( float angle, float range, float height, bool clip ) {
	idVec3			view;
	idVec3			focusAngles;
	trace_t			trace;
	idVec3			focusPoint;
	float			focusDist;
	float			forwardScale, sideScale;
	idVec3			origin;
	idAngles		angles;
	idMat3			axis;
	idBounds		bounds;

	angles = viewAngles;
	GetViewPos( origin, axis );

	if ( angle ) {
		angles.pitch = 0.0f;
	}

	if ( angles.pitch > 45.0f ) {
		angles.pitch = 45.0f;		// don't go too far overhead
	}

	focusPoint = origin + angles.ToForward() * THIRD_PERSON_FOCUS_DISTANCE;
	focusPoint.z += height;
	view = origin;
	view.z += 8 + height;

	angles.pitch *= 0.5f;
	renderView->viewaxis = angles.ToMat3() * physicsObj.GetGravityAxis();

	idMath::SinCos( DEG2RAD( angle ), sideScale, forwardScale );
	view -= range * forwardScale * renderView->viewaxis[ 0 ];
	view += range * sideScale * renderView->viewaxis[ 1 ];

	if ( clip ) {
		// trace a ray from the origin to the viewpoint to make sure the view isn't
		// in a solid block.  Use an 8 by 8 block to prevent the view from near clipping anything
		bounds = idBounds( idVec3( -4, -4, -4 ), idVec3( 4, 4, 4 ) );
		gameLocal.clip.TraceBounds( trace, origin, view, bounds, MASK_SOLID, this );
		if ( trace.fraction != 1.0f ) {
			view = trace.endpos;
			view.z += ( 1.0f - trace.fraction ) * 32.0f;

			// try another trace to this position, because a tunnel may have the ceiling
			// close enough that this is poking out
			gameLocal.clip.TraceBounds( trace, origin, view, bounds, MASK_SOLID, this );
			view = trace.endpos;
		}
	}

	// select pitch to look at focus point from vieword
	focusPoint -= view;
	focusDist = idMath::Sqrt( focusPoint[0] * focusPoint[0] + focusPoint[1] * focusPoint[1] );
	if ( focusDist < 1.0f ) {
		focusDist = 1.0f;	// should never happen
	}

	angles.pitch = - RAD2DEG( atan2( focusPoint.z, focusDist ) );
	angles.yaw -= angle;

	renderView->vieworg = view;
	renderView->viewaxis = angles.ToMat3() * physicsObj.GetGravityAxis();
	renderView->viewID = 0;
}

/*
==============
idPlayer::GetEyePosition
==============
*/
idVec3 idPlayer::GetEyePosition( void ) const {
	idVec3 org;

	// use the smoothed origin for the other clients in multiplayer
	if ( gameLocal.isClient && entityNumber != gameLocal.localClientNum ) {
		org = smoothedOrigin;
	} else {
		org = GetPhysics()->GetOrigin();
	}
	return org + ( GetPhysics()->GetGravityNormal() * -eyeOffset.z );
}

/*
==============
idPlayer::GetViewPos
==============
*/
void idPlayer::GetViewPos( idVec3 &origin, idMat3 &axis ) const {
	idAngles angles;

	// if dead, fix the angle and don't add any kick
	if ( health <= 0 ) {
		angles.yaw = viewAngles.yaw;
		angles.roll = 40;
		angles.pitch = -15;
		axis = angles.ToMat3();
		origin = GetEyePosition();
	} else {
		origin = GetEyePosition() + viewBob;
		angles = viewAngles + viewBobAngles + playerView.AngleOffset();

		axis = angles.ToMat3() * physicsObj.GetGravityAxis();

		// adjust the origin based on the camera nodal distance (eye distance from neck)
		origin += physicsObj.GetGravityNormal() * g_viewNodalZ.GetFloat();
		origin += axis[0] * g_viewNodalX.GetFloat() + axis[2] * g_viewNodalZ.GetFloat();
	}
}

/*
==============
idPlayer::CalculateFirstPersonView
==============
*/
void idPlayer::CalculateFirstPersonView( void ) {
	if ( ( pm_modelView.GetInteger() == 1 ) || ( ( pm_modelView.GetInteger() == 2 ) && ( health <= 0 ) ) ) {
		//	Displays the view from the point of view of the "camera" joint in the player model

		idMat3 axis;
		idVec3 origin;
		idAngles ang;

		ang = viewBobAngles + playerView.AngleOffset();
		ang.yaw += viewAxis[ 0 ].ToYaw();

		jointHandle_t joint = animator.GetJointHandle( "camera" );
		animator.GetJointTransform( joint, gameLocal.time, origin, axis );
		firstPersonViewOrigin = ( origin + modelOffset ) * ( viewAxis * physicsObj.GetGravityAxis() ) + physicsObj.GetOrigin() + viewBob;
		firstPersonViewAxis = axis * ang.ToMat3() * physicsObj.GetGravityAxis();
	} else {
		// offset for local bobbing and kicks
		GetViewPos( firstPersonViewOrigin, firstPersonViewAxis );
	}
}

/*
==============
idPlayer::GetRenderView
==============
*/
renderView_t *idPlayer::GetRenderView( void ) {
	return renderView;
}

/*
==============
idPlayer::CalculateRenderView
==============
*/
void idPlayer::CalculateRenderView( void ) {
	int i;
	float range;

	if ( !renderView ) {
		renderView = new renderView_t;
	}
	memset( renderView, 0, sizeof( *renderView ) );

	// copy global shader parms
	for( i = 0; i < MAX_GLOBAL_SHADER_PARMS; i++ ) {
		renderView->shaderParms[ i ] = gameLocal.globalShaderParms[ i ];
	}
	renderView->globalMaterial = gameLocal.GetGlobalMaterial();
	renderView->time = gameLocal.time;

	// calculate size of 3D view
	renderView->x = 0;
	renderView->y = 0;
	renderView->width = SCREEN_WIDTH;
	renderView->height = SCREEN_HEIGHT;
	renderView->viewID = 0;

	// check if we should be drawing from a camera's POV
	if ( !noclip && (gameLocal.GetCamera() || privateCameraView) ) {
		// get origin, axis, and fov
		if ( privateCameraView ) {
			privateCameraView->GetViewParms( renderView );
		} else {
			gameLocal.GetCamera()->GetViewParms( renderView );
		}
	} else {
		if ( g_stopTime.GetBool() ) {
			renderView->vieworg = firstPersonViewOrigin;
			renderView->viewaxis = firstPersonViewAxis;

			if ( !pm_thirdPerson.GetBool() ) {
				// set the viewID to the clientNum + 1, so we can suppress the right player bodies
				renderView->viewID = entityNumber + 1;
			}
		} else if ( pm_thirdPerson.GetBool() ) {
			OffsetThirdPersonView( pm_thirdPersonAngle.GetFloat(), pm_thirdPersonRange.GetFloat(), pm_thirdPersonHeight.GetFloat(), pm_thirdPersonClip.GetBool() );
		} else if ( pm_thirdPersonDeath.GetBool() && health <= 0 ) {
			range = gameLocal.time < minRespawnTime ? ( gameLocal.time + RAGDOLL_DEATH_TIME - minRespawnTime ) * ( 120.0f / RAGDOLL_DEATH_TIME ) : 120.0f;
			OffsetThirdPersonView( 0.0f, 20.0f + range, 0.0f, false );
		} else {
			renderView->vieworg = firstPersonViewOrigin;
			renderView->viewaxis = firstPersonViewAxis;

			// set the viewID to the clientNum + 1, so we can suppress the right player bodies
			renderView->viewID = entityNumber + 1;
		}

		// field of view
		gameLocal.CalcFov( CalcFov( true ), renderView->fov_x, renderView->fov_y );
	}

	if ( renderView->fov_y == 0 ) {
		common->Error( "renderView->fov_y == 0" );
	}

	if ( g_showviewpos.GetBool() ) {
		gameLocal.Printf( "%s : %s\n", renderView->vieworg.ToString(), renderView->viewaxis.ToAngles().ToString() );
	}
}

/*
==============
idPlayer::OnLadder
==============
*/
bool idPlayer::OnLadder( void ) const {
	return physicsObj.OnLadder();
}

/*
==============
idPlayer::Event_GetButtons
==============
*/
void idPlayer::Event_GetButtons( void ) {
	idScriptSystem::ReturnInt( usercmd.buttons );
}

/*
==============
idPlayer::Event_GetMove
==============
*/
void idPlayer::Event_GetMove( void ) {
	idVec3 move( usercmd.forwardmove, usercmd.rightmove, usercmd.upmove );
	idScriptSystem::ReturnVector( move );
}

/*
==============
idPlayer::Event_GetViewAngles
==============
*/
void idPlayer::Event_GetViewAngles( void ) {
	idScriptSystem::ReturnVector( idVec3( viewAngles[0], viewAngles[1], viewAngles[2] ) );
}

/*
==============
idPlayer::Event_GiveItem
==============
*/
void idPlayer::Event_GiveItem( const char *itemName, int count ) {
	GiveItem( itemName, count );
}

/*
==============
idPlayer::Event_RemoveItem
==============
*/
void idPlayer::Event_RemoveItem( const char *itemName, int count ) {
	RemoveItem( itemName, count );
}

/*
==============
idPlayer::Event_GetItemCount
==============
*/
void idPlayer::Event_GetItemCount( const char *itemName ) {
	idScriptSystem::ReturnInt( GetItemCount( itemName ) );
}

/*
==============
idPlayer::Event_SetHudParm
==============
*/
void idPlayer::Event_SetHudParm( const char *key, const char *value ) {
	if ( hud ) {
		hud->SetStateString( key, value );
		hud->StateChanged( gameLocal.time );
	}
}

/*
==============
idPlayer::Event_HudEvent
==============
*/
void idPlayer::Event_HudEvent( const char *eventName ) {
	if ( hud ) {
		hud->HandleNamedEvent( eventName );
	}
}

/*
==============
idPlayer::TeleportDeath
==============
*/
void idPlayer::TeleportDeath( int killer ) {
	teleportKiller = killer;
}

/*
==================
idPlayer::Event_GetPlayerNum
==================
*/
void idPlayer::Event_GetPlayerNum( void ) {
	idScriptSystem::ReturnInt( entityNumber );
}

/*
==================
idPlayer::Event_GetUserInfo

Value of a cvar with CVAR_USERINFO on the computer of the player
==================
*/
void idPlayer::Event_GetUserInfo( const char *name ) {
	idScriptSystem::ReturnString( GetUserInfo()->GetString( name ) );
}

/*
==================
idPlayer::Event_IsNewPlayer

Only true until PlayerJoined was called for the first map
==================
*/
void idPlayer::Event_IsNewPlayer( void ) {
	idScriptSystem::ReturnInt( !gameLocal.clientHasPlayed[ entityNumber ] );
}

/*
==================
idPlayer::Event_GetPing

The clients only know it if a script sends it to them
==================
*/
void idPlayer::Event_GetPing( void ) {
	const bool remote = gameLocal.isServer && entityNumber != gameLocal.localClientNum;
	idScriptSystem::ReturnInt( remote ? networkSystem->ServerGetClientPing( entityNumber ) : 0 );
}

/*
==================
idPlayer::Event_GetTeam
==================
*/
void idPlayer::Event_GetTeam( void ) {
	idScriptSystem::ReturnInt( team );
}

/*
==================
idPlayer::Event_SetTeam
==================
*/
void idPlayer::Event_SetTeam( int newTeam ) {
	if ( gameLocal.isClient ) {
		gameLocal.Error( "only the server can change the team of a player" );
	}
	team = idMath::ClampShort( newTeam );
}

/*
==================
idPlayer::Event_Respawn

Happens in the next frame, because the scripts of the player start again
==================
*/
void idPlayer::Event_Respawn( void ) {
	if ( gameLocal.isClient ) {
		gameLocal.Error( "only the server can respawn a player" );
	}
	forceRespawn = true;
}

/*
==================
idPlayer::Event_UpdateRespawn

Called in every frame while the player is dead
==================
*/
void idPlayer::Event_UpdateRespawn( void ) {
	if ( ( gameLocal.time > minRespawnTime && ( usercmd.buttons & BUTTON_ATTACK ) ) || gameLocal.time > maxRespawnTime ) {
		forceRespawn = true;
	}
}

/*
==================
idPlayer::Event_Kick
==================
*/
void idPlayer::Event_Kick( void ) {
	if ( gameLocal.isClient ) {
		gameLocal.Error( "only the server can kick a player" );
	}
	// not right now, because the script could still use the player
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "kick %d\n", entityNumber ) );
}

/*
==============
idPlayer::Event_ExitTeleporter
==============
*/
void idPlayer::Event_ExitTeleporter( void ) {
	idEntity	*exitEnt;
	float		pushVel;

	// verify and setup
	exitEnt = teleportEntity.GetEntity();
	if ( !exitEnt ) {
		common->DPrintf( "Event_ExitTeleporter player %d while not being teleported\n", entityNumber );
		return;
	}

	pushVel = exitEnt->spawnArgs.GetFloat( "push", "300" );

	if ( gameLocal.isServer ) {
		ServerSendEvent( EVENT_EXIT_TELEPORTER, NULL, false, -1 );
	}

	SetPrivateCameraView( NULL );
	// setup origin and push according to the exit target
	SetOrigin( exitEnt->GetPhysics()->GetOrigin() + idVec3( 0, 0, CM_CLIP_EPSILON ) );
	SetViewAngles( exitEnt->GetPhysics()->GetAxis().ToAngles() );
	physicsObj.SetLinearVelocity( exitEnt->GetPhysics()->GetAxis()[ 0 ] * pushVel );
	physicsObj.ClearPushedVelocity();
	// teleport fx
	playerView.Flash( colorWhite, 120 );

	// clear the ik heights so model doesn't appear in the wrong place
	walkIK.EnableAll();

	UpdateVisuals();

	StartSound( "snd_teleport_exit", SND_CHANNEL_ANY, 0, false, NULL );

	if ( teleportKiller != -1 ) {
		// we got killed while being teleported
		Damage( gameLocal.entities[ teleportKiller ], gameLocal.entities[ teleportKiller ], vec3_origin, "damage_telefrag", 1.0f, INVALID_JOINT );
		teleportKiller = -1;
	} else {
		// kill anything that would have waited at teleport exit
		gameLocal.KillBox( this );
	}
	teleportEntity = NULL;
}

/*
==============
idPlayer::ClientPredictionThink
==============
*/
void idPlayer::ClientPredictionThink( void ) {
	oldFlags = usercmd.flags;
	oldButtons = usercmd.buttons;

	usercmd = gameLocal.usercmds[ entityNumber ];

	if ( entityNumber != gameLocal.localClientNum ) {
		// ignore attack button of other clients. that's no good for predictions
		usercmd.buttons &= ~BUTTON_ATTACK;
	}

	buttonMask &= usercmd.buttons;
	usercmd.buttons &= ~buttonMask;

	// clear the ik before we do anything else so the skeleton doesn't get updated twice
	walkIK.ClearJointMods();

	// only the local client may send impulses
	if ( gameLocal.isNewFrame && entityNumber == gameLocal.localClientNum ) {
		if ( ( usercmd.flags & UCF_IMPULSE_SEQUENCE ) != ( oldFlags & UCF_IMPULSE_SEQUENCE ) ) {
			PerformImpulse( usercmd.impulse );
		}
	}

	AdjustSpeed();

	UpdateViewAngles();

	// update the smoothed view angles
	if ( gameLocal.framenum >= smoothedFrame && entityNumber != gameLocal.localClientNum ) {
		idAngles anglesDiff = viewAngles - smoothedAngles;
		anglesDiff.Normalize180();
		if ( idMath::Fabs( anglesDiff.yaw ) < 90.0f && idMath::Fabs( anglesDiff.pitch ) < 90.0f ) {
			// smoothen by pushing back to the previous angles
			viewAngles -= gameLocal.clientSmoothing * anglesDiff;
			viewAngles.Normalize180();
		}
		smoothedAngles = viewAngles;
	}
	smoothedOriginUpdated = false;

	if ( !af.IsActive() ) {
		AdjustBodyAngles();
	}

	if ( !isLagged ) {
		// don't allow client to move when lagged
		Move();
	}

	// update GUIs and vehicle interactions
	UpdateFocus();
	UpdateGuiInput();

	if ( !af.IsActive() ) {
		UpdateConditions();

		// service animations
		if ( scriptClass ) {
			UpdateAnimState();
			CheckBlink();
		}
	}

	// clear out our pain flag so we can tell if we recieve any damage between now and the next time we think
	AI_PAIN = false;

	// calculate the exact bobbed view position
	CalculateFirstPersonView();

	// this may use firstPersonView, or a thirdPerson / camera view
	CalculateRenderView();

	UpdateHud();

	UpdateShadowSuppression();

	if ( !gameLocal.inCinematic ) {
		UpdateAnimation();
	}

	Present();

	UpdateDamageEffects();

	LinkCombat();

	if ( gameLocal.isNewFrame && entityNumber == gameLocal.localClientNum ) {
		playerView.CalculateShake();
	}
}

/*
==============
idPlayer::GetPhysicsToVisualTransform
==============
*/
bool idPlayer::GetPhysicsToVisualTransform( idVec3 &origin, idMat3 &axis ) {
	if ( af.IsActive() ) {
		af.GetPhysicsToVisualTransform( origin, axis );
		return true;
	}

	// smoothen the rendered origin and angles of other clients
	// smooth self origin if snapshots are telling us prediction is off
	if ( gameLocal.isClient && gameLocal.framenum >= smoothedFrame && ( entityNumber != gameLocal.localClientNum || selfSmooth ) ) {
		// render origin and axis
		idMat3 renderAxis = viewAxis * GetPhysics()->GetAxis();
		idVec3 renderOrigin = GetPhysics()->GetOrigin() + modelOffset * renderAxis;

		// update the smoothed origin
		if ( !smoothedOriginUpdated ) {
			idVec2 originDiff = renderOrigin.ToVec2() - smoothedOrigin.ToVec2();
			if ( originDiff.LengthSqr() < Square( 100.0f ) ) {
				// smoothen by pushing back to the previous position
				if ( selfSmooth ) {
					assert( entityNumber == gameLocal.localClientNum );
					renderOrigin.ToVec2() -= net_clientSelfSmoothing.GetFloat() * originDiff;
				} else {
					renderOrigin.ToVec2() -= gameLocal.clientSmoothing * originDiff;
				}
			}
			smoothedOrigin = renderOrigin;

			smoothedFrame = gameLocal.framenum;
			smoothedOriginUpdated = true;
		}

		axis = idAngles( 0.0f, smoothedAngles.yaw, 0.0f ).ToMat3();
		origin = ( smoothedOrigin - GetPhysics()->GetOrigin() ) * axis.Transpose();

	} else {

		axis = viewAxis;
		origin = modelOffset;
	}
	return true;
}

/*
==============
idPlayer::GetPhysicsToSoundTransform
==============
*/
bool idPlayer::GetPhysicsToSoundTransform( idVec3 &origin, idMat3 &axis ) {
	idCamera *camera;

	if ( privateCameraView ) {
		camera = privateCameraView;
	} else {
		camera = gameLocal.GetCamera();
	}

	if ( camera ) {
		renderView_t view;

		memset( &view, 0, sizeof( view ) );
		camera->GetViewParms( &view );
		origin = view.vieworg;
		axis = view.viewaxis;
		return true;
	} else {
		return idActor::GetPhysicsToSoundTransform( origin, axis );
	}
}

/*
==============
idPlayer::WriteToSnapshot
==============
*/
void idPlayer::WriteToSnapshot( idBitMsgDelta &msg ) const {
	physicsObj.WriteToSnapshot( msg );
	WriteBindToSnapshot( msg );
	msg.WriteDeltaFloat( 0.0f, deltaViewAngles[0] );
	msg.WriteDeltaFloat( 0.0f, deltaViewAngles[1] );
	msg.WriteDeltaFloat( 0.0f, deltaViewAngles[2] );
	msg.WriteShort( health );
	msg.WriteShort( team );
	msg.WriteBits( gameLocal.ServerRemapDecl( -1, DECL_ENTITYDEF, lastDamageDef ), gameLocal.entityDefBits );
	msg.WriteDir( lastDamageDir, 9 );
	msg.WriteShort( lastDamageLocation );
	msg.WriteBits( isLagged, 1 );
}

/*
==============
idPlayer::ReadFromSnapshot
==============
*/
void idPlayer::ReadFromSnapshot( const idBitMsgDelta &msg ) {
	int		oldHealth;
	bool	stateHitch;

	stateHitch = ( snapshotSequence - lastSnapshotSequence > 1 );
	lastSnapshotSequence = snapshotSequence;

	oldHealth = health;

	physicsObj.ReadFromSnapshot( msg );
	ReadBindFromSnapshot( msg );
	deltaViewAngles[0] = msg.ReadDeltaFloat( 0.0f );
	deltaViewAngles[1] = msg.ReadDeltaFloat( 0.0f );
	deltaViewAngles[2] = msg.ReadDeltaFloat( 0.0f );
	health = msg.ReadShort();
	team = msg.ReadShort();
	lastDamageDef = gameLocal.ClientRemapDecl( DECL_ENTITYDEF, msg.ReadBits( gameLocal.entityDefBits ) );
	lastDamageDir = msg.ReadDir( 9 );
	lastDamageLocation = msg.ReadShort();
	isLagged = msg.ReadBits( 1 ) != 0;

	// no msg reading below this

	if ( oldHealth > 0 && health <= 0 ) {
		// die
		StartDeath();
		StartRagdoll();
		physicsObj.SetMovementType( PM_DEAD );
		if ( !stateHitch ) {
			StartSound( "snd_death", SND_CHANNEL_VOICE, 0, false, NULL );
		}
	} else if ( oldHealth <= 0 && health > 0 ) {
		// respawn, but keep the health we just got from the server
		int newHealth = health;
		Init();
		health = newHealth;
		AI_DEAD = false;
		StopRagdoll();
		SetPhysics( &physicsObj );
		physicsObj.EnableClip();
		SetCombatContents( true );
		// it starts again like the one of the server
		ResetScript();
	} else if ( health < oldHealth && health > 0 ) {
		lastDmgTime = gameLocal.time;
		if ( !stateHitch ) {
			// damage feedback
			const idDeclEntityDef *def = static_cast<const idDeclEntityDef *>( declManager->DeclByIndex( DECL_ENTITYDEF, lastDamageDef, false ) );
			if ( def ) {
				playerView.DamageImpulse( lastDamageDir * viewAxis.Transpose(), &def->dict );
				AI_PAIN = Pain( NULL, NULL, oldHealth - health, lastDamageDir, lastDamageLocation );
			} else {
				common->Warning( "NET: no damage def for damage feedback '%d'\n", lastDamageDef );
			}
		}
	}

	// If the player is alive, restore proper physics object
	if ( health > 0 && IsActiveAF() ) {
		StopRagdoll();
		SetPhysics( &physicsObj );
		physicsObj.EnableClip();
		SetCombatContents( true );
	}

	if ( msg.HasChanged() ) {
		UpdateVisuals();
	}
}

/*
==============
idPlayer::WritePlayerStateToSnapshot
==============
*/
void idPlayer::WritePlayerStateToSnapshot( idBitMsgDelta &msg ) const {
	msg.WriteByte( bobCycle );
	msg.WriteInt( stepUpTime );
	msg.WriteFloat( stepUpDelta );
}

/*
==============
idPlayer::ReadPlayerStateFromSnapshot
==============
*/
void idPlayer::ReadPlayerStateFromSnapshot( const idBitMsgDelta &msg ) {
	bobCycle = msg.ReadByte();
	stepUpTime = msg.ReadInt();
	stepUpDelta = msg.ReadFloat();
}

/*
==============
idPlayer::ServerReceiveEvent
==============
*/
bool idPlayer::ServerReceiveEvent( int event, int time, const idBitMsg &msg ) {

	if ( idEntity::ServerReceiveEvent( event, time, msg ) ) {
		return true;
	}

	// client->server events
	switch( event ) {
		case EVENT_IMPULSE: {
			PerformImpulse( msg.ReadBits( 6 ) );
			return true;
		}
		default: {
			return false;
		}
	}
}

/*
==============
idPlayer::ClientReceiveEvent
==============
*/
bool idPlayer::ClientReceiveEvent( int event, int time, const idBitMsg &msg ) {
	switch ( event ) {
		case EVENT_EXIT_TELEPORTER:
			Event_ExitTeleporter();
			return true;
		case EVENT_ABORT_TELEPORTER:
			SetPrivateCameraView( NULL );
			return true;
		default:
			break;
	}

	return idActor::ClientReceiveEvent( event, time, msg );
}
