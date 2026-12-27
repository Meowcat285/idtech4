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

#include <algorithm>

#include "sys/platform.h"
#include "renderer/tr_local.h"
#include "renderer/Model_local.h"

#include "renderer/Occlusion.h"

// smaller triangles than this aren't worth the time to draw them, in square units
const float MIN_OCCLUDER_AREA = 256.0f;

// things that touch a wall aren't hidden by it
const float OCCLUSION_EPSILON = 1.001f;

idOcclusionBuffer occlusionBuffer;

/*
===============================================================================

	idOccluderMesh

===============================================================================
*/

/*
===============
IsOccluderMaterial

Only what always writes depth in every pixel can hide something
===============
*/
static bool IsOccluderMaterial( const idMaterial *material ) {
	return material != NULL && material->IsDrawn() && !material->IsDiscrete() && !material->HasSubview()
			&& material->Coverage() == MC_OPAQUE && material->GetSort() <= (float)SS_OPAQUE
			&& !material->HasConditions() && !material->SuppressInSubview()
			&& material->GetCullType() != CT_BACK_SIDED;
}

/*
===============
idOccluderMesh::Create
===============
*/
idOccluderMesh *idOccluderMesh::Create( const idRenderModelStatic *model ) {
	idOccluderMesh *mesh = new idOccluderMesh;

	mesh->triangles.SetGranularity( 256 );

	for ( int i = 0; i < model->NumSurfaces(); i++ ) {
		const modelSurface_t *surf = model->Surface( i );
		const srfTriangles_t *tri = surf->geometry;

		if ( !tri || !tri->verts || !IsOccluderMaterial( surf->shader ) ) {
			continue;
		}
		for ( int j = 0; j < tri->numIndexes; j += 3 ) {
			triangle_t triangle;

			for ( int k = 0; k < 3; k++ ) {
				triangle.verts[k] = tri->verts[ tri->indexes[j + k] ].xyz;
			}
			// the same direction as in R_DeriveFacePlanes
			idVec3 normal = ( triangle.verts[0] - triangle.verts[1] ).Cross( triangle.verts[2] - triangle.verts[1] );
			if ( normal.Normalize() * 0.5f < MIN_OCCLUDER_AREA ) {
				continue;
			}
			triangle.plane.SetNormal( normal );
			triangle.plane.FitThroughPoint( triangle.verts[0] );
			triangle.twoSided = ( surf->shader->GetCullType() == CT_TWO_SIDED );
			mesh->triangles.Append( triangle );
		}
	}

	if ( mesh->triangles.Num() == 0 ) {
		delete mesh;
		return NULL;
	}
	mesh->CreateClusters_r( 0, mesh->triangles.Num() );
	mesh->triangles.Condense();
	return mesh;
}

/*
===============
idOccluderMesh::CreateClusters_r

Splits the triangles into groups that are near each other
===============
*/
void idOccluderMesh::CreateClusters_r( int first, int num ) {
	idBounds bounds;

	bounds.Clear();
	for ( int i = first; i < first + num; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			bounds.AddPoint( triangles[i].verts[j] );
		}
	}

	if ( num <= OCCLUDER_CLUSTER_TRIANGLES ) {
		occluderCluster_t &cluster = clusters.Alloc();
		cluster.bounds = bounds;
		cluster.firstTriangle = first;
		cluster.numTriangles = num;
		return;
	}

	const idVec3 size = bounds[1] - bounds[0];
	const int axis = ( size[0] >= size[1] && size[0] >= size[2] ) ? 0 : ( size[1] >= size[2] ) ? 1 : 2;
	triangle_t *begin = triangles.Ptr() + first;

	std::nth_element( begin, begin + num / 2, begin + num, [axis]( const triangle_t &a, const triangle_t &b ) {
		return a.verts[0][axis] + a.verts[1][axis] + a.verts[2][axis] < b.verts[0][axis] + b.verts[1][axis] + b.verts[2][axis];
	} );
	CreateClusters_r( first, num / 2 );
	CreateClusters_r( first + num / 2, num - num / 2 );
}

