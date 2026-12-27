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


/*
===============================================================================

	Simulation of rigid bodies with Jolt.

===============================================================================
*/

#include "cm/Jolt_local.h"
#include "cm/PhysicsWorld.h"

// Moving bodies are larger than their trace models by this much, and are allowed to sink in a bit. The
// rest keeps them apart, because traces that start inside of something don't work
const float BODY_ENLARGE			= 0.2f;
const float BODY_SINK				= 0.05f;
// longer frames are split up. At low frame rates stacks would be less stable otherwise
const float MAX_STEP_SECONDS		= 1.0f / 120.0f;
const float MAX_FRAME_SECONDS		= 0.1f;
// Things in the level that get further into a moving body than this don't stop it anymore, or a lift that isn't
// stopped by a body, like on the clients in multiplayer, would push it through the floor
const float MAX_OBSTACLE_DEPTH		= 4.0f;
// touching something slower than this isn't a collision that the game wants to know about
const float MIN_COLLISION_SPEED		= 1.0f;

// characters stay away from everything by this much, like traces do (see CM_CLIP_EPSILON)
const float CHARACTER_PADDING		= 0.25f;
// how far a character looks for the top of a step if it moves less than this in a short frame
const float CHARACTER_STEP_FORWARD	= 6.0f;

// Wheels only stand on things that push them up by at least this much (the cosine of the angle). It lets them climb a
// curb that is lower than two thirds of their radius, and keeps them from standing on walls
const float WHEEL_MIN_UP			= 0.3f;

const JPH::uint	JOINT_VELOCITY_STEPS	= 20;
const JPH::uint	JOINT_POSITION_STEPS	= 4;

const JPH::uint	MAX_BODIES			= 16384;
const JPH::uint	MAX_BODY_PAIRS		= 16384;
const JPH::uint	MAX_BODY_CONTACTS	= 16384;

// bodies that never move are kept apart from the ones that do, which makes looking for collisions faster
enum {
	LAYER_WORLD,				// the level
	LAYER_OTHER,				// things that the game moves
	LAYER_MOVING,				// things that the simulation moves
	NUM_LAYERS
};

/*
===============================================================================

	Which layers collide

===============================================================================
*/

class idLayerInterface final : public JPH::BroadPhaseLayerInterface {
public:
	virtual JPH::uint				GetNumBroadPhaseLayers( void ) const override { return NUM_LAYERS; }
	virtual JPH::BroadPhaseLayer	GetBroadPhaseLayer( JPH::ObjectLayer layer ) const override { return JPH::BroadPhaseLayer( (JPH::BroadPhaseLayer::Type)layer ); }
#if defined( JPH_EXTERNAL_PROFILE ) || defined( JPH_PROFILE_ENABLED )
	virtual const char *			GetBroadPhaseLayerName( JPH::BroadPhaseLayer layer ) const override { return "layer"; }
#endif
};

class idLayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
	virtual bool					ShouldCollide( JPH::ObjectLayer layer1, JPH::BroadPhaseLayer layer2 ) const override {
										return layer1 == LAYER_MOVING || layer2 == JPH::BroadPhaseLayer( LAYER_MOVING );
									}
};

class idLayerPairFilter final : public JPH::ObjectLayerPairFilter {
public:
	virtual bool					ShouldCollide( JPH::ObjectLayer layer1, JPH::ObjectLayer layer2 ) const override {
										return layer1 == LAYER_MOVING || layer2 == LAYER_MOVING;
									}
};

/*
===============================================================================

	idPhysicsWorldLocal

===============================================================================
*/

class idPhysicsWorldLocal;

class idWheel final : public JPH::Wheel {
public:
	explicit				idWheel( const JPH::WheelSettings &settings ) : JPH::Wheel( settings ) { memset( &control, 0, sizeof( control ) ); }

	physicsWheelControl_t	control;
	float					friction;
	float					stiffness;
	float					damping;
};

// Motor, brakes and friction of wheels. Jolt's own controllers simulate an engine and gears, here the game decides about the speed
class idWheelController final : public JPH::VehicleController {
public:
							idWheelController( JPH::VehicleConstraint &constraint ) : JPH::VehicleController( constraint ) { timeScale = 1.0f; }

	float					timeScale;		// of the body

	virtual JPH::Ref<JPH::VehicleControllerSettings> GetSettings( void ) const override { return NULL; }

protected:
	virtual JPH::Wheel *	ConstructWheel( const JPH::WheelSettings &settings ) const override { return new idWheel( settings ); }
	virtual bool			AllowSleep( void ) const override { return true; }
	virtual void			PreCollide( float seconds, JPH::PhysicsSystem &physicsSystem ) override {}
	virtual void			PostCollide( float seconds, JPH::PhysicsSystem &physicsSystem ) override {}
	virtual bool			SolveLongitudinalAndLateralConstraints( float seconds ) override;
	virtual void			SaveState( JPH::StateRecorder &stream ) const override {}
	virtual void			RestoreState( JPH::StateRecorder &stream ) override {}
#ifdef JPH_DEBUG_RENDERER
	virtual void			Draw( JPH::DebugRenderer *renderer ) const override {}
#endif
};

class idWheelControllerSettings final : public JPH::VehicleControllerSettings {
public:
	virtual const JPH::RTTI *GetRTTI( void ) const override { return NULL; }
	virtual const void *	CastTo( const JPH::RTTI *rtti ) const override { return NULL; }
	virtual void			SaveBinaryState( JPH::StreamOut &stream ) const override {}
	virtual void			RestoreBinaryState( JPH::StreamIn &stream ) override {}
	virtual JPH::VehicleController *ConstructController( JPH::VehicleConstraint &constraint ) const override { return new idWheelController( constraint ); }
};

// finds the ground below a wheel
class idWheelTester final : public JPH::VehicleCollisionTester {
public:
	explicit				idWheelTester( const idPhysicsWorldLocal &world ) : world( world ) {}

	virtual bool			Collide( JPH::PhysicsSystem &physicsSystem, const JPH::VehicleConstraint &vehicle, JPH::uint wheelIndex, JPH::RVec3Arg origin, JPH::Vec3Arg direction,
									const JPH::BodyID &vehicleBody, JPH::Body *&body, JPH::SubShapeID &subShape, JPH::RVec3 &position, JPH::Vec3 &normal, float &length ) const override;
	// only for wheels that aren't tested in every step
	virtual void			PredictContactProperties( JPH::PhysicsSystem &physicsSystem, const JPH::VehicleConstraint &vehicle, JPH::uint wheelIndex, JPH::RVec3Arg origin, JPH::Vec3Arg direction,
									const JPH::BodyID &vehicleBody, JPH::Body *&body, JPH::SubShapeID &subShape, JPH::RVec3 &position, JPH::Vec3 &normal, float &length ) const override {}

private:
	const idPhysicsWorldLocal &world;
};

typedef struct wheelsRecord_s {
	JPH::Ref<JPH::VehicleConstraint> constraint;	// NULL if the slot is free
	int						body;
} wheelsRecord_t;

typedef struct bodyRecord_s {
	JPH::Body *				body;			// NULL if the slot is free
	physicsBody_t			parms;			// without the trace model
	JPH::Vec3				force;			// for the next step
	JPH::Vec3				torque;
	float					timeScale;
	bool					moveTo;			// to the position below during the next step
	JPH::Vec3				targetPosition;
	JPH::Quat				targetRotation;
	JPH::Array<int>			joints;			// that hold this body or are held by it
	int						wheels;			// -1 if it has none
	int						characterMove;	// number of the last MoveCharacter that it was meant for
	bool					wasActive;		// at the start of the current step
	JPH::Mat44				stepStart;		// where its center of mass was then
} bodyRecord_t;

typedef struct jointRecord_s {
	JPH::Ref<JPH::TwoBodyConstraint> constraint;	// NULL if the slot is free
	physicsJoint_t			parms;
	float					friction;
} jointRecord_t;

typedef struct characterShape_s {
	const idTraceModel *	trm;			// only for comparing
	JPH::RefConst<JPH::Shape> shape;
} characterShape_t;

class idPhysicsWorldLocal final : public idPhysicsWorld, public JPH::ContactListener, public JPH::GroupFilter, public JPH::SimShapeFilter {
public:
							idPhysicsWorldLocal( void );
	virtual					~idPhysicsWorldLocal( void );

