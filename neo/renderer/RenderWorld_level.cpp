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
#include "idlib/MapFile.h"
#include "idlib/geometry/Winding.h"
#include "idlib/hashing/CRC32.h"
#include "renderer/ModelManager.h"
#include "renderer/RenderWorld_local.h"

#include "renderer/tr_local.h"

/*
===============================================================================

	Makes the models of a level from its meshes, brushes and patches when it's loaded.

===============================================================================
*/

// parts of the world are split until they aren't larger than this, or have so few triangles that they are
// better drawn in one go
static const float	LEVEL_CHUNK_SIZE			= 512.0f;
static const int	LEVEL_CHUNK_MIN_TRIANGLES	= 512;
static const float	LEVEL_CHUNK_MAX_SIZE		= 2048.0f;	// never larger, no matter how few they are
static const int	LEVEL_CHUNK_SPLITS			= 16;		// that are tried on each axis

typedef struct levelFace_s {
	const idMaterial *		material;
	int						firstVert;
	int						numVerts;
	int						firstIndex;
	int						numIndexes;
	idBounds				bounds;
	idVec3					center;			// moved to the side that it is seen from
} levelFace_t;

/*
===============================================================================

	Collects the faces of the world or of an entity, and makes models from them.

	The world is split into chunks, which are culled one by one. Faces that are
	close to each other end up in the same chunk, and there is one surface for each
	material in a chunk. An entity is always one model.

===============================================================================
*/

class idLevelModel {
public:
							idLevelModel( void );

	void					AddBrush( const idMapBrush &brush );
	void					AddPatch( const idMapPatch &patch );
	void					AddMesh( const idMapMesh &mesh );

							// splits the faces into chunks
	void					Split( void );
	int						NumChunks( void ) const { return chunks.Num(); }
	idRenderModel *			MakeModel( const char *name, int chunk ) const;

private:
	typedef struct chunk_s {
		int					firstFace;
		int					numFaces;
	} chunk_t;

	idList<idDrawVert>		verts;
	idList<glIndex_t>		indexes;		// of verts
	idList<levelFace_t>		faces;
	idList<int>				order;			// of the faces, those of a chunk follow each other
	idList<chunk_t>			chunks;

	void					BeginFace( const idMaterial *material );
	void					EndFace( void );
	void					Split_r( int firstFace, int numFaces );
	void					AddChunk( int firstFace, int numFaces );
};

/*
================
IsVisible

The same surfaces that the map compiler keeps
================
*/
static bool IsVisible( const idMaterial *material ) {
	return material->IsDrawn() || material->SurfaceCastsShadow();
}

/*
================
idLevelModel::idLevelModel
================
*/
idLevelModel::idLevelModel( void ) {
	// there can be a lot of them in the world
	verts.SetGranularity( 1 << 14 );
	indexes.SetGranularity( 1 << 16 );
	faces.SetGranularity( 1 << 12 );
	order.SetGranularity( 1 << 12 );
}

/*
================
idLevelModel::BeginFace

The vertexes and indexes that are added until EndFace are a part of it
================
*/
void idLevelModel::BeginFace( const idMaterial *material ) {
	levelFace_t &face = faces.Alloc();

	face.material = material;
	face.firstVert = verts.Num();
	face.firstIndex = indexes.Num();
}

/*
================
idLevelModel::EndFace
================
*/
void idLevelModel::EndFace( void ) {
	levelFace_t &face = faces[ faces.Num() - 1 ];
	idVec3 normal = vec3_origin;

	face.numVerts = verts.Num() - face.firstVert;
	face.numIndexes = indexes.Num() - face.firstIndex;
	face.bounds.Clear();
	for ( int i = face.firstVert; i < verts.Num(); i++ ) {
		face.bounds.AddPoint( verts[i].xyz );
		normal += verts[i].normal;
	}
	normal.Normalize();

	// the two sides of a wall belong to the rooms that they are seen from
	face.center = face.bounds.GetCenter() + normal * 16.0f;
}

/*
================
SurfaceArea
================
*/
static float SurfaceArea( const idBounds &bounds ) {
	const idVec3 size = bounds[1] - bounds[0];
	return size.x * size.y + size.y * size.z + size.z * size.x;
}

/*
================
idLevelModel::AddChunk
================
*/
void idLevelModel::AddChunk( int firstFace, int numFaces ) {
	chunk_t &chunk = chunks.Alloc();
	chunk.firstFace = firstFace;
	chunk.numFaces = numFaces;
}

