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

#include "RenderBackend_local.h"

#include "framework/ParallelJobList.h"

static idCVar r_shadowMapAtlasSize( "r_shadowMapAtlasSize", "4096", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "width and height of the image with all shadow maps", 1024, 16384 );
static idCVar r_shadowMapSamples( "r_shadowMapSamples", "16", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "how often a shadow map is read for the soft edges. 1 = hard edges", 1, 64 );
static idCVar r_shadowMapBlur( "r_shadowMapBlur", "2.5", CVAR_RENDERER | CVAR_FLOAT | CVAR_ARCHIVE, "how soft the edges of shadows are, in pixels of the shadow map", 0.0f, 6.0f );
static idCVar r_shadowMapSplits( "r_shadowMapSplits", "4", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "number of shadow maps for a light with parallel rays. Each one covers a larger distance", 1, 5 );

/*
===============================================================================

	Shadow maps

	A shadow map is the scene as the light sees it, but only with the distances. What is farther away
	than the distance there is in the shadow. All shadow maps of a view are squares in one image, the
	atlas, which is drawn again for the next view.

	Those of lights that don't move are kept in a second image, see ShadowCache.h. They only have what doesn't
	move either. If something else is in one of them, it's copied to the atlas and gets that on top.

===============================================================================
*/

static const float COVERED = 0.95f;			// the rest at the edges is for the blur
static const int SNAP_PIXELS = 8;			// stays a whole pixel if the shadow map gets smaller
static const float SPLIT_WEIGHT = 0.9f;		// 0 = all splits are equally long, 1 = each one is longer by the same factor

struct shadowCaster_t {
	const drawSurf_t *			surf;
	float						mvp[16];
};

// one shadow map
struct shadowMap_t {
	const viewLight_t *			vLight;
	bool						withLocal;			// also what doesn't shadow others of its kind, see MF_NOSELFSHADOW
	float						viewProjection[16];	// from the world
	idVec3						corners[8];			// of the space that it covers
	int							numCorners;
	float						texelSize;			// of the whole width in the world, for a W of 1
	float						depthScale;			// only for a cube: the depth is depthScale - depthOffset / W
	float						depthOffset;
	int							size;
	int							x;
	int							y;
	bool						isCached;
	int							cachedX;
	int							cachedY;
	std::vector<shadowCaster_t>	casters;			// without those that the cached one already has
};

struct lightShadows_t {
	const viewLight_t *			vLight;
	bool						withLocal;
	float						distance;			// to the viewer
	bool						isCached;			// so its size is fixed
	shadowViews_t				views;
	int							firstMap;
};

static std::vector<shadowMap_t>		shadowMaps;			// of the current view
static std::vector<lightShadows_t>	lightShadowViews;
static idParallelJobList *			shadowJobs = NULL;

/*
================
LimitSize

The next smaller power of two. idMath::FloorPowerOfTwo halves those that already are one
================
*/
static int LimitSize( int size ) {
	return idMath::IsPowerOfTwo( size ) ? size : idMath::FloorPowerOfTwo( size );
}

/*
================
RB_CreateAtlas
================
*/
static void RB_CreateAtlas() {
	const uint32_t size = r_shadows.GetBool() ? LimitSize( r_shadowMapAtlasSize.GetInteger() ) : 1;
	if ( rb->shadowAtlas && rb->shadowAtlas->getDesc().width == size ) {
		return;
	}

	nvrhi::TextureDesc desc;
	desc.width = desc.height = 1;
	desc.format = nvrhi::Format::D32;
	desc.isRenderTarget = true;
	desc.isTypeless = true;
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	desc.clearValue = nvrhi::Color( 1.0f );
	desc.useClearValue = true;
	if ( !rb->noShadowAtlas ) {
		desc.debugName = "No shadow maps";
		rb->noShadowAtlas = rb->device->createTexture( desc );
		rb->shadowSampler = rb->device->createSampler( nvrhi::SamplerDesc().setAllFilters( true ).setMipFilter( false )
								.setAllAddressModes( nvrhi::SamplerAddressMode::Clamp ).setReductionType( nvrhi::SamplerReductionType::Comparison ) );
	}
	desc.width = desc.height = size;
	desc.debugName = "Shadow maps";
	rb->shadowAtlas = rb->device->createTexture( desc );
	rb->shadowFramebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().setDepthAttachment( rb->shadowAtlas ) );
	rb->parmsBindings = nullptr;
}

