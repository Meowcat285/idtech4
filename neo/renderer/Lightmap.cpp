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
// these have to come before idlib/Str.h
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "sys/platform.h"
#include "framework/Session.h"
#include "renderer/MaterialModel.h"
#include "renderer/ModelManager.h"

#include "renderer/tr_local.h"
#include "renderer/NVRHI/RenderBackend.h"
#include "renderer/Unwrap.h"
#include "renderer/Lightmap.h"

idCVar r_bakedLighting( "r_bakedLighting", "1", CVAR_RENDERER | CVAR_BOOL, "use what bakeLighting has calculated" );

static const int	MAX_NODE_TRIANGLES		= 4;
static const float	PLANE_NORMAL_EPSILON	= 0.001f;
static const float	PLANE_DIST_EPSILON		= 0.05f;
static const float	LIGHTMAP_MODEL_SIZE		= 128.0f;	// smaller ones get their light from probes, if nothing else is set

/*
===============================================================================

	Charts

	The faces of a level are flat, so a chart is simply the faces that are on one plane, seen along the X, Y or Z axis.
	Their texels are parts of a grid that is the same everywhere in the level. A floor that is split between two charts or
	two pages therefore has the same texels on both sides, and no seam.

===============================================================================
*/

/*
================
PositionOnPlane
================
*/
static idVec3 PositionOnPlane( const idPlane &plane, int axis, float u, float v ) {
	idVec3 position;
	position[( axis + 1 ) % 3] = u;
	position[( axis + 2 ) % 3] = v;
	position[axis] = 0.0f;
	position[axis] = -plane.Distance( position ) / plane[axis];
	return position;
}

/*
================
idLightmapScene::SetChartSize

Includes every texel that is read at the edges
================
*/
void idLightmapScene::SetChartSize( chart_t &chart ) {
	idVec2 mins( idMath::INFINITY, idMath::INFINITY ), maxs( -idMath::INFINITY, -idMath::INFINITY );
	for ( const auto &corner : chart.corners ) {
		const idVec3 &position = corner.first->verts[corner.second].xyz;
		const idVec2 coord( position[( chart.axis + 1 ) % 3] / chart.texelSize, position[( chart.axis + 2 ) % 3] / chart.texelSize );
		mins.x = Min( mins.x, coord.x );
		mins.y = Min( mins.y, coord.y );
		maxs.x = Max( maxs.x, coord.x );
		maxs.y = Max( maxs.y, coord.y );
	}
	chart.x = (int)idMath::Floor( mins.x - 0.51f );
	chart.y = (int)idMath::Floor( mins.y - 0.51f );
	chart.width = (int)idMath::Floor( maxs.x + 0.51f ) + 1 - chart.x;
	chart.height = (int)idMath::Floor( maxs.y + 0.51f ) + 1 - chart.y;
}

/*
================
idLightmapScene::FindCharts

One for each group of triangles that share vertexes, which is a face of the level. Groups that aren't flat are from models
================
*/
void idLightmapScene::FindCharts( srfTriangles_t *tri, int model ) {
	std::vector<int> groups( tri->numVerts );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		groups[i] = i;
	}
	const auto Find = [&groups]( int vert ) {
		while ( groups[vert] != vert ) {
			vert = groups[vert] = groups[groups[vert]];
		}
		return vert;
	};
	for ( int i = 0; i < tri->numIndexes; i += 3 ) {
		groups[Find( tri->indexes[i + 1] )] = Find( tri->indexes[i] );
		groups[Find( tri->indexes[i + 2] )] = Find( tri->indexes[i] );
	}

	std::map<int, chart_t> found;
	for ( int i = 0; i < tri->numIndexes; i += 3 ) {
		chart_t &chart = found[Find( tri->indexes[i] )];
		for ( int j = 0; j < 3; j++ ) {
			chart.corners.push_back( std::make_pair( tri, (int)tri->indexes[i + j] ) );
		}
	}
	for ( auto &entry : found ) {
		chart_t &chart = entry.second;
		chart.place = 0;
		idVec3 normal = vec3_origin;
		bool isStatic = true;
		for ( size_t i = 0; i < chart.corners.size(); i += 3 ) {
			const idDrawVert &a = tri->verts[chart.corners[i].second];
			// the front is clockwise
			normal += ( tri->verts[chart.corners[i + 2].second].xyz - a.xyz ).Cross( tri->verts[chart.corners[i + 1].second].xyz - a.xyz );
			isStatic &= a.lightmap[2] != LIGHTMAP_NOT_STATIC;
		}
		if ( !isStatic || normal.Normalize() == 0.0f ) {
			continue;
		}
		chart.plane.SetNormal( normal );
		chart.plane.FitThroughPoint( tri->verts[chart.corners[0].second].xyz );
		bool isFlat = true;
		for ( const auto &corner : chart.corners ) {
			isFlat &= idMath::Fabs( chart.plane.Distance( tri->verts[corner.second].xyz ) ) < PLANE_DIST_EPSILON * 2.0f;
		}
		if ( !isFlat ) {
			continue;
		}
		const idVec3 size( idMath::Fabs( normal.x ), idMath::Fabs( normal.y ), idMath::Fabs( normal.z ) );
		chart.axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
		chart.model = model;
		chart.texelSize = texelSize;
		SetChartSize( chart );
		while ( chart.width > pageSize || chart.height > pageSize ) {
			chart.texelSize *= 2.0f;
			SetChartSize( chart );
		}
		charts.push_back( chart );
	}
}