/*
================
idLevelModel::Split_r

Finds the plane for which both sides are small and have few triangles, since a large box with many
triangles is seldom hidden and expensive when it isn't
================
*/
void idLevelModel::Split_r( int firstFace, int numFaces ) {
	idBounds	bounds, centers;
	int			numTriangles = 0;
	int			bestAxis = -1;
	float		bestDist = 0.0f, bestCost = idMath::INFINITY;

	bounds.Clear();
	centers.Clear();
	for ( int i = 0; i < numFaces; i++ ) {
		const levelFace_t &face = faces[ order[ firstFace + i ] ];
		bounds.AddBounds( face.bounds );
		centers.AddPoint( face.center );
		numTriangles += face.numIndexes / 3;
	}

	const idVec3 size = bounds[1] - bounds[0];
	const float maxSize = Max( size.x, Max( size.y, size.z ) );
	if ( maxSize <= LEVEL_CHUNK_SIZE || ( maxSize <= LEVEL_CHUNK_MAX_SIZE && numTriangles <= LEVEL_CHUNK_MIN_TRIANGLES ) ) {
		AddChunk( firstFace, numFaces );
		return;
	}

	for ( int axis = 0; axis < 3; axis++ ) {
		const float start = centers[0][axis];
		const float step = ( centers[1][axis] - start ) / LEVEL_CHUNK_SPLITS;
		idBounds	partBounds[LEVEL_CHUNK_SPLITS];
		int			partTriangles[LEVEL_CHUNK_SPLITS];
		float		costBehind[LEVEL_CHUNK_SPLITS];
		idBounds	sum;
		int			num;

		if ( step < 1.0f ) {
			continue;
		}
		for ( int i = 0; i < LEVEL_CHUNK_SPLITS; i++ ) {
			partBounds[i].Clear();
			partTriangles[i] = 0;
		}
		for ( int i = 0; i < numFaces; i++ ) {
			const levelFace_t &face = faces[ order[ firstFace + i ] ];
			const int part = idMath::ClampInt( 0, LEVEL_CHUNK_SPLITS - 1, (int)( ( face.center[axis] - start ) / step ) );
			partBounds[part].AddBounds( face.bounds );
			partTriangles[part] += face.numIndexes / 3;
		}

		sum.Clear();
		num = 0;
		for ( int i = LEVEL_CHUNK_SPLITS - 1; i > 0; i-- ) {
			if ( partTriangles[i] ) {
				sum.AddBounds( partBounds[i] );
				num += partTriangles[i];
			}
			costBehind[i] = num ? SurfaceArea( sum ) * num : 0.0f;
		}
		sum.Clear();
		num = 0;
		for ( int i = 1; i < LEVEL_CHUNK_SPLITS; i++ ) {
			if ( partTriangles[i - 1] ) {
				sum.AddBounds( partBounds[i - 1] );
				num += partTriangles[i - 1];
			}
			if ( num == 0 || num == numTriangles ) {
				continue;
			}
			const float cost = SurfaceArea( sum ) * num + costBehind[i];
			if ( cost < bestCost ) {
				bestCost = cost;
				bestAxis = axis;
				bestDist = start + i * step;
			}
		}
	}

	if ( bestAxis == -1 ) {
		// all of it is in one place, like a single large floor
		AddChunk( firstFace, numFaces );
		return;
	}

	idList<int> behind;
	int numFront = 0;
	for ( int i = 0; i < numFaces; i++ ) {
		const int face = order[ firstFace + i ];
		if ( faces[face].center[bestAxis] < bestDist ) {
			order[ firstFace + numFront++ ] = face;
		} else {
			behind.Append( face );
		}
	}
	for ( int i = 0; i < behind.Num(); i++ ) {
		order[ firstFace + numFront + i ] = behind[i];
	}
	if ( numFront == 0 || numFront == numFaces ) {
		AddChunk( firstFace, numFaces );
		return;
	}
	Split_r( firstFace, numFront );
	Split_r( firstFace + numFront, numFaces - numFront );
}

