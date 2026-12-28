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
#include "renderer/LTC/LtcTables.h"

idRenderBackend renderBackend;

static idCVar r_graphicsValidation( "r_graphicsValidation", "0", CVAR_RENDERER | CVAR_BOOL, "check every call to Vulkan, which is slow and needs the Vulkan SDK. Used after vid_restart" );

// the functions in DebugDraw.h have no other way to get this
renderBackendState_t *	rb = NULL;

static std::string startError;		// why Init didn't work

/*
===============================================================================

	Pipelines and shaders

===============================================================================
*/

static const struct {
	const char *	module;
	const char *	vertexShader;
	const char *	pixelShader;
	int				numImages;
} shaderSources[NUM_SHADERS] = {
	{ "surface", "SurfaceVertex", "SurfacePixel", 1 },
	{ "surface", "SurfaceVertex", "SoftParticlePixel", 2 },
	{ "lightvolume", "LightVolumeVertex", "LightVolumePixel", 2 },
	{ "cube", "CubeVertex", "CubePixel", 1 },
	{ "cube", "ReflectVertex", "ReflectPixel", 1 },
	{ "cube", "ReflectVertex", "BumpyReflectPixel", 2 },
	{ "surface", "SurfaceVertex", "DepthPixel", 1 },
	{ "surface", "SurfaceVertex", "DepthTestPixel", 1 },
	{ "surface", "SurfaceVertex", NULL, 1 },
	{ "surface", "SurfaceVertex", "ShadowTestPixel", 1 },
	{ "interaction", "InteractionVertex", "InteractionPixel", MAX_SHADER_IMAGES },
	{ "materialpass", "MaterialVertex", NULL, 1 },
	{ "materialpass", "MaterialVertex", NULL, 1 },
	{ "materialpass", "MaterialVertex", NULL, 1 },
	{ "materialpass", "MaterialLightVertex", NULL, 2 },
	{ "materialpass", "MaterialLightVertex", NULL, 1 },
	{ "surface", "SurfaceVertex", "ShowDepthPixel", 2 },
	{ "probefilter", "SurfaceVertex", "ProbeSmallerPixel", 1 },
	{ "probefilter", "SurfaceVertex", "ProbeReflectionPixel", 1 },
	{ "probefilter", "SurfaceVertex", "ProbeLightPixel", 1 },
	{ "softshadow", "SurfaceVertex", "SoftShadowPixel", 2 },
	{ "softshadow", "SurfaceVertex", "SoftShadowBlurPixel", 2 },
	{ "bloom", "SurfaceVertex", "BloomStartPixel", 1 },
	{ "bloom", "SurfaceVertex", "BloomSmallerPixel", 1 },
	{ "bloom", "SurfaceVertex", "BloomLargerPixel", 1 },
	{ "tonemap", "SurfaceVertex", "ToneMapPixel", 2 },
	{ "smaa", "SurfaceVertex", "EdgesPixel", 1 },
	{ "smaa", "SurfaceVertex", "WeightsPixel", 3 },
	{ "smaa", "SurfaceVertex", "BlendPixel", 2 },
	{ "surface", "SurfaceVertex", "PicturePixel", 1 },
};

/*
================
RB_LoadShader
================
*/
static nvrhi::ShaderHandle RB_LoadShader( const char *module, const char *name, nvrhi::ShaderType type, std::string &error ) {
	std::vector<uint8_t> code;
	if ( !shaderCompiler.Compile( module, name, code, error ) ) {
		return nullptr;
	}
	const nvrhi::ShaderHandle shader = rb->device->createShader(
		nvrhi::ShaderDesc().setShaderType( type ).setEntryName( name ).setDebugName( name ), code.data(), code.size() );
	if ( !shader ) {
		error = va( "The graphics driver doesn't accept %s in shaders/%s.slang", name, module );
	}
	return shader;
}

/*
================
RB_LoadShaders
================
*/
bool RB_LoadShaders( std::string &error ) {
	std::map<std::string, nvrhi::ShaderHandle> loaded;		// some are used more than once
	shaderProgram_t shaders[NUM_SHADERS];

	shaderCompiler.ForgetFiles();
	shaderCompiler.ReadCache();
	for ( int i = 0; i < NUM_SHADERS; i++ ) {
		nvrhi::ShaderHandle &vertexShader = loaded[shaderSources[i].vertexShader];
		if ( !vertexShader ) {
			vertexShader = RB_LoadShader( shaderSources[i].module, shaderSources[i].vertexShader, nvrhi::ShaderType::Vertex, error );
		}
		shaders[i].vertexShader = vertexShader;
		if ( !shaders[i].vertexShader ) {
			return false;
		}
		if ( shaderSources[i].pixelShader == NULL ) {
			continue;
		}
		shaders[i].pixelShader = RB_LoadShader( shaderSources[i].module, shaderSources[i].pixelShader, nvrhi::ShaderType::Pixel, error );
		if ( !shaders[i].pixelShader ) {
			return false;
		}
	}
	shaderCompiler.WriteCache();
	for ( int i = 0; i < NUM_SHADERS; i++ ) {
		rb->shaders[i] = shaders[i];
	}
	rb->pipelines.clear();
	return true;
}

/*
================
R_ReloadShaders_f
================
*/
static void R_ReloadShaders_f( const idCmdArgs &args ) {
	std::string error;
	if ( rb == NULL ) {
		common->Printf( "The renderer isn't running\n" );
	} else if ( RB_LoadShaders( error ) ) {
		common->Printf( "Loaded the engine's shaders\n" );
		R_ReloadMaterialModels( NULL );
	} else {
		common->Warning( "%s", error.c_str() );
	}
}

/*
================
CompileShaders

All of them, for the graphics system of the compiler
================
*/
static bool CompileShaders( idShaderCompiler &compiler, std::string &error ) {
	std::vector<uint8_t> code;
	std::set<std::string> vertexShaders;		// RB_LoadShaders only loads them from the first module

	compiler.ReadCache();
	for ( const auto &source : shaderSources ) {
		if ( vertexShaders.insert( source.vertexShader ).second && !compiler.Compile( source.module, source.vertexShader, code, error ) ) {
			return false;
		}
		if ( source.pixelShader != NULL && !compiler.Compile( source.module, source.pixelShader, code, error ) ) {
			return false;
		}
	}
	compiler.WriteCache();

	bool works = true;
	idFileList *files = fileSystem->ListFilesTree( "shaders/materials", ".slang" );
	for ( int i = 0; i < files->GetNumFiles() && works; i++ ) {
		// other files only have code that the models import
		char *text = NULL;
		fileSystem->ReadFile( files->GetFile( i ), (void **)&text );
		const bool isModel = text != NULL && strstr( text, "IMaterialModel" ) != NULL;
		if ( text != NULL ) {
			fileSystem->FreeFile( text );
		}
		if ( !isModel ) {
			continue;
		}
		idStr name = files->GetFile( i );
		name.StripLeadingOnce( "shaders/materials/" );
		name.StripFileExtension();

		shaderModel_t model;
		works = compiler.ReadModel( name, model, error );
		for ( int j = 0; j < NUM_MODEL_PASSES && works; j++ ) {
			works = compiler.CompileModel( model, (modelPass_t)j, code, error );
		}
	}
	fileSystem->FreeFileList( files );
	return works;
}