/*
================
idLightmapScene::MergeCharts

Faces that are next to each other on the same plane share the texels between them
================
*/
void idLightmapScene::MergeCharts( size_t first ) {
	for ( size_t i = first; i < charts.size(); i++ ) {
		for ( size_t j = i + 1; j < charts.size(); ) {
			chart_t &a = charts[i];
			const chart_t &b = charts[j];
			chart_t both = a;
			if ( a.plane.Normal().Compare( b.plane.Normal(), PLANE_NORMAL_EPSILON ) && idMath::Fabs( a.plane[3] - b.plane[3] ) < PLANE_DIST_EPSILON && a.texelSize == b.texelSize ) {
				both.corners.insert( both.corners.end(), b.corners.begin(), b.corners.end() );
				SetChartSize( both );
				if ( both.width <= pageSize && both.height <= pageSize && both.width * both.height <= a.width * a.height + b.width * b.height ) {
					a = both;
					charts.erase( charts.begin() + j );
					j = i + 1;
					continue;
				}
			}
			j++;
		}
	}
}

/*
================
idLightmapScene::PackPage

Puts the charts next to each other in rows. Returns false if they don't fit on one page
================
*/
bool idLightmapScene::PackPage( const std::vector<int> &list, int page ) {
	std::vector<int> sorted = list;
	std::stable_sort( sorted.begin(), sorted.end(), [this]( int a, int b ) { return charts[a].height > charts[b].height; } );

	int x = 0, y = 0, rowHeight = 0;
	for ( int number : sorted ) {
		chart_t &chart = charts[number];
		if ( x + chart.width > pageSize ) {
			x = 0;
			y += rowHeight;
			rowHeight = 0;
		}
		if ( y + chart.height > pageSize ) {
			return false;
		}
		chart.pageX = x;
		chart.pageY = y;
		chart.page = page;
		x += chart.width;
		rowHeight = Max( rowHeight, chart.height );
	}
	return true;
}

/*
================
idLightmapScene::PackCharts

Adds the parts of the world to a page until it's full
================
*/
void idLightmapScene::PackCharts() {
	std::vector<int> current;

	numPages = 0;
	for ( size_t first = 0; first < charts.size(); ) {
		size_t end = first;
		while ( end < charts.size() && charts[end].model == charts[first].model ) {
			end++;
		}
		std::vector<int> next = current;
		for ( size_t i = first; i < end; i++ ) {
			next.push_back( (int)i );
		}
		if ( PackPage( next, numPages + 1 ) ) {
			current = next;
			first = end;
			continue;
		}
		if ( !current.empty() ) {
			PackPage( current, ++numPages );		// the try has moved them
			current.clear();
			continue;
		}
		// this part is too much for a page of its own
		while ( first < end ) {
			current.push_back( (int)first );
			if ( !PackPage( current, numPages + 1 ) ) {
				current.pop_back();
				PackPage( current, ++numPages );
				current.clear();
				continue;
			}
			first++;
		}
	}
	if ( !current.empty() ) {
		numPages++;
	}
}

/*
================
ClosestInTriangle
================
*/
static idVec2 ClosestInTriangle( const idVec2 &point, const idVec2 corners[3] ) {
	idVec2 best = corners[0];
	float bestDist = idMath::INFINITY;
	int numLeft = 0, numRight = 0;

	for ( int i = 0; i < 3; i++ ) {
		const idVec2 &start = corners[i];
		const idVec2 edge = corners[( i + 1 ) % 3] - start;
		const idVec2 offset = point - start;
		const float side = edge.x * offset.y - edge.y * offset.x;
		numLeft += side >= 0.0f;
		numRight += side <= 0.0f;

		const float length = edge * edge;
		const idVec2 closest = start + edge * ( length > 0.0f ? idMath::ClampFloat( 0.0f, 1.0f, ( offset * edge ) / length ) : 0.0f );
		const float dist = ( closest - point ).LengthSqr();
		if ( dist < bestDist ) {
			bestDist = dist;
			best = closest;
		}
	}
	return numLeft == 3 || numRight == 3 ? point : best;
}

