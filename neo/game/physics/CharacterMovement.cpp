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

#include "physics/RigidBodySimulation.h"
#include "physics/CharacterMovement.h"

// copies that no character came close to for this long are removed, in milliseconds
const int UNUSED_COPY_TIME		= 2000;

/*
================
idCharacterMovement::idCharacterMovement
================
*/
idCharacterMovement::idCharacterMovement( void ) {
	world = NULL;
	cleanTime = 0;
}

/*
================
idCharacterMovement::~idCharacterMovement
================
*/
idCharacterMovement::~idCharacterMovement( void ) {
	Shutdown();
}

/*
================
idCharacterMovement::Init
================
*/
void idCharacterMovement::Init( void ) {
	Shutdown();
}

/*
================
idCharacterMovement::Shutdown
================
*/
void idCharacterMovement::Shutdown( void ) {
	delete world;
	world = NULL;
	copies.Clear();
	copyHash.Free();
	cleanTime = 0;
}

/*
================
idCharacterMovement::CreateWorld
================
*/
bool idCharacterMovement::CreateWorld( void ) {
	const struct joltModel_s *level = collisionModelManager->GetPhysicsModel( 0 );

	if ( level == NULL ) {
		return false;
	}
	world = collisionModelManager->AllocPhysicsWorld();
	idRigidBodySimulation::AddLevel( world );
	return true;
}

/*
================
idCharacterMovement::GetCopy

  returns the handle of a body that is the same as the clip model right now
================
*/
int idCharacterMovement::GetCopy( const idClipModel *clipModel ) {
	int i;
	physicsBody_t parms;

	idRigidBodySimulation::ParmsForClipModel( parms, clipModel );
	if ( parms.trm == NULL ) {
		parms.model = collisionModelManager->GetPhysicsModel( clipModel->Handle() );
	}

	const int hashKey = (int)( ( (size_t)clipModel ) >> 4 );
	for ( i = copyHash.First( hashKey ); i != -1; i = copyHash.Next( i ) ) {
		if ( copies[i].clipModel == clipModel ) {
			break;
		}
	}
	if ( i == -1 ) {
		i = copies.Num();
		copies.Alloc();
		copyHash.Add( hashKey, i );
		copies[i].clipModel = clipModel;
		copies[i].handle = world->AddBody( parms );
	} else if ( !idRigidBodySimulation::SameBody( parms, copies[i].parms ) ) {
		if ( copies[i].handle != -1 ) {
			world->RemoveBody( copies[i].handle );
		}
		copies[i].handle = world->AddBody( parms );
	} else if ( copies[i].handle != -1 && ( parms.origin != copies[i].parms.origin || parms.axis != copies[i].parms.axis ) ) {
		world->SetPosition( copies[i].handle, parms.origin, parms.axis );
	}
	copies[i].parms = parms;
	copies[i].time = gameLocal.time;
	return copies[i].handle;
}

/*
================
idCharacterMovement::RemoveUnused
================
*/
void idCharacterMovement::RemoveUnused( void ) {
	int i;

	// the time of a client can go back a bit, and a loaded game starts at another one
	if ( abs( gameLocal.time - cleanTime ) < UNUSED_COPY_TIME ) {
		return;
	}
	cleanTime = gameLocal.time;

	for ( i = copies.Num() - 1; i >= 0; i-- ) {
		if ( abs( gameLocal.time - copies[i].time ) > UNUSED_COPY_TIME ) {
			if ( copies[i].handle != -1 ) {
				world->RemoveBody( copies[i].handle );
			}
			copies[i] = copies[copies.Num() - 1];
			copies.SetNum( copies.Num() - 1, false );
		}
	}
	copyHash.Clear();
	for ( i = 0; i < copies.Num(); i++ ) {
		copyHash.Add( (int)( ( (size_t)copies[i].clipModel ) >> 4 ), i );
	}
}

