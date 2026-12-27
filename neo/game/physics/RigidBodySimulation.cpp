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

#include "gamesys/SysCvar.h"
#include "Entity.h"
#include "Game_local.h"

#include "physics/Physics_RigidBody.h"
#include "physics/RigidBodySimulation.h"

/*
================
ParmsForClipModel

  everything except for the values of bodies that move
================
*/
static void ParmsForClipModel( physicsBody_t &parms, const idClipModel *clipModel ) {
	const idEntity *ent = clipModel->GetEntity();

	memset( &parms, 0, sizeof( parms ) );
	parms.trm = clipModel->GetTraceModel();
	parms.material = clipModel->GetMaterial();
	parms.entityNum = ent->entityNumber;
	parms.ownerNum = clipModel->GetOwner() ? clipModel->GetOwner()->entityNumber : -1;
	// entities that are bound to each other move together, see idEntity::RunPhysics
	parms.teamNum = ( ent->GetTeamMaster() && !ent->fl.solidForTeam ) ? ent->GetTeamMaster()->entityNumber : ent->entityNumber;
	parms.id = clipModel->GetId();
	parms.contents = clipModel->GetContents();
	parms.origin = clipModel->GetOrigin();
	parms.axis = clipModel->GetAxis();
}

/*
================
SameBody

  returns false if a body has to be created again
================
*/
static bool SameBody( const physicsBody_t &a, const physicsBody_t &b ) {
	return	a.trm == b.trm && a.model == b.model && a.material == b.material &&
			a.entityNum == b.entityNum && a.ownerNum == b.ownerNum && a.teamNum == b.teamNum &&
			a.id == b.id && a.contents == b.contents && a.clipMask == b.clipMask &&
			a.mass == b.mass && a.inertiaTensor == b.inertiaTensor &&
			a.linearDamping == b.linearDamping && a.angularDamping == b.angularDamping &&
			a.friction == b.friction && a.bouncyness == b.bouncyness && a.gravity == b.gravity;
}

/*
================
idRigidBodySimulation::idRigidBodySimulation
================
*/
idRigidBodySimulation::idRigidBodySimulation( void ) {
	world = NULL;
	frame = 0;
}

/*
================
idRigidBodySimulation::~idRigidBodySimulation
================
*/
idRigidBodySimulation::~idRigidBodySimulation( void ) {
	Shutdown();
}

/*
================
idRigidBodySimulation::Init
================
*/
void idRigidBodySimulation::Init( void ) {
	Shutdown();
}

/*
================
idRigidBodySimulation::Shutdown
================
*/
void idRigidBodySimulation::Shutdown( void ) {
	int i;

	for ( i = 0; i < bodies.Num(); i++ ) {
		bodies[i]->sim.handle = -1;
	}
	bodies.Clear();
	obstacles.Clear();
	delete world;
	world = NULL;
	frame = 0;
}

/*
================
idRigidBodySimulation::AddBody
================
*/
void idRigidBodySimulation::AddBody( idPhysics_RigidBody *body ) {
	bodies.AddUnique( body );
}

/*
================
idRigidBodySimulation::RemoveBody
================
*/
void idRigidBodySimulation::RemoveBody( idPhysics_RigidBody *body ) {
	if ( body->sim.handle != -1 ) {
		world->RemoveBody( body->sim.handle );
		body->sim.handle = -1;
	}
	bodies.Remove( body );
}

/*
================
idRigidBodySimulation::CreateWorld
================
*/
void idRigidBodySimulation::CreateWorld( void ) {
	physicsBody_t parms;

	world = collisionModelManager->AllocPhysicsWorld();

	memset( &parms, 0, sizeof( parms ) );
	parms.model = collisionModelManager->GetPhysicsModel( 0 );
	parms.entityNum = ENTITYNUM_WORLD;
	parms.teamNum = ENTITYNUM_WORLD;
	parms.ownerNum = -1;
	parms.contents = -1;
	parms.world = true;
	parms.axis.Identity();
	world->AddBody( parms );
}

/*
================
idRigidBodySimulation::CanSimulate

  returns false if something else controls the body. It is only an obstacle for others then
================
*/
bool idRigidBodySimulation::CanSimulate( const idPhysics_RigidBody *body ) const {
	if ( body->hasMaster || body->dropToFloor || body->clipModel == NULL || !body->clipModel->IsLinked() ) {
		return false;
	}
	if ( body->noImpact && body->current.atRest >= 0 ) {
		return false;
	}
	if ( gameLocal.inCinematic && g_cinematic.GetBool() && !body->self->cinematic ) {
		return false;
	}
	return true;
}