/*
================
idLightmapScene::AddTexels

Those of a chart that some pixel can read
================
*/
void idLightmapScene::AddTexels( const chart_t &chart, int number ) {
	struct closest_t {
		float		dist = idMath::INFINITY;
		idVec2		coord;
		idVec3		normal;
	};
	std::vector<closest_t> closest( chart.width * chart.height );

	for ( size_t i = 0; i < chart.corners.size(); i += 3 ) {
		idVec2 corners[3], mins( idMath::INFINITY, idMath::INFINITY ), maxs( -idMath::INFINITY, -idMath::INFINITY );
		for ( int j = 0; j < 3; j++ ) {
			const idVec3 &position = chart.corners[i + j].first->verts[chart.corners[i + j].second].xyz;
			corners[j].x = position[( chart.axis + 1 ) % 3] / chart.texelSize - chart.x;
			corners[j].y = position[( chart.axis + 2 ) % 3] / chart.texelSize - chart.y;
			mins.x = Min( mins.x, corners[j].x );
			mins.y = Min( mins.y, corners[j].y );
			maxs.x = Max( maxs.x, corners[j].x );
			maxs.y = Max( maxs.y, corners[j].y );
		}
		const idVec2 edge1 = corners[1] - corners[0], edge2 = corners[2] - corners[0];
		const float area = edge1.x * edge2.y - edge1.y * edge2.x;
		for ( int y = Max( (int)( mins.y - 1.0f ), 0 ); y < Min( (int)maxs.y + 2, chart.height ); y++ ) {
			for ( int x = Max( (int)( mins.x - 1.0f ), 0 ); x < Min( (int)maxs.x + 2, chart.width ); x++ ) {
				const idVec2 middle( x + 0.5f, y + 0.5f );
				const idVec2 inside = ClosestInTriangle( middle, corners );
				const float dist = ( inside - middle ).LengthSqr();
				closest_t &texel = closest[y * chart.width + x];
				if ( dist >= texel.dist || idMath::Fabs( inside.x - middle.x ) > 1.01f || idMath::Fabs( inside.y - middle.y ) > 1.01f ) {
					continue;
				}
				texel.dist = dist;
				texel.coord = inside;
				texel.normal = chart.plane.Normal();
				if ( area != 0.0f ) {
					const idVec2 offset = inside - corners[0];
					const float second = ( offset.x * edge2.y - offset.y * edge2.x ) / area;
					const float third = ( edge1.x * offset.y - edge1.y * offset.x ) / area;
					const idVec3 smooth = chart.corners[i].first->verts[chart.corners[i].second].normal * ( 1.0f - second - third )
										+ chart.corners[i + 1].first->verts[chart.corners[i + 1].second].normal * second
										+ chart.corners[i + 2].first->verts[chart.corners[i + 2].second].normal * third;
					if ( smooth * texel.normal > 0.1f ) {
						texel.normal = smooth;
						texel.normal.Normalize();
					}
				}
			}
		}
	}

	for ( int y = 0; y < chart.height; y++ ) {
		for ( int x = 0; x < chart.width; x++ ) {
			const closest_t &from = closest[y * chart.width + x];
			if ( from.dist == idMath::INFINITY ) {
				continue;
			}
			bakeTexel_t texel;
			texel.position = PositionOnPlane( chart.plane, chart.axis, ( chart.x + x + 0.5f ) * chart.texelSize, ( chart.y + y + 0.5f ) * chart.texelSize );
			texel.inside = PositionOnPlane( chart.plane, chart.axis, ( chart.x + from.coord.x ) * chart.texelSize, ( chart.y + from.coord.y ) * chart.texelSize );
			texel.coord = ( chart.pageX + x ) | ( chart.pageY + y ) << 16;
			texel.page = chart.page;
			texel.normal = from.normal;
			texel.chart = number;
			texels.push_back( texel );
		}
	}
}

/*
===============================================================================

	Models

===============================================================================
*/

// They are kept until the engine ends, because cutting open a large model takes long
struct unwrappedModel_t {
	const idRenderModel *		model;
	std::vector<const srfTriangles_t *>	geometry;	// to notice if the model was loaded again
	std::vector<int>			meshes;				// of idUnwrap for each surface, or -1
	idUnwrap					unwrap;
	float						texelSize;
	int							pageSize;
};
static std::map<std::string, std::unique_ptr<unwrappedModel_t>>	unwrappedModels;

/*
================
R_RebuildSurface

With the vertexes that the unwrapped model has, where those at cuts are there several times
================
*/
static srfTriangles_t *R_RebuildSurface( const srfTriangles_t *from, const idUnwrap::mesh_t &mesh ) {
	srfTriangles_t *tri = R_AllocStaticTriSurf();
	tri->numVerts = (int)mesh.verts.size();
	tri->numIndexes = (int)mesh.indexes.size();
	R_AllocStaticTriSurfVerts( tri, tri->numVerts );
	R_AllocStaticTriSurfIndexes( tri, tri->numIndexes );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		tri->verts[i] = from->verts[mesh.verts[i].source];
	}
	for ( int i = 0; i < tri->numIndexes; i++ ) {
		tri->indexes[i] = mesh.indexes[i];
	}
	// like R_CleanupTriangles, but the tangents are already there
	tri->generateNormals = from->generateNormals;
	R_CreateSilIndexes( tri );
	if ( from->silEdges != NULL ) {
		R_IdentifySilEdges( tri, true );
	}
	R_CreateDupVerts( tri );
	R_BoundTriSurf( tri );
	R_DeriveFacePlanes( tri );
	tri->tangentsCalculated = true;
	return tri;
}

