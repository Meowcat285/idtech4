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

#ifndef __GAME_LIGHT_H__
#define __GAME_LIGHT_H__

#include "gamesys/Event.h"
#include "Entity.h"

/*
===============================================================================

	Lights, see docs/Lights.md. idLight has everything that they do, and the classes after it
	have the keys that only some of them need.

===============================================================================
*/

extern const idEventDef EV_Light_GetLightParm;
extern const idEventDef EV_Light_SetLightParm;
extern const idEventDef EV_Light_SetLightParms;

SAVE_MEMBERS
class idLight : public idEntity {
public:
	CLASS_PROTOTYPE( idLight );

					idLight();
					~idLight();

	void			Spawn( void );

	void			Restore( idRestoreGame *savefile );

	virtual void	UpdateChangeableSpawnArgs( const idDict *source );
	virtual void	Think( void );
	virtual void	FreeLightDef( void );
	void			Present( void );

	void			SaveState( idDict *args );
	virtual void	SetColor( float red, float green, float blue );
	virtual void	SetColor( const idVec3 &color );
	virtual void	SetColor( const idVec4 &color );
	virtual void	GetColor( idVec3 &out ) const;
	virtual void	GetColor( idVec4 &out ) const;
	const idVec3 &	GetBaseColor( void ) const { return baseColor; }
	void			SetShader( const char *shadername );
	void			SetLightParm( int parmnum, float value );
	void			SetLightParms( float parm0, float parm1, float parm2, float parm3 );
	void			SetBrightness( float brightness );
	void			SetTemperature( float temperature );
	void			SetRadius( float radius );
	void			SetConeAngles( float inner, float outer );
	void			On( void );
	void			Off( void );
	void			Fade( const idVec4 &to, float fadeTime );
	void			FadeOut( float time );
	void			FadeIn( float time );
	void			Killed( idEntity *inflictor, idEntity *attacker, int damage, const idVec3 &dir, int location );
	void			BecomeBroken( idEntity *activator );
	qhandle_t		GetLightDefHandle( void ) const { return lightDefHandle; }
	void			SetLightParent( idEntity *lparent ) { lightParent = lparent; }
	void			SetLightLevel( void );

	virtual void	ShowEditingDialog( void );

	enum {
		EVENT_BECOMEBROKEN = idEntity::EVENT_MAXEVENTS,
		EVENT_MAXEVENTS
	};

	virtual void	ClientPredictionThink( void );
	virtual void	WriteToSnapshot( idBitMsgDelta &msg ) const;
	virtual void	ReadFromSnapshot( const idBitMsgDelta &msg );
	virtual bool	ClientReceiveEvent( int event, int time, const idBitMsg &msg );

private:
	renderLight_t	renderLight;				// light presented to the renderer
	NOT_SAVED
	qhandle_t		lightDefHandle;				// handle to renderer light def
	KEY_OPTIONS( "broken", FIELD_MODEL, "", "" )
	idStr			brokenModel;				// model that it gets when it breaks
	KEY( "levels", "1" )
	int				levels;						// steps that activating it goes through until it is off
	int				currentLevel;
	idVec3			baseColor;
	KEY( "break", "0" )
	bool			breakOnTrigger;				// activating it breaks it
	KEY( "count", "1" )
	int				count;						// how often it has to be activated until it changes
	int				triggercount;
	idEntity *		lightParent;
	idVec4			fadeFrom;
	idVec4			fadeTo;
	int				fadeStart;
	int				fadeEnd;
	bool			soundWasPlaying;

private:
	void			PresentLightDefChange( void );
	void			PresentModelDefChange( void );

	void			Event_SetShader( const char *shadername );
	void			Event_GetLightParm( int parmnum );
	void			Event_SetLightParm( int parmnum, float value );
	void			Event_SetLightParms( float parm0, float parm1, float parm2, float parm3 );
	void			Event_SetBrightness( float brightness );
	void			Event_SetTemperature( float temperature );
	void			Event_SetRadius( float radius );
	void			Event_SetConeAngles( float inner, float outer );
	void			Event_Hide( void );
	void			Event_Show( void );
	void			Event_On( void );
	void			Event_Off( void );
	void			Event_ToggleOnOff( idEntity *activator );
	void			Event_SetSoundHandles( void );
	void			Event_FadeOut( float time );
	void			Event_FadeIn( float time );
};

// shines in all directions
class idPointLight : public idLight {
public:
	CLASS_PROTOTYPE( idPointLight );
};

// shines in a cone
class idSpotLight : public idLight {
public:
	CLASS_PROTOTYPE( idSpotLight );
};

// shines everywhere from the same direction, like the sun
class idDirectionalLight : public idLight {
public:
	CLASS_PROTOTYPE( idDirectionalLight );
};

// a box with fog, or with light that comes from everywhere
class idVolumeLight : public idLight {
public:
	CLASS_PROTOTYPE( idVolumeLight );
};

// a panel that shines to one side, like a screen or a window
class idRectLight : public idLight {
public:
	CLASS_PROTOTYPE( idRectLight );
};

// a tube, like a neon light
class idCapsuleLight : public idLight {
public:
	CLASS_PROTOTYPE( idCapsuleLight );
};

#endif /* !__GAME_LIGHT_H__ */
