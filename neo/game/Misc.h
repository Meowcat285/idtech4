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

#ifndef __GAME_MISC_H__
#define __GAME_MISC_H__

#include "physics/Physics_Parametric.h"
#include "physics/Force_Field.h"
#include "physics/Force_Spring.h"

/*
===============================================================================

idSpawnableEntity

A simple, spawnable entity with a model and no functionable ability of it's own.
For example, it can be used as a placeholder during development, for marking
locations on maps for script, or for simple placed models without any behavior
that can be bound to other entities.  Should not be subclassed.
===============================================================================
*/

class idSpawnableEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idSpawnableEntity );

	void				Spawn( void );

private:
};

/*
===============================================================================

  Potential spawning position for players.
  The first time a player enters the game, they will be at an 'initial' spot.
  Targets will be fired when someone spawns in on them.

  When triggered, will cause player to be teleported to spawn spot.

===============================================================================
*/

SAVE_MEMBERS
class idPlayerStart : public idEntity {
public:
	CLASS_PROTOTYPE( idPlayerStart );

	enum {
		EVENT_TELEPORTPLAYER = idEntity::EVENT_MAXEVENTS,
		EVENT_MAXEVENTS
	};

						idPlayerStart( void );

	void				Spawn( void );

	virtual bool		ClientReceiveEvent( int event, int time, const idBitMsg &msg );

private:
	int					teleportStage;

	void				Event_TeleportPlayer( idEntity *activator );
	void				Event_TeleportStage( idEntity *player );
	void				TeleportPlayer( idPlayer *player );
};


/*
===============================================================================

  Non-displayed entity used to activate triggers when it touches them.
  Bind to a mover to have the mover activate a trigger as it moves.
  When target by triggers, activating the trigger will toggle the
  activator on and off. Check "start_off" to have it spawn disabled.

===============================================================================
*/

SAVE_MEMBERS
class idActivator : public idEntity {
public:
	CLASS_PROTOTYPE( idActivator );

	void				Spawn( void );

	void				Restore( idRestoreGame *savefile );

	virtual void		Think( void );

private:
	KEY( "stay_on", "0" )
	bool				stay_on;	// keeps the area around it active

	void				Event_Activate( idEntity *activator );
};


/*
===============================================================================

  Path entities for monsters to follow.

===============================================================================
*/
class idPathCorner : public idEntity {
public:
	CLASS_PROTOTYPE( idPathCorner );

	void				Spawn( void );

	static void			DrawDebugInfo( void );

	static idPathCorner *RandomPath( const idEntity *source, const idEntity *ignore );

private:
	void				Event_RandomPath( void );
};


/*
===============================================================================

  Object that fires targets and changes shader parms when damaged.

===============================================================================
*/

SAVE_MEMBERS
class idDamagable : public idEntity {
public:
	CLASS_PROTOTYPE( idDamagable );

						idDamagable( void );

	void				Spawn( void );
	void				Killed( idEntity *inflictor, idEntity *attacker, int damage, const idVec3 &dir, int location );

private:
	KEY( "count", "1" )
	int					count;	// how often it can break, -1 for forever
	int					nextTriggerTime;

	void				BecomeBroken( idEntity *activator );
	void				Event_BecomeBroken( idEntity *activator );
	void				Event_RestoreDamagable( void );
};


/*
===============================================================================

  Hidden object that explodes when activated

===============================================================================
*/

class idExplodable : public idEntity {
public:
	CLASS_PROTOTYPE( idExplodable );

	void				Spawn( void );

private:
	void				Event_Explode( idEntity *activator );
};


/*
===============================================================================

  idSpring

  Enhancements (like Save/Restore functions) taken from FraggingFree by IvanTheB

  https://github.com/IvanTheB/fraggingfree-dhewm3-sdk
  https://www.moddb.com/mods/fragging-free

===============================================================================
*/

SAVE_MEMBERS
class idSpring : public idEntity {
public:
	CLASS_PROTOTYPE( idSpring );

							idSpring(); //ivan
	void					Spawn( void );

	void					Restore( idRestoreGame *savefile ); //ivan

	virtual void			Think( void );

private:
	idEntityPtr<idEntity>	ent1;
	idEntityPtr<idEntity>	ent2;
	KEY( "id1", "0" )
	int						id1;	// body of the first entity
	KEY( "id2", "0" )
	int						id2;	// body of the second entity
	KEY( "point1", "0 0 0" )
	idVec3					p1;		// where the spring is attached to the first entity
	KEY( "point2", "0 0 0" )
	idVec3					p2;		// where the spring is attached to the second entity
	idForce_Spring			spring;
	bool					enabled; //ivan

	void					Event_LinkSpring( void );
	void					Event_Activate( idEntity *activator );
};


/*
===============================================================================

  idForceField

===============================================================================
*/

SAVE_MEMBERS
class idForceField : public idEntity {
public:
	CLASS_PROTOTYPE( idForceField );

	void				Spawn( void );

	virtual void		Think( void );

private:
	idForce_Field		forceField;

	void				Toggle( void );