	// idPhysicsWorld
	virtual int				AddBody( const physicsBody_t &body ) override;
	virtual void			RemoveBody( int body ) override;
	virtual void			SetPosition( int body, const idVec3 &origin, const idMat3 &axis ) override;
	virtual void			SetVelocity( int body, const idVec3 &linearVelocity, const idVec3 &angularVelocity ) override;
	virtual void			AddForce( int body, const idVec3 &force, const idVec3 &torque ) override;
	virtual void			MoveTo( int body, const idVec3 &origin, const idMat3 &axis ) override;
	virtual void			SetAwake( int body, bool awake ) override;
	virtual void			SetFriction( int body, float friction ) override;
	virtual void			SetTimeScale( int body, float scale ) override;
	virtual void			GetState( int body, physicsBodyState_t &state ) const override;
	virtual int				AddAnchor( const idVec3 &origin, const idMat3 &axis ) override;
	virtual int				AddJoint( const physicsJoint_t &joint ) override;
	virtual void			RemoveJoint( int joint ) override;
	virtual void			SetJointFriction( int joint, float friction ) override;
	virtual void			SetJointMotor( int joint, bool enable, float speed ) override;
	virtual int				AddWheels( int body, const physicsWheel_t *wheels, int numWheels ) override;
	virtual void			RemoveWheels( int wheels ) override;
	virtual void			ControlWheel( int wheels, int index, const physicsWheelControl_t &control ) override;
	virtual void			GetWheelState( int wheels, int index, physicsWheelState_t &state ) const override;
	virtual void			Step( float seconds, const idVec3 &gravity ) override;
	virtual void			MoveCharacter( const physicsCharacter_t &character, physicsCharacterMove_t &move ) override;
	virtual int				GetNumCollisions( void ) const override { return (int)collisions.size(); }
	virtual const physicsCollision_t &GetCollision( int index ) const override { return collisions[index]; }

	// JPH::ContactListener
	virtual void			OnContactAdded( const JPH::Body &body1, const JPH::Body &body2, const JPH::ContactManifold &manifold, JPH::ContactSettings &settings ) override;
	virtual void			OnContactPersisted( const JPH::Body &body1, const JPH::Body &body2, const JPH::ContactManifold &manifold, JPH::ContactSettings &settings ) override;

	// JPH::GroupFilter
	virtual bool			CanCollide( const JPH::CollisionGroup &group1, const JPH::CollisionGroup &group2 ) const override;

	// JPH::SimShapeFilter
	virtual bool			ShouldCollide( const JPH::Body &body1, const JPH::Shape *shape1, const JPH::SubShapeID &id1,
										const JPH::Body &body2, const JPH::Shape *shape2, const JPH::SubShapeID &id2 ) const override;

private:
	JPH::PhysicsSystem *	physicsSystem;
	JPH::TempAllocator *	tempAllocator;
	JPH::JobSystem *		jobSystem;
	idLayerInterface		layerInterface;
	idLayerFilter			layerFilter;
	idLayerPairFilter		layerPairFilter;

	JPH::Array<bodyRecord_t> records;
	JPH::Array<int>			freeRecords;
	JPH::Array<jointRecord_t> joints;
	JPH::Array<int>			freeJoints;
	JPH::Array<wheelsRecord_t> wheelsRecords;
	JPH::Array<int>			freeWheels;
	JPH::Array<physicsCollision_t> collisions;
	JPH::Array<characterShape_t> characterShapes;
	int						characterMove;

	friend class idCharacterFilter;
	friend class idCharacterHits;
	friend class idBodyFilter;
	friend class idWheelTester;

	const bodyRecord_t &	Record( const JPH::Body &body ) const { return records[ (size_t)body.GetUserData() ]; }
	int						AllocRecord( const physicsBody_t &parms );
	bool					Create( int body, const JPH::BodyCreationSettings &settings );
	bool					JointPreventsCollision( int body1, int body2 ) const;
	void					UpdateJointFriction( float seconds );
	void					UpdateWheels( void );
	void					KeepInLevel( bodyRecord_t &record );
	void					SetupContact( const JPH::Body &body1, const JPH::Body &body2, float depth, JPH::ContactSettings &settings ) const;
	void					SetContact( contactInfo_t &c, const JPH::Body &other, const JPH::SubShapeID &otherShape, JPH::Vec3Arg normal, JPH::Vec3Arg point ) const;
	void					AddCollision( const JPH::Body &body, const JPH::Body &other, const JPH::SubShapeID &otherShape, JPH::Vec3Arg normal, JPH::Vec3Arg point, float impulse );
};

/*
================
Jolt_AllocPhysicsWorld
================
*/
idPhysicsWorld *Jolt_AllocPhysicsWorld( void ) {
	Jolt_Init();
	return new idPhysicsWorldLocal();
}

/*
================
Jolt_ShapeForTraceModel
================
*/
JPH::RefConst<JPH::Shape> Jolt_ShapeForTraceModel( const idTraceModel &trm, float enlarge ) {
	int i, j, k;
	JPH::Array<JPH::Vec3> points;

	if ( trm.type == TRM_POLYGON || trm.type == TRM_POLYGONVOLUME ) {
		// a polygon has no volume
		const idVec3 offset = trm.polys[0].normal * ( 0.5f + enlarge );
		for ( i = 0; i < trm.numVerts; i++ ) {
			points.push_back( ToJolt( trm.verts[i] + offset ) );
			points.push_back( ToJolt( trm.verts[i] - offset ) );
		}
	} else {
		for ( i = 0; i < trm.numVerts; i++ ) {
			// find the offset that moves the vertex by the same distance away from all of its polygons
			idMat3 m = mat3_zero;
			idVec3 sum = vec3_origin;
			for ( j = 0; j < trm.numPolys; j++ ) {
				const traceModelPoly_t &poly = trm.polys[j];
				for ( k = 0; k < poly.numEdges; k++ ) {
					const traceModelEdge_t &edge = trm.edges[ abs( poly.edges[k] ) ];
					if ( edge.v[0] == i || edge.v[1] == i ) {
						break;
					}
				}
				if ( k < poly.numEdges ) {
					const idVec3 &n = poly.normal;
					m[0] += n.x * n;
					m[1] += n.y * n;
					m[2] += n.z * n;
					sum += n;
				}
			}
			idVec3 offset = sum;
			if ( m.InverseSelf() ) {
				offset = m * sum;
			}
			// very sharp corners would go too far
			if ( offset.LengthSqr() > Square( 3.0f ) || offset.LengthSqr() < Square( 0.5f ) ) {
				offset.Normalize();
				offset *= 1.7f;
			}
			points.push_back( ToJolt( trm.verts[i] + offset * enlarge ) );
		}
	}

	// the hull doesn't get larger from the radius, it only makes the collision detection faster
	JPH::ConvexHullShapeSettings settings( points, 0.5f * UNITS_TO_METERS );
	settings.mHullTolerance = 1e-4f;
	JPH::Shape::ShapeResult result = settings.Create();
	if ( result.HasError() ) {
		return NULL;
	}
	return result.Get().GetPtr();
}

/*
================
idPhysicsWorldLocal::idPhysicsWorldLocal
================
*/
idPhysicsWorldLocal::idPhysicsWorldLocal( void ) {
	JPH::GroupFilter::SetEmbedded();		// never freed by Jolt
	characterMove = 0;

	tempAllocator = new JPH::TempAllocatorImplWithMallocFallback( 4 * 1024 * 1024 );
	jobSystem = new JPH::JobSystemSingleThreaded( JPH::cMaxPhysicsJobs );

	physicsSystem = new JPH::PhysicsSystem();
	physicsSystem->Init( MAX_BODIES, 1, MAX_BODY_PAIRS, MAX_BODY_CONTACTS, layerInterface, layerFilter, layerPairFilter );
	physicsSystem->SetContactListener( this );
	physicsSystem->SetSimShapeFilter( this );

	JPH::PhysicsSettings settings = physicsSystem->GetPhysicsSettings();
	settings.mPenetrationSlop = BODY_SINK * UNITS_TO_METERS;
	physicsSystem->SetPhysicsSettings( settings );
}

/*
================
idPhysicsWorldLocal::~idPhysicsWorldLocal
================
*/
idPhysicsWorldLocal::~idPhysicsWorldLocal( void ) {
	for ( size_t i = 0; i < records.size(); i++ ) {
		RemoveBody( (int)i );
	}
	delete physicsSystem;
	delete jobSystem;
	delete tempAllocator;
}

