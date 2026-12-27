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

#ifndef __NAVMESH_LOCAL_H__
#define __NAVMESH_LOCAL_H__

#include "idlib/containers/List.h"
#include "idlib/Str.h"
#include "navigation/NavMesh.h"

#include <DetourNavMesh.h>
#include <DetourNavMeshQuery.h>

#define NAV_FILE_ID					"navMesh"
const int NAV_FILE_VERSION			= 1;

// flags of polygons
const unsigned short NAV_WALK		= BIT( 0 );
const unsigned short NAV_CLOSED		= BIT( 1 );

// Kinds of polygons. Doors and obstacles get others than the floor around them, so that the mesh is
// split there. The numbers are used in turn, so that two of them next to each other aren't merged
const int NAV_AREA_FLOOR			= 1;
const int NAV_AREA_FIRST_CLOSABLE	= 2;
const int NAV_AREA_LAST_CLOSABLE	= 61;

// Detour has the y axis pointing up
ID_INLINE void NavFromWorld( const idVec3 &v, float out[3] ) {
	out[0] = v.x;
	out[1] = v.z;
	out[2] = v.y;
}

ID_INLINE idVec3 NavToWorld( const float *v ) {
	return idVec3( v[0], v[2], v[1] );
}

// what a mesh is built from
typedef struct navPolygon_s {
	int						firstVert;
	int						numVerts;
	bool					floor;			// flat enough to stand on
	idBounds				bounds;
} navPolygon_t;

typedef struct navGeometry_s {
	idList<idVec3>			verts;
	idList<navPolygon_t>	polygons;
	idList<idBounds>		closable;		// doors and obstacles
	idBounds				bounds;
} navGeometry_t;

typedef struct navTile_s {
	unsigned char *			data;			// from dtAlloc
	int						size;
} navTile_t;

typedef struct navMeshData_s {
	dtNavMeshParams			parms;
	idList<navTile_t>		tiles;
} navMeshData_t;

							// returns false if there is no such type
bool						NavMesh_GetSettings( const char *type, navSettings_t &settings );
bool						NavMesh_LevelHasCharacters( const idMapFile *mapFile, const char *type );
							// of everything that changes the mesh
unsigned int				NavMesh_GetChecksum( const idMapFile *mapFile, const navSettings_t &settings );
void						NavMesh_GetGeometry( const idMapFile *mapFile, const navSettings_t &settings, navGeometry_t &geometry );
							// returns false if there is nothing to stand on
bool						NavMesh_Build( const navGeometry_t &geometry, const navSettings_t &settings, navMeshData_t &data );
void						NavMesh_FreeData( navMeshData_t &data );

class idNavMeshLocal : public idNavMesh {
public:
							idNavMeshLocal( void );
	virtual					~idNavMeshLocal( void );

	virtual bool			Init( const idMapFile *mapFile, const char *type, bool force );
	virtual void			Shutdown( void );
	virtual const navSettings_t *GetSettings( void ) const;
	virtual void			PrintStats( void ) const;
	virtual int				FindArea( const idVec3 &origin, const idBounds &bounds, bool allowClosed = false ) const;
	virtual void			PushPointIntoArea( int areaNum, idVec3 &point ) const;
	virtual idVec3			AreaCenter( int areaNum ) const;
	virtual int				GetAreaVertices( int areaNum, idVec3 verts[MAX_NAV_AREA_VERTS] ) const;
	virtual int				GetAreas( const idBounds &bounds, int *areaNums, int maxAreas ) const;
	virtual void			SetAreasClosed( const idBounds &bounds, bool closed );
	virtual bool			IsAreaClosed( int areaNum ) const;
	virtual bool			FindPath( navPath_t &path, int areaNum, const idVec3 &origin, int goalAreaNum, const idVec3 &goalOrigin ) const;
	virtual bool			FindNearestGoal( navGoal_t &goal, int areaNum, const idVec3 &origin, const idVec3 &target, const idBounds &obstacle, idNavGoalCallback &callback ) const;
	virtual int				GetWallEdges( int areaNum, const idBounds &bounds, navEdge_t *edges, int maxEdges ) const;

private:
	typedef struct corridor_s {
		dtPolyRef			start;
		dtPolyRef			goal;
		bool				reachable;
		int					lastUsed;
		idList<dtPolyRef>	polys;
	} corridor_t;

	idStr					type;
	navSettings_t			settings;
	dtNavMesh *				mesh;			// NULL if there is no mesh
	dtNavMeshQuery *		query;
	dtQueryFilter			openFilter;		// without closed areas
	dtQueryFilter			anyFilter;
	idList<idBounds>		closedBounds;

							// Characters ask for almost the same path in every frame, so the last ones are kept
	mutable idList<corridor_t *> corridors;
	mutable int				corridorTime;

private:
	bool					Create( const navMeshData_t &data );
	const corridor_t *		FindCorridor( dtPolyRef start, const float startPos[3], dtPolyRef goal, const float goalPos[3] ) const;
	bool					GetPoly( int areaNum, const dtMeshTile *&tile, const dtPoly *&poly ) const;
};

#endif /* !__NAVMESH_LOCAL_H__ */