	void				Event_Activate( idEntity *activator );
	void				Event_Toggle( void );
	void				Event_FindTargets( void );
};


/*
===============================================================================

  idAnimated

===============================================================================
*/

SAVE_MEMBERS
class idAnimated : public idAFEntity_Gibbable {
public:
	CLASS_PROTOTYPE( idAnimated );

							idAnimated();
							~idAnimated();

	void					Spawn( void );
	virtual bool			LoadAF( void );
	bool					StartRagdoll( void );
	virtual bool			GetPhysicsToSoundTransform( idVec3 &origin, idMat3 &axis );

private:
	KEY( "num_anims", "0" )
	int						num_anims;		// number of animations that activating it goes through
	int						current_anim_index;
	int						anim;
	KEY( "blend_in", "0" )
	int						blendFrames;	// frames that it takes to change to an animation
	jointHandle_t			soundJoint;
	idEntityPtr<idEntity>	activator;
	bool					activated;

	void					PlayNextAnim( void );

	void					Event_Activate( idEntity *activator );
	void					Event_Start( void );
	void					Event_StartRagdoll( void );
	void					Event_AnimDone( int animIndex );
	void					Event_Footstep( void );
	void					Event_LaunchMissiles( const char *projectilename, const char *sound, const char *launchjoint, const char *targetjoint, int numshots, int framedelay );
	void					Event_LaunchMissilesUpdate( int launchjoint, int targetjoint, int numshots, int framedelay );
};


/*
===============================================================================

  idStaticEntity

===============================================================================
*/

SAVE_MEMBERS
class idStaticEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idStaticEntity );

						idStaticEntity( void );

	void				Spawn( void );
	void				ShowEditingDialog( void );
	virtual void		Hide( void );
	virtual void		Show( void );
	void				Fade( const idVec4 &to, float fadeTime );
	virtual void		Think( void );

	virtual void		WriteToSnapshot( idBitMsgDelta &msg ) const;
	virtual void		ReadFromSnapshot( const idBitMsgDelta &msg );

private:
	void				Event_Activate( idEntity *activator );

	int					spawnTime;
	bool				active;
	idVec4				fadeFrom;
	idVec4				fadeTo;
	int					fadeStart;
	int					fadeEnd;
	KEY( "runGui", "0" )
	bool				runGui;	// its screens react when it is activated
};


/*
===============================================================================

idFuncEmitter

===============================================================================
*/

SAVE_MEMBERS
class idFuncEmitter : public idStaticEntity {
public:
	CLASS_PROTOTYPE( idFuncEmitter );

						idFuncEmitter( void );

	void				Spawn( void );
	void				Event_Activate( idEntity *activator );

	virtual void		WriteToSnapshot( idBitMsgDelta &msg ) const;
	virtual void		ReadFromSnapshot( const idBitMsgDelta &msg );

private:
	bool				hidden;

};


/*
===============================================================================

idFuncSmoke

===============================================================================
*/

SAVE_MEMBERS
class idFuncSmoke : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncSmoke );

							idFuncSmoke();

	void					Spawn( void );

	virtual void			Think( void );
	void					Event_Activate( idEntity *activator );

private:
	int						smokeTime;
	const idDeclParticle *	smoke;
	bool					restart;
};


/*
===============================================================================

idFuncSplat

===============================================================================
*/

class idFuncSplat : public idFuncEmitter {
public:
	CLASS_PROTOTYPE( idFuncSplat );

	idFuncSplat( void );

	void				Spawn( void );

private:
	void				Event_Activate( idEntity *activator );
	void				Event_Splat();
};


/*
===============================================================================

idTextEntity

===============================================================================
*/

SAVE_MEMBERS
class idTextEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idTextEntity );

	void				Spawn( void );

	virtual void		Think( void );

private:
	KEY( "text", "" )
	idStr				text;			// text that it shows for developers
	KEY( "playerOriented", "0" )
	bool				playerOriented;	// always faces the player
};


/*
===============================================================================

  idBeam

===============================================================================
*/

SAVE_MEMBERS
class idBeam : public idEntity {
public:
	CLASS_PROTOTYPE( idBeam );

						idBeam();

	void				Spawn( void );

	virtual void		Think( void );

	void				SetMaster( idBeam *masterbeam );
	void				SetBeamTarget( const idVec3 &origin );

	virtual void		Show( void );

	virtual void		WriteToSnapshot( idBitMsgDelta &msg ) const;
	virtual void		ReadFromSnapshot( const idBitMsgDelta &msg );

private:
	void				Event_MatchTarget( void );
	void				Event_Activate( idEntity *activator );

	idEntityPtr<idBeam>	target;
	idEntityPtr<idBeam>	master;
};


/*
===============================================================================

  idLiquid

===============================================================================
*/

class idLiquid : public idEntity {
public:
	CLASS_PROTOTYPE( idLiquid );

	void				Spawn( void );

private:
	void				Event_Touch( idEntity *other, trace_t *trace );
};


/*
===============================================================================

  idShaking

===============================================================================
*/

SAVE_MEMBERS
class idShaking : public idEntity {
public:
	CLASS_PROTOTYPE( idShaking );

