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


#ifndef __RENDERBACKEND_LOCAL_H__
#define __RENDERBACKEND_LOCAL_H__

// before the engine's headers, which define some of the standard library's names as macros
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include <nvrhi/utils.h>

#include "GraphicsDevice.h"
#include "ShaderCompiler.h"
#include "Watchdog.h"

#include "libs/imgui/imgui.h"
#include "sys/platform.h"
#include "sys/sys_imgui.h"
#include "renderer/tr_local.h"
#include "renderer/VertexCache.h"
#include "renderer/MaterialModel.h"
#include "framework/FrameProfiler.h"

#include "RenderBackend.h"

/*
===============================================================================

	What is drawn in a frame is first collected on the CPU. Then its images, vertexes and parameters
	are uploaded together, and the draw calls are recorded in one go. The parameters of all draw calls
	are in shared buffers, because changing constants between draw calls is slow. That also allows
	drawing the same thing several times with a single call.

===============================================================================
*/

enum shader_t {
	SHADER_IMAGE,
	SHADER_SOFT_PARTICLE,
	SHADER_LIGHT_VOLUME,		// fog and blend lights
	SHADER_CUBE,
	SHADER_REFLECT,
	SHADER_BUMPY_REFLECT,
	SHADER_DEPTH,
	SHADER_DEPTH_TEST,			// with holes, or cut off at a mirror
	SHADER_SHADOW,
	SHADER_SHADOW_TEST,			// with holes
	SHADER_INTERACTION,
	SHADER_MATERIAL_DEPTH,		// these four are for materials with a model, in the order of modelPass_t
	SHADER_MATERIAL_SHADOW,
	SHADER_MATERIAL_GLOW,
	SHADER_MATERIAL_LIGHT,
	SHADER_SHOW_DEPTH,			// for r_showDepth
	SHADER_PROBE_SMALLER,		// these three are for what a probe has captured, see probefilter.slang
	SHADER_PROBE_REFLECTION,
	SHADER_PROBE_LIGHT,
	SHADER_SOFT_SHADOW,			// these two are for rects and capsules, see softshadow.slang
	SHADER_SOFT_SHADOW_BLUR,
	SHADER_BLOOM_START,			// these three are for the glow of bright places, see bloom.slang
	SHADER_BLOOM_SMALLER,
	SHADER_BLOOM_LARGER,
	SHADER_TONE_MAP,			// from the scene to the picture
	SHADER_SMAA_EDGES,			// these three are for smooth edges, see smaa.slang
	SHADER_SMAA_WEIGHTS,
	SHADER_SMAA_BLEND,
	SHADER_PICTURE,				// copies the finished picture to the window
	NUM_SHADERS
};

// the same as in common.slang
enum { VERTEXCOLOR_IGNORE, VERTEXCOLOR_MODULATE, VERTEXCOLOR_INVERSE_MODULATE };
enum { ALPHATEST_NONE, ALPHATEST_EQ_255, ALPHATEST_LT_128, ALPHATEST_GE_128, ALPHATEST_GREATER };
enum { TEXGEN_EXPLICIT, TEXGEN_NORMAL, TEXGEN_SCREEN };

// the same as in common.slang
struct drawParms_t {
	float						mvp[16];
	float						texMatrixS[4];
	float						texMatrixT[4];
	float						color[4];
	float						modelMatrix[3][4];
	float						viewOrigin[4];
	float						clipPlane[4];
	unsigned int				vertexColor;
	unsigned int				alphaTest;
	unsigned int				texGen;
	unsigned int				opaque;
	float						alphaReference;
	float						gammaExponent;
	float						brightness;
	unsigned int				linearColor;
	unsigned int				firstProbe;
	unsigned int				numProbes;
	unsigned int				light;
	unsigned int				baked;					// see RB_FindBakedLight
};

// the same as in common.slang
struct interactionParms_t {
	float						mvp[16];
	idVec4						modelMatrix[3];
	idVec4						viewOrigin;
	idVec4						bumpMatrix[2];
	idVec4						diffuseMatrix[2];
	idVec4						specularMatrix[2];
	idVec4						diffuseColor;
	idVec4						specularColor;
	unsigned int				vertexColor;
	unsigned int				light;
	unsigned int				hasOwnDepth;
	unsigned int				baked;					// see RB_FindBakedLight
};