/*
================
idRenderBackend::CompileShaders

The last file tells the launcher that everything has worked
================
*/
void idRenderBackend::CompileShaders() {
	static const char *RESULT_FILE = "shadercache/result.txt";
	const int	start = Sys_Milliseconds();
	std::string	error;

	fileSystem->RemoveFile( RESULT_FILE );
	idShaderCompiler compiler;
	::CompileShaders( compiler, error );
	if ( !error.empty() ) {
		common->Warning( "%s", error.c_str() );
	} else {
		common->Printf( "Compiled %d shaders in %d ms, the others haven't changed\n", compiler.GetNumCompiled(), Sys_Milliseconds() - start );
	}
	const std::string result = error.empty() ? "ok" : error;
	fileSystem->WriteFile( RESULT_FILE, result.c_str(), (int)result.size() );
}

/*
================
SourceBlend
================
*/
static nvrhi::BlendFactor SourceBlend( int stateBits ) {
	switch ( stateBits & GLS_SRCBLEND_BITS ) {
		case GLS_SRCBLEND_ZERO:					return nvrhi::BlendFactor::Zero;
		case GLS_SRCBLEND_DST_COLOR:			return nvrhi::BlendFactor::DstColor;
		case GLS_SRCBLEND_ONE_MINUS_DST_COLOR:	return nvrhi::BlendFactor::InvDstColor;
		case GLS_SRCBLEND_SRC_ALPHA:			return nvrhi::BlendFactor::SrcAlpha;
		case GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA:	return nvrhi::BlendFactor::InvSrcAlpha;
		case GLS_SRCBLEND_DST_ALPHA:			return nvrhi::BlendFactor::DstAlpha;
		case GLS_SRCBLEND_ONE_MINUS_DST_ALPHA:	return nvrhi::BlendFactor::InvDstAlpha;
		case GLS_SRCBLEND_ALPHA_SATURATE:		return nvrhi::BlendFactor::SrcAlphaSaturate;
		default:								return nvrhi::BlendFactor::One;
	}
}

/*
================
DestBlend
================
*/
static nvrhi::BlendFactor DestBlend( int stateBits ) {
	switch ( stateBits & GLS_DSTBLEND_BITS ) {
		case GLS_DSTBLEND_ONE:					return nvrhi::BlendFactor::One;
		case GLS_DSTBLEND_SRC_COLOR:			return nvrhi::BlendFactor::SrcColor;
		case GLS_DSTBLEND_ONE_MINUS_SRC_COLOR:	return nvrhi::BlendFactor::InvSrcColor;
		case GLS_DSTBLEND_SRC_ALPHA:			return nvrhi::BlendFactor::SrcAlpha;
		case GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA:	return nvrhi::BlendFactor::InvSrcAlpha;
		case GLS_DSTBLEND_DST_ALPHA:			return nvrhi::BlendFactor::DstAlpha;
		case GLS_DSTBLEND_ONE_MINUS_DST_ALPHA:	return nvrhi::BlendFactor::InvDstAlpha;
		default:								return nvrhi::BlendFactor::Zero;
	}
}

/*
================
RB_GetPipeline
================
*/
static nvrhi::IGraphicsPipeline *RB_GetPipeline( const drawCall_t &draw, nvrhi::IFramebuffer *framebuffer ) {
	const nvrhi::FramebufferInfoEx &info = framebuffer->getFramebufferInfo();
	const int stateBits = draw.stateBits;
	const float offsetFactor = draw.polygonOffset != 0.0f ? r_offsetFactor.GetFloat() : 0.0f;
	const int offsetUnits = idMath::Ftoi( r_offsetUnits.GetFloat() * draw.polygonOffset );
	const std::array<int, 10> key = { draw.shader, draw.model, stateBits, draw.depthTest ? 1 : 0, (int)draw.cull, offsetUnits,
										idMath::Ftoi( offsetFactor * 1000.0f ), info.colorFormats.empty() ? 0 : (int)info.colorFormats[0], (int)info.depthFormat, draw.lines ? 1 : 0 };
	nvrhi::GraphicsPipelineHandle &pipeline = rb->pipelines[key];
	if ( pipeline ) {
		return pipeline;
	}

	nvrhi::GraphicsPipelineDesc desc;
	desc.primType = draw.lines ? nvrhi::PrimitiveType::LineList : nvrhi::PrimitiveType::TriangleList;
	desc.inputLayout = rb->inputLayout;
	desc.VS = rb->shaders[draw.shader].vertexShader;
	desc.PS = rb->shaders[draw.shader].pixelShader;
	desc.bindingLayouts = { rb->parmsLayout, rb->imageLayouts[shaderSources[draw.shader].numImages] };
	if ( draw.model != -1 ) {
		desc.PS = RB_GetModelShader( draw.model, (modelPass_t)( draw.shader - SHADER_MATERIAL_DEPTH ) );
		if ( desc.PS == NULL ) {
			return NULL;
		}
		desc.bindingLayouts.push_back( RB_GetModelLayout( draw.model ) );
	}
	desc.renderState.rasterState.cullMode = draw.cull;
	desc.renderState.rasterState.scissorEnable = true;
	desc.renderState.rasterState.depthClipEnable = true;
	desc.renderState.rasterState.depthBias = offsetUnits;
	desc.renderState.rasterState.slopeScaledDepthBias = offsetFactor;

	nvrhi::DepthStencilState &depth = desc.renderState.depthStencilState;
	depth.depthTestEnable = draw.depthTest;
	depth.depthWriteEnable = draw.depthTest && !( stateBits & GLS_DEPTHMASK );
	if ( stateBits & GLS_DEPTHFUNC_EQUAL ) {
		depth.depthFunc = nvrhi::ComparisonFunc::Equal;
	} else if ( stateBits & GLS_DEPTHFUNC_ALWAYS ) {
		depth.depthFunc = nvrhi::ComparisonFunc::Always;
	} else {
		depth.depthFunc = nvrhi::ComparisonFunc::LessOrEqual;
	}

	nvrhi::BlendState::RenderTarget &blend = desc.renderState.blendState.targets[0];
	blend.srcBlend = SourceBlend( stateBits );
	blend.destBlend = DestBlend( stateBits );
	blend.srcBlendAlpha = blend.srcBlend;
	blend.destBlendAlpha = blend.destBlend;
	if ( !info.colorFormats.empty() && info.colorFormats[0] == SCENE_FORMAT && ( stateBits & GLS_COLORMASK ) != GLS_COLORMASK ) {
		// The alpha channel says how much of the picture behind a scene is covered. It can have values above 1,
		// so it doesn't stay at 1 by itself
		if ( blend.destBlend == nvrhi::BlendFactor::One || ( blend.srcBlend == nvrhi::BlendFactor::DstColor && blend.destBlend == nvrhi::BlendFactor::Zero ) ) {
			blend.srcBlendAlpha = nvrhi::BlendFactor::Zero;
			blend.destBlendAlpha = nvrhi::BlendFactor::One;
		} else if ( blend.srcBlend == nvrhi::BlendFactor::SrcAlpha && blend.destBlend == nvrhi::BlendFactor::InvSrcAlpha ) {
			blend.srcBlendAlpha = nvrhi::BlendFactor::One;
		}
	}
	blend.blendEnable = blend.srcBlend != nvrhi::BlendFactor::One || blend.destBlend != nvrhi::BlendFactor::Zero;
	blend.colorWriteMask = nvrhi::ColorMask( 0 );
	if ( !( stateBits & GLS_REDMASK ) ) {
		blend.colorWriteMask = blend.colorWriteMask | nvrhi::ColorMask::Red;
	}
	if ( !( stateBits & GLS_GREENMASK ) ) {
		blend.colorWriteMask = blend.colorWriteMask | nvrhi::ColorMask::Green;
	}
	if ( !( stateBits & GLS_BLUEMASK ) ) {
		blend.colorWriteMask = blend.colorWriteMask | nvrhi::ColorMask::Blue;
	}
	if ( !( stateBits & GLS_ALPHAMASK ) ) {
		blend.colorWriteMask = blend.colorWriteMask | nvrhi::ColorMask::Alpha;
	}

	pipeline = rb->device->createGraphicsPipeline( desc, info );
	return pipeline;
}