							idShaking();

	void					Spawn( void );

	void					Restore( idRestoreGame *savefile );

private:
	idPhysics_Parametric	physicsObj;
	bool					active;

	void					BeginShaking( void );
	void					Event_Activate( idEntity *activator );
};


/*
===============================================================================

  idEarthQuake

===============================================================================
*/

SAVE_MEMBERS
class idEarthQuake : public idEntity {
public:
	CLASS_PROTOTYPE( idEarthQuake );

						idEarthQuake();

	void				Spawn( void );

	void				Restore( idRestoreGame *savefile );

	virtual void		Think( void );

private:
	int					nextTriggerTime;
	int					shakeStopTime;
	KEY( "wait", "15" )
	float				wait;				// seconds between earthquakes
	KEY( "random", "5" )
	float				random;				// random seconds that are added to wait or taken off
	KEY( "triggered", "0" )
	bool				triggered;			// only shakes when it is activated
	KEY( "playerOriented", "0" )
	bool				playerOriented;		// is always where the player is
	bool				disabled;
	KEY( "shakeTime", "0" )
	float				shakeTime;			// seconds that it pushes things close to it

	void				Event_Activate( idEntity *activator );
};


/*
===============================================================================

  idSoundVolume

  Only describes the keys for tools. Sound volumes are never spawned, and
  idSoundVolumeMap reads them from the level.

===============================================================================
*/

class idSoundVolume : public idEntity {
public:
	CLASS_PROTOTYPE( idSoundVolume );
};

/*
===============================================================================

  idSoundOpening

  Triggering it opens and closes the opening between two sound volumes, see
  idSoundVolumeMap.

===============================================================================
*/

SAVE_MEMBERS
class idSoundOpening : public idEntity {
public:
	CLASS_PROTOTYPE( idSoundOpening );

						idSoundOpening();

	void				Spawn( void );

	void				Save( idSaveGame *savefile ) const;
	void				Restore( idRestoreGame *savefile );

private:
	int					opening;

	void				Event_Activate( idEntity *activator );
};

/*
===============================================================================

  idShapedVolume

  Something that is different inside of its volumes. Where several of the same class overlap, the smallest counts.

===============================================================================
*/

class idShapedVolume : public idEntity {
public:
	ABSTRACT_PROTOTYPE( idShapedVolume );

						idShapedVolume();

	void				Spawn( void );
	void				Restore( idRestoreGame *savefile );

						// the one of this class that counts at a point, NULL if there is none
	static const idShapedVolume *	Find( const idTypeInfo &type, const idVec3 &point );

private:
	static idLinkList<idShapedVolume>	volumes;
	idLinkList<idShapedVolume>			volumeNode;

	const idVolumeShape *	shape;

	void				Init( void );
};

/*
===============================================================================

  idLocationVolume

  Gives a place a name for players, see idGameLocal::LocationName.

===============================================================================
*/

SAVE_MEMBERS
class idLocationVolume : public idShapedVolume {
public:
	CLASS_PROTOTYPE( idLocationVolume );

	const char *		Location( void ) const { return location; }

private:
	KEY( "location", "" )
	idStr				location;		// name of the place, which the player sees
};

/*
===============================================================================

  idEnvironmentVolume

  Selects another environment while the player's view is inside, see idGameLocal::UpdateEnvironment.

===============================================================================
*/

SAVE_MEMBERS
class idEnvironmentVolume : public idShapedVolume {
public:
	CLASS_PROTOTYPE( idEnvironmentVolume );

						idEnvironmentVolume();

	const idDeclEnvironment *	Environment( void ) const;
	int					FadeTime( void ) const { return SEC2MS( fade ); }

private:
	KEY_OPTIONS( "environment", FIELD_DECL, "", "environment" )
	idStr				environment;	// brightness, bloom and colors of the picture inside, or nothing for the engine's defaults
	KEY_RANGE( "fade", "1", 0.0f, 60.0f )
	float				fade;			// seconds that the change takes when the view gets in, and when it leaves for a place without another volume
};

/*
===============================================================================

  idEnvironmentProbe

===============================================================================
*/

SAVE_MEMBERS
class idEnvironmentProbe : public idEntity {
public:
	CLASS_PROTOTYPE( idEnvironmentProbe );

						idEnvironmentProbe();
						~idEnvironmentProbe();

	void				Spawn( void );

	void				Restore( idRestoreGame *savefile );

private:
	renderProbe_t		renderProbe;
	NOT_SAVED
	qhandle_t			probeDefHandle;

	void				Event_Activate( idEntity *activator );
};

/*
===============================================================================

  idFuncNavObstacle

===============================================================================
*/

SAVE_MEMBERS
class idFuncNavObstacle : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncNavObstacle );

						idFuncNavObstacle();
						~idFuncNavObstacle();

	void				Spawn( void );

	void				Restore( idRestoreGame *savefile );

private:
	KEY( "start_on", "0" )
	bool				state;	// starts as an obstacle

	void				Event_Activate( idEntity *activator );
};

#endif /* !__GAME_MISC_H__ */
