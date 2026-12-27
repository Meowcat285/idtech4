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

	Trace model vs. polygonal model collision detection with Jolt.

===============================================================================
*/

#include "cm/Jolt_local.h"
#include "cm/CollisionModel_jolt.h"

// Added to CM_CLIP_EPSILON where a movement stops. Without it, rounding could leave a trace
// model slightly closer than CM_CLIP_EPSILON to a floor, and it would then collide with the
// edges between the floor's polygons
const float STOP_EPSILON			= 0.01f;
// a movement that goes towards a surface by less than this fraction of its length is parallel to it
const float PARALLEL_EPSILON		= 1e-4f;
// Things that are farther than this inside of something can leave it in any direction
const float MAX_PENETRATION			= 1.0f;
// a position is only solid if something overlaps by more than this
const float CONTENTS_EPSILON		= 0.01f;
// rays have a thickness, so that they can't slip through between two triangles
const float RAY_RADIUS				= 0.02f;
// rotations are done in steps that move no point farther than this
const float MAX_ROTATION_STEP		= 4.0f;
const float MIN_ROTATION_STEP		= 0.02f;
const float RECEDING_ROTATION_STEP	= 0.25f;

// In meters. With Jolt's default the normals of large trace models can be off by a degree
const float COLLISION_TOLERANCE		= 1e-5f;

const int	MAX_NEAR_POINTS			= 256;
const int	TRM_POLYGON_BITS		= 7;		// has to hold MAX_TRACEMODEL_POLYS
const int	MAX_TRM_TRIANGLES		= MAX_TRACEMODEL_EDGES * 2;		// no edge is in more than two polygons

/*
===============================================================================

	idTrmShape

	The trace model that a query moves. Unlike Jolt's own convex hull this needs no
	preparation, so queries can create it on the stack.

===============================================================================
*/

class idTrmShape final : public JPH::ConvexShape {
public:
							// a single point if trm is NULL. The radius is added around the trace model, in units
							idTrmShape( const idTraceModel *trm, float radius );

							// transform for Jolt if the trace model's origin is there
	JPH::Mat44				GetTransform( const idVec3 &origin, const idMat3 &axis ) const {
								return ToJolt( origin + center * axis, axis );
							}

	virtual JPH::AABox		GetLocalBounds( void ) const override { return bounds; }
	virtual float			GetInnerRadius( void ) const override { return radius; }
	virtual JPH::MassProperties GetMassProperties( void ) const override { return JPH::MassProperties(); }
	virtual JPH::Vec3		GetSurfaceNormal( const JPH::SubShapeID &id, JPH::Vec3Arg position ) const override { return position.NormalizedOr( JPH::Vec3::sAxisZ() ); }
	virtual void			GetSupportingFace( const JPH::SubShapeID &id, JPH::Vec3Arg direction, JPH::Vec3Arg scale, JPH::Mat44Arg transform, SupportingFace &face ) const override;
	virtual const Support *	GetSupportFunction( ESupportMode mode, SupportBuffer &buffer, JPH::Vec3Arg scale ) const override;
	virtual void			CollideSoftBodyVertices( JPH::Mat44Arg transform, JPH::Vec3Arg scale, const JPH::CollideSoftBodyVertexIterator &vertices, JPH::uint numVertices, int index ) const override {}
	virtual Stats			GetStats( void ) const override { return Stats( sizeof( *this ), 0 ); }
	virtual float			GetVolume( void ) const override { return 0.0f; }

private:
	const idTraceModel *	trm;
	idVec3					center;			// Jolt wants the origin of a shape to be inside of it
	float					radius;
	JPH::AABox				bounds;
	int						numVerts;
	JPH::Vec3				verts[MAX_TRACEMODEL_VERTS];

	class idTrmSupport final : public Support {
	public:
							idTrmSupport( const idTrmShape *shape, bool includeRadius ) {
								this->shape = shape;
								this->includeRadius = includeRadius;
							}
		virtual JPH::Vec3	GetSupport( JPH::Vec3Arg direction ) const override;
		virtual float		GetConvexRadius( void ) const override { return includeRadius ? 0.0f : shape->radius; }
	private:
		const idTrmShape *	shape;
		bool				includeRadius;
	};
};

/*
================
idTrmShape::idTrmShape
================
*/
idTrmShape::idTrmShape( const idTraceModel *trm, float radius ) : JPH::ConvexShape( JPH::EShapeSubType::UserConvex1 ) {
	int i;

	SetEmbedded();		// never freed by Jolt

	this->trm = trm;
	this->radius = radius * UNITS_TO_METERS;
	if ( trm != NULL && trm->numVerts > 0 ) {
		center = trm->bounds.GetCenter();
		numVerts = trm->numVerts;
		for ( i = 0; i < numVerts; i++ ) {
			verts[i] = ToJolt( trm->verts[i] - center );
			bounds.Encapsulate( verts[i] );
		}
	} else {
		this->trm = NULL;
		center.Zero();
		numVerts = 1;
		verts[0] = JPH::Vec3::sZero();
		bounds.Encapsulate( verts[0] );
	}
	bounds.ExpandBy( JPH::Vec3::sReplicate( this->radius ) );
}

/*
================
idTrmShape::idTrmSupport::GetSupport
================
*/
JPH::Vec3 idTrmShape::idTrmSupport::GetSupport( JPH::Vec3Arg direction ) const {
	int i, best = 0;
	float d, bestDist = shape->verts[0].Dot( direction );

	for ( i = 1; i < shape->numVerts; i++ ) {
		d = shape->verts[i].Dot( direction );
		if ( d > bestDist ) {
			bestDist = d;
			best = i;
		}
	}
	if ( includeRadius && shape->radius > 0.0f ) {
		return shape->verts[best] + shape->radius * direction.NormalizedOr( JPH::Vec3::sZero() );
	}
	return shape->verts[best];
}

/*
================
idTrmShape::GetSupportFunction
================
*/
const JPH::ConvexShape::Support *idTrmShape::GetSupportFunction( ESupportMode mode, SupportBuffer &buffer, JPH::Vec3Arg scale ) const {
	static_assert( sizeof( idTrmSupport ) <= sizeof( SupportBuffer ), "buffer too small" );
	return ::new ( &buffer ) idTrmSupport( this, mode == ESupportMode::IncludeConvexRadius );
}

