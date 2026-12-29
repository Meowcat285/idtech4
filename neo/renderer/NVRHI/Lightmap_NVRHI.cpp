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
#include "renderer/Lightmap.h"
#include "framework/FileSystem.h"

#include <map>

/*
===============================================================================

	Baked lighting, see Lightmap.h

	The graphics card calculates the light with the compute shaders in lightmapbake.slang. That happens in small steps
	between the frames, because drivers stop a program that keeps the graphics card busy for too long, and so that the
	game keeps running.

===============================================================================
*/

enum bakeShader_t {
	BAKE_PREPARE,
	BAKE_LIGHT,
	BAKE_CLEAR,
	BAKE_GATHER,
	BAKE_FINISH_ROUND,
	BAKE_WRITE,
	BAKE_TRACE_PROBES,
	BAKE_LIGHT_PROBES,
	BAKE_PROBE_DISTANCES,
	NUM_BAKE_SHADERS
};

static const struct {
	const char *				name;
	int							groupSize;
	int							firstBatch;			// how much it does at first, until it's known how long that takes
} bakeShaders[NUM_BAKE_SHADERS] = {
	{ "PrepareTexels", 64, 8192 },
	{ "LightTexels", 64, 4096 },
	{ "ClearGathered", 64, 262144 },
	{ "GatherTexels", 64, 8192 },
	{ "FinishRound", 64, 65536 },
	{ "WriteLightmaps", 64, 65536 },
	{ "TraceProbes", 64, 65536 },
	{ "LightProbes", 8, 64 },
	{ "WriteProbeDistances", 64, 8192 },
};

static const int	RAYS_AT_ONCE		= 16;
static const int	NUM_BOUNCES			= 3;
static const int	NUM_PROBE_RAYS		= 256;		// the same as in lightmapbake.slang
static const int	PROBE_SIZE			= 4;		// the same as in bakedlight.slang
static const int	DISTANCE_TILE		= 10;		// the same as in bakedlight.slang
static const int	MAX_GRID_PROBES		= 16384;
static const float	GRID_SPACING		= 48.0f;
static const float	SUN_RADIUS			= 0.0046f;	// of the real one, for a distance of 1
static const double	BATCH_MSEC			= 25.0;
static const double	FRAME_MSEC			= 120.0;
static const int	MAX_GROUPS			= 65535;	// what every driver allows

// the same as in lightmapbake.slang
struct bakeLight_t {
	idVec3						origin;
	unsigned int				type;
	idVec3						direction;
	float						inverseRadius;
	idVec3						halfWidth;
	float						sourceRadius;
	idVec3						halfHeight;
	unsigned int				castsShadows;
	idVec3						color;
	unsigned int				channel;
	float						coneScale;
	float						coneOffset;
	unsigned int				isStatic;
	float						unused;
};

// the same as in lightmapbake.slang
struct bakeParms_t {
	unsigned int				first;
	unsigned int				count;
	unsigned int				light;
	unsigned int				numRays;
	unsigned int				numLights;
	unsigned int				pageSize;
	unsigned int				numPages;
	unsigned int				probesPerRow;
	idVec3						gridOrigin;
	float						gridSpacing;
	unsigned int				gridSizeX;
	unsigned int				gridSizeY;
	unsigned int				seed;
	unsigned int				totalRays;
	idVec3						sky;
	unsigned int				unused;
};

struct bakeStep_t {
	bakeShader_t				shader;
	int							total;				// texels, probes or something else that the shader works on
	unsigned int				light;
	unsigned int				numRays;
	unsigned int				totalRays;
};

// what shaders read when they draw
struct bakedLighting_t {
	const idRenderWorldLocal *	world = NULL;
	nvrhi::TextureHandle		lightmaps;
	nvrhi::TextureHandle		directions;
	nvrhi::TextureHandle		shadows;
	nvrhi::BufferHandle			probeGrid;
	nvrhi::TextureHandle		probeDistances;
	nvrhi::BufferHandle			parms;
	nvrhi::BufferHandle			places;				// see bakedPlace_t
	std::vector<idBounds>		notStatic;			// see idLightmapScene
};

struct bakeJob_t {
	idLightmapScene				scene;
	std::vector<bakeLight_t>	lights;
	bakeParms_t					parms;
	int							numProbes = 0;
	bakedLighting_t				result;
	nvrhi::CommandListHandle	commandList;
	nvrhi::BindingLayoutHandle	layout;
	std::vector<nvrhi::BufferHandle>	buffers;		// binding sets don't keep them until they are created
	nvrhi::BindingSetHandle		bindings;
	nvrhi::ComputePipelineHandle	pipelines[NUM_BAKE_SHADERS];
	int							batches[NUM_BAKE_SHADERS];
	std::vector<bakeStep_t>		steps;
	size_t						step = 0;
	int							done = 0;			// of the current step
	double						layoutMsec = 0.0;
	double						bakeMsec = 0.0;
	int							startTime = 0;
	int							lastMessage = 0;
};

