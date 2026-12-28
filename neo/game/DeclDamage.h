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

#ifndef __GAME_DECLDAMAGE_H__
#define __GAME_DECLDAMAGE_H__

#include "framework/DeclManager.h"
#include "renderer/Material.h"
#include "script/ScriptDecl.h"

/*
===============================================================================

	idDeclDamage

	What a hit, an explosion or a fall does. The file has the fields of the
	engine, and those that a script class adds:

		class GameDamage : idDeclDamage {
			[field "seconds that it burns" min 0]
			float	burnTime;

	All damage decls of a game are objects of that class, see
	idScriptSystem::FindDeclClass.

===============================================================================
*/

// effects on the kind of surface that is hit
typedef struct damageSurface_s {
	KEY_OPTIONS( "sound", FIELD_DECL, "", "sound" )
	idStr					sound;			// sound of the hit
	KEY_OPTIONS( "wound", FIELD_DECL, "", "material" )
	idStrList				wounds;			// material that is put on the model, one is picked at random
	KEY_OPTIONS( "splat", FIELD_DECL, "", "material" )
	idStrList				splats;			// material that is put on the walls and floor around it, one is picked at random
	KEY_OPTIONS( "particle", FIELD_DECL, "", "particle" )
	idStr					particle;		// particle that comes out of the wound
} damageSurface_t;

class idDeclDamage : public idDeclScript {
public:
	DECL_PROTOTYPE( "damage", "decls/damage", "how much a hit or a fall hurts, and what else it does" )

	KEY( "damage", "20" )
	int						damage;					// health that it takes
	KEY( "selfDamageScale", "1" )
	float					selfDamageScale;		// factor for the damage if players hurt themselves
	KEY( "noGod", "0" )
	bool					noGod;					// also hurts players in god mode
	KEY( "ignorePlayer", "0" )
	bool					ignorePlayer;			// doesn't hurt players
	KEY( "knockback", "20" )
	int						knockback;				// how hard it pushes players away

	KEY( "radius", "0" )
	float					radius;					// how far it reaches as an explosion, 0 if it only hurts what it hits
	KEY( "push", "-1" )
	float					push;					// how hard an explosion pushes physics objects away, -1 for 100 times the damage
	KEY( "attackerDamageScale", "0.5" )
	float					attackerDamageScale;	// factor for the damage to an attacker inside the radius
	KEY( "attackerPushScale", "0" )
	float					attackerPushScale;		// factor for how hard it pushes the attacker away

	KEY( "gib", "0" )
	bool					gib;					// tears characters apart if it takes them far below 0 health
	KEY( "gibNonSolid", "0" )
	bool					gibNonSolid;			// the parts of torn characters stay in place and touch nothing

	KEY( "kickDir", "0 0 0" )
	idVec3					kickDir;				// direction of the knockback of an AI's melee attack, relative to where it looks
	KEY_OPTIONS( "hitSound", FIELD_DECL, "", "sound" )
	idStr					hitSound;				// sound of an AI's melee attack that hits
	KEY_OPTIONS( "missSound", FIELD_DECL, "", "sound" )
	idStr					missSound;				// sound of an AI's melee attack that misses
	KEY_OPTIONS( "shatterSound", FIELD_DECL, "", "sound" )
	idStr					shatterSound;			// sound of glass that it hits, instead of the one that the glass has

	KEY( "doubleVisionTime", "0" )
	float					doubleVisionTime;		// how long players see double, multiplied by g_dvTime
	KEY( "kickTime", "0" )
	float					kickTime;				// how long the view of players is turned by the hit, multiplied by g_kickTime
	KEY( "kickAmplitude", "0" )
	float					kickAmplitude;			// how far it turns the view, 0 for the default
	KEY( "blobTime", "0" )
	float					blobTime;				// how long players have a blob on their screen, multiplied by g_blobTime
	KEY_OPTIONS( "blobMaterial", FIELD_DECL, "", "material" )
	idStr					blobMaterial;			// material of the blob
	KEY( "blobX", "0" )
	float					blobX;					// left side of the blob on a screen with 640 by 480 units
	KEY( "blobY", "0" )
	float					blobY;					// top of the blob on a screen with 640 by 480 units
	KEY( "blobWidth", "0" )
	float					blobWidth;				// width of the blob
	KEY( "blobHeight", "0" )
	float					blobHeight;				// height of the blob

							idDeclDamage( void );

	virtual size_t			Size( void ) const;
	virtual bool			Parse( const char *text, const int textLength );
	virtual bool			GetBlockFields( const char *blockType, idFieldList &fields ) const;
	virtual void			GetBlockTypes( const char *blockType, idStrList &types ) const;
	virtual void			FreeData( void );

							// push of an explosion with full power
	float					GetPush( void ) const { return push < 0.0f ? damage * 100.0f : push; }

							// These return an empty string if there is nothing for the type of surface
	const char *			GetSurfaceSound( int surfaceType ) const { return surfaces[ surfaceType ].sound; }
	const char *			GetSurfaceWound( int surfaceType ) const;
	const char *			GetSurfaceSplat( int surfaceType ) const;
	const char *			GetSurfaceParticle( int surfaceType ) const { return surfaces[ surfaceType ].particle; }

							// adds the script class with this name, which has all values above as properties
	static void				GenerateClass( idStr &source );
							// sets a variable of the type that the property has
	void					GetScriptValue( int index, void *value ) const;

private:
	damageSurface_t			surfaces[ MAX_SURFACE_TYPES ];

	void					SetValues( const idDeclBlock &block );
	void					CacheMedia( void ) const;
};

#endif /* !__GAME_DECLDAMAGE_H__ */