/*
================
idTrmShape::GetSupportingFace

  the polygon that faces the most against the direction
================
*/
void idTrmShape::GetSupportingFace( const JPH::SubShapeID &id, JPH::Vec3Arg direction, JPH::Vec3Arg scale, JPH::Mat44Arg transform, SupportingFace &face ) const {
	int i, best;
	float d, bestDot;
	idVec3 dir;

	if ( trm == NULL || trm->numPolys == 0 ) {
		return;
	}

	dir = FromJoltDirection( direction );
	best = 0;
	bestDot = idMath::INFINITY;
	for ( i = 0; i < trm->numPolys; i++ ) {
		d = trm->polys[i].normal * dir;
		if ( d < bestDot ) {
			bestDot = d;
			best = i;
		}
	}

	const traceModelPoly_t &poly = trm->polys[best];
	JPH::Vec3 offset = this->radius * ToJoltDirection( poly.normal );
	for ( i = 0; i < poly.numEdges; i++ ) {
		int edgeNum = poly.edges[i];
		face.push_back( transform * ( verts[ trm->edges[ abs( edgeNum ) ].v[ edgeNum < 0 ] ] + offset ) );
	}
}

/*
===============================================================================

	Targets

===============================================================================
*/

typedef struct trmTriangle_s {
	JPH::Vec3				v[3];
	JPH::uint8				activeEdges;
	int						polyNum;
} trmTriangle_t;

/*
================
TrianglesForTrm

  Jolt collides with the single polygons of the other trace model, not with its volume, so that
  something that is stuck in it can get out
================
*/
static int TrianglesForTrm( const idTraceModel *trm, trmTriangle_t *triangles ) {
	int i, j, num = 0;
	idVec3 v[MAX_TRACEMODEL_POLYEDGES];

	for ( i = 0; i < trm->numPolys; i++ ) {
		const traceModelPoly_t &poly = trm->polys[i];
		for ( j = 0; j < poly.numEdges; j++ ) {
			int edgeNum = poly.edges[j];
			v[j] = trm->verts[ trm->edges[ abs( edgeNum ) ].v[ edgeNum < 0 ] ];
		}
		for ( j = 1; j < poly.numEdges - 1; j++ ) {
			trmTriangle_t &tri = triangles[num++];
			// only the edges of the polygon, not the ones between its triangles
			bool first = ( j == 1 );
			bool last = ( j == poly.numEdges - 2 );
			tri.polyNum = i;
			tri.v[0] = ToJolt( v[0] );
			// Jolt wants the front to be counterclockwise
			if ( ( v[j] - v[0] ).Cross( v[j+1] - v[0] ) * poly.normal >= 0.0f ) {
				tri.v[1] = ToJolt( v[j] );
				tri.v[2] = ToJolt( v[j+1] );
				tri.activeEdges = ( first ? 1 : 0 ) | 2 | ( last ? 4 : 0 );
			} else {
				tri.v[1] = ToJolt( v[j+1] );
				tri.v[2] = ToJolt( v[j] );
				tri.activeEdges = ( last ? 1 : 0 ) | 2 | ( first ? 4 : 0 );
			}
		}
	}
	return num;
}

typedef struct surface_s {
	idVec3					normal;			// in world space
	float					dist;
	int						contents;
	const idMaterial *		material;
} surface_t;

/*
================
idTargetCollector

  Knows which part of the target Jolt is working on, for looking up the polygons that were hit
================
*/
class idTargetCollector {
public:
	void					SetTarget( const joltTarget_t &target ) {
								this->target = &target;
								mesh = NULL;
							}
	void					SetMesh( const JPH::MeshShape *mesh ) { this->mesh = mesh; }
	surface_t				GetSurface( const JPH::SubShapeID &id ) const;

private:
	const joltTarget_t *	target;
	const JPH::MeshShape *	mesh;			// NULL for a trace model
};

/*
================
idTargetCollector::GetSurface
================
*/
surface_t idTargetCollector::GetSurface( const JPH::SubShapeID &id ) const {
	surface_t surface;

	if ( mesh != NULL ) {
		const cm_polygon_t *poly = target->model->polygons[ mesh->GetTriangleUserData( id ) ];
		surface.normal = poly->plane.Normal();
		surface.dist = poly->plane.Dist();
		surface.contents = poly->contents;
		surface.material = poly->material;
	} else {
		JPH::SubShapeID remainder;
		const traceModelPoly_t &poly = target->trm->polys[ id.PopID( TRM_POLYGON_BITS, remainder ) ];
		surface.normal = poly.normal;
		surface.dist = poly.dist;
		surface.contents = -1;				// all contents
		surface.material = target->material;
	}
	surface.normal *= target->axis;
	surface.dist += surface.normal * target->origin;
	return surface;
}

/*
================
CastAgainstTarget
================
*/
template<class collectorType>
static void CastAgainstTarget( const JPH::ConvexShape *shape, const JPH::Mat44 &start, JPH::Vec3Arg movement, const JPH::ShapeCastSettings &settings,
								int contentMask, const joltTarget_t &target, collectorType &collector ) {
	int i, numTriangles;
	JPH::SubShapeIDCreator idCreator;
	JPH::Mat44 targetTransform = ToJolt( target.origin, target.axis );
	JPH::ShapeCast cast = JPH::ShapeCast( shape, JPH::Vec3::sOne(), start, movement ).PostTransformed( targetTransform.InversedRotationTranslation() );

	collector.SetTarget( target );
	if ( target.model != NULL ) {
		for ( const JPH::RefConst<JPH::Shape> &mesh : target.model->meshes ) {
			if ( ( (int)mesh->GetUserData() & contentMask ) == 0 ) {
				continue;
			}
			collector.SetMesh( static_cast<const JPH::MeshShape *>( mesh.GetPtr() ) );
			JPH::CollisionDispatch::sCastShapeVsShapeLocalSpace( cast, settings, mesh, JPH::Vec3::sOne(), JPH::ShapeFilter(), targetTransform, idCreator, idCreator, collector );
			if ( collector.ShouldEarlyOut() ) {
				return;
			}
		}
	} else if ( target.trm != NULL && contentMask != 0 ) {
		// most of the time nothing is hit
		JPH::AABox bounds( ToJolt( target.trm->bounds[0] ), ToJolt( target.trm->bounds[1] ) );
		JPH::AABox castBounds = cast.mShapeWorldBounds;
		castBounds.Encapsulate( JPH::AABox( castBounds.mMin + cast.mDirection, castBounds.mMax + cast.mDirection ) );
		if ( !bounds.Overlaps( castBounds ) ) {
			return;
		}

		trmTriangle_t triangles[MAX_TRM_TRIANGLES];
		numTriangles = TrianglesForTrm( target.trm, triangles );
		JPH::CastConvexVsTriangles caster( cast, settings, JPH::Vec3::sOne(), targetTransform, idCreator, collector );
		for ( i = 0; i < numTriangles && !collector.ShouldEarlyOut(); i++ ) {
			const trmTriangle_t &tri = triangles[i];
			caster.Cast( tri.v[0], tri.v[1], tri.v[2], tri.activeEdges, idCreator.PushID( tri.polyNum, TRM_POLYGON_BITS ).GetID() );
		}
	}
}