static bakedLighting_t			baked;				// world is NULL if nothing is
static bakedLighting_t			notBaked;			// something that shaders can read then
static std::unique_ptr<bakeJob_t>	job;
static idStr					lastBake;			// for the test

static idCVar r_bakedHighlights( "r_bakedHighlights", "0", CVAR_RENDERER | CVAR_BOOL, "static lights get highlights that are estimated from the lightmap, in addition to the reflections of env_probes" );
static idCVar r_bakedReflections( "r_bakedReflections", "1", CVAR_RENDERER | CVAR_BOOL, "reflections of env_probes are darker where the lightmap is dark" );

// something that isn't in the baked shadows of a light
struct movingCaster_t {
	idVec3						center;
	float						radius;
};
static std::map<const viewLight_t *, std::vector<movingCaster_t>>	movingCasters;	// for the lights of a view with baked shadows

/*
================
RB_CreateBakedImage
================
*/
static nvrhi::TextureHandle RB_CreateBakedImage( const char *name, int width, int height, int numLayers, bool isArray, nvrhi::Format format ) {
	nvrhi::TextureDesc desc;
	desc.debugName = name;
	desc.width = width;
	desc.height = height;
	desc.arraySize = numLayers;
	desc.dimension = isArray ? nvrhi::TextureDimension::Texture2DArray : nvrhi::TextureDimension::Texture2D;
	desc.format = format;
	desc.isUAV = true;
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	return rb->device->createTexture( desc );
}

/*
================
RB_CreateBakedBuffer
================
*/
static nvrhi::BufferHandle RB_CreateBakedBuffer( const char *name, size_t num, size_t stride, bool isWritten ) {
	nvrhi::BufferDesc desc;
	desc.debugName = name;
	desc.byteSize = Max( num, (size_t)1 ) * stride;
	desc.structStride = (uint32_t)stride;
	desc.canHaveUAVs = isWritten;
	desc.initialState = isWritten ? nvrhi::ResourceStates::UnorderedAccess : nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	return rb->device->createBuffer( desc );
}

/*
================
RB_CreateBakedLighting
================
*/
void RB_CreateBakedLighting() {
	if ( notBaked.lightmaps ) {
		return;
	}
	notBaked.lightmaps = RB_CreateBakedImage( "No lightmaps", 1, 1, 1, true, nvrhi::Format::RGBA16_FLOAT );
	notBaked.directions = notBaked.shadows = RB_CreateBakedImage( "No lightmap directions", 1, 1, 1, true, nvrhi::Format::RGBA8_UNORM );
	notBaked.probeDistances = RB_CreateBakedImage( "No probe distances", 1, 1, 1, false, nvrhi::Format::RG16_FLOAT );
	notBaked.probeGrid = RB_CreateBakedBuffer( "No probe grid", 1, sizeof( idVec4 ), false );
	notBaked.parms = RB_CreateBakedBuffer( "No baked light", 1, sizeof( bakedParms_t ), false );
	notBaked.places = RB_CreateBakedBuffer( "No places in lightmaps", 1, sizeof( bakedPlace_t ), false );
}

/*
================
RB_ShutdownBakedLighting
================
*/
void RB_ShutdownBakedLighting() {
	job.reset();
	baked = bakedLighting_t();
	notBaked = bakedLighting_t();
}

/*
================
RB_AddBakedBindings

The same order as in RB_CreateObjects
================
*/
void RB_AddBakedBindings( nvrhi::BindingSetDesc &desc ) {
	const bakedLighting_t &from = baked.world != NULL ? baked : notBaked;
	desc.bindings.push_back( nvrhi::BindingSetItem::Texture_SRV( 14, from.lightmaps ) );
	desc.bindings.push_back( nvrhi::BindingSetItem::Texture_SRV( 15, from.directions ) );
	desc.bindings.push_back( nvrhi::BindingSetItem::Texture_SRV( 16, from.shadows ) );
	desc.bindings.push_back( nvrhi::BindingSetItem::StructuredBuffer_SRV( 17, from.probeGrid ) );
	desc.bindings.push_back( nvrhi::BindingSetItem::Texture_SRV( 18, from.probeDistances ) );
	desc.bindings.push_back( nvrhi::BindingSetItem::StructuredBuffer_SRV( 19, from.parms ) );
	desc.bindings.push_back( nvrhi::BindingSetItem::StructuredBuffer_SRV( 20, from.places ) );
}

/*
================
RB_FindBakedLight
================
*/
unsigned int RB_FindBakedLight( const drawSurf_t *surf ) {
	const idRenderEntityLocal *def = surf->space->entityDef;
	if ( baked.world == NULL || !r_bakedLighting.GetBool() || def == NULL || def->world != baked.world ) {
		return 0;
	}
	const bool isWorld = def->parms.hModel != NULL && def->parms.hModel->IsStaticWorldModel();
	return ( isWorld || def->bakedPlace != 0 ? BAKED_LIGHTMAP : BAKED_GRID ) | def->bakedPlace << BAKED_PLACE_SHIFT | ( r_bakedHighlights.GetBool() ? BAKED_HIGHLIGHTS : 0 ) | ( r_bakedReflections.GetBool() ? BAKED_REFLECTIONS : 0 );
}

