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


#ifndef __RIGIDBODYSIMULATION_H__
#define __RIGIDBODYSIMULATION_H__

#include "cm/PhysicsWorld.h"

class idPhysics_RigidBody;
class idClipModel;

/*
===============================================================================

	Moves the rigid bodies that use idPhysics_RigidBody::SetSimulated, all together
	and before the entities think.

	A body only exists in the physics world while nothing else controls it. The clip
	models of other entities near bodies that are awake become obstacles, which
	the bodies can't move. What the bodies hit is passed on when their entities
	think, in idPhysics_RigidBody::Evaluate.

===============================================================================
*/

class idRigidBodySimulation {
public:
							idRigidBodySimulation( void );
							~idRigidBodySimulation( void );

	void					Init( void );
	void					Shutdown( void );

	void					AddBody( idPhysics_RigidBody *body );
	void					RemoveBody( idPhysics_RigidBody *body );

	// moves all bodies from gameLocal.previousTime to gameLocal.time
	void					RunFrame( void );

private:
	typedef struct obstacle_s {
		const idClipModel *	clipModel;		// only for comparing, it might not exist anymore
		physicsBody_t		parms;
		int					handle;			// in the physics world, -1 if it has no shape
		int					frame;			// when it was needed last
	} obstacle_t;

	idPhysicsWorld *		world;			// NULL until there is a body
	idList<idPhysics_RigidBody *> bodies;
	idList<obstacle_t>		obstacles;
	int						frame;

	void					CreateWorld( void );
	bool					CanSimulate( const idPhysics_RigidBody *body ) const;
	void					UpdateBody( idPhysics_RigidBody *body );
	void					AddObstacles( float seconds );
	void					AddObstacle( const idClipModel *clipModel );
	void					ReadBody( idPhysics_RigidBody *body );
};

#endif /* !__RIGIDBODYSIMULATION_H__ */
