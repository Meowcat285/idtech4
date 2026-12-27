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


#ifndef __PHYSICSWORLD_H__
#define __PHYSICSWORLD_H__

/*
===============================================================================

	Simulation of rigid bodies and the joints between them.

	Moves all bodies of a world together, so that they can push, carry and stack each
	other. Everything is in the engine's units. The physics world knows nothing about
	entities, the game decides what is in it (see game/physics/RigidBodySimulation.h).

===============================================================================
*/

typedef struct physicsBody_s {
	// The shape, either trace models or a collision model (see idCollisionModelManager::GetPhysicsModel).
	// Bodies that move need trace models
	const idTraceModel *		trm;				// array with the convex pieces of the shape
	int							numTrms;
	const struct joltModel_s *	model;
	const idMaterial *			material;			// of the trace models

	int							entityNum;			// bodies of the same entity only collide if both have selfCollision
	int							ownerNum;			// neither with their owner, nor with other bodies of it. -1 without one
	int							teamNum;			// neither do bodies of the same team
	int							id;					// of the clip model
	int							contents;
	int							clipMask;			// contents that stop the body

	bool						world;				// part of the level, never moves
	bool						selfCollision;

	idVec3						origin;
	idMat3						axis;

	// only for bodies that move
	float						mass;				// 0 if the body doesn't move
	idMat3						inertiaTensor;		// relative to the center of mass
	float						linearDamping;		// part of the velocity that is lost each second
	float						angularDamping;
	float						friction;			// 0 = ice, 1 = rubber
	float						bouncyness;			// 0 = none, 1 = bounces back with the same speed
	idVec3						gravity;
} physicsBody_t;

typedef struct physicsBodyState_s {
	idVec3						origin;
	idMat3						axis;
	idVec3						linearVelocity;		// of the center of mass
	idVec3						angularVelocity;	// in radians per second
	bool						awake;				// false if the body came to rest
} physicsBodyState_t;

typedef enum {
	PHYSICSJOINT_FIXED,								// no movement at all
	PHYSICSJOINT_BALL,								// turns around a point
	PHYSICSJOINT_HINGE,								// turns around axis[0]
	PHYSICSJOINT_SLIDER,							// moves along axis[0]
	PHYSICSJOINT_DISTANCE							// keeps the distance between the anchors in a range
} physicsJointType_t;

// Holds the first body at the second one. Anchors and axes are in the space of their body. The axes
// of both bodies are the same while the joint is in its neutral position
typedef struct physicsJoint_s {
	physicsJointType_t			type;
	int							body1;
	int							body2;				// -1 for a place in the level
	bool						collide;			// false if the bodies never collide, without a second one the level is meant
	idVec3						anchor1;
	idVec3						anchor2;
	idMat3						axis1;
	idMat3						axis2;

	// for a ball: how far axis[0] of the first body may turn towards axis[1] and axis[2] of the second one, in degrees
	// for a hinge: how far it may turn in both directions
	// for a distance: the shortest and the longest one
	// 180 or more is no limit for angles
	float						limit[2];
	bool						pyramid;			// the limits of a ball are a pyramid instead of a cone
	bool						noTwist;			// a ball doesn't turn around axis[0]
} physicsJoint_t;

// A wheel on a spring, which holds up the body that it belongs to. It has no mass and isn't a body itself
typedef struct physicsWheel_s {
	idVec3						origin;				// center of the wheel at the top of its way, in the space of the body
	idMat3						axis;				// forward, left and up in the space of the body
	float						travel;				// how far it can move down from there
	float						radius;
	float						width;
	float						stiffness;			// force of the spring for each unit that it is pushed up from the bottom
	float						damping;			// force for each unit per second
	float						friction;			// the ground can hold the wheel with the force on it times this
} physicsWheel_t;

typedef struct physicsWheelControl_s {
	float						steerAngle;			// in degrees, positive to the left
	float						motorSpeed;			// speed over the ground that the motor wants
	float						motorForce;			// that it has for this
	float						brakeForce;			// if this isn't 0, there is no motor
} physicsWheelControl_t;

typedef struct physicsWheelState_s {
	float						travel;				// how far it is from the top of its way
	bool						onGround;
	idVec3						point;				// where it touches the ground
	idVec3						normal;
} physicsWheelState_t;