// the same as in light.slang
struct lightParms_t {
	idVec4						projection[4];
	idVec3						origin;
	float						inverseRadius;
	idVec3						direction;
	unsigned int				type;
	float						sourceRadius;
	float						coneScale;
	float						coneOffset;
	float						highlights;
	unsigned int				firstShadowView;
	unsigned int				numShadowViews;
	float						depthParms[2];
	idVec3						halfWidth;				// see light.slang
	float						inverseArea;
	idVec3						halfHeight;
	unsigned int				softShadow;
	unsigned int				hasImage;
	unsigned int				shadowChannel;			// in the lightmaps, from 1 on
	unsigned int				firstMovingCaster;		// in renderBackendState_t::movingCasters
	unsigned int				numMovingCasters;
};

// the same as in shadow.slang
struct shadowView_t {
	idVec4						toAtlas[4];
	idVec4						bounds;
	float						texelSize;
	float						blur;
	float						blurTexels;
	unsigned int				numSamples;
	unsigned int				isCached;				// it's in the image of the shadow cache
	// for the sides of a cube, see shadow.slang
	float						cubeSize;
	float						depthScale;
	float						depthOffset;
};

// the shadow maps that a surface uses, in renderBackendState_t::shadowViews
struct shadowViews_t {
	int							first = 0;
	int							num = 0;
};

// the same as in probe.slang
struct probeParms_t {
	float						toBox[3][4];
	idVec4						radius;
	idVec4						origin;
	float						strength;
	unsigned int				slot;
	unsigned int				hasBox;
	unsigned int				unused;
};

// how a surface gets baked light, the same as in bakedlight.slang
enum {
	BAKED_GRID					= 1,
	BAKED_LIGHTMAP				= 2,
	BAKED_SHADOWS				= 4,					// this light's shadows are in the lightmap here
	BAKED_HIGHLIGHTS			= 8,					// see r_bakedHighlights
	BAKED_REFLECTIONS			= 16,					// see r_bakedReflections
	BAKED_PLACE_SHIFT			= 8						// the upper bits are idRenderEntityLocal::bakedPlace
};

// the same as in bakedlight.slang
struct bakedParms_t {
	idVec3						gridOrigin;
	float						gridSpacing;
	unsigned int				gridSize[3];
	unsigned int				probesPerRow;
	float						pageSize;
	unsigned int				numPages;
	unsigned int				unused[2];
};

// where the vertexes and indexes of a draw call are
struct drawGeometry_t {
	bool						isStatic;				// the vertexes are in staticVertexBuffer
	int							firstVertex;
	int							firstIndex;
	int							numIndexes;
};

struct drawCall_t {
	bool						clearDepth = false;		// and nothing else
	bool						copyDepth = false;		// to depthCopy, and nothing else
	nvrhi::TextureHandle		clearTexture;			// fills it with zeros, and does nothing else
	int							copyShadowSize = 0;		// copies a square from the shadow cache to the shadow atlas, and nothing else
	int							copyFrom[2] = {};
	int							copyTo[2] = {};
	bool						toShadowAtlas = false;	// or to the shadow cache, if that is the framebuffer
	bool						toProbe = false;		// framebuffer is a part of a probe's images
	bool						toScene = false;		// see renderBackendState_t::drawingScene
	nvrhi::FramebufferHandle	framebuffer;			// NULL for the scene or the frame's own picture
	shader_t					shader = SHADER_IMAGE;
	nvrhi::BindingSetHandle		images;
	int							model = -1;				// index of the material's model, see RB_SetMaterial
	nvrhi::BindingSetHandle		material;				// the settings and images of the model
	int							stateBits = 0;			// GLS_* bits for blending, color masks and depth
	bool						depthTest = false;
	bool						lines = false;			// instead of triangles
	nvrhi::RasterCullMode		cull = nvrhi::RasterCullMode::None;
	float						polygonOffset = 0.0f;
	nvrhi::Viewport				viewport;
	nvrhi::Rect					scissor;
	drawGeometry_t				geometry = {};
	int							parms = 0;				// index in the parms of this shader
};