/*
================
idPhysicsWorldLocal::AddBody
================
*/
int idPhysicsWorldLocal::AddBody( const physicsBody_t &parms ) {
	bool moves = ( parms.mass > 0.0f );
	JPH::RefConst<JPH::Shape> shape;

	if ( parms.trm != NULL ) {
		JPH::Array<JPH::RefConst<JPH::Shape>> pieces;
		for ( int i = 0; i < parms.numTrms; i++ ) {
			JPH::RefConst<JPH::Shape> piece = Jolt_ShapeForTraceModel( parms.trm[i], moves ? BODY_ENLARGE : 0.0f );
			if ( piece != NULL ) {
				pieces.push_back( piece );
			}
		}
		shape = Jolt_CombineShapes( pieces );
	} else if ( parms.model != NULL && !moves ) {
		shape = parms.model->allMeshes;
	}
	if ( shape == NULL ) {
		return -1;
	}

	const int index = AllocRecord( parms );

	JPH::BodyCreationSettings settings;
	settings.SetShape( shape );
	settings.mPosition = ToJolt( parms.origin );
	settings.mRotation = ToJolt( vec3_origin, parms.axis ).GetQuaternion().Normalized();
	if ( moves ) {
		settings.mMotionType = JPH::EMotionType::Dynamic;
		settings.mObjectLayer = LAYER_MOVING;
		settings.mMotionQuality = JPH::EMotionQuality::LinearCast;		// fast bodies don't go through walls
		settings.mEnhancedInternalEdgeRemoval = true;
		settings.mLinearDamping = parms.linearDamping;
		settings.mAngularDamping = parms.angularDamping;
		settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
		settings.mMassPropertiesOverride.mMass = parms.mass;
		settings.mMassPropertiesOverride.mInertia = ToJolt( vec3_origin, parms.inertiaTensor * Square( UNITS_TO_METERS ) );
	} else {
		settings.mMotionType = JPH::EMotionType::Static;
		settings.mObjectLayer = parms.world ? LAYER_WORLD : LAYER_OTHER;
	}

	return Create( index, settings ) ? index : -1;
}

/*
================
idPhysicsWorldLocal::AddAnchor
================
*/
int idPhysicsWorldLocal::AddAnchor( const idVec3 &origin, const idMat3 &axis ) {
	physicsBody_t parms;

	memset( &parms, 0, sizeof( parms ) );
	parms.entityNum = parms.ownerNum = parms.teamNum = -1;
	const int index = AllocRecord( parms );

	JPH::BodyCreationSettings settings( new JPH::EmptyShape(), ToJolt( origin ), ToJolt( vec3_origin, axis ).GetQuaternion().Normalized(),
										JPH::EMotionType::Kinematic, LAYER_WORLD );
	return Create( index, settings ) ? index : -1;
}

/*
================
idPhysicsWorldLocal::AllocRecord
================
*/
int idPhysicsWorldLocal::AllocRecord( const physicsBody_t &parms ) {
	int index;

	if ( freeRecords.empty() ) {
		index = (int)records.size();
		records.push_back( bodyRecord_t() );
	} else {
		index = freeRecords.back();
		freeRecords.pop_back();
	}

	bodyRecord_t &record = records[index];
	record.body = NULL;
	record.parms = parms;
	record.parms.trm = NULL;
	record.parms.numTrms = 0;
	record.force = JPH::Vec3::sZero();
	record.torque = JPH::Vec3::sZero();
	record.timeScale = 1.0f;
	record.moveTo = false;
	record.joints.clear();
	record.wheels = -1;
	record.characterMove = 0;
	record.wasActive = false;
	return index;
}

/*
================
idPhysicsWorldLocal::Create
================
*/
bool idPhysicsWorldLocal::Create( int body, const JPH::BodyCreationSettings &settings ) {
	bodyRecord_t &record = records[body];

	record.body = physicsSystem->GetBodyInterfaceNoLock().CreateBody( settings );
	if ( record.body == NULL ) {
		freeRecords.push_back( body );
		return false;
	}
	record.body->SetUserData( (JPH::uint64)body );
	record.body->SetCollisionGroup( JPH::CollisionGroup( this, 0, (JPH::CollisionGroup::SubGroupID)body ) );
	physicsSystem->GetBodyInterfaceNoLock().AddBody( record.body->GetID(), JPH::EActivation::DontActivate );
	return true;
}

/*
================
idPhysicsWorldLocal::RemoveBody
================
*/
void idPhysicsWorldLocal::RemoveBody( int body ) {
	if ( records[body].body == NULL ) {
		return;
	}
	while ( !records[body].joints.empty() ) {
		RemoveJoint( records[body].joints.back() );
	}
	if ( records[body].wheels != -1 ) {
		RemoveWheels( records[body].wheels );
	}
	JPH::BodyInterface &bodies = physicsSystem->GetBodyInterfaceNoLock();
	JPH::BodyID id = records[body].body->GetID();
	bodies.RemoveBody( id );
	bodies.DestroyBody( id );
	records[body].body = NULL;
	freeRecords.push_back( body );
}

/*
================
idPhysicsWorldLocal::SetPosition
================
*/
void idPhysicsWorldLocal::SetPosition( int body, const idVec3 &origin, const idMat3 &axis ) {
	physicsSystem->GetBodyInterfaceNoLock().SetPositionAndRotation( records[body].body->GetID(), ToJolt( origin ),
																	ToJolt( vec3_origin, axis ).GetQuaternion().Normalized(), JPH::EActivation::DontActivate );
}

/*
================
idPhysicsWorldLocal::SetVelocity
================
*/
void idPhysicsWorldLocal::SetVelocity( int body, const idVec3 &linearVelocity, const idVec3 &angularVelocity ) {
	records[body].body->SetLinearVelocityClamped( ToJolt( linearVelocity * records[body].timeScale ) );
	records[body].body->SetAngularVelocityClamped( ToJoltDirection( angularVelocity * records[body].timeScale ) );
}

/*
================
idPhysicsWorldLocal::MoveTo
================
*/
void idPhysicsWorldLocal::MoveTo( int body, const idVec3 &origin, const idMat3 &axis ) {
	records[body].moveTo = true;
	records[body].targetPosition = ToJolt( origin );
	records[body].targetRotation = ToJolt( vec3_origin, axis ).GetQuaternion().Normalized();
}

/*
================
idPhysicsWorldLocal::SetFriction
================
*/
void idPhysicsWorldLocal::SetFriction( int body, float friction ) {
	records[body].parms.friction = friction;
}

/*
================
idPhysicsWorldLocal::SetTimeScale

  To have more time pass, everything becomes faster
================
*/
void idPhysicsWorldLocal::SetTimeScale( int body, float scale ) {
	bodyRecord_t &record = records[body];

	if ( scale <= 0.0f || scale == record.timeScale ) {
		return;
	}
	record.body->SetLinearVelocityClamped( record.body->GetLinearVelocity() * ( scale / record.timeScale ) );
	record.body->SetAngularVelocityClamped( record.body->GetAngularVelocity() * ( scale / record.timeScale ) );
	record.body->GetMotionProperties()->SetLinearDamping( record.parms.linearDamping * scale );
	record.body->GetMotionProperties()->SetAngularDamping( record.parms.angularDamping * scale );
	record.timeScale = scale;
}

/*
================
idPhysicsWorldLocal::AddForce
================
*/
void idPhysicsWorldLocal::AddForce( int body, const idVec3 &force, const idVec3 &torque ) {
	records[body].force += ToJolt( force );
	records[body].torque += ToJoltDirection( torque * Square( UNITS_TO_METERS ) );
}

/*
================
idPhysicsWorldLocal::SetAwake
================
*/
void idPhysicsWorldLocal::SetAwake( int body, bool awake ) {
	JPH::BodyInterface &bodies = physicsSystem->GetBodyInterfaceNoLock();
	if ( awake ) {
		bodies.ActivateBody( records[body].body->GetID() );
	} else {
		bodies.DeactivateBody( records[body].body->GetID() );
	}
}

/*
================
idPhysicsWorldLocal::GetState
================
*/
void idPhysicsWorldLocal::GetState( int body, physicsBodyState_t &state ) const {
	const JPH::Body *b = records[body].body;

	state.origin = FromJolt( JPH::Vec3( b->GetPosition() ) );
	state.axis = FromJoltAxis( JPH::Mat44::sRotation( b->GetRotation() ) );
	state.linearVelocity = FromJolt( b->GetLinearVelocity() ) / records[body].timeScale;
	state.angularVelocity = FromJoltDirection( b->GetAngularVelocity() ) / records[body].timeScale;
	state.awake = b->IsActive();
}

