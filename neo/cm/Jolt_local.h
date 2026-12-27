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

#ifndef __JOLT_LOCAL_H__
#define __JOLT_LOCAL_H__

/*
===============================================================================

	Shared by the files that use Jolt Physics, https://github.com/jrouwe/JoltPhysics

	These are in the library "physics" (see CMakeLists.txt), because Jolt uses infinity.
	Visual Studio can't compile the standard library's headers after idlib/Str.h, so
	this has to be the first file that they include.

===============================================================================
*/

#include <algorithm>

#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/QuickSort.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Geometry/ConvexSupport.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/ActiveEdges.h>
#include <Jolt/Physics/Collision/CastConvexVsTriangles.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollidePointResult.h>
#include <Jolt/Physics/Collision/CollideConvexVsTriangles.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/EstimateCollisionResponse.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/ManifoldBetweenTwoFaces.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>
#include <Jolt/Physics/Collision/SimShapeFilter.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/VehicleController.h>
#include <Jolt/RegisterTypes.h>

#include "sys/platform.h"
#include "idlib/Lib.h"

#include "cm/CollisionModel_local.h"

// Jolt works in meters and its tolerances are made for that. An engine unit is an inch
const float UNITS_TO_METERS		= 0.0254f;
const float METERS_TO_UNITS		= 1.0f / 0.0254f;

ID_INLINE JPH::Vec3 ToJoltDirection( const idVec3 &v ) {
	return JPH::Vec3( v.x, v.y, v.z );
}

ID_INLINE JPH::Vec3 ToJolt( const idVec3 &v ) {
	return JPH::Vec3( v.x * UNITS_TO_METERS, v.y * UNITS_TO_METERS, v.z * UNITS_TO_METERS );
}

ID_INLINE idVec3 FromJoltDirection( JPH::Vec3Arg v ) {
	return idVec3( v.GetX(), v.GetY(), v.GetZ() );
}

ID_INLINE idVec3 FromJolt( JPH::Vec3Arg v ) {
	return idVec3( v.GetX() * METERS_TO_UNITS, v.GetY() * METERS_TO_UNITS, v.GetZ() * METERS_TO_UNITS );
}

// the rows of the engine's matrices are the columns of Jolt's
ID_INLINE JPH::Mat44 ToJolt( const idVec3 &origin, const idMat3 &axis ) {
	return JPH::Mat44(	JPH::Vec4( ToJoltDirection( axis[0] ), 0.0f ), JPH::Vec4( ToJoltDirection( axis[1] ), 0.0f ),
						JPH::Vec4( ToJoltDirection( axis[2] ), 0.0f ), JPH::Vec4( ToJolt( origin ), 1.0f ) );
}

ID_INLINE idMat3 FromJoltAxis( JPH::Mat44Arg m ) {
	return idMat3( FromJoltDirection( m.GetAxisX() ), FromJoltDirection( m.GetAxisY() ), FromJoltDirection( m.GetAxisZ() ) );
}

// the geometry of a collision model for Jolt
typedef struct joltModel_s {
	// The polygons, in one mesh for each combination of contents. The user data of a mesh is
	// its contents, the user data of a triangle is its index in the list below
	JPH::Array<JPH::RefConst<JPH::Shape>>	meshes;
	JPH::Array<const cm_polygon_t *>		polygons;
	JPH::RefConst<JPH::Shape>				allMeshes;		// for the simulation, NULL without polygons
	JPH::RefConst<JPH::Shape>				brushes;		// the user data of each hull is its contents, can be NULL
} joltModel_t;

// has to be called before anything else of Jolt is used
void							Jolt_Init( void );

// a single shape for all of them, NULL if there are none
JPH::RefConst<JPH::Shape>		Jolt_CombineShapes( const JPH::Array<JPH::RefConst<JPH::Shape>> &shapes );

// convex shape for the simulation that is larger than the trace model on all sides, by a number
// of units. NULL if it isn't possible
JPH::RefConst<JPH::Shape>		Jolt_ShapeForTraceModel( const idTraceModel &trm, float enlarge );

#endif /* !__JOLT_LOCAL_H__ */
