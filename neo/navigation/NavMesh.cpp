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
#include "idlib/containers/HashIndex.h"
#include "idlib/MapFile.h"
#include "idlib/Timer.h"
#include "framework/Common.h"
#include "framework/DeclManager.h"
#include "framework/File.h"
#include "framework/FileSystem.h"
#include "cm/CollisionModel.h"

#include "navigation/NavMesh_local.h"

#include <DetourAlloc.h>
#include <DetourCommon.h>

const int		MAX_QUERY_NODES			= 16384;
const int		MAX_CORRIDORS			= 64;
const int		MAX_CORRIDOR_POLYS		= 4096;
const int		MAX_STRAIGHT_CORNERS	= 256;
const float		CORNER_REACHED_DIST		= 4.0f;

// how much longer a path may be to stay away from the target in FindNearestGoal()
const float		TARGET_AVOIDANCE		= 3.0f;

/*
================
GetFileName

The tools recognize these files by the start of their extension
================
*/
static idStr GetFileName( const idMapFile *mapFile, const char *type ) {
	idStr extension = va( "nav_%s", type );
	idStr fileName = mapFile->GetName();

	for ( int i = 0; i < extension.Length(); i++ ) {
		if ( extension[i] == '/' ) {
			extension[i] = '_';
		}
	}
	fileName.SetFileExtension( extension );
	return fileName;
}

/*
================
ReadHeader

Returns false if the file is missing or doesn't fit the level
================
*/
static bool ReadHeader( idFile *file, unsigned int checksum ) {
	char id[ sizeof( NAV_FILE_ID ) ];
	int version = 0;
	unsigned int fileChecksum = 0;

	return file->Read( id, sizeof( id ) ) == sizeof( id )
			&& memcmp( id, NAV_FILE_ID, sizeof( id ) ) == 0
			&& file->ReadInt( version ) && version == NAV_FILE_VERSION
			&& file->ReadUnsignedInt( fileChecksum ) && fileChecksum == checksum;
}

/*
================
ReadMeshFile
================
*/
static bool ReadMeshFile( const char *fileName, unsigned int checksum, navMeshData_t &data ) {
	idFile *file = fileSystem->OpenFileRead( fileName );
	int numTiles = 0;
	bool valid;

	data.tiles.Clear();
	if ( !file ) {
		return false;
	}

	valid = ReadHeader( file, checksum );
	if ( valid ) {
		for ( int i = 0; i < 3; i++ ) {
			file->ReadFloat( data.parms.orig[i] );
		}
		file->ReadFloat( data.parms.tileWidth );
		file->ReadFloat( data.parms.tileHeight );
		file->ReadInt( data.parms.maxTiles );
		file->ReadInt( data.parms.maxPolys );
		file->ReadInt( numTiles );
		for ( int i = 0; i < numTiles && valid; i++ ) {
			navTile_t tile;

			tile.size = 0;
			file->ReadInt( tile.size );
			if ( tile.size <= 0 || tile.size > file->Length() - file->Tell() ) {
				valid = false;
				break;
			}
			tile.data = (unsigned char *)dtAlloc( tile.size, DT_ALLOC_PERM );
			valid = ( file->Read( tile.data, tile.size ) == tile.size );
			data.tiles.Append( tile );
		}
		if ( !valid ) {
			common->Warning( "%s is damaged", fileName );
			NavMesh_FreeData( data );
		}
	}
	fileSystem->CloseFile( file );

	return valid;
}

/*
================
WriteMeshFile
================
*/
static bool WriteMeshFile( const char *fileName, unsigned int checksum, const navMeshData_t &data ) {
	idFile *file = fileSystem->OpenFileWrite( fileName, "fs_devpath" );

	if ( !file ) {
		common->Warning( "couldn't write %s", fileName );
		return false;
	}
	file->Write( NAV_FILE_ID, sizeof( NAV_FILE_ID ) );
	file->WriteInt( NAV_FILE_VERSION );
	file->WriteUnsignedInt( checksum );
	for ( int i = 0; i < 3; i++ ) {
		file->WriteFloat( data.parms.orig[i] );
	}
	file->WriteFloat( data.parms.tileWidth );
	file->WriteFloat( data.parms.tileHeight );
	file->WriteInt( data.parms.maxTiles );
	file->WriteInt( data.parms.maxPolys );
	file->WriteInt( data.tiles.Num() );
	for ( int i = 0; i < data.tiles.Num(); i++ ) {
		file->WriteInt( data.tiles[i].size );
		file->Write( data.tiles[i].data, data.tiles[i].size );
	}
	fileSystem->CloseFile( file );

	return true;
}