/*
===============================================================================

	idOcclusionBuffer

===============================================================================
*/

/*
===============
idOcclusionBuffer::idOcclusionBuffer
===============
*/
idOcclusionBuffer::idOcclusionBuffer( void ) {
	active = false;
	width = 0;
	height = 0;
	numClipPlanes = 0;
	numDrawnTriangles = 0;
	farthest = 0.0f;
	visibleClusters.SetGranularity( 256 );
}

/*
===============
idOcclusionBuffer::Begin
===============
*/
void idOcclusionBuffer::Begin( const viewDef_t *viewDef ) {
	const int viewWidth = viewDef->viewport.x2 - viewDef->viewport.x1 + 1;
	const int viewHeight = viewDef->viewport.y2 - viewDef->viewport.y1 + 1;

	active = false;
	numDrawnTriangles = 0;
	farthest = 0.0f;
	visibleClusters.SetNum( 0, false );

	if ( viewWidth <= 0 || viewHeight <= 0 ) {
		return;
	}
	if ( viewWidth >= viewHeight ) {
		width = MAX_WIDTH;
		height = MAX_WIDTH * viewHeight / viewWidth;
	} else {
		height = MAX_HEIGHT;
		width = MAX_HEIGHT * viewWidth / viewHeight;
	}
	// pixels don't have to be square, but tiles have to be complete
	width = idMath::ClampInt( TILE_SIZE, MAX_WIDTH, ( width + TILE_SIZE - 1 ) / TILE_SIZE * TILE_SIZE );
	height = idMath::ClampInt( TILE_SIZE, MAX_HEIGHT, ( height + TILE_SIZE - 1 ) / TILE_SIZE * TILE_SIZE );

	zNear = r_znear.GetFloat();
	if ( viewDef->renderView.cramZNear ) {
		zNear *= 0.25f;
	}
	viewOrigin = viewDef->renderView.vieworg;
	for ( int i = 0; i < 5; i++ ) {
		frustum[i] = viewDef->frustum[i];
	}
	numClipPlanes = viewDef->numClipPlanes;
	for ( int i = 0; i < numClipPlanes; i++ ) {
		clipPlanes[i] = viewDef->clipPlanes[i];
	}

	// the third row of the projection isn't needed, because the distance is enough for the depth
	const float *view = viewDef->worldSpace.modelViewMatrix;
	const float *projection = viewDef->projectionMatrix;
	const int rows[3] = { 0, 1, 3 };
	const float scale[2] = { width * 0.5f, height * 0.5f };

	for ( int j = 0; j < 4; j++ ) {
		for ( int i = 0; i < 3; i++ ) {
			worldToClip[i][j] = 0.0f;
			for ( int k = 0; k < 4; k++ ) {
				worldToClip[i][j] += projection[k * 4 + rows[i]] * view[j * 4 + k];
			}
		}
		for ( int i = 0; i < 2; i++ ) {
			worldToClip[i][j] = ( worldToClip[i][j] + worldToClip[2][j] ) * scale[i];
		}
	}

	memset( depth, 0, width * height * sizeof( depth[0] ) );
	memset( tileDepth, 0, sizeof( tileDepth ) );
	memset( tileChanged, 0, sizeof( tileChanged ) );
	active = true;
}

/*
===============
idOcclusionBuffer::Project

Returns false if a point is too near or behind the view
===============
*/
bool idOcclusionBuffer::Project( const idVec3 *points, int numPoints, float mins[2], float maxs[2], float &nearest ) const {
	mins[0] = mins[1] = idMath::INFINITY;
	maxs[0] = maxs[1] = -idMath::INFINITY;
	nearest = 0.0f;

	for ( int i = 0; i < numPoints; i++ ) {
		const idVec3 &p = points[i];
		const float w = worldToClip[2][0] * p[0] + worldToClip[2][1] * p[1] + worldToClip[2][2] * p[2] + worldToClip[2][3];

		if ( w <= zNear ) {
			return false;
		}

		const float inverse = 1.0f / w;
		for ( int j = 0; j < 2; j++ ) {
			const float v = ( worldToClip[j][0] * p[0] + worldToClip[j][1] * p[1] + worldToClip[j][2] * p[2] + worldToClip[j][3] ) * inverse;
			mins[j] = Min( mins[j], v );
			maxs[j] = Max( maxs[j], v );
		}
		nearest = Max( nearest, inverse );
	}
	return true;
}