/*
===============================================================================

	Drawing

===============================================================================
*/

/*
================
RB_CreatePicture

Only between frames, because it loses what was drawn
================
*/
static void RB_CreatePicture() {
	const int width = Max( glConfig.vidWidth, 1 );
	const int height = Max( glConfig.vidHeight, 1 );
	if ( rb->target->picture && rb->target->picture->getDesc().width == width && rb->target->picture->getDesc().height == height ) {
		return;
	}

	nvrhi::TextureDesc desc;
	desc.width = width;
	desc.height = height;
	desc.format = nvrhi::Format::RGBA8_UNORM;
	desc.isRenderTarget = true;
	desc.debugName = "Picture";
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	desc.clearValue = nvrhi::Color( 0.0f, 0.0f, 0.0f, 1.0f );
	desc.useClearValue = true;
	rb->target->picture = rb->device->createTexture( desc );

	desc.format = SCENE_FORMAT;
	desc.debugName = "Scene";
	desc.clearValue = nvrhi::Color( 0.0f );
	rb->target->scene = rb->device->createTexture( desc );

	desc.format = nvrhi::Format::D32;
	desc.debugName = "Depth";
	desc.initialState = nvrhi::ResourceStates::DepthWrite;
	desc.clearValue = nvrhi::Color( 1.0f );
	rb->target->depth = rb->device->createTexture( desc );
	desc.useClearValue = false;
	desc.debugName = "Copy of the depth";
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	rb->target->depthCopy.width = width;
	rb->target->depthCopy.height = height;
	rb->target->depthCopy.sampler.linearMin = rb->target->depthCopy.sampler.linearMag = false;
	rb->target->depthCopy.sampler.repeat = TR_CLAMP;
	rb->target->depthCopy.texture = rb->device->createTexture( desc );
	rb->target->pictureFramebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( rb->target->picture ).setDepthAttachment( rb->target->depth ) );
	rb->target->sceneFramebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( rb->target->scene ).setDepthAttachment( rb->target->depth ) );

	backendImage_t sampling;
	sampling.sampler.repeat = TR_CLAMP;
	nvrhi::BindingSetDesc setDesc;
	setDesc.bindings = {
		nvrhi::BindingSetItem::Texture_SRV( 0, rb->target->picture ),
		nvrhi::BindingSetItem::Sampler( 0, RB_GetSampler( sampling ) ),
	};
	rb->target->pictureBindings = rb->device->createBindingSet( setDesc, rb->imageLayouts[1] );
	setDesc.bindings[0] = nvrhi::BindingSetItem::Texture_SRV( 0, rb->target->scene );
	rb->target->sceneBindings = rb->device->createBindingSet( setDesc, rb->imageLayouts[1] );
	RB_CreateSoftShadows();
	RB_CreatePostProcess();
}

/*
================
RB_ShaderFramebuffer

One of those that a shader draws to
================
*/
static nvrhi::IFramebuffer *RB_ShaderFramebuffer( const drawCall_t &draw ) {
	if ( draw.toShadowAtlas ) {
		return rb->shadowFramebuffer;
	}
	switch ( draw.shader ) {
		case SHADER_SOFT_SHADOW:
		case SHADER_SOFT_SHADOW_BLUR:
			return rb->target->sharpSoftShadows.framebuffer;
		case SHADER_BLOOM_START:
		case SHADER_BLOOM_SMALLER:
		case SHADER_BLOOM_LARGER:
			return rb->target->bloom[0].framebuffer;
		case SHADER_SMAA_EDGES:
			return rb->target->edges.framebuffer;
		case SHADER_SMAA_WEIGHTS:
			return rb->target->weights.framebuffer;
		case SHADER_TONE_MAP:
		case SHADER_SMAA_BLEND:
		case SHADER_PICTURE:
			return rb->target->pictureFramebuffer;
		default:
			return rb->target->sceneFramebuffer;
	}
}

/*
================
RB_CopyRectangle
================
*/
void RB_CopyRectangle( drawCall_t &draw, const drawParms_t &parms, float s1, float t1, float s2, float t2 ) {
	const float corners[4][4] = {
		{ -1.0f, 1.0f, s1, t1 },
		{ 1.0f, 1.0f, s2, t1 },
		{ 1.0f, -1.0f, s2, t2 },
		{ -1.0f, -1.0f, s1, t2 },
	};
	const unsigned int indexes[6] = { 0, 1, 2, 0, 2, 3 };

	draw.geometry.firstIndex = (int)rb->indexes.size();
	draw.geometry.numIndexes = 6;
	draw.geometry.firstVertex = (int)rb->vertexes.size();

	for ( int i = 0; i < 4; i++ ) {
		idDrawVert vert;
		vert.Clear();
		vert.xyz.Set( corners[i][0], corners[i][1], 0.0f );
		vert.st.Set( corners[i][2], corners[i][3] );
		rb->vertexes.push_back( vert );
	}
	rb->indexes.insert( rb->indexes.end(), indexes, indexes + 6 );
	RB_AddDrawCall( draw, parms );
}

/*
================
RB_CopyPicture

Copies from the scene during a 3D view, and after one that is only a part of another view, like that of a camera.
The coordinates start at the bottom, and the first row of an image is the bottom one, too
================
*/
void RB_CopyPicture( backendImage_t &image, int imageX, int imageY, int x, int y, int width, int height ) {
	if ( !rb->target->picture || width <= 0 || height <= 0 ) {
		return;
	}
	const nvrhi::Format format = rb->drawingScene ? SCENE_FORMAT : nvrhi::Format::RGBA8_UNORM;
	image.isTarget = true;
	image.isCube = false;
	if ( image.format != format ) {
		image.format = format;
		image.levels.clear();
	}
	if ( !RB_UseImage( image ) || !image.framebuffer ) {
		return;
	}
	const float pictureWidth = (float)rb->target->picture->getDesc().width;
	const float pictureHeight = (float)rb->target->picture->getDesc().height;

	drawParms_t parms;
	RB_InitParms( parms );
	parms.opaque = 1;
	drawCall_t draw;
	draw.framebuffer = image.framebuffer;
	draw.images = rb->drawingScene ? rb->target->sceneBindings : rb->target->pictureBindings;
	draw.viewport = nvrhi::Viewport( (float)imageX, (float)( imageX + width ), (float)imageY, (float)( imageY + height ), 0.0f, 1.0f );
	draw.scissor = nvrhi::Rect( image.width, image.height );
	RB_CopyRectangle( draw, parms, x / pictureWidth, ( pictureHeight - y ) / pictureHeight,
						( x + width ) / pictureWidth, ( pictureHeight - y - height ) / pictureHeight );
}

/*
================
RB_ReserveBuffer
================
*/
static bool RB_ReserveBuffer( nvrhi::BufferHandle &buffer, size_t bytes, nvrhi::BufferDesc desc ) {
	if ( buffer && buffer->getDesc().byteSize >= bytes ) {
		return false;
	}
	size_t size = 65536;
	while ( size < bytes ) {
		size *= 2;
	}
	if ( desc.structStride > 0 ) {
		size -= size % desc.structStride;
		while ( size < bytes ) {
			size += desc.structStride;
		}
	}
	desc.byteSize = size;
	desc.keepInitialState = true;
	buffer = rb->device->createBuffer( desc );
	return true;
}

