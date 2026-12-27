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

#include "physics/Physics_AF.h"
#include "physics/Physics_RigidBody.h"
#include "physics/RigidBodySimulation.h"

/*
================
idRigidBodySimulation::ParmsForClipModel

  everything except for the values of bodies that move
================
*/
void idRigidBodySimulation::ParmsForClipModel( physicsBody_t &parms, const idClipModel *clipModel ) {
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
idRigidBodySimulation::SameBody

  returns false if a body has to be created again
================
*/
bool idRigidBodySimulation::SameBody( const physicsBody_t &a, const physicsBody_t &b ) {
	return	a.trm == b.trm && a.model == b.model && a.material == b.material &&
			a.entityNum == b.entityNum && a.ownerNum == b.ownerNum && a.teamNum == b.teamNum &&
			a.selfCollision == b.selfCollision && a.id == b.id && a.contents == b.contents && a.clipMask == b.clipMask &&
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
		Forget( bodies[i]->sim.body );
	}
	bodies.Clear();
	for ( i = 0; i < figures.Num(); i++ ) {
		ForgetFigure( figures[i] );
	}
	figures.Clear();
	simBodies.Clear();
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
	Forget( body->sim.body );
	bodies.Remove( body );
}

/*
================
idRigidBodySimulation::AddFigure
================
*/
void idRigidBodySimulation::AddFigure( idPhysics_AF *figure ) {
	figures.AddUnique( figure );
}

/*
================
idRigidBodySimulation::RemoveFigure
================
*/
void idRigidBodySimulation::RemoveFigure( idPhysics_AF *figure ) {
	ForgetFigure( figure );
	figures.Remove( figure );
}

/*
================
idRigidBodySimulation::Forget

  the world also removes the joints of a body, so forget them first
================
*/
void idRigidBodySimulation::Forget( simBody_t &sim ) {
	if ( sim.handle != -1 ) {
		world->RemoveBody( sim.handle );
		simBodies[sim.handle] = NULL;
		sim.handle = -1;
	}
}

/*
================
idRigidBodySimulation::Forget
================
*/
void idRigidBodySimulation::Forget( simJoint_t &sim ) {
	if ( sim.handle != -1 ) {
		world->RemoveJoint( sim.handle );
		sim.handle = -1;
	}
}

/*
================
idRigidBodySimulation::ForgetFigure
================
*/
void idRigidBodySimulation::ForgetFigure( idPhysics_AF *figure ) {
	int i;

	for ( i = 0; i < figure->constraints.Num(); i++ ) {
		Forget( figure->constraints[i]->sim );
	}
	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		Forget( figure->bodies[i]->sim );
	}
	if ( figure->masterBody ) {
		Forget( figure->masterBody->sim );
	}
	figure->simulating = false;
}

/*
================
idRigidBodySimulation::Moves
================
*/
bool idRigidBodySimulation::Moves( const idPhysics *physics ) {
	if ( physics->IsType( idPhysics_RigidBody::Type ) ) {
		return static_cast<const idPhysics_RigidBody *>( physics )->sim.body.handle != -1;
	}
	if ( physics->IsType( idPhysics_AF::Type ) ) {
		return static_cast<const idPhysics_AF *>( physics )->simulating;
	}
	return false;
}

/*
================
idRigidBodySimulation::ReportCollisions
================
*/
bool idRigidBodySimulation::ReportCollisions( idEntity *self, simBody_t &sim, const idVec3 &origin, const idMat3 &axis, float inverseMass ) {
	int i;
	bool stop = false;

	// the entity could do anything to the body
	idList<physicsCollision_t> collisions = sim.collisions;
	sim.collisions.SetNum( 0, false );

	for ( i = 0; i < collisions.Num(); i++ ) {
		const physicsCollision_t &collision = collisions[i];
		trace_t trace;

		idEntity *ent = gameLocal.entities[collision.c.entityNum];
		if ( ent == NULL || ent == self ) {
			continue;
		}

		memset( &trace, 0, sizeof( trace ) );
		trace.endpos = origin;
		trace.endAxis = axis;
		trace.c = collision.c;
		stop |= self->Collide( trace, collision.velocity );

		// the simulation can't move the other one
		if ( !collision.otherMoves && gameLocal.entities[collision.c.entityNum] == ent ) {
			impactInfo_t info;
			ent->GetImpactInfo( self, collision.c.id, collision.c.point, &info );
			if ( info.invMass > 0.0f ) {
				// it was calculated for something that doesn't move at all
				float impulse = collision.impulse * inverseMass / ( inverseMass + info.invMass );
				ent->ApplyImpulse( self, collision.c.id, collision.c.point, -impulse * collision.c.normal );
			}
		}
	}
	return stop;
}