/*
================
CountPolygons
================
*/
static int CountPolygons( const navMeshData_t &data ) {
	int count = 0;

	for ( int i = 0; i < data.tiles.Num(); i++ ) {
		count += reinterpret_cast<const dtMeshHeader *>( data.tiles[i].data )->polyCount;
	}
	return count;
}

/*
================
BuildMesh
================
*/
static bool BuildMesh( const idMapFile *mapFile, const char *type, const navSettings_t &settings, navMeshData_t &data ) {
	navGeometry_t geometry;
	idTimer timer;

	timer.Start();
	NavMesh_GetGeometry( mapFile, settings, geometry );
	if ( !NavMesh_Build( geometry, settings, data ) ) {
		common->Warning( "%s has no floor that %s can stand on", mapFile->GetName(), type );
		return false;
	}
	timer.Stop();
	common->Printf( "built %s: %d areas in %d tiles from %d polygons, %u msec\n", GetFileName( mapFile, type ).c_str(),
			CountPolygons( data ), data.tiles.Num(), geometry.polygons.Num(), (unsigned int)timer.Milliseconds() );
	return true;
}

/*
===============================================================================

	idNavMeshLocal

===============================================================================
*/

/*
================
idNavMeshLocal::idNavMeshLocal
================
*/
idNavMeshLocal::idNavMeshLocal( void ) {
	mesh = NULL;
	query = NULL;
	corridorTime = 0;
	openFilter.setIncludeFlags( NAV_WALK );
	openFilter.setExcludeFlags( NAV_CLOSED );
	anyFilter.setIncludeFlags( NAV_WALK );
	anyFilter.setExcludeFlags( 0 );
}

/*
================
idNavMeshLocal::~idNavMeshLocal
================
*/
idNavMeshLocal::~idNavMeshLocal( void ) {
	Shutdown();
}

/*
================
idNavMeshLocal::Shutdown
================
*/
void idNavMeshLocal::Shutdown( void ) {
	dtFreeNavMeshQuery( query );
	dtFreeNavMesh( mesh );
	query = NULL;
	mesh = NULL;
	corridors.DeleteContents( true );
	closedBounds.Clear();
}

/*
================
idNavMeshLocal::Init
================
*/
bool idNavMeshLocal::Init( const idMapFile *mapFile, const char *_type, bool force ) {
	const idDeclNavigation *decl = static_cast<const idDeclNavigation *>( declManager->FindType( idDeclNavigation::DeclType(), _type, false ) );
	navMeshData_t data;

	Shutdown();

	if ( !decl ) {
		common->Warning( "there is no navigation '%s'", _type );
		return false;
	}
	type = _type;
	settings = decl->GetSettings();
	if ( !force && !NavMesh_LevelHasCharacters( mapFile, type ) ) {
		return false;
	}

	const idStr fileName = GetFileName( mapFile, type );
	if ( ReadMeshFile( fileName, NavMesh_GetChecksum( mapFile, settings ), data ) ) {
		common->Printf( "loaded %s: %d areas\n", fileName.c_str(), CountPolygons( data ) );
	} else if ( !BuildMesh( mapFile, type, settings, data ) ) {
		return false;
	}

	if ( !Create( data ) ) {
		common->Warning( "couldn't use the navigation of %s", fileName.c_str() );
		Shutdown();
		return false;
	}
	return true;
}

/*
================
idNavMeshLocal::Create

The mesh owns the tiles afterwards
================
*/
bool idNavMeshLocal::Create( const navMeshData_t &data ) {
	bool valid;

	mesh = dtAllocNavMesh();
	query = dtAllocNavMeshQuery();

	valid = dtStatusSucceed( mesh->init( &data.parms ) );
	for ( int i = 0; i < data.tiles.Num(); i++ ) {
		if ( !valid || dtStatusFailed( mesh->addTile( data.tiles[i].data, data.tiles[i].size, DT_TILE_FREE_DATA, 0, NULL ) ) ) {
			dtFree( data.tiles[i].data );
			valid = false;
		}
	}
	return valid && dtStatusSucceed( query->init( mesh, MAX_QUERY_NODES ) );
}