/*
================
RB_CreateShadowCache
================
*/
static void RB_CreateShadowCache() {
	const uint32_t size = shadowCache.ImageSize();
	if ( rb->cachedShadows && rb->cachedShadows->getDesc().width == size ) {
		return;
	}
	nvrhi::TextureDesc desc = rb->noShadowAtlas->getDesc();
	desc.width = desc.height = size;
	desc.debugName = "Cached shadow maps";
	rb->cachedShadows = rb->device->createTexture( desc );
	rb->cachedShadowsFramebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().setDepthAttachment( rb->cachedShadows ) );
	rb->parmsBindings = nullptr;
	shadowCache.Clear();
}

/*
================
RB_CreateShadowAtlas
================
*/
void RB_CreateShadowAtlas() {
	RB_CreateAtlas();
	RB_CreateShadowCache();
}

/*
================
RB_ShutdownShadowMaps
================
*/
void RB_ShutdownShadowMaps() {
	shadowMaps.clear();
	lightShadowViews.clear();
	if ( shadowJobs != NULL ) {
		parallelJobManager->FreeJobList( shadowJobs );
		shadowJobs = NULL;
	}
}

/*
================
SetRow

One of the rows that a point in the world is multiplied with
================
*/
static void SetRow( float matrix[16], int row, const idVec3 &direction, float offset ) {
	matrix[0 * 4 + row] = direction.x;
	matrix[1 * 4 + row] = direction.y;
	matrix[2 * 4 + row] = direction.z;
	matrix[3 * 4 + row] = offset;
}

/*
================
NearDistance
================
*/
static float NearDistance( float zFar ) {
	return idMath::ClampFloat( 1.0f, 8.0f, zFar / 500.0f );
}

/*
================
SetPerspectiveDepth

forward and offset give the distance from the light
================
*/
static void SetPerspectiveDepth( float matrix[16], const idVec3 &forward, float offset, float zFar ) {
	const float zNear = NearDistance( zFar );
	const float scale = ( zFar + zNear ) / ( zFar - zNear );
	SetRow( matrix, 2, forward * scale, offset * scale - 2.0f * zFar * zNear / ( zFar - zNear ) );
	SetRow( matrix, 3, forward, offset );
}

/*
================
RB_AddCubeSides

For lights that shine in all directions. The order of the sides is the same as in shadow.slang
================
*/
static void RB_AddCubeSides( shadowMap_t map ) {
	const viewLight_t *vLight = map.vLight;
	const idVec3 &origin = vLight->globalLightOrigin;

	float zFar = 16.0f;
	for ( int i = 0; i < vLight->frustumTris->numVerts; i++ ) {
		const idVec3 delta = vLight->frustumTris->verts[i].xyz - origin;
		zFar = Max( zFar, Max( idMath::Fabs( delta.x ), Max( idMath::Fabs( delta.y ), idMath::Fabs( delta.z ) ) ) );
	}

	// each side covers a bit more than 90 degrees
	const float scale = COVERED;
	const float zNear = NearDistance( zFar );
	map.texelSize = 2.0f / scale;
	map.depthScale = zFar / ( zFar - zNear );
	map.depthOffset = zFar * zNear / ( zFar - zNear );
	for ( int side = 0; side < NUM_CUBE_SIDES; side++ ) {
		const int axis = side / 2;
		idVec3 forward( 0.0f, 0.0f, 0.0f );
		idVec3 right( 0.0f, 0.0f, 0.0f );
		idVec3 up( 0.0f, 0.0f, 0.0f );
		forward[axis] = ( side & 1 ) ? -1.0f : 1.0f;
		right[( axis + 1 ) % 3] = 1.0f;
		up[( axis + 2 ) % 3] = 1.0f;

		SetRow( map.viewProjection, 0, right * scale, -( right * origin ) * scale );
		SetRow( map.viewProjection, 1, up * scale, -( up * origin ) * scale );
		SetPerspectiveDepth( map.viewProjection, forward, -( forward * origin ), zFar );

		map.numCorners = 5;
		map.corners[0] = origin;
		for ( int i = 0; i < 4; i++ ) {
			map.corners[1 + i] = origin + ( forward + right * ( ( i & 1 ) ? 1.0f : -1.0f ) + up * ( ( i & 2 ) ? 1.0f : -1.0f ) ) * zFar;
		}
		shadowMaps.push_back( map );
	}
}