/*
===============
idOcclusionBuffer::UpdateTile
===============
*/
void idOcclusionBuffer::UpdateTile( int tileX, int tileY ) const {
	const float *row = depth + tileY * TILE_SIZE * width + tileX * TILE_SIZE;
	float farthest[TILE_SIZE];

	// column by column, because compilers can use vector instructions for that
	for ( int x = 0; x < TILE_SIZE; x++ ) {
		farthest[x] = row[x];
	}
	for ( int y = 1; y < TILE_SIZE; y++ ) {
		row += width;
		for ( int x = 0; x < TILE_SIZE; x++ ) {
			farthest[x] = ( row[x] < farthest[x] ) ? row[x] : farthest[x];
		}
	}
	for ( int x = 1; x < TILE_SIZE; x++ ) {
		farthest[0] = Min( farthest[0], farthest[x] );
	}

	const int tile = tileY * ( MAX_WIDTH / TILE_SIZE ) + tileX;
	tileDepth[tile] = farthest[0];
	tileChanged[tile] = false;
}

/*
===============
idOcclusionBuffer::UpdateFarthest

Whatever is farther away than all of the buffer is hidden, wherever it is
===============
*/
void idOcclusionBuffer::UpdateFarthest( void ) {
	farthest = idMath::INFINITY;
	for ( int y = 0; y < height / TILE_SIZE; y++ ) {
		for ( int x = 0; x < width / TILE_SIZE; x++ ) {
			const int tile = y * ( MAX_WIDTH / TILE_SIZE ) + x;
			if ( tileChanged[tile] ) {
				UpdateTile( x, y );
			}
			farthest = Min( farthest, tileDepth[tile] );
		}
	}
}

/*
===============
idOcclusionBuffer::IsAreaHidden
===============
*/
bool idOcclusionBuffer::IsAreaHidden( const float mins[2], const float maxs[2], float nearest ) const {
	// a pixel more in every direction, because walls cover pixels whose center they cover
	const int x1 = (int)idMath::ClampFloat( 0.0f, (float)width, mins[0] - 1.0f );
	const int y1 = (int)idMath::ClampFloat( 0.0f, (float)height, mins[1] - 1.0f );
	const int x2 = (int)idMath::ClampFloat( -1.0f, (float)( width - 1 ), maxs[0] + 1.0f );
	const int y2 = (int)idMath::ClampFloat( -1.0f, (float)( height - 1 ), maxs[1] + 1.0f );

	if ( x1 > x2 || y1 > y2 ) {
		return false;	// off the screen, which isn't decided here
	}

	const float limit = nearest * OCCLUSION_EPSILON;
	const int tilesPerRow = MAX_WIDTH / TILE_SIZE;

	for ( int ty = y1 / TILE_SIZE; ty <= y2 / TILE_SIZE; ty++ ) {
		for ( int tx = x1 / TILE_SIZE; tx <= x2 / TILE_SIZE; tx++ ) {
			const int tile = ty * tilesPerRow + tx;
			const int left = tx * TILE_SIZE;
			const int top = ty * TILE_SIZE;
			const int right = left + TILE_SIZE;
			const int bottom = top + TILE_SIZE;

			if ( tileChanged[tile] ) {
				UpdateTile( tx, ty );
			}
			if ( tileDepth[tile] > limit ) {
				continue;
			}
			if ( left >= x1 && right - 1 <= x2 && top >= y1 && bottom - 1 <= y2 ) {
				return false;
			}
			for ( int y = Max( top, y1 ); y <= Min( bottom - 1, y2 ); y++ ) {
				const float *row = depth + y * width;
				for ( int x = Max( left, x1 ); x <= Min( right - 1, x2 ); x++ ) {
					if ( row[x] <= limit ) {
						return false;
					}
				}
			}
		}
	}
	return true;
}

