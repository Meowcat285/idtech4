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

static idCVar r_shadowMapAtlasSize( "r_shadowMapAtlasSize", "4096", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "width and height of the image with all shadow maps, for Vulkan and DirectX 12", 1024, 16384 );
static idCVar r_shadowMapImageSize( "r_shadowMapImageSize", "1024", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "largest width and height of one shadow map. A light that shines in all directions has six", 128, 4096 );
static idCVar r_shadowMapSamples( "r_shadowMapSamples", "16", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "how often a shadow map is read for the soft edges. 1 = hard edges", 1, 64 );
static idCVar r_shadowMapBlur( "r_shadowMapBlur", "2.5", CVAR_RENDERER | CVAR_FLOAT | CVAR_ARCHIVE, "how soft the edges of shadows are, in pixels of the shadow map", 0.0f, 6.0f );
static idCVar r_shadowMapSplits( "r_shadowMapSplits", "4", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "number of shadow maps for a light with parallel rays. Each one covers a larger distance", 1, 5 );

/*
===============================================================================

	Shadow maps

	A shadow map is the scene as the light sees it, but only with the distances. What is farther away
	than the distance there is in the shadow. All shadow maps of a view are squares in one image, the
	atlas, which is drawn again for the next view.

===============================================================================
*/

static const int NUM_CUBE_SIDES = 6;
static const int MIN_SHADOW_SIZE = 64;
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
	int							size;
	int							x;
	int							y;
	std::vector<shadowCaster_t>	casters;
};

struct lightShadows_t {
	const viewLight_t *			vLight;
	bool						withLocal;
	float						distance;			// to the viewer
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
RB_CreateShadowAtlas
================
*/
void RB_CreateShadowAtlas() {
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
SetPerspectiveDepth

forward and offset give the distance from the light
================
*/
static void SetPerspectiveDepth( float matrix[16], const idVec3 &forward, float offset, float zFar ) {
	const float zNear = idMath::ClampFloat( 1.0f, 8.0f, zFar / 500.0f );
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
	map.texelSize = 2.0f / scale;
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
	const srfTriangles_t *frustumTris = vLight->frustumTris;
	const idVec3 &viewOrigin = viewDef->renderView.vieworg;
	const idMat3 &viewAxis = viewDef->renderView.viewaxis;

	idBounds lightBounds;
	lightBounds.Clear();
	for ( int i = 0; i < frustumTris->numVerts; i++ ) {
		lightBounds.AddPoint( frustumTris->verts[i].xyz );
	}
	const idVec3 lightCenter = lightBounds.GetCenter();
	float lightRadius = 0.0f;
	for ( int i = 0; i < frustumTris->numVerts; i++ ) {
		lightRadius = Max( lightRadius, ( frustumTris->verts[i].xyz - lightCenter ).Length() );
	}

	idVec3 toLight = vLight->globalLightOrigin - lightCenter;
	toLight.Normalize();
	idVec3 right, up;
	toLight.NormalVectors( right, up );

	const float viewFar = Max( ( lightCenter - viewOrigin ) * viewAxis[0] + lightRadius, 64.0f );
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
		idVec3 center = viewOrigin + viewAxis[0] * middle;
		float radius = idMath::Sqrt( Max( Square( splitEnd - middle ) + slope * Square( splitEnd ), Square( middle - splitStart ) + slope * Square( splitStart ) ) );
		const bool isLast = radius >= lightRadius;
		if ( isLast ) {
			center = lightCenter;
			radius = lightRadius;
		}

		// it only moves by whole pixels, for the same reason
		const float scale = COVERED / radius;
		const float pixel = 2.0f / ( scale * map.size ) * SNAP_PIXELS;
		const float x = idMath::Floor( ( center * right ) / pixel ) * pixel;
		const float y = idMath::Floor( ( center * up ) / pixel ) * pixel;
		SetRow( map.viewProjection, 0, right * scale, -x * scale );
		SetRow( map.viewProjection, 1, up * scale, -y * scale );

		// what is outside of the light can still shadow what is inside
		const float nearest = toLight * lightCenter + lightRadius * 3.0f;
		const float farthest = toLight * lightCenter - lightRadius;
		const float depthScale = -2.0f / ( nearest - farthest );
		SetRow( map.viewProjection, 2, toLight * depthScale, -1.0f - nearest * depthScale );
		SetRow( map.viewProjection, 3, vec3_origin, 1.0f );

		map.texelSize = 2.0f / scale;
		map.numCorners = 0;
		shadowMaps.push_back( map );
		if ( isLast ) {
			break;
		}
		splitStart = splitEnd;
	}
}

/*
================
RB_LightDistance

From the viewer to the space that the light can reach
================
*/
static float RB_LightDistance( const viewLight_t *vLight, float &radius ) {
	const idVec3 &viewOrigin = backEnd.viewDef->renderView.vieworg;
	idBounds bounds;
	bounds.Clear();
	for ( int i = 0; i < vLight->frustumTris->numVerts; i++ ) {
		bounds.AddPoint( vLight->frustumTris->verts[i].xyz );
	}
	radius = ( bounds[1] - bounds[0] ).Length() * 0.5f;

	idVec3 nearest;
	for ( int i = 0; i < 3; i++ ) {
		nearest[i] = idMath::ClampFloat( bounds[0][i], bounds[1][i], viewOrigin[i] );
	}
	return ( viewOrigin - nearest ).Length();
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
			if ( size > MIN_SHADOW_SIZE && ( worst == NULL || size > shadowMaps[worst->firstMap].size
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
			map->casters.clear();		// only with thousands of lights, see RB_FitShadowMaps
		}
	}
}

/*
================
RB_SetShadowView
================
*/
static void RB_SetShadowView( const shadowMap_t &map, shadowView_t &view ) {
	const float atlasSize = (float)rb->shadowAtlas->getDesc().width;
	idVec4 rows[4];
	for ( int i = 0; i < 4; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			rows[i][j] = map.viewProjection[j * 4 + i];
		}
	}