/*
================
idNavMeshLocal::GetSettings
================
*/
const navSettings_t *idNavMeshLocal::GetSettings( void ) const {
	return mesh ? &settings : NULL;
}

/*
================
idNavMeshLocal::PrintStats
================
*/
void idNavMeshLocal::PrintStats( void ) const {
	int numTiles = 0, numAreas = 0, numBytes = 0;

	if ( !mesh ) {
		common->Printf( "%s: not in this level\n", type.c_str() );
		return;
	}
	for ( int i = 0; i < mesh->getMaxTiles(); i++ ) {
		const dtMeshTile *tile = const_cast<const dtNavMesh *>( mesh )->getTile( i );

		if ( tile->header ) {
			numTiles++;
			numAreas += tile->header->polyCount;
			numBytes += tile->dataSize;
		}
	}
	common->Printf( "%s: %d areas in %d tiles, %d KB, %d closed doors and obstacles\n", type.c_str(), numAreas, numTiles, numBytes >> 10, closedBounds.Num() );
}

/*
================
idNavMeshLocal::GetPoly
================
*/
bool idNavMeshLocal::GetPoly( int areaNum, const dtMeshTile *&tile, const dtPoly *&poly ) const {
	return mesh && areaNum && dtStatusSucceed( mesh->getTileAndPolyByRef( areaNum, &tile, &poly ) );
}

/*
================
idNavMeshLocal::FindArea
================
*/
int idNavMeshLocal::FindArea( const idVec3 &origin, const idBounds &bounds, bool allowClosed ) const {
	const idVec3 extents = ( bounds[1] - bounds[0] ) * 0.5f;
	float center[3], halfExtents[3], nearest[3];
	dtPolyRef ref = 0;

	if ( !mesh ) {
		return 0;
	}
	NavFromWorld( origin + bounds.GetCenter(), center );
	NavFromWorld( extents, halfExtents );

	// Detour measures the distance from the middle of the box, but the floor under the origin is what counts
	dtPolyRef refs[256];
	int numRefs = 0;
	float bestDist = idMath::INFINITY;
	float point[3];

	NavFromWorld( origin, point );
	query->queryPolygons( center, halfExtents, allowClosed ? &anyFilter : &openFilter, refs, &numRefs, sizeof( refs ) / sizeof( refs[0] ) );
	for ( int i = 0; i < numRefs; i++ ) {
		bool over = false;

		if ( dtStatusFailed( query->closestPointOnPoly( refs[i], point, nearest, &over ) ) ) {
			continue;
		}
		const idVec3 delta = NavToWorld( nearest ) - origin;
		if ( delta.x < bounds[0].x || delta.x > bounds[1].x || delta.y < bounds[0].y || delta.y > bounds[1].y
				|| delta.z < bounds[0].z || delta.z > bounds[1].z ) {
			continue;
		}
		const float dist = delta.LengthSqr();
		if ( dist < bestDist ) {
			bestDist = dist;
			ref = refs[i];
		}
	}
	return ref;
}

/*
================
idNavMeshLocal::PushPointIntoArea
================
*/
void idNavMeshLocal::PushPointIntoArea( int areaNum, idVec3 &point ) const {
	float pos[3], closest[3];
	bool over = false;

	if ( !mesh || !areaNum ) {
		return;
	}
	NavFromWorld( point, pos );
	if ( dtStatusSucceed( query->closestPointOnPoly( areaNum, pos, closest, &over ) ) && !over ) {
		const idVec3 inside = NavToWorld( closest );

		point.x = inside.x;
		point.y = inside.y;
		if ( idMath::Fabs( point.z - inside.z ) > settings.maxStepHeight ) {
			point.z = inside.z;
		}
	}
}

/*
================
idNavMeshLocal::GetAreaVertices
================
*/
int idNavMeshLocal::GetAreaVertices( int areaNum, idVec3 verts[MAX_NAV_AREA_VERTS] ) const {
	const dtMeshTile *tile;
	const dtPoly *poly;

	if ( !GetPoly( areaNum, tile, poly ) ) {
		return 0;
	}
	for ( int i = 0; i < poly->vertCount; i++ ) {
		verts[i] = NavToWorld( &tile->verts[ poly->verts[i] * 3 ] );
	}
	return poly->vertCount;
}

