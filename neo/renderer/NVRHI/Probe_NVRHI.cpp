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

	The images of the probes, see RenderWorld_probes.cpp

	All probes share two arrays of cube maps. One has the reflections, and its smaller levels are for
	rougher surfaces. The other one has the light for surfaces that aren't shiny.

===============================================================================
*/

static const int REFLECTION_SIZE = 128;
static const int NUM_PROBE_LEVELS = 6;			// the same as in probe.slang
static const int LIGHT_SIZE = 16;

// one probe before it is filtered. Each level has its own bindings, because the next one is made from it
static nvrhi::TextureHandle			capture;
static nvrhi::FramebufferHandle		captureFramebuffers[NUM_PROBE_LEVELS][6];
static nvrhi::BindingSetHandle		captureLevels[NUM_PROBE_LEVELS];
static nvrhi::BindingSetHandle		captureBindings;

// The probes that were added last. Neighbors often need the same ones
static const viewDef_t *			probesView;
static std::vector<int>				lastProbes;
static unsigned int					firstLastProbe;

/*
================
RB_CreateCubes
================
*/
static nvrhi::TextureHandle RB_CreateCubes( const char *name, int size, int numLevels, int num, bool isArray ) {
	nvrhi::TextureDesc desc;
	desc.debugName = name;
	desc.width = desc.height = size;
	desc.mipLevels = numLevels;
	desc.arraySize = num * 6;
	desc.dimension = isArray ? nvrhi::TextureDimension::TextureCubeArray : nvrhi::TextureDimension::TextureCube;
	desc.format = SCENE_FORMAT;
	desc.isRenderTarget = true;
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	return rb->device->createTexture( desc );
}

/*
================
RB_CreateProbes
================
*/
void RB_CreateProbes() {
	if ( rb->probeCapacity == probeCapacity ) {
		return;
	}
	if ( !rb->noProbes ) {
		// what an earlier graphics device had is gone
		probeGeneration++;
		rb->noProbes = RB_CreateCubes( "No probes", 1, 1, 1, true );
		rb->probeSampler = rb->device->createSampler( nvrhi::SamplerDesc().setAllFilters( true ).setAllAddressModes( nvrhi::SamplerAddressMode::Clamp ) );

		capture = RB_CreateCubes( "Captured probe", REFLECTION_SIZE, NUM_PROBE_LEVELS, 1, false );
		nvrhi::BindingSetDesc desc;
		desc.bindings = { nvrhi::BindingSetItem::Texture_SRV( 0, capture ), nvrhi::BindingSetItem::Sampler( 0, rb->probeSampler ) };
		captureBindings = rb->device->createBindingSet( desc, rb->imageLayouts[1] );
		for ( int level = 0; level < NUM_PROBE_LEVELS; level++ ) {
			desc.bindings[0].setSubresources( nvrhi::TextureSubresourceSet( level, 1, 0, 6 ) );
			captureLevels[level] = rb->device->createBindingSet( desc, rb->imageLayouts[1] );
			for ( int side = 0; side < 6; side++ ) {
				captureFramebuffers[level][side] = rb->device->createFramebuffer(
					nvrhi::FramebufferDesc().addColorAttachment( capture, nvrhi::TextureSubresourceSet( level, 1, side, 1 ) ) );
			}
		}
	}
	rb->probeCapacity = probeCapacity;
	rb->probeReflections = RB_CreateCubes( "Reflections of the probes", REFLECTION_SIZE, NUM_PROBE_LEVELS, probeCapacity, true );
	rb->probeLight = RB_CreateCubes( "Light of the probes", LIGHT_SIZE, 1, probeCapacity, true );
	rb->parmsBindings = nullptr;
}

/*
================
RB_ShutdownProbes
================
*/
void RB_ShutdownProbes() {
	capture = nullptr;
	captureBindings = nullptr;
	for ( int level = 0; level < NUM_PROBE_LEVELS; level++ ) {
		captureLevels[level] = nullptr;
		for ( int side = 0; side < 6; side++ ) {
			captureFramebuffers[level][side] = nullptr;
		}
	}
}

/*
================
RB_DrawProbeSide

roughness is only for SHADER_PROBE_REFLECTION
================
*/
static void RB_DrawProbeSide( shader_t shader, nvrhi::IBindingSet *images, nvrhi::IFramebuffer *framebuffer, int side, int size, float roughness ) {
	drawParms_t parms;
	RB_InitParms( parms );
	parms.alphaTest = side;
	parms.brightness = roughness;
	parms.alphaReference = (float)REFLECTION_SIZE;

	drawCall_t draw;
	draw.shader = shader;
	draw.toProbe = true;
	draw.framebuffer = framebuffer;
	draw.images = images;
	draw.viewport = nvrhi::Viewport( (float)size, (float)size );
	draw.scissor = nvrhi::Rect( size, size );
	RB_CopyRectangle( draw, parms, 0.0f, 0.0f, 1.0f, 1.0f );
}