/*
================
idLevelModel::Split
================
*/
void idLevelModel::Split( void ) {
	idList<int> large;

	// a large face would make its chunk as large as itself, and then nothing in there could be culled
	order.SetNum( 0, false );
	for ( int i = 0; i < faces.Num(); i++ ) {
		const idVec3 size = faces[i].bounds[1] - faces[i].bounds[0];
		if ( Max( size.x, Max( size.y, size.z ) ) > LEVEL_CHUNK_SIZE ) {
			large.Append( i );
		} else {
			order.Append( i );
		}
	}
	const int numSmall = order.Num();
	order.Append( large );

	chunks.SetNum( 0, false );
	if ( numSmall ) {
		Split_r( 0, numSmall );
	}
	if ( large.Num() ) {
		Split_r( numSmall, large.Num() );
	}
}

/*
================
idLevelModel::AddBrush
================
*/
void idLevelModel::AddBrush( const idMapBrush &brush ) {
	idList<idPlane> planes;

	for ( int i = 0; i < brush.GetNumSides(); i++ ) {
		idPlane plane = brush.GetSide( i )->GetPlane();
		plane.FixDegeneracies( 0.01f );
		planes.Append( plane );
	}

	for ( int i = 0; i < planes.Num(); i++ ) {
		const idMapBrushSide *side = brush.GetSide( i );
		const idMaterial *material = declManager->FindMaterial( side->GetMaterial() );

		if ( !IsVisible( material ) ) {
			continue;
		}

		idWinding *w = new idWinding( planes[i] );
		for ( int j = 0; j < planes.Num() && w; j++ ) {
			if ( i == j ) {
				continue;
			}
			if ( planes[j].Compare( planes[i], 0.00001f, 0.01f ) ) {
				// the same side twice, only the first one counts
				if ( j < i ) {
					delete w;
					w = NULL;
				}
				continue;
			}
			w = w->Clip( -planes[j], 0.0f );
		}
		if ( !w ) {
			continue;
		}
		if ( w->GetNumPoints() >= 3 ) {
			idVec4 texVec[2];
			side->GetTextureVectors( texVec );

			// keep the numbers small, they lose precision on large levels
			texVec[0][3] -= idMath::Floor( texVec[0][3] );
			texVec[1][3] -= idMath::Floor( texVec[1][3] );

			const int firstVert = verts.Num();
			BeginFace( material );

			for ( int j = 0; j < w->GetNumPoints(); j++ ) {
				idDrawVert vert;
				vert.Clear();
				vert.xyz = ( *w )[j].ToVec3();
				vert.st[0] = vert.xyz * texVec[0].ToVec3() + texVec[0][3];
				vert.st[1] = vert.xyz * texVec[1].ToVec3() + texVec[1][3];
				vert.normal = planes[i].Normal();
				verts.Append( vert );
			}
			for ( int j = 2; j < w->GetNumPoints(); j++ ) {
				indexes.Append( firstVert );
				indexes.Append( firstVert + j - 1 );
				indexes.Append( firstVert + j );
			}
			EndFace();
		}
		delete w;
	}
}

/*
================
idLevelModel::AddPatch
================
*/
void idLevelModel::AddPatch( const idMapPatch &patch ) {
	const idMaterial *material = declManager->FindMaterial( patch.GetMaterial() );

	if ( !IsVisible( material ) ) {
		return;
	}

	// with the same subdivisions as the map compiler
	idSurface_Patch mesh( patch );
	if ( patch.GetExplicitlySubdivided() ) {
		mesh.SubdivideExplicit( patch.GetHorzSubdivisions(), patch.GetVertSubdivisions(), true );
	} else {
		mesh.Subdivide( DEFAULT_CURVE_MAX_ERROR, DEFAULT_CURVE_MAX_ERROR, DEFAULT_CURVE_MAX_LENGTH, true );
	}
	if ( mesh.GetNumIndexes() == 0 ) {
		return;
	}

	const int firstVert = verts.Num();
	BeginFace( material );
	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		verts.Append( mesh[i] );
	}
	for ( int i = 0; i < mesh.GetNumIndexes(); i++ ) {
		indexes.Append( firstVert + mesh.GetIndexes()[i] );
	}
	EndFace();
}