/*
================
idPhysicsWorldLocal::Step
================
*/
void idPhysicsWorldLocal::Step( float seconds, const idVec3 &gravity ) {
	int i, steps;

	collisions.clear();
	if ( seconds <= 0.0f ) {
		return;
	}
	seconds = Min( seconds, MAX_FRAME_SECONDS );
	steps = Max( 1, (int)idMath::Ceil( seconds / MAX_STEP_SECONDS - 0.05f ) );

	physicsSystem->SetGravity( ToJolt( gravity ) );
	UpdateWheels();

	for ( bodyRecord_t &record : records ) {
		if ( record.body != NULL && record.moveTo ) {
			record.body->MoveKinematic( record.targetPosition, record.targetRotation, seconds );
			physicsSystem->GetBodyInterfaceNoLock().ActivateBody( record.body->GetID() );
		}
	}

	for ( i = 0; i < steps; i++ ) {
		// Jolt forgets forces after each update
		for ( bodyRecord_t &record : records ) {
			record.wasActive = ( record.body != NULL && record.body->IsActive() && record.body->IsDynamic() );
			if ( !record.wasActive ) {
				continue;
			}
			const float scale = Square( record.timeScale );
			JPH::Vec3 force = record.force * scale;
			if ( record.parms.gravity == gravity && scale == 1.0f ) {
				record.body->GetMotionProperties()->SetGravityFactor( 1.0f );
			} else {
				record.body->GetMotionProperties()->SetGravityFactor( 0.0f );
				force += record.parms.mass * scale * ToJolt( record.parms.gravity );
			}
			record.body->AddForce( force );
			record.body->AddTorque( record.torque * scale );
			record.stepStart = record.body->GetCenterOfMassTransform();
		}
		JPH::EPhysicsUpdateError error = physicsSystem->Update( seconds / steps, 1, tempAllocator, jobSystem );
		if ( error != JPH::EPhysicsUpdateError::None ) {
			idLib::common->DWarning( "too many colliding bodies" );
		}
		UpdateJointFriction( seconds / steps );
		for ( bodyRecord_t &record : records ) {
			// bodies that just woke up were in their place already
			if ( record.body != NULL && record.wasActive ) {
				KeepInLevel( record );
			}
		}
	}

	for ( bodyRecord_t &record : records ) {
		record.force = JPH::Vec3::sZero();
		record.torque = JPH::Vec3::sZero();
		if ( record.moveTo ) {
			record.moveTo = false;
			if ( record.body != NULL ) {
				record.body->SetLinearVelocity( JPH::Vec3::sZero() );
				record.body->SetAngularVelocity( JPH::Vec3::sZero() );
			}
		}
	}
}

/*
================
JoltPlaneAxis

  returns axis[1], made perpendicular to axis[0]
================
*/
static JPH::Vec3 JoltPlaneAxis( const idMat3 &axis ) {
	idVec3 plane = axis[1] - ( axis[1] * axis[0] ) * axis[0];
	if ( plane.Normalize() < 1e-3f ) {
		idVec3 other;
		axis[0].NormalVectors( plane, other );
	}
	return ToJoltDirection( plane );
}

/*
================
JoltHalfAngle
================
*/
static float JoltHalfAngle( float degrees ) {
	return idMath::ClampFloat( 0.0f, JPH::JPH_PI, DEG2RAD( degrees ) );
}

/*
================
idPhysicsWorldLocal::AddJoint

  Jolt's limits are relative to the first body, so its bodies are the other way around
================
*/
int idPhysicsWorldLocal::AddJoint( const physicsJoint_t &parms ) {
	int index;
	JPH::Ref<JPH::TwoBodyConstraint> constraint;
	JPH::Body &body1 = ( parms.body2 != -1 ) ? *records[parms.body2].body : JPH::Body::sFixedToWorld;
	JPH::Body &body2 = *records[parms.body1].body;
	const JPH::Vec3 point1 = ToJolt( parms.anchor2 ) - body1.GetShape()->GetCenterOfMass();
	const JPH::Vec3 point2 = ToJolt( parms.anchor1 ) - body2.GetShape()->GetCenterOfMass();
	const JPH::Vec3 main1 = ToJoltDirection( parms.axis2[0] );
	const JPH::Vec3 main2 = ToJoltDirection( parms.axis1[0] );
	const JPH::Vec3 plane1 = JoltPlaneAxis( parms.axis2 );
	const JPH::Vec3 plane2 = JoltPlaneAxis( parms.axis1 );

	switch( parms.type ) {
		case PHYSICSJOINT_FIXED: {
			JPH::FixedConstraintSettings settings;
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPoint1 = point1;
			settings.mPoint2 = point2;
			settings.mAxisX1 = main1;
			settings.mAxisX2 = main2;
			settings.mAxisY1 = plane1;
			settings.mAxisY2 = plane2;
			constraint = settings.Create( body1, body2 );
			break;
		}
		case PHYSICSJOINT_BALL: {
			JPH::SwingTwistConstraintSettings settings;
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPosition1 = point1;
			settings.mPosition2 = point2;
			settings.mTwistAxis1 = main1;
			settings.mTwistAxis2 = main2;
			settings.mPlaneAxis1 = plane1;
			settings.mPlaneAxis2 = plane2;
			settings.mSwingType = parms.pyramid ? JPH::ESwingType::Pyramid : JPH::ESwingType::Cone;
			settings.mPlaneHalfConeAngle = JoltHalfAngle( parms.limit[0] );
			settings.mNormalHalfConeAngle = JoltHalfAngle( parms.limit[1] );
			settings.mTwistMinAngle = parms.noTwist ? 0.0f : -JPH::JPH_PI;
			settings.mTwistMaxAngle = parms.noTwist ? 0.0f : JPH::JPH_PI;
			constraint = settings.Create( body1, body2 );
			break;
		}
		case PHYSICSJOINT_HINGE: {
			JPH::HingeConstraintSettings settings;
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPoint1 = point1;
			settings.mPoint2 = point2;
			settings.mHingeAxis1 = main1;
			settings.mHingeAxis2 = main2;
			settings.mNormalAxis1 = plane1;
			settings.mNormalAxis2 = plane2;
			settings.mLimitsMax = Max( JoltHalfAngle( parms.limit[0] ), 0.001f );
			settings.mLimitsMin = -settings.mLimitsMax;
			constraint = settings.Create( body1, body2 );
			break;
		}
		case PHYSICSJOINT_SLIDER: {
			JPH::SliderConstraintSettings settings;
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPoint1 = point1;
			settings.mPoint2 = point2;
			settings.mSliderAxis1 = main1;
			settings.mSliderAxis2 = main2;
			settings.mNormalAxis1 = plane1;
			settings.mNormalAxis2 = plane2;
			constraint = settings.Create( body1, body2 );
			break;
		}
		case PHYSICSJOINT_DISTANCE: {
			JPH::DistanceConstraintSettings settings;
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPoint1 = point1;
			settings.mPoint2 = point2;
			settings.mMinDistance = parms.limit[0] * UNITS_TO_METERS;
			settings.mMaxDistance = Max( parms.limit[0], parms.limit[1] ) * UNITS_TO_METERS;
			constraint = settings.Create( body1, body2 );
			break;
		}
	}
	if ( constraint == NULL ) {
		return -1;
	}
	// the default isn't enough for long chains of joints
	constraint->SetNumVelocityStepsOverride( JOINT_VELOCITY_STEPS );
	constraint->SetNumPositionStepsOverride( JOINT_POSITION_STEPS );
	physicsSystem->AddConstraint( constraint );

	if ( freeJoints.empty() ) {
		index = (int)joints.size();
		joints.push_back( jointRecord_t() );
	} else {
		index = freeJoints.back();
		freeJoints.pop_back();
	}
	joints[index].constraint = constraint;
	joints[index].parms = parms;
	joints[index].friction = 0.0f;
	records[parms.body1].joints.push_back( index );
	if ( parms.body2 != -1 ) {
		records[parms.body2].joints.push_back( index );
	}
	return index;
}

/*
================
idPhysicsWorldLocal::RemoveJoint
================
*/
void idPhysicsWorldLocal::RemoveJoint( int joint ) {
	int i;

	if ( joints[joint].constraint == NULL ) {
		return;
	}
	for ( i = 0; i < 2; i++ ) {
		const int body = ( i == 0 ) ? joints[joint].parms.body1 : joints[joint].parms.body2;
		if ( body != -1 ) {
			JPH::Array<int> &list = records[body].joints;
			list.erase( std::find( list.begin(), list.end(), joint ) );
		}
	}
	physicsSystem->RemoveConstraint( joints[joint].constraint );
	joints[joint].constraint = NULL;
	freeJoints.push_back( joint );
}

/*
================
idPhysicsWorldLocal::SetJointFriction
================
*/
void idPhysicsWorldLocal::SetJointFriction( int joint, float friction ) {
	joints[joint].friction = friction;
}

