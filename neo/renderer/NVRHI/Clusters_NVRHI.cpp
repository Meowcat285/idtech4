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

	Clustered lighting

	Without it, a surface is drawn again for each light that reaches it, and each time its images are read and its
	normals and roughness calculated again. Here, the space in front of the viewer is divided into boxes, and each of
	them gets a list of the lights that can reach it. A surface is then drawn once, and its shader goes through the
	list of the box that the pixel is in. See FindCluster in light.slang.

	Shadow maps are in the same images for all lights anyway. The textures of lights are copied to one image with
	a layer for each of them.

	This is a prototype. Only materials with a model use it. The others, and those with a spectrum, still need
	a draw call for each light.

===============================================================================
*/

static idCVar r_clusteredLighting( "r_clusteredLighting", "1", CVAR_RENDERER | CVAR_BOOL, "draws a surface once for all lights, instead of once for each light" );
static idCVar r_lightingTest( "r_lightingTest", "0", CVAR_RENDERER | CVAR_INTEGER, "for measuring. 1 = only what is done before the light itself, 2 = brightness by how often a pixel was calculated, 3 = by how many lights it went through", 0, 3 );

static idCVar r_lightEarlyOut( "r_lightEarlyOut", "0", CVAR_RENDERER | CVAR_BOOL, "without clustered lighting, stops early for pixels that a light can't reach" );

static const int NUM_TILES_X = 32;
static const int NUM_TILES_Y = 18;
static const int NUM_SLICES = 24;
static const int NUM_CLUSTERS = NUM_TILES_X * NUM_TILES_Y * NUM_SLICES;
static const int MAX_CLUSTER_LIGHTS = 255;
static const float FIRST_SLICE = 32.0f;			// where the first one ends
static const float MIN_LAST_SLICE = 512.0f;
static const float MAX_LAST_SLICE = 8192.0f;

static const int LIGHT_IMAGE_SIZE = 512;
static const int LIGHT_IMAGE_LEVELS = 10;
static const int MAX_LIGHT_IMAGES = 16;

struct lightImage_t {
	const idImage *				image = NULL;
	nvrhi::TextureHandle		texture;			// that it was copied from
	int							frameUsed = -1;
};
static lightImage_t				lightImages[MAX_LIGHT_IMAGES];

// a light in the space of the viewer: X is to the right, Y up and Z away from the viewer
struct clusterLight_t {
	int							type;
	unsigned int				number;				// in renderBackendState_t::lightParms
	idVec3						origin;
	idVec3						direction;
	float						radius;
	float						coneCos;
	float						coneSin;
	idVec3						boxCenter;			// for a volume
	idVec3						boxAxis[3];
	idVec3						boxExtents;
	int							firstTile[2];
	int							lastTile[2];
	float						nearest;
	float						farthest;
};

static int						currentGrid = -1;
static double					clusterMsec = 0.0;	// for the lighting test

/*
===============================================================================

	Images of lights

===============================================================================
*/

/*
================
RB_CreateLightImages
================
*/
void RB_CreateLightImages() {
	nvrhi::TextureDesc desc;
	desc.dimension = nvrhi::TextureDimension::Texture2DArray;
	desc.format = nvrhi::Format::SRGBA8_UNORM;
	desc.isRenderTarget = true;
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	desc.width = desc.height = LIGHT_IMAGE_SIZE;
	desc.mipLevels = LIGHT_IMAGE_LEVELS;
	desc.arraySize = MAX_LIGHT_IMAGES;
	desc.debugName = "Images of the lights";
	rb->lightImages = rb->device->createTexture( desc );
	desc.width = desc.height = desc.mipLevels = desc.arraySize = 1;
	desc.debugName = "No images of lights";
	rb->noLightImages = rb->device->createTexture( desc );
	rb->lightImageSampler = rb->device->createSampler( nvrhi::SamplerDesc().setAllFilters( true ).setMaxAnisotropy( 8.0f ).setAllAddressModes( nvrhi::SamplerAddressMode::Clamp ) );
	for ( lightImage_t &image : lightImages ) {
		image = lightImage_t();
	}
}

/*
================
RB_ShutdownClusters
================
*/
void RB_ShutdownClusters() {
	for ( lightImage_t &image : lightImages ) {
		image = lightImage_t();
	}
	currentGrid = -1;
}