/*
================
CollideWithTarget
================
*/
template<class collectorType>
static void CollideWithTarget( const JPH::ConvexShape *shape, const JPH::Mat44 &transform, const JPH::CollideShapeSettings &settings,
								int contentMask, const joltTarget_t &target, collectorType &collector ) {
	int i, numTriangles;
	JPH::SubShapeIDCreator idCreator;
	JPH::Mat44 targetTransform = ToJolt( target.origin, target.axis );

	collector.SetTarget( target );
	if ( target.model != NULL ) {
		for ( const JPH::RefConst<JPH::Shape> &mesh : target.model->meshes ) {
			if ( ( (int)mesh->GetUserData() & contentMask ) == 0 ) {
				continue;
			}
			collector.SetMesh( static_cast<const JPH::MeshShape *>( mesh.GetPtr() ) );
			JPH::CollisionDispatch::sCollideShapeVsShape( shape, mesh, JPH::Vec3::sOne(), JPH::Vec3::sOne(), transform, targetTransform, idCreator, idCreator, settings, collector );
			if ( collector.ShouldEarlyOut() ) {
				return;
			}
		}
	} else if ( target.trm != NULL && contentMask != 0 ) {
		trmTriangle_t triangles[MAX_TRM_TRIANGLES];
		numTriangles = TrianglesForTrm( target.trm, triangles );
		JPH::CollideConvexVsTriangles collider( shape, JPH::Vec3::sOne(), JPH::Vec3::sOne(), transform, targetTransform, JPH::SubShapeID(), settings, collector );
		for ( i = 0; i < numTriangles && !collector.ShouldEarlyOut(); i++ ) {
			const trmTriangle_t &tri = triangles[i];
			collider.Collide( tri.v[0], tri.v[1], tri.v[2], tri.activeEdges, idCreator.PushID( tri.polyNum, TRM_POLYGON_BITS ).GetID() );
		}
	}
}

/*
================
SetContact
================
*/
static void SetContact( contactInfo_t &contact, const idVec3 &point, const idVec3 &normal, const surface_t &surface ) {
	memset( &contact, 0, sizeof( contact ) );
	contact.type = CONTACT_TRMVERTEX;
	contact.point = point;
	contact.normal = normal;
	contact.dist = normal * point;
	contact.contents = surface.contents;
	contact.material = surface.material;
}

/*
================
SurfaceNormal

  Jolt's normals have small errors. Something that slides over a floor would sometimes be stopped by
  them, so a normal that is within two degrees of the polygon's is the polygon's
================
*/
static idVec3 SurfaceNormal( JPH::Vec3Arg penetrationAxis, const surface_t &surface ) {
	idVec3 normal = -FromJoltDirection( penetrationAxis.NormalizedOr( -ToJoltDirection( surface.normal ) ) );
	return ( normal * surface.normal > 0.9994f ) ? surface.normal : normal;
}

/*
================
IsPoint
================
*/
static bool IsPoint( const idTraceModel *trm ) {
	return trm == NULL || (	trm->bounds[1][0] - trm->bounds[0][0] <= 0.0f &&
							trm->bounds[1][1] - trm->bounds[0][1] <= 0.0f &&
							trm->bounds[1][2] - trm->bounds[0][2] <= 0.0f );
}

/*
===============================================================================

	Translation

===============================================================================
*/

/*
================
idTranslationCollector

  Finds the first surface that stops a trace model
================
*/
class idTranslationCollector final : public JPH::CastShapeCollector, public idTargetCollector {
public:
							explicit idTranslationCollector( const idVec3 &direction ) {
								this->direction = direction;
								hit = false;
							}

	virtual void			AddHit( const JPH::ShapeCastResult &result ) override;

	idVec3					direction;		// normalized
	bool					hit;
	float					fraction;
	idVec3					point;
	idVec3					normal;
	surface_t				surface;
};

/*
================
idTranslationCollector::AddHit
================
*/
void idTranslationCollector::AddHit( const JPH::ShapeCastResult &result ) {
	surface_t s = GetSurface( result.mSubShapeID2 );
	idVec3 n = SurfaceNormal( result.mPenetrationAxis, s );

	if ( n * direction > -PARALLEL_EPSILON ) {
		return;
	}
	if ( result.mFraction <= 0.0f ) {
		// already touching or overlapping at the start
		if ( n * s.normal <= 0.0f || result.mPenetrationDepth * METERS_TO_UNITS > CM_CLIP_EPSILON + MAX_PENETRATION ) {
			return;
		}
	}
	UpdateEarlyOutFraction( result.GetEarlyOutFraction() );
	hit = true;
	fraction = result.mFraction;
	point = FromJolt( result.mContactPointOn2 );
	normal = n;
	surface = s;
}

/*
================
idRayCollector

  Finds the first surface that a ray goes through
================
*/
class idRayCollector final : public JPH::CastShapeCollector, public idTargetCollector {
public:
							idRayCollector( const idVec3 &start, const idVec3 &end ) {
								this->start = start;
								this->end = end;
								fraction = 1.0f;
							}

	virtual void			AddHit( const JPH::ShapeCastResult &result ) override;

	idVec3					start, end;
	float					fraction;
	surface_t				surface;
};

