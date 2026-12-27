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

#ifndef __RENDERTESTSCENE_H__
#define __RENDERTESTSCENE_H__

/*
	A small scene that uses what RBDOOM-3-BFG's renderer needs from the graphics system: thousands of draw
	calls that each write their own constants, skinning in the vertex shader, shadow maps, compressed
	textures, a floating point render target, and compute shaders that measure its brightness.
*/

#include "GraphicsDevice.h"
#include "ShaderCompiler.h"

#include <map>
#include <memory>

struct vec3_t {
	float								x, y, z;
};

// row major, for column vectors, the same as in the shaders
struct matrix_t {
	float								m[4][4];
};

struct testCamera_t {
	vec3_t								center;
	float								distance;
	float								pitch;			// degrees above the horizon
	float								yaw;
	float								fov;			// vertical
};

/*
===============================================================================

	idTestView

	What one viewport needs for itself

===============================================================================
*/

class idTestView {
public:
	int									GetDrawCalls() const { return drawCalls; }
	double								GetCpuTime() const { return cpuMilliseconds; }		// to record the last frame
	double								GetGpuTime() const { return gpuMilliseconds; }		// of a frame shortly before, or 0
	int									GetTimersRead() const { return timersRead; }
	int									GetTimersMissing() const { return timersMissing; }	// never had a result
	int									GetTimersWrong() const { return timersWrong; }		// had an impossible one

private:
	friend class idTestScene;

	static const int					NUM_TIMERS = 4;

	nvrhi::CommandListHandle			commandList;
	nvrhi::TextureHandle				color;
	nvrhi::TextureHandle				depth;
	nvrhi::FramebufferHandle			framebuffer;
	nvrhi::BufferHandle					histogram;
	nvrhi::BufferHandle					exposure;
	nvrhi::BindingSetHandle				histogramBindings;
	nvrhi::BindingSetHandle				tonemapBindings;
	nvrhi::TimerQueryHandle				timers[NUM_TIMERS];
	bool								timerStarted[NUM_TIMERS] = {};
	int									timersRead = 0;
	int									timersMissing = 0;
	int									timersWrong = 0;
	int									frameNum = 0;
	int									lastTime = -1;

	int									drawCalls = 0;
	double								cpuMilliseconds = 0.0;
	double								gpuMilliseconds = 0.0;
};

/*
===============================================================================

	idTestScene

===============================================================================
*/

typedef enum {
	MODEL_STANDARD,				// from the engine's shaders
	MODEL_PROJECT,				// from the project's
	NUM_MODELS
} testModel_t;

// different ways to draw the cubes, to find out what takes the time
typedef enum {
	DRAW_SEPARATE,				// a draw call with its own constants for each
	DRAW_SAME_CONSTANTS,		// a draw call for each, but they are all in the same place
	DRAW_SAME_STATE,			// the same, and the state is only set for the first one, like the engine does it
	DRAW_INSTANCED,				// one draw call for all of them, also in the same place
	DRAW_LIKE_ENGINE			// a draw call for each, their constants are in one buffer, and the material changes often
} testDrawMode_t;

class idTestScene {
public:
	static const int					MAX_OBJECTS = 4096;

	bool								Init( idGraphicsDevice &graphicsDevice, idShaderCompiler &shaderCompiler, std::string &error );
										// compiles the material model again. The old one stays in use if there is an error
	bool								LoadModel( testModel_t model, std::string &error );
	const materialModel_t &				GetModel( testModel_t model ) const { return models[model].source; }
	void								SetField( testModel_t model, int offset, float value ) { models[model].source.constants[offset] = value; }

	idGraphicsDevice &					GetGraphics() const { return *graphics; }

	std::unique_ptr<idTestView>			CreateView();
	void								SetDrawMode( testDrawMode_t mode ) { drawMode = mode; }
										// returns the closed command list for the frame. The time is in milliseconds
	nvrhi::ICommandList *				Draw( idTestView &view, const testCamera_t &camera, int numObjects, int time, nvrhi::IFramebuffer *target );
										// draws without a window. The pixels are four bytes, from the top
	bool								Capture( idTestView &view, const testCamera_t &camera, int numObjects, int time, int width, int height, std::vector<uint8_t> &pixels );

private:
	static const int					NUM_LIGHTS = 2;
	static const int					NUM_JOINTS = 5;
	static const int					SHADOW_SIZE = 2048;
	static const int					NUM_PASSES = NUM_LIGHTS + 1;
	static const int					MAX_IN_PASS = MAX_OBJECTS + 64;	// with those that aren't cubes
	// Relay sets the state for about every third draw call
	static const int					DRAWS_WITH_SAME_STATE = 3;

	struct vertex_t {
		vec3_t							position;
		vec3_t							normal;
		float							texCoord[2];
		uint8_t							joints[4];
		uint8_t							weights[4];
	};

	struct mesh_t {
		uint32_t						firstIndex;
		uint32_t						numIndexes;
	};