/*
================
idCharacterMovement::Move
================
*/
void idCharacterMovement::Move( characterMove_t &move, physicsCharacterMove_t &result ) {
	int i, num;
	idList<int> bodies;
	physicsCharacter_t parms;
	static idClipModel *clipModels[MAX_GENTITIES];

	memset( &result, 0, sizeof( result ) );
	result.origin = move.origin;

	if ( !move.clipModel->IsTraceModel() ) {
		gameLocal.Warning( "'%s' can't move, because its clip model isn't a trace model", move.self->name.c_str() );
		return;
	}
	if ( world == NULL && !CreateWorld() ) {
		return;
	}
	RemoveUnused();

	idBounds bounds;
	bounds.FromTransformedBounds( move.clipModel->GetBounds(), move.origin, move.clipModel->GetAxis() );
	bounds.ExpandSelf( move.velocity.Length() * move.seconds + Max( move.stepUp, move.stepDown ) + 8.0f );

	num = gameLocal.clip.GetTraceClipModels( bounds, move.clipMask, move.self, clipModels );
	for ( i = 0; i < num; i++ ) {
		// the detailed models of characters are only for projectiles
		if ( clipModels[i] == NULL || clipModels[i] == move.clipModel || clipModels[i]->IsRenderModel() || clipModels[i]->GetEntity() == NULL ) {
			continue;
		}
		const int handle = GetCopy( clipModels[i] );
		if ( handle != -1 ) {
			bodies.Append( handle );
		}
	}

	parms.trm = move.clipModel->GetTraceModel();
	parms.origin = move.origin;
	parms.axis = move.clipModel->GetAxis();
	parms.velocity = move.velocity;
	parms.up = ( move.gravityNormal != vec3_zero ) ? -move.gravityNormal : idVec3( 0.0f, 0.0f, 1.0f );
	parms.seconds = move.seconds;
	parms.clipMask = move.clipMask;
	parms.bodies = bodies.Ptr();
	parms.numBodies = bodies.Num();
	parms.stepUp = move.stepUp;
	parms.minFloorCosine = move.minFloorCosine;
	world->MoveCharacter( parms, result );

	if ( move.stepDown > 0.0f && !result.steppedUp && move.gravityNormal != vec3_zero ) {
		// Jolt's characters keep a round gap to everything, and could end up on the corner of a step with that. This has
		// exact corners
		trace_t trace;
		gameLocal.clip.Translation( trace, result.origin, result.origin + move.stepDown * move.gravityNormal, move.clipModel, parms.axis, move.clipMask, move.self );
		if ( trace.fraction < 1.0f && trace.c.normal * parms.up >= move.minFloorCosine ) {
			const float height = ( trace.endpos - result.origin ) * parms.up;
			result.origin = trace.endpos;
			if ( height < -0.01f ) {
				result.steppedDown = true;
				result.stepHeight = height;
			}
		}
	}
	move.origin = result.origin;
}

/*
================
idCharacterMovement::ClipVelocity
================
*/
void idCharacterMovement::ClipVelocity( idVec3 &velocity, const physicsCharacterMove_t &result ) {
	int i, j, k;

	for ( i = 0; i < result.numHits; i++ ) {
		const idVec3 &a = result.hits[i].normal;
		if ( velocity * a >= 0.0f ) {
			continue;
		}
		idVec3 clipped = velocity - ( velocity * a ) * a;
		for ( j = 0; j < result.numHits; j++ ) {
			const idVec3 &b = result.hits[j].normal;
			if ( j == i || clipped * b >= -0.01f ) {
				continue;
			}
			idVec3 both = clipped - ( clipped * b ) * b;
			if ( both * a < -0.01f ) {
				// only the direction along the edge between both is free
				idVec3 dir = a.Cross( b );
				if ( dir.Normalize() < 1e-3f ) {
					velocity.Zero();
					return;
				}
				both = ( velocity * dir ) * dir;
				for ( k = 0; k < result.numHits; k++ ) {
					if ( k != i && k != j && both * result.hits[k].normal < -0.01f ) {
						velocity.Zero();
						return;
					}
				}
			}
			clipped = both;
		}
		velocity = clipped;
	}
}
