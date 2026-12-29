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

static const int STATIC_VERTEXES_START = 16 * 1024 * 1024 / sizeof( idDrawVert );
static const int STATIC_VERTEXES_MAX = 1024 * 1024 * 1024 / sizeof( idDrawVert );

/*
===============================================================================

	Collecting draw calls

===============================================================================
*/

/*
================
RB_InitParms
================
*/
void RB_InitParms( drawParms_t &parms ) {
	memset( &parms, 0, sizeof( parms ) );
	parms.mvp[0] = parms.mvp[5] = parms.mvp[10] = parms.mvp[15] = 1.0f;
	parms.texMatrixS[0] = parms.texMatrixT[1] = 1.0f;
	parms.color[0] = parms.color[1] = parms.color[2] = parms.color[3] = 1.0f;
	parms.gammaExponent = parms.brightness = 1.0f;
	parms.linearColor = rb->drawingScene ? 1 : 0;
}

/*
================
RB_AddDrawCall
================
*/
void RB_AddDrawCall( drawCall_t &draw, const drawParms_t &parms ) {
	draw.parms = (int)rb->parms.size();
	rb->parms.push_back( parms );
	draw.toScene = rb->drawingScene;
	rb->drawCalls.push_back( draw );
	if ( !draw.toScene && !draw.framebuffer ) {
		rb->pictureUsed = true;
	}
}

/*
================
RB_SortDrawCalls

Brings the draw calls after this one that are alike together, so that they can become a single one.
Only for those that can be drawn in any order
================
*/
void RB_SortDrawCalls( size_t first ) {
	std::stable_sort( rb->drawCalls.begin() + first, rb->drawCalls.end(), []( const drawCall_t &a, const drawCall_t &b ) {
		return std::make_tuple( a.shader, a.stateBits, a.polygonOffset, a.images.Get(), a.material.Get(), a.geometry.isStatic, a.geometry.firstVertex, a.geometry.firstIndex )
				< std::make_tuple( b.shader, b.stateBits, b.polygonOffset, b.images.Get(), b.material.Get(), b.geometry.isStatic, b.geometry.firstVertex, b.geometry.firstIndex );
	} );
}

/*
================
RB_AddStaticVertexes

Returns false if they can't be in the buffer for vertexes that stay the same. Only those that were already
used in an earlier frame go there, because animated models get new ones in every frame
================
*/
static bool RB_AddStaticVertexes( vertCache_t *cache, const void *verts, int numVerts, int &firstVertex ) {
	if ( cache->tag != TAG_USED ) {
		return false;
	}
	if ( cache->uploadGeneration == rb->staticGeneration ) {
		firstVertex = cache->uploadedVertex;
		return true;
	}
	if ( cache->uploadGeneration == 0 ) {
		cache->uploadGeneration = -1;
		cache->uploadedVertex = rb->frameNum;
	}
	if ( cache->uploadGeneration == -1 && cache->uploadedVertex == rb->frameNum ) {
		return false;
	}

	const int bufferSize = rb->staticVertexBuffer ? (int)( rb->staticVertexBuffer->getDesc().byteSize / sizeof( idDrawVert ) ) : 0;
	if ( rb->numStaticVertexes + numVerts > bufferSize ) {
		rb->staticBufferFull = true;		// see RB_CheckStaticVertexes
		return false;
	}
	firstVertex = rb->numStaticVertexes;
	rb->numStaticVertexes += numVerts;
	rb->staticUploads.insert( rb->staticUploads.end(), (const idDrawVert *)verts, (const idDrawVert *)verts + numVerts );
	cache->uploadGeneration = rb->staticGeneration;
	cache->uploadedVertex = firstVertex;
	return true;
}

/*
================
RB_CheckStaticVertexes

Between frames: starts the buffer again if it's full, and makes it larger if that happens often
================
*/
void RB_CheckStaticVertexes() {
	static const int MIN_FRAMES = 600;
	static int lastGeneration = 0;		// the vertex cache can still have numbers from before a vid_restart

	const int oldSize = rb->staticVertexBuffer ? (int)( rb->staticVertexBuffer->getDesc().byteSize / sizeof( idDrawVert ) ) : 0;
	if ( oldSize > 0 && !rb->staticBufferFull ) {
		return;
	}
	if ( oldSize == 0 || ( rb->frameNum - rb->staticStartFrame < MIN_FRAMES && oldSize < STATIC_VERTEXES_MAX ) ) {
		nvrhi::BufferDesc desc;
		desc.byteSize = ( oldSize == 0 ? STATIC_VERTEXES_START : oldSize * 2 ) * sizeof( idDrawVert );
		desc.isVertexBuffer = true;
		desc.debugName = "Static vertexes";
		desc.initialState = nvrhi::ResourceStates::VertexBuffer;
		desc.keepInitialState = true;
		rb->staticVertexBuffer = rb->device->createBuffer( desc );
	}
	rb->staticGeneration = ++lastGeneration;
	rb->numStaticVertexes = 0;
	rb->staticStartFrame = rb->frameNum;
	rb->staticBufferFull = false;
}

/*
================
RB_AddGeometry

Surfaces are drawn more than once in a frame, but only uploaded once. texCoords are for skies, which have
other ones than the model
================
*/
drawGeometry_t RB_AddGeometry( const srfTriangles_t *tri, const idVec3 *texCoords ) {
	drawGeometry_t geometry = {};
	const idDrawVert *verts = (const idDrawVert *)vertexCache.Position( tri->ambientCache );
	const int numVerts = tri->ambientCache->size / sizeof( idDrawVert );

	const auto oldIndexes = rb->indexesInFrame.emplace( tri->indexes, std::make_pair( (int)rb->indexes.size(), tri->numIndexes ) );
	if ( oldIndexes.second || oldIndexes.first->second.second < tri->numIndexes ) {
		oldIndexes.first->second = std::make_pair( (int)rb->indexes.size(), tri->numIndexes );
		rb->indexes.insert( rb->indexes.end(), tri->indexes, tri->indexes + tri->numIndexes );
	}
	geometry.firstIndex = oldIndexes.first->second.first;
	geometry.numIndexes = tri->numIndexes;

	if ( texCoords != NULL ) {
		geometry.firstVertex = (int)rb->vertexes.size();
		rb->vertexes.insert( rb->vertexes.end(), verts, verts + tri->numVerts );
		for ( int i = 0; i < tri->numVerts; i++ ) {
			rb->vertexes[geometry.firstVertex + i].normal = texCoords[i];
		}
		return geometry;
	}

	if ( RB_AddStaticVertexes( tri->ambientCache, verts, numVerts, geometry.firstVertex ) ) {
		geometry.isStatic = true;
		return geometry;
	}
	const auto oldVertexes = rb->vertexesInFrame.emplace( verts, (int)rb->vertexes.size() );
	if ( oldVertexes.second ) {
		rb->vertexes.insert( rb->vertexes.end(), verts, verts + numVerts );
	}
	geometry.firstVertex = oldVertexes.first->second;
	return geometry;
}

/*
===============================================================================

	Surfaces

===============================================================================
*/

static void RB_DrawTranslucentLights( const drawSurf_t *surf );
static void RB_ShowInteractions( const drawSurf_t *surf );