/*
===============
idOcclusionBuffer::IsHidden
===============
*/
bool idOcclusionBuffer::IsHidden( const idVec3 *points, int numPoints ) const {
	float mins[2], maxs[2], nearest;

	return active && Project( points, numPoints, mins, maxs, nearest ) && IsAreaHidden( mins, maxs, nearest );
}

/*
===============
idOcclusionBuffer::LocalToClip
===============
*/
void idOcclusionBuffer::LocalToClip( const float modelMatrix[16], float localToClip[3][4] ) const {
	for ( int i = 0; i < 3; i++ ) {
		const float *row = worldToClip[i];
		for ( int j = 0; j < 4; j++ ) {
			localToClip[i][j] = row[0] * modelMatrix[j * 4 + 0] + row[1] * modelMatrix[j * 4 + 1] + row[2] * modelMatrix[j * 4 + 2];
		}
		localToClip[i][3] += row[3];
	}
}

/*
===============
idOcclusionBuffer::NearestInBounds

Returns 1 / distance of the nearest corner
===============
*/
float idOcclusionBuffer::NearestInBounds( const idBounds &bounds, const float localToClip[3][4] ) const {
	const float *row = localToClip[2];
	float w = row[3];

	for ( int i = 0; i < 3; i++ ) {
		w += Min( row[i] * bounds[0][i], row[i] * bounds[1][i] );
	}
	return 1.0f / Max( w, zNear );
}

/*
===============
idOcclusionBuffer::IsHidden
===============
*/
bool idOcclusionBuffer::IsHidden( const idBounds &bounds, const float modelMatrix[16] ) const {
	float localToClip[3][4];

	if ( !active || numDrawnTriangles == 0 ) {
		return false;
	}
	LocalToClip( modelMatrix, localToClip );
	return IsHidden( bounds, localToClip );
}

/*
===============
idOcclusionBuffer::IsHidden
===============
*/
bool idOcclusionBuffer::IsHidden( const idBounds &bounds, const float localToClip[3][4] ) const {
	const float nearest = NearestInBounds( bounds, localToClip );
	float mins[2] = { idMath::INFINITY, idMath::INFINITY };
	float maxs[2] = { -idMath::INFINITY, -idMath::INFINITY };

	if ( nearest >= 1.0f / zNear ) {
		return false;		// too near or partly behind the view
	}
	if ( farthest > nearest * OCCLUSION_EPSILON ) {
		return true;
	}
	for ( int i = 0; i < 8; i++ ) {
		const float x = bounds[i & 1][0];
		const float y = bounds[( i >> 1 ) & 1][1];
		const float z = bounds[( i >> 2 ) & 1][2];
		const float inverse = 1.0f / ( localToClip[2][0] * x + localToClip[2][1] * y + localToClip[2][2] * z + localToClip[2][3] );

		for ( int j = 0; j < 2; j++ ) {
			const float v = ( localToClip[j][0] * x + localToClip[j][1] * y + localToClip[j][2] * z + localToClip[j][3] ) * inverse;
			mins[j] = Min( mins[j], v );
			maxs[j] = Max( maxs[j], v );
		}
	}
	return IsAreaHidden( mins, maxs, nearest );
}