// a part of the draw calls, for the profiler
struct renderPass_t {
	const char *				name;
	size_t						firstDrawCall;
};

typedef std::vector<byte> imageLevel_t;

// what an idImage has on the graphics card
struct backendImage_t {
	int							width = 0;
	int							height = 0;
	bool						isCube = false;
	nvrhi::Format				format = nvrhi::Format::RGBA8_UNORM;
	std::vector<imageLevel_t>	levels;					// not uploaded yet. All six sides of a cube, then the next smaller level
	bool						isTarget = false;		// parts of the screen are copied to it

	imageSampler_t				sampler;

	nvrhi::TextureHandle		texture;
	nvrhi::FramebufferHandle	framebuffer;			// if isTarget
	nvrhi::BindingSetHandle		bindings;				// NULL if anything above has changed
	nvrhi::BindingSetHandle		linearBindings;			// the same image, but shaders get linear colors
	int							frameUsed = -1;

	int							NumSides() const { return isCube ? 6 : 1; }
};

struct imageUpload_t {
	nvrhi::TextureHandle		texture;
	std::vector<imageLevel_t>	levels;
};

static const nvrhi::Format SCENE_FORMAT = nvrhi::Format::RGBA16_FLOAT;

static const int MAX_SHADER_IMAGES = 5;
typedef std::pair<std::array<void *, MAX_SHADER_IMAGES * 2>, int> imageSetKey_t;	// textures and samplers, and which are colors

struct imageSet_t {
	nvrhi::BindingSetHandle		bindings;
	int							frameUsed = 0;
};

struct shaderProgram_t {
	nvrhi::ShaderHandle			vertexShader;
	nvrhi::ShaderHandle			pixelShader;
};

// what the graphics card has for a material model
struct modelProgram_t {
	nvrhi::BindingLayoutHandle	layout;
	nvrhi::ShaderHandle			shaders[NUM_MODEL_PASSES];		// created when they are used first
	bool						isBroken[NUM_MODEL_PASSES] = {};
};

// The settings and images of a material. If they change over time, it has a few of these
struct materialSet_t {
	int							model = -1;
	std::vector<byte>			constants;
	std::vector<void *>			images;							// the textures, and the sampler
	nvrhi::BufferHandle			buffer;
	nvrhi::BindingSetHandle		bindings;
	int							frameUsed = 0;
};

struct constantUpload_t {
	nvrhi::BufferHandle			buffer;
	std::vector<byte>			constants;
};

static const int MAX_BLOOM_LEVELS = 8;
static const int NUM_SOFT_SHADOW_IMAGES = 2;		// with four lights in each one

// an image that a part of the picture's effects draws to, and a later one reads
struct effectImage_t {
	nvrhi::TextureHandle				texture;
	nvrhi::FramebufferHandle			framebuffer;
	nvrhi::BindingSetHandle				bindings;
};

/*
	A window, and what is drawn before it's copied there.

	3D views are drawn to the scene. Its colors are linear, so that adding the light of two lamps gives twice as
	much light, and can be brighter than the screen. Tone mapping then turns them into what a screen can show and
	puts them in the picture. The console, the HUD and menus go straight to the picture, in the colors of the screen.
*/
struct renderTarget_t {
	std::unique_ptr<idGraphicsViewport>	viewport;			// NULL if the picture isn't shown
	nvrhi::TextureHandle				picture;
	nvrhi::TextureHandle				depth;
	backendImage_t						depthCopy;			// shaders can read this one
	nvrhi::FramebufferHandle			pictureFramebuffer;
	nvrhi::BindingSetHandle				pictureBindings;
	nvrhi::TextureHandle				scene;
	nvrhi::FramebufferHandle			sceneFramebuffer;
	nvrhi::BindingSetHandle				sceneBindings;

	// see SoftShadow_NVRHI.cpp
	effectImage_t						sharpSoftShadows;	// before they are blurred
	effectImage_t						softShadows[NUM_SOFT_SHADOW_IMAGES];

	// see PostProcess_NVRHI.cpp
	effectImage_t						bloom[MAX_BLOOM_LEVELS];	// each one has half the size of the one before
	int									numBloomLevels = 0;
	nvrhi::BindingSetHandle				toneMapBindings;
	effectImage_t						jagged;				// the picture without antialiasing
	effectImage_t						edges;
	effectImage_t						weights;
};

