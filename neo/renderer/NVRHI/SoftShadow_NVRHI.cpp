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

/*
===============================================================================

	Soft shadows at half resolution

	For the shadows of a rect or a capsule, each pixel reads the shadow maps up to 32 times. They have no sharp details,
	so that is only done for a quarter of the pixels, before the lights are drawn. The other pixels use the ones next to
	them that are on the same surface. Where there are none, like on thin things, they read the shadow maps themselves.

===============================================================================
*/

static idCVar r_halfSizeSoftShadows( "r_halfSizeSoftShadows", "1", CVAR_RENDERER | CVAR_ARCHIVE | CVAR_BOOL, "calculates the shadows of rects and capsules for a quarter of the pixels, which is a lot faster" );

static const int MAX_SOFT_SHADOWS = NUM_SOFT_SHADOW_IMAGES * 4;

static std::vector<const viewLight_t *>	softShadowLights;		// of the current view

/*
================
RB_CreateSoftShadows
================
*/
void RB_CreateSoftShadows() {
	renderTarget_t &target = *rb->target;
	const int width = ( target.picture->getDesc().width + 1 ) / 2;
	const int height = ( target.picture->getDesc().height + 1 ) / 2;

	RB_CreateEffectImage( target.sharpSoftShadows, "Soft shadows before the blur", width, height, nvrhi::Format::RGBA8_UNORM );
	for ( effectImage_t &image : target.softShadows ) {
		RB_CreateEffectImage( image, "Soft shadows", width, height, nvrhi::Format::RGBA8_UNORM );
	}

	backendImage_t sampling;
	sampling.sampler.linearMin = sampling.sampler.linearMag = false;
	sampling.sampler.repeat = TR_CLAMP;
	nvrhi::BindingSetDesc desc;
	desc.bindings = {
		nvrhi::BindingSetItem::Texture_SRV( 0, target.sharpSoftShadows.texture ),
		nvrhi::BindingSetItem::Sampler( 0, RB_GetSampler( sampling ) ),
		nvrhi::BindingSetItem::Texture_SRV( 1, target.depthCopy.texture ),
		nvrhi::BindingSetItem::Sampler( 1, RB_GetSampler( sampling ) ),
	};
	target.sharpSoftShadows.bindings = rb->device->createBindingSet( desc, rb->imageLayouts[2] );
}

/*
================
RB_FindSoftShadow
================
*/
int RB_FindSoftShadow( const viewLight_t *vLight ) {
	for ( int i = 0; i < (int)softShadowLights.size(); i++ ) {
		if ( softShadowLights[i] == vLight ) {
			return i + 1;
		}
	}
	return 0;
}

/*
================
RB_InitSoftShadowParms

Lets the shader find out where a pixel is, see softshadow.slang
================
*/
static void RB_InitSoftShadowParms( const viewDef_t *viewDef, drawParms_t &parms ) {
	const float *projection = viewDef->projectionMatrix;
	const nvrhi::Viewport view = RB_ViewViewport();
	const idMat3 &axis = viewDef->renderView.viewaxis;

	// for a distance of 1, how far one pixel is to the right or down, and where the top left corner is
	const float stepX = 2.0f / ( ( view.maxX - view.minX ) * projection[0] );
	const float stepY = -2.0f / ( ( view.maxY - view.minY ) * projection[5] );
	const float left = ( projection[8] - 1.0f ) / projection[0] - view.minX * stepX;
	const float top = ( projection[9] + 1.0f ) / projection[5] - view.minY * stepY;
	const idVec3 corner = axis[0] - axis[1] * left + axis[2] * top;

	RB_InitParms( parms );
	RB_SetDepthParms( parms );
	for ( int i = 0; i < 3; i++ ) {
		parms.viewOrigin[i] = viewDef->renderView.vieworg[i];
		parms.modelMatrix[1][i] = corner[i];
		parms.texMatrixS[i] = -axis[1][i] * stepX;
		parms.texMatrixT[i] = axis[2][i] * stepY;
	}
}