/*
================
RB_UploadBuffer

Returns true if there is a new buffer
================
*/
template< typename type >
static bool RB_UploadBuffer( nvrhi::BufferHandle &buffer, const std::vector<type> &data, const nvrhi::BufferDesc &desc ) {
	const size_t bytes = data.size() * sizeof( type );
	const bool isNew = RB_ReserveBuffer( buffer, bytes, desc );
	if ( bytes > 0 ) {
		rb->commandList->writeBuffer( buffer, data.data(), bytes );
	}
	return isNew;
}

/*
================
RB_HasSameState

True if only the geometry and the parameters are different
================
*/
static bool RB_HasSameState( const drawCall_t &a, const drawCall_t &b ) {
	return !b.clearDepth && !b.copyDepth && !b.clearTexture && b.copyShadowSize == 0 && a.lines == b.lines && a.toScene == b.toScene && a.toShadowAtlas == b.toShadowAtlas && a.toProbe == b.toProbe
			&& a.shader == b.shader && a.stateBits == b.stateBits && a.images == b.images && a.material == b.material && a.framebuffer == b.framebuffer
			&& a.geometry.isStatic == b.geometry.isStatic && a.depthTest == b.depthTest && a.cull == b.cull && a.polygonOffset == b.polygonOffset
			&& a.viewport == b.viewport && a.scissor == b.scissor;
}

/*
================
RB_CanDrawTogether

True if only the parameters are different
================
*/
static bool RB_CanDrawTogether( const drawCall_t &a, const drawCall_t &b ) {
	return a.geometry.firstIndex == b.geometry.firstIndex && a.geometry.numIndexes == b.geometry.numIndexes
			&& a.geometry.firstVertex == b.geometry.firstVertex && RB_HasSameState( a, b );
}

/*
================
RB_BeginPass
================
*/
void RB_BeginPass( const char *name ) {
	if ( !frameProfiler.IsEnabled() ) {
		return;
	}
	if ( !rb->passes.empty() && rb->passes.back().firstDrawCall == rb->drawCalls.size() ) {
		rb->passes.pop_back();		// nothing was drawn in it
	}
	rb->passes.push_back( { name, rb->drawCalls.size() } );
}

