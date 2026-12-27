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
	idStr					sound;
	idStrList				wounds;			// materials of overlays on the model, one is picked at random
	idStrList				splats;			// materials of decals on what is around it, one is picked at random
	idStr					particle;		// comes out of the wound
} damageSurface_t;

class idDeclDamage : public idDeclScript {
public:
	DECL_PROTOTYPE( "damage", "decls/damage", "how much a hit or a fall hurts, and what else it does" )

	int						damage;
	float					selfDamageScale;		// for a player who hurts themselves
	bool					noGod;					// also hurts players in god mode
	bool					ignorePlayer;
	int						knockback;				// speed that a player gets, not used for anything else

	float					radius;					// 0 if it isn't an explosion
	float					push;					// for physics objects, negative to use the damage
	float					attackerDamageScale;	// for an attacker who is inside the radius
	float					attackerPushScale;

	bool					gib;
	bool					gibNonSolid;

	idVec3					kickDir;				// for melee attacks of AI, relative to where it looks
	idStr					hitSound;
	idStr					missSound;
	idStr					shatterSound;

	float					doubleVisionTime;
	float					kickTime;
	float					kickAmplitude;
	float					blobTime;
	idStr					blobMaterial;
	float					blobX;
	float					blobY;
	float					blobWidth;
	float					blobHeight;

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