/*
================
RB_ViewModeFlags

What the current view shows, see viewModeFlags_t
================
*/
static int RB_ViewModeFlags() {
	return R_GetViewModeInfo( backEnd.viewDef->renderView.viewMode ).flags;
}

/*
================
RB_ViewViewport
================
*/
nvrhi::Viewport RB_ViewViewport() {
	const viewDef_t *viewDef = backEnd.viewDef;
	const float left = (float)( tr.viewportOffset[0] + viewDef->viewport.x1 );
	const float bottom = (float)( tr.viewportOffset[1] + viewDef->viewport.y1 );
	const float width = (float)( viewDef->viewport.x2 + 1 - viewDef->viewport.x1 );
	const float height = (float)( viewDef->viewport.y2 + 1 - viewDef->viewport.y1 );
	const float top = rb->target->picture->getDesc().height - bottom - height;
	return nvrhi::Viewport( left, left + width, top, top + height, 0.0f, 1.0f );
}

/*
================
RB_ViewScissor
================
*/
nvrhi::Rect RB_ViewScissor( const idScreenRect &rect ) {
	const viewDef_t *viewDef = backEnd.viewDef;
	if ( !r_useScissor.GetBool() ) {
		return nvrhi::Rect( rb->target->picture->getDesc().width, rb->target->picture->getDesc().height );
	}
	return RB_Rectangle( tr.viewportOffset[0] + viewDef->viewport.x1 + rect.x1, tr.viewportOffset[1] + viewDef->viewport.y1 + rect.y1,
							rect.x2 + 1 - rect.x1, rect.y2 + 1 - rect.y1 );
}

/*
================
RB_CullMode

The engine's front sides are clockwise, which is the default of NVRHI
================
*/
nvrhi::RasterCullMode RB_CullMode( cullType_t cullType ) {
	if ( cullType == CT_TWO_SIDED ) {
		return nvrhi::RasterCullMode::None;
	}
	return ( cullType == CT_BACK_SIDED ) != backEnd.viewDef->isMirror ? nvrhi::RasterCullMode::Front : nvrhi::RasterCullMode::Back;
}

/*
================
RB_SetSpace

Weapons and a few models are moved closer, so that they aren't inside of walls
================
*/
static void RB_SetSpace( const viewEntity_t *space, float mvp[16], nvrhi::Viewport &viewport, bool useModelDepthHack = true ) {
	float projection[16];
	memcpy( projection, backEnd.viewDef->projectionMatrix, sizeof( projection ) );
	viewport.minZ = 0.0f;
	viewport.maxZ = 1.0f;
	if ( space->modelDepthHack != 0.0f && useModelDepthHack ) {
		projection[14] -= space->modelDepthHack;
	} else if ( space->weaponDepthHack ) {
		projection[14] *= 0.25f;
		viewport.maxZ = 0.5f;
	}
	myGlMultMatrix( space->modelViewMatrix, projection, mvp );
}

/*
================
RB_SetStageTexture
================
*/
static void RB_SetStageTexture( const textureStage_t &texture, const float *regs, drawParms_t &parms ) {
	float matrix[16];
	if ( texture.hasMatrix ) {
		RB_GetShaderTextureMatrix( regs, &texture, matrix );
	} else {
		memcpy( matrix, mat4_identity.ToFloatPtr(), sizeof( matrix ) );
	}
	for ( int i = 0; i < 4; i++ ) {
		parms.texMatrixS[i] = matrix[i * 4 + 0];
		parms.texMatrixT[i] = matrix[i * 4 + 1];
	}

	switch ( texture.texgen ) {
		case TG_SCREEN:
		case TG_SCREEN2:
			parms.texGen = TEXGEN_SCREEN;
			break;
		case TG_DIFFUSE_CUBE:
		case TG_SKYBOX_CUBE:
		case TG_WOBBLESKY_CUBE:
			parms.texGen = TEXGEN_NORMAL;
			break;
		default:
			parms.texGen = TEXGEN_EXPLICIT;
			break;
	}
}

/*
================
RB_SetStageImage

Returns false if the stage can't be drawn
================
*/
static bool RB_SetStageImage( const drawSurf_t *surf, const shaderStage_t *stage, drawCall_t &draw, drawParms_t &parms ) {
	// this also uploads the current picture of a video
	rb->boundImage = 0;
	RB_BindVariableStageImage( &stage->texture, surf->shaderRegisters );
	backendImage_t *images[2] = { RB_FindBoundImage(), NULL };
	if ( images[0] == NULL ) {
		return false;
	}
	draw.images = RB_GetImageBindings( *images[0] );
	if ( stage->texture.texgen != TG_REFLECT_CUBE ) {
		draw.shader = images[0]->isCube ? SHADER_CUBE : SHADER_IMAGE;
		return true;
	}
	if ( !images[0]->isCube ) {
		return false;
	}

	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			parms.modelMatrix[i][j] = surf->space->modelMatrix[j * 4 + i];
		}
	}
	idVec3 viewOrigin;
	R_GlobalPointToLocal( surf->space->modelMatrix, backEnd.viewDef->renderView.vieworg, viewOrigin );
	memcpy( parms.viewOrigin, viewOrigin.ToFloatPtr(), sizeof( viewOrigin ) );

	draw.shader = SHADER_REFLECT;
	const shaderStage_t *bumpStage = surf->material->GetBumpStage();
	if ( bumpStage != NULL ) {
		images[1] = RB_FindImage( bumpStage->texture.image );
		if ( images[1] != NULL && !images[1]->isCube ) {
			draw.shader = SHADER_BUMPY_REFLECT;
			draw.images = RB_GetImageSet( images, 2, 1 );
		}
	}
	return true;
}

/*
================
RB_DrawPerforated
================
*/
bool RB_DrawPerforated( const drawSurf_t *surf, const drawCall_t &draw, drawParms_t &parms, shader_t shader ) {
	const idMaterial *material = surf->material;
	const float *regs = surf->shaderRegisters;
	bool found = false;

	if ( material->Coverage() != MC_PERFORATED ) {
		return false;
	}
	if ( material->GetModel() != NULL ) {
		drawCall_t modelDraw = draw;
		if ( !RB_SetMaterial( surf, shader == SHADER_SHADOW_TEST ? MODEL_SHADOW : MODEL_DEPTH, modelDraw ) ) {
			return false;
		}
		RB_SetMaterialParms( surf, parms );
		RB_AddDrawCall( modelDraw, parms );
		return true;
	}
	for ( int stage = 0; stage < material->GetNumStages(); stage++ ) {
		const shaderStage_t *pStage = material->GetStage( stage );
		if ( !pStage->hasAlphaTest || regs[pStage->conditionRegister] == 0 ) {
			continue;
		}
		// the holes stay open, also if nothing of this stage is visible
		found = true;

		parms.color[3] = regs[pStage->color.registers[3]];
		if ( parms.color[3] <= 0.0f ) {
			continue;
		}
		backendImage_t *image = RB_FindImage( pStage->texture.image );
		if ( image == NULL || image->isCube ) {
			continue;
		}
		drawCall_t stageDraw = draw;
		stageDraw.shader = shader;
		stageDraw.images = RB_GetImageBindings( *image );
		if ( pStage->privatePolygonOffset != 0.0f && !draw.toShadowAtlas ) {
			stageDraw.polygonOffset = pStage->privatePolygonOffset;
		}
		parms.alphaTest = ALPHATEST_GREATER;
		parms.alphaReference = regs[pStage->alphaTestRegister];
		RB_SetStageTexture( pStage->texture, regs, parms );
		RB_AddDrawCall( stageDraw, parms );
	}
	return found;
}