struct renderBackendState_t {
	// destroyed in the opposite order
	std::unique_ptr<idGraphicsDevice>	graphics;
	nvrhi::DeviceHandle					device;
	std::map<int, renderTarget_t>		targets;			// by the number of the window. The first one always exists
	renderTarget_t *					target = NULL;		// for this frame
	int									lastWindow = 0;

	nvrhi::CommandListHandle			commandList;
	shaderProgram_t						shaders[NUM_SHADERS];
	nvrhi::InputLayoutHandle			inputLayout;
	nvrhi::BindingLayoutHandle			parmsLayout;
	nvrhi::BindingLayoutHandle			imageLayouts[MAX_SHADER_IMAGES + 1];	// by the number of images
	std::map<std::array<int, 10>, nvrhi::GraphicsPipelineHandle>	pipelines;
	std::map<std::string, nvrhi::SamplerHandle>	samplers;

	std::map<int, backendImage_t>	images;
	std::map<imageSetKey_t, imageSet_t>	imageSets;			// for shaders with more than one image
	std::map<int, modelProgram_t>		models;				// by the index of the model
	std::unordered_map<const idMaterial *, std::vector<materialSet_t>>	materialSets;
	std::map<std::pair<const idMaterial *, const float *>, nvrhi::IBindingSet *>	materialsInFrame;	// by their registers
	std::vector<constantUpload_t>		constantUploads;
	int									lastImage = 0;
	int									boundImage = 0;
	int									pixelsImage = 0;	// for DD_DrawPixels, 0 if it wasn't used

	// what still has to be drawn in this frame's picture
	bool								depthCopied = false;	// in this view
	bool								pictureStarted = false;
	bool								pictureUsed = false;	// something is in the picture already
	bool								drawingScene = false;	// draw calls and copies are for the scene, and not for the picture
	bool								sceneStarted = false;
	nvrhi::Color						clearColor = nvrhi::Color( 0.0f, 0.0f, 0.0f, 1.0f );	// see r_clear
	int									frameNum = 0;		// also counts parts of frames
	std::vector<imageUpload_t>			uploads;
	std::vector<idDrawVert>				vertexes;
	std::vector<unsigned int>			indexes;
	std::vector<drawParms_t>			parms;
	std::vector<interactionParms_t>		interactionParms;
	std::vector<lightParms_t>			lightParms;
	std::vector<shadowView_t>			shadowViews;
	std::vector<probeParms_t>			probeParms;
	std::vector<idVec4>					movingCasters;		// see CanHaveMovingShadow in light.slang
	std::vector<drawCall_t>				drawCalls;
	std::vector<renderPass_t>			passes;				// empty if the profiler isn't shown

	// where vertexes and indexes of this frame already are, by their address
	std::unordered_map<const void *, int>	vertexesInFrame;
	std::unordered_map<const void *, std::pair<int, int>>	indexesInFrame;	// with their number

	nvrhi::BufferHandle					vertexBuffer;
	nvrhi::BufferHandle					indexBuffer;
	nvrhi::BufferHandle					drawNumberBuffer;	// for every instance, where its parameters are
	nvrhi::BufferHandle					parmsBuffer;
	nvrhi::BufferHandle					interactionParmsBuffer;
	nvrhi::BufferHandle					lightParmsBuffer;
	nvrhi::BufferHandle					shadowViewsBuffer;
	nvrhi::BindingSetHandle				parmsBindings;
	nvrhi::TextureHandle				boundSoftShadows;	// each window has its own ones
	nvrhi::BufferHandle					probeParmsBuffer;
	nvrhi::BufferHandle					movingCastersBuffer;
	nvrhi::BindingSetHandle				shadowParmsBindings;	// for drawing to shadow maps and probes, without their images
	nvrhi::BindingSetHandle				softShadowParmsBindings;	// for drawing to soft shadows, without their images