/*
================
idRayCollector::AddHit
================
*/
void idRayCollector::AddHit( const JPH::ShapeCastResult &result ) {
	surface_t s = GetSurface( result.mSubShapeID2 );
	float d1 = s.normal * start - s.dist;
	float d2 = s.normal * end - s.dist;

	// only from the front, and not along the surface
	if ( d1 - d2 <= PARALLEL_EPSILON * ( end - start ).Length() || d1 < -RAY_RADIUS ) {
		return;
	}
	float f = ( d1 - CM_CLIP_EPSILON ) / ( d1 - d2 );
	if ( f >= fraction ) {
		return;
	}
	UpdateEarlyOutFraction( result.GetEarlyOutFraction() );
	fraction = Max( f, 0.0f );
	surface = s;
}

/*
================
Jolt_Translation
================
*/
void Jolt_Translation( trace_t *results, const idVec3 &start, const idVec3 &end,
						const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target ) {
	idVec3 movement = end - start;
	float length = movement.Length();

	if ( length == 0.0f ) {
		Jolt_Contents( results, start, trm, trmAxis, contentMask, target );
		return;
	}

	memset( results, 0, sizeof( *results ) );
	results->fraction = 1.0f;
	results->endpos = end;
	results->endAxis = trmAxis;

	JPH::ShapeCastSettings settings;
	settings.mCollisionTolerance = COLLISION_TOLERANCE;
	settings.mActiveEdgeMovementDirection = ToJoltDirection( movement );

	if ( IsPoint( trm ) ) {
		results->endAxis = mat3_identity;

		JPH::SphereShape sphere( RAY_RADIUS * UNITS_TO_METERS );
		sphere.SetEmbedded();
		idRayCollector collector( start, end );
		// a bit farther, because the ray stops before it reaches a surface
		JPH::Vec3 castMovement = ToJolt( movement * ( 1.0f + CM_CLIP_EPSILON / length ) );
		CastAgainstTarget( &sphere, JPH::Mat44::sTranslation( ToJolt( start ) ), castMovement, settings, contentMask, target, collector );
		if ( collector.fraction < 1.0f ) {
			results->fraction = collector.fraction;
			results->endpos = start + collector.fraction * movement;
			SetContact( results->c, results->endpos, collector.surface.normal, collector.surface );
			results->c.dist = collector.surface.dist;
		}
		return;
	}

	settings.mReturnDeepestPoint = true;

	idTrmShape shape( trm, CM_CLIP_EPSILON );
	idTranslationCollector collector( movement / length );
	CastAgainstTarget( &shape, shape.GetTransform( start, trmAxis ), ToJolt( movement ), settings, contentMask, target, collector );
	if ( collector.hit ) {
		float f = collector.fraction - STOP_EPSILON / ( -( movement * collector.normal ) );
		results->fraction = idMath::ClampFloat( 0.0f, 1.0f, f );
		results->endpos = start + results->fraction * movement;
		// if the fraction is tiny the actual movement could end up zero
		if ( results->endpos.Compare( start ) ) {
			results->fraction = 0.0f;
		}
		SetContact( results->c, collector.point, collector.normal, collector.surface );
	}
}

/*
===============================================================================

	Surfaces near a trace model

===============================================================================
*/

typedef struct nearPoint_s {
	idVec3					point;			// on the target
	idVec3					normal;
	float					separation;		// negative if they overlap
	surface_t				surface;
} nearPoint_t;

/*
================
idNearCollector

  Collects all points where the trace model is near the target
================
*/
class idNearCollector final : public JPH::CollideShapeCollector, public idTargetCollector {
public:
							explicit idNearCollector( float maxSeparation ) {
								this->maxSeparation = maxSeparation;
							}

	virtual void			AddHit( const JPH::CollideShapeResult &result ) override;

	float					maxSeparation;	// for the points of two faces, single points can be farther away
	JPH::StaticArray<nearPoint_t, MAX_NEAR_POINTS> points;
};

/*
================
idNearCollector::AddHit
================
*/
void idNearCollector::AddHit( const JPH::CollideShapeResult &result ) {
	JPH::uint i;
	nearPoint_t p;

	p.surface = GetSurface( result.mSubShapeID2 );
	p.normal = SurfaceNormal( result.mPenetrationAxis, p.surface );
	p.separation = -result.mPenetrationDepth * METERS_TO_UNITS;
	if ( p.separation < 0.0f && ( p.normal * p.surface.normal <= 0.0f || p.separation < -MAX_PENETRATION ) ) {
		return;
	}

	if ( p.separation > maxSeparation || result.mShape1Face.empty() || result.mShape2Face.empty() ) {
		if ( points.size() < MAX_NEAR_POINTS ) {
			p.point = FromJolt( result.mContactPointOn2 );
			points.push_back( p );
		}
		return;
	}

	JPH::ContactPoints points1, points2;
	JPH::ManifoldBetweenTwoFaces( result.mContactPointOn1, result.mContactPointOn2, -ToJoltDirection( p.normal ), maxSeparation * UNITS_TO_METERS, result.mShape1Face, result.mShape2Face, points1, points2 );
	for ( i = 0; i < points2.size() && points.size() < MAX_NEAR_POINTS; i++ ) {
		p.point = FromJolt( points2[i] );
		p.separation = ( FromJolt( points1[i] ) - p.point ) * p.normal;
		points.push_back( p );
	}
}

/*
===============================================================================

	Rotation

===============================================================================
*/