/*
================
idLevelModel::AddMesh
================
*/
void idLevelModel::AddMesh( const idMapMesh &mesh ) {
	idList<const idMaterial *> materials;
	idList<idDrawVert> faceVerts;
	idList<int> corners;

	for ( int i = 0; i < mesh.GetNumMaterials(); i++ ) {
		materials.Append( declManager->FindMaterial( mesh.GetMaterial( i ) ) );
	}
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idMaterial *material = materials[ mesh.GetFace( i ).material ];

		if ( !IsVisible( material ) ) {
			continue;
		}
		corners.SetNum( 0, false );
		mesh.TriangulateFace( i, corners );
		if ( corners.Num() == 0 ) {
			continue;
		}
		mesh.GetFaceVerts( i, faceVerts );

		const int firstVert = verts.Num();
		BeginFace( material );
		verts.Append( faceVerts );
		// the front of a triangle is clockwise here
		for ( int j = corners.Num() - 1; j >= 0; j-- ) {
			indexes.Append( firstVert + corners[j] );
		}
		EndFace();
	}
}

/*
================
idLevelModel::MakeModel

With all faces if chunk is -1
================
*/
idRenderModel *idLevelModel::MakeModel( const char *name, int chunk ) const {
	idRenderModel *model = renderModelManager->AllocModel();
	idList<int> list;

	model->InitEmpty( name );

	const int numFaces = ( chunk == -1 ) ? faces.Num() : chunks[chunk].numFaces;
	for ( int i = 0; i < numFaces; i++ ) {
		list.Append( ( chunk == -1 ) ? i : order[ chunks[chunk].firstFace + i ] );
	}

	for ( int i = 0; i < list.Num(); i++ ) {
		if ( list[i] == -1 ) {
			continue;
		}

		const idMaterial *material = faces[ list[i] ].material;
		idList<int> surfaceFaces;
		int numVerts = 0, numIndexes = 0;

		// guis, mirrors and the like need a surface of their own
		for ( int j = i; j < ( material->IsDiscrete() ? i + 1 : list.Num() ); j++ ) {
			if ( list[j] != -1 && faces[ list[j] ].material == material ) {
				numVerts += faces[ list[j] ].numVerts;
				numIndexes += faces[ list[j] ].numIndexes;
				surfaceFaces.Append( list[j] );
				list[j] = -1;
			}
		}

		srfTriangles_t *tri = R_AllocStaticTriSurf();
		modelSurface_t surf;

		R_AllocStaticTriSurfVerts( tri, numVerts );
		R_AllocStaticTriSurfIndexes( tri, numIndexes );
		tri->numVerts = 0;
		tri->numIndexes = 0;
		for ( int j = 0; j < surfaceFaces.Num(); j++ ) {
			const levelFace_t &face = faces[ surfaceFaces[j] ];

			for ( int k = 0; k < face.numIndexes; k++ ) {
				tri->indexes[ tri->numIndexes++ ] = indexes[ face.firstIndex + k ] - face.firstVert + tri->numVerts;
			}
			for ( int k = 0; k < face.numVerts; k++ ) {
				tri->verts[ tri->numVerts++ ] = verts[ face.firstVert + k ];
			}
		}

		surf.id = model->NumSurfaces();
		surf.shader = material;
		surf.geometry = tri;
		const_cast<idMaterial *>( material )->AddReference();
		model->AddSurface( surf );
	}
	model->FinishSurfaces();

	return model;
}

/*
================
UpdateString

With the end of the string, so that "ab" "c" isn't the same as "a" "bc"
================
*/
static void UpdateString( unsigned int &crc, const char *string ) {
	CRC32_UpdateChecksum( crc, string, strlen( string ) + 1 );
}

/*
================
UpdateMaterial

Materials can change without a change to the level
================
*/
static void UpdateMaterial( unsigned int &crc, const char *name ) {
	const idMaterial *material = declManager->FindMaterial( name );
	const int info[] = {
		material->GetContentFlags(),
		material->IsDrawn(),
		material->IsDiscrete(),
		material->SurfaceCastsShadow(),
		material->Coverage()
	};

	UpdateString( crc, name );
	CRC32_UpdateChecksum( crc, info, sizeof( info ) );
}