/*
================
RB_FindBakedShadow
================
*/
int RB_FindBakedShadow( const viewLight_t *vLight ) {
	const idRenderLightLocal *light = vLight->lightDef;
	return R_BakedMobility( light ) == LIGHT_STATIONARY ? light->bakedShadowChannel + 1 : 0;
}

/*
================
RB_FindMovingShadows
================
*/
void RB_FindMovingShadows( const viewDef_t *viewDef ) {
	movingCasters.clear();
	std::vector<movingCaster_t> all;
	for ( const viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		if ( RB_FindBakedShadow( vLight ) == 0 ) {
			continue;
		}
		if ( movingCasters.empty() ) {
			for ( const idBounds &bounds : baked.notStatic ) {
				all.push_back( { bounds.GetCenter(), bounds.GetRadius( bounds.GetCenter() ) } );
			}
			for ( int i = 0; i < viewDef->renderWorld->entityDefs.Num(); i++ ) {
				const idRenderEntityLocal *def = viewDef->renderWorld->entityDefs[i];
				if ( def == NULL || def->parms.isStatic || def->parms.noShadow || def->parms.weaponDepthHack || def->parms.hModel == NULL || def->referenceBounds.IsCleared()
						|| ( def->parms.suppressShadowInViewID != 0 && def->parms.suppressShadowInViewID == viewDef->renderView.viewID ) ) {
					continue;
				}
				const idVec3 center = def->parms.origin + def->referenceBounds.GetCenter() * def->parms.axis;
				all.push_back( { center, def->referenceBounds.GetRadius( def->referenceBounds.GetCenter() ) } );
			}
		}
		std::vector<movingCaster_t> &casters = movingCasters[vLight];
		const float reach = vLight->parms.radius + vLight->lightDef->halfWidth.Length() + vLight->lightDef->halfHeight.Length();
		for ( const movingCaster_t &caster : all ) {
			if ( ( caster.center - vLight->globalLightOrigin ).LengthSqr() < Square( reach + caster.radius ) ) {
				casters.push_back( caster );
			}
		}
	}
}

/*
================
RB_InitBakedShadowParms
================
*/
void RB_InitBakedShadowParms( const viewLight_t *vLight, lightParms_t &parms ) {
	const auto found = movingCasters.find( vLight );
	if ( found == movingCasters.end() ) {
		return;
	}
	parms.shadowChannel = RB_FindBakedShadow( vLight );
	parms.firstMovingCaster = (unsigned int)rb->movingCasters.size();
	parms.numMovingCasters = (unsigned int)found->second.size();
	for ( const movingCaster_t &caster : found->second ) {
		rb->movingCasters.push_back( idVec4( caster.center.x, caster.center.y, caster.center.z, caster.radius ) );
	}
}

/*
================
RB_HasBakedShadow

Everything is a ball here: something between two of them can only be in the volume that they span, which gets wider from
the one to the other
================
*/
bool RB_HasBakedShadow( const viewLight_t *vLight, const drawSurf_t *surf ) {
	const auto found = movingCasters.find( vLight );
	if ( found == movingCasters.end() || surf->geo == NULL || !( RB_FindBakedLight( surf ) & BAKED_LIGHTMAP ) ) {
		return false;
	}
	const idBounds &bounds = surf->geo->bounds;
	const idVec3 start = vLight->globalLightOrigin;
	const float startRadius = Max( vLight->lightDef->halfWidth.Length() + vLight->lightDef->halfHeight.Length(), vLight->parms.sourceRadius );
	const idVec3 toSurface = bounds.GetCenter() - start;
	const float radius = bounds.GetRadius( bounds.GetCenter() );
	const float lengthSquared = Max( toSurface.LengthSqr(), 0.01f );

	for ( const movingCaster_t &caster : found->second ) {
		const float place = idMath::ClampFloat( 0.0f, 1.0f, ( caster.center - start ) * toSurface / lengthSquared );
		const float reach = caster.radius / idMath::Sqrt( lengthSquared );
		const float width = startRadius + ( radius - startRadius ) * idMath::ClampFloat( 0.0f, 1.0f, place + ( radius > startRadius ? reach : -reach ) );
		if ( ( caster.center - start - toSurface * place ).LengthSqr() < Square( caster.radius + width ) ) {
			return false;
		}
	}
	return true;
}

/*
===============================================================================

	Baking

===============================================================================
*/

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
RB_AddBakeStep
================
*/
static void RB_AddBakeStep( bakeShader_t shader, size_t total, unsigned int light = 0, unsigned int numRays = 0, unsigned int totalRays = 0 ) {
	if ( total > 0 ) {
		job->steps.push_back( { shader, (int)total, light, numRays, totalRays } );
	}
}