/*
================
RB_DrawSurfaceDepth

Draws it black, so that lights and glowing stages can be added
================
*/
static void RB_DrawSurfaceDepth( const drawSurf_t *surf, drawCall_t &draw ) {
	const srfTriangles_t *	tri = surf->geo;
	const idMaterial *		shader = surf->material;
	const float *			regs = surf->shaderRegisters;

	if ( !shader->IsDrawn() || !tri->numIndexes || !tri->ambientCache || shader->Coverage() == MC_TRANSLUCENT ) {
		return;
	}

	// if all stages of a material have been conditioned off, don't do anything
	int stage;
	for ( stage = 0; stage < shader->GetNumStages(); stage++ ) {
		if ( regs[shader->GetStage( stage )->conditionRegister] != 0 ) {
			break;
		}
	}
	if ( stage == shader->GetNumStages() ) {
		return;
	}

	drawParms_t parms;
	RB_InitParms( parms );
	RB_SetSpace( surf->space, parms.mvp, draw.viewport );
	draw.geometry = RB_AddGeometry( tri, NULL );
	draw.polygonOffset = shader->TestMaterialFlag( MF_POLYGONOFFSET ) ? shader->GetPolygonOffset() : 0.0f;

	const bool hasClipPlane = backEnd.viewDef->numClipPlanes > 0;
	if ( hasClipPlane ) {
		idPlane plane;
		R_GlobalPlaneToLocal( surf->space->modelMatrix, backEnd.viewDef->clipPlanes[0], plane );
		memcpy( parms.clipPlane, plane.ToFloatPtr(), sizeof( parms.clipPlane ) );
	}

	draw.cull = RB_CullMode( shader->GetModel() != NULL ? shader->GetCullType() : CT_FRONT_SIDED );
	draw.stateBits = GLS_DEPTHFUNC_LESS;
	if ( shader->GetSort() == (float)SS_SUBVIEW ) {
		// what is seen through it has already been drawn
		draw.stateBits |= GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_ZERO;
		parms.color[0] = parms.color[1] = parms.color[2] = 1.0f;
	} else {
		parms.color[0] = parms.color[1] = parms.color[2] = 0.0f;
	}

	if ( !RB_DrawPerforated( surf, draw, parms, SHADER_DEPTH_TEST ) ) {
		draw.shader = hasClipPlane ? SHADER_DEPTH_TEST : SHADER_DEPTH;
		backendImage_t *image = RB_FindImage( globalImages->whiteImage );
		if ( image != NULL ) {
			draw.images = RB_GetImageBindings( *image );
			RB_AddDrawCall( draw, parms );
		}
	}
}

/*
================
RB_FillDepthBuffer
================
*/
static void RB_FillDepthBuffer( const viewDef_t *viewDef ) {
	drawCall_t draw;
	draw.clearDepth = true;
	rb->drawCalls.push_back( draw );
	rb->depthCopied = false;
	if ( viewDef->renderView.viewMode == VIEWMODE_WIREFRAME ) {
		return;		// nothing is hidden, also not the lines of debug tools
	}

	draw = drawCall_t();
	draw.viewport = RB_ViewViewport();
	draw.scissor = RB_ViewScissor( viewDef->scissor );
	draw.depthTest = true;

	size_t first = rb->drawCalls.size();
	for ( int i = 0; i < viewDef->numDrawSurfs; i++ ) {
		RB_DrawSurfaceDepth( viewDef->drawSurfs[i], draw );
		if ( viewDef->drawSurfs[i]->material->GetSort() == (float)SS_SUBVIEW ) {
			first = rb->drawCalls.size();	// they are first, and have to stay there
		}
	}
	RB_SortDrawCalls( first );
}

/*
================
RB_SetDepthParms

Shaders get 1 / distance as depth * parms.modelMatrix[0][0] + parms.modelMatrix[0][1]
================
*/
void RB_SetDepthParms( drawParms_t &parms ) {
	const float *projection = backEnd.viewDef->projectionMatrix;
	parms.modelMatrix[0][0] = 2.0f / projection[14];
	parms.modelMatrix[0][1] = ( projection[10] - 1.0f ) / projection[14];
}

/*
================
RB_CopyDepth
================
*/
nvrhi::IBindingSet *RB_CopyDepth( backendImage_t *image ) {
	if ( !rb->depthCopied ) {
		drawCall_t copy;
		copy.copyDepth = true;
		rb->drawCalls.push_back( copy );
		rb->depthCopied = true;
	}
	backendImage_t *images[2] = { image != NULL ? image : RB_FindImage( globalImages->whiteImage ), &rb->target->depthCopy };
	return images[0] != NULL ? RB_GetImageSet( images, 2, 1 ) : NULL;
}

/*
================
RB_SetSoftParticle

Lets it fade out where it touches something, and close to the viewer.
Returns false if this stage can't do that
================
*/
static bool RB_SetSoftParticle( const drawSurf_t *surf, const shaderStage_t *stage, drawCall_t &draw, drawParms_t &parms ) {
	const int sourceBlend = stage->drawStateBits & GLS_SRCBLEND_BITS;
	if ( ( surf->dsFlags & DSF_SOFT_PARTICLE ) == 0 || surf->particle_radius <= 0.0f || r_skipNewAmbient.GetBool()
			|| ( sourceBlend != GLS_SRCBLEND_ONE && sourceBlend != GLS_SRCBLEND_SRC_ALPHA ) ) {
		return false;
	}
	rb->boundImage = 0;
	RB_BindVariableStageImage( &stage->texture, surf->shaderRegisters );
	backendImage_t *image = RB_FindBoundImage();
	if ( image == NULL || image->isCube ) {
		return false;
	}
	draw.shader = SHADER_SOFT_PARTICLE;
	draw.images = RB_CopyDepth( image );
	// the shader compares the depth
	draw.stateBits = ( draw.stateBits & ~GLS_DEPTHFUNC_EQUAL ) | GLS_DEPTHFUNC_ALWAYS;

	// Smoke fades over the whole particle, because it is half as thick with a wall in the middle of it. A light
	// loses nothing when it has something to shine on
	const bool isSmoke = sourceBlend == GLS_SRCBLEND_SRC_ALPHA;
	parms.viewOrigin[0] = surf->particle_radius;
	parms.viewOrigin[1] = 1.0f / ( isSmoke ? surf->particle_radius * 2.0f : surf->particle_radius );
	parms.viewOrigin[2] = 1.0f / surf->particle_radius;
	parms.viewOrigin[3] = isSmoke ? 1.0f : 0.0f;
	RB_SetDepthParms( parms );
	if ( stage->vertexColor != SVC_IGNORE ) {
		// particles fade in and out with this
		parms.vertexColor = VERTEXCOLOR_MODULATE;
		parms.color[0] = parms.color[1] = parms.color[2] = parms.color[3] = 1.0f;
	}
	return true;
}

