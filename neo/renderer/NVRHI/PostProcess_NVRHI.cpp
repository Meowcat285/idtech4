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
#include "renderer/SMAA/AreaTex.h"
#include "renderer/SMAA/SearchTex.h"

/*
===============================================================================

	What happens between the 3D view and the HUD

	Bright places glow, then tone mapping turns the scene into the colors of the screen, and antialiasing
	makes the edges in them smooth. The level's environment decl has the settings, see DeclEnvironment.h.
	Antialiasing is up to the player.

===============================================================================
*/

static idCVar r_exposure( "r_exposure", "0", CVAR_RENDERER | CVAR_FLOAT, "makes 3D views brighter or darker than the level's environment says, for testing. Each step of 1 doubles the light, and -1 halves it", -16.0f, 16.0f );
static idCVar r_toneMapping( "r_toneMapping", "-1", CVAR_RENDERER | CVAR_INTEGER, "for testing, what happens to light that is brighter than the screen. -1 = what the level's environment says, 0 = it's cut off, 1 = only bright colors change, 2 = more contrast, like film", -1, 2, idCmdSystem::ArgCompletion_Integer<-1, 2> );
static idCVar r_bloom( "r_bloom", "1", CVAR_RENDERER | CVAR_ARCHIVE | CVAR_BOOL, "bright places glow, as much as the level's environment says" );
static idCVar r_antiAliasing( "r_antiAliasing", "1", CVAR_RENDERER | CVAR_ARCHIVE | CVAR_INTEGER, "smooth edges. 0 = off, 1 = SMAA", 0, 1, idCmdSystem::ArgCompletion_Integer<0, 1> );

// after those of toneMapping_t, for view modes. The same as in tonemap.slang
static const unsigned int TONEMAP_COUNT = 3;

// what SMAA looks up, the same for all windows
static nvrhi::TextureHandle		areaImage;
static nvrhi::TextureHandle		searchImage;

/*
================
RB_CreateEffectImage
================
*/
void RB_CreateEffectImage( effectImage_t &image, const char *name, int width, int height, nvrhi::Format format ) {
	nvrhi::TextureDesc desc;
	desc.width = width;
	desc.height = height;
	desc.format = format;
	desc.isRenderTarget = true;
	desc.debugName = name;
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	desc.clearValue = nvrhi::Color( 0.0f );
	desc.useClearValue = true;
	image.texture = rb->device->createTexture( desc );
	image.framebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( image.texture ) );
}

/*
================
RB_CreateEffectBindings
================
*/
static nvrhi::BindingSetHandle RB_CreateEffectBindings( const std::vector<nvrhi::ITexture *> &textures ) {
	backendImage_t sampling;
	sampling.sampler.repeat = TR_CLAMP;

	nvrhi::BindingSetDesc desc;
	for ( int i = 0; i < (int)textures.size(); i++ ) {
		desc.bindings.push_back( nvrhi::BindingSetItem::Texture_SRV( i, textures[i] ) );
		desc.bindings.push_back( nvrhi::BindingSetItem::Sampler( i, RB_GetSampler( sampling ) ) );
	}
	return rb->device->createBindingSet( desc, rb->imageLayouts[textures.size()] );
}

/*
================
RB_CreateLookupImage

For tables that shaders read
================
*/
nvrhi::TextureHandle RB_CreateLookupImage( const char *name, int width, int height, nvrhi::Format format, const byte *data, int size ) {
	nvrhi::TextureDesc desc;
	desc.width = width;
	desc.height = height;
	desc.format = format;
	desc.debugName = name;
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;

	imageUpload_t upload;
	upload.texture = rb->device->createTexture( desc );
	upload.levels.push_back( imageLevel_t( data, data + size ) );
	rb->uploads.push_back( upload );
	return upload.texture;
}