/*
================
idNavMeshLocal::AreaCenter
================
*/
idVec3 idNavMeshLocal::AreaCenter( int areaNum ) const {
	idVec3 verts[MAX_NAV_AREA_VERTS];
	const int numVerts = GetAreaVertices( areaNum, verts );
	idVec3 center = vec3_origin;
	float pos[3];

	if ( !numVerts ) {
		return center;
	}
	for ( int i = 0; i < numVerts; i++ ) {
		center += verts[i];
	}
	center /= numVerts;

	NavFromWorld( center, pos );
	query->getPolyHeight( areaNum, pos, &center.z );
	return center;
}

/*
================
idNavMeshLocal::GetAreas
================
*/
int idNavMeshLocal::GetAreas( const idBounds &bounds, int *areaNums, int maxAreas ) const {
	idList<dtPolyRef> refs;
	float center[3], halfExtents[3];
	int numRefs = 0;

	if ( !mesh || maxAreas <= 0 ) {
		return 0;
	}
	NavFromWorld( bounds.GetCenter(), center );
	NavFromWorld( ( bounds[1] - bounds[0] ) * 0.5f, halfExtents );
	refs.SetNum( maxAreas );
	query->queryPolygons( center, halfExtents, &anyFilter, refs.Ptr(), &numRefs, maxAreas );
	for ( int i = 0; i < numRefs; i++ ) {
		areaNums[i] = refs[i];
	}
	return numRefs;
}

/*
================
idNavMeshLocal::IsAreaClosed
================
*/
bool idNavMeshLocal::IsAreaClosed( int areaNum ) const {
	const dtMeshTile *tile;
	const dtPoly *poly;

	return GetPoly( areaNum, tile, poly ) && ( poly->flags & NAV_CLOSED ) != 0;
}

/*
================
idNavMeshLocal::SetAreasClosed

Several things can close the same area, so it only opens again when none of them does
================
*/
void idNavMeshLocal::SetAreasClosed( const idBounds &bounds, bool closed ) {
	int areaNums[256];

	if ( !mesh ) {
		return;
	}
	if ( closed ) {
		closedBounds.Append( bounds );
	} else {
		int i;
		for ( i = 0; i < closedBounds.Num(); i++ ) {
			if ( closedBounds[i].Compare( bounds, 0.1f ) ) {
				break;
			}
		}
		if ( i >= closedBounds.Num() ) {
			return;
		}
		closedBounds.RemoveIndex( i );
	}

	// as large as in idNavTileBuilder::MarkClosable()
	const idBounds expanded( bounds[0] - settings.maxs, bounds[1] - settings.mins );
	const int numAreas = GetAreas( expanded, areaNums, sizeof( areaNums ) / sizeof( areaNums[0] ) );
	for ( int i = 0; i < numAreas; i++ ) {
		const dtMeshTile *tile;
		const dtPoly *poly;

		if ( !GetPoly( areaNums[i], tile, poly ) || poly->getArea() < NAV_AREA_FIRST_CLOSABLE ) {
			continue;
		}
		const idVec3 center = AreaCenter( areaNums[i] );
		unsigned short flags = NAV_WALK;
		for ( int j = 0; j < closedBounds.Num(); j++ ) {
			const idBounds other( closedBounds[j][0] - settings.maxs, closedBounds[j][1] - settings.mins );

			if ( other.Expand( settings.cellSize ).ContainsPoint( center ) ) {
				flags |= NAV_CLOSED;
				break;
			}
		}
		mesh->setPolyFlags( areaNums[i], flags );
	}

	corridors.DeleteContents( true );
}