/*
================
RB_DrawModelSurface

Everything but lights, for a material with a model
================
*/
static void RB_DrawModelSurface( const drawSurf_t *surf, drawCall_t &draw, drawParms_t &parms ) {
	const idMaterial *		shader = surf->material;
	const shaderStage_t *	stage = shader->GetStage( 0 );

	if ( surf->shaderRegisters[stage->conditionRegister] == 0 ) {
		return;
	}
	const bool isLit = shader->GetModel()->isLit;
	if ( !isLit && !( RB_ViewModeFlags() & VMF_GLOW ) ) {
		return;
	}
	draw.stateBits = stage->drawStateBits;
	if ( !draw.depthTest && shader->Coverage() != MC_TRANSLUCENT ) {
		// menus don't draw the depth before, so this has to hide what is behind it
		draw.stateBits = shader->Coverage() == MC_PERFORATED ? GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA : 0;
	}
	draw.polygonOffset = shader->TestMaterialFlag( MF_POLYGONOFFSET ) ? shader->GetPolygonOffset() : 0.0f;
	draw.geometry = RB_AddGeometry( surf->geo, NULL );

	if ( RB_SetMaterial( surf, MODEL_GLOW, draw ) ) {
		RB_SetMaterialParms( surf, parms );
		if ( isLit ) {
			parms.viewMode = backEnd.viewDef->renderView.viewMode;
			if ( RB_ViewModeFlags() & VMF_LIGHTS ) {
				RB_SetProbes( surf, parms );
			}
		}
	} else {
		// a color that nobody can miss
		backendImage_t *image = RB_FindImage( globalImages->whiteImage );
		if ( image == NULL ) {
			return;
		}
		draw.shader = SHADER_IMAGE;
		draw.images = RB_GetImageBindings( *image );
		parms.color[1] = 0.0f;
	}
	if ( !( RB_ViewModeFlags() & VMF_COUNT ) ) {
		RB_AddDrawCall( draw, parms );
	}
	if ( draw.depthTest && shader->Coverage() == MC_TRANSLUCENT && isLit ) {
		RB_DrawTranslucentLights( surf );
	}
}

/*
================
RB_DrawSurface

The stages of its material that don't need lights
================
*/
static void RB_DrawSurface( const drawSurf_t *surf, const nvrhi::Viewport &viewport ) {
	const srfTriangles_t *	tri = surf->geo;
	const idMaterial *		shader = surf->material;
	const float *			regs = surf->shaderRegisters;
	const viewDef_t *		viewDef = backEnd.viewDef;

	if ( !tri->numIndexes || !tri->ambientCache ) {
		return;
	}
	if ( viewDef->viewEntitys && viewDef->renderView.viewMode != VIEWMODE_LIT ) {
		const int flags = RB_ViewModeFlags();
		if ( shader->Coverage() == MC_TRANSLUCENT && !( flags & VMF_TRANSPARENT ) ) {
			return;
		}
		if ( shader->GetModel() == NULL ) {
			if ( !( flags & VMF_LIGHTS ) ) {
				RB_ShowInteractions( surf );
			}
			if ( !( flags & VMF_GLOW ) ) {
				return;
			}
		}
	}
	if ( !shader->HasAmbient() ) {
		return;
	}

	drawCall_t draw;
	draw.viewport = viewport;
	draw.scissor = RB_ViewScissor( surf->scissorRect );
	if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
		return;
	}
	if ( viewDef->viewEntitys ) {
		draw.depthTest = true;
		draw.cull = RB_CullMode( shader->GetCullType() );
	}

	drawParms_t parms;
	RB_InitParms( parms );
	RB_SetSpace( surf->space, parms.mvp, draw.viewport, ( surf->dsFlags & DSF_SOFT_PARTICLE ) == 0 );
	if ( shader->GetModel() != NULL ) {
		RB_DrawModelSurface( surf, draw, parms );
		return;
	}

	for ( int stage = 0; stage < shader->GetNumStages(); stage++ ) {
		const shaderStage_t *pStage = shader->GetStage( stage );
		const int blendBits = pStage->drawStateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS );

		// check the enable condition, and skip the stages involved in lighting
		if ( regs[pStage->conditionRegister] == 0 || pStage->lighting != SL_AMBIENT ) {
			continue;
		}
		// used for some alpha masks
		if ( blendBits == ( GLS_SRCBLEND_ZERO | GLS_DSTBLEND_ONE ) ) {
			continue;
		}

		for ( int i = 0; i < 4; i++ ) {
			parms.color[i] = regs[pStage->color.registers[i]];
		}
		// skip the entire stage if an add would be black, or if a blend would be completely transparent
		if ( blendBits == ( GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE ) && parms.color[0] <= 0 && parms.color[1] <= 0 && parms.color[2] <= 0 ) {
			continue;
		}
		if ( blendBits == ( GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA ) && parms.color[3] <= 0 ) {
			continue;
		}
		if ( !RB_SetStageImage( surf, pStage, draw, parms ) ) {
			continue;
		}
		RB_SetStageTexture( pStage->texture, regs, parms );

		parms.vertexColor = pStage->vertexColor == SVC_IGNORE ? VERTEXCOLOR_IGNORE
							: pStage->vertexColor == SVC_MODULATE ? VERTEXCOLOR_MODULATE : VERTEXCOLOR_INVERSE_MODULATE;
		switch ( pStage->drawStateBits & GLS_ATEST_BITS ) {
			case GLS_ATEST_EQ_255:
				parms.alphaTest = ALPHATEST_EQ_255;
				break;
			case GLS_ATEST_LT_128:
				parms.alphaTest = ALPHATEST_LT_128;
				break;
			case GLS_ATEST_GE_128:
				parms.alphaTest = ALPHATEST_GE_128;
				break;
			default:
				parms.alphaTest = ALPHATEST_NONE;
				break;
		}

		draw.polygonOffset = pStage->privatePolygonOffset != 0.0f ? pStage->privatePolygonOffset
								: shader->TestMaterialFlag( MF_POLYGONOFFSET ) ? shader->GetPolygonOffset() : 0.0f;
		draw.stateBits = pStage->drawStateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS | GLS_COLORMASK | GLS_ALPHAMASK
									| GLS_DEPTHMASK | GLS_DEPTHFUNC_EQUAL | GLS_DEPTHFUNC_ALWAYS );

		RB_SetSoftParticle( surf, pStage, draw, parms );

		const idVec3 *texCoords = NULL;
		if ( ( pStage->texture.texgen == TG_SKYBOX_CUBE || pStage->texture.texgen == TG_WOBBLESKY_CUBE ) && surf->dynamicTexCoords != NULL ) {
			texCoords = (const idVec3 *)vertexCache.Position( surf->dynamicTexCoords );
		}
		draw.geometry = RB_AddGeometry( tri, texCoords );
		RB_AddDrawCall( draw, parms );
	}
}