/*
================
idRigidBodySimulation::UpdateBody

  Passes on what the game has changed since the last frame
================
*/
void idRigidBodySimulation::UpdateBody( idPhysics_RigidBody *body ) {
	physicsBody_t parms;
	rigidBodySim_t &sim = body->sim;
	const rigidBodyPState_t &current = body->current;
	bool created = false;

	ParmsForClipModel( parms, body->clipModel );
	parms.origin = current.i.position;
	parms.axis = current.i.orientation;
	parms.clipMask = body->clipMask;
	parms.mass = body->mass;
	parms.inertiaTensor = body->inertiaTensor;
	parms.linearDamping = body->linearFriction;
	parms.angularDamping = body->angularFriction;
	parms.friction = body->contactFriction;
	parms.bouncyness = body->bouncyness;
	parms.gravity = body->gravityVector;

	if ( sim.handle != -1 && !SameBody( parms, sim.parms ) ) {
		world->RemoveBody( sim.handle );
		sim.handle = -1;
	}
	if ( sim.handle == -1 ) {
		sim.handle = world->AddBody( parms );
		sim.parms = parms;
		sim.failed = ( sim.handle == -1 );
		if ( sim.failed ) {
			gameLocal.Warning( "no simulation for the shape of '%s'", body->self->name.c_str() );
			return;
		}
		sim.awake = false;
		created = true;
	} else if ( current.i.position != sim.last.position || current.i.orientation != sim.last.orientation ) {
		world->SetPosition( sim.handle, current.i.position, current.i.orientation );
	}
	if ( created || current.i.linearMomentum != sim.last.linearMomentum || current.i.angularMomentum != sim.last.angularMomentum ) {
		world->SetVelocity( sim.handle, body->GetLinearVelocity(), body->GetAngularVelocity() );
	}
	if ( ( current.atRest < 0 ) != sim.awake ) {
		sim.awake = ( current.atRest < 0 );
		world->SetAwake( sim.handle, sim.awake );
	}
	sim.last = current.i;

	if ( current.externalForce != vec3_origin || current.externalTorque != vec3_origin ) {
		world->AddForce( sim.handle, current.externalForce, current.externalTorque );
	}
}

/*
================
idRigidBodySimulation::AddObstacle
================
*/
void idRigidBodySimulation::AddObstacle( const idClipModel *clipModel ) {
	int i;
	physicsBody_t parms;

	ParmsForClipModel( parms, clipModel );
	if ( parms.trm == NULL ) {
		parms.model = collisionModelManager->GetPhysicsModel( clipModel->Handle() );
	}

	for ( i = 0; i < obstacles.Num(); i++ ) {
		if ( obstacles[i].clipModel == clipModel ) {
			break;
		}
	}
	if ( i == obstacles.Num() ) {
		obstacle_t &obstacle = obstacles.Alloc();
		obstacle.clipModel = clipModel;
		obstacle.handle = world->AddBody( parms );
		obstacle.parms = parms;
		obstacle.frame = frame;
		return;
	}

	obstacle_t &obstacle = obstacles[i];
	if ( obstacle.frame == frame ) {
		return;
	}
	obstacle.frame = frame;
	if ( !SameBody( parms, obstacle.parms ) ) {
		if ( obstacle.handle != -1 ) {
			world->RemoveBody( obstacle.handle );
		}
		obstacle.handle = world->AddBody( parms );
	} else if ( obstacle.handle != -1 && ( parms.origin != obstacle.parms.origin || parms.axis != obstacle.parms.axis ) ) {
		world->SetPosition( obstacle.handle, parms.origin, parms.axis );
	}
	obstacle.parms = parms;
}