	nvrhi::TextureHandle				shadowAtlas;		// all shadow maps of a view
	nvrhi::FramebufferHandle			shadowFramebuffer;
	nvrhi::TextureHandle				cachedShadows;		// see ShadowCache.h
	nvrhi::FramebufferHandle			cachedShadowsFramebuffer;
	nvrhi::TextureHandle				noShadowAtlas;
	nvrhi::SamplerHandle				shadowSampler;
	nvrhi::TextureHandle				areaMatrixTable;	// for rects and capsules, see light.slang
	nvrhi::TextureHandle				areaAmountTable;
	nvrhi::SamplerHandle				tableSampler;

	int									probeCapacity = 0;		// of the next two
	nvrhi::TextureHandle				probeReflections;	// cube maps, see probe.slang
	nvrhi::TextureHandle				probeLight;
	nvrhi::TextureHandle				noProbes;
	nvrhi::SamplerHandle				probeSampler;

	// vertexes that don't change stay in this buffer until it's full. Then it starts again
	nvrhi::BufferHandle					staticVertexBuffer;
	int									staticGeneration = 0;	// what was uploaded before the last start isn't there anymore
	int									numStaticVertexes = 0;
	int									staticStartFrame = 0;
	bool								staticBufferFull = false;
	std::vector<idDrawVert>				staticUploads;			// the last ones, not uploaded yet
};

// the functions in DebugDraw.h have no other way to get this
extern renderBackendState_t *	rb;

// RenderBackend_NVRHI.cpp
						// draws a part of an image, from the top at t1 to the bottom at t2, over the whole viewport
void					RB_CopyRectangle( drawCall_t &draw, const drawParms_t &parms, float s1, float t1, float s2, float t2 );
						// Keeps the old ones if there is an error
bool					RB_LoadShaders( std::string &error );

// Image_NVRHI.cpp
						// NULL if it isn't loaded or can't be used
backendImage_t *		RB_FindImage( idImage *image );
						// the image that was bound last, or NULL
backendImage_t *		RB_FindBoundImage();
						// creates what the graphics card needs for it if that doesn't exist yet
bool					RB_UseImage( backendImage_t &image );
nvrhi::BindingSetItem	RB_TextureItem( int slot, const backendImage_t &image, bool linearColors );
nvrhi::ISampler *		RB_GetSampler( const backendImage_t &image );
						// for shaders with one image. It has to be used already
nvrhi::IBindingSet *	RB_GetImageBindings( backendImage_t &image );
						// for shaders with more than one image. colorImages has a bit for each one that isn't a normal map
						// or something else that has no colors
nvrhi::IBindingSet *	RB_GetImageSet( backendImage_t * const *images, int numImages, int colorImages );
void					RB_FreeUnusedImageSets();

// Draw_NVRHI.cpp
drawGeometry_t			RB_AddGeometry( const srfTriangles_t *tri, const idVec3 *texCoords );
						// for those after this one, if they can be drawn in any order
void					RB_SortDrawCalls( size_t first );
						// adds a draw call for each stage with holes. Returns false if the surface is solid
bool					RB_DrawPerforated( const drawSurf_t *surf, const drawCall_t &draw, drawParms_t &parms, shader_t shader );
void					RB_InitParms( drawParms_t &parms );
void					RB_AddDrawCall( drawCall_t &draw, const drawParms_t &parms );
void					RB_DrawView( const viewDef_t *viewDef );
						// for a light of the current view, without what depends on a surface
void					RB_InitLightParms( const viewLight_t *vLight, const shadowViews_t &shadows, lightParms_t &parms );
nvrhi::Viewport			RB_ViewViewport();
nvrhi::Rect				RB_ViewScissor( const idScreenRect &rect );
nvrhi::RasterCullMode	RB_CullMode( cullType_t cullType );
						// how shaders get distances from the depth buffer
void					RB_SetDepthParms( drawParms_t &parms );
						// this image, or a white one if it is NULL, and what has been drawn to the depth buffer so far
nvrhi::IBindingSet *	RB_CopyDepth( backendImage_t *image );
void					RB_CheckStaticVertexes();

// Material_NVRHI.cpp
extern idShaderCompiler &	shaderCompiler;
						// Lets a draw call draw this part of a material with a model. Returns false if that doesn't work
bool					RB_SetMaterial( const drawSurf_t *surf, modelPass_t pass, drawCall_t &draw );
						// what its shaders need, except for the matrix