/*
================
RB_AddSpot

For projected lights. The shadow map covers the same as the light's image
================
*/
static void RB_AddSpot( shadowMap_t map ) {
	const viewLight_t *vLight = map.vLight;
	const idPlane &s = vLight->lightProject[0];
	const idPlane &t = vLight->lightProject[1];
	const idPlane &q = vLight->lightProject[2];

	float zFar = 16.0f;
	for ( int i = 0; i < vLight->frustumTris->numVerts; i++ ) {
		zFar = Max( zFar, q.Distance( vLight->frustumTris->verts[i].xyz ) );
	}

	const idVec3 right = s.Normal() * 2.0f - q.Normal();
	const idVec3 up = t.Normal() * 2.0f - q.Normal();
	SetRow( map.viewProjection, 0, right, s[3] * 2.0f - q[3] );
	SetRow( map.viewProjection, 1, up, t[3] * 2.0f - q[3] );
	SetPerspectiveDepth( map.viewProjection, q.Normal(), q[3], zFar );

	// how fast the image coordinate changes across the light's direction
	const float scaleS = ( s.Normal() - q.Normal() * ( s.Normal() * q.Normal() ) ).Length() * 2.0f;
	const float scaleT = ( t.Normal() - q.Normal() * ( t.Normal() * q.Normal() ) ).Length() * 2.0f;
	map.texelSize = 2.0f / Max( Min( scaleS, scaleT ), 0.001f );
	map.numCorners = 0;			// if the light is in the view, this is, too
	shadowMaps.push_back( map );
}

/*
================
RB_AddSplits

For lights with parallel rays, like the sun. The first shadow map covers only what is near the viewer
================
*/
static void RB_AddSplits( shadowMap_t map ) {
	const viewLight_t *vLight = map.vLight;
	const viewDef_t *viewDef = backEnd.viewDef;
	const idVec3 &viewOrigin = viewDef->renderView.vieworg;
	const idMat3 &viewAxis = viewDef->renderView.viewaxis;

	const idVec3 toLight = -vLight->parms.axis[0];
	idVec3 right, up;
	toLight.NormalVectors( right, up );

	// what is outside of a shadow map can still shadow what is inside
	float highest = -idMath::INFINITY;
	for ( const drawSurf_t *surfaces : { vLight->globalShadows, vLight->localShadows } ) {
		for ( const drawSurf_t *surf = surfaces; surf != NULL; surf = surf->nextOnLight ) {
			for ( int i = 0; i < 8; i++ ) {
				const idBounds &bounds = surf->geo->bounds;
				idVec3 corner;
				R_LocalPointToGlobal( surf->space->modelMatrix, idVec3( bounds[i & 1].x, bounds[( i >> 1 ) & 1].y, bounds[i >> 2].z ), corner );
				highest = Max( highest, corner * toLight );
			}
		}
	}

	const float viewFar = vLight->parms.shadowDistance;
	const float viewNear = 16.0f;
	const float tanX = tan( DEG2RAD( viewDef->renderView.fov_x ) * 0.5f );
	const float tanY = tan( DEG2RAD( viewDef->renderView.fov_y ) * 0.5f );
	const int numSplits = r_shadowMapSplits.GetInteger();

	float splitStart = 0.0f;
	for ( int i = 0; i < numSplits; i++ ) {
		const float fraction = (float)( i + 1 ) / numSplits;
		const float splitEnd = SPLIT_WEIGHT * viewNear * pow( viewFar / viewNear, fraction ) + ( 1.0f - SPLIT_WEIGHT ) * ( viewNear + ( viewFar - viewNear ) * fraction );

		// a sphere doesn't change its size when the view turns, so the edges of shadows don't flicker
		const float slope = tanX * tanX + tanY * tanY;
		const float middle = Min( splitEnd, ( splitStart + splitEnd ) * 0.5f * ( 1.0f + slope ) );
		const idVec3 center = viewOrigin + viewAxis[0] * middle;
		const float radius = idMath::Sqrt( Max( Square( splitEnd - middle ) + slope * Square( splitEnd ), Square( middle - splitStart ) + slope * Square( splitStart ) ) );

		// it only moves by whole pixels, for the same reason
		const float scale = COVERED / radius;
		const float pixel = 2.0f / ( scale * map.size ) * SNAP_PIXELS;
		const float x = idMath::Floor( ( center * right ) / pixel ) * pixel;
		const float y = idMath::Floor( ( center * up ) / pixel ) * pixel;
		SetRow( map.viewProjection, 0, right * scale, -x * scale );
		SetRow( map.viewProjection, 1, up * scale, -y * scale );

		const float farthest = toLight * center - radius;
		const float nearest = Max( highest + 1.0f, farthest + radius * 2.0f );
		const float depthScale = -2.0f / ( nearest - farthest );
		SetRow( map.viewProjection, 2, toLight * depthScale, -1.0f - nearest * depthScale );
		SetRow( map.viewProjection, 3, vec3_origin, 1.0f );

		map.texelSize = 2.0f / scale;
		map.numCorners = 0;
		shadowMaps.push_back( map );
		splitStart = splitEnd;
	}
}