/*
================
UpdatePrimitive
================
*/
static void UpdatePrimitive( unsigned int &crc, const idMapPrimitive *primitive ) {
	if ( primitive->GetType() == idMapPrimitive::TYPE_BRUSH ) {
		const idMapBrush *brush = static_cast<const idMapBrush *>( primitive );

		for ( int i = 0; i < brush->GetNumSides(); i++ ) {
			const idMapBrushSide *side = brush->GetSide( i );
			idVec4 texVec[2];

			side->GetTextureVectors( texVec );
			CRC32_UpdateChecksum( crc, side->GetPlane().ToFloatPtr(), 4 * sizeof( float ) );
			CRC32_UpdateChecksum( crc, texVec[0].ToFloatPtr(), 4 * sizeof( float ) );
			CRC32_UpdateChecksum( crc, texVec[1].ToFloatPtr(), 4 * sizeof( float ) );
			UpdateMaterial( crc, side->GetMaterial() );
		}
	} else if ( primitive->GetType() == idMapPrimitive::TYPE_PATCH ) {
		const idMapPatch *patch = static_cast<const idMapPatch *>( primitive );
		const int info[] = {
			patch->GetWidth(),
			patch->GetHeight(),
			patch->GetExplicitlySubdivided(),
			patch->GetHorzSubdivisions(),
			patch->GetVertSubdivisions()
		};

		CRC32_UpdateChecksum( crc, info, sizeof( info ) );
		for ( int i = 0; i < patch->GetWidth() * patch->GetHeight(); i++ ) {
			CRC32_UpdateChecksum( crc, ( *patch )[i].xyz.ToFloatPtr(), sizeof( idVec3 ) );
			CRC32_UpdateChecksum( crc, ( *patch )[i].st.ToFloatPtr(), sizeof( idVec2 ) );
		}
		UpdateMaterial( crc, patch->GetMaterial() );
	} else if ( primitive->GetType() == idMapPrimitive::TYPE_MESH ) {
		const idMapMesh *mesh = static_cast<const idMapMesh *>( primitive );
		const unsigned int meshCRC = mesh->GetDrawCRC();

		CRC32_UpdateChecksum( crc, &meshCRC, sizeof( meshCRC ) );
		for ( int i = 0; i < mesh->GetNumMaterials(); i++ ) {
			UpdateMaterial( crc, mesh->GetMaterial( i ) );
		}
	}
}

/*
================
idRenderWorldLocal::GeometryChecksum
================
*/
unsigned int idRenderWorldLocal::GeometryChecksum( const idMapFile &mapFile ) {
	unsigned int crc;

	CRC32_InitChecksum( crc );
	for ( int i = 0; i < mapFile.GetNumEntities(); i++ ) {
		const idMapEntity *mapEnt = mapFile.GetEntity( i );

		if ( mapEnt->GetNumPrimitives() == 0 || !mapEnt->HasGeometry() ) {
			continue;
		}
		UpdateString( crc, i ? mapEnt->epairs.GetString( "name" ) : "" );
		for ( int j = 0; j < mapEnt->GetNumPrimitives(); j++ ) {
			UpdatePrimitive( crc, mapEnt->GetPrimitive( j ) );
		}
	}
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
================
idRenderWorldLocal::AddLocalModel
================
*/
void idRenderWorldLocal::AddLocalModel( idRenderModel *model ) {
	renderModelManager->AddModel( model );
	localModels.Append( model );
}

/*
================
idRenderWorldLocal::BuildFromLevel
================
*/
void idRenderWorldLocal::BuildFromLevel( const idMapFile &mapFile ) {
	const int start = Sys_Milliseconds();

	for ( int i = 0; i < mapFile.GetNumEntities(); i++ ) {
		const idMapEntity *mapEnt = mapFile.GetEntity( i );
		idLevelModel levelModel;

		if ( mapEnt->GetNumPrimitives() == 0 || !mapEnt->HasGeometry() ) {
			continue;
		}
		for ( int j = 0; j < mapEnt->GetNumPrimitives(); j++ ) {
			const idMapPrimitive *primitive = mapEnt->GetPrimitive( j );

			if ( primitive->GetType() == idMapPrimitive::TYPE_BRUSH ) {
				levelModel.AddBrush( *static_cast<const idMapBrush *>( primitive ) );
			} else if ( primitive->GetType() == idMapPrimitive::TYPE_PATCH ) {
				levelModel.AddPatch( *static_cast<const idMapPatch *>( primitive ) );
			} else if ( primitive->GetType() == idMapPrimitive::TYPE_MESH ) {
				levelModel.AddMesh( *static_cast<const idMapMesh *>( primitive ) );
			}
		}

		if ( i == 0 ) {
			levelModel.Split();
			for ( int j = 0; j < levelModel.NumChunks(); j++ ) {
				AddLocalModel( levelModel.MakeModel( va( "_world%i", j ), j ) );
			}
		} else {
			AddLocalModel( levelModel.MakeModel( mapEnt->epairs.GetString( "name" ), -1 ) );
		}
	}

	common->Printf( "%d msec to make the models of the level\n", Sys_Milliseconds() - start );
}