/*
================
R_UnwrapModel

Gives the model's vertexes their places on its sheets. NULL if there is nothing to unwrap
================
*/
static const unwrappedModel_t *R_UnwrapModel( const idRenderModel *model, float texelSize, int pageSize, double &msec ) {
	std::unique_ptr<unwrappedModel_t> &found = unwrappedModels[model->Name()];
	bool isKnown = found && found->model == model && (int)found->geometry.size() == model->NumSurfaces();
	for ( int i = 0; isKnown && i < model->NumSurfaces(); i++ ) {
		isKnown = found->geometry[i] == model->Surface( i )->geometry;
	}
	if ( isKnown && found->texelSize == texelSize && found->pageSize == pageSize ) {
		return found.get();
	}

	const double start = Sys_MillisecondsPrecise();
	if ( !isKnown ) {
		found.reset( new unwrappedModel_t );
		found->model = model;
		int numMeshes = 0;
		for ( int i = 0; i < model->NumSurfaces(); i++ ) {
			const srfTriangles_t *tri = model->Surface( i )->geometry;
			const bool isUsed = tri != NULL && tri->numIndexes > 0 && tri->verts != NULL && model->Surface( i )->shader->Coverage() != MC_TRANSLUCENT;
			found->meshes.push_back( isUsed ? numMeshes++ : -1 );
			if ( isUsed ) {
				found->unwrap.AddMesh( tri->verts[0].xyz.ToFloatPtr(), tri->verts[0].normal.ToFloatPtr(), sizeof( idDrawVert ), tri->numVerts, tri->indexes, tri->numIndexes );
			}
		}
		if ( numMeshes == 0 ) {
			found.reset();
			return NULL;
		}
		found->unwrap.FindCharts();
	}
	found->unwrap.Pack( texelSize, pageSize );
	found->texelSize = texelSize;
	found->pageSize = pageSize;

	for ( int i = 0; i < model->NumSurfaces(); i++ ) {
		modelSurface_t *surf = const_cast<modelSurface_t *>( model->Surface( i ) );
		if ( found->meshes[i] != -1 ) {
			const idUnwrap::mesh_t &mesh = found->unwrap.GetMesh( found->meshes[i] );
			if ( !isKnown ) {
				srfTriangles_t *old = surf->geometry;
				surf->geometry = R_RebuildSurface( old, mesh );
				R_FreeStaticTriSurf( old );
			}
			for ( int j = 0; j < surf->geometry->numVerts; j++ ) {
				unsigned short *to = surf->geometry->verts[j].lightmap;
				to[0] = (unsigned short)idMath::ClampInt( 0, 0xFFFF, idMath::Ftoi( mesh.verts[j].x * LIGHTMAP_COORD_SCALE + 0.5f ) );
				to[1] = (unsigned short)idMath::ClampInt( 0, 0xFFFF, idMath::Ftoi( mesh.verts[j].y * LIGHTMAP_COORD_SCALE + 0.5f ) );
				to[2] = (unsigned short)mesh.verts[j].sheet;
			}
			R_FreeStaticTriSurfVertexCaches( surf->geometry );
		}
		if ( !isKnown ) {
			found->geometry.push_back( surf->geometry );
		}
	}
	msec += Sys_MillisecondsPrecise() - start;
	return found.get();
}

/*
================
R_IsBakedModel
================
*/
static bool R_IsBakedModel( const idRenderEntityLocal *def ) {
	return def != NULL && def->parms.isStatic && def->parms.hModel != NULL && def->parms.hModel->IsDynamicModel() == DM_STATIC;
}

/*
================
R_NeedsLightmap
================
*/
static bool R_NeedsLightmap( const idRenderEntityLocal *def ) {
	if ( !R_IsBakedModel( def ) || def->parms.hModel->IsStaticWorldModel() || def->parms.bakedLight == BAKED_LIGHT_PROBES ) {
		return false;
	}
	const idVec3 size = def->referenceBounds[1] - def->referenceBounds[0];
	return def->parms.bakedLight == BAKED_LIGHT_LIGHTMAP || Max( size.x, Max( size.y, size.z ) ) >= LIGHTMAP_MODEL_SIZE;
}

/*
================
idLightmapScene::AddModelSheets
================
*/
void idLightmapScene::AddModelSheets( const idRenderEntityLocal *def ) {
	for ( const idUnwrap::sheet_t &sheet : unwrappedModels[def->parms.hModel->Name()]->unwrap.GetSheets() ) {
		chart_t chart{};
		chart.plane.Zero();
		chart.model = world->localModels.Num() + def->index;
		chart.place = (int)places.size();
		chart.texelSize = texelSize;
		chart.width = sheet.width;
		chart.height = sheet.height;
		charts.push_back( chart );
		places.push_back( bakedPlace_t() );
	}
}

