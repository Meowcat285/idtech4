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

#ifndef __NAVMESH_H__
#define __NAVMESH_H__

#include "idlib/math/Vector.h"
#include "idlib/bv/Bounds.h"

/*
===============================================================================

	Navigation for AI.

	A navigation mesh covers the floors that characters of one size can stand
	on with convex polygons, which are called areas here. It is made from the
	collision geometry of a level by Recast, and Detour finds the paths on it.

	The sizes are the entityDefs that nav_types lists. mapcompiler makes a file
	for each of them. If that is missing or doesn't fit the level anymore, the
	mesh is built while the level is loaded.

	Area numbers stay valid as long as the level is loaded, and in savegames.
	Zero is no area.

===============================================================================
*/

class idMapFile;
class idNavMesh;

const int MAX_NAV_CORNERS			= 16;
const int MAX_NAV_AREA_VERTS		= 6;

typedef struct navSettings_s {
	idBounds				bounds;			// of the largest character
	float					maxStepHeight;
	float					minFloorCos;	// of the steepest slope
	float					ledgeDistance;	// how close the middle of a character may get to a drop
	float					cellSize;		// details that are smaller than this can get lost
	float					tileSize;		// the mesh consists of squares with this size, no area is larger
} navSettings_t;

typedef struct navPath_s {
	idVec3					moveGoal;		// where to walk now
	int						numCorners;		// the last one is the goal, if there aren't more than MAX_NAV_CORNERS
	idVec3					corners[MAX_NAV_CORNERS];
	float					length;			// of the whole path
} navPath_t;

typedef struct navEdge_s {
	idVec3					start;			// the area is on the right
	idVec3					end;
} navEdge_t;

typedef struct navGoal_s {
	int						areaNum;
	idVec3					origin;
} navGoal_t;

class idNavGoalCallback {
public:
	virtual					~idNavGoalCallback( void ) {}
	virtual bool			TestArea( const idNavMesh *navMesh, int areaNum ) = 0;
};

class idNavMesh {
public:
	virtual					~idNavMesh( void ) {}

							// Loads or builds the mesh of a type for a level. The collision models of the level have to be loaded.
							// Without force it does nothing if the level has no characters of this type.
							// Returns false if there is no mesh.
	virtual bool			Init( const idMapFile *mapFile, const char *type, bool force ) = 0;
	virtual void			Shutdown( void ) = 0;

							// Returns NULL if there is no mesh.
	virtual const navSettings_t *GetSettings( void ) const = 0;
							// Where a character with its feet at the origin can find its area.
	idBounds				GetSearchBounds( float scale = 1.0f ) const;
	virtual void			PrintStats( void ) const = 0;

							// Returns the area closest to the origin, if one touches the bounds around it.
	virtual int				FindArea( const idVec3 &origin, const idBounds &bounds, bool allowClosed = false ) const = 0;
							// Moves the point sideways into the area. The height only changes if it is above or below the area.
	virtual void			PushPointIntoArea( int areaNum, idVec3 &point ) const = 0;
	virtual idVec3			AreaCenter( int areaNum ) const = 0;
							// Stores up to MAX_NAV_AREA_VERTS corners and returns their number.
	virtual int				GetAreaVertices( int areaNum, idVec3 verts[MAX_NAV_AREA_VERTS] ) const = 0;
							// Finds all areas that touch the bounds.
	virtual int				GetAreas( const idBounds &bounds, int *areaNums, int maxAreas ) const = 0;

							// Closes the areas in a door or func_nav_obstacle, and opens them again with the same bounds.
	virtual void			SetAreasClosed( const idBounds &bounds, bool closed ) = 0;
	virtual bool			IsAreaClosed( int areaNum ) const = 0;

							// Returns false if the goal can't be reached.
	virtual bool			FindPath( navPath_t &path, int areaNum, const idVec3 &origin, int goalAreaNum, const idVec3 &goalOrigin ) const = 0;
							// Finds the closest area that the callback accepts. Avoids the target and doesn't go through the obstacle.
	virtual bool			FindNearestGoal( navGoal_t &goal, int areaNum, const idVec3 &origin, const idVec3 &target, const idBounds &obstacle, idNavGoalCallback &callback ) const = 0;
							// Gets the borders of the mesh around an area, sorted so that connected edges follow each other.
	virtual int				GetWallEdges( int areaNum, const idBounds &bounds, navEdge_t *edges, int maxEdges ) const = 0;
};

ID_INLINE idBounds idNavMesh::GetSearchBounds( float scale ) const {
	const idVec3 size = GetSettings()->bounds[1] * scale;

	return idBounds( -size, idVec3( size.x, size.y, 32.0f ) );
}

class idNavMeshManager {
public:
	virtual					~idNavMeshManager( void ) {}

	virtual idNavMesh *		AllocNavMesh( void ) = 0;
	virtual void			FreeNavMesh( idNavMesh *navMesh ) = 0;

							// Makes the files for all types in nav_types that the level has characters of.
							// Without force it keeps those that still fit the level.
	virtual bool			CompileLevel( const idMapFile *mapFile, bool force ) = 0;
};

extern idNavMeshManager *	navMeshManager;

#endif /* !__NAVMESH_H__ */
