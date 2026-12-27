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

#include "RenderTestScene.h"
#include "Watchdog.h"

#include <nvrhi/utils.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>

static const float PI = 3.14159265f;

/*
===============================================================================

	Math

===============================================================================
*/

static vec3_t operator+( const vec3_t &a, const vec3_t &b ) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static vec3_t operator-( const vec3_t &a, const vec3_t &b ) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static vec3_t operator*( const vec3_t &a, float b ) { return { a.x * b, a.y * b, a.z * b }; }
static float Dot( const vec3_t &a, const vec3_t &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static vec3_t Cross( const vec3_t &a, const vec3_t &b ) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static vec3_t Normalize( const vec3_t &a ) { return a * ( 1.0f / std::sqrt( std::max( Dot( a, a ), 1e-12f ) ) ); }

/*
================
Multiply
================
*/
static matrix_t Multiply( const matrix_t &a, const matrix_t &b ) {
	matrix_t result;
	for ( int i = 0; i < 4; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			result.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
		}
	}
	return result;
}

/*
================
Transform

Rotation around the z axis, scale and translation
================
*/
static matrix_t Transform( const vec3_t &origin, float angle, float scale ) {
	const float s = std::sin( angle ) * scale;
	const float c = std::cos( angle ) * scale;
	return { { { c, -s, 0.0f, origin.x }, { s, c, 0.0f, origin.y }, { 0.0f, 0.0f, scale, origin.z }, { 0.0f, 0.0f, 0.0f, 1.0f } } };
}

/*
================
ViewProjection

Depth from 0 to 1, which both graphics systems use
================
*/
static matrix_t ViewProjection( const vec3_t &eye, const vec3_t &target, float fov, float aspect, float zNear, float zFar ) {
	const vec3_t forward = Normalize( target - eye );
	const vec3_t up = std::fabs( forward.z ) > 0.999f ? vec3_t{ 0.0f, 1.0f, 0.0f } : vec3_t{ 0.0f, 0.0f, 1.0f };
	const vec3_t right = Normalize( Cross( forward, up ) );
	const vec3_t realUp = Cross( right, forward );
	const float y = 1.0f / std::tan( fov * PI / 360.0f );
	const float x = y / aspect;
	const float z = zFar / ( zFar - zNear );

	const matrix_t view = { { { right.x, right.y, right.z, -Dot( right, eye ) },
							{ realUp.x, realUp.y, realUp.z, -Dot( realUp, eye ) },
							{ forward.x, forward.y, forward.z, -Dot( forward, eye ) },
							{ 0.0f, 0.0f, 0.0f, 1.0f } } };
	const matrix_t projection = { { { x, 0.0f, 0.0f, 0.0f }, { 0.0f, y, 0.0f, 0.0f }, { 0.0f, 0.0f, z, -zNear * z }, { 0.0f, 0.0f, 1.0f, 0.0f } } };
	return Multiply( projection, view );
}

/*
================
SetVector
================
*/
static void SetVector( float *out, const vec3_t &v, float w ) {
	out[0] = v.x;
	out[1] = v.y;
	out[2] = v.z;
	out[3] = w;
}

/*
===============================================================================

	Meshes

===============================================================================
*/

/*
================
idTestScene::AddGrid

Bends a grid into a shape. The function fills a vertex for coordinates from 0 to 1, and the rows
have to go counterclockwise around the columns when they are seen from outside
================
*/
template<typename function_t>
void idTestScene::AddGrid( mesh_t &mesh, int columns, int rows, function_t point ) {
	const uint32_t first = (uint32_t)vertexes.size();

	for ( int row = 0; row <= rows; row++ ) {
		for ( int column = 0; column <= columns; column++ ) {
			vertex_t vertex = {};
			point( (float)column / columns, (float)row / rows, vertex );
			vertexes.push_back( vertex );
		}
	}
	mesh.firstIndex = (uint32_t)indexes.size();
	for ( int row = 0; row < rows; row++ ) {
		for ( int column = 0; column < columns; column++ ) {
			const uint32_t a = first + row * ( columns + 1 ) + column;
			const uint32_t b = a + columns + 1;
			for ( const uint32_t index : { a, a + 1, b + 1, a, b + 1, b } ) {
				indexes.push_back( index );
			}
		}
	}
	mesh.numIndexes = (uint32_t)indexes.size() - mesh.firstIndex;
}

/*
================
idTestScene::AddBox

The size is from the center to the sides
================
*/
void idTestScene::AddBox( mesh_t &mesh, float x, float y, float z, float texScale ) {
	const uint32_t firstIndex = (uint32_t)indexes.size();

	for ( int side = 0; side < 6; side++ ) {
		const float sign = side & 1 ? -1.0f : 1.0f;
		const int axis = side / 2;
		const vec3_t normal = { axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f };
		const vec3_t s = axis == 2 ? vec3_t{ 1.0f, 0.0f, 0.0f } : vec3_t{ 0.0f, 0.0f, 1.0f };
		const vec3_t t = Cross( normal, s );
		AddGrid( mesh, 1, 1, [&]( float u, float v, vertex_t &vertex ) {
			const vec3_t p = normal + s * ( u * 2.0f - 1.0f ) + t * ( v * 2.0f - 1.0f );
			vertex.position = { p.x * x, p.y * y, p.z * z };
			vertex.normal = normal;
			vertex.texCoord[0] = u * texScale;
			vertex.texCoord[1] = v * texScale;
		} );
	}
	mesh.firstIndex = firstIndex;
	mesh.numIndexes = (uint32_t)indexes.size() - firstIndex;
}

/*
===============================================================================

	idTestScene

===============================================================================
*/

/*
================
idTestScene::CreateShader
================
*/
bool idTestScene::CreateShader( nvrhi::ShaderHandle &shader, nvrhi::ShaderType type, const char *module, const char *entryPoint, std::string &error ) {
	shaderCode_t code;
	if ( !compiler->CompileEngineShader( module, entryPoint, code, error ) ) {
		return false;
	}
	shader = device->createShader( nvrhi::ShaderDesc().setShaderType( type ).setEntryName( entryPoint ).setDebugName( entryPoint ), code.data(), code.size() );
	if ( !shader ) {
		error = std::string( "The driver doesn't accept the shader " ) + entryPoint;
	}
	return shader != NULL;
}