// something new that a moving body touched during the last step
typedef struct physicsCollision_s {
	int							body;
	contactInfo_t				c;					// the normal points towards the body
	idVec3						velocity;			// of the body at that point before the collision, relative to what it hit
	float						impulse;			// size of the impulse along the normal
	bool						otherMoves;			// true if the simulation moves the other one as well
} physicsCollision_t;

// a player or a monster, for idPhysicsWorld::MoveCharacter
typedef struct physicsCharacter_s {
	const idTraceModel *		trm;				// has to be convex
	idVec3						origin;
	idMat3						axis;
	idVec3						velocity;
	idVec3						up;					// against gravity
	float						seconds;
	int							clipMask;			// contents that stop it
	const int *					bodies;				// the only bodies that can stop it, besides those that are part of the level
	int							numBodies;
	float						stepUp;				// height of a step that it can climb, 0 for none
	float						minFloorCosine;		// steps can't end on anything steeper than this
} physicsCharacter_t;

const int MAX_CHARACTER_HITS	= 16;

typedef struct physicsCharacterMove_s {
	idVec3						origin;
	float						stepHeight;			// how much of the way up or down was a step
	bool						steppedUp;
	bool						steppedDown;		// only by the game, see idCharacterMovement
	int							numHits;			// what stopped it, without the floor below a step
	contactInfo_t				hits[MAX_CHARACTER_HITS];	// the normals point towards the character
} physicsCharacterMove_t;

class idPhysicsWorld {
public:
	virtual						~idPhysicsWorld( void ) {}

	// returns a handle or -1 if there is no shape for the body
	virtual int					AddBody( const physicsBody_t &body ) = 0;
	virtual void				RemoveBody( int body ) = 0;

	// puts a body somewhere else, bodies that touch it don't notice
	virtual void				SetPosition( int body, const idVec3 &origin, const idMat3 &axis ) = 0;
	// lets something without a mass, that has joints, arrive there at the end of the next step
	virtual void				MoveTo( int body, const idVec3 &origin, const idMat3 &axis ) = 0;
	virtual void				SetVelocity( int body, const idVec3 &linearVelocity, const idVec3 &angularVelocity ) = 0;
	// force and torque for the next step
	virtual void				AddForce( int body, const idVec3 &force, const idVec3 &torque ) = 0;
	virtual void				SetAwake( int body, bool awake ) = 0;
	virtual void				SetFriction( int body, float friction ) = 0;
	// the time of a body can pass slower or faster than for others, everything else is in its own time
	virtual void				SetTimeScale( int body, float scale ) = 0;
	virtual void				GetState( int body, physicsBodyState_t &state ) const = 0;

	// something without a shape that joints can be attached to, use MoveTo and RemoveBody for it
	virtual int					AddAnchor( const idVec3 &origin, const idMat3 &axis ) = 0;

	// Returns a handle or -1. Removing a body also removes its joints
	virtual int					AddJoint( const physicsJoint_t &joint ) = 0;
	virtual void				RemoveJoint( int joint ) = 0;
	// the torque of the friction is the force that holds the joint together times this, 0 for none
	virtual void				SetJointFriction( int joint, float friction ) = 0;
	// turns the first body of a hinge around the axis, in radians per second
	virtual void				SetJointMotor( int joint, bool enable, float speed ) = 0;

	// Gives a body wheels, all of them at once. Removing the body also removes them. Returns a handle or -1
	virtual int					AddWheels( int body, const physicsWheel_t *wheels, int numWheels ) = 0;
	virtual void				RemoveWheels( int wheels ) = 0;
	virtual void				ControlWheel( int wheels, int index, const physicsWheelControl_t &control ) = 0;
	virtual void				GetWheelState( int wheels, int index, physicsWheelState_t &state ) const = 0;

	// moves all bodies. Bodies with the given gravity are simulated a bit more precisely than others
	virtual void				Step( float seconds, const idVec3 &gravity ) = 0;

	// Moves a character and lets it slide along everything in the way. It isn't a body itself, and nothing is remembered,
	// so the same call always has the same result. Bodies count as standing still
	virtual void				MoveCharacter( const physicsCharacter_t &character, physicsCharacterMove_t &move ) = 0;

	virtual int					GetNumCollisions( void ) const = 0;
	virtual const physicsCollision_t &GetCollision( int index ) const = 0;
};

// use idCollisionModelManager::AllocPhysicsWorld, the game library can't reach this one
idPhysicsWorld *				Jolt_AllocPhysicsWorld( void );

#endif /* !__PHYSICSWORLD_H__ */