/*
================
RB_CreatePostProcess
================
*/
void RB_CreatePostProcess() {
	renderTarget_t &target = *rb->target;
	const int width = target.picture->getDesc().width;
	const int height = target.picture->getDesc().height;

	if ( !areaImage ) {
		areaImage = RB_CreateLookupImage( "SMAA areas", AREATEX_WIDTH, AREATEX_HEIGHT, nvrhi::Format::RG8_UNORM, areaTexBytes, AREATEX_SIZE );
		searchImage = RB_CreateLookupImage( "SMAA search", SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, nvrhi::Format::R8_UNORM, searchTexBytes, SEARCHTEX_SIZE );
	}

	// the smallest one has about 8 pixels from top to bottom, so the glow has the same size in every resolution
	target.numBloomLevels = 0;
	do {
		effectImage_t &level = target.bloom[target.numBloomLevels++];
		RB_CreateEffectImage( level, "Bloom", Max( width >> target.numBloomLevels, 1 ), Max( height >> target.numBloomLevels, 1 ), SCENE_FORMAT );
		level.bindings = RB_CreateEffectBindings( { level.texture } );
	} while ( target.numBloomLevels < MAX_BLOOM_LEVELS && ( height >> target.numBloomLevels ) >= 16 );
	for ( int i = target.numBloomLevels; i < MAX_BLOOM_LEVELS; i++ ) {
		target.bloom[i] = effectImage_t();
	}
	target.toneMapBindings = RB_CreateEffectBindings( { target.scene, target.bloom[0].texture } );

	RB_CreateEffectImage( target.jagged, "Picture without antialiasing", width, height, nvrhi::Format::RGBA8_UNORM );
	RB_CreateEffectImage( target.edges, "Edges", width, height, nvrhi::Format::RG8_UNORM );
	RB_CreateEffectImage( target.weights, "Weights of the edges", width, height, nvrhi::Format::RGBA8_UNORM );
	target.jagged.bindings = RB_CreateEffectBindings( { target.jagged.texture } );
	target.edges.bindings = RB_CreateEffectBindings( { target.edges.texture, areaImage, searchImage } );
	target.weights.bindings = RB_CreateEffectBindings( { target.jagged.texture, target.weights.texture } );
}

/*
================
RB_ShutdownPostProcess
================
*/
void RB_ShutdownPostProcess() {
	areaImage = nullptr;
	searchImage = nullptr;
}

/*
================
RB_DrawEffect

Draws the part of an image that the current view has in the picture. The images can have different sizes
================
*/
static void RB_DrawEffect( shader_t shader, nvrhi::IBindingSet *images, nvrhi::ITexture *source, nvrhi::IFramebuffer *framebuffer, int stateBits, drawParms_t &parms ) {
	const nvrhi::TextureDesc &picture = rb->target->picture->getDesc();
	const nvrhi::FramebufferInfoEx &info = framebuffer->getFramebufferInfo();
	const nvrhi::Viewport view = RB_ViewViewport();
	const float left = view.minX / picture.width;
	const float right = view.maxX / picture.width;
	const float top = view.minY / picture.height;
	const float bottom = view.maxY / picture.height;

	// The size of a pixel, and the coordinates of the outermost ones. clipPlane would cut off the rectangle
	parms.viewOrigin[0] = 1.0f / source->getDesc().width;
	parms.viewOrigin[1] = 1.0f / source->getDesc().height;
	parms.modelMatrix[0][0] = left + 0.5f * parms.viewOrigin[0];
	parms.modelMatrix[0][1] = top + 0.5f * parms.viewOrigin[1];
	parms.modelMatrix[0][2] = right - 0.5f * parms.viewOrigin[0];
	parms.modelMatrix[0][3] = bottom - 0.5f * parms.viewOrigin[1];

	drawCall_t draw;
	draw.shader = shader;
	draw.images = images;
	draw.framebuffer = framebuffer;
	draw.stateBits = stateBits;
	draw.viewport = nvrhi::Viewport( left * info.width, right * info.width, top * info.height, bottom * info.height, 0.0f, 1.0f );
	if ( info.width == picture.width && info.height == picture.height ) {
		draw.scissor = RB_ViewScissor( backEnd.viewDef->scissor );
	} else {
		draw.scissor = nvrhi::Rect( info.width, info.height );
	}
	RB_CopyRectangle( draw, parms, left, top, right, bottom );
}

