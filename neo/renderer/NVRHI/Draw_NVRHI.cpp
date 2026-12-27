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
}

/*
================
RB_AddDrawCall
================
*/
void RB_AddDrawCall( drawCall_t &draw, const drawParms_t &parms ) {
	draw.parms = (int)rb->parms.size();
	rb->parms.push_back( parms );
	rb->drawCalls.push_back( draw );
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
		return std::make_tuple( a.shader, a.stateBits, a.polygonOffset, a.images.Get(), a.geometry.isStatic, a.geometry.firstVertex, a.geometry.firstIndex )
				< std::make_tuple( b.shader, b.stateBits, b.polygonOffset, b.images.Get(), b.geometry.isStatic, b.geometry.firstVertex, b.geometry.firstIndex );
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

/*
================
RB_ViewViewport
================
*/
static nvrhi::Viewport RB_ViewViewport() {
	const viewDef_t *viewDef = backEnd.viewDef;
	const float left = (float)( tr.viewportOffset[0] + viewDef->viewport.x1 );
	const float bottom = (float)( tr.viewportOffset[1] + viewDef->viewport.y1 );
	const float width = (float)( viewDef->viewport.x2 + 1 - viewDef->viewport.x1 );
	const float height = (float)( viewDef->viewport.y2 + 1 - viewDef->viewport.y1 );
	const float top = rb->picture->getDesc().height - bottom - height;
	return nvrhi::Viewport( left, left + width, top, top + height, 0.0f, 1.0f );
}

/*
================
RB_ViewScissor
================
*/
static nvrhi::Rect RB_ViewScissor( const idScreenRect &rect ) {
	const viewDef_t *viewDef = backEnd.viewDef;
	if ( !r_useScissor.GetBool() ) {
		return nvrhi::Rect( rb->picture->getDesc().width, rb->picture->getDesc().height );
	}
	return RB_Rectangle( tr.viewportOffset[0] + viewDef->viewport.x1 + rect.x1, tr.viewportOffset[1] + viewDef->viewport.y1 + rect.y1,
							rect.x2 + 1 - rect.x1, rect.y2 + 1 - rect.y1 );
}

/*
================
RB_CullMode

The engine's front sides are clockwise, which is the default of Vulkan and DirectX 12 here
================
*/
static nvrhi::RasterCullMode RB_CullMode( cullType_t cullType ) {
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
static void RB_SetSpace( const viewEntity_t *space, float mvp[16], nvrhi::Viewport &viewport ) {
	float projection[16];
	memcpy( projection, backEnd.viewDef->projectionMatrix, sizeof( projection ) );
	viewport.minZ = 0.0f;
	viewport.maxZ = 1.0f;
	if ( space->modelDepthHack != 0.0f ) {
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
	RB_UnbindImages();
	RB_BindVariableStageImage( &stage->texture, surf->shaderRegisters );
	backendImage_t *images[2] = { RB_FindBoundImage(), NULL };
	if ( images[0] == NULL ) {
		return false;
	}
	draw.images = images[0]->bindings;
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
			draw.images = RB_GetImageSet( images, 2 );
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
		stageDraw.images = image->bindings;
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

Draws it black, so that lights and glowing stages can be added. See RB_T_FillDepthBuffer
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

	draw.stateBits = GLS_DEPTHFUNC_LESS;
	if ( shader->GetSort() == SS_SUBVIEW ) {
		// what is seen through it has already been drawn
		draw.stateBits |= GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_ZERO;
		parms.color[0] = parms.color[1] = parms.color[2] = 1.0f / backEnd.overBright;
	} else {
		parms.color[0] = parms.color[1] = parms.color[2] = 0.0f;
	}

	if ( !RB_DrawPerforated( surf, draw, parms, SHADER_DEPTH_TEST ) ) {
		draw.shader = hasClipPlane ? SHADER_DEPTH_TEST : SHADER_DEPTH;
		const backendImage_t *image = RB_FindImage( globalImages->whiteImage );
		if ( image != NULL ) {
			draw.images = image->bindings;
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

	draw = drawCall_t();
	draw.viewport = RB_ViewViewport();
	draw.scissor = RB_ViewScissor( viewDef->scissor );
	draw.depthTest = true;
	draw.cull = RB_CullMode( CT_FRONT_SIDED );

	size_t first = rb->drawCalls.size();
	for ( int i = 0; i < viewDef->numDrawSurfs; i++ ) {
		RB_DrawSurfaceDepth( viewDef->drawSurfs[i], draw );
		if ( viewDef->drawSurfs[i]->material->GetSort() == SS_SUBVIEW ) {
			first = rb->drawCalls.size();	// they are first, and have to stay there
		}
	}
	RB_SortDrawCalls( first );
}

/*
================
RB_DrawSurface

The stages of its material that don't need lights. See RB_STD_T_RenderShaderPasses
================
*/
static void RB_DrawSurface( const drawSurf_t *surf, const nvrhi::Viewport &viewport ) {
	const srfTriangles_t *	tri = surf->geo;
	const idMaterial *		shader = surf->material;
	const float *			regs = surf->shaderRegisters;
	const viewDef_t *		viewDef = backEnd.viewDef;

	if ( !shader->HasAmbient() || shader->IsPortalSky() || !tri->numIndexes || !tri->ambientCache ) {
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
	RB_SetSpace( surf->space, parms.mvp, draw.viewport );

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
		// programs for OpenGL can't be used, and there are no Slang shaders for materials yet
		if ( pStage->newStage ) {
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

	if ( viewDef->drawSurfs[first]->material->GetSort() >= SS_POST_PROCESS ) {
		if ( r_skipPostProcess.GetBool() ) {
			return viewDef->numDrawSurfs;
		}
		if ( viewDef->viewEntitys ) {
			RB_UnbindImages();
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
		if ( surf->material->GetSort() >= SS_POST_PROCESS && !backEnd.currentRenderCopied ) {
			break;
		}
		RB_DrawSurface( surf, viewport );
	}
	return i;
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

/*
================
RB_DrawInteraction
================
*/
static void RB_DrawInteraction( const drawInteraction_t *din ) {
	idImage * const images[MAX_SHADER_IMAGES] = { din->bumpImage, din->diffuseImage, din->specularImage, din->lightFalloffImage, din->lightImage };
	// surfaces that follow each other often have the same material
	if ( !lightDraw.images || memcmp( images, lightImages, sizeof( images ) ) != 0 ) {
		backendImage_t *used[MAX_SHADER_IMAGES];
		for ( int i = 0; i < MAX_SHADER_IMAGES; i++ ) {
			used[i] = RB_FindImage( images[i] );
			if ( used[i] == NULL || used[i]->isCube ) {
				return;
			}
		}
		lightDraw.images = RB_GetImageSet( used, MAX_SHADER_IMAGES );
		memcpy( lightImages, images, sizeof( images ) );
	}

	interactionParms_t parms;
	memset( (void *)&parms, 0, sizeof( parms ) );
	RB_SetSpace( din->surf->space, parms.mvp, lightDraw.viewport );
	parms.lightOrigin = din->localLightOrigin;
	parms.viewOrigin = din->localViewOrigin;
	for ( int i = 0; i < 4; i++ ) {
		parms.lightProjection[i] = din->lightProjection[i];
	}
	for ( int i = 0; i < 2; i++ ) {
		parms.bumpMatrix[i] = din->bumpMatrix[i];
		parms.diffuseMatrix[i] = din->diffuseMatrix[i];
		parms.specularMatrix[i] = din->specularMatrix[i];
	}
	parms.diffuseColor = din->diffuseColor;
	parms.specularColor = din->specularColor;
	if ( din->ambientLight ) {
		// the same direction everywhere, stored like the colors of a normal map
		for ( int i = 0; i < 3; i++ ) {
			parms.ambientDirection[i] = tr.ambientLightVector[i] * 2.0f - 1.0f;
		}
		parms.ambientDirection[3] = 1.0f;
	}
	parms.vertexColor = din->vertexColor == SVC_IGNORE ? VERTEXCOLOR_IGNORE
						: din->vertexColor == SVC_MODULATE ? VERTEXCOLOR_MODULATE : VERTEXCOLOR_INVERSE_MODULATE;

	if ( lightShadows.num > 0 ) {
		for ( int i = 0; i < 3; i++ ) {
			for ( int j = 0; j < 4; j++ ) {
				parms.modelMatrix[i][j] = din->surf->space->modelMatrix[j * 4 + i];
			}
		}
		parms.globalLightOrigin.ToVec3() = backEnd.vLight->globalLightOrigin;
		parms.firstShadowView = lightShadows.first;
		parms.numShadowViews = lightShadows.num;
	}

	const idMaterial *shader = din->surf->material;
	lightDraw.polygonOffset = shader->TestMaterialFlag( MF_POLYGONOFFSET ) ? shader->GetPolygonOffset() : 0.0f;
	lightDraw.geometry = RB_AddGeometry( din->surf->geo, NULL );
	lightDraw.parms = (int)rb->interactionParms.size();
	rb->interactionParms.push_back( parms );
	rb->drawCalls.push_back( lightDraw );
}

/*
================
RB_DrawInteractions
================
*/
static void RB_DrawInteractions( const drawSurf_t *surf, int depthFunc, const shadowViews_t &shadows ) {
	lightShadows = shadows;
	lightDraw.stateBits = GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE | GLS_DEPTHMASK | depthFunc;
	for ( ; surf != NULL; surf = surf->nextOnLight ) {
		if ( surf->geo != NULL && surf->geo->numIndexes ) {
			RB_CreateSingleDrawInteractions( surf, RB_DrawInteraction );
		}
	}
}

/*
================
RB_DrawLights

See RB_ARB2_DrawInteractions. The shadow maps have to be drawn already
================
*/
static void RB_DrawLights( const viewDef_t *viewDef ) {
	lightDraw = drawCall_t();
	lightDraw.shader = SHADER_INTERACTION;
	lightDraw.viewport = RB_ViewViewport();
	lightDraw.depthTest = true;
	lightDraw.cull = RB_CullMode( CT_FRONT_SIDED );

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
		RB_DrawInteractions( vLight->globalInteractions, GLS_DEPTHFUNC_EQUAL, RB_FindShadowViews( vLight, false ) );
		if ( !r_skipTranslucent.GetBool() ) {
			RB_DrawInteractions( vLight->translucentInteractions, GLS_DEPTHFUNC_LESS, RB_FindShadowViews( vLight, false ) );
		}
		RB_SortDrawCalls( first );
	}
	lightDraw = drawCall_t();		// it must not keep images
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

	if ( viewDef->viewEntitys ) {
		RB_DetermineLightScale();
		RB_DrawShadowMaps( viewDef );
		RB_FillDepthBuffer( viewDef );
		RB_DrawLights( viewDef );
	}
	const int numDrawn = RB_DrawSurfaces( viewDef, 0 );
	RB_DrawSurfaces( viewDef, numDrawn );
}