/*
================
idRigidBodySimulation::Create
================
*/
bool idRigidBodySimulation::Create( simBody_t &sim, const physicsBody_t &parms ) {
	sim.handle = world->AddBody( parms );
	sim.parms = parms;
	sim.awake = false;
	sim.checked = false;
	sim.wheels = -1;
	sim.wheelParms.Clear();
	if ( sim.handle == -1 ) {
		return false;
	}
	while ( simBodies.Num() <= sim.handle ) {
		simBodies.Append( NULL );
	}
	simBodies[sim.handle] = &sim;
	return true;
}

/*
================
idRigidBodySimulation::CreateWorld
================
*/
void idRigidBodySimulation::CreateWorld( void ) {
	world = collisionModelManager->AllocPhysicsWorld();
	AddLevel( world );
}

/*
================
idRigidBodySimulation::AddLevel
================
*/
void idRigidBodySimulation::AddLevel( idPhysicsWorld *world ) {
	physicsBody_t parms;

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

	if ( sim.body.handle != -1 && !SameBody( parms, sim.body.parms ) ) {
		Forget( sim.body );
	}
	if ( sim.body.handle == -1 ) {
		sim.failed = !Create( sim.body, parms );
		if ( sim.failed ) {
			gameLocal.Warning( "no simulation for the shape of '%s'", body->self->name.c_str() );
			return;
		}
		created = true;
	} else if ( current.i.position != sim.last.position || current.i.orientation != sim.last.orientation ) {
		world->SetPosition( sim.body.handle, current.i.position, current.i.orientation );
	}
	if ( created || current.i.linearMomentum != sim.last.linearMomentum || current.i.angularMomentum != sim.last.angularMomentum ) {
		world->SetVelocity( sim.body.handle, body->GetLinearVelocity(), body->GetAngularVelocity() );
	}
	if ( ( current.atRest < 0 ) != sim.body.awake ) {
		sim.body.awake = ( current.atRest < 0 );
		world->SetAwake( sim.body.handle, sim.body.awake );
	}
	sim.last = current.i;
	sim.body.clipModel = body->clipModel;
	sim.body.linearVelocity = body->GetLinearVelocity();

	if ( current.externalForce != vec3_origin || current.externalTorque != vec3_origin ) {
		world->AddForce( sim.body.handle, current.externalForce, current.externalTorque );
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
SimForClipModel

  returns NULL if the simulation doesn't move it
================
*/
static simBody_t *SimForClipModel( const idClipModel *clipModel ) {
	idPhysics *physics = clipModel->GetEntity()->GetPhysics();

	if ( !idRigidBodySimulation::Moves( physics ) ) {
		return NULL;
	}
	if ( physics->IsType( idPhysics_AF::Type ) ) {
		idPhysics_AF *figure = static_cast<idPhysics_AF *>( physics );
		for ( int i = 0; i < figure->GetNumBodies(); i++ ) {
			if ( figure->GetBody( i )->GetClipModel() == clipModel ) {
				return &figure->GetBody( i )->GetSim();
			}
		}
		return NULL;
	}
	if ( physics->GetClipModel() != clipModel ) {
		return NULL;
	}
	return &static_cast<idPhysics_RigidBody *>( physics )->GetSim();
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
	idList<simBody_t *> check;
	static idClipModel *clipModels[MAX_GENTITIES];

	for ( i = 0; i < simBodies.Num(); i++ ) {
		simBody_t *body = simBodies[i];
		if ( body != NULL ) {
			body->checked = body->awake;
			if ( body->awake ) {
				check.Append( body );
			}
		}
	}

	for ( i = 0; i < check.Num(); i++ ) {
		const simBody_t *body = check[i];
		float distance = ( body->linearVelocity.Length() + body->parms.gravity.Length() * seconds ) * seconds;
		for ( j = 0; j < body->wheelParms.Num(); j++ ) {
			// the wheels reach further than the body
			const physicsWheel_t &wheel = body->wheelParms[j];
			distance = Max( distance, wheel.travel + wheel.radius + wheel.width );
		}
		num = gameLocal.clip.ClipModelsTouchingBounds( body->clipModel->GetAbsBounds().Expand( distance + 4.0f ), -1, clipModels, MAX_GENTITIES );
		for ( j = 0; j < num; j++ ) {
			const idClipModel *clipModel = clipModels[j];
			idEntity *ent = clipModel->GetEntity();
			if ( clipModel == body->clipModel || clipModel->IsRenderModel() || ent == NULL ) {
				continue;
			}
			simBody_t *other = SimForClipModel( clipModel );
			if ( other != NULL ) {
				if ( !other->checked ) {
					other->checked = true;
					check.Append( other );
				}
				continue;
			}
			if ( clipModel->GetContents() & body->parms.clipMask ) {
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

	world->GetState( body->sim.body.handle, state );
	if ( !state.awake && !body->sim.body.awake ) {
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

	body->sim.body.awake = state.awake;
	body->sim.last = current.i;
	body->sim.moved = true;

	body->clipModel->Link( gameLocal.clip, body->self, body->clipModel->GetId(), current.i.position, current.i.orientation );

	// for the entity's visuals and collisions, also in the frame in which the body comes to rest
	body->self->BecomeActive( TH_PHYSICS );
}

/*
================
idRigidBodySimulation::CanSimulate
================
*/
bool idRigidBodySimulation::CanSimulate( const idPhysics_AF *figure ) const {
	int i;

	if ( figure->bodies.Num() == 0 || figure->self == NULL || figure->self->GetPhysics() != figure ) {
		return false;
	}
	if ( !figure->IsSimulated() || ( figure->noImpact && figure->current.atRest >= 0 ) ) {
		return false;
	}
	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		if ( !figure->bodies[i]->clipModel->IsLinked() ) {
			return false;
		}
	}
	if ( gameLocal.inCinematic && g_cinematic.GetBool() && !figure->self->cinematic ) {
		return false;
	}
	return figure->GetTimeStep( gameLocal.time - gameLocal.previousTime, gameLocal.time ) > 0.0f;
}

/*
================
idRigidBodySimulation::UpdateFigure
================
*/
void idRigidBodySimulation::UpdateFigure( idPhysics_AF *figure, float seconds ) {
	int i;
	physicsBody_t parms;
	const float timeStep = figure->GetTimeStep( gameLocal.time - gameLocal.previousTime, gameLocal.time );
	const bool atRest = ( figure->current.atRest >= 0 );
	const bool selfCollision = figure->selfCollision && !af_skipSelfCollision.GetBool();
	bool created = false;

	if ( figure->changedAF ) {
		figure->BuildTrees();			// for the mass
		figure->changedAF = false;
	}
	figure->UpdateFrictionDents( gameLocal.time );
	const float frictionScale = af_skipFriction.GetBool() ? 0.0f : figure->GetContactFrictionScale();

	// create everything again if a body has changed, because its joints have to be new as well
	idList<physicsBody_t> allParms;
	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		const idAFBody *body = figure->bodies[i];
		ParmsForClipModel( parms, body->clipModel );
		parms.origin = body->current->worldOrigin;
		parms.axis = body->current->worldAxis;
		parms.clipMask = figure->enableCollision ? body->clipMask : 0;
		parms.selfCollision = selfCollision && body->fl.selfCollision;
		parms.mass = body->mass;
		parms.inertiaTensor = body->inertiaTensor;
		// these are the part that is lost in 1/60 second
		parms.linearDamping = -USERCMD_HZ * idMath::Log( 1.0f - idMath::ClampFloat( 0.0f, 0.99f, body->linearFriction ) );
		parms.angularDamping = -USERCMD_HZ * idMath::Log( 1.0f - idMath::ClampFloat( 0.0f, 0.99f, body->angularFriction ) );
		parms.friction = 0.0f;			// can change all the time, see below
		parms.bouncyness = body->bouncyness;
		parms.gravity = figure->gravityVector;
		if ( body->sim.handle == -1 || !SameBody( parms, body->sim.parms ) ) {
			created = true;
		}
		allParms.Append( parms );
	}
	if ( created ) {
		ForgetFigure( figure );
		for ( i = 0; i < figure->bodies.Num(); i++ ) {
			if ( !Create( figure->bodies[i]->sim, allParms[i] ) ) {
				gameLocal.Warning( "no simulation for the shape of body '%s' of '%s'", figure->bodies[i]->name.c_str(), figure->self->name.c_str() );
				ForgetFigure( figure );
				figure->simFailed = true;
				return;
			}
		}
		figure->simulating = true;
		figure->simAtRest = true;
	}

	if ( figure->masterBody ) {
		simBody_t &sim = figure->masterBody->sim;
		idVec3 origin;
		idMat3 axis;
		figure->self->GetMasterPosition( origin, axis );
		if ( sim.handle == -1 ) {
			sim.handle = world->AddAnchor( origin, axis );
			while ( simBodies.Num() <= sim.handle ) {
				simBodies.Append( NULL );
			}
		} else if ( ( origin - sim.parms.origin ).LengthSqr() > Square( 128.0f ) ) {
			world->SetPosition( sim.handle, origin, axis );
		} else if ( origin != sim.parms.origin || axis != sim.parms.axis ) {
			world->MoveTo( sim.handle, origin, axis );
		}
		sim.parms.origin = origin;
		sim.parms.axis = axis;
	}

	// the forces of the springs. They aren't linear, so Jolt's own springs can't be used
	if ( !atRest ) {
		for ( i = 0; i < figure->constraints.Num(); i++ ) {
			if ( figure->constraints[i]->type == CONSTRAINT_SPRING ) {
				figure->constraints[i]->Evaluate( 1.0f / timeStep );
			}
		}
	}

	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		idAFBody *body = figure->bodies[i];
		simBody_t &sim = body->sim;
		const AFBodyPState_t &current = *body->current;

		world->SetTimeScale( sim.handle, timeStep / seconds );
		world->SetFriction( sim.handle, body->contactFriction * frictionScale );
		if ( !created && ( current.worldOrigin != body->simLast.worldOrigin || current.worldAxis != body->simLast.worldAxis ) ) {
			world->SetPosition( sim.handle, current.worldOrigin, current.worldAxis );
		}
		if ( created || current.spatialVelocity != body->simLast.spatialVelocity ) {
			world->SetVelocity( sim.handle, current.spatialVelocity.SubVec3( 0 ), current.spatialVelocity.SubVec3( 1 ) );
		}
		if ( atRest != figure->simAtRest ) {
			sim.awake = !atRest;
			world->SetAwake( sim.handle, sim.awake );
		}
		if ( !atRest ) {
			world->AddForce( sim.handle, current.externalForce.SubVec3( 0 ), current.externalForce.SubVec3( 1 ) );
		}
		body->simLast = current;
		sim.clipModel = body->clipModel;
		sim.linearVelocity = current.spatialVelocity.SubVec3( 0 );
	}
	figure->simAtRest = atRest;

	if ( created || !atRest ) {
		for ( i = 0; i < figure->constraints.Num(); i++ ) {
			UpdateJoint( figure, figure->constraints[i], timeStep );
		}
		for ( i = 0; i < figure->bodies.Num(); i++ ) {
			UpdateWheels( figure, figure->bodies[i] );
		}
	}
}

/*
================
idRigidBodySimulation::UpdateJoint
================
*/
void idRigidBodySimulation::UpdateJoint( idPhysics_AF *figure, idAFConstraint *constraint, float seconds ) {
	simJoint_t &sim = constraint->sim;
	simJoint_t joint;

	memset( &joint, 0, sizeof( joint ) );
	if ( !constraint->GetJoint( joint, seconds ) ) {
		Forget( sim );
		return;
	}
	joint.parms.collide = !constraint->fl.noCollision;
	joint.parms.body1 = constraint->body1->sim.handle;
	joint.parms.body2 = -1;
	if ( constraint->body2 ) {
		joint.parms.body2 = constraint->body2->sim.handle;
	} else if ( figure->masterBody ) {
		joint.parms.body2 = figure->masterBody->sim.handle;
	}
	if ( af_skipLimits.GetBool() && ( joint.parms.type == PHYSICSJOINT_BALL || joint.parms.type == PHYSICSJOINT_HINGE ) ) {
		joint.parms.limit[0] = joint.parms.limit[1] = 180.0f;
	}
	if ( af_skipFriction.GetBool() ) {
		joint.friction = 0.0f;
	}

	if ( sim.handle != -1 && memcmp( &joint.parms, &sim.parms, sizeof( joint.parms ) ) != 0 ) {
		Forget( sim );
	}
	if ( sim.handle == -1 ) {
		joint.handle = world->AddJoint( joint.parms );
		if ( joint.handle == -1 ) {
			return;
		}
		world->SetJointFriction( joint.handle, joint.friction );
		world->SetJointMotor( joint.handle, joint.motor, joint.motorSpeed );
	} else {
		joint.handle = sim.handle;
		if ( joint.friction != sim.friction ) {
			world->SetJointFriction( joint.handle, joint.friction );
		}
		if ( joint.motor || sim.motor ) {
			world->SetJointMotor( joint.handle, joint.motor, joint.motorSpeed );
		}
	}
	memcpy( &sim, &joint, sizeof( sim ) );
}

/*
================
idRigidBodySimulation::UpdateWheels
================
*/
void idRigidBodySimulation::UpdateWheels( idPhysics_AF *figure, idAFBody *body ) {
	int i;
	simBody_t &sim = body->sim;
	idList<physicsWheel_t> wheels;
	idList<physicsWheelControl_t> controls;

	for ( i = 0; i < figure->constraints.Num(); i++ ) {
		if ( figure->constraints[i]->type == CONSTRAINT_SUSPENSION && figure->constraints[i]->body1 == body ) {
			static_cast<const idAFConstraint_Suspension *>( figure->constraints[i] )->GetWheel( wheels.Alloc(), controls.Alloc() );
		}
	}

	if ( sim.wheels != -1 && ( wheels.Num() != sim.wheelParms.Num() ||
			memcmp( wheels.Ptr(), sim.wheelParms.Ptr(), wheels.Num() * sizeof( physicsWheel_t ) ) != 0 ) ) {
		world->RemoveWheels( sim.wheels );
		sim.wheels = -1;
	}
	if ( wheels.Num() == 0 ) {
		return;
	}
	if ( sim.wheels == -1 ) {
		sim.wheels = world->AddWheels( sim.handle, wheels.Ptr(), wheels.Num() );
		sim.wheelParms = wheels;
	}
	for ( i = 0; i < wheels.Num(); i++ ) {
		world->ControlWheel( sim.wheels, i, controls[i] );
	}
}

/*
================
idRigidBodySimulation::ReadWheels
================
*/
void idRigidBodySimulation::ReadWheels( idPhysics_AF *figure, idAFBody *body ) {
	int i, wheel = 0;
	physicsWheelState_t state;

	if ( body->sim.wheels == -1 ) {
		return;
	}
	for ( i = 0; i < figure->constraints.Num(); i++ ) {
		if ( figure->constraints[i]->type == CONSTRAINT_SUSPENSION && figure->constraints[i]->body1 == body ) {
			world->GetWheelState( body->sim.wheels, wheel++, state );
			static_cast<idAFConstraint_Suspension *>( figure->constraints[i] )->SetWheelState( state );
		}
	}
}

/*
================
idRigidBodySimulation::ReadFigure

  The figure itself decides when it comes to rest, see idPhysics_AF::TestIfAtRest. It stays at rest if
  something that hardly moves touches it, or several of them on a pile would keep waking up each other
================
*/
void idRigidBodySimulation::ReadFigure( idPhysics_AF *figure ) {
	int i;
	bool awake = false;
	bool moved = false;
	bool wasAwake = false;
	idList<physicsBodyState_t> states;
	const float timeStep = figure->GetTimeStep( gameLocal.time - gameLocal.previousTime, gameLocal.time );

	states.SetNum( figure->bodies.Num() );
	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		const idAFBody *body = figure->bodies[i];
		const physicsBodyState_t &state = states[i];
		world->GetState( body->sim.handle, states[i] );
		awake |= state.awake;
		wasAwake |= body->sim.awake;
		moved |= state.awake && (	( state.origin - body->simLast.worldOrigin ).LengthSqr() > Square( 1.0f ) ||
									( state.axis[0] - body->simLast.worldAxis[0] ).LengthSqr() > Square( 0.05f ) ||
									( state.axis[1] - body->simLast.worldAxis[1] ).LengthSqr() > Square( 0.05f ) ||
									state.linearVelocity.LengthSqr() > Square( Max( figure->suspendVelocity[0], 5.0f ) ) );
	}
	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		figure->bodies[i]->sim.awake = awake;
	}

	if ( figure->current.atRest >= 0 ) {
		if ( !moved ) {
			return;
		}
		figure->current.activateTime = 0.0f;
	} else if ( !awake ) {
		if ( !wasAwake ) {
			return;
		}
		if ( figure->comeToRest ) {
			figure->current.atRest = gameLocal.time;
			figure->simAtRest = true;
		} else {
			for ( i = 0; i < figure->bodies.Num(); i++ ) {
				figure->bodies[i]->sim.awake = true;
				world->SetAwake( figure->bodies[i]->sim.handle, true );
			}
		}
	}
	if ( awake ) {
		if ( figure->current.atRest >= 0 ) {
			figure->current.noMoveTime = 0.0f;
		}
		figure->current.atRest = -1;
		figure->simAtRest = false;
	}

	for ( i = 0; i < figure->bodies.Num(); i++ ) {
		idAFBody *body = figure->bodies[i];
		const physicsBodyState_t &state = states[i];
		AFBodyPState_t &current = *body->current;
		idVec6 velocity;

		velocity.SubVec3( 0 ) = awake ? state.linearVelocity : vec3_origin;
		velocity.SubVec3( 1 ) = awake ? state.angularVelocity : vec3_origin;
		body->acceleration.SubVec6( 0 ) = ( velocity - current.spatialVelocity ) * ( 1.0f / timeStep );
		current.worldOrigin = state.origin;
		current.worldAxis = state.axis;
		current.spatialVelocity = velocity;
		current.externalForce.Zero();
		body->simLast = current;
		ReadWheels( figure, body );

		body->clipModel->Link( gameLocal.clip, figure->self, body->clipModel->GetId(), current.worldOrigin, current.worldAxis );
	}
	figure->simMoved = true;

	figure->self->BecomeActive( TH_PHYSICS );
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

	if ( ( bodies.Num() == 0 && figures.Num() == 0 ) || seconds <= 0.0f ) {
		return;
	}
	if ( world == NULL ) {
		CreateWorld();
	}
	frame++;

	for ( i = 0; i < bodies.Num(); i++ ) {
		if ( CanSimulate( bodies[i] ) ) {
			UpdateBody( bodies[i] );
		} else {
			Forget( bodies[i]->sim.body );
		}
	}
	for ( i = 0; i < figures.Num(); i++ ) {
		if ( CanSimulate( figures[i] ) ) {
			UpdateFigure( figures[i], seconds );
		} else if ( figures[i]->simulating ) {
			ForgetFigure( figures[i] );
		}
	}
	for ( i = 0; i < simBodies.Num(); i++ ) {
		awake |= ( simBodies[i] != NULL && simBodies[i]->awake );
	}
	if ( !awake ) {
		return;
	}

	AddObstacles( seconds );

	world->Step( seconds, gameLocal.GetGravity() );

	for ( i = 0; i < bodies.Num(); i++ ) {
		if ( bodies[i]->sim.body.handle != -1 ) {
			ReadBody( bodies[i] );
		}
	}
	for ( i = 0; i < figures.Num(); i++ ) {
		if ( figures[i]->simulating ) {
			ReadFigure( figures[i] );
		}
	}

	for ( i = 0; i < world->GetNumCollisions(); i++ ) {
		const physicsCollision_t &collision = world->GetCollision( i );
		if ( simBodies[collision.body] != NULL ) {
			simBodies[collision.body]->collisions.Append( collision );
		}
	}
}