/*
===============
idOcclusionBuffer::AddOccluder
===============
*/
void idOcclusionBuffer::AddOccluder( const idOccluderMesh *mesh, const float modelMatrix[16] ) {
	float localToClip[3][4];

	if ( !active ) {
		return;
	}
	LocalToClip( modelMatrix, localToClip );

	for ( int i = 0; i < mesh->clusters.Num(); i++ ) {
		const occluderCluster_t &cluster = mesh->clusters[i];

		// the caller has checked the whole model already
		if ( mesh->clusters.Num() > 1 && R_CullLocalBox( cluster.bounds, modelMatrix, 5, frustum ) ) {
			continue;
		}

		visibleCluster_t &visible = visibleClusters.Alloc();
		visible.mesh = mesh;
		visible.modelMatrix = modelMatrix;
		visible.cluster = &cluster;
		visible.nearest = NearestInBounds( cluster.bounds, localToClip );
	}
}

/*
===============
idOcclusionBuffer::CompareClusters
===============
*/
int idOcclusionBuffer::CompareClusters( const visibleCluster_t *a, const visibleCluster_t *b ) {
	return ( a->nearest < b->nearest ) - ( a->nearest > b->nearest );
}

/*
===============
idOcclusionBuffer::DrawOccluders

From front to back, so that most of what is far away is hidden already and isn't drawn
===============
*/
void idOcclusionBuffer::DrawOccluders( int maxTriangles ) {
	visibleClusters.Sort( CompareClusters );

	for ( int i = 0; i < visibleClusters.Num() && numDrawnTriangles < maxTriangles; i++ ) {
		const visibleCluster_t &visible = visibleClusters[i];
		idVec3 localOrigin;

		if ( ( i & 31 ) == 31 ) {
			UpdateFarthest();
			if ( farthest > visible.nearest * OCCLUSION_EPSILON ) {
				break;		// the rest is even farther away
			}
		}
		if ( IsHidden( visible.cluster->bounds, visible.modelMatrix ) ) {
			continue;
		}
		R_GlobalPointToLocal( visible.modelMatrix, viewOrigin, localOrigin );

		for ( int j = 0; j < visible.cluster->numTriangles; j++ ) {
			const idOccluderMesh::triangle_t &triangle = visible.mesh->triangles[ visible.cluster->firstTriangle + j ];
			idVec3 verts[3];

			if ( !triangle.twoSided && triangle.plane.Distance( localOrigin ) <= 0.0f ) {
				continue;
			}
			for ( int k = 0; k < 3; k++ ) {
				R_LocalPointToGlobal( visible.modelMatrix, triangle.verts[k], verts[k] );
			}
			DrawTriangle( verts );
		}
	}
	UpdateFarthest();
}

/*
===============
ClipPolygon

Keeps the positive side of the plane
===============
*/
static int ClipPolygon( const idPlane &plane, const idVec3 *in, int numIn, idVec3 *out ) {
	int numOut = 0;

	for ( int i = 0; i < numIn; i++ ) {
		const idVec3 &a = in[i];
		const idVec3 &b = in[( i + 1 ) % numIn];
		const float distA = plane.Distance( a );
		const float distB = plane.Distance( b );

		if ( distA >= 0.0f ) {
			out[numOut++] = a;
		}
		if ( ( distA >= 0.0f ) != ( distB >= 0.0f ) ) {
			out[numOut++] = a + ( b - a ) * ( distA / ( distA - distB ) );
		}
	}
	return numOut;
}

/*
===============
idOcclusionBuffer::DrawTriangle
===============
*/
void idOcclusionBuffer::DrawTriangle( const idVec3 verts[3] ) {
	idVec3 buffers[2][4 + MAX_CLIP_PLANES];
	int num = 3;
	int current = 0;

	for ( int i = 0; i < 3; i++ ) {
		buffers[0][i] = verts[i];
	}

	const idPlane nearPlane( worldToClip[2][0], worldToClip[2][1], worldToClip[2][2], worldToClip[2][3] - zNear );
	for ( int i = -1; i < numClipPlanes; i++ ) {
		num = ClipPolygon( i < 0 ? nearPlane : clipPlanes[i], buffers[current], num, buffers[current ^ 1] );
		current ^= 1;
		if ( num < 3 ) {
			return;
		}
	}
	DrawPolygon( buffers[current], num );
	numDrawnTriangles++;
}