/*
================
RB_DrawBloom

Makes smaller and smaller copies of the bright places, then adds them up from the smallest to the largest. See
"Next Generation Post Processing in Call of Duty: Advanced Warfare" by Jorge Jimenez
================
*/
static void RB_DrawBloom( const environment_t &environment, float brightness ) {
	renderTarget_t &target = *rb->target;

	for ( int i = 0; i < target.numBloomLevels; i++ ) {
		drawParms_t parms;
		RB_InitParms( parms );
		if ( i == 0 ) {
			parms.brightness = brightness;
			parms.alphaReference = environment.bloomThreshold;
			RB_DrawEffect( SHADER_BLOOM_START, target.sceneBindings, target.scene, target.bloom[0].framebuffer, 0, parms );
		} else {
			RB_DrawEffect( SHADER_BLOOM_SMALLER, target.bloom[i - 1].bindings, target.bloom[i - 1].texture, target.bloom[i].framebuffer, 0, parms );
		}
	}
	for ( int i = target.numBloomLevels - 1; i > 0; i-- ) {
		drawParms_t parms;
		RB_InitParms( parms );
		parms.brightness = environment.bloomSpread;
		RB_DrawEffect( SHADER_BLOOM_LARGER, target.bloom[i].bindings, target.bloom[i].texture, target.bloom[i - 1].framebuffer,
						GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA, parms );
	}
}

/*
================
RB_SmoothEdges
================
*/
static void RB_SmoothEdges() {
	renderTarget_t &target = *rb->target;
	drawParms_t parms;

	RB_InitParms( parms );
	RB_DrawEffect( SHADER_IMAGE, target.pictureBindings, target.picture, target.jagged.framebuffer, 0, parms );

	// the shader for the edges leaves out all other pixels
	drawCall_t clear;
	clear.clearTexture = target.edges.texture;
	rb->drawCalls.push_back( clear );
	RB_DrawEffect( SHADER_SMAA_EDGES, target.jagged.bindings, target.jagged.texture, target.edges.framebuffer, 0, parms );
	RB_DrawEffect( SHADER_SMAA_WEIGHTS, target.edges.bindings, target.edges.texture, target.weights.framebuffer, 0, parms );
	RB_DrawEffect( SHADER_SMAA_BLEND, target.weights.bindings, target.jagged.texture, target.pictureFramebuffer, 0, parms );
}

/*
================
RB_FinishScene
================
*/
void RB_FinishScene() {
	const environment_t &environment = backEnd.viewDef->environment;
	const viewMode_t viewMode = backEnd.viewDef->renderView.viewMode;
	const int modeFlags = R_GetViewModeInfo( viewMode ).flags;
	const bool isExact = ( modeFlags & ( VMF_EXACT_COLORS | VMF_COUNT ) ) != 0;
	const float brightness = ( modeFlags & VMF_COUNT ) ? 1.0f / R_CountStep( viewMode )
								: isExact ? 1.0f : idMath::Pow( 2.0f, environment.exposure + r_exposure.GetFloat() );
	// others can be models in front of a menu
	const bool isFirst = !rb->pictureUsed;
	const bool useBloom = isFirst && !isExact && r_bloom.GetBool() && environment.bloomStrength > 0.0f && r_showOverDraw.GetInteger() == 0;

	if ( useBloom ) {
		RB_BeginPass( "Bloom" );
		RB_DrawBloom( environment, brightness );
	}

	RB_BeginPass( "Tone mapping" );
	drawParms_t parms;
	RB_InitParms( parms );
	parms.brightness = brightness;
	parms.alphaTest = ( modeFlags & VMF_COUNT ) ? TONEMAP_COUNT : isExact ? TONEMAP_NONE : r_toneMapping.GetInteger() >= 0 ? r_toneMapping.GetInteger() : environment.toneMapping;
	for ( int i = 0; i < 3; i++ ) {
		parms.color[i] = isExact ? 1.0f : R_LinearColor( environment.tint[i] );
	}
	parms.viewOrigin[2] = isExact ? 1.0f : environment.saturation;
	parms.viewOrigin[3] = isExact ? 1.0f : environment.contrast;
	parms.alphaReference = useBloom ? environment.bloomStrength : 0.0f;
	// The first view hides everything where something was drawn, because materials can use the alpha channel for
	// other things. Later ones have smooth edges
	parms.opaque = isFirst;
	RB_DrawEffect( SHADER_TONE_MAP, rb->target->toneMapBindings, rb->target->scene, rb->target->pictureFramebuffer, GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA, parms );
	rb->pictureUsed = true;

	if ( isFirst && r_antiAliasing.GetInteger() != 0 ) {
		RB_BeginPass( "Antialiasing" );
		RB_SmoothEdges();
	}
}