/*
================
RB_FindLightImage

Copies it if that hasn't happened yet
================
*/
int RB_FindLightImage( idImage *image ) {
	if ( image == NULL || image == globalImages->whiteImage ) {
		return 0;
	}
	backendImage_t *source = RB_FindImage( image );
	if ( source == NULL || source->isCube ) {
		return 0;
	}

	int layer = -1;
	for ( int i = 0; i < MAX_LIGHT_IMAGES; i++ ) {
		if ( lightImages[i].image == image && lightImages[i].texture == source->texture && !source->isTarget ) {
			lightImages[i].frameUsed = rb->frameNum;
			return i + 1;
		}
		if ( lightImages[i].frameUsed != rb->frameNum && ( layer == -1 || lightImages[i].frameUsed < lightImages[layer].frameUsed ) ) {
			layer = i;
		}
	}
	if ( layer == -1 ) {
		return 0;			// more than there is space for in one frame
	}
	lightImages[layer].image = image;
	lightImages[layer].texture = source->texture;
	lightImages[layer].frameUsed = rb->frameNum;

	drawParms_t parms;
	RB_InitParms( parms );
	parms.opaque = 1;
	for ( int level = 0; level < LIGHT_IMAGE_LEVELS; level++ ) {
		const int size = LIGHT_IMAGE_SIZE >> level;
		drawCall_t draw;
		draw.toProbe = true;			// without the shadow maps, probes and images of lights
		draw.framebuffer = rb->device->createFramebuffer(
			nvrhi::FramebufferDesc().addColorAttachment( rb->lightImages, nvrhi::TextureSubresourceSet( level, 1, layer, 1 ) ) );
		draw.images = RB_GetImageBindings( *source );
		draw.viewport = nvrhi::Viewport( (float)size, (float)size );
		draw.scissor = nvrhi::Rect( size, size );
		RB_CopyRectangle( draw, parms, 0.0f, 0.0f, 1.0f, 1.0f );
	}
	return layer + 1;
}

/*
===============================================================================

	Lists of lights

===============================================================================
*/

/*
================
RB_UsesClusters
================
*/
bool RB_UsesClusters( const drawSurf_t *surf ) {
	const idMaterial *material = surf->material;
	if ( currentGrid == -1 || material->GetModel() == NULL || !material->GetModel()->isLit || !material->ReceivesLighting() || material->Spectrum() != 0 ) {
		return false;
	}
	return surf->space->entityDef == NULL || !surf->space->entityDef->parms.noDynamicInteractions;
}

/*
================
RB_ClusterGrid
================
*/
int RB_ClusterGrid() {
	return currentGrid;
}

/*
================
RB_LightingTestFlags
================
*/
unsigned int RB_LightingTestFlags() {
	// LIGHTING_TEST_SHIFT and LIGHTING_EARLY_OUT
	return r_lightingTest.GetInteger() << 2 | ( r_lightEarlyOut.GetBool() ? 16 : 0 );
}

/*
================
ToView
================
*/
static idVec3 ToView( const idMat3 &axis, const idVec3 &direction ) {
	return idVec3( -( axis[1] * direction ), axis[2] * direction, axis[0] * direction );
}