/*
================
idNavMeshLocal::FindCorridor

Finds the areas that lead to the goal. Goals that can't be reached are kept as well,
because finding that out takes the longest.
================
*/
const idNavMeshLocal::corridor_t *idNavMeshLocal::FindCorridor( dtPolyRef start, const float startPos[3], dtPolyRef goal, const float goalPos[3] ) const {
	corridor_t *corridor = NULL;
	int numPolys = 0;

	corridorTime++;
	for ( int i = 0; i < corridors.Num(); i++ ) {
		if ( corridors[i]->start == start && corridors[i]->goal == goal ) {
			corridors[i]->lastUsed = corridorTime;
			return corridors[i];
		}
	}

	if ( corridors.Num() < MAX_CORRIDORS ) {
		corridor = new corridor_t;
		corridors.Append( corridor );
	} else {
		corridor = corridors[0];
		for ( int i = 1; i < corridors.Num(); i++ ) {
			if ( corridors[i]->lastUsed < corridor->lastUsed ) {
				corridor = corridors[i];
			}
		}
	}

	idList<dtPolyRef> polys;
	polys.SetNum( MAX_CORRIDOR_POLYS );
	const dtStatus status = query->findPath( start, goal, startPos, goalPos, &openFilter, polys.Ptr(), &numPolys, MAX_CORRIDOR_POLYS );

	corridor->start = start;
	corridor->goal = goal;
	corridor->lastUsed = corridorTime;
	corridor->reachable = dtStatusSucceed( status ) && numPolys > 0 && polys[ numPolys - 1 ] == goal;
	corridor->polys.Clear();
	if ( corridor->reachable ) {
		corridor->polys.SetNum( numPolys );
		memcpy( corridor->polys.Ptr(), polys.Ptr(), numPolys * sizeof( dtPolyRef ) );
	}
	return corridor;
}

/*
================
idNavMeshLocal::FindPath
================
*/
bool idNavMeshLocal::FindPath( navPath_t &path, int areaNum, const idVec3 &origin, int goalAreaNum, const idVec3 &goalOrigin ) const {
	float start[3], goal[3];
	float corners[MAX_STRAIGHT_CORNERS][3];
	int numCorners = 0;

	path.moveGoal = origin;
	path.numCorners = 0;
	path.length = 0.0f;

	if ( !mesh || !mesh->isValidPolyRef( areaNum ) || !mesh->isValidPolyRef( goalAreaNum ) || IsAreaClosed( goalAreaNum ) ) {
		return false;
	}

	NavFromWorld( origin, start );
	NavFromWorld( goalOrigin, goal );

	const corridor_t *corridor = FindCorridor( areaNum, start, goalAreaNum, goal );
	if ( !corridor->reachable ) {
		return false;
	}
	if ( dtStatusFailed( query->findStraightPath( start, goal, corridor->polys.Ptr(), corridor->polys.Num(), corners[0], NULL, NULL, &numCorners, MAX_STRAIGHT_CORNERS ) )
			|| numCorners < 1 ) {
		return false;
	}

	idVec3 last = origin;
	bool found = false;
	for ( int i = 0; i < numCorners; i++ ) {
		const bool isGoal = ( i == numCorners - 1 );
		// the height of the goal can be that of something that flies
		const idVec3 corner = isGoal && numCorners < MAX_STRAIGHT_CORNERS ? goalOrigin : NavToWorld( corners[i] );

		path.length += ( corner - last ).Length();
		last = corner;
		// the first one is the origin
		if ( !found && ( isGoal || ( corner.ToVec2() - origin.ToVec2() ).LengthSqr() > Square( CORNER_REACHED_DIST ) ) ) {
			path.moveGoal = corner;
			found = true;
		}
		if ( found && path.numCorners < MAX_NAV_CORNERS ) {
			path.corners[ path.numCorners++ ] = corner;
		}
	}
	return true;
}

/*
================
DistanceToSegment
================
*/
static float DistanceToSegment( const idVec3 &point, const idVec3 &start, const idVec3 &end ) {
	const idVec3 dir = end - start;
	const float lengthSqr = dir.LengthSqr();
	const float fraction = lengthSqr > 0.0f ? idMath::ClampFloat( 0.0f, 1.0f, ( ( point - start ) * dir ) / lengthSqr ) : 0.0f;

	return ( point - ( start + dir * fraction ) ).Length();
}