/*
================
Jolt_Rotation

  Rotates in steps that are too short for reaching anything
================
*/
void Jolt_Rotation( trace_t *results, const idVec3 &start, const idRotation &rotation,
					const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target ) {
	int i;
	float radius, fullAngle, f, lastFree, blockedFraction, step;
	idVec3 vec, r;
	idMat3 turn, axis;
	nearPoint_t blockedBy;

	if ( rotation.GetAngle() == 0.0f ) {
		Jolt_Contents( results, start, trm, trmAxis, contentMask, target );
		return;
	}

	memset( results, 0, sizeof( *results ) );

	vec = rotation.GetVec();
	fullAngle = DEG2RAD( idMath::Fabs( rotation.GetAngle() ) );

	// points move by their cross product with this, for each radian. idRotation turns clockwise
	idVec3 angularDirection = ( rotation.GetAngle() > 0.0f ) ? -vec : vec;

	// largest distance of a point from the rotation axis
	radius = 0.0f;
	for ( i = 0; i == 0 || ( trm != NULL && i < trm->numVerts ); i++ ) {
		r = start - rotation.GetOrigin();
		if ( trm != NULL ) {
			r += trm->verts[i] * trmAxis;
		}
		r -= ( r * vec ) * vec;
		radius = Max( radius, r.Length() );
	}

	idTrmShape shape( trm, 0.0f );
	JPH::CollideShapeSettings settings;
	settings.mCollisionTolerance = COLLISION_TOLERANCE;
	settings.mCollectFacesMode = JPH::ECollectFacesMode::CollectFaces;
	settings.mMaxSeparationDistance = ( CM_CLIP_EPSILON + MAX_ROTATION_STEP ) * UNITS_TO_METERS;

	// returns true if something stops the rotation at this fraction, otherwise sets how far points can move
	auto isBlocked = [&]( float fraction, float &freeDistance, float &gap ) -> bool {
		idRotation partial( rotation.GetOrigin(), vec, rotation.GetAngle() * fraction );
		idVec3 origin = start * partial;
		axis = trmAxis * partial.ToMat3();

		idNearCollector collector( CM_CLIP_EPSILON + RECEDING_ROTATION_STEP );
		CollideWithTarget( &shape, shape.GetTransform( origin, axis ), settings, contentMask, target, collector );

		bool blocked = false;
		freeDistance = MAX_ROTATION_STEP;
		gap = idMath::INFINITY;
		for ( const nearPoint_t &p : collector.points ) {
			float g = p.separation - CM_CLIP_EPSILON;
			if ( g > STOP_EPSILON ) {
				freeDistance = Min( freeDistance, g );
				continue;
			}
			// touching, which is only a problem if the point moves towards the surface
			if ( angularDirection.Cross( p.point - rotation.GetOrigin() ) * p.normal > -0.001f * radius ) {
				freeDistance = Min( freeDistance, RECEDING_ROTATION_STEP );
				continue;
			}
			blocked = true;
			if ( g < gap ) {
				gap = g;
				blockedBy = p;
			}
		}
		return blocked;
	};

	lastFree = 0.0f;
	blockedFraction = 1.0f;
	bool blocked = false;
	if ( radius > 0.001f ) {
		for ( f = 0.0f; ; ) {
			float freeDistance, gap;
			if ( isBlocked( f, freeDistance, gap ) ) {
				blocked = true;
				blockedFraction = f;
				// after a step along something that it touched
				if ( gap < -STOP_EPSILON && f > lastFree ) {
					float low = lastFree, high = f;
					for ( i = 0; i < 6; i++ ) {
						float mid = 0.5f * ( low + high );
						if ( isBlocked( mid, freeDistance, gap ) ) {
							high = mid;
						} else {
							low = mid;
						}
					}
					blockedFraction = low;
				}
				break;
			}
			lastFree = f;
			if ( f >= 1.0f ) {
				break;
			}
			step = Max( freeDistance, MIN_ROTATION_STEP ) / ( radius * fullAngle );
			f = Min( f + step, 1.0f );
		}
	}

	results->fraction = blocked ? Min( blockedFraction, 0.99999f ) : 1.0f;
	idRotation final( rotation.GetOrigin(), vec, rotation.GetAngle() * results->fraction );
	results->endpos = start * final;
	if ( IsPoint( trm ) ) {
		results->endAxis = mat3_identity;
	} else {
		results->endAxis = trmAxis * final.ToMat3();
	}
	if ( blocked ) {
		SetContact( results->c, blockedBy.point, blockedBy.normal, blockedBy.surface );
	}
}

/*
===============================================================================

	Contacts

===============================================================================
*/

/*
================
Jolt_Contacts

  All contacts that would stop a movement along dir. Large contact areas are reduced to
  the four corners that matter the most
================
*/
int Jolt_Contacts( contactInfo_t *contacts, const int maxContacts, const idVec3 &start, const idVec3 &dir, const float depth,
					const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target ) {
	JPH::uint i, j, k;
	int num = 0;
	float maxSeparation = CM_CLIP_EPSILON + STOP_EPSILON + depth;

	idTrmShape shape( trm, 0.0f );
	JPH::CollideShapeSettings settings;
	settings.mCollisionTolerance = COLLISION_TOLERANCE;
	settings.mActiveEdgeMovementDirection = ToJoltDirection( dir );
	settings.mCollectFacesMode = JPH::ECollectFacesMode::CollectFaces;
	settings.mMaxSeparationDistance = maxSeparation * UNITS_TO_METERS;

	idNearCollector collector( maxSeparation );
	CollideWithTarget( &shape, shape.GetTransform( start, trmAxis ), settings, contentMask, target, collector );

	// only the ones that the movement would reach
	JPH::StaticArray<bool, MAX_NEAR_POINTS> used;
	for ( const nearPoint_t &p : collector.points ) {
		float towards = -( p.normal * dir );
		used.push_back( towards <= PARALLEL_EPSILON || p.separation > CM_CLIP_EPSILON + STOP_EPSILON + depth * towards );
	}

	// The edges between the triangles of a flat surface are sometimes found with a normal that points to the side.
	// That would push things away from edges which nobody can see
	for ( i = 0; i < collector.points.size(); i++ ) {
		const nearPoint_t &edge = collector.points[i];
		if ( used[i] || edge.normal * edge.surface.normal > 0.999f ) {
			continue;
		}
		for ( j = 0; j < collector.points.size(); j++ ) {
			const nearPoint_t &flat = collector.points[j];
			if ( !used[j] && flat.normal * flat.surface.normal > 0.999f && flat.normal * edge.surface.normal > 0.999f &&
					idMath::Fabs( ( edge.point - flat.point ) * flat.normal ) < 0.1f ) {
				used[i] = true;
				break;
			}
		}
	}

	for ( i = 0; i < collector.points.size() && num < maxContacts; i++ ) {
		if ( used[i] ) {
			continue;
		}
		const nearPoint_t &first = collector.points[i];

		// all points on the same plane
		JPH::ContactPoints points1, points2;
		for ( j = i; j < collector.points.size() && points2.size() < points2.capacity(); j++ ) {
			const nearPoint_t &p = collector.points[j];
			if ( used[j] || p.normal * first.normal < 0.999f || idMath::Fabs( ( p.point - first.point ) * first.normal ) > 0.1f ) {
				continue;
			}
			used[j] = true;
			for ( k = 0; k < points2.size(); k++ ) {
				if ( ( FromJolt( points2[k] ) - p.point ).LengthSqr() < Square( 0.1f ) ) {
					break;
				}
			}
			if ( k == points2.size() ) {
				points1.push_back( ToJolt( p.point ) );
				points2.push_back( ToJolt( p.point ) );
			}
		}
		if ( points2.size() > 4 ) {
			// it chooses the ones that are far from the origin and from each other
			JPH::Vec3 center = shape.GetTransform( start, trmAxis ).GetTranslation();
			for ( k = 0; k < points2.size(); k++ ) {
				points1[k] -= center;
				points2[k] -= center;
			}
			JPH::PruneContactPoints( -ToJoltDirection( first.normal ), points1, points2 );
			for ( k = 0; k < points2.size(); k++ ) {
				points2[k] += center;
			}
		}
		for ( k = 0; k < points2.size() && num < maxContacts; k++ ) {
			SetContact( contacts[num++], FromJolt( points2[k] ), first.normal, first.surface );
		}
	}
	return num;
}