/*
================
RB_AddClusterLight

Adds the parameters for each stage of the light's material
================
*/
static void RB_AddClusterLight( const viewLight_t *vLight, const nvrhi::Viewport &view, std::vector<clusterLight_t> &lights ) {
	const renderLight_t &light = vLight->parms;
	const idMaterial *material = vLight->lightShader;
	const float *regs = vLight->shaderRegisters;
	const renderView_t &renderView = backEnd.viewDef->renderView;

	if ( material->IsFogLight() || material->IsBlendLight() || material->Spectrum() != 0 || vLight->scissorRect.IsEmpty() ) {
		return;
	}
	const nvrhi::Rect scissor = RB_ViewScissor( vLight->scissorRect );
	if ( scissor.minX >= scissor.maxX || scissor.minY >= scissor.maxY ) {
		return;
	}

	clusterLight_t to = {};
	to.type = light.type;
	const float tileWidth = ( view.maxX - view.minX ) / NUM_TILES_X;
	const float tileHeight = ( view.maxY - view.minY ) / NUM_TILES_Y;
	to.firstTile[0] = idMath::ClampInt( 0, NUM_TILES_X - 1, (int)( ( scissor.minX - view.minX ) / tileWidth ) );
	to.firstTile[1] = idMath::ClampInt( 0, NUM_TILES_Y - 1, (int)( ( scissor.minY - view.minY ) / tileHeight ) );
	to.lastTile[0] = idMath::ClampInt( 0, NUM_TILES_X - 1, (int)( ( scissor.maxX - 1 - view.minX ) / tileWidth ) );
	to.lastTile[1] = idMath::ClampInt( 0, NUM_TILES_Y - 1, (int)( ( scissor.maxY - 1 - view.minY ) / tileHeight ) );

	to.origin = ToView( renderView.viewaxis, vLight->globalLightOrigin - renderView.vieworg );
	to.direction = ToView( renderView.viewaxis, light.axis[0] );
	to.nearest = 0.0f;
	to.farthest = idMath::INFINITY;
	if ( light.type == LIGHT_VOLUME ) {
		const idBox &box = vLight->lightDef->box;
		to.boxCenter = ToView( renderView.viewaxis, box.GetCenter() - renderView.vieworg );
		to.boxExtents = box.GetExtents();
		float depth = 0.0f;
		for ( int i = 0; i < 3; i++ ) {
			to.boxAxis[i] = ToView( renderView.viewaxis, box.GetAxis()[i] );
			depth += idMath::Fabs( to.boxAxis[i].z ) * to.boxExtents[i];
		}
		to.nearest = to.boxCenter.z - depth;
		to.farthest = to.boxCenter.z + depth;
	} else if ( light.type != LIGHT_DIRECTIONAL ) {
		to.radius = Max( light.radius, 1.0f ) + vLight->lightDef->halfWidth.Length() + vLight->lightDef->halfHeight.Length();
		to.nearest = to.origin.z - to.radius;
		to.farthest = to.origin.z + to.radius;
		if ( light.type == LIGHT_SPOT ) {
			idMath::SinCos( DEG2RAD( light.outerAngle ), to.coneSin, to.coneCos );
		}
	}
	if ( to.farthest <= 0.0f ) {
		return;
	}

	lightParms_t parms;
	RB_InitLightParms( vLight, RB_FindShadowViews( vLight, false ), parms );
	const shadowViews_t localViews = RB_FindShadowViews( vLight, true );
	parms.firstLocalView = localViews.first;
	parms.numLocalViews = localViews.num;
	parms.softShadow = RB_FindSoftShadow( vLight );
	drawParms_t depth;
	RB_SetDepthParms( depth );
	parms.depthParms[0] = depth.modelMatrix[0][0];
	parms.depthParms[1] = depth.modelMatrix[0][1];
	if ( light.type == LIGHT_VOLUME ) {
		parms.falloffImage = RB_FindLightImage( vLight->falloffImage );
	}

	for ( int i = 0; i < material->GetNumStages(); i++ ) {
		const shaderStage_t *stage = material->GetStage( i );
		if ( !regs[stage->conditionRegister] ) {
			continue;
		}
		for ( int j = 0; j < 3; j++ ) {
			parms.color[j] = r_lightScale.GetFloat() * vLight->color[j] * R_LinearColor( regs[stage->color.registers[j]] );
		}
		if ( parms.color.x <= 0.0f && parms.color.y <= 0.0f && parms.color.z <= 0.0f ) {
			continue;
		}
		idPlane projection[4];
		for ( int j = 0; j < 4; j++ ) {
			projection[j] = vLight->lightProject[j];
		}
		if ( stage->texture.hasMatrix ) {
			RB_GetShaderTextureMatrix( regs, &stage->texture, backEnd.lightTextureMatrix );
			RB_BakeTextureMatrixIntoTexgen( projection, backEnd.lightTextureMatrix );
		}
		for ( int j = 0; j < 4; j++ ) {
			parms.projection[j] = projection[j].ToVec4();
		}
		const bool hasImage = light.type == LIGHT_SPOT || light.type == LIGHT_VOLUME || light.type == LIGHT_RECT;
		parms.image = hasImage ? RB_FindLightImage( stage->texture.image ) : 0;
		to.number = (unsigned int)rb->lightParms.size();
		rb->lightParms.push_back( parms );
		lights.push_back( to );
	}
}