/*
================
idTestScene::CreateTexture

A checkerboard in the BC1 format, which most of the engine's textures use
================
*/
void idTestScene::CreateTexture( nvrhi::ICommandList *commandList ) {
	const int SIZE = 256;
	const int MIP_LEVELS = 7;		// down to one block
	const uint16_t colors[3] = { 0xFFFF, 0x9CD3, 0xCE79 };	// both squares, and the average

	nvrhi::TextureDesc desc;
	desc.width = SIZE;
	desc.height = SIZE;
	desc.mipLevels = MIP_LEVELS;
	desc.format = nvrhi::Format::BC1_UNORM;
	desc.debugName = "Checkerboard";
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	texture = device->createTexture( desc );

	for ( int level = 0; level < MIP_LEVELS; level++ ) {
		const int blocks = SIZE >> level >> 2;
		const int square = 8 >> level;		// in blocks
		std::vector<uint16_t> data;
		for ( int y = 0; y < blocks; y++ ) {
			for ( int x = 0; x < blocks; x++ ) {
				const uint16_t color = square == 0 ? colors[2] : colors[( x / square + y / square ) & 1];
				data.insert( data.end(), { color, color, 0, 0 } );
			}
		}
		commandList->writeTexture( texture, 0, level, data.data(), blocks * 8 );
	}
}