	const float half = map.size * 0.5f / atlasSize;
	view.toAtlas[0] = rows[0] * half + rows[3] * ( map.x / atlasSize + half );
	view.toAtlas[1] = rows[1] * -half + rows[3] * ( map.y / atlasSize + half );
	view.toAtlas[2] = ( rows[2] + rows[3] ) * 0.5f;
	view.toAtlas[3] = rows[3];
	view.bounds.Set( ( map.x + 0.5f ) / atlasSize, ( map.y + 0.5f ) / atlasSize, ( map.x + map.size - 0.5f ) / atlasSize, ( map.y + map.size - 0.5f ) / atlasSize );
	view.texelSize = map.texelSize / map.size;
	view.numSamples = r_shadowMapSamples.GetInteger();
	view.blurTexels = view.numSamples > 1 ? r_shadowMapBlur.GetFloat() : 0.0f;
	view.blur = view.blurTexels / atlasSize;
}

/*
================
RB_InitShadowDrawCall

Everything that is drawn to the atlas has to use this, also when the engine starts. SHADER_SHADOW has no pixel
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
================
*/
static void RB_DrawShadowMap( const shadowMap_t &map ) {
	drawCall_t draw;
	RB_InitShadowDrawCall( draw, SHADER_SHADOW );
	draw.viewport = nvrhi::Viewport( (float)map.x, (float)( map.x + map.size ), (float)map.y, (float)( map.y + map.size ), 0.0f, 1.0f );
	draw.scissor = nvrhi::Rect( map.x, map.x + map.size, map.y, map.y + map.size );
	backendImage_t *image = RB_FindImage( globalImages->whiteImage );
	if ( image == NULL ) {
		return;
	}
	draw.images = RB_GetImageBindings( *image );

	const size_t first = rb->drawCalls.size();
	for ( const shadowCaster_t &caster : map.casters ) {
		if ( caster.surf->geo->ambientCache == NULL ) {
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
	map.size = Min( LimitSize( r_shadowMapImageSize.GetInteger() ), (int)rb->shadowAtlas->getDesc().width / 4 );

	lightShadows_t shadows;
	shadows.vLight = vLight;
	shadows.withLocal = withLocal;
	shadows.firstMap = (int)shadowMaps.size();
	float radius = 0.0f;
	shadows.distance = RB_LightDistance( vLight, radius );
	if ( !vLight->lightDef->parms.parallel ) {
		// lights that are far away get smaller shadow maps
		for ( float limit = Max( radius, 1.0f ); shadows.distance > limit && map.size > MIN_SHADOW_SIZE * 2; limit *= 2.0f ) {
			map.size /= 2;
		}
	}
	shadows.views.first = (int)( rb->shadowViews.size() + shadowMaps.size() );

	if ( vLight->lightDef->parms.parallel ) {
		RB_AddSplits( map );
	} else if ( vLight->lightDef->parms.pointLight ) {
		RB_AddCubeSides( map );
	} else {
		RB_AddSpot( map );
	}
	shadows.views.num = (int)( shadowMaps.size() - shadows.firstMap );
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
			if ( vLight->globalShadows != NULL || vLight->localShadows != NULL ) {
				RB_AddLightShadows( vLight, true );
			}
		}
		if ( vLight->localInteractions != NULL && vLight->globalShadows != NULL ) {
			RB_AddLightShadows( vLight, false );
		}
	}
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
		shadowView_t view;
		memset( (void *)&view, 0, sizeof( view ) );
		if ( !map.casters.empty() ) {
			RB_SetShadowView( map, view );
			RB_DrawShadowMap( map );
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