/*
================
RB_LightReaches

If a light can reach something in this box, or in the sphere around it
================
*/
static bool RB_LightReaches( const clusterLight_t &light, const idVec3 &mins, const idVec3 &maxs, const idVec3 &center, float radius ) {
	if ( light.type == LIGHT_DIRECTIONAL ) {
		return true;
	}
	if ( light.type == LIGHT_VOLUME ) {
		const idVec3 offset = center - light.boxCenter;
		for ( int i = 0; i < 3; i++ ) {
			if ( idMath::Fabs( offset * light.boxAxis[i] ) > light.boxExtents[i] + radius ) {
				return false;
			}
		}
		return true;
	}

	float distance = 0.0f;
	for ( int i = 0; i < 3; i++ ) {
		const float outside = Max( Max( mins[i] - light.origin[i], light.origin[i] - maxs[i] ), 0.0f );
		distance += outside * outside;
	}
	if ( distance > light.radius * light.radius ) {
		return false;
	}
	const idVec3 offset = center - light.origin;
	const float along = offset * light.direction;
	if ( light.type == LIGHT_RECT ) {
		return along > -radius;
	}
	if ( light.type == LIGHT_SPOT ) {
		const float across = idMath::Sqrt( Max( offset.LengthSqr() - along * along, 0.0f ) );
		return light.coneCos * across - light.coneSin * along <= radius && along > -radius;
	}
	return true;
}

/*
================
RB_StartClusters
================
*/
void RB_StartClusters( const viewDef_t *viewDef ) {
	currentGrid = -1;
	if ( !r_clusteredLighting.GetBool() || r_skipInteractions.GetBool() ) {
		return;
	}
	const double start = Sys_MillisecondsPrecise();
	const nvrhi::Viewport view = RB_ViewViewport();
	static std::vector<clusterLight_t> lights;
	lights.clear();
	for ( const viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		RB_AddClusterLight( vLight, view, lights );
	}

	float lastSlice = MIN_LAST_SLICE;
	for ( const clusterLight_t &light : lights ) {
		if ( light.type != LIGHT_DIRECTIONAL ) {
			lastSlice = Max( lastSlice, light.farthest );
		}
	}
	lastSlice = Min( lastSlice, MAX_LAST_SLICE );

	clusterGrid_t grid;
	grid.viewOrigin = viewDef->renderView.vieworg;
	grid.viewForward = viewDef->renderView.viewaxis[0];
	grid.firstCluster = (unsigned int)rb->clusterLights.size();
	grid.size[0] = NUM_TILES_X;
	grid.size[1] = NUM_TILES_Y;
	grid.size[2] = NUM_SLICES;
	grid.tileScale[0] = NUM_TILES_X / ( view.maxX - view.minX );
	grid.tileScale[1] = NUM_TILES_Y / ( view.maxY - view.minY );
	grid.tileOffset[0] = -view.minX * grid.tileScale[0];
	grid.tileOffset[1] = -view.minY * grid.tileScale[1];
	grid.sliceScale = ( NUM_SLICES - 1 ) / log2f( lastSlice / FIRST_SLICE );
	grid.sliceOffset = 1.0f - log2f( FIRST_SLICE ) * grid.sliceScale;

	// where the sides of the tiles are at a distance of 1
	const float *projection = viewDef->projectionMatrix;
	float sidesX[NUM_TILES_X + 1];
	float sidesY[NUM_TILES_Y + 1];
	for ( int i = 0; i <= NUM_TILES_X; i++ ) {
		sidesX[i] = ( -1.0f + 2.0f * i / NUM_TILES_X + projection[8] ) / projection[0];
	}
	for ( int i = 0; i <= NUM_TILES_Y; i++ ) {
		sidesY[i] = ( 1.0f - 2.0f * i / NUM_TILES_Y + projection[9] ) / projection[5];
	}

	static std::vector<std::pair<unsigned short, unsigned int>> found;		// clusters and lights
	static std::vector<unsigned int> numLights;
	found.clear();
	numLights.assign( NUM_CLUSTERS, 0 );
	for ( int slice = 0; slice < NUM_SLICES; slice++ ) {
		// a little larger, because the shader can round in another way
		const float from = slice == 0 ? 0.0f : 0.999f * exp2f( ( slice - grid.sliceOffset ) / grid.sliceScale );
		const float to = slice == NUM_SLICES - 1 ? idMath::INFINITY : 1.001f * exp2f( ( slice + 1 - grid.sliceOffset ) / grid.sliceScale );
		for ( const clusterLight_t &light : lights ) {
			if ( light.farthest < from || light.nearest > to ) {
				continue;
			}
			// only the part that the light can reach
			const float nearest = Max( from, light.nearest );
			const float farthest = Min( to, light.farthest );
			for ( int y = light.firstTile[1]; y <= light.lastTile[1]; y++ ) {
				idVec3 mins, maxs;
				mins.z = nearest;
				maxs.z = farthest;
				mins.y = Min( sidesY[y + 1] * nearest, sidesY[y + 1] * farthest );
				maxs.y = Max( sidesY[y] * nearest, sidesY[y] * farthest );
				for ( int x = light.firstTile[0]; x <= light.lastTile[0]; x++ ) {
					const int cluster = ( slice * NUM_TILES_Y + y ) * NUM_TILES_X + x;
					if ( light.type != LIGHT_DIRECTIONAL ) {
						mins.x = Min( sidesX[x] * nearest, sidesX[x] * farthest );
						maxs.x = Max( sidesX[x + 1] * nearest, sidesX[x + 1] * farthest );
						if ( !RB_LightReaches( light, mins, maxs, ( mins + maxs ) * 0.5f, ( maxs - mins ).Length() * 0.5f ) ) {
							continue;
						}
					}
					if ( numLights[cluster] < MAX_CLUSTER_LIGHTS ) {
						numLights[cluster]++;
						found.emplace_back( (unsigned short)cluster, light.number );
					}
				}
			}
		}
	}

	rb->clusterLights.resize( grid.firstCluster + NUM_CLUSTERS + found.size() );
	unsigned int *out = rb->clusterLights.data() + grid.firstCluster;
	unsigned int next = NUM_CLUSTERS;
	for ( int i = 0; i < NUM_CLUSTERS; i++ ) {
		const unsigned int num = numLights[i];
		out[i] = next << 8 | num;
		numLights[i] = next;
		next += num;
	}
	for ( const auto &entry : found ) {
		out[numLights[entry.first]++] = entry.second;
	}

	currentGrid = (int)rb->clusterGrids.size();
	rb->clusterGrids.push_back( grid );
	clusterMsec += Sys_MillisecondsPrecise() - start;
}

