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

#ifndef __OCCLUSION_H__
#define __OCCLUSION_H__

#include "renderer/tr_local.h"

/*
===============================================================================

	Culling of what is hidden behind other things.

	Every view draws its largest walls into a small depth buffer on the CPU,
	and everything whose bounds are completely behind them is skipped. It
	needs nothing from a level: no compiled data and no closed rooms.

===============================================================================
*/

class idRenderModelStatic;

const int OCCLUDER_CLUSTER_TRIANGLES = 32;

typedef struct {
	idBounds				bounds;
	int						firstTriangle;
	int						numTriangles;
} occluderCluster_t;

// the triangles of a model that are large enough to hide something
class idOccluderMesh {
public:
							// returns NULL if the model can't hide anything
	static idOccluderMesh *	Create( const idRenderModelStatic *model );

	int						NumTriangles( void ) const { return triangles.Num(); }

private:
	friend class idOcclusionBuffer;

	typedef struct {
		idVec3				verts[3];
		idPlane				plane;			// the triangle is visible from its positive side
		bool				twoSided;
	} triangle_t;

	idList<triangle_t>		triangles;
	idList<occluderCluster_t> clusters;

	void					CreateClusters_r( int first, int num );
};

class idOcclusionBuffer {
public:
							idOcclusionBuffer( void );

							// nothing is hidden until the next Begin
	void					Clear( void ) { active = false; }
							// makes the buffer empty for a new view
	void					Begin( const viewDef_t *viewDef );
							// the mesh is in the view, and has to stay valid until DrawOccluders
	void					AddOccluder( const idOccluderMesh *mesh, const float modelMatrix[16] );
	void					DrawOccluders( int maxTriangles );
	bool					IsActive( void ) const { return active; }

	bool					IsHidden( const idBounds &bounds, const float modelMatrix[16] ) const;
							// the points are in the world
	bool					IsHidden( const idVec3 *points, int numPoints ) const;

	int						NumDrawnTriangles( void ) const { return numDrawnTriangles; }

private:
	static const int		MAX_WIDTH = 384;
	static const int		MAX_HEIGHT = 384;
	static const int		TILE_SIZE = 8;
	static const int		MAX_TILES = ( MAX_WIDTH / TILE_SIZE ) * ( MAX_HEIGHT / TILE_SIZE );

	typedef struct {
		const idOccluderMesh *	mesh;
		const float *		modelMatrix;
		const occluderCluster_t *cluster;
		float				nearest;		// 1 / distance
	} visibleCluster_t;

	bool					active;
	int						width;
	int						height;
	float					zNear;
	float					worldToClip[3][4];	// the rows for x, y and w, in pixels
	idVec3					viewOrigin;
	idPlane					frustum[5];
	int						numClipPlanes;
	idPlane					clipPlanes[MAX_CLIP_PLANES];

	idList<visibleCluster_t> visibleClusters;
	int						numDrawnTriangles;

	// 1 / distance, so 0 is infinitely far away
	float					depth[MAX_WIDTH * MAX_HEIGHT];
	// the farthest value in every tile
	mutable float			tileDepth[MAX_TILES];
	mutable bool			tileChanged[MAX_TILES];
	float					farthest;		// in the whole buffer

	void					LocalToClip( const float modelMatrix[16], float localToClip[3][4] ) const;
	float					NearestInBounds( const idBounds &bounds, const float localToClip[3][4] ) const;
	bool					IsHidden( const idBounds &bounds, const float localToClip[3][4] ) const;
	bool					Project( const idVec3 *points, int numPoints, float mins[2], float maxs[2], float &nearest ) const;
	void					UpdateTile( int tileX, int tileY ) const;
	void					UpdateFarthest( void );
	bool					IsAreaHidden( const float mins[2], const float maxs[2], float nearest ) const;
	void					DrawTriangle( const idVec3 verts[3] );
	void					DrawPolygon( const idVec3 *points, int numPoints );

	static int				CompareClusters( const visibleCluster_t *a, const visibleCluster_t *b );
};

extern idOcclusionBuffer	occlusionBuffer;

#endif /* !__OCCLUSION_H__ */
