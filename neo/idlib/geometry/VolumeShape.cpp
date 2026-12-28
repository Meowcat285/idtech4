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
#include "idlib/LangDict.h"
#include "idlib/Lib.h"
#include "idlib/MapFile.h"
#include "idlib/geometry/VolumeShape.h"

/*
================
idConvexVolume::Init
================
*/
bool idConvexVolume::Init( const idMapEntity &mapEnt, int primitiveNum ) {
	const idMapPrimitive *primitive = mapEnt.GetPrimitive( primitiveNum );
	idVec3 origin;
	idMat3 axis;

	planes.Clear();
	faces.Clear();
	bounds.Clear();

	if ( primitive->GetType() != idMapPrimitive::TYPE_BRUSH ) {
		return false;
	}

	mapEnt.epairs.GetVector( "origin", "0 0 0", origin );
	mapEnt.epairs.GetMatrix( "rotation", "1 0 0 0 1 0 0 0 1", axis );

	const idMapBrush *brush = static_cast<const idMapBrush *>( primitive );
	for ( int i = 0; i < brush->GetNumSides(); i++ ) {
		idPlane plane = brush->GetSide( i )->GetPlane();
		plane.SetNormal( plane.Normal() * axis );
		planes.Append( plane.Translate( origin ) );
	}

	for ( int i = 0; i < planes.Num(); i++ ) {
		idWinding face( planes[i] );
		for ( int j = 0; j < planes.Num() && face.GetNumPoints(); j++ ) {
			if ( j != i ) {
				face.ClipInPlace( -planes[j], 0.0f );
			}
		}
		if ( face.GetNumPoints() >= 3 ) {
			for ( int j = 0; j < face.GetNumPoints(); j++ ) {
				bounds.AddPoint( face[j].ToVec3() );
			}
			faces.Append( face );
		}
	}
	return faces.Num() >= 4;
}

/*
================
idConvexVolume::ContainsPoint
================
*/
bool idConvexVolume::ContainsPoint( const idVec3 &point, float epsilon ) const {
	for ( int i = 0; i < planes.Num(); i++ ) {
		if ( planes[i].Distance( point ) > epsilon ) {
			return false;
		}
	}
	return true;
}

/*
================
idConvexVolume::IntersectsBounds

can be wrong next to edges, where it finds a little too much
================
*/
bool idConvexVolume::IntersectsBounds( const idBounds &b ) const {
	if ( !bounds.IntersectsBounds( b ) ) {
		return false;
	}
	for ( int i = 0; i < planes.Num(); i++ ) {
		if ( b.PlaneSide( planes[i], 0.0f ) == PLANESIDE_FRONT ) {
			return false;
		}
	}
	return true;
}

/*
================
idVolumeShape::Init
================
*/
bool idVolumeShape::Init( const idMapEntity &mapEnt ) {
	const char *name = mapEnt.epairs.GetString( "name" );

	volumes.Clear();
	size = 0.0f;
	for ( int i = 0; i < mapEnt.GetNumPrimitives(); i++ ) {
		idConvexVolume volume;
		if ( volume.Init( mapEnt, i ) ) {
			size += volume.bounds.GetVolume();
			volumes.Append( volume );
		} else {
			idLib::common->Warning( "'%s' has something other than a closed volume, which is ignored", name );
		}
	}
	if ( volumes.Num() == 0 ) {
		idLib::common->Warning( "'%s' has no volumes", name );
		return false;
	}
	return true;
}

/*
================
idVolumeShape::ContainsPoint
================
*/
bool idVolumeShape::ContainsPoint( const idVec3 &point, float epsilon ) const {
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( volumes[i].ContainsPoint( point, epsilon ) ) {
			return true;
		}
	}
	return false;
}