/*
================
idLightmapScene::AddModelTexels
================
*/
void idLightmapScene::AddModelTexels( const idRenderEntityLocal *def, const unwrappedModel_t &model ) {
	struct closest_t {
		float		dist = idMath::INFINITY;
		bakeTexel_t	texel;
	};
	const std::vector<idUnwrap::sheet_t> &sheets = model.unwrap.GetSheets();
	std::vector<std::vector<closest_t>> closest( sheets.size() );
	for ( size_t i = 0; i < sheets.size(); i++ ) {
		closest[i].resize( (size_t)sheets[i].width * sheets[i].height );
	}

	for ( int i = 0; i < def->parms.hModel->NumSurfaces(); i++ ) {
		const modelSurface_t *surf = def->parms.hModel->Surface( i );
		const idMaterial *material = R_RemapShaderBySkin( surf->shader, def->parms.customSkin, def->parms.customShader );
		if ( model.meshes[i] == -1 || material == NULL || !material->IsDrawn() || !material->ReceivesLighting() ) {
			continue;
		}
		const std::vector<idUnwrap::vert_t> &places2D = model.unwrap.GetMesh( model.meshes[i] ).verts;
		const srfTriangles_t *tri = surf->geometry;
		for ( int j = 0; j < tri->numIndexes; j += 3 ) {
			// from here on, the front is counterclockwise
			const int numbers[3] = { tri->indexes[j], tri->indexes[j + 2], tri->indexes[j + 1] };
			const int sheet = places2D[numbers[0]].sheet - 1;
			if ( sheet < 0 ) {
				continue;
			}
			idVec2 corners[3], mins( idMath::INFINITY, idMath::INFINITY ), maxs( -idMath::INFINITY, -idMath::INFINITY );
			idVec3 positions[3], normals[3];
			for ( int k = 0; k < 3; k++ ) {
				corners[k].Set( places2D[numbers[k]].x, places2D[numbers[k]].y );
				positions[k] = tri->verts[numbers[k]].xyz * def->parms.axis + def->parms.origin;
				normals[k] = tri->verts[numbers[k]].normal * def->parms.axis;
				mins.x = Min( mins.x, corners[k].x );
				mins.y = Min( mins.y, corners[k].y );
				maxs.x = Max( maxs.x, corners[k].x );
				maxs.y = Max( maxs.y, corners[k].y );
			}
			const idVec3 side1 = positions[1] - positions[0], side2 = positions[2] - positions[0];
			const idVec2 edge1 = corners[1] - corners[0], edge2 = corners[2] - corners[0];
			const float area = edge1.x * edge2.y - edge1.y * edge2.x;
			idVec3 flat = side1.Cross( side2 );
			if ( flat.Normalize() == 0.0f || idMath::Fabs( area ) < 1.0e-6f ) {
				continue;
			}
			// where a texel to the side is in the world
			const idVec3 across = ( side1 * edge2.y - side2 * edge1.y ) / area;
			const idVec3 down = ( side2 * edge1.x - side1 * edge2.x ) / area;

			const int width = sheets[sheet].width, height = sheets[sheet].height;
			for ( int y = Max( (int)( mins.y - 1.0f ), 0 ); y < Min( (int)maxs.y + 2, height ); y++ ) {
				for ( int x = Max( (int)( mins.x - 1.0f ), 0 ); x < Min( (int)maxs.x + 2, width ); x++ ) {
					const idVec2 middle( x + 0.5f, y + 0.5f );
					const idVec2 inside = ClosestInTriangle( middle, corners );
					const float dist = ( inside - middle ).LengthSqr();
					closest_t &to = closest[sheet][(size_t)y * width + x];
					if ( dist >= to.dist || idMath::Fabs( inside.x - middle.x ) > 1.01f || idMath::Fabs( inside.y - middle.y ) > 1.01f ) {
						continue;
					}
					to.dist = dist;
					const idVec2 offset = inside - corners[0];
					const float second = ( offset.x * edge2.y - offset.y * edge2.x ) / area;
					const float third = ( edge1.x * offset.y - edge1.y * offset.x ) / area;
					to.texel.inside = positions[0] + side1 * second + side2 * third;
					// thin triangles can be stretched a lot
					idVec3 outward = across * ( middle.x - inside.x ) + down * ( middle.y - inside.y );
					const float length = outward.Length();
					if ( length > texelSize * 2.0f ) {
						outward *= texelSize * 2.0f / length;
					}
					to.texel.position = to.texel.inside + outward;
					to.texel.normal = normals[0] * ( 1.0f - second - third ) + normals[1] * second + normals[2] * third;
					if ( to.texel.normal * flat > 0.1f ) {
						to.texel.normal.Normalize();
					} else {
						to.texel.normal = flat;
					}
					to.texel.coord = x | y << 16;
					to.texel.chart = numCharts + places2D[numbers[0]].chart;
				}
			}
		}
	}

	for ( size_t i = 0; i < sheets.size(); i++ ) {
		const bakedPlace_t &place = places[def->bakedPlace + i];
		for ( const closest_t &from : closest[i] ) {
			if ( from.dist != idMath::INFINITY ) {
				texels.push_back( from.texel );
				texels.back().coord += place.x | place.y << 16;
				texels.back().page = place.page;
			}
		}
	}
	numCharts += model.unwrap.NumCharts();
}

/*
===============================================================================

	What blocks and reflects light

===============================================================================
*/

/*
================
AverageColor

Of a material, as a linear color
================
*/
static idVec3 AverageColor( const idMaterial *material ) {
	static std::map<idStr, idVec3, bool (*)( const idStr &, const idStr & )> images( []( const idStr &a, const idStr &b ) { return a.Cmp( b ) < 0; } );
	const idMaterialModel *model = material->GetModel();
	const float *regs = material->ConstantRegisters();
	idVec3 color( 0.5f, 0.5f, 0.5f );
	int nextImage = 0, nextRegister = 0;

	if ( model == NULL ) {
		return color;
	}
	for ( int i = 0; i < model->values.Num(); i++ ) {
		const materialModelValue_t &value = model->values[i];
		const char *name = model->fields[i].name;
		if ( value.type != MMV_IMAGE ) {
			if ( idStr::Icmp( name, "baseColor" ) == 0 && value.count >= 3 && regs != NULL ) {
				for ( int j = 0; j < 3; j++ ) {
					color[j] *= R_LinearColor( regs[material->GetModelRegisters()[nextRegister + j]] );
				}
			}
			nextRegister += value.count;
			continue;
		}
		const idImage *image = material->GetModelImages()[nextImage++];
		if ( idStr::Icmp( name, "baseColorMap" ) != 0 ) {
			continue;
		}
		const auto found = images.find( image->imgName );
		if ( found != images.end() ) {
			color = found->second;
			continue;
		}
		byte *pixels = NULL;
		int width = 0, height = 0;
		color.Set( 1.0f, 1.0f, 1.0f );
		if ( image->imgName[0] != '_' ) {
			R_LoadImageProgram( image->imgName, &pixels, &width, &height, NULL );
		}
		if ( pixels != NULL ) {
			double sum[3] = {};
			for ( int j = 0; j < width * height * 4; j++ ) {
				if ( ( j & 3 ) != 3 ) {
					sum[j & 3] += R_LinearColor( pixels[j] / 255.0f );
				}
			}
			for ( int j = 0; j < 3; j++ ) {
				color[j] = (float)( sum[j] / ( width * height ) );
			}
			R_StaticFree( pixels );
		}
		images[image->imgName] = color;
	}
	return color;
}