/*
================
RB_FitShadowMaps

Makes shadow maps smaller until all of them fit into the atlas. Starts with the largest ones, and with
the lights that are farthest away
================
*/
static void RB_FitShadowMaps() {
	const double atlasArea = Square( (double)rb->shadowAtlas->getDesc().width );
	double area = 0.0;
	for ( const shadowMap_t &map : shadowMaps ) {
		if ( !map.casters.empty() ) {
			area += Square( (double)map.size );
		}
	}
	while ( area > atlasArea ) {
		const lightShadows_t *worst = NULL;
		for ( const lightShadows_t &shadows : lightShadowViews ) {
			const int size = shadowMaps[shadows.firstMap].size;
			if ( size > MIN_SHADOW_SIZE && !shadows.isCached && ( worst == NULL || size > shadowMaps[worst->firstMap].size
					|| ( size == shadowMaps[worst->firstMap].size && shadows.distance > worst->distance ) ) ) {
				worst = &shadows;
			}
		}
		if ( worst == NULL ) {
			break;
		}
		for ( int i = 0; i < worst->views.num; i++ ) {
			shadowMap_t &map = shadowMaps[worst->firstMap + i];
			if ( !map.casters.empty() ) {
				area -= Square( (double)map.size ) * 0.75;
			}
			map.size /= 2;
		}
	}
}

/*
================
RB_IsShadowMapInView
================
*/
static bool RB_IsShadowMapInView( const shadowMap_t &map ) {
	for ( const idPlane &plane : backEnd.viewDef->frustum ) {
		int i;
		for ( i = 0; i < map.numCorners; i++ ) {
			if ( plane.Distance( map.corners[i] ) <= 0.0f ) {
				break;
			}
		}
		if ( i == map.numCorners && i > 0 ) {
			return false;
		}
	}
	return true;
}

/*
================
RB_AddCasters
================
*/
static void RB_AddCasters( shadowMap_t *map, const drawSurf_t *surf ) {
	for ( ; surf != NULL; surf = surf->nextOnLight ) {
		shadowCaster_t caster;
		caster.surf = surf;
		myGlMultMatrix( surf->space->modelMatrix, map->viewProjection, caster.mvp );

		// outside if all corners are on the wrong side of one of the planes
		const idBounds &bounds = surf->geo->bounds;
		int outside = 63;
		for ( int i = 0; i < 8 && outside != 0; i++ ) {
			const idVec3 corner( bounds[i & 1].x, bounds[( i >> 1 ) & 1].y, bounds[i >> 2].z );
			float clip[4];
			for ( int j = 0; j < 4; j++ ) {
				clip[j] = corner.x * caster.mvp[j] + corner.y * caster.mvp[4 + j] + corner.z * caster.mvp[8 + j] + caster.mvp[12 + j];
			}
			for ( int j = 0; j < 3; j++ ) {
				if ( clip[j] >= -clip[3] ) {
					outside &= ~( 1 << ( j * 2 ) );
				}
				if ( clip[j] <= clip[3] ) {
					outside &= ~( 2 << ( j * 2 ) );
				}
			}
		}
		if ( outside == 0 ) {
			map->casters.push_back( caster );
		}
	}
}

/*
================
FindCastersJob

One job for each shadow map
================
*/
static void FindCastersJob( shadowMap_t *map ) {
	RB_AddCasters( map, map->vLight->globalShadows );
	if ( map->withLocal ) {
		RB_AddCasters( map, map->vLight->localShadows );
	}
}
REGISTER_PARALLEL_JOB( FindCastersJob, "FindCastersJob" );