/*
================
RB_DrawSurfaces

Returns how many were drawn, because those that need a copy of the picture come last
================
*/
static int RB_DrawSurfaces( const viewDef_t *viewDef, int first ) {
	if ( first >= viewDef->numDrawSurfs || ( viewDef->viewEntitys && r_skipAmbient.GetBool() ) ) {
		return viewDef->numDrawSurfs;
	}

	if ( viewDef->drawSurfs[first]->material->GetSort() >= (float)SS_POST_PROCESS ) {
		if ( r_skipPostProcess.GetBool() || !( RB_ViewModeFlags() & VMF_EFFECTS ) ) {
			return viewDef->numDrawSurfs;
		}
		if ( viewDef->viewEntitys ) {
			globalImages->currentRenderImage->CopyFramebuffer( viewDef->viewport.x1, viewDef->viewport.y1,
				viewDef->viewport.x2 - viewDef->viewport.x1 + 1, viewDef->viewport.y2 - viewDef->viewport.y1 + 1, true );
		}
		backEnd.currentRenderCopied = true;
	}

	const nvrhi::Viewport viewport = RB_ViewViewport();
	int i;
	for ( i = first; i < viewDef->numDrawSurfs; i++ ) {
		const drawSurf_t *surf = viewDef->drawSurfs[i];
		if ( surf->material->SuppressInSubview() ) {
			continue;
		}
		if ( viewDef->isXraySubview && surf->space->entityDef && surf->space->entityDef->parms.xrayIndex != 2 ) {
			continue;
		}
		if ( surf->material->GetSort() >= (float)SS_POST_PROCESS && !backEnd.currentRenderCopied ) {
			break;
		}
		RB_DrawSurface( surf, viewport );
	}
	return i;
}

/*
================
RB_CountDraws

How often a surface is drawn without the lights
================
*/
static int RB_CountDraws( const drawSurf_t *surf ) {
	const idMaterial *	shader = surf->material;
	const float *		regs = surf->shaderRegisters;
	int					num = 0;

	for ( int i = 0; i < shader->GetNumStages(); i++ ) {
		const shaderStage_t *stage = shader->GetStage( i );
		if ( regs[stage->conditionRegister] != 0 && stage->lighting == SL_AMBIENT ) {
			num++;
		}
	}
	if ( shader->GetModel() != NULL ) {
		return regs[shader->GetStage( 0 )->conditionRegister] != 0 ? 1 : 0;
	}
	// a solid surface without such stages is still in the depth buffer
	return shader->Coverage() == MC_TRANSLUCENT ? num : Max( num, 1 );
}

/*
================
RB_DrawPlainSurfaces

For the view modes that show where triangles are, and not what is on them
================
*/
static void RB_DrawPlainSurfaces( const viewDef_t *viewDef ) {
	const bool			isWireframe = viewDef->renderView.viewMode == VIEWMODE_WIREFRAME;
	const nvrhi::Viewport viewport = RB_ViewViewport();
	backendImage_t *	image = RB_FindImage( globalImages->whiteImage );

	if ( image == NULL ) {
		return;
	}
	for ( int i = 0; i < viewDef->numDrawSurfs; i++ ) {
		const drawSurf_t *surf = viewDef->drawSurfs[i];
		const idMaterial *shader = surf->material;
		if ( !shader->IsDrawn() || !surf->geo->numIndexes || !surf->geo->ambientCache || shader->SuppressInSubview() ) {
			continue;
		}

		drawCall_t draw;
		drawParms_t parms;
		RB_InitParms( parms );
		draw.shader = SHADER_DEPTH;
		draw.images = RB_GetImageBindings( *image );
		draw.viewport = viewport;
		draw.scissor = RB_ViewScissor( surf->scissorRect );
		if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
			continue;
		}
		RB_SetSpace( surf->space, parms.mvp, draw.viewport, ( surf->dsFlags & DSF_SOFT_PARTICLE ) == 0 );
		draw.geometry = RB_AddGeometry( surf->geo, NULL );

		if ( isWireframe ) {
			const idRenderEntityLocal *entity = surf->space->entityDef;
			const bool isAnimated = entity != NULL && entity->parms.hModel != NULL && entity->parms.hModel->IsDynamicModel() != DM_STATIC;
			const idVec3 color = isAnimated ? idVec3( 1.0f, 0.55f, 0.15f ) : idVec3( 0.55f, 0.7f, 0.85f );
			memcpy( parms.color, color.ToFloatPtr(), sizeof( color ) );
			draw.wireframe = true;
			draw.stateBits = GLS_DEPTHMASK;
			RB_AddDrawCall( draw, parms );
			continue;
		}

		// only the red channel counts
		parms.color[1] = parms.color[2] = 0.0f;
		draw.depthTest = true;
		draw.cull = RB_CullMode( shader->GetCullType() );
		draw.polygonOffset = shader->TestMaterialFlag( MF_POLYGONOFFSET ) ? shader->GetPolygonOffset() : 0.0f;
		draw.stateBits = GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE | GLS_DEPTHMASK | ( shader->Coverage() == MC_TRANSLUCENT ? GLS_DEPTHFUNC_LESS : GLS_DEPTHFUNC_EQUAL );
		for ( int num = RB_CountDraws( surf ); num > 0; num-- ) {
			RB_AddDrawCall( draw, parms );
		}
	}
}

/*
===============================================================================

	Lights

===============================================================================
*/

// RB_DrawInteraction gets nothing but the interaction
static drawCall_t lightDraw;
static idImage *lightImages[MAX_SHADER_IMAGES];		// that lightDraw has
static shadowViews_t lightShadows;
static int lightSoftShadow;						// see RB_FindSoftShadow
static std::vector<int> lightNumbers;				// in renderBackendState_t::lightParms, by the stage of the light's material

// Lights on transparent surfaces whose material has a model. They are drawn after the surface itself, because
// that makes what is behind it darker
struct translucentLight_t {
	const viewLight_t *		vLight;
	const drawSurf_t *		surf;
	shadowViews_t			shadows;
};
typedef std::tuple<const viewEntity_t *, const idMaterial *, const void *> translucentKey_t;
static std::map<translucentKey_t, std::vector<translucentLight_t>> translucentLights;

/*
================
RB_AddInteraction
================
*/
static void RB_AddInteraction( const drawSurf_t *surf, const interactionParms_t &parms ) {
	const idMaterial *shader = surf->material;
	lightDraw.polygonOffset = shader->TestMaterialFlag( MF_POLYGONOFFSET ) ? shader->GetPolygonOffset() : 0.0f;
	lightDraw.geometry = RB_AddGeometry( surf->geo, NULL );
	lightDraw.toScene = rb->drawingScene;
	lightDraw.parms = (int)rb->interactionParms.size();
	rb->interactionParms.push_back( parms );
	rb->drawCalls.push_back( lightDraw );
}

/*
================
RB_SetInteractionSpace
================
*/
static void RB_SetInteractionSpace( const drawSurf_t *surf, interactionParms_t &parms ) {
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			parms.modelMatrix[i][j] = surf->space->modelMatrix[j * 4 + i];
		}
	}
	parms.viewOrigin.ToVec3() = backEnd.viewDef->renderView.vieworg;
	parms.viewOrigin.w = backEnd.viewDef->floatTime;
	parms.hasOwnDepth = surf->space->weaponDepthHack || surf->space->modelDepthHack != 0.0f;
	parms.viewMode = backEnd.viewDef->renderView.viewMode;
}