/*
================
idPhysicsWorldLocal::SetJointMotor
================
*/
void idPhysicsWorldLocal::SetJointMotor( int joint, bool enable, float speed ) {
	if ( joints[joint].parms.type != PHYSICSJOINT_HINGE ) {
		return;
	}
	JPH::HingeConstraint *hinge = static_cast<JPH::HingeConstraint *>( joints[joint].constraint.GetPtr() );
	hinge->SetMotorState( enable ? JPH::EMotorState::Velocity : JPH::EMotorState::Off );
	hinge->SetTargetAngularVelocity( speed * records[ joints[joint].parms.body1 ].timeScale );
}

/*
================
idPhysicsWorldLocal::UpdateJointFriction

  uses the forces of the last step for the next one
================
*/
void idPhysicsWorldLocal::UpdateJointFriction( float seconds ) {
	for ( jointRecord_t &joint : joints ) {
		if ( joint.constraint == NULL || !records[joint.parms.body1].body->IsActive() ) {
			continue;
		}
		if ( joint.parms.type == PHYSICSJOINT_BALL ) {
			JPH::SwingTwistConstraint *ball = static_cast<JPH::SwingTwistConstraint *>( joint.constraint.GetPtr() );
			const float force = ball->GetTotalLambdaPosition().Length() * UNITS_TO_METERS;
			const float torque = joint.parms.noTwist ? ball->GetTotalLambdaTwist() : 0.0f;
			ball->SetMaxFrictionTorque( joint.friction * idMath::Sqrt( Square( force ) + Square( torque ) ) / seconds );
		} else if ( joint.parms.type == PHYSICSJOINT_HINGE ) {
			JPH::HingeConstraint *hinge = static_cast<JPH::HingeConstraint *>( joint.constraint.GetPtr() );
			const float force = hinge->GetTotalLambdaPosition().Length() * UNITS_TO_METERS;
			const float torque = hinge->GetTotalLambdaRotation().Length();
			hinge->SetMaxFrictionTorque( joint.friction * idMath::Sqrt( Square( force ) + Square( torque ) ) / seconds );
		}
	}
}