/*
===============================================================================

	Lighting test

	Measures the same view in different ways, one after the other, and all of them twice

===============================================================================
*/

static const struct {
	const char *				name;
	bool						clustered;
	int							test;
	bool						shadows;
	bool						earlyOut;
} testSteps[] = {
	{ "one light at a time, surface only", false, 1, true, false },
	{ "one light at a time, no shadows", false, 0, false, false },
	{ "one light at a time", false, 0, true, false },
	{ "with early out, surface only", false, 1, true, true },
	{ "with early out, no shadows", false, 0, false, true },
	{ "with early out", false, 0, true, true },
	{ "clustered, surface only", true, 1, true, false },
	{ "clustered, no shadows", true, 0, false, false },
	{ "clustered", true, 0, true, false },
};
static const int NUM_TEST_STEPS = sizeof( testSteps ) / sizeof( testSteps[0] );
static const int NUM_TEST_ROUNDS = 2;
static const int NUM_TEST_CVARS = 6;

struct testResult_t {
	double						lights;
	double						softShadows;
	double						all;
	double						clusters;
	int							numFrames;
};
static testResult_t				testResults[NUM_TEST_STEPS];
static int						testStep = -1;		// -1 if there is no test
static int						testFrame;
static int						testFrames;
static int						testSkippedFrames;	// until the graphics card has settled
static idStr					testName;
static idStr					testNext;			// a file with commands to run afterwards
static idStr					testOldCvars[NUM_TEST_CVARS];
static const char * const		testCvars[NUM_TEST_CVARS] = { "r_clusteredLighting", "r_lightEarlyOut", "r_lightingTest", "r_shadows", "r_swapInterval", "com_showProfiler" };