/*
================
RB_InitLightParms
================
*/
void RB_InitLightParms( const viewLight_t *vLight, const shadowViews_t &shadows, lightParms_t &to ) {
	const renderLight_t &light = vLight->parms;

	memset( (void *)&to, 0, sizeof( to ) );
	to.type = light.type;
	to.origin = vLight->globalLightOrigin;
	to.inverseRadius = 1.0f / Max( light.radius, 1.0f );
	to.sourceRadius = light.sourceRadius;
	to.direction = light.axis[0];
	if ( light.type == LIGHT_VOLUME ) {
		// the same direction everywhere, stored like the colors of a normal map
		for ( int i = 0; i < 3; i++ ) {
			to.direction[i] = tr.ambientLightVector[i] * 2.0f - 1.0f;
		}
		to.direction.Normalize();
	} else if ( light.type == LIGHT_SPOT ) {
		const float outer = cos( DEG2RAD( light.outerAngle ) );
		to.coneScale = 1.0f / Max( (float)cos( DEG2RAD( light.innerAngle ) ) - outer, 0.001f );
		to.coneOffset = -outer * to.coneScale;
	} else if ( light.type == LIGHT_RECT ) {
		to.inverseArea = 1.0f / ( light.size.y * light.size.z );
	} else if ( light.type == LIGHT_CAPSULE ) {
		to.inverseArea = 1.0f / ( light.sourceRadius * ( 2.0f * light.size.x + idMath::PI * light.sourceRadius ) );
	}
	to.halfWidth = vLight->lightDef->halfWidth;
	to.halfHeight = vLight->lightDef->halfHeight;
	to.highlights = ( light.noSpecular || light.type == LIGHT_VOLUME ) ? 0.0f : 1.0f;
	to.firstShadowView = shadows.first;
	to.numShadowViews = shadows.num;
}

/*
================
RB_SetInteractionLight

All surfaces that the light shines on share its parameters
================
*/
static void RB_SetInteractionLight( const drawInteraction_t *din, interactionParms_t &parms ) {
	if ( din->lightStage >= (int)lightNumbers.size() ) {
		lightNumbers.resize( din->lightStage + 1, -1 );
	}
	int &number = lightNumbers[din->lightStage];
	if ( number == -1 ) {
		lightParms_t to;
		RB_InitLightParms( backEnd.vLight, lightShadows, to );
		for ( int i = 0; i < 4; i++ ) {
			to.projection[i] = din->lightProjection[i].ToVec4();
		}
		to.softShadow = lightSoftShadow;
		to.hasImage = din->lightImage != globalImages->whiteImage;
		drawParms_t depth;
		RB_SetDepthParms( depth );
		to.depthParms[0] = depth.modelMatrix[0][0];
		to.depthParms[1] = depth.modelMatrix[0][1];
		number = (int)rb->lightParms.size();
		rb->lightParms.push_back( to );
	}
	parms.light = number;
}

/*
================
RB_DrawModelInteraction

For materials with a model. Their shaders calculate the light in the world's space
================
*/
static void RB_DrawModelInteraction( const drawInteraction_t *din ) {
	const drawSurf_t *surf = din->surf;
	backendImage_t *images[2] = { RB_FindImage( din->lightFalloffImage ), RB_FindImage( din->lightImage ) };
	if ( images[0] == NULL || images[0]->isCube || images[1] == NULL || images[1]->isCube || !RB_SetMaterial( surf, MODEL_LIGHT, lightDraw ) ) {
		return;
	}
	lightDraw.images = RB_GetImageSet( images, 2, 3 );
	lightDraw.cull = RB_CullMode( surf->material->GetCullType() );

	drawParms_t material;
	RB_InitParms( material );
	RB_SetMaterialParms( surf, material );

	interactionParms_t parms;
	memset( (void *)&parms, 0, sizeof( parms ) );
	RB_SetSpace( surf->space, parms.mvp, lightDraw.viewport );
	RB_SetInteractionSpace( surf, parms );
	RB_SetInteractionLight( din, parms );
	for ( int i = 0; i < 4; i++ ) {
		parms.diffuseMatrix[0][i] = material.texMatrixS[i];
		parms.diffuseMatrix[1][i] = material.texMatrixT[i];
	}
	parms.diffuseColor = din->diffuseColor;
	parms.vertexColor = material.vertexColor;
	RB_AddInteraction( surf, parms );
}

/*
================
RB_ReplaceMaterial

For the view modes that show the lights and not the materials. Models do the same in materialpass.slang. Returns false
if there is nothing left
================
*/
static bool RB_ReplaceMaterial( drawInteraction_t &din ) {
	const viewMode_t mode = backEnd.viewDef->renderView.viewMode;
	if ( mode == VIEWMODE_REFLECTIONS ) {
		return false;		// only models have some
	}
	if ( mode != VIEWMODE_DETAIL_LIGHTING && mode != VIEWMODE_LIGHTING_ONLY ) {
		return true;
	}
	din.diffuseImage = globalImages->whiteImage;
	din.diffuseColor = din.lightColor * NEUTRAL_COLOR;
	din.specularImage = globalImages->blackImage;
	din.vertexColor = SVC_IGNORE;
	if ( mode == VIEWMODE_LIGHTING_ONLY ) {
		din.bumpImage = globalImages->flatNormalMap;
	}
	return true;
}

/*
================
RB_DrawInteraction

Without a current light, it only shows the values of the material
================
*/
static void RB_DrawInteraction( const drawInteraction_t *source ) {
	if ( source->surf->material->GetModel() != NULL ) {
		RB_DrawModelInteraction( source );
		lightImages[0] = NULL;			// lightDraw has others now
		return;
	}
	drawInteraction_t replaced = *source;
	const drawInteraction_t *din = &replaced;
	if ( !RB_ReplaceMaterial( replaced ) ) {
		return;
	}
	idImage * const images[MAX_SHADER_IMAGES] = { din->bumpImage, din->diffuseImage, din->specularImage, din->lightFalloffImage, din->lightImage };
	lightDraw.shader = backEnd.vLight != NULL ? SHADER_INTERACTION : SHADER_SHOW_INTERACTION;
	lightDraw.model = -1;
	lightDraw.material = nullptr;
	lightDraw.cull = RB_CullMode( CT_FRONT_SIDED );
	// surfaces that follow each other often have the same material
	if ( !lightDraw.images || memcmp( images, lightImages, sizeof( images ) ) != 0 ) {
		backendImage_t *used[MAX_SHADER_IMAGES];
		for ( int i = 0; i < MAX_SHADER_IMAGES; i++ ) {
			used[i] = RB_FindImage( images[i] );
			if ( used[i] == NULL || used[i]->isCube ) {
				return;
			}
		}
		lightDraw.images = RB_GetImageSet( used, MAX_SHADER_IMAGES, ~1 );
		memcpy( lightImages, images, sizeof( images ) );
	}

	interactionParms_t parms;
	memset( (void *)&parms, 0, sizeof( parms ) );
	RB_SetSpace( din->surf->space, parms.mvp, lightDraw.viewport );
	RB_SetInteractionSpace( din->surf, parms );
	if ( backEnd.vLight != NULL ) {
		RB_SetInteractionLight( din, parms );
	}
	for ( int i = 0; i < 2; i++ ) {
		parms.bumpMatrix[i] = din->bumpMatrix[i];
		parms.diffuseMatrix[i] = din->diffuseMatrix[i];
		parms.specularMatrix[i] = din->specularMatrix[i];
	}
	parms.diffuseColor = din->diffuseColor;
	parms.specularColor = din->specularColor;
	parms.vertexColor = din->vertexColor == SVC_IGNORE ? VERTEXCOLOR_IGNORE
						: din->vertexColor == SVC_MODULATE ? VERTEXCOLOR_MODULATE : VERTEXCOLOR_INVERSE_MODULATE;

	RB_AddInteraction( din->surf, parms );
}