/*
================
idPhysicsWorldLocal::JointPreventsCollision
================
*/
bool idPhysicsWorldLocal::JointPreventsCollision( int body1, int body2 ) const {
	for ( int index : records[body1].joints ) {
		const physicsJoint_t &joint = joints[index].parms;
		if ( !joint.collide && ( joint.body1 == body2 || joint.body2 == body2 ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idPhysicsWorldLocal::CanCollide

  The same rules as in idClip::GetTraceClipModels
================
*/
bool idPhysicsWorldLocal::CanCollide( const JPH::CollisionGroup &group1, const JPH::CollisionGroup &group2 ) const {
	const physicsBody_t &a = records[ group1.GetSubGroupID() ].parms;
	const physicsBody_t &b = records[ group2.GetSubGroupID() ].parms;

	if ( a.entityNum == b.entityNum ) {
		if ( !a.selfCollision || !b.selfCollision || JointPreventsCollision( (int)group1.GetSubGroupID(), (int)group2.GetSubGroupID() ) ) {
			return false;
		}
	} else {
		if ( a.teamNum == b.teamNum || a.ownerNum == b.entityNum || b.ownerNum == a.entityNum ) {
			return false;
		}
		if ( a.ownerNum != -1 && a.ownerNum == b.ownerNum ) {
			return false;
		}
		if ( a.world || b.world ) {
			const int moving = (int)( a.world ? group2 : group1 ).GetSubGroupID();
			for ( int index : records[moving].joints ) {
				const physicsJoint_t &joint = joints[index].parms;
				if ( !joint.collide && joint.body1 == moving && ( joint.body2 == -1 || records[joint.body2].parms.entityNum == -1 ) ) {
					return false;		// attached to the level
				}
			}
		}
	}
	return ( a.mass > 0.0f && ( a.clipMask & b.contents ) ) || ( b.mass > 0.0f && ( b.clipMask & a.contents ) );
}

/*
================
idPhysicsWorldLocal::ShouldCollide

  Each part of a collision model has its own contents
================
*/
bool idPhysicsWorldLocal::ShouldCollide( const JPH::Body &body1, const JPH::Shape *shape1, const JPH::SubShapeID &id1,
										const JPH::Body &body2, const JPH::Shape *shape2, const JPH::SubShapeID &id2 ) const {
	if ( shape1->GetType() == JPH::EShapeType::Mesh ) {
		return ( (int)shape1->GetUserData() & Record( body2 ).parms.clipMask ) != 0;
	}
	if ( shape2->GetType() == JPH::EShapeType::Mesh ) {
		return ( (int)shape2->GetUserData() & Record( body1 ).parms.clipMask ) != 0;
	}
	return true;
}

/*
================
idPhysicsWorldLocal::SetupContact
================
*/
void idPhysicsWorldLocal::SetupContact( const JPH::Body &body1, const JPH::Body &body2, float depth, JPH::ContactSettings &settings ) const {
	const physicsBody_t &a = Record( body1 ).parms;
	const physicsBody_t &b = Record( body2 ).parms;

	if ( a.mass > 0.0f && b.mass > 0.0f ) {
		settings.mCombinedFriction = idMath::Sqrt( a.friction * b.friction );
		settings.mCombinedRestitution = Max( a.bouncyness, b.bouncyness );
	} else {
		const physicsBody_t &moving = ( a.mass > 0.0f ) ? a : b;
		settings.mCombinedFriction = moving.friction;
		settings.mCombinedRestitution = moving.bouncyness;

		const physicsBody_t &obstacle = ( a.mass > 0.0f ) ? b : a;
		if ( !obstacle.world && depth * METERS_TO_UNITS > MAX_OBSTACLE_DEPTH ) {
			settings.mIsSensor = true;
		}
	}
}

/*
================
idPhysicsWorldLocal::SetContact

  describes what was hit
================
*/
void idPhysicsWorldLocal::SetContact( contactInfo_t &c, const JPH::Body &other, const JPH::SubShapeID &otherShape, JPH::Vec3Arg normal, JPH::Vec3Arg point ) const {
	const physicsBody_t &parms = Record( other ).parms;

	memset( &c, 0, sizeof( c ) );
	c.type = CONTACT_TRMVERTEX;
	c.point = FromJolt( point );
	c.normal = FromJoltDirection( normal );
	c.dist = c.normal * c.point;
	c.entityNum = parms.entityNum;
	c.id = parms.id;
	c.contents = parms.contents;
	c.material = parms.material;

	if ( parms.model != NULL ) {
		JPH::SubShapeID remainder;
		const JPH::Shape *leaf = other.GetShape()->GetLeafShape( otherShape, remainder );
		if ( leaf != NULL && leaf->GetSubType() == JPH::EShapeSubType::Mesh ) {
			const cm_polygon_t *poly = parms.model->polygons[ static_cast<const JPH::MeshShape *>( leaf )->GetTriangleUserData( remainder ) ];
			c.contents = poly->contents;
			c.material = poly->material;
		}
	}
}

/*
================
idPhysicsWorldLocal::AddCollision
================
*/
void idPhysicsWorldLocal::AddCollision( const JPH::Body &body, const JPH::Body &other, const JPH::SubShapeID &otherShape, JPH::Vec3Arg normal, JPH::Vec3Arg point, float impulse ) {
	physicsCollision_t collision;
	const float timeScale = Record( body ).timeScale;

	collision.velocity = FromJolt( body.GetPointVelocity( point ) - other.GetPointVelocity( point ) ) / timeScale;
	collision.body = (int)body.GetUserData();
	collision.impulse = impulse * METERS_TO_UNITS / timeScale;
	collision.otherMoves = other.IsDynamic();

	SetContact( collision.c, other, otherShape, normal, point );
	collisions.push_back( collision );
}

/*
================
idPhysicsWorldLocal::OnContactAdded
================
*/
void idPhysicsWorldLocal::OnContactAdded( const JPH::Body &body1, const JPH::Body &body2, const JPH::ContactManifold &manifold, JPH::ContactSettings &settings ) {
	JPH::uint i;

	SetupContact( body1, body2, manifold.mPenetrationDepth, settings );
	if ( settings.mIsSensor ) {
		return;
	}

	JPH::Vec3 point = JPH::Vec3::sZero();
	for ( i = 0; i < manifold.mRelativeContactPointsOn2.size(); i++ ) {
		point += JPH::Vec3( manifold.GetWorldSpaceContactPointOn2( i ) );
	}
	point /= (float)Max( (int)manifold.mRelativeContactPointsOn2.size(), 1 );

	// the normal goes from the first to the second body
	float speed = ( body1.GetPointVelocity( point ) - body2.GetPointVelocity( point ) ).Dot( manifold.mWorldSpaceNormal );
	if ( speed * METERS_TO_UNITS < MIN_COLLISION_SPEED ) {
		return;
	}

	JPH::CollisionEstimationResult estimate;
	JPH::EstimateCollisionResponse( body1, body2, manifold, estimate, settings, physicsSystem->GetPhysicsSettings().mMinVelocityForRestitution );
	float impulse = 0.0f;
	for ( float contactImpulse : estimate.mContactImpulse ) {
		impulse += contactImpulse;
	}

	if ( body1.IsDynamic() ) {
		AddCollision( body1, body2, manifold.mSubShapeID2, -manifold.mWorldSpaceNormal, point, impulse );
	}
	if ( body2.IsDynamic() ) {
		AddCollision( body2, body1, manifold.mSubShapeID1, manifold.mWorldSpaceNormal, point, impulse );
	}
}

/*
================
idPhysicsWorldLocal::OnContactPersisted
================
*/
void idPhysicsWorldLocal::OnContactPersisted( const JPH::Body &body1, const JPH::Body &body2, const JPH::ContactManifold &manifold, JPH::ContactSettings &settings ) {
	SetupContact( body1, body2, manifold.mPenetrationDepth, settings );
}

/*
===============================================================================

	Wheels

===============================================================================
*/

/*
================
idWheelController::SolveLongitudinalAndLateralConstraints

  Jolt calls this several times in each step
================
*/
bool idWheelController::SolveLongitudinalAndLateralConstraints( float seconds ) {
	bool impulse = false;
	const JPH::Body *body = mConstraint.GetVehicleBody();
	const JPH::Vec3 up = body->GetRotation() * mConstraint.GetLocalUp();
	const float massPerWheel = 1.0f / ( body->GetMotionProperties()->GetInverseMass() * mConstraint.GetWheels().size() );

	for ( JPH::Wheel *w : mConstraint.GetWheels() ) {
		if ( !w->HasContact() ) {
			continue;
		}
		idWheel *wheel = static_cast<idWheel *>( w );
		const physicsWheelControl_t &control = wheel->control;
		const float maxImpulse = wheel->friction * wheel->GetSuspensionLambda();
		const float forceToImpulse = UNITS_TO_METERS * Square( timeScale ) * seconds;

		if ( control.brakeForce > 0.0f || control.motorForce > 0.0f ) {
			// Speed at the height of the center of mass. With the speed on the ground, the brakes would also stop the body
			// from turning back after it leaned forward
			JPH::RVec3 position = wheel->GetContactPosition();
			position += up * up.Dot( JPH::Vec3( body->GetCenterOfMassPosition() - position ) );
			const JPH::Vec3 velocity = body->GetPointVelocity( position ) - wheel->GetContactPointVelocity();
			const float speed = velocity.Dot( wheel->GetContactLongitudinal() );
			const float force = ( control.brakeForce > 0.0f ) ? control.brakeForce : control.motorForce;
			const float limit = Min( force * forceToImpulse, maxImpulse );
			float minimum = -limit;
			float maximum = limit;
			float wanted = 0.0f;
			if ( control.brakeForce <= 0.0f ) {
				wanted = control.motorSpeed * UNITS_TO_METERS * timeScale;
				// the motor never slows down, this is what the brakes are for
				if ( wanted >= 0.0f ) {
					minimum = 0.0f;
				} else {
					maximum = 0.0f;
				}
			}
			const float total = idMath::ClampFloat( minimum, maximum, wheel->GetLongitudinalLambda() + ( wanted - speed ) * massPerWheel );
			impulse |= wheel->SolveLongitudinalConstraintPart( mConstraint, total, total );
		}
		impulse |= wheel->SolveLateralConstraintPart( mConstraint, -maxImpulse, maxImpulse );
	}
	return impulse;
}

// for a wheel or something else that touches the same things as its body, but no other body of the same entity
class idBodyFilter final : public JPH::BodyFilter, public JPH::ShapeFilter {
public:
							idBodyFilter( const idPhysicsWorldLocal &world, const JPH::Body &moving ) : world( world ), moving( moving ) {}

	// JPH::BodyFilter
	virtual bool			ShouldCollide( const JPH::BodyID &id ) const override { return id != moving.GetID(); }
	virtual bool			ShouldCollideLocked( const JPH::Body &body ) const override {
								return world.Record( body ).parms.entityNum != world.Record( moving ).parms.entityNum &&
										world.CanCollide( moving.GetCollisionGroup(), body.GetCollisionGroup() );
							}

	// JPH::ShapeFilter
	virtual bool			ShouldCollide( const JPH::Shape *shape, const JPH::SubShapeID &id ) const override { return HasContents( shape ); }
	virtual bool			ShouldCollide( const JPH::Shape *part, const JPH::SubShapeID &partId,
										const JPH::Shape *shape, const JPH::SubShapeID &id ) const override { return HasContents( shape ); }

private:
	const idPhysicsWorldLocal &world;
	const JPH::Body &		moving;

	bool					HasContents( const JPH::Shape *shape ) const {
								return shape->GetType() != JPH::EShapeType::Mesh || ( (int)shape->GetUserData() & world.Record( moving ).parms.clipMask ) != 0;
							}
};

// keeps the first thing that a wheel can stand on
class idWheelCollector final : public JPH::CastShapeCollector {
public:
							idWheelCollector( JPH::Vec3Arg direction ) : direction( direction ), found( false ) {}

	virtual void			AddHit( const JPH::ShapeCastResult &hit ) override {
								if ( hit.GetEarlyOutFraction() < GetEarlyOutFraction() && hit.mPenetrationAxis.Normalized().Dot( direction ) >= WHEEL_MIN_UP ) {
									UpdateEarlyOutFraction( hit.GetEarlyOutFraction() );
									result = hit;
									found = true;
								}
							}

	JPH::Vec3				direction;		// of the cast
	JPH::ShapeCastResult	result;
	bool					found;
};

/*
================
idPhysicsWorldLocal::KeepInLevel

  Something thin, like a piece of glass, can turn around an edge that touches the floor so fast that most of it is
  below the floor after a single step. Polygons only stop what is in front of them, so it would fall out of the level
================
*/
void idPhysicsWorldLocal::KeepInLevel( bodyRecord_t &record ) {
	const float DISTANCE = 0.25f * UNITS_TO_METERS;
	JPH::Body &body = *record.body;
	const JPH::Shape *shape = body.GetShape();
	const JPH::CompoundShape *compound = ( shape->GetType() == JPH::EShapeType::Compound ) ? static_cast<const JPH::CompoundShape *>( shape ) : NULL;
	const JPH::uint numPieces = ( compound != NULL ) ? compound->GetNumSubShapes() : 1;

	for ( JPH::uint i = 0; i < numPieces; i++ ) {
		// the center of a convex piece is always inside of it, so nothing can get from one side of it to the other
		const JPH::Vec3 center = ( compound != NULL ) ? compound->GetSubShape( i ).GetPositionCOM() : JPH::Vec3::sZero();
		const JPH::Vec3 start = record.stepStart * center;
		const JPH::Vec3 end = JPH::Mat44( body.GetCenterOfMassTransform() ) * center;
		if ( ( end - start ).LengthSq() < 1e-8f ) {
			continue;
		}

		const JPH::RRayCast ray( JPH::RVec3( start ), end - start );
		JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> collector;
		idBodyFilter filter( *this, body );
		physicsSystem->GetNarrowPhaseQueryNoLock().CastRay( ray, JPH::RayCastSettings(), collector, JPH::BroadPhaseLayerFilter(),
															JPH::SpecifiedObjectLayerFilter( LAYER_WORLD ), filter, filter );
		if ( !collector.HadHit() ) {
			continue;
		}

		const JPH::Body *level = physicsSystem->GetBodyLockInterfaceNoLock().TryGetBody( collector.mHit.mBodyID );
		const JPH::RVec3 point = ray.GetPointOnRay( collector.mHit.mFraction );
		const JPH::Vec3 normal = level->GetWorldSpaceSurfaceNormal( collector.mHit.mSubShapeID2, point );
		const float depth = JPH::Vec3( point - JPH::RVec3( end ) ).Dot( normal );
		physicsSystem->GetBodyInterfaceNoLock().SetPosition( body.GetID(), body.GetPosition() + ( depth + DISTANCE ) * normal, JPH::EActivation::DontActivate );
		const float speed = body.GetLinearVelocity().Dot( normal );
		if ( speed < 0.0f ) {
			body.SetLinearVelocity( body.GetLinearVelocity() - speed * normal );
		}
	}
}

/*
================
idWheelTester::Collide
================
*/
bool idWheelTester::Collide( JPH::PhysicsSystem &physicsSystem, const JPH::VehicleConstraint &vehicle, JPH::uint wheelIndex, JPH::RVec3Arg origin, JPH::Vec3Arg direction,
							const JPH::BodyID &vehicleBody, JPH::Body *&body, JPH::SubShapeID &subShape, JPH::RVec3 &position, JPH::Vec3 &normal, float &length ) const {
	const JPH::WheelSettings *wheel = vehicle.GetWheel( wheelIndex )->GetSettings();

	// Jolt's cylinders stand on their end, along the y axis
	JPH::RMat44 start = vehicle.GetWheelWorldTransform( wheelIndex, JPH::Vec3::sAxisY(), JPH::Vec3::sAxisX() );
	start.SetTranslation( origin );
	const JPH::Vec3 axle = start.GetAxisY();

	const float halfWidth = 0.5f * wheel->mWidth;
	JPH::CylinderShape cylinder( halfWidth, wheel->mRadius, 0.1f * Min( halfWidth, wheel->mRadius ) );
	cylinder.SetEmbedded();

	JPH::ShapeCastSettings settings;
	settings.mUseShrunkenShapeAndConvexRadius = true;
	settings.mReturnDeepestPoint = true;

	idBodyFilter filter( world, *vehicle.GetVehicleBody() );
	idWheelCollector collector( direction );
	const JPH::RShapeCast cast( &cylinder, JPH::Vec3::sOne(), start, direction * wheel->mSuspensionMaxLength );
	physicsSystem.GetNarrowPhaseQueryNoLock().CastShape( cast, settings, origin, collector, JPH::BroadPhaseLayerFilter(), JPH::ObjectLayerFilter(), filter, filter );
	if ( !collector.found ) {
		return false;
	}

	const JPH::ShapeCastResult &hit = collector.result;
	body = physicsSystem.GetBodyLockInterfaceNoLock().TryGetBody( hit.mBodyID2 );
	subShape = hit.mSubShapeID2;
	length = wheel->mSuspensionMaxLength * hit.mFraction;
	position = origin + hit.mContactPointOn2;
	normal = -hit.mPenetrationAxis.Normalized();

	// the normal of a cast isn't exact, which would pull the wheel to a side
	const JPH::Vec3 surface = body->GetWorldSpaceSurfaceNormal( subShape, position );
	if ( surface.Dot( normal ) > 0.99f ) {
		normal = surface;
	}
	// On flat ground, the point can be anywhere along the width of the wheel
	const JPH::RVec3 center = origin + direction * length;
	if ( idMath::Fabs( normal.Dot( axle ) ) < 0.1f ) {
		position -= axle * JPH::Vec3( position - center ).Dot( axle );
	}
	return true;
}

/*
================
idPhysicsWorldLocal::AddWheels
================
*/
int idPhysicsWorldLocal::AddWheels( int body, const physicsWheel_t *wheels, int numWheels ) {
	int i, index;
	JPH::VehicleConstraintSettings settings;

	if ( numWheels <= 0 || records[body].wheels != -1 ) {
		return -1;
	}

	settings.mUp = ToJoltDirection( wheels[0].axis[2] );
	settings.mForward = ToJoltDirection( wheels[0].axis[0] );
	settings.mController = new idWheelControllerSettings();
	for ( i = 0; i < numWheels; i++ ) {
		const physicsWheel_t &wheel = wheels[i];
		// the suspension starts higher than the wheel can go, or Jolt wouldn't notice that it reached the top
		const float extra = 0.5f * wheel.radius;
		JPH::WheelSettings *w = new JPH::WheelSettings();
		w->mPosition = ToJolt( wheel.origin + extra * wheel.axis[2] );
		w->mSuspensionDirection = -ToJoltDirection( wheel.axis[2] );
		w->mSteeringAxis = ToJoltDirection( wheel.axis[2] );
		w->mWheelUp = ToJoltDirection( wheel.axis[2] );
		w->mWheelForward = ToJoltDirection( wheel.axis[0] );
		w->mSuspensionMinLength = extra * UNITS_TO_METERS;
		w->mSuspensionMaxLength = ( extra + wheel.travel ) * UNITS_TO_METERS;
		w->mSuspensionSpring = JPH::SpringSettings( JPH::ESpringMode::StiffnessAndDamping, wheel.stiffness, wheel.damping );
		w->mRadius = wheel.radius * UNITS_TO_METERS;
		w->mWidth = wheel.width * UNITS_TO_METERS;
		settings.mWheels.push_back( w );
	}

	JPH::Ref<JPH::VehicleConstraint> constraint = new JPH::VehicleConstraint( *records[body].body, settings );
	constraint->SetVehicleCollisionTester( new idWheelTester( *this ) );
	for ( i = 0; i < numWheels; i++ ) {
		static_cast<idWheel *>( constraint->GetWheel( i ) )->friction = wheels[i].friction;
		static_cast<idWheel *>( constraint->GetWheel( i ) )->stiffness = wheels[i].stiffness;
		static_cast<idWheel *>( constraint->GetWheel( i ) )->damping = wheels[i].damping;
	}
	physicsSystem->AddConstraint( constraint );
	physicsSystem->AddStepListener( constraint );

	if ( freeWheels.empty() ) {
		index = (int)wheelsRecords.size();
		wheelsRecords.push_back( wheelsRecord_t() );
	} else {
		index = freeWheels.back();
		freeWheels.pop_back();
	}
	wheelsRecords[index].constraint = constraint;
	wheelsRecords[index].body = body;
	records[body].wheels = index;
	return index;
}

/*
================
idPhysicsWorldLocal::RemoveWheels
================
*/
void idPhysicsWorldLocal::RemoveWheels( int wheels ) {
	wheelsRecord_t &record = wheelsRecords[wheels];

	if ( record.constraint == NULL ) {
		return;
	}
	physicsSystem->RemoveStepListener( record.constraint );
	physicsSystem->RemoveConstraint( record.constraint );
	records[record.body].wheels = -1;
	record.constraint = NULL;
	freeWheels.push_back( wheels );
}

/*
================
idPhysicsWorldLocal::ControlWheel
================
*/
void idPhysicsWorldLocal::ControlWheel( int wheels, int index, const physicsWheelControl_t &control ) {
	idWheel *wheel = static_cast<idWheel *>( wheelsRecords[wheels].constraint->GetWheel( index ) );
	wheel->control = control;
	wheel->SetSteerAngle( DEG2RAD( control.steerAngle ) );
}

/*
================
idPhysicsWorldLocal::GetWheelState
================
*/
void idPhysicsWorldLocal::GetWheelState( int wheels, int index, physicsWheelState_t &state ) const {
	const JPH::Wheel *wheel = wheelsRecords[wheels].constraint->GetWheel( index );

	state.travel = Max( 0.0f, wheel->GetSuspensionLength() - wheel->GetSettings()->mSuspensionMinLength ) * METERS_TO_UNITS;
	state.onGround = wheel->HasContact();
	state.point = state.onGround ? FromJolt( JPH::Vec3( wheel->GetContactPosition() ) ) : vec3_origin;
	state.normal = state.onGround ? FromJoltDirection( wheel->GetContactNormal() ) : vec3_origin;
}

/*
================
idPhysicsWorldLocal::UpdateWheels

  if the time of a body passes faster, its springs have to be stronger
================
*/
void idPhysicsWorldLocal::UpdateWheels( void ) {
	for ( wheelsRecord_t &record : wheelsRecords ) {
		if ( record.constraint == NULL ) {
			continue;
		}
		const float timeScale = records[record.body].timeScale;
		idWheelController *controller = static_cast<idWheelController *>( record.constraint->GetController() );
		if ( controller->timeScale == timeScale ) {
			continue;
		}
		controller->timeScale = timeScale;
		for ( JPH::Wheel *w : record.constraint->GetWheels() ) {
			const idWheel *wheel = static_cast<const idWheel *>( w );
			JPH::SpringSettings &spring = const_cast<JPH::WheelSettings *>( w->GetSettings() )->mSuspensionSpring;	// it is only used by this wheel
			spring.mStiffness = wheel->stiffness * Square( timeScale );
			spring.mDamping = wheel->damping * timeScale;
		}
	}
}

/*
===============================================================================

	Characters

===============================================================================
*/

// only the level and the bodies of this move, and only parts of them with the right contents
class idCharacterFilter final : public JPH::BodyFilter, public JPH::ShapeFilter {
public:
							idCharacterFilter( const idPhysicsWorldLocal &world, int clipMask ) : world( world ), clipMask( clipMask ) {}

	// JPH::BodyFilter
	virtual bool			ShouldCollide( const JPH::BodyID &id ) const override { return true; }
	virtual bool			ShouldCollideLocked( const JPH::Body &body ) const override {
								const bodyRecord_t &record = world.Record( body );
								return record.parms.world || record.characterMove == world.characterMove;
							}

	// JPH::ShapeFilter
	virtual bool			ShouldCollide( const JPH::Shape *shape, const JPH::SubShapeID &id ) const override { return HasContents( shape ); }
	virtual bool			ShouldCollide( const JPH::Shape *character, const JPH::SubShapeID &characterId,
										const JPH::Shape *shape, const JPH::SubShapeID &id ) const override { return HasContents( shape ); }

private:
	const idPhysicsWorldLocal &world;
	int						clipMask;

	bool					HasContents( const JPH::Shape *shape ) const {
								return shape->GetType() != JPH::EShapeType::Mesh || ( (int)shape->GetUserData() & clipMask ) != 0;
							}
};

// remembers what the character collided with
class idCharacterHits final : public JPH::CharacterContactListener {
public:
							idCharacterHits( const idPhysicsWorldLocal &world, physicsCharacterMove_t &move ) : world( world ), move( move ) {}

	virtual void			OnContactAdded( const JPH::CharacterVirtual *character, const JPH::CharacterContact &contact, JPH::CharacterContactSettings &settings ) override {
								AddHit( character, contact );
								settings.mCanReceiveImpulses = false;
							}
	virtual void			OnContactPersisted( const JPH::CharacterVirtual *character, const JPH::CharacterContact &contact, JPH::CharacterContactSettings &settings ) override {
								AddHit( character, contact );
								settings.mCanReceiveImpulses = false;
							}

private:
	const idPhysicsWorldLocal &world;
	physicsCharacterMove_t &move;

	void					AddHit( const JPH::CharacterVirtual *character, const JPH::CharacterContact &contact );
};

/*
================
idCharacterHits::AddHit
================
*/
void idCharacterHits::AddHit( const JPH::CharacterVirtual *character, const JPH::CharacterContact &contact ) {
	contactInfo_t c;

	const JPH::Body *body = world.physicsSystem->GetBodyLockInterfaceNoLock().TryGetBody( contact.mBodyB );
	if ( body == NULL ) {
		return;
	}
	// Where two edges meet, the contact normal can be anything between the surfaces. The one that is in the way counts, or
	// walking onto a ramp would be as slow as walking into a curb
	const bool useSurface = contact.mSurfaceNormal.Dot( character->GetLinearVelocity() ) < -1.0e-3f;
	world.SetContact( c, *body, contact.mSubShapeIDB, useSurface ? contact.mSurfaceNormal : contact.mContactNormal, JPH::Vec3( contact.mPosition ) );

	// the triangles of a flat surface count once
	for ( int i = 0; i < move.numHits; i++ ) {
		if ( move.hits[i].entityNum == c.entityNum && move.hits[i].id == c.id && move.hits[i].normal * c.normal > 0.999f ) {
			return;
		}
	}
	if ( move.numHits < MAX_CHARACTER_HITS ) {
		move.hits[move.numHits++] = c;
	}
}

/*
================
idPhysicsWorldLocal::MoveCharacter
================
*/
void idPhysicsWorldLocal::MoveCharacter( const physicsCharacter_t &parms, physicsCharacterMove_t &move ) {
	int i;
	JPH::RefConst<JPH::Shape> shape;

	memset( &move, 0, sizeof( move ) );
	move.origin = parms.origin;
	if ( parms.seconds <= 0.0f ) {
		return;
	}

	for ( const characterShape_t &entry : characterShapes ) {
		if ( entry.trm == parms.trm ) {
			shape = entry.shape;
			break;
		}
	}
	if ( shape == NULL ) {
		shape = Jolt_ShapeForTraceModel( *parms.trm, 0.0f );
		if ( shape == NULL ) {
			return;
		}
		characterShape_t entry;
		entry.trm = parms.trm;
		entry.shape = shape;
		characterShapes.push_back( entry );
	}

	characterMove++;
	for ( i = 0; i < parms.numBodies; i++ ) {
		records[ parms.bodies[i] ].characterMove = characterMove;
	}

	const float seconds = parms.seconds;
	const JPH::Vec3 up = ToJoltDirection( parms.up );
	const float padding = CHARACTER_PADDING * UNITS_TO_METERS;

	JPH::Ref<JPH::CharacterVirtualSettings> settings = new JPH::CharacterVirtualSettings();
	settings->mShape = shape;
	settings->mUp = up;
	settings->mMass = 0.0f;
	settings->mMaxStrength = 0.0f;
	settings->mCharacterPadding = padding;
	settings->mPenetrationRecoverySpeed = 0.5f;
	settings->mBackFaceMode = JPH::EBackFaceMode::IgnoreBackFaces;
	settings->mEnhancedInternalEdgeRemoval = true;
	// the game decides what is too steep to walk on
	settings->mMaxSlopeAngle = JPH::JPH_PI;

	const JPH::Quat rotation = ToJolt( vec3_origin, parms.axis ).GetQuaternion().Normalized();
	// Jolt lifts the shape by the padding, but the origin of the engine's characters is at the bottom of the shape
	settings->mShapeOffset = rotation.Conjugated() * ( -padding * up );

	const JPH::Vec3 start = ToJolt( parms.origin );
	const JPH::Vec3 velocity = ToJolt( parms.velocity );
	JPH::Ref<JPH::CharacterVirtual> character = new JPH::CharacterVirtual( settings, start, rotation, physicsSystem );

	const JPH::BroadPhaseLayerFilter broadPhaseFilter;
	const JPH::ObjectLayerFilter objectFilter;
	const idCharacterFilter filter( *this, parms.clipMask );
	idCharacterHits hits( *this, move );

	character->SetListener( &hits );
	character->SetLinearVelocity( velocity );
	character->Update( seconds, JPH::Vec3::sZero(), broadPhaseFilter, objectFilter, filter, filter, *tempAllocator );

	// what follows is like CharacterVirtual::ExtendedUpdate, but it isn't necessary to stand on something first
	character->SetListener( NULL );
	character->SetMaxSlopeAngle( idMath::ACos( parms.minFloorCosine ) );

	if ( parms.stepUp > 0.0f ) {
		JPH::Vec3 wanted = velocity * seconds;
		wanted -= wanted.Dot( up ) * up;
		const float wantedLength = wanted.Length();
		if ( wantedLength > 0.0f ) {
			JPH::Vec3 forward = wanted / wantedLength;
			const float length = Max( 0.0f, JPH::Vec3( character->GetPosition() - start ).Dot( forward ) );
			if ( length + 1.0e-5f < wantedLength ) {
				// step in the direction of the wall that is most in the way
				JPH::Vec3 direction = forward;
				float best = 0.25f;
				for ( i = 0; i < move.numHits; i++ ) {
					const JPH::Vec3 normal = ToJoltDirection( move.hits[i].normal );
					if ( normal.Dot( up ) >= parms.minFloorCosine ) {
						continue;
					}
					JPH::Vec3 test = normal.Dot( up ) * up - normal;
					if ( test.LengthSq() > 1.0e-6f ) {
						test = test.Normalized();
						if ( test.Dot( forward ) > best ) {
							best = test.Dot( forward );
							direction = test;
						}
					}
				}
				// what is left of the way in that direction
				float rest = ( wanted - JPH::Vec3( character->GetPosition() - start ) ).Dot( direction );
				// at high update rates this can be shorter than the gap that is kept to the wall. If the character only reached
				// the edge of the step, it would slide off or be thrown up by it
				rest = Max( rest, 2.5f * padding );
				const JPH::Vec3 before = JPH::Vec3( character->GetPosition() );
				const float test = Max( CHARACTER_STEP_FORWARD * UNITS_TO_METERS, wantedLength );
				if ( character->WalkStairs( seconds, up * ( parms.stepUp * UNITS_TO_METERS ), direction * rest, direction * test,
											JPH::Vec3::sZero(), broadPhaseFilter, objectFilter, filter, filter, *tempAllocator ) ) {
					// it can end a bit above the step
					character->StickToFloor( up * ( -4.0f * padding ), broadPhaseFilter, objectFilter, filter, filter, *tempAllocator );
					move.steppedUp = true;
					move.stepHeight = JPH::Vec3( character->GetPosition() - before ).Dot( up ) * METERS_TO_UNITS;
				}
			}
		}
	}

	move.origin = FromJolt( JPH::Vec3( character->GetPosition() ) );
}
