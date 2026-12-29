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

#ifndef __GAME_PLAYER_H__
#define __GAME_PLAYER_H__

#include "idlib/math/Interpolate.h"

#include "physics/Physics_Player.h"
#include "Actor.h"
#include "PlayerView.h"
#include "GameEdit.h"

/*
===============================================================================

	General purpose player entity.

	Handles movement, the view, health, a simple inventory, world GUIs and
	vehicles. Everything is optional: a player works without a model, a script
	object, a HUD or a cursor. Projects build their game specific behaviour on
	top of this, from the script object or by deriving from it.

===============================================================================
*/

extern const idEventDef EV_Player_GetButtons;
extern const idEventDef EV_Player_GetMove;
extern const idEventDef EV_Player_GetViewAngles;
extern const idEventDef EV_Player_ExitTeleporter;

const float THIRD_PERSON_FOCUS_DISTANCE	= 512.0f;
const float FOCUS_DISTANCE = 80.0f;			// maximum distance to use GUIs and vehicles
const int	LAND_DEFLECT_TIME = 150;
const int	LAND_RETURN_TIME = 300;
const int	FOCUS_TIME = 300;
const int	FOCUS_GUI_TIME = 500;

typedef struct navLocation_s {
	int		areaNum;
	idVec3	pos;

	void	Save( idSaveGame *savefile ) const;
	void	Restore( idRestoreGame *savefile );
} navLocation_t;

SAVE_MEMBERS
class idPlayer : public idActor {
public:
	enum {
		EVENT_IMPULSE = idEntity::EVENT_MAXEVENTS,
		EVENT_EXIT_TELEPORTER,
		EVENT_ABORT_TELEPORTER,
		EVENT_MAXEVENTS
	};

	usercmd_t				usercmd;

	class idPlayerView		playerView;			// handles damage kicks and effects

	bool					noclip;
	bool					godmode;

	NOT_SAVED
	bool					spawnAnglesSet;		// on first usercmd, we must set deltaAngles
	idAngles				spawnAngles;
	idAngles				viewAngles;			// player view angles
	idAngles				cmdAngles;			// player cmd angles

	int						buttonMask;
	int						oldButtons;
	int						oldFlags;

	SCRIPT_VAR bool			AI_FORWARD;
	SCRIPT_VAR bool			AI_BACKWARD;
	SCRIPT_VAR bool			AI_STRAFE_LEFT;
	SCRIPT_VAR bool			AI_STRAFE_RIGHT;
	SCRIPT_VAR bool			AI_ATTACK_HELD;
	SCRIPT_VAR bool			AI_JUMP;
	SCRIPT_VAR bool			AI_CROUCH;
	SCRIPT_VAR bool			AI_ONGROUND;
	SCRIPT_VAR bool			AI_ONLADDER;
	SCRIPT_VAR bool			AI_DEAD;
	SCRIPT_VAR bool			AI_RUN;
	SCRIPT_VAR bool			AI_PAIN;
	SCRIPT_VAR bool			AI_HARDLANDING;
	SCRIPT_VAR bool			AI_SOFTLANDING;
	SCRIPT_VAR bool			AI_TELEPORT;
	SCRIPT_VAR bool			AI_TURN_LEFT;
	SCRIPT_VAR bool			AI_TURN_RIGHT;

	idUserInterface *		hud;				// MP: is NULL if not local player
	idUserInterface *		cursor;

	KEY( "maxhealth", "100" )
	int						maxHealth;			// most health that the player can have
	idDict					inventory;			// item name -> count
	int						lastDmgTime;

	bool					forceRespawn;
	int						minRespawnTime;		// can respawn when time > this
	int						maxRespawnTime;		// force respawn after this time

	bool					isLagged;			// replicated from server, true if packets haven't been received from client.

	idEntityPtr<idEntity>	teleportEntity;		// while being teleported, this is set to the entity we'll use for exit
	int						teleportKiller;		// entity number of an entity killing us at teleporter exit

	// the first person view values are always calculated, even
	// if a third person view is used
	idVec3					firstPersonViewOrigin;
	idMat3					firstPersonViewAxis;

	NOT_SAVED
	idDragEntity			dragEntity;

public:
	CLASS_PROTOTYPE( idPlayer );

							idPlayer();
	virtual					~idPlayer();

	void					Spawn( void );
	void					Think( void );