/*
===============================================================================

	Contents

===============================================================================
*/

/*
================
idSolidCollector

  Finds something that overlaps
================
*/
class idSolidCollector final : public JPH::CollideShapeCollector, public idTargetCollector {
public:
							explicit idSolidCollector( const JPH::Shape *brushes ) {
								this->brushes = brushes;
								hit = false;
							}

	virtual void			AddHit( const JPH::CollideShapeResult &result ) override;

	const JPH::Shape *		brushes;		// NULL while testing polygons
	bool					hit;
	contactInfo_t			contact;
};

/*
================
idSolidCollector::AddHit
================
*/
void idSolidCollector::AddHit( const JPH::CollideShapeResult &result ) {
	surface_t surface;

	if ( result.mPenetrationDepth * METERS_TO_UNITS <= CONTENTS_EPSILON ) {
		return;
	}
	hit = true;
	if ( brushes != NULL ) {
		surface.contents = (int)brushes->GetSubShapeUserData( result.mSubShapeID2 );
		surface.material = NULL;
	} else {
		surface = GetSurface( result.mSubShapeID2 );
	}
	SetContact( contact, FromJolt( result.mContactPointOn2 ), -FromJoltDirection( result.mPenetrationAxis.NormalizedOr( JPH::Vec3::sAxisZ() ) ), surface );
	ForceEarlyOut();
}

/*
================
idContentsFilter

  Only lets shapes with certain contents through
================
*/
class idContentsFilter final : public JPH::ShapeFilter {
public:
	using					JPH::ShapeFilter::ShouldCollide;

							explicit idContentsFilter( int contentMask ) {
								this->contentMask = contentMask;
							}

	virtual bool			ShouldCollide( const JPH::Shape *shape1, const JPH::SubShapeID &id1, const JPH::Shape *shape2, const JPH::SubShapeID &id2 ) const override {
								return shape2->GetType() == JPH::EShapeType::Compound || ( (int)shape2->GetUserData() & contentMask ) != 0;
							}
private:
	int						contentMask;
};

/*
================
idPointCollector
================
*/
class idPointCollector final : public JPH::CollidePointCollector {
public:
							explicit idPointCollector( const JPH::Shape *brushes ) {
								this->brushes = brushes;
								contents = 0;
							}

	virtual void			AddHit( const JPH::CollidePointResult &result ) override {
								contents = (int)brushes->GetSubShapeUserData( result.mSubShapeID2 );
								ForceEarlyOut();
							}

	const JPH::Shape *		brushes;
	int						contents;
};

/*
================
PointContents
================
*/
static int PointContents( const idVec3 &point, const joltTarget_t &target ) {
	int i;
	idVec3 p = ( point - target.origin ) * target.axis.Transpose();

	if ( target.model != NULL ) {
		const JPH::Shape *brushes = target.model->brushes;
		if ( brushes == NULL ) {
			return 0;
		}
		idPointCollector collector( brushes );
		brushes->CollidePoint( ToJolt( p ) - brushes->GetCenterOfMass(), JPH::SubShapeIDCreator(), collector );
		return collector.contents;
	}

	if ( target.trm == NULL || !target.trm->isConvex || target.trm->numPolys == 0 ) {
		return 0;
	}
	for ( i = 0; i < target.trm->numPolys; i++ ) {
		if ( target.trm->polys[i].normal * p - target.trm->polys[i].dist >= 0.0f ) {
			return 0;
		}
	}
	return -1;
}

/*
================
Jolt_Contents
================
*/
int Jolt_Contents( trace_t *results, const idVec3 &start,
					const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target ) {
	memset( results, 0, sizeof( *results ) );
	results->fraction = 1.0f;
	results->endpos = start;
	results->endAxis = trmAxis;

	if ( IsPoint( trm ) ) {
		results->c.contents = PointContents( start, target );
		results->fraction = ( results->c.contents == 0 ) ? 1.0f : 0.0f;
		return results->c.contents;
	}

	idTrmShape shape( trm, 0.0f );
	JPH::Mat44 transform = shape.GetTransform( start, trmAxis );
	JPH::Mat44 targetTransform = ToJolt( target.origin, target.axis );
	JPH::CollideShapeSettings settings;
	settings.mCollisionTolerance = COLLISION_TOLERANCE;
	settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;
	settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;

	// inside of the volume
	if ( target.model != NULL && target.model->brushes != NULL ) {
		const JPH::Shape *brushes = target.model->brushes;
		idSolidCollector collector( brushes );
		JPH::CollisionDispatch::sCollideShapeVsShape( &shape, brushes, JPH::Vec3::sOne(), JPH::Vec3::sOne(), transform, targetTransform.PreTranslated( brushes->GetCenterOfMass() ),
									JPH::SubShapeIDCreator(), JPH::SubShapeIDCreator(), settings, collector, idContentsFilter( contentMask ) );
		if ( collector.hit ) {
			results->fraction = 0.0f;
			results->c = collector.contact;
			return results->c.contents;
		}
	} else if ( target.model == NULL && target.trm != NULL && target.trm->isConvex && contentMask != 0 && !IsPoint( target.trm ) ) {
		idTrmShape other( target.trm, 0.0f );
		idSolidCollector collector( &other );
		JPH::CollisionDispatch::sCollideShapeVsShape( &shape, &other, JPH::Vec3::sOne(), JPH::Vec3::sOne(), transform, other.GetTransform( target.origin, target.axis ),
									JPH::SubShapeIDCreator(), JPH::SubShapeIDCreator(), settings, collector );
		if ( collector.hit ) {
			results->fraction = 0.0f;
			results->c = collector.contact;
			results->c.contents = -1;
			results->c.material = target.material;
			return results->c.contents;
		}
		return 0;
	}

	// crossing the surface, which is all that patches and models have
	idSolidCollector collector( NULL );
	CollideWithTarget( &shape, transform, settings, contentMask, target, collector );
	if ( collector.hit ) {
		results->fraction = 0.0f;
		results->c = collector.contact;
		return results->c.contents;
	}
	return 0;
}

