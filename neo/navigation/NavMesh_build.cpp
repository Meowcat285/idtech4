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
#include "idlib/hashing/CRC32.h"
#include "idlib/MapFile.h"
#include "framework/Common.h"
#include "framework/DeclEntityDef.h"
#include "framework/DeclManager.h"
#include "cm/CollisionModel.h"
#include "renderer/Material.h"

#include "navigation/NavMesh_local.h"

#include <DetourAlloc.h>
#include <DetourNavMeshBuilder.h>
#include <Recast.h>

/*
===============================================================================

	Builds navigation meshes.

	Recast draws the polygons of the level into a grid of columns, looks for the
	tops of those that a character has enough space on, and turns them into
	polygons again. This is done for one tile after the other.

===============================================================================
*/

const int		MAX_GRID_HEIGHT		= 8000;		// below RC_SPAN_MAX_HEIGHT
const float		CELL_HEIGHT			= 1.0f;

// kinds of things that the mesh depends on
typedef enum {
	NAV_PIECE_SOLID,
	NAV_PIECE_CLOSABLE
} navPieceType_t;

typedef struct navPiece_s {
	navPieceType_t			type;
	idStr					model;			// "worldMap" for the brushes of the world
	bool					box;			// use the bounds instead of the model
	idBounds				bounds;
	idVec3					origin;
	idMat3					axis;
} navPiece_t;

/*
================
FindEntityDef
================
*/
static const idDict *FindEntityDef( const char *name ) {
	const idDeclEntityDef *decl = static_cast<const idDeclEntityDef *>( declManager->FindType( DECL_ENTITYDEF, name, false ) );
	return decl ? &decl->dict : NULL;
}

/*
================
FindKey

The keys of an entity in a level come before those of its entityDef
================
*/
static const char *FindKey( const idDict &epairs, const idDict *def, const char *key, const char *defaultValue = "" ) {
	const idKeyValue *kv = epairs.FindKey( key );

	if ( !kv && def ) {
		kv = def->FindKey( key );
	}
	return kv ? kv->GetValue().c_str() : defaultValue;
}

/*
================
NavMesh_GetSettings
================
*/
bool NavMesh_GetSettings( const char *type, navSettings_t &settings ) {
	const idDict *def = FindEntityDef( type );

	if ( !def ) {
		common->Warning( "there is no entityDef for the navigation type '%s'", type );
		return false;
	}

	def->GetVector( "mins", "-16 -16 0", settings.bounds[0] );
	def->GetVector( "maxs", "16 16 72", settings.bounds[1] );
	settings.maxStepHeight = def->GetFloat( "maxStepHeight", "18" );
	settings.minFloorCos = def->GetFloat( "minFloorCos", "0.7" );
	settings.ledgeDistance = def->GetFloat( "ledgeDistance", "8" );
	settings.cellSize = def->GetFloat( "cellSize", "2" );
	settings.tileSize = def->GetFloat( "tileSize", "512" );

	if ( settings.bounds.IsCleared() || settings.bounds[1].x <= 0.0f || settings.bounds[1].z <= 0.0f ) {
		common->Warning( "the navigation type '%s' has no valid size", type );
		return false;
	}
	if ( settings.cellSize < 0.5f ) {
		common->Warning( "the cellSize of the navigation type '%s' has to be 0.5 or more", type );
		settings.cellSize = 0.5f;
	}
	// a tile has 16 to 1024 cells on each side
	settings.tileSize = idMath::ClampFloat( settings.cellSize * 16.0f, settings.cellSize * 1024.0f, settings.tileSize );

	return true;
}