/*
================
RB_RecordDrawCalls

Everything since the last time, to the open command list
================
*/
static void RB_RecordDrawCalls() {
	nvrhi::ICommandList *commandList = rb->commandList;
	size_t nextPass = 0;

	if ( !rb->passes.empty() ) {
		rb->graphics->StartTimes( commandList, frameProfiler.GetFrame() );
		rb->graphics->MarkTime( commandList, "Uploads" );
	}

	for ( const imageUpload_t &upload : rb->uploads ) {
		const nvrhi::TextureDesc &desc = upload.texture->getDesc();
		const nvrhi::FormatInfo &format = nvrhi::getFormatInfo( desc.format );
		const size_t numSides = desc.arraySize;
		for ( size_t i = 0; i < upload.levels.size(); i++ ) {
			const size_t level = i / numSides;
			const int blocks = ( Max( (int)( desc.width >> level ), 1 ) + format.blockSize - 1 ) / format.blockSize;
			commandList->writeTexture( upload.texture, (uint32_t)( i % numSides ), (uint32_t)level, upload.levels[i].data(), blocks * format.bytesPerBlock );
		}
	}
	rb->uploads.clear();

	for ( const constantUpload_t &upload : rb->constantUploads ) {
		commandList->writeBuffer( upload.buffer, upload.constants.data(), upload.constants.size() );
	}
	rb->constantUploads.clear();

	if ( !rb->pictureStarted ) {
		commandList->clearTextureFloat( rb->target->picture, nvrhi::AllSubresources, rb->clearColor );
		rb->pictureStarted = true;
	}

	if ( !rb->staticUploads.empty() ) {
		const size_t first = rb->numStaticVertexes - rb->staticUploads.size();
		commandList->writeBuffer( rb->staticVertexBuffer, rb->staticUploads.data(), rb->staticUploads.size() * sizeof( idDrawVert ), first * sizeof( idDrawVert ) );
		rb->staticUploads.clear();
	}

	if ( !rb->drawCalls.empty() ) {
		std::vector<unsigned int> numbers;
		numbers.reserve( rb->drawCalls.size() );
		for ( const drawCall_t &draw : rb->drawCalls ) {
			numbers.push_back( draw.parms );
		}

		RB_UploadBuffer( rb->vertexBuffer, rb->vertexes, nvrhi::BufferDesc().setIsVertexBuffer( true ).setDebugName( "Vertexes" ).setInitialState( nvrhi::ResourceStates::VertexBuffer ) );
		RB_UploadBuffer( rb->indexBuffer, rb->indexes, nvrhi::BufferDesc().setIsIndexBuffer( true ).setDebugName( "Indexes" ).setInitialState( nvrhi::ResourceStates::IndexBuffer ) );
		RB_UploadBuffer( rb->drawNumberBuffer, numbers, nvrhi::BufferDesc().setIsVertexBuffer( true ).setDebugName( "Draw numbers" ).setInitialState( nvrhi::ResourceStates::VertexBuffer ) );
		bool changed = RB_UploadBuffer( rb->parmsBuffer, rb->parms, nvrhi::BufferDesc().setStructStride( sizeof( drawParms_t ) ).setDebugName( "Draw parms" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		changed |= RB_UploadBuffer( rb->interactionParmsBuffer, rb->interactionParms, nvrhi::BufferDesc().setStructStride( sizeof( interactionParms_t ) ).setDebugName( "Interaction parms" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		changed |= RB_UploadBuffer( rb->lightParmsBuffer, rb->lightParms, nvrhi::BufferDesc().setStructStride( sizeof( lightParms_t ) ).setDebugName( "Light parms" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		changed |= RB_UploadBuffer( rb->shadowViewsBuffer, rb->shadowViews, nvrhi::BufferDesc().setStructStride( sizeof( shadowView_t ) ).setDebugName( "Shadow views" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		changed |= RB_UploadBuffer( rb->probeParmsBuffer, rb->probeParms, nvrhi::BufferDesc().setStructStride( sizeof( probeParms_t ) ).setDebugName( "Probe parms" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		changed |= RB_UploadBuffer( rb->clusterGridsBuffer, rb->clusterGrids, nvrhi::BufferDesc().setStructStride( sizeof( clusterGrid_t ) ).setDebugName( "Cluster grids" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		changed |= RB_UploadBuffer( rb->clusterLightsBuffer, rb->clusterLights, nvrhi::BufferDesc().setStructStride( sizeof( unsigned int ) ).setDebugName( "Lights of the clusters" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) );
		if ( changed || !rb->parmsBindings || rb->boundSoftShadows != rb->target->softShadows[0].texture ) {
			rb->boundSoftShadows = rb->target->softShadows[0].texture;
			nvrhi::BindingSetDesc desc;
			desc.bindings = {
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 0, rb->parmsBuffer ),
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 1, rb->interactionParmsBuffer ),
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 2, rb->shadowViewsBuffer ),
				nvrhi::BindingSetItem::Texture_SRV( 3, rb->shadowAtlas ),
				nvrhi::BindingSetItem::Sampler( 0, rb->shadowSampler ),
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 4, rb->probeParmsBuffer ),
				nvrhi::BindingSetItem::Texture_SRV( 5, rb->probeReflections ),
				nvrhi::BindingSetItem::Texture_SRV( 6, rb->probeLight ),
				nvrhi::BindingSetItem::Sampler( 1, rb->probeSampler ),
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 7, rb->lightParmsBuffer ),
				nvrhi::BindingSetItem::Texture_SRV( 8, rb->cachedShadows ),
				nvrhi::BindingSetItem::Texture_SRV( 9, rb->areaMatrixTable ),
				nvrhi::BindingSetItem::Texture_SRV( 10, rb->areaAmountTable ),
				nvrhi::BindingSetItem::Sampler( 2, rb->tableSampler ),
				nvrhi::BindingSetItem::Texture_SRV( 11, rb->target->softShadows[0].texture ),
				nvrhi::BindingSetItem::Texture_SRV( 12, rb->target->softShadows[1].texture ),
				nvrhi::BindingSetItem::Texture_SRV( 13, rb->target->depthCopy.texture ),
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 14, rb->clusterGridsBuffer ),
				nvrhi::BindingSetItem::StructuredBuffer_SRV( 15, rb->clusterLightsBuffer ),
				nvrhi::BindingSetItem::Texture_SRV( 16, rb->lightImages ),
				nvrhi::BindingSetItem::Sampler( 3, rb->lightImageSampler ),
			};
			rb->parmsBindings = rb->device->createBindingSet( desc, rb->parmsLayout );
			// anything that isn't a depth buffer works here
			desc.bindings[14] = nvrhi::BindingSetItem::Texture_SRV( 11, rb->areaAmountTable );
			desc.bindings[15] = nvrhi::BindingSetItem::Texture_SRV( 12, rb->areaAmountTable );
			desc.bindings[16] = nvrhi::BindingSetItem::Texture_SRV( 13, rb->noShadowAtlas );
			rb->softShadowParmsBindings = rb->device->createBindingSet( desc, rb->parmsLayout );
			desc.bindings[3] = nvrhi::BindingSetItem::Texture_SRV( 3, rb->noShadowAtlas );
			desc.bindings[6] = nvrhi::BindingSetItem::Texture_SRV( 5, rb->noProbes );
			desc.bindings[7] = nvrhi::BindingSetItem::Texture_SRV( 6, rb->noProbes );
			desc.bindings[10] = nvrhi::BindingSetItem::Texture_SRV( 8, rb->noShadowAtlas );
			desc.bindings[19] = nvrhi::BindingSetItem::Texture_SRV( 16, rb->noLightImages );
			rb->shadowParmsBindings = rb->device->createBindingSet( desc, rb->parmsLayout );
		}
	}

	// Setting the state costs more time than drawing, even if it's the same one again. Whatever isn't a draw call
	// ends it
	const drawCall_t *current = NULL;
	for ( size_t i = 0; i < rb->drawCalls.size(); ) {
		if ( nextPass < rb->passes.size() && rb->passes[nextPass].firstDrawCall == i ) {
			rb->graphics->MarkTime( commandList, rb->passes[nextPass].name );
			nextPass++;
			current = NULL;
		}
		const size_t passEnd = nextPass < rb->passes.size() ? rb->passes[nextPass].firstDrawCall : rb->drawCalls.size();
		const drawCall_t &draw = rb->drawCalls[i];
		if ( draw.clearDepth ) {
			commandList->clearDepthStencilTexture( draw.toShadowAtlas ? rb->shadowAtlas : rb->target->depth, nvrhi::AllSubresources, true, 1.0f, false, 0 );
			current = NULL;
			i++;
			continue;
		}
		if ( draw.copyDepth ) {
			commandList->copyTexture( rb->target->depthCopy.texture, nvrhi::TextureSlice(), rb->target->depth, nvrhi::TextureSlice() );
			current = NULL;
			i++;
			continue;
		}

		if ( draw.copyShadowSize > 0 ) {
			nvrhi::TextureSlice from, to;
			from.x = draw.copyFrom[0];
			from.y = draw.copyFrom[1];
			to.x = draw.copyTo[0];
			to.y = draw.copyTo[1];
			from.width = from.height = to.width = to.height = draw.copyShadowSize;
			commandList->copyTexture( rb->shadowAtlas, to, rb->cachedShadows, from );
			current = NULL;
			i++;
			continue;
		}

		if ( draw.clearTexture ) {
			commandList->clearTextureFloat( draw.clearTexture, nvrhi::AllSubresources, nvrhi::Color( 0.0f ) );
			current = NULL;
			i++;
			continue;
		}

		size_t numInstances = 1;
		while ( i + numInstances < passEnd && RB_CanDrawTogether( draw, rb->drawCalls[i + numInstances] ) ) {
			numInstances++;
		}

		if ( current == NULL || !RB_HasSameState( *current, draw ) ) {
			nvrhi::IFramebuffer *framebuffer = draw.framebuffer ? draw.framebuffer : draw.toShadowAtlas ? rb->shadowFramebuffer
												: draw.toScene ? rb->target->sceneFramebuffer : rb->target->pictureFramebuffer;
			nvrhi::GraphicsState state;
			state.pipeline = RB_GetPipeline( draw, framebuffer );
			if ( state.pipeline == NULL ) {
				i += numInstances;
				current = NULL;
				continue;
			}
			state.framebuffer = framebuffer;
			state.viewport.addViewport( draw.viewport ).addScissorRect( draw.scissor );
			state.bindings = { draw.toShadowAtlas || draw.toProbe ? rb->shadowParmsBindings
								: draw.shader == SHADER_SOFT_SHADOW || draw.shader == SHADER_SOFT_SHADOW_BLUR ? rb->softShadowParmsBindings
								: rb->parmsBindings, draw.images };
			if ( draw.material ) {
				state.bindings.push_back( draw.material );
			}
			state.vertexBuffers = {
				nvrhi::VertexBufferBinding().setBuffer( draw.geometry.isStatic ? rb->staticVertexBuffer : rb->vertexBuffer ).setSlot( 0 ),
				nvrhi::VertexBufferBinding().setBuffer( rb->drawNumberBuffer ).setSlot( 1 ),
			};
			state.indexBuffer = nvrhi::IndexBufferBinding().setBuffer( rb->indexBuffer ).setFormat( nvrhi::Format::R32_UINT );
			commandList->setGraphicsState( state );
			current = &draw;
		}
		commandList->drawIndexed( nvrhi::DrawArguments().setVertexCount( draw.geometry.numIndexes ).setInstanceCount( (uint32_t)numInstances )
									.setStartIndexLocation( draw.geometry.firstIndex ).setStartVertexLocation( draw.geometry.firstVertex )
									.setStartInstanceLocation( (uint32_t)i ) );
		backEnd.pc.c_drawElements++;		// for r_showPrimitives
		backEnd.pc.c_drawIndexes += draw.geometry.numIndexes * (int)numInstances;
		i += numInstances;
	}

	if ( !rb->passes.empty() ) {
		rb->graphics->MarkTime( commandList, NULL );
		rb->passes.clear();
	}

	rb->vertexes.clear();
	rb->indexes.clear();
	rb->vertexesInFrame.clear();
	rb->indexesInFrame.clear();
	rb->parms.clear();
	rb->interactionParms.clear();
	rb->lightParms.clear();
	rb->shadowViews.clear();
	rb->clusterGrids.clear();
	rb->clusterLights.clear();
	rb->probeParms.clear();
	RB_StartProbes();
	rb->drawCalls.clear();
	rb->frameNum++;
	rb->materialsInFrame.clear();
	RB_FreeUnusedImageSets();
	RB_FreeUnusedMaterials();
	RB_CheckStaticVertexes();
}

/*
================
RB_CheckDevice

Doesn't return if the graphics system has stopped working
================
*/
static void RB_CheckDevice() {
	const std::string messages = graphicsMessages.TakeNewTexts();
	if ( !messages.empty() ) {
		common->Printf( "%s", messages.c_str() );
	}
	if ( rb->graphics->HasFailed() ) {
		common->FatalError( "%s", rb->graphics->GetFailure().c_str() );
	}
}

/*
================
RB_ReadPicture

Waits for the graphics card, so this is only for screenshots. The first row is the bottom one, and rows
start at a multiple of 4 bytes
================
*/
void RB_ReadPicture( int x, int y, int width, int height, int bytesPerPixel, byte *pixels ) {
	const int rowBytes = ( width * bytesPerPixel + 3 ) & ~3;
	memset( pixels, 0, rowBytes * height );
	if ( rb->graphics->HasFailed() || !rb->target->picture ) {
		return;
	}

	rb->graphics->Guard( [&]() {
		nvrhi::TextureDesc desc = rb->target->picture->getDesc();
		const nvrhi::StagingTextureHandle staging = rb->device->createStagingTexture( desc, nvrhi::CpuAccessMode::Read );
		rb->commandList->open();
		if ( !rb->drawCalls.empty() ) {
			RB_RecordDrawCalls();
		}
		rb->commandList->copyTexture( staging, nvrhi::TextureSlice(), rb->target->picture, nvrhi::TextureSlice() );
		rb->commandList->close();
		rb->graphics->Execute( rb->commandList );
		if ( !rb->graphics->WaitForIdle() ) {
			return;
		}

		size_t rowPitch = 0;
		const byte *data = (const byte *)rb->device->mapStagingTexture( staging, nvrhi::TextureSlice(), nvrhi::CpuAccessMode::Read, &rowPitch );
		if ( data == NULL ) {
			return;
		}
		for ( int row = 0; row < height; row++ ) {
			const int pictureY = (int)desc.height - 1 - ( y + row );
			if ( pictureY < 0 || pictureY >= (int)desc.height ) {
				continue;
			}
			for ( int column = 0; column < width && x + column < (int)desc.width; column++ ) {
				memcpy( pixels + row * rowBytes + column * bytesPerPixel, data + pictureY * rowPitch + ( x + column ) * 4, bytesPerPixel );
			}
		}
		rb->device->unmapStagingTexture( staging );
	} );
	RB_CheckDevice();
}

/*
================
RB_Rectangle
================
*/
nvrhi::Rect RB_Rectangle( int x, int y, int width, int height ) {
	const int pictureWidth = rb->target->picture->getDesc().width;
	const int pictureHeight = rb->target->picture->getDesc().height;
	nvrhi::Rect rect;
	rect.minX = idMath::ClampInt( 0, pictureWidth, x );
	rect.maxX = idMath::ClampInt( rect.minX, pictureWidth, x + width );
	rect.minY = idMath::ClampInt( 0, pictureHeight, pictureHeight - y - height );
	rect.maxY = idMath::ClampInt( rect.minY, pictureHeight, pictureHeight - y );
	return rect;
}

/*
================
idRenderBackend::DrawImGui
================
*/
void idRenderBackend::DrawImGui( const ImDrawData *drawData ) {
#ifndef IMGUI_DISABLE
	const ImVec2 position = drawData->DisplayPos;
	const ImVec2 size = drawData->DisplaySize;
	const ImVec2 scale = drawData->FramebufferScale;
	if ( !rb->target->picture || size.x <= 0.0f || size.y <= 0.0f ) {
		return;
	}
	const int pictureHeight = rb->target->picture->getDesc().height;
	RB_BeginPass( "ImGui windows" );

	drawParms_t parms;
	RB_InitParms( parms );
	parms.mvp[0] = 2.0f / size.x;
	parms.mvp[5] = -2.0f / size.y;
	parms.mvp[12] = -1.0f - position.x * parms.mvp[0];
	parms.mvp[13] = 1.0f - position.y * parms.mvp[5];
	parms.vertexColor = VERTEXCOLOR_MODULATE;

	for ( const ImDrawList *list : drawData->CmdLists ) {
		const int firstVertex = (int)rb->vertexes.size();
		const int firstIndex = (int)rb->indexes.size();
		for ( const ImDrawVert &vert : list->VtxBuffer ) {
			idDrawVert vertex;
			vertex.Clear();
			vertex.xyz.Set( vert.pos.x, vert.pos.y, 0.0f );
			vertex.st.Set( vert.uv.x, vert.uv.y );
			memcpy( vertex.color, &vert.col, sizeof( vertex.color ) );
			rb->vertexes.push_back( vertex );
		}
		for ( const ImDrawIdx index : list->IdxBuffer ) {
			rb->indexes.push_back( index );
		}
		for ( const ImDrawCmd &cmd : list->CmdBuffer ) {
			const auto image = rb->images.find( (int)cmd.GetTexID() );
			if ( cmd.UserCallback != NULL || image == rb->images.end() || image->second.isCube || !RB_UseImage( image->second ) ) {
				continue;
			}
			const int x = (int)( ( cmd.ClipRect.x - position.x ) * scale.x );
			const int y = (int)( ( cmd.ClipRect.y - position.y ) * scale.y );
			const int x2 = (int)( ( cmd.ClipRect.z - position.x ) * scale.x );
			const int y2 = (int)( ( cmd.ClipRect.w - position.y ) * scale.y );

			drawCall_t draw;
			draw.images = RB_GetImageBindings( image->second );
			draw.stateBits = GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA;
			draw.viewport = nvrhi::Viewport( size.x * scale.x, size.y * scale.y );
			draw.scissor = RB_Rectangle( x, pictureHeight - y2, x2 - x, y2 - y );
			if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
				continue;
			}
			draw.geometry.firstIndex = firstIndex + cmd.IdxOffset;
			draw.geometry.numIndexes = cmd.ElemCount;
			draw.geometry.firstVertex = firstVertex + cmd.VtxOffset;
			RB_AddDrawCall( draw, parms );
		}
	}
#endif
}

/*
================
RB_UpdateProfiler

After a frame was shown
================
*/
static void RB_UpdateProfiler() {
	static const struct {
		const char *	step;				// the names of idWatchedStep
		const char *	name;
		profileWait_t	wait;
	} steps[] = {
		{ "wait for the GPU", "Wait for the graphics card", PROFILE_WAIT_GPU },
		{ "next image", "Wait for the window", PROFILE_WAIT_DISPLAY },
		{ "record the frame", "Record commands", PROFILE_WORK },
		{ "submit", "Submit", PROFILE_WORK },
		{ "present", "Present", PROFILE_WAIT_DISPLAY },
	};
	static bool wasEnabled = false;

	if ( frameProfiler.IsEnabled() ) {
		for ( const auto &step : steps ) {
			const double milliseconds = Watchdog_TakeTime( step.step );
			// the first ones are from the whole time before
			if ( wasEnabled ) {
				frameProfiler.AddTime( step.name, step.wait, milliseconds );
			}
		}
		int frame = 0;
		std::vector<idGraphicsDevice::gpuTime_t> times;
		while ( !rb->graphics->HasFailed() && rb->graphics->ReadTimes( frame, times ) ) {
			for ( const idGraphicsDevice::gpuTime_t &time : times ) {
				frameProfiler.AddGpuTime( frame, time.name, time.milliseconds );
				RB_UpdateLightingTest( time.name, time.milliseconds );
			}
			RB_FinishLightingTestFrame();
		}
	}
	wasEnabled = frameProfiler.IsEnabled();
}

/*
================
RB_ShowPicture

Ends the frame
================
*/
static void RB_ShowPicture() {
	rb->graphics->Guard( []() {
		nvrhi::IFramebuffer *framebuffer = NULL;
		if ( rb->target->viewport ) {
			framebuffer = rb->target->viewport->BeginFrame( glConfig.vidWidth, glConfig.vidHeight, GLimp_GetSwapInterval() != 0 );
		}
		if ( rb->graphics->HasFailed() ) {
			return;
		}
		if ( framebuffer != NULL ) {
			const nvrhi::FramebufferInfoEx &info = framebuffer->getFramebufferInfo();
			drawParms_t parms;
			RB_InitParms( parms );
			parms.brightness = r_brightness.GetFloat();
			parms.gammaExponent = 1.0f / Max( r_gamma.GetFloat(), 0.01f );
			drawCall_t draw;
			draw.shader = SHADER_PICTURE;
			draw.framebuffer = framebuffer;
			draw.images = rb->target->pictureBindings;
			draw.viewport = info.getViewport();
			draw.scissor = nvrhi::Rect( info.width, info.height );
			RB_BeginPass( "Copy to the window" );
			RB_CopyRectangle( draw, parms, 0.0f, 0.0f, 1.0f, 1.0f );
		}
		{
			idWatchedStep step( "record the frame" );
			rb->commandList->open();
			RB_RecordDrawCalls();
			rb->commandList->close();
		}
		if ( framebuffer != NULL ) {
			rb->target->viewport->EndFrame( rb->commandList );
		} else {
			// for example if the window is minimized. Images can still be uploaded or copied
			rb->graphics->Execute( rb->commandList );
			rb->graphics->WaitForIdle();
			rb->device->runGarbageCollection();
		}
	} );
	RB_CheckDevice();
	RB_UpdateProfiler();
	rb->pictureStarted = false;
	rb->pictureUsed = false;
	RB_CreatePicture();
	RB_CreateShadowAtlas();
}

/*
================
idRenderBackend::ExecuteBackEndCommands
================
*/
void idRenderBackend::ExecuteBackEndCommands( const void *cmds ) {
	if ( rb->graphics->HasFailed() ) {
		return;		// while the error message is shown
	}
	if ( !rb->pictureStarted && rb->drawCalls.empty() ) {
		RB_CreatePicture();
		RB_CreateShadowAtlas();
		RB_CreateProbes();
	}
	// the memory can have been used for something else since then
	rb->vertexesInFrame.clear();
	rb->indexesInFrame.clear();

	for ( const emptyCommand_t *cmd = (const emptyCommand_t *)cmds; cmd != NULL; cmd = (const emptyCommand_t *)cmd->next ) {
		switch ( cmd->commandId ) {
			case RC_NOP:
				break;
			case RC_DRAW_VIEW:
				RB_RestoreLockedView( ( (const drawSurfsCommand_t *)cmd )->viewDef );
				RB_DrawView( ( (const drawSurfsCommand_t *)cmd )->viewDef );
				break;
			case RC_SET_BUFFER: {
				idVec3 color( 0.0f, 0.0f, 0.0f );
				RB_GetClearColor( color );
				rb->clearColor = nvrhi::Color( color[0], color[1], color[2], 1.0f );
				backEnd.frameCount = ( (const setBufferCommand_t *)cmd )->frameCount;
				break;
			}
			case RC_SWAP_BUFFERS:
				rb->drawingScene = false;
				rb->sceneStarted = false;
				RB_DrawAllImages();
				D3::ImGuiHooks::EndFrame();
				RB_ShowPicture();
				break;
			case RC_CAPTURE_PROBE: {
				const captureProbeCommand_t *capture = (const captureProbeCommand_t *)cmd;
				RB_CaptureProbe( capture->slot, capture->side, capture->size );
				break;
			}
			case RC_COPY_RENDER: {
				const copyRenderCommand_t *copy = (const copyRenderCommand_t *)cmd;
				if ( copy->image != NULL && !r_skipCopyTexture.GetBool() ) {
					copy->image->CopyFramebuffer( copy->x, copy->y, copy->imageWidth, copy->imageHeight, false );
				}
				break;
			}
			default:
				common->Error( "idRenderBackend::ExecuteBackEndCommands: bad commandId" );
				break;
		}
	}
}

/*
===============================================================================

	Starting and stopping

===============================================================================
*/

/*
================
idRenderBackend::GetRenderer
================
*/
const char *idRenderBackend::GetRenderer() const {
	return rb != NULL ? rb->graphics->GetName().c_str() : "";
}

/*
================
idRenderBackend::SetStartError
================
*/
void idRenderBackend::SetStartError( const char *error ) {
	startError = error;
}

/*
================
idRenderBackend::GetStartError
================
*/
const char *idRenderBackend::GetStartError() const {
	return startError.c_str();
}

/*
================
RB_CreateObjects

What doesn't depend on the window's size or on images
================
*/
static bool RB_CreateObjects( std::string &error ) {
	rb->commandList = rb->device->createCommandList();

	// these have to match the bindings in the shaders
	nvrhi::BindingLayoutDesc layoutDesc;
	layoutDesc.visibility = nvrhi::ShaderType::AllGraphics;
	layoutDesc.registerSpaceIsDescriptorSet = true;
	layoutDesc.bindings = { nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 0 ), nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 1 ),
							nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 2 ), nvrhi::BindingLayoutItem::Texture_SRV( 3 ), nvrhi::BindingLayoutItem::Sampler( 0 ),
							nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 4 ), nvrhi::BindingLayoutItem::Texture_SRV( 5 ),
							nvrhi::BindingLayoutItem::Texture_SRV( 6 ), nvrhi::BindingLayoutItem::Sampler( 1 ),
							nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 7 ), nvrhi::BindingLayoutItem::Texture_SRV( 8 ),
							nvrhi::BindingLayoutItem::Texture_SRV( 9 ), nvrhi::BindingLayoutItem::Texture_SRV( 10 ), nvrhi::BindingLayoutItem::Sampler( 2 ),
							nvrhi::BindingLayoutItem::Texture_SRV( 11 ), nvrhi::BindingLayoutItem::Texture_SRV( 12 ), nvrhi::BindingLayoutItem::Texture_SRV( 13 ),
							nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 14 ), nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 15 ),
							nvrhi::BindingLayoutItem::Texture_SRV( 16 ), nvrhi::BindingLayoutItem::Sampler( 3 ) };
	rb->parmsLayout = rb->device->createBindingLayout( layoutDesc );
	layoutDesc.registerSpace = 1;
	layoutDesc.visibility = nvrhi::ShaderType::Pixel;
	layoutDesc.bindings.clear();
	for ( int i = 0; i < MAX_SHADER_IMAGES; i++ ) {
		layoutDesc.bindings.push_back( nvrhi::BindingLayoutItem::Texture_SRV( i ) );
		layoutDesc.bindings.push_back( nvrhi::BindingLayoutItem::Sampler( i ) );
		rb->imageLayouts[i + 1] = rb->device->createBindingLayout( layoutDesc );
	}

	if ( !RB_LoadShaders( error ) ) {
		return false;
	}
	RB_CheckStaticVertexes();
	RB_CreateLightImages();

	rb->areaMatrixTable = RB_CreateLookupImage( "Area light matrices", LTC_TABLE_SIZE, LTC_TABLE_SIZE, nvrhi::Format::RGBA16_FLOAT, (const byte *)ltcMatrixTable, sizeof( ltcMatrixTable ) );
	rb->areaAmountTable = RB_CreateLookupImage( "Area light amounts", LTC_TABLE_SIZE, LTC_TABLE_SIZE, nvrhi::Format::RGBA16_FLOAT, (const byte *)ltcAmountTable, sizeof( ltcAmountTable ) );
	rb->tableSampler = rb->device->createSampler( nvrhi::SamplerDesc().setAllFilters( true ).setMipFilter( false ).setAllAddressModes( nvrhi::SamplerAddressMode::Clamp ) );

	const uint32_t stride = sizeof( idDrawVert );
	const nvrhi::VertexAttributeDesc attributes[] = {
		nvrhi::VertexAttributeDesc().setName( "POSITION" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( idDrawVert, xyz ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "TEXCOORD" ).setFormat( nvrhi::Format::RG32_FLOAT ).setOffset( offsetof( idDrawVert, st ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "NORMAL" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( idDrawVert, normal ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "TANGENT" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( idDrawVert, tangents ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "BITANGENT" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( idDrawVert, tangents ) + sizeof( idVec3 ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "COLOR" ).setFormat( nvrhi::Format::RGBA8_UNORM ).setOffset( offsetof( idDrawVert, color ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "DRAW" ).setFormat( nvrhi::Format::R32_UINT ).setBufferIndex( 1 ).setElementStride( sizeof( unsigned int ) ).setIsInstanced( true ),
	};
	rb->inputLayout = rb->device->createInputLayout( attributes, sizeof( attributes ) / sizeof( attributes[0] ) );
	return true;
}

/*
================
RB_CreateViewport
================
*/
static bool RB_CreateViewport( renderTarget_t &target, const renderWindow_t &window, std::string &error ) {
	graphicsWindow_t graphicsWindow;
	graphicsWindow.handle = window.handle;
	graphicsWindow.keepVulkanSurface = window.keepVulkanSurface;
	if ( window.createVulkanSurface != NULL ) {
		graphicsWindow.createVulkanSurface = [&window]( void *vulkanInstance ) {
			return window.createVulkanSurface( vulkanInstance, window.owner );
		};
	}
	target.viewport.reset( rb->graphics->CreateViewport( graphicsWindow, error ) );
	return target.viewport != NULL;
}

/*
================
idRenderBackend::AddWindow
================
*/
int idRenderBackend::AddWindow( const renderWindow_t &window ) {
	if ( rb == NULL || rb->graphics->HasFailed() ) {
		return -1;
	}
	std::string	error;
	bool		created = false;
	const int	number = ++rb->lastWindow;

	rb->graphics->Guard( [&]() {
		created = RB_CreateViewport( rb->targets[number], window, error );
	} );
	RB_CheckDevice();
	if ( !created ) {
		common->Warning( "Can't draw to a window: %s", error.c_str() );
		rb->targets.erase( number );
		return -1;
	}
	return number;
}

/*
================
idRenderBackend::RemoveWindow
================
*/
void idRenderBackend::RemoveWindow( int number ) {
	if ( rb == NULL ) {
		return;
	}
	const auto found = rb->targets.find( number );
	if ( number == 0 || found == rb->targets.end() ) {
		return;
	}
	if ( rb->target == &found->second ) {
		UseWindow( 0 );
	}
	rb->graphics->Guard( [&]() { found->second.viewport.reset(); } );
	if ( rb->graphics->HasFailed() ) {
		// the driver can still be using it
		(void)found->second.viewport.release();
		return;
	}
	rb->targets.erase( found );
}

/*
================
idRenderBackend::UseWindow
================
*/
void idRenderBackend::UseWindow( int number ) {
	if ( rb == NULL ) {
		return;
	}
	const auto found = rb->targets.find( number );
	if ( found != rb->targets.end() ) {
		rb->target = &found->second;
	}
}

/*
================
idRenderBackend::Init
================
*/
bool idRenderBackend::Init( const renderWindow_t &window ) {
	static bool watchdogStarted = false;
	if ( !watchdogStarted ) {
		// ends the program instead of leaving a frozen one if a driver never returns
		Watchdog_Start();
		watchdogStarted = true;
	}
	cmdSystem->AddCommand( "reloadShaders", R_ReloadShaders_f, CMD_FL_RENDERER, "compiles the shaders again" );
	RB_InitClusters();
	// they are printed to the console instead
	graphicsMessages.printToStderr = false;

	graphicsDeviceParms_t parms;
	parms.validation = r_graphicsValidation.GetBool();
	parms.vulkanInstanceExtensions.assign( window.vulkanExtensions, window.vulkanExtensions + window.numVulkanExtensions );
	if ( window.vulkanLibrary != NULL ) {
		parms.vulkanLibrary = window.vulkanLibrary;
	}

	common->Printf( "Initializing Vulkan\n" );
	std::string error;
	bool started = false;
	rb = state = new renderBackendState_t;
	{
		idWatchedStep step( "start the graphics system", 60 );
		rb->graphics.reset( idGraphicsDevice::Create( parms, error ) );
		if ( rb->graphics ) {
			rb->graphics->Guard( [&]() {
				rb->device = rb->graphics->GetDevice();
				rb->target = &rb->targets[0];
				const bool hasWindow = window.handle != NULL || window.createVulkanSurface != NULL;
				if ( ( !hasWindow || RB_CreateViewport( *rb->target, window, error ) ) && RB_CreateObjects( error ) ) {
					RB_CreatePicture();
					RB_CreateShadowAtlas();
					RB_CreateProbes();
					// some drivers only read the shaders now
					started = true;
					for ( int i = 0; i < NUM_SHADERS && started; i++ ) {
						if ( i >= SHADER_MATERIAL_DEPTH && i <= SHADER_MATERIAL_CLUSTERED ) {
							continue;		// their pixel shaders are in the material models
						}
						drawCall_t draw;
						draw.shader = (shader_t)i;
						if ( i == SHADER_SHADOW || i == SHADER_SHADOW_TEST ) {
							RB_InitShadowDrawCall( draw, draw.shader );
						}
						if ( RB_GetPipeline( draw, RB_ShaderFramebuffer( draw ) ) == NULL ) {
							error = va( "The graphics driver can't use %s in shaders/%s.slang", shaderSources[i].pixelShader != NULL ? shaderSources[i].pixelShader : shaderSources[i].vertexShader, shaderSources[i].module );
							started = false;
						}
					}
				}
			} );
			if ( rb->graphics->HasFailed() ) {
				started = false;
				error = rb->graphics->GetFailure();
			}
		}
	}

	const std::string messages = graphicsMessages.TakeNewTexts();
	if ( !messages.empty() ) {
		common->Printf( "%s", messages.c_str() );
	}
	if ( !started ) {
		SetStartError( error.c_str() );
		common->Warning( "Can't use Vulkan: %s", error.c_str() );
		Shutdown();
		return false;
	}
	Watchdog_SetReport( rb->graphics->GetReport() );
	common->Printf( "%s%s", rb->graphics->GetReport().c_str(), va( "Shader compiler: Slang %s, %d shaders were new or changed\n", shaderCompiler.GetVersion().c_str(), shaderCompiler.GetNumCompiled() ) );
	return true;
}

/*
================
idRenderBackend::Shutdown
================
*/
void idRenderBackend::Shutdown() {
	if ( state == NULL ) {
		return;
	}
	RB_ShutdownShadowMaps();
	RB_ShutdownProbes();
	RB_ShutdownClusters();
	RB_ShutdownPostProcess();
	// nothing can be freed safely after the graphics system has stopped working
	if ( !rb->graphics || ( !rb->graphics->HasFailed() && rb->graphics->WaitForIdle() ) ) {
		delete state;
	}
	rb = state = NULL;
}