/*
===============================================================================

	Building the geometry

===============================================================================
*/

/*
================
Jolt_Init
================
*/
void Jolt_Init( void ) {
	static bool initialized = false;

	if ( initialized ) {
		return;
	}
	initialized = true;
	JPH::RegisterDefaultAllocator();
	JPH::Factory::sInstance = new JPH::Factory();
	JPH::RegisterTypes();
}

/*
================
GatherGeometry_r
================
*/
static void GatherGeometry_r( const cm_node_t *node, int checkCount, JPH::Array<const cm_polygon_t *> &polygons, JPH::Array<const cm_brush_t *> &brushes ) {
	const cm_polygonRef_t *pref;
	const cm_brushRef_t *bref;

	while ( node != NULL ) {
		for ( pref = node->polygons; pref; pref = pref->next ) {
			if ( pref->p->checkcount != checkCount ) {
				pref->p->checkcount = checkCount;
				polygons.push_back( pref->p );
			}
		}
		for ( bref = node->brushes; bref; bref = bref->next ) {
			if ( bref->b->checkcount != checkCount ) {
				bref->b->checkcount = checkCount;
				brushes.push_back( bref->b );
			}
		}
		if ( node->planeType == -1 ) {
			break;
		}
		GatherGeometry_r( node->children[1], checkCount, polygons, brushes );
		node = node->children[0];
	}
}

/*
================
idEdgeSplitter

  Finds the vertices that are in the middle of another polygon's edge. The polygons on both sides
  of an edge need the same vertices, or Jolt doesn't see that they are connected and
  things bump into the edges of a flat floor
================
*/
class idEdgeSplitter {
public:
							explicit idEdgeSplitter( const cm_model_t *model );

							// adds the vertices after v1 and before v2, in order
	void					GetVertices( int v1, int v2, JPH::Array<int> &list ) const;

private:
	static const int		CELL_SIZE = 64;
	const cm_model_t *		model;
	idHashIndex				hash;

	static int				Cell( float f ) { return (int)floorf( f * ( 1.0f / CELL_SIZE ) ); }
	int						Key( int x, int y, int z ) const { return hash.GenerateKey( idVec3( x, y, z ) ); }
};

/*
================
idEdgeSplitter::idEdgeSplitter
================
*/
idEdgeSplitter::idEdgeSplitter( const cm_model_t *model ) : hash( 1024, Max( model->numVertices, 1 ) ) {
	int i;

	this->model = model;
	for ( i = 0; i < model->numVertices; i++ ) {
		const idVec3 &p = model->vertices[i].p;
		hash.Add( Key( Cell( p.x ), Cell( p.y ), Cell( p.z ) ), i );
	}
}

/*
================
idEdgeSplitter::GetVertices
================
*/
void idEdgeSplitter::GetVertices( int v1, int v2, JPH::Array<int> &list ) const {
	int i, j, k, x, y, z, steps;
	const float epsilon = 0.05f;
	idVec3 start = model->vertices[v1].p;
	idVec3 dir = model->vertices[v2].p - start;
	float length = dir.Normalize();
	size_t first = list.size();

	steps = (int)ceilf( length * ( 2.0f / CELL_SIZE ) );
	for ( i = 0; i < steps; i++ ) {
		// the cells that this part of the edge goes through
		idBounds bounds;
		bounds.Clear();
		bounds.AddPoint( start + dir * ( length * i / steps ) );
		bounds.AddPoint( start + dir * ( length * ( i + 1 ) / steps ) );
		bounds.ExpandSelf( epsilon );
		for ( x = Cell( bounds[0].x ); x <= Cell( bounds[1].x ); x++ ) {
			for ( y = Cell( bounds[0].y ); y <= Cell( bounds[1].y ); y++ ) {
				for ( z = Cell( bounds[0].z ); z <= Cell( bounds[1].z ); z++ ) {
					for ( j = hash.First( Key( x, y, z ) ); j != -1; j = hash.Next( j ) ) {
						idVec3 r = model->vertices[j].p - start;
						float d = r * dir;
						if ( j == v1 || j == v2 || d < epsilon || d > length - epsilon || ( r - d * dir ).LengthSqr() > Square( epsilon ) ) {
							continue;
						}
						for ( k = (int)first; k < (int)list.size() && list[k] != j; k++ ) {
						}
						if ( k == (int)list.size() ) {
							list.push_back( j );
						}
					}
				}
			}
		}
	}
	JPH::QuickSort( list.begin() + first, list.end(), [&]( int a, int b ) {
		return ( model->vertices[a].p - start ) * dir < ( model->vertices[b].p - start ) * dir;
	} );
}