/*
================
RB_DrawSoftShadows
================
*/
void RB_DrawSoftShadows( const viewDef_t *viewDef ) {
	static const int channelBits[4] = { GLS_REDMASK, GLS_GREENMASK, GLS_BLUEMASK, GLS_ALPHAMASK };
	renderTarget_t &target = *rb->target;

	std::vector<nvrhi::Rect> scissors;
	softShadowLights.clear();
	if ( !r_halfSizeSoftShadows.GetBool() || cvarSystem->GetCVarInteger( "r_shadowMapSamples" ) <= 1 ) {
		return;
	}
	for ( const viewLight_t *vLight = viewDef->viewLights; vLight != NULL && softShadowLights.size() < MAX_SOFT_SHADOWS; vLight = vLight->next ) {
		if ( R_IsAreaLight( vLight->parms.type ) && vLight->globalInteractions != NULL && !vLight->scissorRect.IsEmpty()
				&& RB_FindShadowViews( vLight, false ).num > 0 ) {
			// not where the shadows are baked
			idScreenRect rect = vLight->scissorRect;
			if ( RB_FindBakedShadow( vLight ) != 0 ) {
				rect.Clear();
				for ( const drawSurf_t *surf = vLight->globalInteractions; surf != NULL; surf = surf->nextOnLight ) {
					if ( !RB_HasBakedShadow( vLight, surf ) ) {
						rect.Union( surf->scissorRect );
					}
				}
				rect.Intersect( vLight->scissorRect );
				if ( rect.IsEmpty() ) {
					continue;
				}
			}
			softShadowLights.push_back( vLight );
			scissors.push_back( RB_ViewScissor( rect ) );
		}
	}
	if ( softShadowLights.empty() ) {
		return;
	}
	nvrhi::IBindingSet *depth = RB_CopyDepth( NULL );
	if ( depth == NULL ) {
		softShadowLights.clear();
		return;
	}

	drawParms_t parms;
	RB_InitSoftShadowParms( viewDef, parms );
	const nvrhi::FramebufferInfoEx &info = target.sharpSoftShadows.framebuffer->getFramebufferInfo();
	drawCall_t draw;
	draw.viewport = info.getViewport();

	const int numLights = (int)softShadowLights.size();
	for ( int first = 0; first < numLights; first += 4 ) {
		draw.shader = SHADER_SOFT_SHADOW;
		draw.images = depth;
		draw.framebuffer = target.sharpSoftShadows.framebuffer;
		nvrhi::Rect all( 0, 0, 0, 0 );
		for ( int i = first; i < Min( first + 4, numLights ); i++ ) {
			const viewLight_t *vLight = softShadowLights[i];
			lightParms_t light;
			RB_InitLightParms( vLight, RB_FindShadowViews( vLight, false ), light );
			parms.light = (unsigned int)rb->lightParms.size();
			rb->lightParms.push_back( light );

			// the blur and the pixels at the sides also need the ones next to them
			const nvrhi::Rect &scissor = scissors[i];
			draw.scissor.minX = Max( scissor.minX / 2 - 1, 0 );
			draw.scissor.minY = Max( scissor.minY / 2 - 1, 0 );
			draw.scissor.maxX = Min( scissor.maxX / 2 + 2, (int)info.width );
			draw.scissor.maxY = Min( scissor.maxY / 2 + 2, (int)info.height );
			all = i == first ? draw.scissor : nvrhi::Rect( Min( all.minX, draw.scissor.minX ), Max( all.maxX, draw.scissor.maxX ),
															Min( all.minY, draw.scissor.minY ), Max( all.maxY, draw.scissor.maxY ) );
			draw.stateBits = GLS_COLORMASK | GLS_ALPHAMASK;
			draw.stateBits &= ~channelBits[i - first];
			RB_CopyRectangle( draw, parms, 0.0f, 0.0f, 1.0f, 1.0f );
		}

		draw.shader = SHADER_SOFT_SHADOW_BLUR;
		draw.images = target.sharpSoftShadows.bindings;
		draw.framebuffer = target.softShadows[first / 4].framebuffer;
		draw.stateBits = 0;
		draw.scissor = all;
		RB_CopyRectangle( draw, parms, 0.0f, 0.0f, 1.0f, 1.0f );
	}
}