/*
================
RB_FindCasters
================
*/
static void RB_FindCasters() {
	static const int MAX_JOBS = 1024;
	static const int MIN_SURFACES = 256;		// for less, starting jobs takes longer than the work

	std::vector<shadowMap_t *> maps;
	int numSurfaces = 0;
	for ( shadowMap_t &map : shadowMaps ) {
		if ( RB_IsShadowMapInView( map ) ) {
			maps.push_back( &map );
			for ( const drawSurf_t *surf = map.vLight->globalShadows; surf != NULL; surf = surf->nextOnLight ) {
				numSurfaces++;
			}
		}
	}

	if ( numSurfaces >= MIN_SURFACES && maps.size() <= MAX_JOBS ) {
		if ( shadowJobs == NULL ) {
			shadowJobs = parallelJobManager->AllocJobList( JOBLIST_RENDERER_BACKEND, JOBLIST_PRIORITY_HIGH, MAX_JOBS, 0, NULL );
		}
		if ( shadowJobs != NULL ) {
			for ( shadowMap_t *map : maps ) {
				shadowJobs->AddJob( (jobRun_t)FindCastersJob, map );
			}
			shadowJobs->Submit();
			shadowJobs->Wait();
			return;
		}
	}
	for ( shadowMap_t *map : maps ) {
		FindCastersJob( map );
	}
}

/*
================
RB_PlaceShadowMaps

Finds a place in the atlas for each one. All sizes are powers of two. If they are placed from the largest to the
smallest, in the order of a quadtree, there are no gaps
================
*/
static void RB_PlaceShadowMaps() {
	const int atlasSize = rb->shadowAtlas->getDesc().width;
	std::vector<shadowMap_t *> maps;
	for ( shadowMap_t &map : shadowMaps ) {
		if ( !map.casters.empty() ) {
			maps.push_back( &map );
		}
	}
	std::stable_sort( maps.begin(), maps.end(), []( const shadowMap_t *a, const shadowMap_t *b ) { return a->size > b->size; } );

	unsigned int position = 0;			// in squares of the smallest size
	for ( shadowMap_t *map : maps ) {
		const unsigned int cells = map->size / MIN_SHADOW_SIZE;
		map->x = map->y = 0;
		for ( int bit = 0; bit < 16; bit++ ) {
			map->x |= ( ( position >> ( bit * 2 ) ) & 1 ) << bit;
			map->y |= ( ( position >> ( bit * 2 + 1 ) ) & 1 ) << bit;
		}
		map->x *= MIN_SHADOW_SIZE;
		map->y *= MIN_SHADOW_SIZE;
		position += cells * cells;
		if ( map->x + map->size > atlasSize || map->y + map->size > atlasSize ) {
			map->casters.clear();		// only with very many lights, see RB_FitShadowMaps
		}
	}
}

/*
================
RB_SetShadowView
================
*/
static void RB_SetShadowView( const shadowMap_t &map, bool fromCache, shadowView_t &view ) {
	const float atlasSize = (float)( fromCache ? rb->cachedShadows : rb->shadowAtlas )->getDesc().width;
	const int x = fromCache ? map.cachedX : map.x;
	const int y = fromCache ? map.cachedY : map.y;
	idVec4 rows[4];
	for ( int i = 0; i < 4; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			rows[i][j] = map.viewProjection[j * 4 + i];
		}
	}

	const float half = map.size * 0.5f / atlasSize;
	view.toAtlas[0] = rows[0] * half + rows[3] * ( x / atlasSize + half );
	view.toAtlas[1] = rows[1] * -half + rows[3] * ( y / atlasSize + half );
	view.toAtlas[2] = ( rows[2] + rows[3] ) * 0.5f;
	view.toAtlas[3] = rows[3];
	view.cubeSize = COVERED * half;
	view.bounds.Set( ( x + 0.5f ) / atlasSize, ( y + 0.5f ) / atlasSize, ( x + map.size - 0.5f ) / atlasSize, ( y + map.size - 0.5f ) / atlasSize );
	view.blur = view.blurTexels / atlasSize;
	view.isCached = fromCache ? 1 : 0;
}