/*
================
HullForBrush
================
*/
static JPH::RefConst<JPH::Shape> HullForBrush( const cm_brush_t *brush ) {
	int i, j, k, l;
	JPH::Array<JPH::Vec3> points;

	// all corners, relative to the center of the brush for more precision
	idVec3 center = brush->bounds.GetCenter();
	for ( i = 0; i < brush->numPlanes; i++ ) {
		for ( j = i + 1; j < brush->numPlanes; j++ ) {
			for ( k = j + 1; k < brush->numPlanes; k++ ) {
				const idVec3 &a = brush->planes[i].Normal();
				const idVec3 &b = brush->planes[j].Normal();
				const idVec3 &c = brush->planes[k].Normal();
				double det = a * b.Cross( c );
				if ( fabs( det ) < 1e-5 ) {
					continue;
				}
				double da = -brush->planes[i].Distance( center );
				double db = -brush->planes[j].Distance( center );
				double dc = -brush->planes[k].Distance( center );
				idVec3 bc = b.Cross( c ), ca = c.Cross( a ), ab = a.Cross( b );
				idVec3 p;
				for ( l = 0; l < 3; l++ ) {
					p[l] = (float)( ( da * bc[l] + db * ca[l] + dc * ab[l] ) / det );
				}
				for ( l = 0; l < brush->numPlanes; l++ ) {
					if ( brush->planes[l].Normal() * p + brush->planes[l].Distance( center ) > 0.01f ) {
						break;
					}
				}
				if ( l == brush->numPlanes ) {
					points.push_back( ToJolt( p + center ) );
				}
			}
		}
	}
	if ( points.size() < 4 ) {
		return NULL;
	}

	JPH::ConvexHullShapeSettings settings( points, 0.0f );
	settings.mHullTolerance = 1e-4f;
	JPH::Shape::ShapeResult result = settings.Create();
	if ( result.HasError() ) {
		return NULL;
	}
	result.Get()->SetUserData( (JPH::uint32)brush->contents );
	return result.Get().GetPtr();
}

/*
================
Jolt_CombineShapes

  returns a single shape for all of them
================
*/
JPH::RefConst<JPH::Shape> Jolt_CombineShapes( const JPH::Array<JPH::RefConst<JPH::Shape>> &shapes ) {
	if ( shapes.empty() ) {
		return NULL;
	}
	if ( shapes.size() == 1 ) {
		return shapes[0];
	}
	JPH::StaticCompoundShapeSettings settings;
	for ( const JPH::RefConst<JPH::Shape> &shape : shapes ) {
		settings.AddShape( JPH::Vec3::sZero(), JPH::Quat::sIdentity(), shape );
	}
	JPH::Shape::ShapeResult result = settings.Create();
	if ( result.HasError() ) {
		idLib::common->Warning( "Jolt: %s", result.GetError().c_str() );
		return NULL;
	}
	return result.Get().GetPtr();
}

/*
================
Jolt_BuildModel
================
*/
joltModel_t *Jolt_BuildModel( const cm_model_t *model, int checkCount ) {
	int i, edgeNum;
	size_t j, k;
	joltModel_t *out;
	JPH::Array<const cm_brush_t *> brushes;
	JPH::Array<JPH::RefConst<JPH::Shape>> hulls;

	Jolt_Init();

	out = new joltModel_t;
	GatherGeometry_r( model->node, checkCount, out->polygons, brushes );

	// polygons
	JPH::VertexList vertices;
	for ( i = 0; i < model->numVertices; i++ ) {
		JPH::Float3 v;
		ToJolt( model->vertices[i].p ).StoreFloat3( &v );
		vertices.push_back( v );
	}
	typedef struct {
		int							contents;
		JPH::IndexedTriangleList	triangles;
	} meshPart_t;
	JPH::Array<meshPart_t> parts;
	idEdgeSplitter splitter( model );
	JPH::Array<int> corners;

	for ( j = 0; j < out->polygons.size(); j++ ) {
		const cm_polygon_t *poly = out->polygons[j];

		for ( k = 0; k < parts.size() && parts[k].contents != poly->contents; k++ ) {
		}
		if ( k == parts.size() ) {
			parts.push_back( meshPart_t() );
			parts[k].contents = poly->contents;
		}
		JPH::IndexedTriangleList &triangles = parts[k].triangles;

		corners.clear();
		for ( i = 0; i < poly->numEdges; i++ ) {
			edgeNum = poly->edges[i];
			const cm_edge_t &edge = model->edges[ abs( edgeNum ) ];
			corners.push_back( edge.vertexNum[ edgeNum < 0 ] );
			splitter.GetVertices( edge.vertexNum[ edgeNum < 0 ], edge.vertexNum[ edgeNum > 0 ], corners );
		}

		// Newell's method works with corners on a straight line
		idVec3 normal = vec3_origin, center = vec3_origin;
		for ( k = 0; k < corners.size(); k++ ) {
			const idVec3 &a = model->vertices[ corners[k] ].p;
			const idVec3 &b = model->vertices[ corners[ ( k + 1 ) % corners.size() ] ].p;
			normal += ( a - model->vertices[ corners[0] ].p ).Cross( b - model->vertices[ corners[0] ].p );
			center += a;
		}
		bool flip = normal * poly->plane.Normal() < 0.0f;

		int first = corners[0];
		size_t begin = 1, end = corners.size() - 1;
		if ( (int)corners.size() > poly->numEdges ) {
			// around the center, because a triangle of three vertices on the same edge would be lost
			JPH::Float3 v;
			ToJolt( center / (float)corners.size() ).StoreFloat3( &v );
			first = (int)vertices.size();
			vertices.push_back( v );
			begin = 0;
			end = corners.size();
		}
		for ( k = begin; k < end; k++ ) {
			int a = corners[k];
			int b = corners[ ( k + 1 ) % corners.size() ];
			if ( flip ) {
				idSwap( a, b );
			}
			triangles.push_back( JPH::IndexedTriangle( first, a, b, 0, (JPH::uint32)j ) );
		}
	}

	for ( meshPart_t &part : parts ) {
		JPH::MeshShapeSettings settings( vertices, std::move( part.triangles ) );
		settings.mPerTriangleUserData = true;
		if ( settings.mIndexedTriangles.empty() ) {
			continue;
		}
		JPH::Shape::ShapeResult result = settings.Create();
		if ( result.HasError() ) {
			idLib::common->Warning( "no collision for some polygons of %s: %s", model->name.c_str(), result.GetError().c_str() );
			continue;
		}
		result.Get()->SetUserData( (JPH::uint32)part.contents );
		out->meshes.push_back( result.Get().GetPtr() );
	}
	out->allMeshes = Jolt_CombineShapes( out->meshes );

	// brushes
	for ( const cm_brush_t *brush : brushes ) {
		JPH::RefConst<JPH::Shape> hull = HullForBrush( brush );
		if ( hull != NULL ) {
			hulls.push_back( hull );
		} else {
			idLib::common->DPrintf( "Jolt: ignoring a tiny brush of %s\n", model->name.c_str() );
		}
	}
	out->brushes = Jolt_CombineShapes( hulls );

	return out;
}

/*
================
Jolt_FreeModel
================
*/
void Jolt_FreeModel( joltModel_t *model ) {
	delete model;
}