/*
================
RB_DrawInteractions
================
*/
static void RB_DrawInteractions( const drawSurf_t *surf, int depthFunc, const shadowViews_t &shadows, int softShadow = 0 ) {
	lightShadows = shadows;
	lightSoftShadow = softShadow;
	lightNumbers.clear();
	lightDraw.stateBits = GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE | GLS_DEPTHMASK | depthFunc;
	for ( ; surf != NULL; surf = surf->nextOnLight ) {
		if ( surf->geo == NULL || !surf->geo->numIndexes ) {
			continue;
		}
		if ( surf->material->GetModel() != NULL && surf->material->Coverage() == MC_TRANSLUCENT ) {
			translucentLights[translucentKey_t( surf->space, surf->material, surf->geo->ambientCache )].push_back( { backEnd.vLight, surf, shadows } );
			continue;
		}
		RB_CreateSingleDrawInteractions( surf, RB_DrawInteraction );
	}
}

/*
================
RB_ShowInteractions

The view modes without lights get what a material without a model has for them from here
================
*/
static void RB_ShowInteractions( const drawSurf_t *surf ) {
	if ( !surf->material->ReceivesLighting() || surf->material->Coverage() == MC_TRANSLUCENT ) {
		return;
	}
	const viewMode_t mode = backEnd.viewDef->renderView.viewMode;
	const bool isColor = mode == VIEWMODE_UNLIT || mode == VIEWMODE_BASE_COLOR;		// more than one can add up

	lightDraw = drawCall_t();
	lightDraw.viewport = RB_ViewViewport();
	lightDraw.scissor = RB_ViewScissor( surf->scissorRect );
	lightDraw.depthTest = true;
	lightDraw.stateBits = GLS_DEPTHMASK | GLS_DEPTHFUNC_EQUAL | ( isColor ? GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE : 0 );
	backEnd.vLight = NULL;
	RB_CreateUnlitInteractions( surf, RB_DrawInteraction );
	lightDraw = drawCall_t();
}

/*
================
RB_DrawTranslucentLights

All lights that shine on this surface
================
*/
static void RB_DrawTranslucentLights( const drawSurf_t *surf ) {
	const auto found = translucentLights.find( translucentKey_t( surf->space, surf->material, surf->geo->ambientCache ) );
	if ( found == translucentLights.end() ) {
		return;
	}
	lightDraw = drawCall_t();
	lightDraw.viewport = RB_ViewViewport();
	lightDraw.depthTest = true;
	lightDraw.stateBits = GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE | GLS_DEPTHMASK | GLS_DEPTHFUNC_LESS;
	for ( const translucentLight_t &light : found->second ) {
		lightDraw.scissor = RB_ViewScissor( light.vLight->scissorRect );
		backEnd.vLight = const_cast<viewLight_t *>( light.vLight );
		lightShadows = light.shadows;
		lightSoftShadow = 0;
		lightNumbers.clear();
		RB_CreateSingleDrawInteractions( light.surf, RB_DrawInteraction );
	}
	lightDraw = drawCall_t();
}

/*
================
RB_DrawLights

The shadow maps have to be drawn already
================
*/
static void RB_DrawLights( const viewDef_t *viewDef ) {
	lightDraw = drawCall_t();
	lightDraw.shader = SHADER_INTERACTION;
	lightDraw.viewport = RB_ViewViewport();
	lightDraw.depthTest = true;
	translucentLights.clear();

	for ( viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		if ( vLight->lightShader->IsFogLight() || vLight->lightShader->IsBlendLight() ) {
			continue;
		}
		// the same for all of its surfaces, so that identical ones can be drawn together
		lightDraw.scissor = RB_ViewScissor( vLight->scissorRect );
		if ( lightDraw.scissor.minX >= lightDraw.scissor.maxX || lightDraw.scissor.minY >= lightDraw.scissor.maxY ) {
			continue;
		}

		backEnd.vLight = vLight;
		const size_t first = rb->drawCalls.size();
		RB_DrawInteractions( vLight->localInteractions, GLS_DEPTHFUNC_EQUAL, RB_FindShadowViews( vLight, true ) );
		RB_DrawInteractions( vLight->globalInteractions, GLS_DEPTHFUNC_EQUAL, RB_FindShadowViews( vLight, false ), RB_FindSoftShadow( vLight ) );
		if ( !r_skipTranslucent.GetBool() ) {
			RB_DrawInteractions( vLight->translucentInteractions, GLS_DEPTHFUNC_LESS, RB_FindShadowViews( vLight, false ) );
		}
		RB_SortDrawCalls( first );
	}
	lightDraw = drawCall_t();		// it must not keep images
}

/*
================
RB_DrawLightVolume

Draws the light's images over surfaces that are already there. The planes give the coordinates of the images,
with S, T and Q for the first one, and S and T for the other one
================
*/
static void RB_DrawLightVolume( const drawSurf_t *surfaces, drawCall_t &draw, const idPlane planes[5], const float color[4] ) {
	for ( const drawSurf_t *surf = surfaces; surf != NULL; surf = surf->nextOnLight ) {
		if ( !surf->geo->numIndexes || !surf->geo->ambientCache ) {
			continue;
		}
		draw.scissor = RB_ViewScissor( surf->scissorRect );
		if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
			continue;
		}

		drawParms_t parms;
		RB_InitParms( parms );
		RB_SetSpace( surf->space, parms.mvp, draw.viewport );
		float *localPlanes[5] = { parms.texMatrixS, parms.texMatrixT, parms.modelMatrix[0], parms.modelMatrix[1], parms.modelMatrix[2] };
		for ( int i = 0; i < 5; i++ ) {
			idPlane local;
			R_GlobalPlaneToLocal( surf->space->modelMatrix, planes[i], local );
			memcpy( localPlanes[i], local.ToFloatPtr(), sizeof( parms.texMatrixS ) );
		}
		memcpy( parms.color, color, sizeof( parms.color ) );
		draw.geometry = RB_AddGeometry( surf->geo, NULL );
		RB_AddDrawCall( draw, parms );
	}
}