/*
================
idRigidBodySimulation::AddObstacles

  Adds everything that a body could touch during this frame. A body that is at rest needs its
  obstacles as well if another one could wake it up
================
*/
void idRigidBodySimulation::AddObstacles( float seconds ) {
	int i, j, num;
	idList<idPhysics_RigidBody *> check;
	static idClipModel *clipModels[MAX_GENTITIES];

	for ( i = 0; i < bodies.Num(); i++ ) {
		bodies[i]->sim.checked = false;
		if ( bodies[i]->sim.handle != -1 && bodies[i]->sim.awake ) {
			bodies[i]->sim.checked = true;
			check.Append( bodies[i] );
		}
	}

	for ( i = 0; i < check.Num(); i++ ) {
		idPhysics_RigidBody *body = check[i];
		float distance = ( body->GetLinearVelocity().Length() + body->gravityVector.Length() * seconds ) * seconds;
		num = gameLocal.clip.ClipModelsTouchingBounds( body->clipModel->GetAbsBounds().Expand( distance + 4.0f ), -1, clipModels, MAX_GENTITIES );
		for ( j = 0; j < num; j++ ) {
			const idClipModel *clipModel = clipModels[j];
			idEntity *ent = clipModel->GetEntity();
			if ( clipModel == body->clipModel || clipModel->IsRenderModel() || ent == NULL ) {
				continue;
			}
			idPhysics *physics = ent->GetPhysics();
			if ( physics->IsType( idPhysics_RigidBody::Type ) && physics->GetClipModel() == clipModel ) {
				idPhysics_RigidBody *other = static_cast<idPhysics_RigidBody *>( physics );
				if ( other->sim.handle != -1 ) {
					if ( !other->sim.checked ) {
						other->sim.checked = true;
						check.Append( other );
					}
					continue;
				}
			}
			if ( clipModel->GetContents() & body->clipMask ) {
				AddObstacle( clipModel );
			}
		}
	}

	// forget the ones that aren't needed anymore
	for ( i = obstacles.Num() - 1; i >= 0; i-- ) {
		if ( obstacles[i].frame != frame ) {
			if ( obstacles[i].handle != -1 ) {
				world->RemoveBody( obstacles[i].handle );
			}
			obstacles[i] = obstacles[obstacles.Num() - 1];
			obstacles.SetNum( obstacles.Num() - 1, false );
		}
	}
}

/*
================
idRigidBodySimulation::ReadBody
================
*/
void idRigidBodySimulation::ReadBody( idPhysics_RigidBody *body ) {
	physicsBodyState_t state;
	rigidBodyPState_t &current = body->current;

	world->GetState( body->sim.handle, state );
	if ( !state.awake && !body->sim.awake ) {
		return;
	}

	current.i.position = state.origin;
	current.i.orientation = state.axis;
	if ( state.awake ) {
		current.atRest = -1;
		current.i.linearMomentum = body->mass * state.linearVelocity;
		current.i.angularMomentum = ( state.axis.Transpose() * body->inertiaTensor * state.axis ) * state.angularVelocity;
	} else {
		current.atRest = gameLocal.time;
		current.i.linearMomentum.Zero();
		current.i.angularMomentum.Zero();
	}
	current.externalForce.Zero();
	current.externalTorque.Zero();
	current.lastTimeStep = MS2SEC( gameLocal.time - gameLocal.previousTime );

	body->sim.awake = state.awake;
	body->sim.last = current.i;
	body->sim.moved = true;

	body->clipModel->Link( gameLocal.clip, body->self, body->clipModel->GetId(), current.i.position, current.i.orientation );

	// for the entity's visuals and collisions, also in the frame in which the body comes to rest
	body->self->BecomeActive( TH_PHYSICS );
}

/*
================
idRigidBodySimulation::RunFrame
================
*/
void idRigidBodySimulation::RunFrame( void ) {
	int i;
	bool awake = false;
	const float seconds = MS2SEC( gameLocal.time - gameLocal.previousTime );

	if ( bodies.Num() == 0 || seconds <= 0.0f ) {
		return;
	}
	if ( world == NULL ) {
		CreateWorld();
	}
	frame++;

	for ( i = 0; i < bodies.Num(); i++ ) {
		idPhysics_RigidBody *body = bodies[i];
		if ( !CanSimulate( body ) ) {
			if ( body->sim.handle != -1 ) {
				world->RemoveBody( body->sim.handle );
				body->sim.handle = -1;
			}
			continue;
		}
		UpdateBody( body );
		awake |= ( body->sim.handle != -1 && body->sim.awake );
	}
	if ( !awake ) {
		return;
	}

	AddObstacles( seconds );

	world->Step( seconds, gameLocal.GetGravity() );

	for ( i = 0; i < bodies.Num(); i++ ) {
		if ( bodies[i]->sim.handle != -1 ) {
			ReadBody( bodies[i] );
		}
	}

	for ( i = 0; i < world->GetNumCollisions(); i++ ) {
		const physicsCollision_t &collision = world->GetCollision( i );
		for ( int j = 0; j < bodies.Num(); j++ ) {
			if ( bodies[j]->sim.handle == collision.body ) {
				bodies[j]->sim.collisions.Append( collision );
				break;
			}
		}
	}
}