/*
================
SetTestStep
================
*/
static void SetTestStep() {
	const auto &step = testSteps[testStep % NUM_TEST_STEPS];
	r_clusteredLighting.SetBool( step.clustered );
	r_lightingTest.SetInteger( step.test );
	r_shadows.SetBool( step.shadows );
	r_lightEarlyOut.SetBool( step.earlyOut );
	testFrame = 0;
	clusterMsec = 0.0;
}

/*
================
R_TestLighting_f
================
*/
static void R_TestLighting_f( const idCmdArgs &args ) {
	if ( rb == NULL || testStep != -1 ) {
		return;
	}
	testName = args.Argc() > 1 ? args.Argv( 1 ) : "here";
	testNext = args.Argc() > 2 ? args.Argv( 2 ) : "";
	testFrames = args.Argc() > 3 ? Max( atoi( args.Argv( 3 ) ), 1 ) : 100;
	testSkippedFrames = Max( testFrames / 3, 5 );
	for ( int i = 0; i < NUM_TEST_CVARS; i++ ) {
		testOldCvars[i] = cvarSystem->GetCVarString( testCvars[i] );
	}
	cvarSystem->SetCVarInteger( "r_swapInterval", 0 );
	cvarSystem->SetCVarInteger( "com_showProfiler", 1 );
	memset( testResults, 0, sizeof( testResults ) );
	testStep = 0;
	SetTestStep();
	common->Printf( "Measuring, please don't move\n" );
}

/*
================
RB_InitClusters
================
*/
void RB_InitClusters() {
	cmdSystem->AddCommand( "testLighting", R_TestLighting_f, CMD_FL_RENDERER, "measures how long the lights of this view take, with and without clustered lighting. testLighting [name] [.cfg to run afterwards] [frames]" );
}

/*
================
RB_UpdateLightingTest

A part of a frame that the graphics card has finished
================
*/
void RB_UpdateLightingTest( const char *pass, double milliseconds ) {
	if ( testStep == -1 || testFrame < testSkippedFrames ) {
		return;
	}
	testResult_t &result = testResults[testStep % NUM_TEST_STEPS];
	result.all += milliseconds;
	if ( idStr::Cmp( pass, "Lights and their shadows" ) == 0 ) {
		result.lights += milliseconds;
	} else if ( idStr::Cmp( pass, "Half size soft shadows" ) == 0 ) {
		result.softShadows += milliseconds;
	}
}

/*
================
RB_FinishLightingTestFrame
================
*/
void RB_FinishLightingTestFrame() {
	if ( testStep == -1 ) {
		return;
	}
	if ( testFrame >= testSkippedFrames ) {
		testResults[testStep % NUM_TEST_STEPS].numFrames++;
	}
	if ( ++testFrame < testSkippedFrames + testFrames ) {
		return;
	}
	testResults[testStep % NUM_TEST_STEPS].clusters += clusterMsec / testFrame;
	if ( ++testStep < NUM_TEST_STEPS * NUM_TEST_ROUNDS ) {
		SetTestStep();
		return;
	}

	testStep = -1;
	for ( int i = 0; i < NUM_TEST_CVARS; i++ ) {
		cvarSystem->SetCVarString( testCvars[i], testOldCvars[i] );
	}
	idStr text = va( "%s, %d x %d, %s\n%-36s%10s%14s%10s%10s\n", testName.c_str(), glConfig.vidWidth, glConfig.vidHeight, rb->graphics->GetName().c_str(),
						"milliseconds", "lights", "soft shadows", "all", "CPU lists" );
	for ( int i = 0; i < NUM_TEST_STEPS; i++ ) {
		const testResult_t &result = testResults[i];
		const double scale = 1.0 / Max( result.numFrames, 1 );
		text += va( "%-36s%10.2f%14.2f%10.2f%10.2f\n", testSteps[i].name, result.lights * scale, result.softShadows * scale, result.all * scale, result.clusters / NUM_TEST_ROUNDS );
	}
	common->Printf( "%s", text.c_str() );
	idFile *file = fileSystem->OpenFileAppend( "lighting-test.txt", false, "fs_savepath" );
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