	// save games
	void					Save( idSaveGame *savefile ) const;					// archives object for save game file
	void					Restore( idRestoreGame *savefile );					// unarchives object from save game file

	void					Init( void );
	void					PrepareForRestart( void );
	virtual void			Restart( void );
							// the player joined, or the map started again
	void					EnterGame( void );
							// where g_playFrom says, or as close as there is room for the player
	bool					FindPlayFromPoint( idVec3 &origin, idAngles &angles );
	void					SelectInitialSpawnPoint( idVec3 &origin, idAngles &angles );
	void					SpawnFromSpawnSpot( void );
	void					SpawnToPoint( const idVec3	&spawn_origin, const idAngles &spawn_angles );
	void					SetClipModel( void );

	void					SavePersistantInfo( void );
	void					RestorePersistantInfo( void );

	bool					UserInfoChanged( bool canModify );
	idDict *				GetUserInfo( void );

	void					EnterCinematic( void );
	void					ExitCinematic( void );
	bool					HandleESC( void );
	bool					SkipCinematic( void );

	void					UpdateConditions( void );
	void					SetViewAngles( const idAngles &angles );

							// delta view angles to allow movers to rotate the view of the player
	void					UpdateDeltaViewAngles( const idAngles &angles );

	virtual bool			Collide( const trace_t &collision, const idVec3 &velocity );

	virtual void			GetNavLocation( idNavMesh *navMesh, idVec3 &pos, int &areaNum ) const;
	virtual void			GetAIAimTargets( const idVec3 &lastSightPos, idVec3 &headPos, idVec3 &chestPos );
	virtual int				CalcDamagePoints( idEntity *inflictor, idEntity *attacker, const idDeclDamage *damageDef, const float damageScale, const int location );
	virtual	void			Damage( idEntity *inflictor, idEntity *attacker, const idVec3 &dir, const char *damageDefName, const float damageScale, const int location );

							// use exitEntityNum to specify a teleport with private camera view and delayed exit
	virtual void			Teleport( const idVec3 &origin, const idAngles &angles, idEntity *destination );

	void					Kill( void );
	virtual void			Killed( idEntity *inflictor, idEntity *attacker, int damage, const idVec3 &dir, int location );
	void					StartFxOnBone( const char *fx, const char *bone );

	renderView_t *			GetRenderView( void );
	void					CalculateRenderView( void );	// called every tic by player code
	void					CalculateFirstPersonView( void );

	virtual void			DrawHUD( idUserInterface *hud );
	virtual void			UpdateHudStats( idUserInterface *hud );

	float					DefaultFov( void ) const;
	float					ZoomFov( void ) const;
	float					CalcFov( bool honorZoom );
	void					SetFovOverride( float fov ) { fovOverride = fov; }	// 0 goes back to the normal field of view
	idVec3					GetEyePosition( void ) const;
	void					GetViewPos( idVec3 &origin, idMat3 &axis ) const;
	void					OffsetThirdPersonView( float angle, float range, float height, bool clip );

	bool					GiveHealth( int amount );
	void					GiveItem( const char *itemName, int count );
	bool					RemoveItem( const char *itemName, int count );	// returns false if there aren't enough
	int						GetItemCount( const char *itemName ) const;

	bool					GuiActive( void ) { return focusGUIent != NULL; }

	virtual void			PerformImpulse( int impulse );
	void					UpdateHud( void );
	void					SetPrivateCameraView( idCamera *camView );
	idCamera *				GetPrivateCameraView( void ) const { return privateCameraView; }

	virtual void			ClientPredictionThink( void );
	virtual void			WriteToSnapshot( idBitMsgDelta &msg ) const;
	virtual void			ReadFromSnapshot( const idBitMsgDelta &msg );
	void					WritePlayerStateToSnapshot( idBitMsgDelta &msg ) const;
	void					ReadPlayerStateFromSnapshot( const idBitMsgDelta &msg );

	virtual bool			ServerReceiveEvent( int event, int time, const idBitMsg &msg );

	virtual bool			GetPhysicsToVisualTransform( idVec3 &origin, idMat3 &axis );
	virtual bool			GetPhysicsToSoundTransform( idVec3 &origin, idMat3 &axis );

	virtual bool			ClientReceiveEvent( int event, int time, const idBitMsg &msg );
	bool					IsInTeleport( void );