/*
================
RB_InitShadowDrawCall

Everything that is drawn to the atlas or the shadow cache has to use this, also when the engine starts. SHADER_SHADOW has no pixel
shader, and for those, KosmicKrisp (Mesa 26.3 on macOS) takes any pipeline that it already has with the same vertex
shader, even if that one doesn't write the depth. Then there are no shadows
================
*/
void RB_InitShadowDrawCall( drawCall_t &draw, shader_t shader ) {
	draw.toShadowAtlas = true;
	draw.shader = shader;
	draw.stateBits = GLS_DEPTHFUNC_LESS;
	draw.depthTest = true;
}

/*
================
RB_DrawShadowMap

Returns false if something couldn't be drawn
================
*/
static bool RB_DrawShadowMap( const shadowMap_t &map, bool toCache ) {
	const int x = toCache ? map.cachedX : map.x;
	const int y = toCache ? map.cachedY : map.y;
	drawCall_t draw;
	RB_InitShadowDrawCall( draw, SHADER_SHADOW );
	draw.viewport = nvrhi::Viewport( (float)x, (float)( x + map.size ), (float)y, (float)( y + map.size ), 0.0f, 1.0f );
	draw.scissor = nvrhi::Rect( x, x + map.size, y, y + map.size );
	backendImage_t *image = RB_FindImage( globalImages->whiteImage );
	if ( image == NULL ) {
		return false;
	}
	draw.images = RB_GetImageBindings( *image );
	bool complete = true;

	if ( toCache ) {
		// Only this part of the image has to be cleared. The shader is the one with a pixel shader, see RB_InitShadowDrawCall
		draw.framebuffer = rb->cachedShadowsFramebuffer;
		drawCall_t clear = draw;
		clear.shader = SHADER_SHADOW_TEST;
		clear.stateBits = GLS_DEPTHFUNC_ALWAYS;
		drawParms_t parms;
		RB_InitParms( parms );
		parms.mvp[14] = 1.0f;		// the largest depth
		RB_CopyRectangle( clear, parms, 0.0f, 0.0f, 1.0f, 1.0f );
	}

	const size_t first = rb->drawCalls.size();
	for ( const shadowCaster_t &caster : map.casters ) {
		if ( caster.surf->geo->ambientCache == NULL ) {
			complete = false;
			continue;
		}
		const idMaterial *material = caster.surf->material;
		if ( material->GetModel() != NULL && caster.surf->shaderRegisters[material->GetStage( 0 )->conditionRegister] == 0 ) {
			continue;
		}
		drawParms_t parms;
		RB_InitParms( parms );
		memcpy( parms.mvp, caster.mvp, sizeof( parms.mvp ) );
		draw.geometry = RB_AddGeometry( caster.surf->geo, NULL );
		if ( !RB_DrawPerforated( caster.surf, draw, parms, SHADER_SHADOW_TEST ) ) {
			RB_AddDrawCall( draw, parms );
		}
	}
	RB_SortDrawCalls( first );
	return complete;
}

/*
================
RB_AddLightShadows

If a light has surfaces that don't shadow others of their kind, those need shadow maps without them
================
*/
static void RB_AddLightShadows( const viewLight_t *vLight, bool withLocal ) {
	shadowMap_t map = {};
	map.vLight = vLight;
	map.withLocal = withLocal;

	lightShadows_t shadows;
	shadows.vLight = vLight;
	shadows.withLocal = withLocal;
	shadows.firstMap = (int)shadowMaps.size();
	shadows.isCached = vLight->shadowCache.state != SHADOWCACHE_NONE;
	map.size = R_ShadowMapSize( vLight, backEnd.viewDef, rb->shadowAtlas->getDesc().width / 4, shadows.distance );
	if ( shadows.isCached ) {
		map.size = vLight->shadowCache.size;
	}
	shadows.views.first = (int)( rb->shadowViews.size() + shadowMaps.size() );

	if ( vLight->parms.type == LIGHT_DIRECTIONAL ) {
		RB_AddSplits( map );
	} else if ( vLight->parms.type == LIGHT_SPOT ) {
		RB_AddSpot( map );
	} else {
		RB_AddCubeSides( map );
	}
	shadows.views.num = (int)( shadowMaps.size() - shadows.firstMap );
	for ( int i = 0; i < shadows.views.num && shadows.isCached; i++ ) {
		shadowMap_t &cached = shadowMaps[shadows.firstMap + i];
		cached.isCached = true;
		cached.cachedX = vLight->shadowCache.x[i];
		cached.cachedY = vLight->shadowCache.y[i];
	}
	lightShadowViews.push_back( shadows );
}