/*
===============
idOcclusionBuffer::DrawPolygon

The polygon is convex and completely in front of the view
===============
*/
void idOcclusionBuffer::DrawPolygon( const idVec3 *points, int numPoints ) {
	idVec3 screen[4 + MAX_CLIP_PLANES];
	float minY = idMath::INFINITY;
	float maxY = -idMath::INFINITY;

	for ( int i = 0; i < numPoints; i++ ) {
		const idVec3 &p = points[i];
		float clip[3];

		for ( int j = 0; j < 3; j++ ) {
			clip[j] = worldToClip[j][0] * p[0] + worldToClip[j][1] * p[1] + worldToClip[j][2] * p[2] + worldToClip[j][3];
		}
		const float inverse = 1.0f / clip[2];
		screen[i].Set( clip[0] * inverse, clip[1] * inverse, inverse );
		minY = Min( minY, screen[i][1] );
		maxY = Max( maxY, screen[i][1] );
	}

	// the inverse distance is linear on the screen. Newell's method works for any convex polygon.
	idVec3 normal = vec3_origin;
	idVec3 center = vec3_origin;
	for ( int i = 0; i < numPoints; i++ ) {
		const idVec3 a = screen[i] - screen[0];
		const idVec3 b = screen[( i + 1 ) % numPoints] - screen[0];
		normal += a.Cross( b );
		center += a;
	}
	if ( idMath::Fabs( normal[2] ) < 0.01f ) {
		return;		// seen from the side
	}
	center = center / (float)numPoints + screen[0];
	const float stepX = -normal[0] / normal[2];
	const float stepY = -normal[1] / normal[2];
	// the farthest value in the pixel instead of the one at its center
	const float bias = 0.5f * ( idMath::Fabs( stepX ) + idMath::Fabs( stepY ) );

	const int firstRow = (int)ceilf( Max( minY - 0.5f, 0.0f ) );
	const int lastRow = (int)floorf( Min( maxY - 0.5f, (float)( height - 1 ) ) );

	for ( int y = firstRow; y <= lastRow; y++ ) {
		const float rowY = y + 0.5f;
		float left = idMath::INFINITY;
		float right = -idMath::INFINITY;

		for ( int i = 0; i < numPoints; i++ ) {
			// always in the same direction, so that triangles that share an edge don't leave a gap
			const idVec3 *a = &screen[i];
			const idVec3 *b = &screen[( i + 1 ) % numPoints];
			if ( (*a)[1] > (*b)[1] ) {
				idSwap( a, b );
			}
			if ( rowY < (*a)[1] || rowY > (*b)[1] || (*a)[1] == (*b)[1] ) {
				continue;
			}
			const float x = (*a)[0] + ( (*b)[0] - (*a)[0] ) * ( ( rowY - (*a)[1] ) / ( (*b)[1] - (*a)[1] ) );
			left = Min( left, x );
			right = Max( right, x );
		}

		if ( left > right ) {
			continue;
		}
		const int firstColumn = (int)ceilf( Max( left - 0.5f, 0.0f ) );
		const int lastColumn = (int)floorf( Min( right - 0.5f, (float)( width - 1 ) ) );
		if ( firstColumn > lastColumn ) {
			continue;
		}

		const float start = center[2] + stepY * ( rowY - center[1] ) + stepX * ( 0.5f - center[0] ) - bias;
		float *row = depth + y * width;
		for ( int x = firstColumn; x <= lastColumn; x++ ) {
			const float value = start + stepX * (float)x;
			row[x] = ( value > row[x] ) ? value : row[x];
		}

		bool *changed = tileChanged + ( y / TILE_SIZE ) * ( MAX_WIDTH / TILE_SIZE );
		for ( int x = firstColumn / TILE_SIZE; x <= lastColumn / TILE_SIZE; x++ ) {
			changed[x] = true;
		}
	}
}
