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

#ifndef __CHARACTERMOVEMENT_H__
#define __CHARACTERMOVEMENT_H__

#include "cm/PhysicsWorld.h"

class idClipModel;
class idEntity;

/*
===============================================================================

	Moves players and monsters through the level with Jolt.

	Their physics decide how fast they want to go, this finds out how far they get.
	It has a physics world of its own with copies of everything near the characters,
	in which nothing moves by itself. The result only depends on the arguments and
	on where things are, so clients can predict a move as often as they like.

===============================================================================
*/

typedef struct characterMove_s {
	idEntity *				self;
	const idClipModel *		clipModel;
	int						clipMask;
	idVec3					origin;			// changed by the move
	idVec3					velocity;
	idVec3					gravityNormal;	// can be zero
	float					seconds;
	float					stepUp;			// see physicsCharacter_t
	float					stepDown;		// how far below the floor may be so that it stays on it, 0 to fall
	float					minFloorCosine;
} characterMove_t;

class idCharacterMovement {
public:
							idCharacterMovement( void );
							~idCharacterMovement( void );

	void					Init( void );
	void					Shutdown( void );

							// false if physics_jolt is off, or the clip model isn't a trace model
	bool					Move( characterMove_t &move, physicsCharacterMove_t &result );

							// takes away the part of a velocity that goes into what was hit
	static void				ClipVelocity( idVec3 &velocity, const physicsCharacterMove_t &result );

private:
	typedef struct copy_s {
		const idClipModel *	clipModel;		// only for comparing, it might not exist anymore
		physicsBody_t		parms;
		int					handle;			// in the physics world, -1 if it has no shape
		int					time;			// when it was needed last
	} copy_t;

	idPhysicsWorld *		world;			// NULL until there is a character
	idList<copy_t>			copies;
	idHashIndex				copyHash;		// by clip model
	int						cleanTime;

	bool					CreateWorld( void );
	int						GetCopy( const idClipModel *clipModel );
	void					RemoveUnused( void );
};

#endif /* !__CHARACTERMOVEMENT_H__ */