void					RB_SetMaterialParms( const drawSurf_t *surf, drawParms_t &parms );
						// NULL if there is an error in it
nvrhi::IShader *		RB_GetModelShader( int model, modelPass_t pass );
nvrhi::IBindingLayout *	RB_GetModelLayout( int model );
void					RB_FreeUnusedMaterials();

// Shadow_NVRHI.cpp
						// between frames, because it can create a new one
void					RB_CreateShadowAtlas();
void					RB_InitShadowDrawCall( drawCall_t &draw, shader_t shader );
						// for all lights of the view
void					RB_DrawShadowMaps( const viewDef_t *viewDef );
						// localSurfaces: for surfaces that don't get shadows from others of their kind
shadowViews_t			RB_FindShadowViews( const viewLight_t *vLight, bool localSurfaces );
void					RB_ShutdownShadowMaps();

// SoftShadow_NVRHI.cpp
						// for the size of the current target's picture
void					RB_CreateSoftShadows();
						// for the rects and capsules of the view. The depth buffer has to be finished
void					RB_DrawSoftShadows( const viewDef_t *viewDef );
						// which one of them the light has, or 0
int						RB_FindSoftShadow( const viewLight_t *vLight );

// Probe_NVRHI.cpp
						// between frames, because it can create new ones
void					RB_CreateProbes();
void					RB_CaptureProbe( int slot, int side, int size );
						// before the first surface of a view
void					RB_StartProbes();
						// those that have an effect on a surface
void					RB_SetProbes( const drawSurf_t *surf, drawParms_t &parms );
void					RB_ShutdownProbes();

// Lightmap_NVRHI.cpp
void					RB_InitBakedLighting();
						// what is there without baked light
void					RB_CreateBakedLighting();
void					RB_ShutdownBakedLighting();
void					RB_AddBakedBindings( nvrhi::BindingSetDesc &desc );
						// drawParms_t::baked and interactionParms_t::baked
unsigned int			RB_FindBakedLight( const drawSurf_t *surf );
						// before the lights of a view are drawn
void					RB_FindMovingShadows( const viewDef_t *viewDef );
						// false if something that moves can have a shadow on the surface
bool					RB_HasBakedShadow( const viewLight_t *vLight, const drawSurf_t *surf );
						// lightParms_t::shadowChannel, or 0 if the light has to use its shadow maps
int						RB_FindBakedShadow( const viewLight_t *vLight );
						// the shadow channel and what moves
void					RB_InitBakedShadowParms( const viewLight_t *vLight, lightParms_t &parms );
						// how bright a light is now, as a linear color
idVec3					R_FindLampColor( const idRenderLightLocal *light );
						// after a frame was shown
void					RB_UpdateBake();
void					RB_ContinueBakedLightingTest();
void					RB_UpdateBakedLightingTest( const char *pass, double milliseconds );
void					RB_FinishBakedLightingTestFrame();

// PostProcess_NVRHI.cpp
void					RB_CreateEffectImage( effectImage_t &image, const char *name, int width, int height, nvrhi::Format format );
						// for the size of the current target's picture
nvrhi::TextureHandle	RB_CreateLookupImage( const char *name, int width, int height, nvrhi::Format format, const byte *data, int size );
void					RB_CreatePostProcess();
						// puts the scene of the current view in the picture
void					RB_FinishScene();
void					RB_ShutdownPostProcess();

// Debug_NVRHI.cpp
void					RB_DrawDebugTools( const viewDef_t *viewDef );
void					RB_DrawAllImages();

// RenderBackend_NVRHI.cpp
						// The next draw calls are shown under this name in the profiler, until there is another one.
						// The name isn't copied
void					RB_BeginPass( const char *name );
void					RB_CopyPicture( backendImage_t &image, int imageX, int imageY, int x, int y, int width, int height );
void					RB_ReadPicture( int x, int y, int width, int height, int bytesPerPixel, byte *pixels );
						// changes a rectangle that starts at the bottom to one that starts at the top and is inside of the picture
nvrhi::Rect				RB_Rectangle( int x, int y, int width, int height );

#endif /* !__RENDERBACKEND_LOCAL_H__ */