	// for very specific usage. != GetPhysics()
	idPhysics *				GetPlayerPhysics( void );
	void					TeleportDeath( int killer );

	bool					OnLadder( void ) const;

	bool					SelfSmooth( void );
	void					SetSelfSmooth( bool b );

private:
	jointHandle_t			hipJoint;
	jointHandle_t			chestJoint;
	jointHandle_t			headJoint;

	idPhysics_Player		physicsObj;			// player physics

	idList<navLocation_t>	navLocation;		// for AI tracking the player

	int						bobFoot;
	float					bobFrac;
	float					bobfracsin;
	int						bobCycle;			// for view bobbing and footstep generation
	float					bobCycleFraction;	// what didn't fit into bobCycle yet
	float					xyspeed;
	int						stepUpTime;
	float					stepUpDelta;
	float					idealLegsYaw;
	float					legsYaw;
	bool					legsForward;
	float					oldViewYaw;
	idAngles				viewBobAngles;
	idVec3					viewBob;
	int						landChange;
	int						landTime;

	const idDeclSkin *		skin;

	idInterpolate<float>	zoomFov;
	float					fovOverride;		// replaces the normal field of view when > 0
	idInterpolate<float>	centerView;

	idCamera *				privateCameraView;

	// if there is a focusGUIent, the attack button will be changed into mouse clicks
	idEntity *				focusGUIent;
	NOT_SAVED
	idUserInterface *		focusUI;				// focusGUIent->renderEntity.gui, gui2, or gui3
	int						focusTime;
	idAFEntity_Vehicle *	focusVehicle;

	int						lastDamageDef;
	idVec3					lastDamageDir;
	int						lastDamageLocation;
	int						smoothedFrame;
	bool					smoothedOriginUpdated;
	idVec3					smoothedOrigin;
	idAngles				smoothedAngles;

	bool					respawning;				// set to true while in SpawnToPoint
	unsigned int			lastSnapshotSequence;	// track state hitches on clients
	bool					selfSmooth;

	void					ClearScriptVariables( void );
	jointHandle_t			GetOptionalJoint( const char *key ) const;	// INVALID_JOINT if the key isn't set
	void					CallOptionalState( const char *stateName );

	void					LookAtKiller( idEntity *inflictor, idEntity *attacker );
	void					StartDeath( void );

	void					CrashLand( const idVec3 &oldOrigin, const idVec3 &oldVelocity );
	void					BobCycle( const idVec3 &pushVelocity );
	void					UpdateViewAngles( void );
	void					EvaluateControls( void );
	void					AdjustSpeed( void );
	void					AdjustBodyAngles( void );
	void					InitNavLocation( void );
	void					SetNavLocation( void );
	void					Move( void );
	void					UpdateShadowSuppression( void );

	void					ClearFocus( void );
	void					UpdateFocus( void );
	void					UpdateGuiInput( void );
	void					UpdateLocation( void );
	idUserInterface *		ActiveGui( void );

	void					UseVehicle( void );

	void					Event_GetButtons( void );
	void					Event_GetMove( void );
	void					Event_GetViewAngles( void );
	void					Event_GiveItem( const char *itemName, int count );
	void					Event_RemoveItem( const char *itemName, int count );
	void					Event_GetItemCount( const char *itemName );
	void					Event_SetHudParm( const char *key, const char *value );
	void					Event_HudEvent( const char *eventName );
	void					Event_GetPlayerNum( void );
	void					Event_GetUserInfo( const char *name );
	void					Event_IsNewPlayer( void );
	void					Event_GetPing( void );
	void					Event_GetTeam( void );
	void					Event_SetTeam( int newTeam );
	void					Event_Respawn( void );
	void					Event_UpdateRespawn( void );
	void					Event_Kick( void );
	void					Event_ExitTeleporter( void );
};

ID_INLINE idPhysics* idPlayer::GetPlayerPhysics( void ) {
	return &physicsObj;
}

ID_INLINE bool idPlayer::IsInTeleport( void ) {
	return ( teleportEntity.GetEntity() != NULL );
}

ID_INLINE bool idPlayer::SelfSmooth( void ) {
	return selfSmooth;
}

ID_INLINE void idPlayer::SetSelfSmooth( bool b ) {
	selfSmooth = b;
}

#endif /* !__GAME_PLAYER_H__ */