/*
================
idTestScene::Init
================
*/
bool idTestScene::Init( idGraphicsDevice &graphicsDevice, idShaderCompiler &shaderCompiler, std::string &error ) {
	graphics = &graphicsDevice;
	device = graphicsDevice.GetDevice();
	compiler = &shaderCompiler;

	// AMD has no 24 bit depth, so nothing can depend on it
	const nvrhi::FormatSupport depthNeeds = nvrhi::FormatSupport::Texture | nvrhi::FormatSupport::DepthStencil;
	for ( const nvrhi::Format candidate : { nvrhi::Format::D24S8, nvrhi::Format::D32S8 } ) {
		if ( ( device->queryFormatSupport( candidate ) & depthNeeds ) == depthNeeds ) {
			depthFormat = candidate;
		}
	}
	if ( depthFormat == nvrhi::Format::UNKNOWN ) {
		error = "The graphics card has no usable format for depth and stencil.";
		return false;
	}

	AddBox( floor, 800.0f, 800.0f, 8.0f, 12.0f );
	AddBox( cube, 1.0f, 1.0f, 1.0f, 0.5f );
	AddGrid( sphere, 48, 24, []( float u, float v, vertex_t &vertex ) {
		const float yaw = u * 2.0f * PI;
		const float pitch = ( v - 0.5f ) * PI;
		vertex.normal = { std::cos( yaw ) * std::cos( pitch ), std::sin( yaw ) * std::cos( pitch ), std::sin( pitch ) };
		vertex.position = vertex.normal;
		vertex.texCoord[0] = u * 2.0f;
		vertex.texCoord[1] = v;
	} );
	AddGrid( torus, 64, 32, []( float u, float v, vertex_t &vertex ) {
		const float yaw = u * 2.0f * PI;
		const float angle = v * 2.0f * PI;
		vertex.normal = { std::cos( yaw ) * std::cos( angle ), std::sin( yaw ) * std::cos( angle ), std::sin( angle ) };
		vertex.position = vertex.normal * 0.35f + vec3_t{ std::cos( yaw ), std::sin( yaw ), 0.0f };
		vertex.texCoord[0] = u * 4.0f;
		vertex.texCoord[1] = v;
	} );
	AddGrid( column, 32, 40, []( float u, float v, vertex_t &vertex ) {
		const float yaw = u * 2.0f * PI;
		const float radius = 18.0f * ( 1.0f - 0.5f * v );
		vertex.normal = Normalize( { std::cos( yaw ), std::sin( yaw ), 0.06f } );
		vertex.position = { std::cos( yaw ) * radius, std::sin( yaw ) * radius, v * 160.0f };
		vertex.texCoord[0] = u * 2.0f;
		vertex.texCoord[1] = v * 2.0f;
		// every vertex moves with the two nearest joints
		const float joint = v * ( NUM_JOINTS - 1 );
		const int first = std::min( (int)joint, NUM_JOINTS - 2 );
		vertex.joints[0] = (uint8_t)first;
		vertex.joints[1] = (uint8_t)( first + 1 );
		vertex.weights[1] = (uint8_t)std::lround( ( joint - first ) * 255.0f );
		vertex.weights[0] = 255 - vertex.weights[1];
	} );

	// covers the whole view, already in clip coordinates. SV_VertexID would need no vertexes, but Slang
	// makes it depend on a feature that some Vulkan drivers don't have
	AddGrid( screen, 1, 1, []( float u, float v, vertex_t &vertex ) { vertex.position = { u * 2.0f - 1.0f, v * 2.0f - 1.0f, 0.0f }; } );

	nvrhi::BufferDesc bufferDesc;
	bufferDesc.keepInitialState = true;
	bufferDesc.byteSize = vertexes.size() * sizeof( vertexes[0] );
	bufferDesc.isVertexBuffer = true;
	bufferDesc.debugName = "Vertexes";
	bufferDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
	vertexBuffer = device->createBuffer( bufferDesc );
	bufferDesc.byteSize = indexes.size() * sizeof( indexes[0] );
	bufferDesc.isVertexBuffer = false;
	bufferDesc.isIndexBuffer = true;
	bufferDesc.debugName = "Indexes";
	bufferDesc.initialState = nvrhi::ResourceStates::IndexBuffer;
	indexBuffer = device->createBuffer( bufferDesc );

	bufferDesc = nvrhi::BufferDesc();
	bufferDesc.keepInitialState = true;
	bufferDesc.byteSize = NUM_JOINTS * 3 * 4 * sizeof( float );
	bufferDesc.structStride = 4 * sizeof( float );
	bufferDesc.debugName = "Joints";
	bufferDesc.initialState = nvrhi::ResourceStates::ShaderResource;
	jointBuffer = device->createBuffer( bufferDesc );

	viewBuffer = device->createBuffer( nvrhi::utils::CreateVolatileConstantBufferDesc( sizeof( viewConstants_t ), "View", 32 ) );
	postBuffer = device->createBuffer( nvrhi::utils::CreateVolatileConstantBufferDesc( sizeof( postConstants_t ), "Post", 32 ) );
	// every object in three passes, for the frames of two viewports that the GPU can still be working on
	drawBuffer = device->createBuffer( nvrhi::utils::CreateVolatileConstantBufferDesc( sizeof( drawConstants_t ), "Draw", ( MAX_OBJECTS + 64 ) * 3 * 6 ) );

	// the first part says that an object has its own constants
	std::vector<uint32_t> numbers( MAX_IN_PASS * ( NUM_PASSES + 1 ), 0xffffffff );
	for ( int i = 0; i < MAX_IN_PASS * NUM_PASSES; i++ ) {
		numbers[MAX_IN_PASS + i] = (uint32_t)i;
	}
	bufferDesc = nvrhi::BufferDesc();
	bufferDesc.keepInitialState = true;
	bufferDesc.byteSize = numbers.size() * sizeof( numbers[0] );
	bufferDesc.isVertexBuffer = true;
	bufferDesc.debugName = "Numbers";
	bufferDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
	numberBuffer = device->createBuffer( bufferDesc );

	bufferDesc = nvrhi::BufferDesc();
	bufferDesc.keepInitialState = true;
	bufferDesc.byteSize = MAX_IN_PASS * NUM_PASSES * sizeof( drawConstants_t );
	bufferDesc.structStride = sizeof( drawConstants_t );
	bufferDesc.debugName = "Objects";
	bufferDesc.initialState = nvrhi::ResourceStates::ShaderResource;
	objectBuffer = device->createBuffer( bufferDesc );
	engineViewBuffer = device->createBuffer( nvrhi::utils::CreateStaticConstantBufferDesc( sizeof( viewConstants_t ), "View like the engine" ).setInitialState( nvrhi::ResourceStates::ConstantBuffer ).setKeepInitialState( true ) );
	engineDrawBuffer = device->createBuffer( nvrhi::utils::CreateStaticConstantBufferDesc( sizeof( drawConstants_t ), "Draw like the engine" ).setInitialState( nvrhi::ResourceStates::ConstantBuffer ).setKeepInitialState( true ) );

	nvrhi::CommandListHandle commandList = device->createCommandList();
	commandList->open();
	commandList->writeBuffer( numberBuffer, numbers.data(), numbers.size() * sizeof( numbers[0] ) );
	const drawConstants_t noConstants = {};
	commandList->writeBuffer( engineDrawBuffer, &noConstants, sizeof( noConstants ) );
	commandList->writeBuffer( vertexBuffer, vertexes.data(), vertexes.size() * sizeof( vertexes[0] ) );
	commandList->writeBuffer( indexBuffer, indexes.data(), indexes.size() * sizeof( indexes[0] ) );
	CreateTexture( commandList );
	commandList->close();
	graphics->Execute( commandList );

	nvrhi::TextureDesc shadowDesc;
	shadowDesc.width = SHADOW_SIZE;
	shadowDesc.height = SHADOW_SIZE;
	shadowDesc.arraySize = NUM_LIGHTS;
	shadowDesc.dimension = nvrhi::TextureDimension::Texture2DArray;
	shadowDesc.format = nvrhi::Format::D32;
	shadowDesc.isRenderTarget = true;
	shadowDesc.debugName = "Shadow maps";
	shadowDesc.initialState = nvrhi::ResourceStates::ShaderResource;
	shadowDesc.keepInitialState = true;
	shadowDesc.clearValue = nvrhi::Color( 1.0f );
	shadowDesc.useClearValue = true;
	shadowMaps = device->createTexture( shadowDesc );
	for ( int i = 0; i < NUM_LIGHTS; i++ ) {
		shadowFramebuffers[i] = device->createFramebuffer( nvrhi::FramebufferDesc().setDepthAttachment( shadowMaps, nvrhi::TextureSubresourceSet( 0, 1, i, 1 ) ) );
	}

	nvrhi::SamplerDesc samplerDesc;
	samplerDesc.setAllAddressModes( nvrhi::SamplerAddressMode::Wrap );
	samplerDesc.maxAnisotropy = 8.0f;
	textureSampler = device->createSampler( samplerDesc );
	samplerDesc = nvrhi::SamplerDesc();
	samplerDesc.reductionType = nvrhi::SamplerReductionType::Comparison;
	shadowSampler = device->createSampler( samplerDesc );

	nvrhi::ShaderHandle shadowVertexShader;
	nvrhi::ShaderHandle histogramShader;
	nvrhi::ShaderHandle exposureShader;
	if ( !CreateShader( sceneVertexShader, nvrhi::ShaderType::Vertex, "scene", "SceneVertex", error )
		|| !CreateShader( shadowVertexShader, nvrhi::ShaderType::Vertex, "scene", "ShadowVertex", error )
		|| !CreateShader( postVertexShader, nvrhi::ShaderType::Vertex, "post", "PostVertex", error )
		|| !CreateShader( tonemapPixelShader, nvrhi::ShaderType::Pixel, "post", "TonemapPixel", error )
		|| !CreateShader( histogramShader, nvrhi::ShaderType::Compute, "post", "HistogramCompute", error )
		|| !CreateShader( exposureShader, nvrhi::ShaderType::Compute, "post", "ExposureCompute", error ) ) {
		return false;
	}

	const uint32_t stride = sizeof( vertex_t );
	const nvrhi::VertexAttributeDesc attributes[] = {
		nvrhi::VertexAttributeDesc().setName( "POSITION" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( vertex_t, position ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "NORMAL" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( vertex_t, normal ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "TEXCOORD" ).setFormat( nvrhi::Format::RG32_FLOAT ).setOffset( offsetof( vertex_t, texCoord ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "JOINTS" ).setFormat( nvrhi::Format::RGBA8_UINT ).setOffset( offsetof( vertex_t, joints ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "WEIGHTS" ).setFormat( nvrhi::Format::RGBA8_UNORM ).setOffset( offsetof( vertex_t, weights ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "NUMBER" ).setFormat( nvrhi::Format::R32_UINT ).setBufferIndex( 1 ).setElementStride( sizeof( uint32_t ) ).setIsInstanced( true ),
	};
	inputLayout = device->createInputLayout( attributes, (uint32_t)std::size( attributes ) );

	// these have to match the registers in scene.slang and post.slang
	nvrhi::BindingLayoutDesc layoutDesc;
	layoutDesc.visibility = nvrhi::ShaderType::AllGraphics;
	// the material's bindings are in a space of their own, see LoadModel
	layoutDesc.registerSpaceIsDescriptorSet = true;
	layoutDesc.bindings = {
		nvrhi::BindingLayoutItem::VolatileConstantBuffer( 0 ),
		nvrhi::BindingLayoutItem::VolatileConstantBuffer( 1 ),
		nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 0 ),
		nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 2 ),
	};
	nvrhi::BindingLayoutDesc engineLayoutDesc = layoutDesc;
	engineLayoutDesc.bindings[0] = nvrhi::BindingLayoutItem::ConstantBuffer( 0 );
	engineLayoutDesc.bindings[1] = nvrhi::BindingLayoutItem::ConstantBuffer( 1 );
	shadowLayout = device->createBindingLayout( layoutDesc );
	engineShadowLayout = device->createBindingLayout( engineLayoutDesc );
	for ( nvrhi::BindingLayoutDesc *desc : { &layoutDesc, &engineLayoutDesc } ) {
		desc->bindings.push_back( nvrhi::BindingLayoutItem::Texture_SRV( 1 ) );
		desc->bindings.push_back( nvrhi::BindingLayoutItem::Sampler( 0 ) );
	}
	sceneLayout = device->createBindingLayout( layoutDesc );
	engineSceneLayout = device->createBindingLayout( engineLayoutDesc );

	nvrhi::BindingSetDesc setDesc;
	setDesc.bindings = {
		nvrhi::BindingSetItem::ConstantBuffer( 0, viewBuffer ),
		nvrhi::BindingSetItem::ConstantBuffer( 1, drawBuffer ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 0, jointBuffer ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 2, objectBuffer ),
	};
	nvrhi::BindingSetDesc engineSetDesc = setDesc;
	engineSetDesc.bindings[0] = nvrhi::BindingSetItem::ConstantBuffer( 0, engineViewBuffer );
	engineSetDesc.bindings[1] = nvrhi::BindingSetItem::ConstantBuffer( 1, engineDrawBuffer );
	shadowBindings = device->createBindingSet( setDesc, shadowLayout );
	for ( nvrhi::BindingSetHandle &bindings : engineShadowBindings ) {
		bindings = device->createBindingSet( engineSetDesc, engineShadowLayout );
	}
	for ( nvrhi::BindingSetDesc *desc : { &setDesc, &engineSetDesc } ) {
		desc->bindings.push_back( nvrhi::BindingSetItem::Texture_SRV( 1, shadowMaps ) );
		desc->bindings.push_back( nvrhi::BindingSetItem::Sampler( 0, shadowSampler ) );
	}
	sceneBindings = device->createBindingSet( setDesc, sceneLayout );
	engineSceneBindings = device->createBindingSet( engineSetDesc, engineSceneLayout );

	nvrhi::BindingLayoutDesc computeDesc;
	computeDesc.visibility = nvrhi::ShaderType::Compute;
	computeDesc.bindings = {
		nvrhi::BindingLayoutItem::VolatileConstantBuffer( 0 ),
		nvrhi::BindingLayoutItem::Texture_SRV( 0 ),
		nvrhi::BindingLayoutItem::StructuredBuffer_UAV( 0 ),
		nvrhi::BindingLayoutItem::StructuredBuffer_UAV( 1 ),
	};
	histogramLayout = device->createBindingLayout( computeDesc );
	computeDesc.visibility = nvrhi::ShaderType::Pixel;
	computeDesc.bindings = {
		nvrhi::BindingLayoutItem::Texture_SRV( 0 ),
		nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 1 ),
	};
	tonemapLayout = device->createBindingLayout( computeDesc );

	histogramPipeline = device->createComputePipeline( nvrhi::ComputePipelineDesc().setComputeShader( histogramShader ).addBindingLayout( histogramLayout ) );
	exposurePipeline = device->createComputePipeline( nvrhi::ComputePipelineDesc().setComputeShader( exposureShader ).addBindingLayout( histogramLayout ) );

	nvrhi::GraphicsPipelineDesc pipelineDesc;
	pipelineDesc.inputLayout = inputLayout;
	pipelineDesc.VS = shadowVertexShader;
	pipelineDesc.bindingLayouts = { shadowLayout };
	pipelineDesc.renderState.rasterState.frontCounterClockwise = true;
	pipelineDesc.renderState.rasterState.depthClipEnable = true;
	pipelineDesc.renderState.rasterState.slopeScaledDepthBias = 2.0f;
	shadowPipeline = device->createGraphicsPipeline( pipelineDesc, shadowFramebuffers[0]->getFramebufferInfo() );
	pipelineDesc.bindingLayouts = { engineShadowLayout };
	engineShadowPipeline = device->createGraphicsPipeline( pipelineDesc, shadowFramebuffers[0]->getFramebufferInfo() );

	sceneFramebufferInfo.addColorFormat( nvrhi::Format::RGBA16_FLOAT ).setDepthFormat( depthFormat );
	for ( int i = 0; i < NUM_MODELS; i++ ) {
		if ( !LoadModel( (testModel_t)i, error ) ) {
			return false;
		}
	}
	if ( !inputLayout || !histogramPipeline || !exposurePipeline || !shadowPipeline || !engineShadowPipeline ) {
		error = "The graphics driver can't use the shaders.";
		return false;
	}
	return true;
}

/*
================
idTestScene::CreateModelBindings

The bindings come from the fields of the model, so a project can use whatever it needs
================
*/
bool idTestScene::CreateModelBindings( const materialModel_t &source, const char *name, bool likeEngine, modelBindings_t &result ) {
	const bool isVulkan = device->getGraphicsAPI() == nvrhi::GraphicsAPI::VULKAN;

	nvrhi::BindingLayoutDesc	layoutDesc;
	nvrhi::BindingSetDesc		setDesc;
	layoutDesc.visibility = nvrhi::ShaderType::Pixel;
	layoutDesc.registerSpace = 1;
	layoutDesc.registerSpaceIsDescriptorSet = true;
	// the slots are already Slang's binding numbers
	if ( isVulkan ) {
		layoutDesc.bindingOffsets.setShaderResourceOffset( 0 ).setSamplerOffset( 0 ).setConstantBufferOffset( 0 ).setUnorderedAccessViewOffset( 0 );
	}
	if ( !source.constants.empty() ) {
		const uint32_t bytes = (uint32_t)( source.constants.size() * sizeof( float ) );
		result.constants = device->createBuffer( likeEngine ? nvrhi::utils::CreateStaticConstantBufferDesc( bytes, name ).setInitialState( nvrhi::ResourceStates::ConstantBuffer ).setKeepInitialState( true )
																: nvrhi::utils::CreateVolatileConstantBufferDesc( bytes, name, 32 ) );
		layoutDesc.addItem( likeEngine ? nvrhi::BindingLayoutItem::ConstantBuffer( 0 ) : nvrhi::BindingLayoutItem::VolatileConstantBuffer( 0 ) );
		setDesc.addItem( nvrhi::BindingSetItem::ConstantBuffer( 0, result.constants ) );
	}
	for ( const materialField_t &field : source.fields ) {
		if ( field.type == FIELD_TEXTURE ) {
			layoutDesc.addItem( nvrhi::BindingLayoutItem::Texture_SRV( field.slot ) );
			setDesc.addItem( nvrhi::BindingSetItem::Texture_SRV( field.slot, texture ) );
		} else if ( field.type == FIELD_SAMPLER ) {
			layoutDesc.addItem( nvrhi::BindingLayoutItem::Sampler( field.slot ) );
			setDesc.addItem( nvrhi::BindingSetItem::Sampler( field.slot, textureSampler ) );
		}
	}
	result.layout = device->createBindingLayout( layoutDesc );
	for ( nvrhi::BindingSetHandle &bindings : result.bindings ) {
		bindings = result.layout ? device->createBindingSet( setDesc, result.layout ) : nullptr;
	}

	nvrhi::GraphicsPipelineDesc pipelineDesc;
	pipelineDesc.inputLayout = inputLayout;
	pipelineDesc.VS = sceneVertexShader;
	pipelineDesc.PS = device->createShader( nvrhi::ShaderDesc().setShaderType( nvrhi::ShaderType::Pixel ).setEntryName( "ScenePixel" ).setDebugName( name ),
											source.pixelShader.data(), source.pixelShader.size() );
	pipelineDesc.bindingLayouts = { likeEngine ? engineSceneLayout : sceneLayout, result.layout };
	pipelineDesc.renderState.rasterState.frontCounterClockwise = true;
	pipelineDesc.renderState.rasterState.depthClipEnable = true;
	result.pipeline = device->createGraphicsPipeline( pipelineDesc, sceneFramebufferInfo );
	return result.bindings[0] && result.bindings[1] && result.pipeline;
}

/*
================
idTestScene::LoadModel
================
*/
bool idTestScene::LoadModel( testModel_t index, std::string &error ) {
	static const char *names[NUM_MODELS] = { "standard", "stripes" };
	model_t model;

	if ( !compiler->CompileModel( names[index], model.source, error ) ) {
		return false;
	}
	if ( !CreateModelBindings( model.source, names[index], false, model.separate ) || !CreateModelBindings( model.source, names[index], true, model.likeEngine ) ) {
		error = std::string( "The graphics driver can't use " ) + names[index] + ".slang";
		return false;
	}
	models[index] = model;
	return true;
}

/*
================
idTestScene::CreateView
================
*/
std::unique_ptr<idTestView> idTestScene::CreateView() {
	std::unique_ptr<idTestView> view( new idTestView );

	view->commandList = device->createCommandList();
	for ( nvrhi::TimerQueryHandle &timer : view->timers ) {
		timer = device->createTimerQuery();
	}

	nvrhi::BufferDesc desc;
	desc.byteSize = 64 * 4;
	desc.structStride = 4;
	desc.canHaveUAVs = true;
	desc.debugName = "Histogram";
	desc.initialState = nvrhi::ResourceStates::UnorderedAccess;
	desc.keepInitialState = true;
	view->histogram = device->createBuffer( desc );
	desc.byteSize = 8;
	desc.structStride = 8;
	desc.debugName = "Exposure";
	view->exposure = device->createBuffer( desc );

	view->commandList->open();
	view->commandList->clearBufferUInt( view->exposure, 0 );
	view->commandList->close();
	graphics->Execute( view->commandList );
	return view;
}

/*
================
idTestScene::CreateTargets
================
*/
void idTestScene::CreateTargets( idTestView &view, int width, int height ) {
	if ( view.color && (int)view.color->getDesc().width == width && (int)view.color->getDesc().height == height ) {
		return;
	}
	nvrhi::TextureDesc desc;
	desc.width = width;
	desc.height = height;
	desc.format = nvrhi::Format::RGBA16_FLOAT;
	desc.isRenderTarget = true;
	desc.debugName = "Scene color";
	desc.initialState = nvrhi::ResourceStates::ShaderResource;
	desc.keepInitialState = true;
	desc.clearValue = nvrhi::Color( 0.0f );
	desc.useClearValue = true;
	view.color = device->createTexture( desc );
	desc.format = depthFormat;
	desc.isShaderResource = false;
	desc.debugName = "Scene depth";
	desc.initialState = nvrhi::ResourceStates::DepthWrite;
	desc.clearValue = nvrhi::Color( 1.0f, 0.0f, 0.0f, 0.0f );
	view.depth = device->createTexture( desc );
	view.framebuffer = device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( view.color ).setDepthAttachment( view.depth ) );

	nvrhi::BindingSetDesc setDesc;
	setDesc.bindings = {
		nvrhi::BindingSetItem::ConstantBuffer( 0, postBuffer ),
		nvrhi::BindingSetItem::Texture_SRV( 0, view.color ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 0, view.histogram ),
		nvrhi::BindingSetItem::StructuredBuffer_UAV( 1, view.exposure ),
	};
	view.histogramBindings = device->createBindingSet( setDesc, histogramLayout );
	setDesc.bindings = {
		nvrhi::BindingSetItem::Texture_SRV( 0, view.color ),
		nvrhi::BindingSetItem::StructuredBuffer_SRV( 1, view.exposure ),
	};
	view.tonemapBindings = device->createBindingSet( setDesc, tonemapLayout );
}

/*
================
idTestScene::CreateObjects

The same time always gives the same scene
================
*/
void idTestScene::CreateObjects( int numObjects, int time ) {
	const float seconds = time * 0.001f;

	auto add = [this]( const mesh_t &mesh, testModel_t model, const vec3_t &origin, float angle, float scale, const vec3_t &color, float roughness, float metallic, bool skinned ) {
		object_t object;
		object.constants.modelMatrix = Transform( origin, angle, scale );
		SetVector( object.constants.color, color, 1.0f );
		SetVector( object.constants.parms, { roughness, metallic, skinned ? 1.0f : 0.0f }, 0.0f );
		object.mesh = &mesh;
		object.model = model;
		objects.push_back( object );
	};

	objects.clear();
	add( floor, MODEL_STANDARD, { 0.0f, 0.0f, -8.0f }, 0.0f, 1.0f, { 0.5f, 0.5f, 0.55f }, 0.7f, 0.0f, false );
	add( column, MODEL_STANDARD, { 0.0f, 0.0f, 0.0f }, 0.0f, 1.0f, { 0.8f, 0.2f, 0.15f }, 0.4f, 0.0f, true );
	add( torus, MODEL_PROJECT, { 0.0f, 0.0f, 60.0f }, seconds * 0.5f, 60.0f, { 0.5f, 0.45f, 0.7f }, 0.5f, 0.0f, false );
	for ( int i = 0; i < 12; i++ ) {
		const float angle = i / 12.0f * 2.0f * PI;
		add( sphere, MODEL_STANDARD, { std::cos( angle ) * 150.0f, std::sin( angle ) * 150.0f, 24.0f }, seconds, 24.0f,
				{ 0.95f, 0.75f, 0.4f }, 0.08f + ( i % 6 ) * 0.17f, i < 6 ? 1.0f : 0.0f, false );
	}

	// small cubes in rings around that
	int ring = 0;
	int inRing = 0;
	for ( int i = 0; i < numObjects; i++ ) {
		const int ringSize = 72 + ring * 4;
		const float angle = ( inRing + ( ring & 1 ) * 0.5f ) / ringSize * 2.0f * PI;
		const float radius = 200.0f + ring * 14.0f;
		const float height = 6.0f + 5.0f * std::sin( seconds * 2.0f + ring * 0.6f + angle * 3.0f );
		const vec3_t color = { 0.5f + 0.4f * std::sin( angle ), 0.5f + 0.4f * std::sin( angle + 2.1f ), 0.5f + 0.4f * std::sin( angle + 4.2f ) };
		add( cube, MODEL_STANDARD, { std::cos( angle ) * radius, std::sin( angle ) * radius, height }, angle, 4.0f, color, 0.5f, 0.0f, false );
		if ( ++inRing == ringSize ) {
			inRing = 0;
			ring++;
		}
	}
}

/*
================
idTestScene::DrawObjects

Every object writes its own constants and sets the whole state again, like RB_DrawElementsWithCounters
in RBDOOM-3-BFG
================
*/
void idTestScene::DrawObjects( idTestView &view, nvrhi::GraphicsState &state, int shadowLight ) {
	if ( drawMode == DRAW_LIKE_ENGINE ) {
		DrawObjectsLikeEngine( view, state, shadowLight );
		return;
	}
	// the numbers at the start say that every object has its own constants
	state.vertexBuffers = { nvrhi::VertexBufferBinding().setBuffer( vertexBuffer ), nvrhi::VertexBufferBinding().setBuffer( numberBuffer ).setSlot( 1 ) };
	state.indexBuffer = nvrhi::IndexBufferBinding().setBuffer( indexBuffer ).setFormat( nvrhi::Format::R32_UINT );

	int numCubes = 0;
	for ( const object_t &object : objects ) {
		numCubes += object.mesh == &cube;
	}
	bool firstCube = true;

	for ( const object_t &object : objects ) {
		const bool repeated = drawMode != DRAW_SEPARATE && object.mesh == &cube;
		if ( repeated && !firstCube && drawMode == DRAW_INSTANCED ) {
			break;		// the cubes are the last objects
		}
		drawConstants_t constants = object.constants;
		if ( shadowLight >= 0 ) {
			constants.parms[3] = (float)shadowLight;
		} else {
			state.pipeline = models[object.model].separate.pipeline;
			state.bindings = { sceneBindings, models[object.model].separate.bindings[0] };
		}
		if ( !repeated || firstCube ) {
			view.commandList->writeBuffer( drawBuffer, &constants, sizeof( constants ) );
		}
		if ( !repeated || firstCube || drawMode != DRAW_SAME_STATE ) {
			view.commandList->setGraphicsState( state );
		}
		view.commandList->drawIndexed( nvrhi::DrawArguments().setVertexCount( object.mesh->numIndexes ).setStartIndexLocation( object.mesh->firstIndex )
											.setInstanceCount( repeated && drawMode == DRAW_INSTANCED ? numCubes : 1 ) );
		view.drawCalls++;
		firstCube = firstCube && !repeated;
	}
}

/*
================
idTestScene::UploadObjects

The constants of all passes at once, for DRAW_LIKE_ENGINE
================
*/
void idTestScene::UploadObjects( nvrhi::ICommandList *commandList ) {
	objectConstants.clear();
	for ( int pass = 0; pass < NUM_PASSES; pass++ ) {
		objectConstants.resize( pass * MAX_IN_PASS );
		for ( const object_t &object : objects ) {
			objectConstants.push_back( object.constants );
			objectConstants.back().parms[3] = (float)pass;		// the light, if it's a shadow map
		}
	}
	commandList->writeBuffer( objectBuffer, objectConstants.data(), objectConstants.size() * sizeof( objectConstants[0] ) );
}

/*
================
idTestScene::DrawObjectsLikeEngine

Like RB_RecordDrawCalls in the engine: a draw call only has the number of its constants, and the state is only set
when it changes. Here it does that all the time, as if the cubes had different materials
================
*/
void idTestScene::DrawObjectsLikeEngine( idTestView &view, nvrhi::GraphicsState &state, int shadowLight ) {
	const int pass = shadowLight >= 0 ? shadowLight : NUM_LIGHTS;

	state.vertexBuffers = { nvrhi::VertexBufferBinding().setBuffer( vertexBuffer ), nvrhi::VertexBufferBinding().setBuffer( numberBuffer ).setSlot( 1 ) };
	state.indexBuffer = nvrhi::IndexBufferBinding().setBuffer( indexBuffer ).setFormat( nvrhi::Format::R32_UINT );
	for ( size_t i = 0; i < objects.size(); i++ ) {
		const object_t &object = objects[i];
		if ( i % DRAWS_WITH_SAME_STATE == 0 || object.model != objects[i - 1].model ) {
			const size_t material = i / DRAWS_WITH_SAME_STATE % 2;
			if ( shadowLight >= 0 ) {
				state.pipeline = engineShadowPipeline;
				state.bindings = { engineShadowBindings[material] };
			} else {
				state.pipeline = models[object.model].likeEngine.pipeline;
				state.bindings = { engineSceneBindings, models[object.model].likeEngine.bindings[material] };
			}
			view.commandList->setGraphicsState( state );
		}
		view.commandList->drawIndexed( nvrhi::DrawArguments().setVertexCount( object.mesh->numIndexes ).setStartIndexLocation( object.mesh->firstIndex )
											.setStartInstanceLocation( (uint32_t)( MAX_IN_PASS * ( pass + 1 ) + i ) ) );
		view.drawCalls++;
	}
}

/*
================
idTestScene::ReadTimer

Never waits. The GPU has finished this frame, because fewer frames are in flight than there are timers, but
KosmicKrisp doesn't always make the result available
================
*/
void idTestScene::ReadTimer( idTestView &view, int timer ) {
	if ( !view.timerStarted[timer] ) {
		return;
	}
	idWatchedStep step( "read the GPU's timer" );
	view.timersRead++;
	view.gpuMilliseconds = 0.0;
	if ( graphics->Simulates( "no-timings" ) || !device->pollTimerQuery( view.timers[timer] ) ) {
		view.timersMissing++;
	} else {
		// with a start or an end of 0 the result is nonsense
		const double seconds = device->getTimerQueryTime( view.timers[timer] );
		if ( seconds > 0.0 && seconds < 5.0 ) {
			view.gpuMilliseconds = seconds * 1000.0;
		} else {
			view.timersWrong++;
		}
	}
	device->resetTimerQuery( view.timers[timer] );
}

/*
================
idTestScene::Draw
================
*/
nvrhi::ICommandList *idTestScene::Draw( idTestView &view, const testCamera_t &camera, int numObjects, int time, nvrhi::IFramebuffer *target ) {
	const nvrhi::FramebufferInfoEx &info = target->getFramebufferInfo();
	const auto start = std::chrono::steady_clock::now();
	const float seconds = time * 0.001f;

	CreateObjects( std::min( numObjects, (int)MAX_OBJECTS ), time );
	CreateTargets( view, info.width, info.height );
	view.drawCalls = 0;

	viewConstants_t constants;
	const float yaw = camera.yaw * PI / 180.0f;
	const float pitch = camera.pitch * PI / 180.0f;
	const vec3_t back = { std::cos( yaw ) * std::cos( pitch ), std::sin( yaw ) * std::cos( pitch ), std::sin( pitch ) };
	const vec3_t eye = camera.center + back * camera.distance;
	constants.viewProjection = ViewProjection( eye, camera.center, camera.fov, (float)info.width / info.height, 3.0f, 4000.0f );
	SetVector( constants.eyePosition, eye, 1.0f );
	const vec3_t lights[NUM_LIGHTS] = {
		{ 330.0f * std::cos( seconds * 0.3f ), 330.0f * std::sin( seconds * 0.3f ), 380.0f },
		{ -300.0f, 260.0f, 300.0f },
	};
	const vec3_t lightColors[NUM_LIGHTS] = { { 1.0f, 0.85f, 0.65f }, { 0.35f, 0.5f, 1.0f } };
	for ( int i = 0; i < NUM_LIGHTS; i++ ) {
		constants.lightProjection[i] = ViewProjection( lights[i], { 0.0f, 0.0f, 0.0f }, 100.0f, 1.0f, 40.0f, 1600.0f );
		SetVector( constants.lightPosition[i], lights[i], 1.0f / SHADOW_SIZE );
		SetVector( constants.lightColor[i], lightColors[i] * 1200000.0f, 1.0f );
	}

	float joints[NUM_JOINTS][3][4];
	for ( int i = 0; i < NUM_JOINTS; i++ ) {
		// the column bends more towards its top
		const float angle = std::sin( seconds * 1.5f ) * 0.09f * i;
		const float s = std::sin( angle );
		const float c = std::cos( angle );
		const float z = 160.0f * i / ( NUM_JOINTS - 1 );
		const float rows[3][4] = { { c, 0.0f, s, i * i * 4.0f * std::sin( angle ) - s * z }, { 0.0f, 1.0f, 0.0f, 0.0f }, { -s, 0.0f, c, z - c * z } };
		memcpy( joints[i], rows, sizeof( rows ) );
	}

	nvrhi::ICommandList *commandList = view.commandList;
	const int timer = view.frameNum++ % idTestView::NUM_TIMERS;
	ReadTimer( view, timer );
	view.timerStarted[timer] = true;

	commandList->open();
	commandList->beginTimerQuery( view.timers[timer] );
	commandList->writeBuffer( viewBuffer, &constants, sizeof( constants ) );
	commandList->writeBuffer( jointBuffer, joints, sizeof( joints ) );
	const bool likeEngine = drawMode == DRAW_LIKE_ENGINE;
	for ( const model_t &model : models ) {
		const nvrhi::BufferHandle &buffer = likeEngine ? model.likeEngine.constants : model.separate.constants;
		if ( buffer ) {
			commandList->writeBuffer( buffer, model.source.constants.data(), model.source.constants.size() * sizeof( float ) );
		}
	}
	if ( likeEngine ) {
		commandList->writeBuffer( engineViewBuffer, &constants, sizeof( constants ) );
		UploadObjects( commandList );
	}

	commandList->beginMarker( "Shadows" );
	for ( int i = 0; i < NUM_LIGHTS; i++ ) {
		commandList->clearDepthStencilTexture( shadowMaps, nvrhi::TextureSubresourceSet( 0, 1, i, 1 ), true, 1.0f, false, 0 );
		nvrhi::GraphicsState state;
		state.pipeline = shadowPipeline;		// DrawObjects can choose others
		state.framebuffer = shadowFramebuffers[i];
		state.viewport.addViewportAndScissorRect( nvrhi::Viewport( (float)SHADOW_SIZE, (float)SHADOW_SIZE ) );
		state.bindings = { shadowBindings };
		DrawObjects( view, state, i );
	}
	commandList->endMarker();

	commandList->beginMarker( "Scene" );
	commandList->clearTextureFloat( view.color, nvrhi::AllSubresources, nvrhi::Color( 0.0f ) );
	commandList->clearDepthStencilTexture( view.depth, nvrhi::AllSubresources, true, 1.0f, true, 0 );
	nvrhi::GraphicsState state;
	state.framebuffer = view.framebuffer;
	state.viewport.addViewportAndScissorRect( info.getViewport() );
	DrawObjects( view, state, -1 );
	commandList->endMarker();

	commandList->beginMarker( "Post" );
	postConstants_t post = {};
	const float elapsed = view.lastTime < 0 ? 1.0f : std::max( time - view.lastTime, 0 ) * 0.001f;
	view.lastTime = time;
	post.parms[0] = 1.0f - std::exp( -elapsed * 3.0f );
	post.size[0] = info.width;
	post.size[1] = info.height;
	commandList->writeBuffer( postBuffer, &post, sizeof( post ) );
	commandList->clearBufferUInt( view.histogram, 0 );
	commandList->setComputeState( nvrhi::ComputeState().setPipeline( histogramPipeline ).addBindingSet( view.histogramBindings ) );
	commandList->dispatch( ( info.width + 7 ) / 8, ( info.height + 7 ) / 8 );
	commandList->setComputeState( nvrhi::ComputeState().setPipeline( exposurePipeline ).addBindingSet( view.histogramBindings ) );
	commandList->dispatch( 1 );

	nvrhi::GraphicsPipelineHandle &tonemapPipeline = tonemapPipelines[info.colorFormats[0]];
	if ( !tonemapPipeline ) {
		nvrhi::GraphicsPipelineDesc desc;
		desc.inputLayout = inputLayout;
		desc.VS = postVertexShader;
		desc.PS = tonemapPixelShader;
		desc.bindingLayouts = { tonemapLayout };
		desc.renderState.rasterState.setCullNone();
		desc.renderState.depthStencilState.disableDepthTest().disableDepthWrite();
		tonemapPipeline = device->createGraphicsPipeline( desc, info );
	}
	nvrhi::GraphicsState postState;
	postState.pipeline = tonemapPipeline;
	postState.framebuffer = target;
	postState.viewport.addViewportAndScissorRect( info.getViewport() );
	postState.bindings = { view.tonemapBindings };
	postState.vertexBuffers = { nvrhi::VertexBufferBinding().setBuffer( vertexBuffer ), nvrhi::VertexBufferBinding().setBuffer( numberBuffer ).setSlot( 1 ) };
	postState.indexBuffer = nvrhi::IndexBufferBinding().setBuffer( indexBuffer ).setFormat( nvrhi::Format::R32_UINT );
	commandList->setGraphicsState( postState );
	commandList->drawIndexed( nvrhi::DrawArguments().setVertexCount( screen.numIndexes ).setStartIndexLocation( screen.firstIndex ) );
	view.drawCalls++;
	commandList->endMarker();
	commandList->endTimerQuery( view.timers[timer] );
	commandList->close();

	view.cpuMilliseconds = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count();
	return commandList;
}

/*
================
idTestScene::Capture
================
*/
bool idTestScene::Capture( idTestView &view, const testCamera_t &camera, int numObjects, int time, int width, int height, std::vector<uint8_t> &pixels ) {
	nvrhi::TextureDesc desc;
	desc.width = width;
	desc.height = height;
	desc.format = nvrhi::Format::RGBA8_UNORM;
	desc.isRenderTarget = true;
	desc.debugName = "Capture";
	desc.initialState = nvrhi::ResourceStates::RenderTarget;
	desc.keepInitialState = true;
	const nvrhi::TextureHandle target = device->createTexture( desc );
	const nvrhi::FramebufferHandle framebuffer = device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( target ) );
	const nvrhi::StagingTextureHandle staging = device->createStagingTexture( desc, nvrhi::CpuAccessMode::Read );

	graphics->Execute( Draw( view, camera, numObjects, time, framebuffer ) );
	view.commandList->open();
	view.commandList->copyTexture( staging, nvrhi::TextureSlice(), target, nvrhi::TextureSlice() );
	view.commandList->close();
	graphics->Execute( view.commandList );
	if ( !graphics->WaitForIdle() ) {
		return false;
	}

	size_t rowPitch = 0;
	const uint8_t *data = (const uint8_t *)device->mapStagingTexture( staging, nvrhi::TextureSlice(), nvrhi::CpuAccessMode::Read, &rowPitch );
	if ( data == NULL ) {
		return false;
	}
	pixels.resize( (size_t)width * height * 4 );
	for ( int y = 0; y < height; y++ ) {
		memcpy( &pixels[(size_t)y * width * 4], data + y * rowPitch, (size_t)width * 4 );
	}
	device->unmapStagingTexture( staging );
	return true;
}