/*
================
NavMesh_LevelHasCharacters
================
*/
bool NavMesh_LevelHasCharacters( const idMapFile *mapFile, const char *type ) {
	for ( int i = 1; i < mapFile->GetNumEntities(); i++ ) {
		const idDict &epairs = mapFile->GetEntity( i )->epairs;

		if ( idStr::Icmp( FindKey( epairs, FindEntityDef( epairs.GetString( "classname" ) ), "navigation" ), type ) == 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
IsPrefabPresent

Prefabs that aren't there when the level starts are left out
================
*/
static bool IsPrefabPresent( const idMapFile *mapFile, int prefab ) {
	for ( ; prefab != -1; prefab = mapFile->GetPrefab( prefab ).parent ) {
		if ( !mapFile->GetPrefab( prefab ).enabled ) {
			return false;
		}
	}
	return true;
}

/*
================
GetPlacement
================
*/
static void GetPlacement( const idDict &epairs, navPiece_t &piece ) {
	epairs.GetVector( "origin", "0 0 0", piece.origin );
	if ( !epairs.GetMatrix( "rotation", "1 0 0 0 1 0 0 0 1", piece.axis ) ) {
		const float angle = epairs.GetFloat( "angle" );

		if ( angle != 0.0f ) {
			piece.axis = idAngles( 0.0f, angle, 0.0f ).ToMat3();
		} else {
			piece.axis.Identity();
		}
	}
}

/*
================
GetPieces

Everything that doesn't move, and the places that can be closed
================
*/
static void GetPieces( const idMapFile *mapFile, idList<navPiece_t> &pieces ) {
	navPiece_t world;

	world.type = NAV_PIECE_SOLID;
	world.model = "worldMap";
	world.box = false;
	world.origin.Zero();
	world.axis.Identity();
	pieces.Append( world );

	for ( int i = 1; i < mapFile->GetNumEntities(); i++ ) {
		const idMapEntity *mapEnt = mapFile->GetEntity( i );
		const idDict &epairs = mapEnt->epairs;
		const idDict *def = FindEntityDef( epairs.GetString( "classname" ) );
		const char *spawnClass = FindKey( epairs, def, "spawnclass" );
		navPiece_t piece;

		if ( !mapEnt->HasGeometry() ) {
			continue;
		}

		if ( idStr::Icmp( spawnClass, "idStaticEntity" ) == 0 ) {
			if ( !atoi( FindKey( epairs, def, "solid" ) ) || atoi( FindKey( epairs, def, "hide" ) )
					|| atoi( FindKey( epairs, def, "noclipmodel" ) ) || !IsPrefabPresent( mapFile, mapEnt->prefab ) ) {
				continue;
			}
			piece.type = NAV_PIECE_SOLID;
		} else if ( idStr::Icmp( spawnClass, "idDoor" ) == 0 || idStr::Icmp( spawnClass, "idFuncNavObstacle" ) == 0 ) {
			// also in prefabs that appear later
			piece.type = NAV_PIECE_CLOSABLE;
		} else {
			continue;
		}

		// the same order as in idEntity::InitDefaultPhysics()
		const char *mins = FindKey( epairs, def, "mins" );
		const char *maxs = FindKey( epairs, def, "maxs" );
		const char *size = FindKey( epairs, def, "size" );
		piece.model = FindKey( epairs, def, "clipmodel" );
		piece.box = false;
		if ( !piece.model.Length() ) {
			if ( *mins && *maxs ) {
				piece.box = true;
				sscanf( mins, "%f %f %f", &piece.bounds[0].x, &piece.bounds[0].y, &piece.bounds[0].z );
				sscanf( maxs, "%f %f %f", &piece.bounds[1].x, &piece.bounds[1].y, &piece.bounds[1].z );
			} else if ( *size ) {
				idVec3 dimensions( 0.0f, 0.0f, 0.0f );
				piece.box = true;
				sscanf( size, "%f %f %f", &dimensions.x, &dimensions.y, &dimensions.z );
				piece.bounds[0].Set( dimensions.x * -0.5f, dimensions.y * -0.5f, 0.0f );
				piece.bounds[1].Set( dimensions.x * 0.5f, dimensions.y * 0.5f, dimensions.z );
			} else {
				piece.model = FindKey( epairs, def, "model" );
				if ( !piece.model.Length() ) {
					piece.model = epairs.GetString( "name" );
				}
			}
		}
		GetPlacement( epairs, piece );
		if ( idStr::Icmp( spawnClass, "idDoor" ) == 0 && !*FindKey( epairs, def, "movedir" ) ) {
			// here the angle is the direction that it opens to, see idDoor::Spawn()
			epairs.GetMatrix( "prefab_rotation", "1 0 0 0 1 0 0 0 1", piece.axis );
		}
		pieces.Append( piece );
	}

	for ( int i = 0; i < mapFile->GetNumModels(); i++ ) {
		const idMapEntity *mapEnt = mapFile->GetModel( i );
		navPiece_t piece;

		if ( !mapEnt->epairs.GetBool( "solid", "1" ) || !IsPrefabPresent( mapFile, mapEnt->prefab ) ) {
			continue;
		}
		piece.type = NAV_PIECE_SOLID;
		piece.model = mapEnt->epairs.GetString( "clipmodel", mapEnt->epairs.GetString( "model" ) );
		piece.box = false;
		GetPlacement( mapEnt->epairs, piece );
		pieces.Append( piece );
	}
}

/*
================
NavMesh_GetChecksum
================
*/
unsigned int NavMesh_GetChecksum( const idMapFile *mapFile, const navSettings_t &settings ) {
	const unsigned int geometry = mapFile->GetGeometryCRC();
	const float values[] = {
		settings.bounds[0].x, settings.bounds[0].y, settings.bounds[0].z,
		settings.bounds[1].x, settings.bounds[1].y, settings.bounds[1].z,
		settings.maxStepHeight, settings.minFloorCos, settings.ledgeDistance, settings.cellSize, settings.tileSize
	};
	idList<navPiece_t> pieces;
	unsigned int crc;

	GetPieces( mapFile, pieces );

	CRC32_InitChecksum( crc );
	CRC32_UpdateChecksum( crc, &NAV_FILE_VERSION, sizeof( NAV_FILE_VERSION ) );
	CRC32_UpdateChecksum( crc, &geometry, sizeof( geometry ) );
	CRC32_UpdateChecksum( crc, values, sizeof( values ) );
	for ( int i = 0; i < pieces.Num(); i++ ) {
		const navPiece_t &piece = pieces[i];
		const int info[] = { piece.type, piece.box };

		CRC32_UpdateChecksum( crc, info, sizeof( info ) );
		CRC32_UpdateChecksum( crc, piece.model.c_str(), piece.model.Length() + 1 );
		if ( piece.box ) {
			CRC32_UpdateChecksum( crc, piece.bounds[0].ToFloatPtr(), sizeof( idBounds ) );
		}
		CRC32_UpdateChecksum( crc, piece.origin.ToFloatPtr(), sizeof( idVec3 ) );
		// sine and cosine have different last digits on other platforms
		for ( int j = 0; j < 9; j++ ) {
			const int rounded = idMath::FtoiFast( floorf( piece.axis.ToFloatPtr()[j] * 4096.0f + 0.5f ) );
			CRC32_UpdateChecksum( crc, &rounded, sizeof( rounded ) );
		}
	}
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
================
AddPolygon
================
*/
static void AddPolygon( const idVec3 *points, int numPoints, const idVec3 &normal, const navSettings_t &settings, navGeometry_t &geometry ) {
	navPolygon_t polygon;

	polygon.firstVert = geometry.verts.Num();
	polygon.numVerts = numPoints;
	polygon.floor = ( normal.z >= settings.minFloorCos );
	polygon.bounds.Clear();
	for ( int i = 0; i < numPoints; i++ ) {
		geometry.verts.Append( points[i] );
		polygon.bounds.AddPoint( points[i] );
	}
	geometry.polygons.Append( polygon );
	geometry.bounds.AddBounds( polygon.bounds );
}

/*
================
AddBox
================
*/
static void AddBox( const navPiece_t &piece, const navSettings_t &settings, navGeometry_t &geometry ) {
	for ( int i = 0; i < 3; i++ ) {
		const int j = ( i + 1 ) % 3;
		const int k = ( i + 2 ) % 3;

		for ( int side = 0; side < 2; side++ ) {
			idVec3 points[4];
			idVec3 normal( 0.0f, 0.0f, 0.0f );

			for ( int corner = 0; corner < 4; corner++ ) {
				idVec3 point;

				point[i] = piece.bounds[side][i];
				point[j] = piece.bounds[ corner == 1 || corner == 2 ][j];
				point[k] = piece.bounds[ corner >= 2 ][k];
				points[corner] = piece.origin + point * piece.axis;
			}
			normal[i] = side ? 1.0f : -1.0f;
			AddPolygon( points, 4, normal * piece.axis, settings, geometry );
		}
	}
}

/*
================
NavMesh_GetGeometry
================
*/
void NavMesh_GetGeometry( const idMapFile *mapFile, const navSettings_t &settings, navGeometry_t &geometry ) {
	const int contents = CONTENTS_SOLID | CONTENTS_MONSTERCLIP | CONTENTS_NAV_SOLID;
	idList<navPiece_t> pieces;
	idList<cmPolygonInfo_t> polygons;
	idList<idVec3> verts;

	geometry.verts.Clear();
	geometry.verts.SetGranularity( 4096 );
	geometry.polygons.Clear();
	geometry.polygons.SetGranularity( 1024 );
	geometry.closable.Clear();
	geometry.bounds.Clear();

	GetPieces( mapFile, pieces );

	for ( int i = 0; i < pieces.Num(); i++ ) {
		const navPiece_t &piece = pieces[i];
		cmHandle_t model = 0;

		if ( !piece.box && i > 0 ) {
			model = collisionModelManager->LoadModel( piece.model, false );
			if ( model <= 0 ) {
				continue;	// it has no collision in the game either
			}
		}

		if ( piece.type == NAV_PIECE_CLOSABLE ) {
			idBounds local = piece.bounds;
			idBounds bounds;

			if ( !piece.box ) {
				collisionModelManager->GetModelBounds( model, local );
			}
			bounds.FromTransformedBounds( local, piece.origin, piece.axis );
			geometry.closable.Append( bounds );
			continue;
		}

		if ( piece.box ) {
			AddBox( piece, settings, geometry );
			continue;
		}

		collisionModelManager->GetModelPolygons( model, contents, polygons, verts );
		for ( int j = 0; j < verts.Num(); j++ ) {
			verts[j] = piece.origin + verts[j] * piece.axis;
		}
		for ( int j = 0; j < polygons.Num(); j++ ) {
			AddPolygon( &verts[ polygons[j].firstVert ], polygons[j].numVerts, polygons[j].normal * piece.axis, settings, geometry );
		}
	}
}

/*
===============================================================================

	idNavTileBuilder

	Builds one tile. Every step of Recast needs the results of the one before,
	and they are all freed at the end.

===============================================================================
*/

class idNavTileBuilder {
public:
							idNavTileBuilder( const navGeometry_t &geometry, const navSettings_t &settings );
							~idNavTileBuilder( void ) { Free(); }

	const dtNavMeshParams &	GetMeshParms( void ) const { return meshParms; }
	int						NumTilesX( void ) const { return numTiles[0]; }
	int						NumTilesY( void ) const { return numTiles[1]; }
							// returns false if there is nothing to stand on
	bool					Build( int tileX, int tileY, navTile_t &tile );

private:
	const navGeometry_t &	geometry;
	const navSettings_t &	settings;
	rcContext				context;
	dtNavMeshParams			meshParms;
	int						numTiles[2];
	float					mins[3];		// of the whole grid, in Detour's axes
	float					maxs[3];
	float					cellHeight;
	int						tileCells;
	int						borderCells;
	int						radiusCells;
	int						ledgeCells;
	int						heightCells;
	int						stepCells;

	rcHeightfield *			solid;
	rcCompactHeightfield *	open;
	rcContourSet *			contours;
	rcPolyMesh *			polyMesh;
	rcPolyMeshDetail *		detail;

private:
	void					Free( void );
	void					DrawPolygons( void );
	bool					IsWall( int x, int y, int floor, bool &hasFloor ) const;
	void					SpreadDistance( idList<byte> &distances, idList<int> &queue, const idList<int> &spanX, const idList<int> &spanY, int maxDistance ) const;
	void					KeepDistance( void );
	void					MarkClosable( void );
};

/*
================
idNavTileBuilder::idNavTileBuilder
================
*/
idNavTileBuilder::idNavTileBuilder( const navGeometry_t &_geometry, const navSettings_t &_settings ) :
	geometry( _geometry ), settings( _settings ), context( false ) {

	const float radius = Max( Max( settings.bounds[1].x, settings.bounds[1].y ), Max( -settings.bounds[0].x, -settings.bounds[0].y ) );
	const float height = settings.bounds[1].z - settings.bounds[0].z;
	float size;

	solid = NULL;
	open = NULL;
	contours = NULL;
	polyMesh = NULL;
	detail = NULL;

	NavFromWorld( geometry.bounds[0], mins );
	NavFromWorld( geometry.bounds[1], maxs );
	maxs[1] += height + 1.0f;

	cellHeight = Max( CELL_HEIGHT, ( maxs[1] - mins[1] ) / MAX_GRID_HEIGHT );
	tileCells = idMath::Ftoi( settings.tileSize / settings.cellSize );
	radiusCells = idMath::Ftoi( idMath::Ceil( radius / settings.cellSize ) );
	ledgeCells = idMath::Ftoi( idMath::Ceil( settings.ledgeDistance / settings.cellSize ) );
	heightCells = idMath::Ftoi( idMath::Ceil( height / cellHeight ) );
	stepCells = idMath::Ftoi( idMath::Floor( settings.maxStepHeight / cellHeight ) );
	borderCells = Max( radiusCells, ledgeCells ) + 3;

	// the grid stays where it is when the level changes at another place
	size = tileCells * settings.cellSize;
	mins[0] = idMath::Floor( mins[0] / size ) * size;
	mins[1] = idMath::Floor( mins[1] / cellHeight ) * cellHeight;
	mins[2] = idMath::Floor( mins[2] / size ) * size;
	numTiles[0] = Max( 1, idMath::Ftoi( idMath::Ceil( ( maxs[0] - mins[0] ) / size ) ) );
	numTiles[1] = Max( 1, idMath::Ftoi( idMath::Ceil( ( maxs[2] - mins[2] ) / size ) ) );

	// the number of a polygon has 22 bits for the tile and its place in there
	int tileBits = 0;
	while ( ( 1 << tileBits ) < numTiles[0] * numTiles[1] ) {
		tileBits++;
	}
	if ( tileBits > 14 ) {
		common->Error( "the level is too large for the tileSize %g of the navigation, which allows 16384 tiles", settings.tileSize );
	}

	memset( &meshParms, 0, sizeof( meshParms ) );
	memcpy( meshParms.orig, mins, sizeof( mins ) );
	meshParms.tileWidth = size;
	meshParms.tileHeight = size;
	meshParms.maxTiles = 1 << tileBits;
	meshParms.maxPolys = 1 << Min( 22 - tileBits, 15 );
}

/*
================
idNavTileBuilder::Free
================
*/
void idNavTileBuilder::Free( void ) {
	rcFreeHeightField( solid );
	rcFreeCompactHeightfield( open );
	rcFreeContourSet( contours );
	rcFreePolyMesh( polyMesh );
	rcFreePolyMeshDetail( detail );
	solid = NULL;
	open = NULL;
	contours = NULL;
	polyMesh = NULL;
	detail = NULL;
}

/*
================
idNavTileBuilder::DrawPolygons
================
*/
void idNavTileBuilder::DrawPolygons( void ) {
	const idBounds bounds( NavToWorld( solid->bmin ), NavToWorld( solid->bmax ) );

	for ( int i = 0; i < geometry.polygons.Num(); i++ ) {
		const navPolygon_t &polygon = geometry.polygons[i];
		const unsigned char area = polygon.floor ? RC_WALKABLE_AREA : RC_NULL_AREA;
		float points[3][3];

		if ( !polygon.bounds.IntersectsBounds( bounds ) ) {
			continue;
		}
		NavFromWorld( geometry.verts[ polygon.firstVert ], points[0] );
		for ( int j = 2; j < polygon.numVerts; j++ ) {
			NavFromWorld( geometry.verts[ polygon.firstVert + j - 1 ], points[1] );
			NavFromWorld( geometry.verts[ polygon.firstVert + j ], points[2] );
			rcRasterizeTriangle( &context, points[0], points[1], points[2], area, *solid, stepCells );
		}
	}
}

/*
================
idNavTileBuilder::IsWall

Checks if something in a column is in the way of a character that comes from a floor next to it.
Otherwise finds out if the floor continues there.
================
*/
bool idNavTileBuilder::IsWall( int x, int y, int floor, bool &hasFloor ) const {
	hasFloor = false;
	for ( const rcSpan *span = solid->spans[ x + y * solid->width ]; span; span = span->next ) {
		const int top = span->smax;

		if ( (int)span->smin < floor + heightCells && top > floor + stepCells ) {
			return true;
		}
		if ( top >= floor - stepCells && top <= floor + stepCells ) {
			if ( span->area != RC_NULL_AREA ) {
				hasFloor = true;
			} else if ( top >= floor ) {
				return true;		// a slope that is too steep
			}
		}
	}
	return false;
}

/*
================
idNavTileBuilder::SpreadDistance

The queue has the places with a distance of one. Diagonal steps count as one as well,
because characters collide as boxes.
================
*/
void idNavTileBuilder::SpreadDistance( idList<byte> &distances, idList<int> &queue, const idList<int> &spanX, const idList<int> &spanY, int maxDistance ) const {
	for ( int i = 0; i < queue.Num(); i++ ) {
		const int from = queue[i];
		const int distance = distances[from] + 1;

		if ( distance > maxDistance ) {
			break;
		}
		for ( int y = Max( 0, spanY[from] - 1 ); y <= Min( open->height - 1, spanY[from] + 1 ); y++ ) {
			for ( int x = Max( 0, spanX[from] - 1 ); x <= Min( open->width - 1, spanX[from] + 1 ); x++ ) {
				const rcCompactCell &cell = open->cells[ x + y * open->width ];

				for ( int to = cell.index; to < (int)( cell.index + cell.count ); to++ ) {
					if ( !distances[to] && abs( (int)open->spans[to].y - (int)open->spans[from].y ) <= stepCells ) {
						distances[to] = distance;
						queue.Append( to );
					}
				}
			}
		}
	}
}

/*
================
idNavTileBuilder::KeepDistance

Removes everything where the middle of a character can't be. rcErodeWalkableArea() doesn't do the
same for two reasons: it assumes round characters, and it keeps the same distance from walls and drops,
so that no character could walk over a narrow bridge.
================
*/
void idNavTileBuilder::KeepDistance( void ) {
	idList<byte> wallDistance, ledgeDistance;		// zero is far away
	idList<int> walls, ledges, spanX, spanY;

	wallDistance.SetNum( open->spanCount );
	ledgeDistance.SetNum( open->spanCount );
	spanX.SetNum( open->spanCount );
	spanY.SetNum( open->spanCount );
	walls.SetGranularity( 4096 );
	ledges.SetGranularity( 4096 );
	if ( !open->spanCount ) {
		return;
	}
	memset( wallDistance.Ptr(), 0, open->spanCount );
	memset( ledgeDistance.Ptr(), 0, open->spanCount );

	for ( int y = 0; y < open->height; y++ ) {
		for ( int x = 0; x < open->width; x++ ) {
			const rcCompactCell &cell = open->cells[ x + y * open->width ];

			for ( int i = cell.index; i < (int)( cell.index + cell.count ); i++ ) {
				bool wall = false;
				bool ledge = false;

				spanX[i] = x;
				spanY[i] = y;
				for ( int ny = Max( 0, y - 1 ); ny <= Min( open->height - 1, y + 1 ) && !wall; ny++ ) {
					for ( int nx = Max( 0, x - 1 ); nx <= Min( open->width - 1, x + 1 ) && !wall; nx++ ) {
						bool hasFloor;

						if ( nx == x && ny == y ) {
							continue;
						}
						wall = IsWall( nx, ny, open->spans[i].y, hasFloor );
						ledge |= !hasFloor;
					}
				}
				if ( wall ) {
					wallDistance[i] = 1;
					walls.Append( i );
				} else if ( ledge ) {
					ledgeDistance[i] = 1;
					ledges.Append( i );
				}
			}
		}
	}

	SpreadDistance( wallDistance, walls, spanX, spanY, radiusCells );
	SpreadDistance( ledgeDistance, ledges, spanX, spanY, ledgeCells );

	for ( int i = 0; i < open->spanCount; i++ ) {
		if ( wallDistance[i] || ( ledgeDistance[i] && ledgeCells > 0 ) ) {
			open->areas[i] = RC_NULL_AREA;
		}
	}
}

/*
================
idNavTileBuilder::MarkClosable

Doors and obstacles are larger here, by the size of the characters that they stop
================
*/
void idNavTileBuilder::MarkClosable( void ) {
	const int numAreas = NAV_AREA_LAST_CLOSABLE - NAV_AREA_FIRST_CLOSABLE + 1;

	for ( int i = 0; i < geometry.closable.Num(); i++ ) {
		const idBounds bounds( geometry.closable[i][0] - settings.bounds[1], geometry.closable[i][1] - settings.bounds[0] );
		float boxMins[3], boxMaxs[3];

		NavFromWorld( bounds[0], boxMins );
		NavFromWorld( bounds[1], boxMaxs );
		rcMarkBoxArea( &context, boxMins, boxMaxs, NAV_AREA_FIRST_CLOSABLE + i % numAreas, *open );
	}
}

/*
================
idNavTileBuilder::Build
================
*/
bool idNavTileBuilder::Build( int tileX, int tileY, navTile_t &tile ) {
	const float cellSize = settings.cellSize;
	const int gridSize = tileCells + borderCells * 2;
	float gridMins[3], gridMaxs[3];

	Free();

	gridMins[0] = mins[0] + ( tileX * tileCells - borderCells ) * cellSize;
	gridMins[1] = mins[1];
	gridMins[2] = mins[2] + ( tileY * tileCells - borderCells ) * cellSize;
	gridMaxs[0] = gridMins[0] + gridSize * cellSize;
	gridMaxs[1] = maxs[1];
	gridMaxs[2] = gridMins[2] + gridSize * cellSize;

	solid = rcAllocHeightfield();
	if ( !rcCreateHeightfield( &context, *solid, gridSize, gridSize, gridMins, gridMaxs, cellSize, cellHeight ) ) {
		common->FatalError( "out of memory for the navigation" );
	}
	DrawPolygons();
	rcFilterLowHangingWalkableObstacles( &context, stepCells, *solid );
	rcFilterWalkableLowHeightSpans( &context, heightCells, *solid );

	open = rcAllocCompactHeightfield();
	if ( !rcBuildCompactHeightfield( &context, heightCells, stepCells, *solid, *open ) ) {
		common->FatalError( "out of memory for the navigation" );
	}
	if ( !open->spanCount ) {
		return false;
	}
	KeepDistance();
	MarkClosable();

	contours = rcAllocContourSet();
	polyMesh = rcAllocPolyMesh();
	detail = rcAllocPolyMeshDetail();

	const int minRegionCells = Square( Max( 1, radiusCells / 2 ) );
	if ( !rcBuildDistanceField( &context, *open )
			|| !rcBuildRegions( &context, *open, borderCells, minRegionCells, minRegionCells * 16 )
			|| !rcBuildContours( &context, *open, 1.0f, 0, *contours )
			|| !rcBuildPolyMesh( &context, *contours, MAX_NAV_AREA_VERTS, *polyMesh )
			|| !rcBuildPolyMeshDetail( &context, *polyMesh, *open, cellSize * 8.0f, cellHeight * 2.0f, *detail ) ) {
		common->Warning( "couldn't build the navigation of tile %d %d", tileX, tileY );
		return false;
	}
	if ( !polyMesh->npolys ) {
		return false;
	}
	if ( polyMesh->npolys > meshParms.maxPolys ) {
		common->Warning( "the navigation has too many areas in tile %d %d, use a smaller tileSize", tileX, tileY );
		return false;
	}

	for ( int i = 0; i < polyMesh->npolys; i++ ) {
		if ( polyMesh->areas[i] == RC_WALKABLE_AREA ) {
			polyMesh->areas[i] = NAV_AREA_FLOOR;
		}
		polyMesh->flags[i] = NAV_WALK;
	}

	dtNavMeshCreateParams parms;
	memset( &parms, 0, sizeof( parms ) );
	parms.verts = polyMesh->verts;
	parms.vertCount = polyMesh->nverts;
	parms.polys = polyMesh->polys;
	parms.polyFlags = polyMesh->flags;
	parms.polyAreas = polyMesh->areas;
	parms.polyCount = polyMesh->npolys;
	parms.nvp = polyMesh->nvp;
	parms.detailMeshes = detail->meshes;
	parms.detailVerts = detail->verts;
	parms.detailVertsCount = detail->nverts;
	parms.detailTris = detail->tris;
	parms.detailTriCount = detail->ntris;
	parms.tileX = tileX;
	parms.tileY = tileY;
	memcpy( parms.bmin, polyMesh->bmin, sizeof( parms.bmin ) );
	memcpy( parms.bmax, polyMesh->bmax, sizeof( parms.bmax ) );
	parms.walkableHeight = settings.bounds[1].z - settings.bounds[0].z;
	parms.walkableRadius = radiusCells * cellSize;
	parms.walkableClimb = settings.maxStepHeight;
	parms.cs = cellSize;
	parms.ch = cellHeight;
	// Its order depends on the compiler, and the tiles are small enough without it
	parms.buildBvTree = false;

	return dtCreateNavMeshData( &parms, &tile.data, &tile.size );
}

/*
================
NavMesh_Build
================
*/
bool NavMesh_Build( const navGeometry_t &geometry, const navSettings_t &settings, navMeshData_t &data ) {
	data.tiles.Clear();
	if ( !geometry.polygons.Num() ) {
		return false;
	}

	idNavTileBuilder builder( geometry, settings );

	data.parms = builder.GetMeshParms();
	for ( int y = 0; y < builder.NumTilesY(); y++ ) {
		for ( int x = 0; x < builder.NumTilesX(); x++ ) {
			navTile_t tile;

			if ( builder.Build( x, y, tile ) ) {
				data.tiles.Append( tile );
			}
		}
	}

	return data.tiles.Num() > 0;
}

/*
================
NavMesh_FreeData
================
*/
void NavMesh_FreeData( navMeshData_t &data ) {
	for ( int i = 0; i < data.tiles.Num(); i++ ) {
		dtFree( data.tiles[i].data );
	}
	data.tiles.Clear();
}
