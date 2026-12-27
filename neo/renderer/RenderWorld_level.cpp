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
#include "framework/LevelBuild.h"
#include "renderer/ModelManager.h"
#include "renderer/RenderWorld_local.h"

#include "renderer/tr_local.h"

/*
===============================================================================

	Makes the models of a level from its meshes, brushes and patches while loading it, for
	a level that isn't compiled or that changed since then.

	There are no areas and portals, no shadow volumes made ahead of time, and the
	parts of brushes that nobody can see are kept. It draws the same picture, but it
	takes longer.

===============================================================================
*/

// the world is split into surfaces of this size, which are culled one by one
static const float	LEVEL_CELL_SIZE		= 1024.0f;

typedef struct levelSurface_s {
	const idMaterial *		material;
	int						cell[3];
	bool					discrete;		// nothing else can be added to it
	idList<idDrawVert>		verts;
	idList<glIndex_t>		indexes;
} levelSurface_t;

class idLevelModel {
public:
							idLevelModel( bool isWorld ) { world = isWorld; }
							~idLevelModel( void ) { surfaces.DeleteContents( true ); }

	void					AddBrush( const idMapBrush &brush );
	void					AddPatch( const idMapPatch &patch );
	void					AddMesh( const idMapMesh &mesh );
	idRenderModel *			Finish( const char *name ) const;

private:
	bool					world;
	idList<levelSurface_t *> surfaces;
	idHashIndex				hash;

	levelSurface_t &		FindSurface( const idMaterial *material, const idVec3 &center );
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
idLevelModel::FindSurface
================
*/
levelSurface_t &idLevelModel::FindSurface( const idMaterial *material, const idVec3 &center ) {
	int cell[3] = { 0, 0, 0 };

	if ( world ) {
		for ( int i = 0; i < 3; i++ ) {
			cell[i] = (int)idMath::Floor( center[i] / LEVEL_CELL_SIZE );
		}
	}

	const int key = material->Index() * 31 + cell[0] * 73 + cell[1] * 179 + cell[2] * 283;

	// guis, mirrors and the like need a surface of their own
	if ( !material->IsDiscrete() ) {
		for ( int i = hash.First( key ); i != -1; i = hash.Next( i ) ) {
			levelSurface_t &surface = *surfaces[i];
			if ( surface.material == material && surface.cell[0] == cell[0] && surface.cell[1] == cell[1] && surface.cell[2] == cell[2] ) {
				return surface;
			}
		}
	}

	levelSurface_t *surface = new levelSurface_t;
	surface->material = material;
	surface->discrete = material->IsDiscrete();
	for ( int i = 0; i < 3; i++ ) {
		surface->cell[i] = cell[i];
	}
	surface->verts.SetGranularity( 256 );
	surface->indexes.SetGranularity( 1024 );

	const int index = surfaces.Append( surface );
	if ( !surface->discrete ) {
		hash.Add( key, index );
	}
	return *surface;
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

			levelSurface_t &surface = FindSurface( material, w->GetCenter() );
			const int firstVert = surface.verts.Num();

			for ( int j = 0; j < w->GetNumPoints(); j++ ) {
				idDrawVert vert;
				vert.Clear();
				vert.xyz = ( *w )[j].ToVec3();
				vert.st[0] = vert.xyz * texVec[0].ToVec3() + texVec[0][3];
				vert.st[1] = vert.xyz * texVec[1].ToVec3() + texVec[1][3];
				vert.normal = planes[i].Normal();
				surface.verts.Append( vert );
			}
			for ( int j = 2; j < w->GetNumPoints(); j++ ) {
				surface.indexes.Append( firstVert );
				surface.indexes.Append( firstVert + j - 1 );
				surface.indexes.Append( firstVert + j );
			}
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

	idBounds bounds;
	bounds.Clear();
	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		bounds.AddPoint( mesh[i].xyz );
	}

	levelSurface_t &surface = FindSurface( material, bounds.GetCenter() );
	const int firstVert = surface.verts.Num();

	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		surface.verts.Append( mesh[i] );
	}
	for ( int i = 0; i < mesh.GetNumIndexes(); i++ ) {
		surface.indexes.Append( firstVert + mesh.GetIndexes()[i] );
	}
}

/*
================
idLevelModel::AddMesh
================
*/
void idLevelModel::AddMesh( const idMapMesh &mesh ) {
	idList<const idMaterial *> materials;
	idList<idDrawVert> verts;
	idList<int> corners;

	for ( int i = 0; i < mesh.GetNumMaterials(); i++ ) {
		materials.Append( declManager->FindMaterial( mesh.GetMaterial( i ) ) );
	}
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idMaterial *material = materials[ mesh.GetFace( i ).material ];
		idBounds bounds;

		if ( !IsVisible( material ) ) {
			continue;
		}
		corners.SetNum( 0, false );
		mesh.TriangulateFace( i, corners );
		if ( corners.Num() == 0 ) {
			continue;
		}
		mesh.GetFaceVerts( i, verts );
		bounds.Clear();
		for ( int j = 0; j < verts.Num(); j++ ) {
			bounds.AddPoint( verts[j].xyz );
		}

		levelSurface_t &surface = FindSurface( material, bounds.GetCenter() );
		const int firstVert = surface.verts.Num();

		surface.verts.Append( verts );
		// the front of a triangle is clockwise here
		for ( int j = corners.Num() - 1; j >= 0; j-- ) {
			surface.indexes.Append( firstVert + corners[j] );
		}
	}
}

/*
================
idLevelModel::Finish
================
*/
idRenderModel *idLevelModel::Finish( const char *name ) const {
	idRenderModel *model = renderModelManager->AllocModel();

	model->InitEmpty( name );
	for ( int i = 0; i < surfaces.Num(); i++ ) {
		const levelSurface_t &surface = *surfaces[i];
		srfTriangles_t *tri = R_AllocStaticTriSurf();
		modelSurface_t surf;

		tri->numVerts = surface.verts.Num();
		tri->numIndexes = surface.indexes.Num();
		R_AllocStaticTriSurfVerts( tri, tri->numVerts );
		R_AllocStaticTriSurfIndexes( tri, tri->numIndexes );
		memcpy( tri->verts, surface.verts.Ptr(), tri->numVerts * sizeof( tri->verts[0] ) );
		memcpy( tri->indexes, surface.indexes.Ptr(), tri->numIndexes * sizeof( tri->indexes[0] ) );

		surf.id = i;
		surf.shader = surface.material;
		surf.geometry = tri;
		const_cast<idMaterial *>( surface.material )->AddReference();
		model->AddSurface( surf );
	}
	model->FinishSurfaces();

	return model;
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
		idLevelModel levelModel( i == 0 );

		// there is always a world, even if it's empty
		if ( i > 0 && ( mapEnt->GetNumPrimitives() == 0 || !mapEnt->HasGeometry() ) ) {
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

		idRenderModel *model = levelModel.Finish( i ? mapEnt->epairs.GetString( "name" ) : "_area0" );
		renderModelManager->AddModel( model );
		localModels.Append( model );
	}

	ClearWorld();

	common->Printf( "%d msec to make the models of the level\n", Sys_Milliseconds() - start );
}