/*
================
idLightmapScene::AddTriangles
================
*/
void idLightmapScene::AddTriangles( const srfTriangles_t *tri, const idMaterial *material, const idRenderEntityLocal *def ) {
	// Holes aren't known here, so leaves and grates let all light through
	if ( tri == NULL || !material->SurfaceCastsShadow() || material->Coverage() != MC_OPAQUE ) {
		return;
	}
	const bool isWorld = def->parms.hModel->IsStaticWorldModel();
	const idVec3 color = AverageColor( material );
	for ( int i = 0; i < tri->numIndexes; i += 3 ) {
		// from here on, the front is counterclockwise
		const idDrawVert *corners[3] = { &tri->verts[tri->indexes[i]], &tri->verts[tri->indexes[i + 2]], &tri->verts[tri->indexes[i + 1]] };
		if ( isWorld && corners[0]->lightmap[2] == LIGHTMAP_NOT_STATIC ) {
			continue;
		}
		bakeTriangle_t to;
		memset( (void *)&to, 0, sizeof( to ) );
		to.corner = corners[0]->xyz * def->parms.axis + def->parms.origin;
		to.edge1 = ( corners[1]->xyz - corners[0]->xyz ) * def->parms.axis;
		to.edge2 = ( corners[2]->xyz - corners[0]->xyz ) * def->parms.axis;
		to.isTwoSided = material->GetCullType() == CT_TWO_SIDED;
		to.color = color;
		const int page = corners[0]->lightmap[2];
		if ( page != 0 && ( isWorld || def->bakedPlace != 0 ) ) {
			idVec2 coords[3];
			for ( int j = 0; j < 3; j++ ) {
				coords[j].Set( corners[j]->lightmap[0] / (float)LIGHTMAP_COORD_SCALE, corners[j]->lightmap[1] / (float)LIGHTMAP_COORD_SCALE );
			}
			to.page = page;
			to.coord = coords[0];
			to.coordEdge1 = coords[1] - coords[0];
			to.coordEdge2 = coords[2] - coords[0];
			if ( !isWorld ) {
				const bakedPlace_t &place = places[def->bakedPlace + page - 1];
				to.page = place.page;
				to.coord += idVec2( (float)place.x, (float)place.y );
			}
		}
		triangles.push_back( to );
	}
}