/*
================
RB_AddShadowMaps

For all lights of the view
================
*/
static void RB_AddShadowMaps( const viewDef_t *viewDef ) {
	shadowMaps.clear();
	lightShadowViews.clear();
	for ( const viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		if ( vLight->lightShader->IsFogLight() || vLight->lightShader->IsBlendLight() ) {
			continue;
		}
		if ( vLight->globalInteractions != NULL || vLight->translucentInteractions != NULL ) {
			if ( vLight->globalShadows != NULL || vLight->localShadows != NULL || vLight->shadowCache.state != SHADOWCACHE_NONE ) {
				RB_AddLightShadows( vLight, true );
			}
		}
		if ( vLight->localInteractions != NULL && ( vLight->globalShadows != NULL || vLight->shadowCache.state != SHADOWCACHE_NONE ) ) {
			RB_AddLightShadows( vLight, false );
		}
	}
}

/*
================
RB_UpdateShadowCache

Draws what the view has for the shadow cache
================
*/
static void RB_UpdateShadowCache( const viewDef_t *viewDef ) {
	for ( const viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		if ( vLight->shadowCache.state != SHADOWCACHE_DRAW ) {
			continue;
		}
		shadowMaps.clear();
		RB_AddLightShadows( vLight, true );
		bool complete = true;
		for ( shadowMap_t &map : shadowMaps ) {
			RB_AddCasters( &map, vLight->cachedShadows );
			complete &= RB_DrawShadowMap( map, true );
		}
		if ( complete ) {
			shadowCache.Finish( vLight->shadowCache.slot, vLight->shadowCache.drawing );
		}
	}
	lightShadowViews.clear();
}

/*
================
RB_DrawShadowMaps
================
*/
void RB_DrawShadowMaps( const viewDef_t *viewDef ) {
	lightShadowViews.clear();
	if ( !r_shadows.GetBool() || rb->shadowAtlas->getDesc().width == 1 ) {
		return;
	}

	RB_UpdateShadowCache( viewDef );
	RB_AddShadowMaps( viewDef );
	if ( shadowMaps.empty() ) {
		return;
	}
	RB_FindCasters();
	RB_FitShadowMaps();
	RB_PlaceShadowMaps();

	drawCall_t clear;
	clear.clearDepth = true;
	clear.toShadowAtlas = true;
	rb->drawCalls.push_back( clear );
	for ( const shadowMap_t &map : shadowMaps ) {
		if ( map.isCached && !map.casters.empty() ) {
			drawCall_t copy;
			copy.copyShadowSize = map.size;
			copy.copyFrom[0] = map.cachedX;
			copy.copyFrom[1] = map.cachedY;
			copy.copyTo[0] = map.x;
			copy.copyTo[1] = map.y;
			rb->drawCalls.push_back( copy );
		}
	}
	for ( const shadowMap_t &map : shadowMaps ) {
		shadowView_t view;
		memset( (void *)&view, 0, sizeof( view ) );
		// shadow.slang reads these from the first side of a cube for all of them, so they are also there if it's empty
		view.texelSize = map.texelSize / map.size;
		view.numSamples = r_shadowMapSamples.GetInteger();
		view.blurTexels = view.numSamples > 1 ? r_shadowMapBlur.GetFloat() : 0.0f;
		view.depthScale = map.depthScale;
		view.depthOffset = map.depthOffset;
		if ( !map.casters.empty() ) {
			RB_SetShadowView( map, false, view );
			RB_DrawShadowMap( map, false );
		} else if ( map.isCached ) {
			RB_SetShadowView( map, true, view );
		} else {
			view.toAtlas[3].w = 1.0f;		// nothing is in the shadow there
		}
		rb->shadowViews.push_back( view );
	}
	shadowMaps.clear();
}

/*
================
RB_FindShadowViews
================
*/
shadowViews_t RB_FindShadowViews( const viewLight_t *vLight, bool localSurfaces ) {
	for ( const lightShadows_t &shadows : lightShadowViews ) {
		if ( shadows.vLight == vLight && shadows.withLocal != localSurfaces ) {
			return shadows.views;
		}
	}
	return shadowViews_t();
}