/*
================
RB_StartBake
================
*/
static bool RB_StartBake( int numRays, std::string &error ) {
	const idLightmapScene &scene = job->scene;
	const size_t numTexels = scene.texels.size();

	for ( size_t i = 0; i < scene.lights.size(); i++ ) {
		const idRenderLightLocal *light = scene.lights[i];
		const renderLight_t &parms = light->parms;
		if ( parms.type == LIGHT_VOLUME ) {
			continue;			// see idLightmapScene::sky
		}
		bakeLight_t to;
		memset( (void *)&to, 0, sizeof( to ) );
		to.origin = light->globalLightOrigin;
		to.type = parms.type;
		to.direction = parms.axis[0];
		to.inverseRadius = 1.0f / Max( parms.radius, 1.0f );
		to.halfWidth = light->halfWidth;
		to.halfHeight = light->halfHeight;
		to.sourceRadius = parms.sourceRadius;
		to.castsShadows = !parms.noShadows;
		to.color = R_FindLampColor( light );
		to.channel = light->bakedShadowChannel + 1;
		to.isStatic = scene.mobilities[i] == LIGHT_STATIC;
		if ( parms.type == LIGHT_DIRECTIONAL ) {
			to.sourceRadius = SUN_RADIUS;
		}
		if ( parms.type == LIGHT_SPOT ) {
			const float outer = cos( DEG2RAD( parms.outerAngle ) );
			to.coneScale = 1.0f / Max( (float)cos( DEG2RAD( parms.innerAngle ) ) - outer, 0.001f );
			to.coneOffset = -outer * to.coneScale;
		}
		job->lights.push_back( to );
	}

	// the probe grid is in the whole level for now
	bakeParms_t &parms = job->parms;
	memset( (void *)&parms, 0, sizeof( parms ) );
	const idVec3 size = scene.bounds[1] - scene.bounds[0];
	int gridSize[3];
	parms.gridSpacing = GRID_SPACING;
	while ( true ) {
		for ( int i = 0; i < 3; i++ ) {
			gridSize[i] = Max( (int)idMath::Ceil( size[i] / parms.gridSpacing ), 1 );
		}
		if ( (double)gridSize[0] * gridSize[1] * gridSize[2] <= MAX_GRID_PROBES ) {
			break;
		}
		parms.gridSpacing *= 1.25f;
	}
	job->numProbes = gridSize[0] * gridSize[1] * gridSize[2];
	for ( int i = 0; i < 3; i++ ) {
		parms.gridOrigin[i] = scene.bounds.GetCenter()[i] - ( gridSize[i] - 1 ) * 0.5f * parms.gridSpacing;
	}
	parms.gridSizeX = gridSize[0];
	parms.gridSizeY = gridSize[1];
	parms.numLights = (unsigned int)job->lights.size();
	parms.sky = scene.sky;
	parms.pageSize = scene.pageSize;
	parms.numPages = scene.numPages;
	parms.probesPerRow = (unsigned int)idMath::Ceil( idMath::Sqrt( (float)job->numProbes ) );
	const int numRows = ( job->numProbes + parms.probesPerRow - 1 ) / parms.probesPerRow;

	bakedLighting_t &result = job->result;
	result.world = scene.world;
	result.notStatic = scene.notStatic;
	result.lightmaps = RB_CreateBakedImage( "Lightmaps", scene.pageSize, scene.pageSize, scene.numPages, true, nvrhi::Format::RGBA16_FLOAT );
	result.directions = RB_CreateBakedImage( "Lightmap directions", scene.pageSize, scene.pageSize, scene.numPages * 3, true, nvrhi::Format::RGBA8_UNORM );
	result.shadows = RB_CreateBakedImage( "Lightmap shadows", scene.pageSize, scene.pageSize, scene.numPages, true, nvrhi::Format::RGBA8_UNORM );
	result.probeDistances = RB_CreateBakedImage( "Probe distances", parms.probesPerRow * DISTANCE_TILE, numRows * DISTANCE_TILE, 1, false, nvrhi::Format::RG16_FLOAT );
	result.probeGrid = RB_CreateBakedBuffer( "Probe grid", (size_t)job->numProbes * PROBE_SIZE, sizeof( idVec4 ), true );
	result.parms = RB_CreateBakedBuffer( "Baked light", 1, sizeof( bakedParms_t ), false );
	result.places = RB_CreateBakedBuffer( "Places in lightmaps", scene.places.size(), sizeof( bakedPlace_t ), false );

	std::vector<unsigned int> numbers( (size_t)scene.pageSize * scene.pageSize * scene.numPages );
	for ( size_t i = 0; i < numTexels; i++ ) {
		const bakeTexel_t &texel = scene.texels[i];
		numbers[( ( texel.page - 1 ) * (size_t)scene.pageSize + ( texel.coord >> 16 ) ) * scene.pageSize + ( texel.coord & 0xFFFF )] = (unsigned int)i + 1;
	}

	bakedParms_t drawing;
	memset( (void *)&drawing, 0, sizeof( drawing ) );
	drawing.gridOrigin = parms.gridOrigin;
	drawing.gridSpacing = parms.gridSpacing;
	for ( int i = 0; i < 3; i++ ) {
		drawing.gridSize[i] = gridSize[i];
	}
	drawing.probesPerRow = parms.probesPerRow;
	drawing.pageSize = (float)scene.pageSize;
	drawing.numPages = scene.numPages;

	job->commandList = rb->device->createCommandList();
	nvrhi::ICommandList *commandList = job->commandList;
	commandList->open();
	const auto Upload = [commandList]( const char *name, const void *data, size_t num, size_t stride ) {
		const nvrhi::BufferHandle buffer = RB_CreateBakedBuffer( name, num, stride, false );
		if ( num > 0 ) {
			commandList->writeBuffer( buffer, data, num * stride );
		}
		job->buffers.push_back( buffer );
		return buffer.Get();
	};
	const auto Create = []( const char *name, size_t num, size_t stride ) {
		job->buffers.push_back( RB_CreateBakedBuffer( name, num, stride, true ) );
		return job->buffers.back().Get();
	};
	nvrhi::BindingSetDesc desc;
	desc.bindings = {
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 0, Upload( "Bake nodes", scene.nodes.data(), scene.nodes.size(), sizeof( bakeNode_t ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 1, Upload( "Bake triangles", scene.triangles.data(), scene.triangles.size(), sizeof( bakeTriangle_t ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 2, Upload( "Bake texels", scene.texels.data(), numTexels, sizeof( bakeTexel_t ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 3, Upload( "Bake lights", job->lights.data(), job->lights.size(), sizeof( bakeLight_t ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 4, Upload( "Bake texel numbers", numbers.data(), numbers.size(), sizeof( unsigned int ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 0, Create( "Bake positions", numTexels, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 1, Create( "Bake direct light", numTexels, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 2, Create( "Bake gathered light", numTexels, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 3, Create( "Bake directions", numTexels * 3, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 4, Create( "Bake finished light", numTexels, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 5, Create( "Bake shadows", numTexels, sizeof( unsigned int ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 6, Create( "Bake probe rays", (size_t)job->numProbes * NUM_PROBE_RAYS, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 7, result.probeGrid ),
		nvrhi::BindingSetItem::Texture_UAV( 8, result.probeDistances ),
		nvrhi::BindingSetItem::Texture_UAV( 9, result.lightmaps ),
		nvrhi::BindingSetItem::Texture_UAV( 10, result.directions ),
		nvrhi::BindingSetItem::Texture_UAV( 11, result.shadows ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 12, Create( "Bake static light", numTexels, sizeof( idVec4 ) ) ),
		nvrhi::BindingSetItem::PushConstants( 0, sizeof( bakeParms_t ) ),
	};
	commandList->writeBuffer( result.parms, &drawing, sizeof( drawing ) );
	commandList->writeBuffer( result.places, scene.places.data(), scene.places.size() * sizeof( bakedPlace_t ) );
	for ( nvrhi::ITexture *texture : { result.lightmaps.Get(), result.directions.Get(), result.shadows.Get() } ) {
		commandList->clearTextureFloat( texture, nvrhi::AllSubresources, nvrhi::Color( 0.0f ) );
	}
	commandList->close();
	rb->graphics->Execute( commandList );

	nvrhi::BindingLayoutDesc layoutDesc;
	layoutDesc.visibility = nvrhi::ShaderType::Compute;
	layoutDesc.registerSpaceIsDescriptorSet = true;
	for ( const nvrhi::BindingSetItem &item : desc.bindings ) {
		nvrhi::BindingLayoutItem layoutItem = {};
		layoutItem.slot = item.slot;
		layoutItem.type = item.type;
		layoutItem.size = item.type == nvrhi::ResourceType::PushConstants ? (uint16_t)sizeof( bakeParms_t ) : 1;
		layoutDesc.bindings.push_back( layoutItem );
	}
	job->layout = rb->device->createBindingLayout( layoutDesc );
	job->bindings = rb->device->createBindingSet( desc, job->layout );

	for ( int i = 0; i < NUM_BAKE_SHADERS; i++ ) {
		std::vector<uint8_t> code;
		if ( !shaderCompiler.Compile( "lightmapbake", bakeShaders[i].name, code, error ) ) {
			return false;
		}
		const nvrhi::ShaderHandle shader = rb->device->createShader(
			nvrhi::ShaderDesc().setShaderType( nvrhi::ShaderType::Compute ).setEntryName( bakeShaders[i].name ).setDebugName( bakeShaders[i].name ), code.data(), code.size() );
		if ( shader ) {
			job->pipelines[i] = rb->device->createComputePipeline( nvrhi::ComputePipelineDesc().setComputeShader( shader ).addBindingLayout( job->layout ) );
		}
		if ( !job->pipelines[i] ) {
			error = va( "The graphics driver can't use %s in shaders/lightmapbake.slang", bakeShaders[i].name );
			return false;
		}
		job->batches[i] = bakeShaders[i].firstBatch;
	}
	shaderCompiler.WriteCache();

	RB_AddBakeStep( BAKE_PREPARE, numTexels );
	for ( size_t i = 0; i < job->lights.size(); i++ ) {
		RB_AddBakeStep( BAKE_LIGHT, numTexels, (unsigned int)i );
	}
	RB_AddBakeStep( BAKE_FINISH_ROUND, numTexels );
	for ( int bounce = 0; bounce < NUM_BOUNCES; bounce++ ) {
		// only the last round is seen directly
		const bool isLast = bounce == NUM_BOUNCES - 1;
		const int rays = isLast ? numRays : Max( numRays / 8, RAYS_AT_ONCE );
		RB_AddBakeStep( BAKE_CLEAR, numTexels );
		for ( int first = 0; first < rays; first += RAYS_AT_ONCE ) {
			RB_AddBakeStep( BAKE_GATHER, numTexels, first, Min( rays - first, RAYS_AT_ONCE ), isLast ? rays : 0 );
		}
		RB_AddBakeStep( BAKE_FINISH_ROUND, numTexels );
	}
	RB_AddBakeStep( BAKE_WRITE, numTexels );
	RB_AddBakeStep( BAKE_TRACE_PROBES, (size_t)job->numProbes * NUM_PROBE_RAYS );
	RB_AddBakeStep( BAKE_LIGHT_PROBES, job->numProbes );
	RB_AddBakeStep( BAKE_PROBE_DISTANCES, (size_t)job->numProbes * DISTANCE_TILE * DISTANCE_TILE );
	return true;
}

/*
================
RB_DoBakeBatch
================
*/
static void RB_DoBakeBatch() {
	const bakeStep_t &step = job->steps[job->step];
	const int groupSize = bakeShaders[step.shader].groupSize;
	int &batch = job->batches[step.shader];
	const int count = Min( step.total - job->done, Min( batch, MAX_GROUPS * groupSize ) );
	const double start = Sys_MillisecondsPrecise();

	bakeParms_t parms = job->parms;
	parms.first = job->done;
	parms.count = count;
	parms.light = step.light;
	parms.numRays = step.numRays;
	parms.totalRays = step.totalRays;

	nvrhi::ICommandList *commandList = job->commandList;
	commandList->open();
	nvrhi::ComputeState state;
	state.pipeline = job->pipelines[step.shader];
	state.bindings = { job->bindings };
	commandList->setComputeState( state );
	commandList->setPushConstants( &parms, sizeof( parms ) );
	commandList->dispatch( ( count + groupSize - 1 ) / groupSize );
	commandList->close();
	rb->graphics->Execute( commandList );
	rb->graphics->WaitForIdle();

	const double msec = Sys_MillisecondsPrecise() - start;
	if ( count == batch || msec > BATCH_MSEC ) {
		const double scale = idMath::ClampFloat( 0.25f, 2.0f, (float)( BATCH_MSEC / Max( msec, 0.1 ) ) );
		batch = Max( (int)Min( count * scale, 1.0e9 ) / groupSize, 1 ) * groupSize;
	}
	job->done += count;
	if ( job->done >= step.total ) {
		job->step++;
		job->done = 0;
	}
	job->bakeMsec += msec;
}

/*
================
RB_FinishBake
================
*/
static void RB_FinishBake() {
	const idLightmapScene &scene = job->scene;
	const double lightmapBytes = (double)scene.pageSize * scene.pageSize * scene.numPages * ( 8 + 3 * 4 + 4 );
	const nvrhi::TextureDesc &distances = job->result.probeDistances->getDesc();
	const double probeBytes = (double)job->numProbes * PROBE_SIZE * sizeof( idVec4 ) + (double)distances.width * distances.height * 4;

	baked = job->result;
	for ( size_t i = 0; i < scene.lights.size(); i++ ) {
		if ( scene.world->lightDefs.FindIndex( scene.lights[i] ) != -1 ) {		// it can be gone by now
			scene.lights[i]->bakedAs = scene.mobilities[i];
		}
	}
	lastBake = va( "%.1f s for %d lights, %d lightmaps of %d x %d with %d used texels of %g units (%.1f MB), %d probes (%.1f MB), %d triangles",
				job->bakeMsec * 0.001, (int)job->lights.size(), scene.numPages, scene.pageSize, scene.pageSize, (int)scene.texels.size(), scene.texelSize, lightmapBytes / ( 1024 * 1024 ),
				job->numProbes, probeBytes / ( 1024 * 1024 ), (int)scene.triangles.size() );
	common->Printf( "Baked: %s\n", lastBake.c_str() );
	job.reset();
	rb->parmsBindings = nullptr;
	probeGeneration++;
}

/*
================
RB_UpdateBake

After each frame
================
*/
void RB_UpdateBake() {
	static bool wasUsed = false;
	if ( baked.world != NULL && wasUsed != r_bakedLighting.GetBool() ) {
		probeGeneration++;			// reflections of lamps are only in the probes if the lamps are baked
	}
	wasUsed = r_bakedLighting.GetBool();
	if ( !job ) {
		return;
	}
	const double start = Sys_MillisecondsPrecise();
	rb->graphics->Guard( [start]() {
		while ( job->step < job->steps.size() && !rb->graphics->HasFailed() && Sys_MillisecondsPrecise() - start < FRAME_MSEC ) {
			RB_DoBakeBatch();
		}
	} );
	if ( rb->graphics->HasFailed() ) {
		return;
	}
	if ( job->step >= job->steps.size() ) {
		RB_FinishBake();
	} else if ( Sys_Milliseconds() - job->lastMessage > 5000 ) {
		job->lastMessage = Sys_Milliseconds();
		common->Printf( "Baking, %d%%\n", (int)( job->step * 100 / job->steps.size() ) );
	}
}

/*
================
idRenderBackend::BakeLighting
================
*/
void idRenderBackend::BakeLighting( idRenderWorldLocal *world, float texelSize, int numRays, int pageSize, lightMobility_t mobility ) {
	if ( rb == NULL || rb->graphics->HasFailed() ) {
		return;
	}
	FreeBakedLighting( baked.world );
	job.reset( new bakeJob_t );
	job->lastMessage = Sys_Milliseconds();
	const double start = Sys_MillisecondsPrecise();
	job->scene.Build( world, texelSize, pageSize, mobility );
	job->layoutMsec = Sys_MillisecondsPrecise() - start;
	if ( job->scene.texels.empty() || job->scene.nodes.empty() ) {
		common->Printf( "The level has nothing static\n" );
		job.reset();
		return;
	}

	std::string error;
	bool started = false;
	rb->graphics->Guard( [&]() { started = RB_StartBake( numRays, error ); } );
	if ( started ) {
		common->Printf( "Baking %d texels on %d lightmaps. The layout took %.0f ms, %.0f of it to unwrap models\n", (int)job->scene.texels.size(), job->scene.numPages, job->layoutMsec, job->scene.unwrapMsec );
	}
	if ( !started ) {
		common->Warning( "Can't bake the light: %s", error.c_str() );
		job.reset();
	}
}

/*
================
idRenderBackend::FreeBakedLighting
================
*/
void idRenderBackend::FreeBakedLighting( const idRenderWorldLocal *world ) {
	if ( world == NULL ) {
		return;
	}
	if ( job && job->scene.world == world ) {
		job.reset();
	}
	if ( baked.world != world ) {
		return;
	}
	for ( int i = 0; i < world->lightDefs.Num(); i++ ) {
		if ( world->lightDefs[i] != NULL ) {
			world->lightDefs[i]->bakedAs = LIGHT_MOVABLE;
		}
	}
	for ( int i = 0; i < world->entityDefs.Num(); i++ ) {
		if ( world->entityDefs[i] != NULL ) {
			world->entityDefs[i]->bakedPlace = 0;
		}
	}
	baked = bakedLighting_t();		// NVRHI keeps what a frame still uses
	if ( rb != NULL ) {
		rb->parmsBindings = nullptr;
	}
	probeGeneration++;
}

/*
================
idRenderBackend::GetBakedWorld
================
*/
const idRenderWorldLocal *idRenderBackend::GetBakedWorld() const {
	return baked.world;
}

/*
===============================================================================

	Test

	Measures the same view with live lights, and then bakes and measures them as stationary and as static ones

===============================================================================
*/

static const struct {
	const char *				name;
	lightMobility_t				mobility;			// of all lights that aren't movable
} testSteps[] = {
	{ "all lights live", LIGHT_MOVABLE },
	{ "stationary lights", LIGHT_STATIONARY },
	{ "static lights", LIGHT_STATIC },
};
static const int NUM_TEST_STEPS = sizeof( testSteps ) / sizeof( testSteps[0] );
static const int NUM_TEST_CVARS = 3;
static const char * const		testCvars[NUM_TEST_CVARS] = { "r_bakedLighting", "r_swapInterval", "com_showProfiler" };

struct testResult_t {
	double						lights;
	double						softShadows;
	double						ambient;
	double						all;
	int							numFrames;
};

static enum { TEST_OFF, TEST_PREVIEW, TEST_BAKE, TEST_MEASURE } testState = TEST_OFF;
static float					testTexelSize;
static int						testRays;
static testResult_t				testResults[NUM_TEST_STEPS];
static int						testStep;
static int						testFrame;
static int						testFrames;
static int						testSkippedFrames;		// until the graphics card has settled and the probes are captured
static idStr					testName;
static idStr					testNext;				// a file with commands to run afterwards
static idStr					testBakes;
static idStr					testOldCvars[NUM_TEST_CVARS];

/*
================
R_TestBakedLighting_f
================
*/
static void R_TestBakedLighting_f( const idCmdArgs &args ) {
	if ( rb == NULL || testState != TEST_OFF || tr.primaryWorld == NULL ) {
		return;
	}
	testName = args.Argc() > 1 ? args.Argv( 1 ) : "here";
	testNext = args.Argc() > 2 ? args.Argv( 2 ) : "";
	testFrames = args.Argc() > 3 ? Max( atoi( args.Argv( 3 ) ), 1 ) : 100;
	testSkippedFrames = Max( testFrames / 2, 30 );
	testTexelSize = args.Argc() > 4 ? Max( (float)atof( args.Argv( 4 ) ), 0.5f ) : 2.0f;
	testRays = args.Argc() > 5 ? Max( atoi( args.Argv( 5 ) ), 16 ) : 1024;
	testBakes = "";
	memset( testResults, 0, sizeof( testResults ) );
	for ( int i = 0; i < NUM_TEST_CVARS; i++ ) {
		testOldCvars[i] = cvarSystem->GetCVarString( testCvars[i] );
	}
	common->Printf( "Baking and measuring, please don't move\n" );
	cvarSystem->SetCVarInteger( "r_swapInterval", 0 );
	cvarSystem->SetCVarInteger( "com_showProfiler", 1 );
	r_bakedLighting.SetBool( false );
	testStep = 0;
	testFrame = 0;
	testState = TEST_MEASURE;
}

/*
================
RB_InitBakedLighting
================
*/
void RB_InitBakedLighting() {
	cmdSystem->AddCommand( "testBakedLighting", R_TestBakedLighting_f, CMD_FL_RENDERER, "bakes the light of the level and measures how long this view takes with and without it. testBakedLighting [name] [.cfg to run afterwards] [frames] [size of a texel] [rays]" );
}

/*
================
RB_UpdateBakedLightingTest

A part of a frame that the graphics card has finished
================
*/
void RB_UpdateBakedLightingTest( const char *pass, double milliseconds ) {
	if ( testState != TEST_MEASURE || testFrame < testSkippedFrames ) {
		return;
	}
	testResult_t &result = testResults[testStep];
	result.all += milliseconds;
	if ( idStr::Cmp( pass, "Lights and their shadows" ) == 0 ) {
		result.lights += milliseconds;
	} else if ( idStr::Cmp( pass, "Half size soft shadows" ) == 0 ) {
		result.softShadows += milliseconds;
	} else if ( idStr::Cmp( pass, "Glowing and transparent" ) == 0 ) {
		result.ambient += milliseconds;
	}
}

/*
================
RB_FinishBakedLightingTestFrame
================
*/
void RB_FinishBakedLightingTestFrame() {
	if ( testState != TEST_MEASURE ) {
		return;
	}
	if ( testFrame >= testSkippedFrames ) {
		testResults[testStep].numFrames++;
	}
	if ( ++testFrame < testSkippedFrames + testFrames ) {
		return;
	}
	testFrame = 0;
	if ( ++testStep < NUM_TEST_STEPS ) {
		// the first one is also baked as a preview, to see how long that takes
		testState = testStep == 1 ? TEST_PREVIEW : TEST_BAKE;
		r_bakedLighting.SetBool( true );
		renderBackend.BakeLighting( tr.primaryWorld, testStep == 1 ? 4.0f : testTexelSize, testStep == 1 ? 128 : testRays, 1024, testSteps[testStep].mobility );
		return;
	}

	testState = TEST_OFF;
	for ( int i = 0; i < NUM_TEST_CVARS; i++ ) {
		cvarSystem->SetCVarString( testCvars[i], testOldCvars[i] );
	}
	idStr text = va( "%s, %d x %d, %s\n", testName.c_str(), glConfig.vidWidth, glConfig.vidHeight, rb->graphics->GetName().c_str() );
	text += testBakes;
	text += va( "%-28s%10s%14s%10s%10s\n", "milliseconds", "lights", "soft shadows", "ambient", "all" );
	for ( int i = 0; i < NUM_TEST_STEPS; i++ ) {
		const testResult_t &result = testResults[i];
		const double scale = 1.0 / Max( result.numFrames, 1 );
		text += va( "%-28s%10.2f%14.2f%10.2f%10.2f\n", testSteps[i].name, result.lights * scale, result.softShadows * scale, result.ambient * scale, result.all * scale );
	}
	common->Printf( "%s", text.c_str() );
	idFile *file = fileSystem->OpenFileAppend( "baked-lighting-test.txt", false, "fs_savepath" );
	if ( file != NULL ) {
		file->Write( text.c_str(), text.Length() );
		file->Write( "\n", 1 );
		common->Printf( "Also in %s\n", file->GetFullPath() );
		fileSystem->CloseFile( file );
	}
	if ( testNext.Length() > 0 ) {
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "exec \"%s\"\n", testNext.c_str() ) );
	}
}

/*
================
RB_ContinueBakedLightingTest

After each frame, for the time until something can be measured
================
*/
void RB_ContinueBakedLightingTest() {
	if ( ( testState != TEST_PREVIEW && testState != TEST_BAKE ) || job ) {
		return;
	}
	if ( baked.world == NULL ) {
		testState = TEST_OFF;		// there was an error
		for ( int i = 0; i < NUM_TEST_CVARS; i++ ) {
			cvarSystem->SetCVarString( testCvars[i], testOldCvars[i] );
		}
		return;
	}
	if ( testState == TEST_PREVIEW ) {
		testBakes += va( "preview:    %s\n", lastBake.c_str() );
		testState = TEST_BAKE;
		renderBackend.BakeLighting( tr.primaryWorld, testTexelSize, testRays, 1024, testSteps[testStep].mobility );
		return;
	}
	testBakes += va( "%-12s%s\n", testStep == 1 ? "stationary:" : "static:", lastBake.c_str() );
	testState = TEST_MEASURE;
	testFrame = 0;
}
