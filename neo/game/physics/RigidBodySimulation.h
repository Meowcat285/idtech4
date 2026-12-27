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

class idPhysics;
class idPhysics_RigidBody;
class idPhysics_AF;
class idAFConstraint;
class idAFBody;
class idClipModel;
class idEntity;

/*
===============================================================================

	Moves the rigid bodies and articulated figures that use SetSimulated, all
	together and before the entities think.

	A body only exists in the physics world while nothing else controls it. The clip
	models of other entities near bodies that are awake become obstacles, which
	the bodies can't move. What the bodies hit is passed on when their entities
	think, in idPhysics_RigidBody::Evaluate and idPhysics_AF::Evaluate.

===============================================================================
*/

// what the simulation knows about a body
typedef struct simBody_s {
	int						handle;			// in the physics world, -1 if it isn't there
	bool					awake;
	bool					checked;
	const idClipModel *		clipModel;
	idVec3					linearVelocity;
	physicsBody_t			parms;
	idList<physicsCollision_t> collisions;	// since the last Evaluate
	int						wheels;			// in the physics world, -1 without wheels
	idList<physicsWheel_t>	wheelParms;
} simBody_t;

// what the simulation knows about a constraint of an articulated figure
typedef struct simJoint_s {
	int						handle;			// in the physics world, -1 if it isn't there
	float					friction;
	bool					motor;
	float					motorSpeed;
	physicsJoint_t			parms;
} simJoint_t;

class idRigidBodySimulation {
public:
							idRigidBodySimulation( void );
							~idRigidBodySimulation( void );

	void					Init( void );
	void					Shutdown( void );

	void					AddBody( idPhysics_RigidBody *body );
	void					RemoveBody( idPhysics_RigidBody *body );

	void					AddFigure( idPhysics_AF *figure );
	void					RemoveFigure( idPhysics_AF *figure );

							// for bodies and constraints that are about to be deleted
	void					Forget( simBody_t &sim );
	void					Forget( simJoint_t &sim );

							// true if the simulation moves something with these physics at the moment
	static bool				Moves( const idPhysics *physics );

							// tells the entity and what it hit about the collisions of a body. Returns true if
							// the entity wants to stop, it could also have changed its physics
	static bool				ReportCollisions( idEntity *self, simBody_t &sim, const idVec3 &origin, const idMat3 &axis, float inverseMass );

							// everything except for the values of bodies that move
	static void				ParmsForClipModel( physicsBody_t &parms, const idClipModel *clipModel );
							// false if a body has to be created again
	static bool				SameBody( const physicsBody_t &a, const physicsBody_t &b );
	static void				AddLevel( idPhysicsWorld *world );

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
	idList<idPhysics_AF *>	figures;
	idList<simBody_t *>		simBodies;		// by handle, NULL for obstacles
	idList<obstacle_t>		obstacles;
	int						frame;

	void					CreateWorld( void );
	bool					Create( simBody_t &sim, const physicsBody_t &parms );

	bool					CanSimulate( const idPhysics_RigidBody *body ) const;
	void					UpdateBody( idPhysics_RigidBody *body );

	bool					CanSimulate( const idPhysics_AF *figure ) const;
	void					UpdateFigure( idPhysics_AF *figure, float seconds );
	void					UpdateJoint( idPhysics_AF *figure, idAFConstraint *constraint, float seconds );
	void					UpdateWheels( idPhysics_AF *figure, idAFBody *body );
	void					ReadWheels( idPhysics_AF *figure, idAFBody *body );
	void					ReadFigure( idPhysics_AF *figure );
	void					ForgetFigure( idPhysics_AF *figure );

	void					AddObstacles( float seconds );
	void					AddObstacle( const idClipModel *clipModel );
	void					ReadBody( idPhysics_RigidBody *body );
};

#endif /* !__RIGIDBODYSIMULATION_H__ */