/*
================
idNavMeshLocal::FindNearestGoal

Visits the areas in the order of their distance from the origin
================
*/
bool idNavMeshLocal::FindNearestGoal( navGoal_t &goal, int areaNum, const idVec3 &origin, const idVec3 &target, const idBounds &obstacle, idNavGoalCallback &callback ) const {
	typedef struct node_s {
		dtPolyRef			ref;
		idVec3				point;			// where the path enters the area
		float				cost;
		bool				visited;
	} node_t;

	const float targetDist = ( target - origin ).Length();
	idList<node_t> nodes;
	idList<int> heap;						// numbers of nodes, the parent of i is ( i - 1 ) / 2 and never costs more
	idHashIndex hash;

	goal.areaNum = areaNum;
	goal.origin = origin;
	if ( !mesh || !mesh->isValidPolyRef( areaNum ) ) {
		return false;
	}
	if ( callback.TestArea( this, areaNum ) ) {
		goal.origin = AreaCenter( areaNum );
		return true;
	}

	const idBounds expanded( obstacle[0] - settings.maxs, obstacle[1] - settings.mins );

	nodes.SetGranularity( 256 );
	heap.SetGranularity( 256 );

	node_t first;
	first.ref = areaNum;
	first.point = origin;
	first.cost = 0.0f;
	first.visited = false;
	hash.Add( areaNum, nodes.Append( first ) );
	heap.Append( 0 );

	while ( heap.Num() ) {
		// a node is in the heap again after a shorter way to it was found
		const int nodeNum = heap[0];
		const int last = heap[ heap.Num() - 1 ];
		heap.SetNum( heap.Num() - 1, false );
		if ( heap.Num() ) {
			int i = 0;
			for ( int child = 1; child < heap.Num(); child = i * 2 + 1 ) {
				if ( child + 1 < heap.Num() && nodes[ heap[child + 1] ].cost < nodes[ heap[child] ].cost ) {
					child++;
				}
				if ( nodes[last].cost <= nodes[ heap[child] ].cost ) {
					break;
				}
				heap[i] = heap[child];
				i = child;
			}
			heap[i] = last;
		}
		if ( nodes[nodeNum].visited ) {
			continue;
		}
		nodes[nodeNum].visited = true;
		const node_t node = nodes[nodeNum];

		if ( nodeNum != 0 && callback.TestArea( this, node.ref ) ) {
			goal.areaNum = node.ref;
			goal.origin = AreaCenter( node.ref );
			return true;
		}

		const dtMeshTile *tile;
		const dtPoly *poly;
		if ( !GetPoly( node.ref, tile, poly ) ) {
			continue;
		}
		for ( unsigned int linkNum = poly->firstLink; linkNum != DT_NULL_LINK; linkNum = tile->links[linkNum].next ) {
			const dtLink &link = tile->links[linkNum];

			if ( !link.ref || IsAreaClosed( link.ref ) ) {
				continue;
			}

			// the middle of the opening between the areas, which is only a part of the edge at the border of a tile
			const idVec3 edgeStart = NavToWorld( &tile->verts[ poly->verts[link.edge] * 3 ] );
			const idVec3 edgeEnd = NavToWorld( &tile->verts[ poly->verts[( link.edge + 1 ) % poly->vertCount] * 3 ] );
			const float middle = ( link.side != 0xff ) ? ( link.bmin + link.bmax ) * ( 0.5f / 255.0f ) : 0.5f;
			const idVec3 point = edgeStart + ( edgeEnd - edgeStart ) * middle;

			if ( expanded.LineIntersection( node.point, point ) ) {
				continue;
			}
			float cost = node.cost + ( point - node.point ).Length();
			const float dist = DistanceToSegment( target, node.point, point );
			if ( dist < targetDist ) {
				cost += ( targetDist - dist ) * TARGET_AVOIDANCE;
			}

			int next;
			for ( next = hash.First( link.ref ); next != -1; next = hash.Next( next ) ) {
				if ( nodes[next].ref == link.ref ) {
					break;
				}
			}
			if ( next == -1 ) {
				node_t added;
				added.ref = link.ref;
				added.visited = false;
				next = nodes.Append( added );
				hash.Add( link.ref, next );
			} else if ( nodes[next].visited || nodes[next].cost <= cost ) {
				continue;
			}
			nodes[next].point = point;
			nodes[next].cost = cost;

			int i = heap.Append( next );
			while ( i > 0 && nodes[ heap[( i - 1 ) / 2] ].cost > cost ) {
				heap[i] = heap[( i - 1 ) / 2];
				i = ( i - 1 ) / 2;
			}
			heap[i] = next;
		}
	}
	return false;
}