/*
================
RB_DrawFog

================
*/
static void RB_DrawFog( const viewLight_t *vLight, drawCall_t &draw ) {
	const srfTriangles_t *frustumTris = vLight->frustumTris;
	if ( !frustumTris->ambientCache ) {
		return;
	}
	backendImage_t *images[2];
	images[0] = RB_FindImage( globalImages->fogImage );
	images[1] = RB_FindImage( globalImages->fogEnterImage );
	if ( images[0] == NULL || images[1] == NULL ) {
		return;
	}
	draw.images = RB_GetImageSet( images, 2, 3 );

	// the color and density. Fog lights only have a single stage
	const shaderStage_t *stage = vLight->lightShader->GetStage( 0 );
	const float *regs = vLight->shaderRegisters;
	const float color[4] = { regs[stage->color.registers[0]], regs[stage->color.registers[1]], regs[stage->color.registers[2]], 1.0f };
	const float alpha = regs[stage->color.registers[3]];
	const float scale = -0.5f / ( alpha <= 1.0f ? DEFAULT_FOG_DISTANCE : alpha );

	idPlane planes[5];
	memset( (void *)planes, 0, sizeof( planes ) );
	// how far away it is
	const float *modelView = backEnd.viewDef->worldSpace.modelViewMatrix;
	for ( int i = 0; i < 4; i++ ) {
		planes[0][i] = scale * modelView[i * 4 + 2];
	}
	planes[0][3] += 0.5f;
	planes[1][3] = 0.5f;
	planes[2][3] = 1.0f;
	// how far the viewer and the surface are above the top of the fog
	for ( int i = 0; i < 4; i++ ) {
		planes[4][i] = 0.001f * vLight->fogPlane[i];
	}
	planes[3][3] = FOG_ENTER + backEnd.viewDef->renderView.vieworg * planes[4].Normal() + planes[4][3];
	planes[4][3] += FOG_ENTER;

	draw.stateBits = GLS_DEPTHMASK | GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA | GLS_DEPTHFUNC_EQUAL;
	draw.cull = RB_CullMode( CT_FRONT_SIDED );
	RB_DrawLightVolume( vLight->globalInteractions, draw, planes, color );
	RB_DrawLightVolume( vLight->localInteractions, draw, planes, color );

	// the sides of the light, which aren't in the depth buffer
	drawSurf_t frustum;
	memset( (void *)&frustum, 0, sizeof( frustum ) );
	frustum.space = &backEnd.viewDef->worldSpace;
	frustum.geo = frustumTris;
	frustum.scissorRect = backEnd.viewDef->scissor;
	draw.stateBits = GLS_DEPTHMASK | GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA;
	draw.cull = RB_CullMode( CT_BACK_SIDED );
	RB_DrawLightVolume( &frustum, draw, planes, color );
}

/*
================
RB_DrawBlendLight

Blends the light's images with the picture, without looking at the materials of the surfaces
================
*/
static void RB_DrawBlendLight( const viewLight_t *vLight, drawCall_t &draw ) {
	const idMaterial *lightShader = vLight->lightShader;
	const float *regs = vLight->shaderRegisters;

	if ( !vLight->globalInteractions || r_skipBlendLights.GetBool() ) {
		return;
	}
	draw.cull = RB_CullMode( CT_FRONT_SIDED );
	for ( int i = 0; i < lightShader->GetNumStages(); i++ ) {
		const shaderStage_t *stage = lightShader->GetStage( i );
		if ( regs[stage->conditionRegister] == 0.0f ) {
			continue;
		}
		backendImage_t *images[2];
		images[0] = RB_FindImage( stage->texture.image );
		images[1] = RB_FindImage( vLight->falloffImage );
		if ( images[0] == NULL || images[0]->isCube || images[1] == NULL || images[1]->isCube ) {
			continue;
		}
		draw.images = RB_GetImageSet( images, 2, 3 );
		draw.stateBits = GLS_DEPTHMASK | GLS_DEPTHFUNC_EQUAL | ( stage->drawStateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS | GLS_COLORMASK | GLS_ALPHAMASK ) );

		idPlane planes[5];
		memset( (void *)planes, 0, sizeof( planes ) );
		for ( int j = 0; j < 3; j++ ) {
			planes[j] = vLight->lightProject[j];
		}
		if ( stage->texture.hasMatrix ) {
			float matrix[16];
			RB_GetShaderTextureMatrix( regs, &stage->texture, matrix );
			for ( int j = 0; j < 2; j++ ) {
				for ( int k = 0; k < 4; k++ ) {
					planes[j][k] = matrix[j] * vLight->lightProject[0][k] + matrix[4 + j] * vLight->lightProject[1][k] + matrix[12 + j] * vLight->lightProject[2][k];
				}
			}
		}
		planes[3] = vLight->lightProject[3];
		planes[4][3] = 0.5f;

		float color[4];
		for ( int j = 0; j < 4; j++ ) {
			color[j] = regs[stage->color.registers[j]];
		}
		RB_DrawLightVolume( vLight->globalInteractions, draw, planes, color );
		RB_DrawLightVolume( vLight->localInteractions, draw, planes, color );
	}
}

/*
================
RB_DrawFogAndBlendLights
================
*/
static void RB_DrawFogAndBlendLights( const viewDef_t *viewDef ) {
	if ( r_skipFogLights.GetBool() || r_showOverDraw.GetInteger() != 0 || viewDef->isXraySubview ) {
		return;
	}
	for ( viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		drawCall_t draw;
		draw.shader = SHADER_LIGHT_VOLUME;
		draw.viewport = RB_ViewViewport();
		draw.depthTest = true;
		backEnd.vLight = vLight;
		if ( vLight->lightShader->IsFogLight() ) {
			RB_DrawFog( vLight, draw );
		} else if ( vLight->lightShader->IsBlendLight() ) {
			RB_DrawBlendLight( vLight, draw );
		}
	}
}

/*
================
RB_DrawView
================
*/
void RB_DrawView( const viewDef_t *viewDef ) {
	backEnd.viewDef = viewDef;
	backEnd.currentRenderCopied = false;
	if ( viewDef->numDrawSurfs == 0 || r_skipRender.GetBool() ) {
		return;
	}

	const viewMode_t viewMode = viewDef->renderView.viewMode;
	const int flags = RB_ViewModeFlags();
	RB_StartProbes();
	rb->drawingScene = viewDef->viewEntitys != NULL;
	RB_BeginPass( viewDef->viewEntitys ? "Depth" : "HUD and menus" );
	if ( viewDef->viewEntitys ) {
		if ( !rb->sceneStarted ) {
			drawCall_t draw;
			// where nothing is drawn, the picture behind it stays visible, or gets the color of r_clear
			draw.clearTexture = rb->target->scene;
			rb->drawCalls.push_back( draw );
			rb->sceneStarted = true;
		}
		RB_ShowOverdraw();
		if ( flags & VMF_LIGHTS ) {
			RB_BeginPass( "Shadow maps" );
			RB_DrawShadowMaps( viewDef );
		}
		RB_BeginPass( "Depth" );
		RB_FillDepthBuffer( viewDef );
		if ( flags & VMF_LIGHTS ) {
			RB_BeginPass( "Half size soft shadows" );
			RB_DrawSoftShadows( viewDef );
			RB_BeginPass( "Lights and their shadows" );
			RB_DrawLights( viewDef );
		}
		RB_BeginPass( "Glowing and transparent" );
	}
	if ( viewDef->viewEntitys && ( viewMode == VIEWMODE_WIREFRAME || viewMode == VIEWMODE_OVERDRAW ) ) {
		RB_DrawPlainSurfaces( viewDef );
	} else if ( !viewDef->viewEntitys || viewMode != VIEWMODE_DEPTH ) {
		const int numDrawn = RB_DrawSurfaces( viewDef, 0 );
		if ( viewDef->viewEntitys && ( flags & VMF_EFFECTS ) ) {
			RB_BeginPass( "Fog" );
			RB_DrawFogAndBlendLights( viewDef );
			RB_BeginPass( "Glowing and transparent" );
		}
		RB_DrawSurfaces( viewDef, numDrawn );
	}
	translucentLights.clear();
	if ( viewDef->viewEntitys && !viewDef->isSubview ) {
		RB_FinishScene();
		rb->drawingScene = false;
		rb->sceneStarted = false;
	}
	if ( !viewDef->isProbe ) {
		if ( viewDef->viewEntitys ) {
			RB_BeginPass( "Debug tools" );
		}
		RB_DrawDebugTools( viewDef );
	}
}