/*
================
RB_CaptureProbe

Copies the scene, which has one side of a probe in its lower left corner. After the last side, the images for the
shaders are made
================
*/
void RB_CaptureProbe( int slot, int side, int size ) {
	// the next view starts with an empty one
	rb->drawingScene = false;
	rb->sceneStarted = false;
	if ( !rb->target->scene || slot >= rb->probeCapacity ) {
		return;
	}

	drawParms_t parms;
	RB_InitParms( parms );
	parms.opaque = 1;
	RB_BeginPass( "Light probes" );
	drawCall_t draw;
	draw.toProbe = true;
	draw.framebuffer = captureFramebuffers[0][side];
	draw.images = rb->target->sceneBindings;
	draw.viewport = nvrhi::Viewport( (float)REFLECTION_SIZE, (float)REFLECTION_SIZE );
	draw.scissor = nvrhi::Rect( REFLECTION_SIZE, REFLECTION_SIZE );
	const float right = size / (float)rb->target->scene->getDesc().width;
	const float top = 1.0f - size / (float)rb->target->scene->getDesc().height;
	RB_CopyRectangle( draw, parms, right, top, 0.0f, 1.0f );		// cube maps are mirrored
	if ( side != 5 ) {
		return;
	}

	for ( int level = 1; level < NUM_PROBE_LEVELS; level++ ) {
		for ( int i = 0; i < 6; i++ ) {
			RB_DrawProbeSide( SHADER_PROBE_SMALLER, captureLevels[level - 1], captureFramebuffers[level][i], i, REFLECTION_SIZE >> level, 0.0f );
		}
	}
	for ( int i = 0; i < 6; i++ ) {
		for ( int level = 0; level < NUM_PROBE_LEVELS; level++ ) {
			const nvrhi::FramebufferHandle framebuffer = rb->device->createFramebuffer(
				nvrhi::FramebufferDesc().addColorAttachment( rb->probeReflections, nvrhi::TextureSubresourceSet( level, 1, slot * 6 + i, 1 ) ) );
			RB_DrawProbeSide( SHADER_PROBE_REFLECTION, captureBindings, framebuffer, i, REFLECTION_SIZE >> level, level / (float)( NUM_PROBE_LEVELS - 1 ) );
		}
		const nvrhi::FramebufferHandle framebuffer = rb->device->createFramebuffer(
			nvrhi::FramebufferDesc().addColorAttachment( rb->probeLight, nvrhi::TextureSubresourceSet( 0, 1, slot * 6 + i, 1 ) ) );
		RB_DrawProbeSide( SHADER_PROBE_LIGHT, captureBindings, framebuffer, i, LIGHT_SIZE, 0.0f );
	}
}

/*
================
RB_StartProbes
================
*/
void RB_StartProbes() {
	probesView = NULL;
	lastProbes.clear();
}

/*
================
RB_SetProbes
================
*/
void RB_SetProbes( const drawSurf_t *surf, drawParms_t &parms ) {
	const viewDef_t *viewDef = backEnd.viewDef;
	if ( rb->drawingScene ) {
		parms.baked = RB_FindBakedLight( surf );
	}
	if ( viewDef->numProbes == 0 || !rb->drawingScene ) {
		return;
	}

	const float *matrix = surf->space->modelMatrix;
	const idMat3 axis( matrix[0], matrix[1], matrix[2], matrix[4], matrix[5], matrix[6], matrix[8], matrix[9], matrix[10] );
	idBounds bounds;
	bounds.FromTransformedBounds( surf->geo->bounds, idVec3( matrix[12], matrix[13], matrix[14] ), axis );

	std::vector<int> found;
	for ( int i = 0; i < viewDef->numProbes; i++ ) {
		const viewProbe_t &probe = viewDef->probes[i];
		if ( probe.radius == vec3_origin ) {
			found.push_back( i );
			break;				// nothing is left for the others
		}
		if ( probe.bounds.IntersectsBounds( bounds ) ) {
			found.push_back( i );
		}
	}

	if ( probesView != viewDef || found != lastProbes ) {
		probesView = viewDef;
		firstLastProbe = (unsigned int)rb->probeParms.size();
		for ( int i : found ) {
			const viewProbe_t &probe = viewDef->probes[i];
			probeParms_t to;
			memcpy( to.toBox, probe.toBox, sizeof( to.toBox ) );
			to.radius = idVec4( probe.radius.x, probe.radius.y, probe.radius.z, probe.fadeDistance );
			to.origin = idVec4( probe.origin.x, probe.origin.y, probe.origin.z, 0.0f );
			to.strength = probe.strength;
			to.slot = probe.slot;
			to.hasBox = probe.radius != vec3_origin;
			to.unused = 0;
			rb->probeParms.push_back( to );
		}
		lastProbes = found;
	}
	parms.firstProbe = firstLastProbe;
	parms.numProbes = (unsigned int)found.size();
}