/*
================
TriangleBounds
================
*/
static idBounds TriangleBounds( const bakeTriangle_t &triangle ) {
	idBounds bounds( triangle.corner );
	bounds.AddPoint( triangle.corner + triangle.edge1 );
	bounds.AddPoint( triangle.corner + triangle.edge2 );
	return bounds;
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
idLightmapScene::AddNode

Splits the triangles about where rays have the least to do
================
*/
void idLightmapScene::AddNode( int first, int num ) {
	idBounds nodeBounds;
	nodeBounds.Clear();
	for ( int i = 0; i < num; i++ ) {
		nodeBounds.AddBounds( TriangleBounds( triangles[first + i] ) );
	}
	const size_t number = nodes.size();
	nodes.emplace_back();

	int numLeft = 0;
	if ( num > MAX_NODE_TRIANGLES ) {
		// only tries a few places along each axis, or this would take long for a million triangles
		static const int NUM_BINS = 16;
		idBounds centers;
		centers.Clear();
		for ( int i = 0; i < num; i++ ) {
			centers.AddPoint( TriangleBounds( triangles[first + i] ).GetCenter() );
		}
		const auto FindBin = [&centers]( const bakeTriangle_t &triangle, int axis ) {
			const float size = centers[1][axis] - centers[0][axis];
			return Min( (int)( ( TriangleBounds( triangle ).GetCenter()[axis] - centers[0][axis] ) / size * NUM_BINS ), NUM_BINS - 1 );
		};
		float bestCost = idMath::INFINITY;
		int bestAxis = -1, bestBin = 0;
		for ( int axis = 0; axis < 3; axis++ ) {
			if ( centers[1][axis] - centers[0][axis] < 0.001f ) {
				continue;
			}
			idBounds bins[NUM_BINS];
			int counts[NUM_BINS] = {};
			for ( idBounds &bin : bins ) {
				bin.Clear();
			}
			for ( int i = 0; i < num; i++ ) {
				const int bin = FindBin( triangles[first + i], axis );
				bins[bin].AddBounds( TriangleBounds( triangles[first + i] ) );
				counts[bin]++;
			}
			float costs[NUM_BINS];
			idBounds sum;
			sum.Clear();
			for ( int i = NUM_BINS - 1, count = 0; i > 0; i-- ) {
				sum.AddBounds( bins[i] );
				count += counts[i];
				costs[i] = count > 0 ? SurfaceArea( sum ) * count : 0.0f;
			}
			sum.Clear();
			for ( int i = 1, count = 0; i < NUM_BINS; i++ ) {
				sum.AddBounds( bins[i - 1] );
				count += counts[i - 1];
				if ( count == 0 || count == num ) {
					continue;
				}
				const float cost = SurfaceArea( sum ) * count + costs[i];
				if ( cost < bestCost ) {
					bestCost = cost;
					bestAxis = axis;
					bestBin = i;
				}
			}
		}
		if ( bestAxis != -1 ) {
			const auto middle = std::partition( triangles.begin() + first, triangles.begin() + first + num, [&]( const bakeTriangle_t &triangle ) {
				return FindBin( triangle, bestAxis ) < bestBin;
			} );
			numLeft = (int)( middle - triangles.begin() ) - first;
		}
		if ( numLeft == 0 || numLeft == num ) {
			numLeft = num / 2;		// all of them are in the same place
		}
		AddNode( first, numLeft );
		AddNode( first + numLeft, num - numLeft );
	}

	bakeNode_t &node = nodes[number];
	node.mins = nodeBounds[0] - idVec3( 0.01f, 0.01f, 0.01f );
	node.maxs = nodeBounds[1] + idVec3( 0.01f, 0.01f, 0.01f );
	node.first = first;
	node.next = (unsigned int)nodes.size() | ( numLeft == 0 ? num : 0 ) << 24;
}

/*
================
idLightmapScene::FindShadowChannels

A texel has the shadows of four lights. Lights that reach the same place need different ones, and those that don't get one
keep their shadow maps. So does the sun, whose shadow maps are finer than a lightmap. Rects and capsules come first, because
their live shadows take the most time
================
*/
void idLightmapScene::FindShadowChannels() {
	std::vector<size_t> order;
	for ( int wantArea = 1; wantArea >= 0; wantArea-- ) {
		for ( size_t i = 0; i < lights.size(); i++ ) {
			if ( R_IsAreaLight( lights[i]->parms.type ) == ( wantArea != 0 ) ) {
				order.push_back( i );
			}
		}
	}
	for ( size_t number = 0; number < order.size(); number++ ) {
		const size_t i = order[number];
		idBounds reach;
		int used = 0;
		reach.FromTransformedBounds( idBounds( -lights[i]->box.GetExtents(), lights[i]->box.GetExtents() ), lights[i]->box.GetCenter(), lights[i]->box.GetAxis() );
		for ( size_t before = 0; before < number; before++ ) {
			const size_t j = order[before];
			idBounds other;
			other.FromTransformedBounds( idBounds( -lights[j]->box.GetExtents(), lights[j]->box.GetExtents() ), lights[j]->box.GetCenter(), lights[j]->box.GetAxis() );
			if ( lights[j]->bakedShadowChannel != -1 && reach.IntersectsBounds( other ) ) {
				used |= 1 << lights[j]->bakedShadowChannel;
			}
		}
		lights[i]->bakedShadowChannel = -1;
		if ( mobilities[i] != LIGHT_STATIONARY || lights[i]->parms.noShadows || lights[i]->parms.type == LIGHT_DIRECTIONAL ) {
			continue;
		}
		for ( int channel = 0; channel < 4; channel++ ) {
			if ( !( used & 1 << channel ) ) {
				lights[i]->bakedShadowChannel = channel;
				break;
			}
		}
		if ( lights[i]->bakedShadowChannel == -1 ) {
			const idVec3 &origin = lights[i]->parms.origin;
			common->Warning( "The stationary light at %s overlaps with more than 3 others, so its shadows aren't baked", origin.ToString( 0 ) );
		}
	}
}

/*
================
idLightmapScene::Build
================
*/
void idLightmapScene::Build( idRenderWorldLocal *renderWorld, float size, int newPageSize, lightMobility_t mobility ) {
	world = renderWorld;
	texelSize = size;
	pageSize = newPageSize;
	sky = vec3_origin;
	unwrapMsec = 0.0;
	places.resize( 1 );
	memset( (void *)places.data(), 0, sizeof( bakedPlace_t ) );

	for ( int i = 0; i < world->localModels.Num(); i++ ) {
		const idRenderModel *model = world->localModels[i];
		if ( !model->IsStaticWorldModel() ) {
			continue;
		}
		const size_t first = charts.size();
		for ( int j = 0; j < model->NumSurfaces(); j++ ) {
			srfTriangles_t *tri = model->Surface( j )->geometry;
			idBounds others;
			others.Clear();
			for ( int k = 0; k < tri->numVerts; k++ ) {
				if ( tri->verts[k].lightmap[2] != LIGHTMAP_NOT_STATIC ) {
					tri->verts[k].lightmap[2] = 0;
				} else {
					others.AddPoint( tri->verts[k].xyz );
				}
			}
			if ( !others.IsCleared() ) {
				notStatic.push_back( others );
			}
			// what glows doesn't need light
			const idMaterial *material = model->Surface( j )->shader;
			if ( material->ReceivesLighting() && material->IsDrawn() ) {
				FindCharts( tri, i );
			}
		}
		MergeCharts( first );
	}
	std::vector<std::pair<idRenderEntityLocal *, const unwrappedModel_t *>> models;
	for ( int i = 0; i < world->entityDefs.Num(); i++ ) {
		idRenderEntityLocal *def = world->entityDefs[i];
		const unwrappedModel_t *model = R_NeedsLightmap( def ) ? R_UnwrapModel( def->parms.hModel, texelSize, pageSize, unwrapMsec ) : NULL;
		if ( model != NULL && !model->unwrap.GetSheets().empty() ) {
			def->bakedPlace = (int)places.size();
			AddModelSheets( def );
			models.push_back( std::make_pair( def, model ) );
		}
	}
	PackCharts();

	for ( size_t i = 0; i < charts.size(); i++ ) {
		const chart_t &chart = charts[i];
		if ( chart.place != 0 ) {
			places[chart.place] = { (unsigned int)chart.pageX, (unsigned int)chart.pageY, (unsigned int)chart.page, 0 };
			continue;
		}
		for ( const auto &corner : chart.corners ) {
			idDrawVert &vert = corner.first->verts[corner.second];
			const float x = vert.xyz[( chart.axis + 1 ) % 3] / chart.texelSize - chart.x + chart.pageX;
			const float y = vert.xyz[( chart.axis + 2 ) % 3] / chart.texelSize - chart.y + chart.pageY;
			vert.lightmap[0] = (unsigned short)idMath::ClampInt( 0, 0xFFFF, idMath::Ftoi( x * LIGHTMAP_COORD_SCALE + 0.5f ) );
			vert.lightmap[1] = (unsigned short)idMath::ClampInt( 0, 0xFFFF, idMath::Ftoi( y * LIGHTMAP_COORD_SCALE + 0.5f ) );
			vert.lightmap[2] = (unsigned short)chart.page;
		}
		AddTexels( chart, (int)i );
	}
	numCharts = (int)charts.size();
	for ( const auto &model : models ) {
		AddModelTexels( model.first, *model.second );
	}

	for ( int i = 0; i < world->entityDefs.Num(); i++ ) {
		const idRenderEntityLocal *def = world->entityDefs[i];
		if ( !R_IsBakedModel( def ) || def->parms.noShadow ) {
			continue;
		}
		const idRenderModel *model = def->parms.hModel;
		for ( int j = 0; j < model->NumSurfaces(); j++ ) {
			const idMaterial *material = R_RemapShaderBySkin( model->Surface( j )->shader, def->parms.customSkin, def->parms.customShader );
			if ( material != NULL ) {
				AddTriangles( model->Surface( j )->geometry, material, def );
			}
		}
	}
	bounds.Clear();
	for ( const bakeTriangle_t &triangle : triangles ) {
		bounds.AddBounds( TriangleBounds( triangle ) );
	}
	if ( !triangles.empty() ) {
		AddNode( 0, (int)triangles.size() );
	}

	// the new coordinates have to be uploaded, and what is made from the old vertexes has to go.
	// This also makes new lights
	for ( int i = 0; i < world->localModels.Num(); i++ ) {
		for ( int j = 0; j < world->localModels[i]->NumSurfaces(); j++ ) {
			R_FreeStaticTriSurfVertexCaches( world->localModels[i]->Surface( j )->geometry );
		}
	}
	world->RegenerateWorld();

	for ( int i = 0; i < world->lightDefs.Num(); i++ ) {
		idRenderLightLocal *light = world->lightDefs[i];
		if ( light == NULL ) {
			continue;
		}
		light->bakedShadowChannel = -1;
		if ( light->parms.mobility == LIGHT_MOVABLE ) {
			continue;
		}
		lights.push_back( light );
		mobilities.push_back( mobility != NUM_LIGHT_MOBILITIES ? mobility : light->parms.mobility );
		if ( light->parms.type == LIGHT_VOLUME ) {
			sky += R_FindLampColor( light );		// it comes from everywhere, so nothing of it is live
			mobilities.back() = LIGHT_STATIC;
		}
	}
	FindShadowChannels();
}

/*
================
R_FindLampColor

The same as in RB_CreateSingleDrawInteractions. Images of lights aren't supported yet
================
*/
idVec3 R_FindLampColor( const idRenderLightLocal *light ) {
	const idMaterial *shader = light->lightShader;
	std::vector<float> regs( shader->GetNumRegisters() );
	viewDef_t view;
	memset( (void *)&view, 0, sizeof( view ) );
	shader->EvaluateRegisters( regs.data(), light->parms.shaderParms, &view, NULL );

	idVec3 color = vec3_origin;
	for ( int i = 0; i < shader->GetNumStages(); i++ ) {
		const shaderStage_t *stage = shader->GetStage( i );
		if ( regs[stage->conditionRegister] == 0.0f ) {
			continue;
		}
		for ( int j = 0; j < 3; j++ ) {
			color[j] += r_lightScale.GetFloat() * light->color[j] * R_LinearColor( regs[stage->color.registers[j]] );
		}
	}
	return color;
}

/*
================
R_BakedMobility
================
*/
lightMobility_t R_BakedMobility( const idRenderLightLocal *light ) {
	return r_bakedLighting.GetBool() && renderBackend.GetBakedWorld() == light->world ? light->bakedAs : LIGHT_MOVABLE;
}

/*
================
R_BakeLighting_f
================
*/
static void R_BakeLighting_f( const idCmdArgs &args ) {
	if ( tr.primaryWorld == NULL || !renderBackend.IsActive() ) {
		common->Printf( "There is no level\n" );
		return;
	}
	const float texelSize = args.Argc() > 1 ? idMath::ClampFloat( 0.5f, 64.0f, atof( args.Argv( 1 ) ) ) : 2.0f;
	const int numRays = args.Argc() > 2 ? idMath::ClampInt( 16, 16384, atoi( args.Argv( 2 ) ) ) : 1024;
	const int pageSize = args.Argc() > 3 ? idMath::ClampInt( 128, 4096, atoi( args.Argv( 3 ) ) ) : 1024;
	const lightMobility_t mobility = idStr::Icmp( args.Argv( 4 ), "stationary" ) == 0 ? LIGHT_STATIONARY : idStr::Icmp( args.Argv( 4 ), "static" ) == 0 ? LIGHT_STATIC : NUM_LIGHT_MOBILITIES;
	renderBackend.BakeLighting( tr.primaryWorld, texelSize, numRays, pageSize, mobility );
}

/*
================
R_InitLightmaps
================
*/
void R_InitLightmaps() {
	cmdSystem->AddCommand( "bakeLighting", R_BakeLighting_f, CMD_FL_RENDERER, "bakes the light of static and stationary lights. bakeLighting [size of a texel, 2] [rays, 1024] [size of a lightmap, 1024] [stationary or static, for all of them]" );
}