	struct viewConstants_t {
		matrix_t						viewProjection;
		matrix_t						lightProjection[NUM_LIGHTS];
		float							lightPosition[NUM_LIGHTS][4];
		float							lightColor[NUM_LIGHTS][4];
		float							eyePosition[4];
	};

	struct drawConstants_t {
		matrix_t						modelMatrix;
		float							color[4];
		float							parms[4];
	};

	struct postConstants_t {
		float							parms[4];
		uint32_t						size[4];
	};

	struct object_t {
		drawConstants_t					constants;
		const mesh_t *					mesh;
		testModel_t						model;
	};

	struct modelBindings_t {
		nvrhi::BufferHandle				constants;
		nvrhi::BindingLayoutHandle		layout;
		nvrhi::BindingSetHandle			bindings[2];		// the same, but the driver doesn't know that
		nvrhi::GraphicsPipelineHandle	pipeline;
	};

	struct model_t {
		materialModel_t					source;
		modelBindings_t					separate;
		modelBindings_t					likeEngine;			// without volatile buffers
	};

	idGraphicsDevice *					graphics = NULL;
	nvrhi::DeviceHandle					device;
	idShaderCompiler *					compiler = NULL;
	testDrawMode_t						drawMode = DRAW_SEPARATE;

	mesh_t								floor;
	mesh_t								cube;
	mesh_t								sphere;
	mesh_t								torus;
	mesh_t								column;
	mesh_t								screen;
	nvrhi::BufferHandle					vertexBuffer;
	nvrhi::BufferHandle					indexBuffer;
	nvrhi::BufferHandle					viewBuffer;
	nvrhi::BufferHandle					drawBuffer;
	nvrhi::BufferHandle					postBuffer;
	nvrhi::BufferHandle					numberBuffer;		// for each instance, see DrawObjects
	nvrhi::BufferHandle					engineViewBuffer;	// DRAW_LIKE_ENGINE uses these
	nvrhi::BufferHandle					engineDrawBuffer;	// not used, but the shader has it
	nvrhi::BufferHandle					objectBuffer;
	nvrhi::BufferHandle					jointBuffer;
	nvrhi::TextureHandle				texture;
	nvrhi::TextureHandle				shadowMaps;
	nvrhi::FramebufferHandle			shadowFramebuffers[NUM_LIGHTS];
	nvrhi::SamplerHandle				textureSampler;
	nvrhi::SamplerHandle				shadowSampler;

	nvrhi::ShaderHandle					sceneVertexShader;
	nvrhi::ShaderHandle					postVertexShader;
	nvrhi::ShaderHandle					tonemapPixelShader;
	nvrhi::InputLayoutHandle			inputLayout;
	nvrhi::BindingLayoutHandle			sceneLayout;
	nvrhi::BindingLayoutHandle			shadowLayout;
	nvrhi::BindingLayoutHandle			histogramLayout;
	nvrhi::BindingLayoutHandle			tonemapLayout;
	nvrhi::BindingSetHandle				sceneBindings;
	nvrhi::BindingSetHandle				shadowBindings;
	nvrhi::GraphicsPipelineHandle		shadowPipeline;
	nvrhi::BindingLayoutHandle			engineSceneLayout;
	nvrhi::BindingLayoutHandle			engineShadowLayout;
	nvrhi::BindingSetHandle				engineSceneBindings;
	nvrhi::BindingSetHandle				engineShadowBindings[2];
	nvrhi::GraphicsPipelineHandle		engineShadowPipeline;
	nvrhi::ComputePipelineHandle		histogramPipeline;
	nvrhi::ComputePipelineHandle		exposurePipeline;
	std::map<nvrhi::Format, nvrhi::GraphicsPipelineHandle>	tonemapPipelines;
	nvrhi::Format						depthFormat = nvrhi::Format::UNKNOWN;
	nvrhi::FramebufferInfo				sceneFramebufferInfo;

	model_t								models[NUM_MODELS];
	std::vector<vertex_t>				vertexes;
	std::vector<uint32_t>				indexes;
	std::vector<object_t>				objects;
	std::vector<drawConstants_t>		objectConstants;	// of all passes

	void								AddBox( mesh_t &mesh, float x, float y, float z, float texScale );
	template<typename function_t>
	void								AddGrid( mesh_t &mesh, int columns, int rows, function_t point );
	bool								CreateShader( nvrhi::ShaderHandle &shader, nvrhi::ShaderType type, const char *module, const char *entryPoint, std::string &error );
	void								CreateTexture( nvrhi::ICommandList *commandList );
	void								CreateObjects( int numObjects, int time );
	void								CreateTargets( idTestView &view, int width, int height );
	void								ReadTimer( idTestView &view, int timer );
	bool								CreateModelBindings( const materialModel_t &source, const char *name, bool likeEngine, modelBindings_t &result );
	void								UploadObjects( nvrhi::ICommandList *commandList );
	void								DrawObjects( idTestView &view, nvrhi::GraphicsState &state, int shadowLight );
	void								DrawObjectsLikeEngine( idTestView &view, nvrhi::GraphicsState &state, int shadowLight );
};

#endif /* !__RENDERTESTSCENE_H__ */