/*
================
idNavMeshLocal::GetWallEdges
================
*/
int idNavMeshLocal::GetWallEdges( int areaNum, const idBounds &bounds, navEdge_t *edges, int maxEdges ) const {
	const int MAX_VISITED = 256;
	const int MAX_SEGMENTS = 32;
	dtPolyRef visited[MAX_VISITED];
	int numVisited = 0;
	int numEdges = 0;

	if ( !mesh || !mesh->isValidPolyRef( areaNum ) ) {
		return 0;
	}

	visited[numVisited++] = areaNum;
	for ( int i = 0; i < numVisited; i++ ) {
		float segments[MAX_SEGMENTS][6];
		dtPolyRef neighbours[MAX_SEGMENTS];
		int numSegments = 0;

		const idVec3 center = AreaCenter( visited[i] );

		query->getPolyWallSegments( visited[i], &openFilter, segments[0], neighbours, &numSegments, MAX_SEGMENTS );
		for ( int j = 0; j < numSegments; j++ ) {
			navEdge_t edge;
			edge.start = NavToWorld( &segments[j][0] );
			edge.end = NavToWorld( &segments[j][3] );
			if ( ( edge.end.x - edge.start.x ) * ( center.y - edge.start.y ) > ( edge.end.y - edge.start.y ) * ( center.x - edge.start.x ) ) {
				idSwap( edge.start, edge.end );
			}

			if ( !bounds.LineIntersection( edge.start, edge.end ) ) {
				continue;
			}
			if ( !neighbours[j] ) {
				if ( numEdges < maxEdges ) {
					edges[numEdges++] = edge;
				}
				continue;
			}
			int k;
			for ( k = 0; k < numVisited; k++ ) {
				if ( visited[k] == neighbours[j] ) {
					break;
				}
			}
			if ( k >= numVisited && numVisited < MAX_VISITED ) {
				visited[numVisited++] = neighbours[j];
			}
		}
	}

	// put each edge after the one that ends where it starts
	for ( int i = 0; i < numEdges - 1; i++ ) {
		for ( int j = i + 1; j < numEdges; j++ ) {
			if ( edges[j].start.Compare( edges[i].end, 0.1f ) ) {
				idSwap( edges[i + 1], edges[j] );
				break;
			}
		}
	}
	return numEdges;
}

/*
===============================================================================

	idNavMeshManager

===============================================================================
*/

class idNavMeshManagerLocal : public idNavMeshManager {
public:
	virtual idNavMesh *		AllocNavMesh( void ) { return new idNavMeshLocal; }
	virtual void			FreeNavMesh( idNavMesh *navMesh ) { delete navMesh; }
	virtual bool			CompileLevel( const idMapFile *mapFile, bool force );
};

static idNavMeshManagerLocal	navMeshManagerLocal;
idNavMeshManager *				navMeshManager = &navMeshManagerLocal;

/*
================
idNavMeshManagerLocal::CompileLevel
================
*/
bool idNavMeshManagerLocal::CompileLevel( const idMapFile *mapFile, bool force ) {
	bool succeeded = true;
	bool loaded = false;

	for ( int i = 0; i < declManager->GetNumDecls( idDeclNavigation::DeclType() ); i++ ) {
		const idDeclNavigation *decl = static_cast<const idDeclNavigation *>( declManager->DeclByIndex( idDeclNavigation::DeclType(), i ) );
		const char *type = decl->GetName();
		const idStr fileName = GetFileName( mapFile, type );
		const navSettings_t &settings = decl->GetSettings();
		navMeshData_t data;

		if ( !NavMesh_LevelHasCharacters( mapFile, type ) ) {
			common->Printf( "no characters use %s\n", type );
			continue;
		}

		const unsigned int checksum = NavMesh_GetChecksum( mapFile, settings );
		if ( !force && ReadMeshFile( fileName, checksum, data ) ) {
			NavMesh_FreeData( data );
			common->Printf( "%s is up to date\n", fileName.c_str() );
			continue;
		}

		if ( !loaded ) {
			collisionModelManager->LoadMap( mapFile );
			loaded = true;
		}
		if ( BuildMesh( mapFile, type, settings, data ) ) {
			succeeded &= WriteMeshFile( fileName, checksum, data );
			NavMesh_FreeData( data );
		} else {
			succeeded = false;
		}
	}
	if ( loaded ) {
		collisionModelManager->FreeMap();
	}
	return succeeded;
}
