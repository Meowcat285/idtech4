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

// before the engine's headers, which define some of the standard library's names as macros
#include <cstddef>
#include <map>
#include <memory>
#include <string>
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

#include "RenderBackend.h"

idRenderBackend renderBackend;

static const char *r_graphicsApiArgs[] = { "opengl", "vulkan", "d3d12", NULL };
static idCVar r_graphicsApi( "r_graphicsApi", "opengl", CVAR_RENDERER | CVAR_ARCHIVE, "graphics system: opengl, vulkan, or d3d12 on Windows. The last two are in development and only draw in 2D. Used after vid_restart", r_graphicsApiArgs, idCmdSystem::ArgCompletion_String<r_graphicsApiArgs> );
static idCVar r_graphicsValidation( "r_graphicsValidation", "0", CVAR_RENDERER | CVAR_BOOL, "check every call to Vulkan or DirectX 12, which is slow and needs their developer tools. Used after vid_restart" );
static idCVar r_graphicsSoftware( "r_graphicsSoftware", "0", CVAR_RENDERER | CVAR_BOOL, "draw DirectX 12 with Microsoft's software renderer, for testing without a graphics card" );

/*
===============================================================================

	What is drawn in a frame is first collected on the CPU. Then its images, vertexes and parameters
	are uploaded together, and the draw calls are recorded in one go. Every draw call has its
	parameters in one shared buffer, because changing constants between draw calls is slow.

===============================================================================
*/

// the same as in gui.slang
struct drawParms_t {
	float						mvp[16];
	float						texMatrixS[4];
	float						texMatrixT[4];
	float						color[4];
	unsigned int				vertexColor;
	unsigned int				alphaTest;
	unsigned int				opaque;
	unsigned int				unused;
};

struct guiVertex_t {
	float						xyz[3];
	float						st[2];
	byte						color[4];
};

struct drawCall_t {
	nvrhi::FramebufferHandle	framebuffer;			// NULL for the frame's own picture
	nvrhi::BindingSetHandle		image;
	int							blendBits;				// GLS_* bits for blending and color masks
	nvrhi::Viewport				viewport;
	nvrhi::Rect					scissor;
	int							firstIndex;
	int							numIndexes;
	int							firstVertex;
};

typedef std::vector<byte> imageLevel_t;

// one of OpenGL's textures
struct backendImage_t {
	int							width = 0;
	int							height = 0;
	nvrhi::Format				format = nvrhi::Format::RGBA8_UNORM;
	std::vector<imageLevel_t>	levels;					// not uploaded yet
	bool						isTarget = false;		// parts of the screen are copied to it

	GLenum						minFilter = GL_NEAREST_MIPMAP_LINEAR;
	GLenum						magFilter = GL_LINEAR;
	GLenum						wrapS = GL_REPEAT;
	GLenum						wrapT = GL_REPEAT;
	float						maxAnisotropy = 1.0f;

	nvrhi::TextureHandle		texture;
	nvrhi::FramebufferHandle	framebuffer;			// if isTarget
	nvrhi::BindingSetHandle		bindings;				// NULL if anything above has changed
	int							frameUsed = -1;
};

struct imageUpload_t {
	nvrhi::TextureHandle		texture;
	std::vector<imageLevel_t>	levels;
};

struct renderBackendState_t {
	// destroyed in the opposite order
	std::unique_ptr<idGraphicsDevice>	graphics;
	nvrhi::DeviceHandle					device;
	std::unique_ptr<idGraphicsViewport>	window;
	idShaderCompiler					compiler;
	bool								d3d12 = false;
	std::string							vendor;
	std::string							renderer;

	nvrhi::CommandListHandle			commandList;
	nvrhi::ShaderHandle					vertexShader;
	nvrhi::ShaderHandle					pixelShader;
	nvrhi::InputLayoutHandle			inputLayout;
	nvrhi::BindingLayoutHandle			drawsLayout;
	nvrhi::BindingLayoutHandle			imageLayout;
	std::map<std::pair<int, nvrhi::Format>, nvrhi::GraphicsPipelineHandle>	pipelines;
	std::map<std::string, nvrhi::SamplerHandle>	samplers;

	std::map<GLuint, backendImage_t>	images;
	GLuint								lastImage = 0;
	GLuint								boundImage = 0;		// 2D textures only

	// this frame's picture, and what still has to be drawn in it
	nvrhi::TextureHandle				picture;
	nvrhi::FramebufferHandle			pictureFramebuffer;
	nvrhi::BindingSetHandle				pictureBindings;
	bool								pictureStarted = false;
	int									frameNum = 0;		// also counts parts of frames
	std::vector<imageUpload_t>			uploads;
	std::vector<guiVertex_t>			vertexes;
	std::vector<unsigned int>			indexes;
	std::vector<drawParms_t>			parms;
	std::vector<drawCall_t>				drawCalls;

	nvrhi::BufferHandle					vertexBuffer;
	nvrhi::BufferHandle					indexBuffer;
	nvrhi::BufferHandle					drawNumberBuffer;	// 0, 1, 2, ... to tell the shader which draw call it is
	nvrhi::BufferHandle					parmsBuffer;
	nvrhi::BindingSetHandle				parmsBindings;
};

// the functions that replace OpenGL's have no other way to get this
static renderBackendState_t *	rb = NULL;

/*
===============================================================================

	Pipelines and shaders

===============================================================================
*/

/*
================
RB_LoadShaders

Keeps the old ones if there is an error
================
*/
static bool RB_LoadShaders( std::string &error ) {
	std::vector<uint8_t> vertexCode, pixelCode;
	if ( !rb->compiler.Compile( "gui", "GuiVertex", vertexCode, error ) || !rb->compiler.Compile( "gui", "GuiPixel", pixelCode, error ) ) {
		return false;
	}
	const nvrhi::ShaderHandle vertexShader = rb->device->createShader(
		nvrhi::ShaderDesc().setShaderType( nvrhi::ShaderType::Vertex ).setEntryName( "GuiVertex" ).setDebugName( "GuiVertex" ), vertexCode.data(), vertexCode.size() );
	const nvrhi::ShaderHandle pixelShader = rb->device->createShader(
		nvrhi::ShaderDesc().setShaderType( nvrhi::ShaderType::Pixel ).setEntryName( "GuiPixel" ).setDebugName( "GuiPixel" ), pixelCode.data(), pixelCode.size() );
	if ( !vertexShader || !pixelShader ) {
		error = "The graphics driver doesn't accept the shaders in shaders/gui.slang";
		return false;
	}
	rb->vertexShader = vertexShader;
	rb->pixelShader = pixelShader;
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
		common->Printf( "Only Vulkan and DirectX 12 use these shaders, see r_graphicsApi\n" );
	} else if ( RB_LoadShaders( error ) ) {
		common->Printf( "Loaded the shaders\n" );
	} else {
		common->Warning( "%s", error.c_str() );
	}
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
AlphaBlend

DirectX 12 doesn't allow the color factors for the alpha channel. These do the same there
================
*/
static nvrhi::BlendFactor AlphaBlend( nvrhi::BlendFactor factor ) {
	switch ( factor ) {
		case nvrhi::BlendFactor::SrcColor:			return nvrhi::BlendFactor::SrcAlpha;
		case nvrhi::BlendFactor::InvSrcColor:		return nvrhi::BlendFactor::InvSrcAlpha;
		case nvrhi::BlendFactor::DstColor:			return nvrhi::BlendFactor::DstAlpha;
		case nvrhi::BlendFactor::InvDstColor:		return nvrhi::BlendFactor::InvDstAlpha;
		case nvrhi::BlendFactor::SrcAlphaSaturate:	return nvrhi::BlendFactor::One;
		default:									return factor;
	}
}

/*
================
RB_GetPipeline
================
*/
static nvrhi::IGraphicsPipeline *RB_GetPipeline( int stateBits, nvrhi::IFramebuffer *framebuffer ) {
	const nvrhi::FramebufferInfoEx &info = framebuffer->getFramebufferInfo();
	nvrhi::GraphicsPipelineHandle &pipeline = rb->pipelines[std::make_pair( stateBits, info.colorFormats[0] )];
	if ( pipeline ) {
		return pipeline;
	}

	nvrhi::GraphicsPipelineDesc desc;
	desc.inputLayout = rb->inputLayout;
	desc.VS = rb->vertexShader;
	desc.PS = rb->pixelShader;
	desc.bindingLayouts = { rb->drawsLayout, rb->imageLayout };
	desc.renderState.rasterState.setCullNone();
	desc.renderState.rasterState.scissorEnable = true;
	desc.renderState.depthStencilState.disableDepthTest().disableDepthWrite();

	nvrhi::BlendState::RenderTarget &blend = desc.renderState.blendState.targets[0];
	blend.srcBlend = SourceBlend( stateBits );
	blend.destBlend = DestBlend( stateBits );
	blend.srcBlendAlpha = AlphaBlend( blend.srcBlend );
	blend.destBlendAlpha = AlphaBlend( blend.destBlend );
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

	Images

===============================================================================
*/

/*
================
AddressMode
================
*/
static nvrhi::SamplerAddressMode AddressMode( GLenum wrap ) {
	switch ( wrap ) {
		case GL_REPEAT:				return nvrhi::SamplerAddressMode::Wrap;
		case GL_CLAMP_TO_BORDER:	return nvrhi::SamplerAddressMode::Border;
		default:					return nvrhi::SamplerAddressMode::Clamp;
	}
}

/*
================
RB_GetSampler
================
*/
static nvrhi::ISampler *RB_GetSampler( const backendImage_t &image ) {
	const std::string key = va( "%x %x %x %x %g", image.minFilter, image.magFilter, image.wrapS, image.wrapT, image.maxAnisotropy );
	nvrhi::SamplerHandle &sampler = rb->samplers[key];
	if ( !sampler ) {
		nvrhi::SamplerDesc desc;
		desc.borderColor = nvrhi::Color( 0.0f );
		desc.minFilter = image.minFilter == GL_LINEAR || image.minFilter == GL_LINEAR_MIPMAP_NEAREST || image.minFilter == GL_LINEAR_MIPMAP_LINEAR;
		desc.magFilter = image.magFilter == GL_LINEAR;
		desc.mipFilter = image.minFilter == GL_NEAREST_MIPMAP_LINEAR || image.minFilter == GL_LINEAR_MIPMAP_LINEAR;
		desc.maxAnisotropy = desc.minFilter && desc.magFilter && desc.mipFilter ? image.maxAnisotropy : 1.0f;
		desc.addressU = AddressMode( image.wrapS );
		desc.addressV = AddressMode( image.wrapT );
		sampler = rb->device->createSampler( desc );
	}
	return sampler;
}

/*
================
RB_UseImage

Creates what the graphics card needs for this image if that doesn't exist yet. Returns false if it can't be used
================
*/
static bool RB_UseImage( backendImage_t &image ) {
	if ( image.width <= 0 || image.height <= 0 ) {
		return false;
	}

	if ( image.isTarget && !image.framebuffer && image.levels.empty() ) {
		// it wasn't a target before, so it needs another texture, which has to have some content
		image.levels.resize( 1 );
		image.levels[0].resize( image.width * image.height * 4 );
	}

	if ( !image.levels.empty() ) {
		// The texture can be used again, unless something in this frame still needs the old content
		bool reuse = image.texture && image.frameUsed != rb->frameNum;
		if ( reuse ) {
			const nvrhi::TextureDesc &old = image.texture->getDesc();
			reuse = old.width == image.width && old.height == image.height && old.format == image.format
					&& old.mipLevels == image.levels.size() && old.isRenderTarget == image.isTarget;
		}
		if ( !reuse ) {
			nvrhi::TextureDesc desc;
			desc.width = image.width;
			desc.height = image.height;
			desc.mipLevels = (uint32_t)image.levels.size();
			desc.format = image.format;
			desc.isRenderTarget = image.isTarget;
			desc.initialState = nvrhi::ResourceStates::ShaderResource;
			desc.keepInitialState = true;
			desc.debugName = "Image";
			image.texture = rb->device->createTexture( desc );
			image.framebuffer = nullptr;
			image.bindings = nullptr;
			if ( image.texture && image.isTarget ) {
				image.framebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( image.texture ) );
			}
		}
		if ( image.texture ) {
			rb->uploads.emplace_back();
			rb->uploads.back().texture = image.texture;
			rb->uploads.back().levels.swap( image.levels );
		}
		image.levels.clear();
	}
	if ( !image.texture ) {
		return false;
	}

	if ( !image.bindings ) {
		const bool mipmaps = image.minFilter != GL_LINEAR && image.minFilter != GL_NEAREST;
		nvrhi::BindingSetDesc desc;
		desc.bindings = {
			nvrhi::BindingSetItem::Texture_SRV( 0, image.texture, nvrhi::Format::UNKNOWN,
				nvrhi::TextureSubresourceSet( 0, mipmaps ? image.texture->getDesc().mipLevels : 1, 0, 1 ) ),
			nvrhi::BindingSetItem::Sampler( 0, RB_GetSampler( image ) ),
		};
		image.bindings = rb->device->createBindingSet( desc, rb->imageLayout );
	}
	image.frameUsed = rb->frameNum;
	return true;
}

/*
================
RB_BoundImage
================
*/
static backendImage_t *RB_BoundImage( GLenum target ) {
	// Only 2D images for now. Nothing in 2D uses cube maps or 3D textures
	if ( target != GL_TEXTURE_2D || rb == NULL ) {
		return NULL;
	}
	const auto image = rb->images.find( rb->boundImage );
	return image != rb->images.end() ? &image->second : NULL;
}

/*
================
ConvertPixels

Makes RGBA pixels the way OpenGL would do it for this internal format
================
*/
static bool ConvertPixels( imageLevel_t &level, GLint internalFormat, int width, int height, GLenum format, const byte *pixels ) {
	const int numPixels = width * height;

	level.assign( numPixels * 4, 0 );
	byte *out = level.data();
	if ( pixels == NULL ) {
		return true;
	}

	switch ( format ) {
		case GL_RGBA:
			memcpy( out, pixels, numPixels * 4 );
			break;
		case GL_BGRA_EXT:
			for ( int i = 0; i < numPixels; i++ ) {
				out[i * 4 + 0] = pixels[i * 4 + 2];
				out[i * 4 + 1] = pixels[i * 4 + 1];
				out[i * 4 + 2] = pixels[i * 4 + 0];
				out[i * 4 + 3] = pixels[i * 4 + 3];
			}
			break;
		case GL_BGR_EXT:
			for ( int i = 0; i < numPixels; i++ ) {
				out[i * 4 + 0] = pixels[i * 3 + 2];
				out[i * 4 + 1] = pixels[i * 3 + 1];
				out[i * 4 + 2] = pixels[i * 3 + 0];
				out[i * 4 + 3] = 255;
			}
			break;
		case GL_ALPHA:
			for ( int i = 0; i < numPixels; i++ ) {
				out[i * 4 + 3] = pixels[i];
			}
			break;
		default:
			return false;
	}

	for ( int i = 0; i < numPixels; i++, out += 4 ) {
		switch ( internalFormat ) {
			case GL_RGB:
			case GL_RGB5:
			case GL_RGB8:
			case GL_COMPRESSED_RGB_ARB:
			case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
				out[3] = 255;
				break;
			case GL_INTENSITY8:
				out[1] = out[2] = out[3] = out[0];
				break;
			case GL_LUMINANCE8:
				out[1] = out[2] = out[0];
				out[3] = 255;
				break;
			case GL_LUMINANCE8_ALPHA8:
				out[1] = out[2] = out[0];
				break;
			case GL_ALPHA8:
				out[0] = out[1] = out[2] = 255;
				break;
		}
	}
	return true;
}

/*
================
RB_SetImageLevel

Returns NULL if the level doesn't fit to those before it
================
*/
static imageLevel_t *RB_SetImageLevel( backendImage_t &image, int level, int width, int height, nvrhi::Format format ) {
	if ( level == 0 ) {
		image.levels.clear();
		image.width = width;
		image.height = height;
		image.format = format;
	} else if ( level != (int)image.levels.size() || format != image.format
				|| width != Max( image.width >> level, 1 ) || height != Max( image.height >> level, 1 ) ) {
		return NULL;
	}
	image.levels.emplace_back();
	return &image.levels.back();
}

/*
===============================================================================

	Replacements for OpenGL's functions. They only support what the engine uses. Images can still be
	deleted after the graphics system has been shut down, where these do nothing.

===============================================================================
*/

/*
================
GL_Nothing

For everything that isn't in the table below
================
*/
static intptr_t APIENTRY GL_Nothing() {
	return 0;
}

/*
================
GL_GetString
================
*/
static const GLubyte *APIENTRY GL_GetString( GLenum name ) {
	switch ( name ) {
		case GL_VENDOR:
			return (const GLubyte *)rb->vendor.c_str();
		case GL_RENDERER:
			return (const GLubyte *)rb->renderer.c_str();
		case GL_VERSION:
			return (const GLubyte *)( rb->d3d12 ? "2.1, replaced by DirectX 12" : "2.1, replaced by Vulkan" );
		case GL_EXTENSIONS:
			// Without GL_ARB_vertex_buffer_object, vertexes stay in memory, where they are needed here.
			// The programs do nothing, but materials are only complete if they are supported
			return (const GLubyte *)"GL_ARB_multitexture GL_ARB_texture_env_combine GL_ARB_texture_cube_map GL_ARB_texture_env_dot3 "
				"GL_ARB_texture_env_add GL_ARB_texture_non_power_of_two GL_ARB_texture_compression GL_EXT_texture_compression_s3tc "
				"GL_ARB_texture_compression_bptc GL_EXT_texture_filter_anisotropic GL_EXT_texture3D GL_EXT_stencil_wrap "
				"GL_ARB_vertex_program GL_ARB_fragment_program";
		default:
			return (const GLubyte *)"";
	}
}

/*
================
GL_GetIntegerv
================
*/
static void APIENTRY GL_GetIntegerv( GLenum name, GLint *value ) {
	switch ( name ) {
		case GL_MAX_TEXTURE_SIZE:
			*value = 16384;
			break;
		case GL_MAX_TEXTURE_UNITS_ARB:
		case GL_MAX_TEXTURE_COORDS_ARB:
			*value = 8;
			break;
		case GL_MAX_TEXTURE_IMAGE_UNITS_ARB:
			*value = 16;
			break;
		case GL_PROGRAM_ERROR_POSITION_ARB:
			*value = -1;
			break;
		case GL_TEXTURE_BINDING_2D:
			*value = rb != NULL ? rb->boundImage : 0;
			break;
		default:
			*value = 0;
			break;
	}
}

/*
================
GL_GetFloatv
================
*/
static void APIENTRY GL_GetFloatv( GLenum name, GLfloat *value ) {
	*value = name == GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT ? 16.0f : 0.0f;
}

/*
================
GL_GenTextures
================
*/
static void APIENTRY GL_GenTextures( GLsizei count, GLuint *names ) {
	for ( int i = 0; i < count; i++ ) {
		names[i] = 0;
		if ( rb != NULL ) {
			names[i] = ++rb->lastImage;
			rb->images[names[i]];
		}
	}
}

/*
================
GL_DeleteTextures

Draw calls that still use the image keep what they need of it
================
*/
static void APIENTRY GL_DeleteTextures( GLsizei count, const GLuint *names ) {
	for ( int i = 0; i < count && rb != NULL; i++ ) {
		rb->images.erase( names[i] );
	}
}

/*
================
GL_BindTexture
================
*/
static void APIENTRY GL_BindTexture( GLenum target, GLuint name ) {
	if ( target == GL_TEXTURE_2D && rb != NULL ) {
		rb->boundImage = name;
	}
}

/*
================
GL_TexImage2D
================
*/
static void APIENTRY GL_TexImage2D( GLenum target, GLint level, GLint internalFormat, GLsizei width, GLsizei height, GLint border,
									GLenum format, GLenum type, const GLvoid *pixels ) {
	backendImage_t *image = RB_BoundImage( target );
	if ( image == NULL || type != GL_UNSIGNED_BYTE || format == GL_DEPTH_COMPONENT ) {
		return;
	}
	imageLevel_t *data = RB_SetImageLevel( *image, level, width, height, nvrhi::Format::RGBA8_UNORM );
	if ( data != NULL && !ConvertPixels( *data, internalFormat, width, height, format, (const byte *)pixels ) ) {
		common->Warning( "Images with the OpenGL format 0x%x aren't supported", format );
	}
}

/*
================
GL_TexSubImage2D
================
*/
static void APIENTRY GL_TexSubImage2D( GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height,
										GLenum format, GLenum type, const GLvoid *pixels ) {
	backendImage_t *image = RB_BoundImage( target );
	if ( image == NULL ) {
		return;
	}
	if ( level != 0 || x != 0 || y != 0 || width != image->width || height != image->height ) {
		common->Warning( "Changing a part of an image isn't supported" );
		return;
	}
	// only for videos, which have no alpha channel
	GL_TexImage2D( target, 0, GL_RGB8, width, height, 0, format, type, pixels );
}

/*
================
GL_CompressedTexImage2D
================
*/
static void APIENTRY GL_CompressedTexImage2D( GLenum target, GLint level, GLenum internalFormat, GLsizei width, GLsizei height, GLint border,
												GLsizei size, const GLvoid *pixels ) {
	nvrhi::Format format;
	switch ( internalFormat ) {
		case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
		case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
			format = nvrhi::Format::BC1_UNORM;
			break;
		case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
			format = nvrhi::Format::BC2_UNORM;
			break;
		case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
			format = nvrhi::Format::BC3_UNORM;
			break;
		case GL_COMPRESSED_RGBA_BPTC_UNORM_ARB:
			format = nvrhi::Format::BC7_UNORM;
			break;
		default:
			common->Warning( "Images with the OpenGL format 0x%x aren't supported", internalFormat );
			return;
	}
	backendImage_t *image = RB_BoundImage( target );
	if ( image == NULL ) {
		return;
	}
	if ( imageLevel_t *data = RB_SetImageLevel( *image, level, width, height, format ) ) {
		data->assign( (const byte *)pixels, (const byte *)pixels + size );
	}
}

/*
================
GL_TexParameterf
================
*/
static void APIENTRY GL_TexParameterf( GLenum target, GLenum name, GLfloat value ) {
	backendImage_t *image = RB_BoundImage( target );
	if ( image == NULL ) {
		return;
	}
	switch ( name ) {
		case GL_TEXTURE_MIN_FILTER:
			image->minFilter = (GLenum)value;
			break;
		case GL_TEXTURE_MAG_FILTER:
			image->magFilter = (GLenum)value;
			break;
		case GL_TEXTURE_WRAP_S:
			image->wrapS = (GLenum)value;
			break;
		case GL_TEXTURE_WRAP_T:
			image->wrapT = (GLenum)value;
			break;
		case GL_TEXTURE_MAX_ANISOTROPY_EXT:
			image->maxAnisotropy = value;
			break;
		default:
			return;
	}
	image->bindings = nullptr;
}

/*
================
GL_TexParameteri
================
*/
static void APIENTRY GL_TexParameteri( GLenum target, GLenum name, GLint value ) {
	GL_TexParameterf( target, name, (GLfloat)value );
}

static void RB_CopyPicture( backendImage_t &image, int imageX, int imageY, int x, int y, int width, int height );
static void RB_ReadPicture( int x, int y, int width, int height, int bytesPerPixel, byte *pixels );

/*
================
GL_CopyTexSubImage2D
================
*/
static void APIENTRY GL_CopyTexSubImage2D( GLenum target, GLint level, GLint imageX, GLint imageY, GLint x, GLint y, GLsizei width, GLsizei height ) {
	backendImage_t *image = RB_BoundImage( target );
	if ( image != NULL && level == 0 ) {
		RB_CopyPicture( *image, imageX, imageY, x, y, width, height );
	}
}

/*
================
GL_CopyTexImage2D
================
*/
static void APIENTRY GL_CopyTexImage2D( GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border ) {
	GL_TexImage2D( target, level, GL_RGB8, width, height, border, GL_RGBA, GL_UNSIGNED_BYTE, NULL );
	GL_CopyTexSubImage2D( target, level, 0, 0, x, y, width, height );
}

/*
================
GL_ReadPixels
================
*/
static void APIENTRY GL_ReadPixels( GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, GLvoid *pixels ) {
	if ( rb != NULL && type == GL_UNSIGNED_BYTE && ( format == GL_RGB || format == GL_RGBA ) ) {
		RB_ReadPicture( x, y, width, height, format == GL_RGB ? 3 : 4, (byte *)pixels );
	}
}

static const struct {
	const char *	name;
	void *			function;
} glFunctions[] = {
	{ "glGetString", (void *)GL_GetString },
	{ "glGetIntegerv", (void *)GL_GetIntegerv },
	{ "glGetFloatv", (void *)GL_GetFloatv },
	{ "glGenTextures", (void *)GL_GenTextures },
	{ "glDeleteTextures", (void *)GL_DeleteTextures },
	{ "glBindTexture", (void *)GL_BindTexture },
	{ "glTexImage2D", (void *)GL_TexImage2D },
	{ "glTexSubImage2D", (void *)GL_TexSubImage2D },
	{ "glCompressedTexImage2DARB", (void *)GL_CompressedTexImage2D },
	{ "glTexParameterf", (void *)GL_TexParameterf },
	{ "glTexParameteri", (void *)GL_TexParameteri },
	{ "glCopyTexImage2D", (void *)GL_CopyTexImage2D },
	{ "glCopyTexSubImage2D", (void *)GL_CopyTexSubImage2D },
	{ "glReadPixels", (void *)GL_ReadPixels },
};

/*
================
idRenderBackend::GetProcAddress
================
*/
void *idRenderBackend::GetProcAddress( const char *name ) const {
	for ( const auto &function : glFunctions ) {
		if ( strcmp( function.name, name ) == 0 ) {
			return function.function;
		}
	}
	return (void *)GL_Nothing;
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
	if ( rb->picture && rb->picture->getDesc().width == width && rb->picture->getDesc().height == height ) {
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
	rb->picture = rb->device->createTexture( desc );
	rb->pictureFramebuffer = rb->device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( rb->picture ) );

	backendImage_t sampling;
	sampling.minFilter = sampling.magFilter = GL_LINEAR;
	sampling.wrapS = sampling.wrapT = GL_CLAMP_TO_EDGE;
	nvrhi::BindingSetDesc setDesc;
	setDesc.bindings = {
		nvrhi::BindingSetItem::Texture_SRV( 0, rb->picture ),
		nvrhi::BindingSetItem::Sampler( 0, RB_GetSampler( sampling ) ),
	};
	rb->pictureBindings = rb->device->createBindingSet( setDesc, rb->imageLayout );
}

/*
================
RB_InitParms
================
*/
static void RB_InitParms( drawParms_t &parms ) {
	memset( &parms, 0, sizeof( parms ) );
	parms.mvp[0] = parms.mvp[5] = parms.mvp[10] = parms.mvp[15] = 1.0f;
	parms.texMatrixS[0] = parms.texMatrixT[1] = 1.0f;
	parms.color[0] = parms.color[1] = parms.color[2] = parms.color[3] = 1.0f;
}

/*
================
RB_CopyRectangle

Draws a part of the frame's picture, from the top at t1 to the bottom at t2, over the whole viewport
================
*/
static void RB_CopyRectangle( nvrhi::IFramebuffer *framebuffer, const nvrhi::Viewport &viewport, float s1, float t1, float s2, float t2 ) {
	const nvrhi::FramebufferInfoEx &info = framebuffer->getFramebufferInfo();
	const guiVertex_t corners[4] = {
		{ { -1.0f, 1.0f, 0.0f }, { s1, t1 }, { 255, 255, 255, 255 } },
		{ { 1.0f, 1.0f, 0.0f }, { s2, t1 }, { 255, 255, 255, 255 } },
		{ { 1.0f, -1.0f, 0.0f }, { s2, t2 }, { 255, 255, 255, 255 } },
		{ { -1.0f, -1.0f, 0.0f }, { s1, t2 }, { 255, 255, 255, 255 } },
	};
	const unsigned int indexes[6] = { 0, 1, 2, 0, 2, 3 };

	drawParms_t parms;
	RB_InitParms( parms );
	parms.opaque = 1;

	drawCall_t draw;
	draw.framebuffer = framebuffer;
	draw.image = rb->pictureBindings;
	draw.blendBits = 0;
	draw.viewport = viewport;
	draw.scissor = nvrhi::Rect( info.width, info.height );
	draw.firstIndex = (int)rb->indexes.size();
	draw.numIndexes = 6;
	draw.firstVertex = (int)rb->vertexes.size();

	rb->vertexes.insert( rb->vertexes.end(), corners, corners + 4 );
	rb->indexes.insert( rb->indexes.end(), indexes, indexes + 6 );
	rb->parms.push_back( parms );
	rb->drawCalls.push_back( draw );
}

/*
================
RB_CopyPicture

The coordinates start at the bottom, like all of OpenGL's. The first row of OpenGL's images is the bottom one, too
================
*/
static void RB_CopyPicture( backendImage_t &image, int imageX, int imageY, int x, int y, int width, int height ) {
	if ( !rb->picture || width <= 0 || height <= 0 ) {
		return;
	}
	image.isTarget = true;
	image.format = nvrhi::Format::RGBA8_UNORM;
	if ( !RB_UseImage( image ) || !image.framebuffer ) {
		return;
	}
	const float pictureWidth = (float)rb->picture->getDesc().width;
	const float pictureHeight = (float)rb->picture->getDesc().height;
	const nvrhi::Viewport viewport( (float)imageX, (float)( imageX + width ), (float)imageY, (float)( imageY + height ), 0.0f, 1.0f );
	RB_CopyRectangle( image.framebuffer, viewport, x / pictureWidth, ( pictureHeight - y ) / pictureHeight,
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
RB_RecordDrawCalls

Everything since the last time, to the open command list
================
*/
static void RB_RecordDrawCalls() {
	nvrhi::ICommandList *commandList = rb->commandList;

	for ( const imageUpload_t &upload : rb->uploads ) {
		const nvrhi::TextureDesc &desc = upload.texture->getDesc();
		const nvrhi::FormatInfo &format = nvrhi::getFormatInfo( desc.format );
		for ( size_t level = 0; level < upload.levels.size(); level++ ) {
			const int blocks = ( Max( (int)( desc.width >> level ), 1 ) + format.blockSize - 1 ) / format.blockSize;
			commandList->writeTexture( upload.texture, 0, (uint32_t)level, upload.levels[level].data(), blocks * format.bytesPerBlock );
		}
	}
	rb->uploads.clear();

	if ( !rb->pictureStarted ) {
		commandList->clearTextureFloat( rb->picture, nvrhi::AllSubresources, nvrhi::Color( 0.0f, 0.0f, 0.0f, 1.0f ) );
		rb->pictureStarted = true;
	}

	if ( !rb->drawCalls.empty() ) {
		const size_t vertexBytes = rb->vertexes.size() * sizeof( guiVertex_t );
		const size_t indexBytes = rb->indexes.size() * sizeof( unsigned int );
		const size_t parmsBytes = rb->parms.size() * sizeof( drawParms_t );
		const size_t numberBytes = rb->parms.size() * sizeof( unsigned int );

		RB_ReserveBuffer( rb->vertexBuffer, vertexBytes, nvrhi::BufferDesc().setIsVertexBuffer( true ).setDebugName( "Vertexes" ).setInitialState( nvrhi::ResourceStates::VertexBuffer ) );
		RB_ReserveBuffer( rb->indexBuffer, indexBytes, nvrhi::BufferDesc().setIsIndexBuffer( true ).setDebugName( "Indexes" ).setInitialState( nvrhi::ResourceStates::IndexBuffer ) );
		if ( RB_ReserveBuffer( rb->parmsBuffer, parmsBytes, nvrhi::BufferDesc().setStructStride( sizeof( drawParms_t ) ).setDebugName( "Draw parms" ).setInitialState( nvrhi::ResourceStates::ShaderResource ) ) ) {
			nvrhi::BindingSetDesc desc;
			desc.bindings = { nvrhi::BindingSetItem::StructuredBuffer_SRV( 0, rb->parmsBuffer ) };
			rb->parmsBindings = rb->device->createBindingSet( desc, rb->drawsLayout );
		}
		if ( RB_ReserveBuffer( rb->drawNumberBuffer, numberBytes, nvrhi::BufferDesc().setIsVertexBuffer( true ).setDebugName( "Draw numbers" ).setInitialState( nvrhi::ResourceStates::VertexBuffer ) ) ) {
			std::vector<unsigned int> numbers( (size_t)rb->drawNumberBuffer->getDesc().byteSize / sizeof( unsigned int ) );
			for ( size_t i = 0; i < numbers.size(); i++ ) {
				numbers[i] = (unsigned int)i;
			}
			commandList->writeBuffer( rb->drawNumberBuffer, numbers.data(), numbers.size() * sizeof( unsigned int ) );
		}
		commandList->writeBuffer( rb->vertexBuffer, rb->vertexes.data(), vertexBytes );
		commandList->writeBuffer( rb->indexBuffer, rb->indexes.data(), indexBytes );
		commandList->writeBuffer( rb->parmsBuffer, rb->parms.data(), parmsBytes );
	}

	for ( size_t i = 0; i < rb->drawCalls.size(); i++ ) {
		const drawCall_t &draw = rb->drawCalls[i];
		nvrhi::IFramebuffer *framebuffer = draw.framebuffer ? draw.framebuffer : rb->pictureFramebuffer;
		nvrhi::GraphicsState state;
		state.pipeline = RB_GetPipeline( draw.blendBits, framebuffer );
		if ( state.pipeline == NULL ) {
			continue;
		}
		state.framebuffer = framebuffer;
		state.viewport.addViewport( draw.viewport ).addScissorRect( draw.scissor );
		state.bindings = { rb->parmsBindings, draw.image };
		state.vertexBuffers = {
			nvrhi::VertexBufferBinding().setBuffer( rb->vertexBuffer ).setSlot( 0 ),
			nvrhi::VertexBufferBinding().setBuffer( rb->drawNumberBuffer ).setSlot( 1 ),
		};
		state.indexBuffer = nvrhi::IndexBufferBinding().setBuffer( rb->indexBuffer ).setFormat( nvrhi::Format::R32_UINT );
		commandList->setGraphicsState( state );
		commandList->drawIndexed( nvrhi::DrawArguments().setVertexCount( draw.numIndexes ).setStartIndexLocation( draw.firstIndex )
									.setStartVertexLocation( draw.firstVertex ).setStartInstanceLocation( (uint32_t)i ) );
	}

	rb->vertexes.clear();
	rb->indexes.clear();
	rb->parms.clear();
	rb->drawCalls.clear();
	rb->frameNum++;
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
start at a multiple of 4 bytes, like in OpenGL
================
*/
static void RB_ReadPicture( int x, int y, int width, int height, int bytesPerPixel, byte *pixels ) {
	const int rowBytes = ( width * bytesPerPixel + 3 ) & ~3;
	memset( pixels, 0, rowBytes * height );
	if ( rb->graphics->HasFailed() || !rb->picture ) {
		return;
	}

	rb->graphics->Guard( [&]() {
		nvrhi::TextureDesc desc = rb->picture->getDesc();
		const nvrhi::StagingTextureHandle staging = rb->device->createStagingTexture( desc, nvrhi::CpuAccessMode::Read );
		rb->commandList->open();
		if ( !rb->drawCalls.empty() ) {
			RB_RecordDrawCalls();
		}
		rb->commandList->copyTexture( staging, nvrhi::TextureSlice(), rb->picture, nvrhi::TextureSlice() );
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

Changes a rectangle that starts at the bottom to one that starts at the top and is inside of the picture
================
*/
static nvrhi::Rect RB_Rectangle( int x, int y, int width, int height ) {
	const int pictureWidth = rb->picture->getDesc().width;
	const int pictureHeight = rb->picture->getDesc().height;
	nvrhi::Rect rect;
	rect.minX = idMath::ClampInt( 0, pictureWidth, x );
	rect.maxX = idMath::ClampInt( rect.minX, pictureWidth, x + width );
	rect.minY = idMath::ClampInt( 0, pictureHeight, pictureHeight - y - height );
	rect.maxY = idMath::ClampInt( rect.minY, pictureHeight, pictureHeight - y );
	return rect;
}

/*
================
RB_DrawSurface2D

The old style stages of RB_STD_T_RenderShaderPasses
================
*/
static void RB_DrawSurface2D( const drawSurf_t *surf, const nvrhi::Viewport &viewport ) {
	const srfTriangles_t *	tri = surf->geo;
	const idMaterial *		shader = surf->material;
	const float *			regs = surf->shaderRegisters;
	const viewDef_t *		viewDef = backEnd.viewDef;

	if ( !shader->HasAmbient() || shader->IsPortalSky() || shader->SuppressInSubview() || !tri->numIndexes || !tri->ambientCache ) {
		return;
	}

	drawCall_t draw;
	draw.viewport = viewport;
	if ( r_useScissor.GetBool() ) {
		draw.scissor = RB_Rectangle( viewDef->viewport.x1 + surf->scissorRect.x1, viewDef->viewport.y1 + surf->scissorRect.y1,
										surf->scissorRect.x2 + 1 - surf->scissorRect.x1, surf->scissorRect.y2 + 1 - surf->scissorRect.y1 );
	} else {
		draw.scissor = nvrhi::Rect( rb->picture->getDesc().width, rb->picture->getDesc().height );
	}
	if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
		return;
	}
	draw.firstIndex = -1;		// the vertexes are only needed if a stage is drawn
	draw.numIndexes = tri->numIndexes;
	draw.firstVertex = (int)rb->vertexes.size();

	drawParms_t parms;
	RB_InitParms( parms );
	myGlMultMatrix( surf->space->modelViewMatrix, viewDef->projectionMatrix, parms.mvp );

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

		// this also uploads the current picture of a video
		rb->boundImage = 0;
		backEnd.glState.tmu[backEnd.glState.currenttmu].current2DMap = -1;
		RB_BindVariableStageImage( &pStage->texture, regs );
		backendImage_t *image = RB_BoundImage( GL_TEXTURE_2D );
		if ( image == NULL || !RB_UseImage( *image ) ) {
			continue;
		}

		parms.vertexColor = pStage->vertexColor == SVC_IGNORE ? 0 : pStage->vertexColor == SVC_MODULATE ? 1 : 2;
		switch ( pStage->drawStateBits & GLS_ATEST_BITS ) {
			case GLS_ATEST_EQ_255:
				parms.alphaTest = 1;
				break;
			case GLS_ATEST_LT_128:
				parms.alphaTest = 2;
				break;
			case GLS_ATEST_GE_128:
				parms.alphaTest = 3;
				break;
			default:
				parms.alphaTest = 0;
				break;
		}

		float matrix[16];
		if ( pStage->texture.hasMatrix ) {
			RB_GetShaderTextureMatrix( regs, &pStage->texture, matrix );
		} else {
			memcpy( matrix, mat4_identity.ToFloatPtr(), sizeof( matrix ) );
		}
		for ( int i = 0; i < 4; i++ ) {
			parms.texMatrixS[i] = matrix[i * 4 + 0];
			parms.texMatrixT[i] = matrix[i * 4 + 1];
		}

		if ( draw.firstIndex < 0 ) {
			draw.firstIndex = (int)rb->indexes.size();
			rb->indexes.insert( rb->indexes.end(), tri->indexes, tri->indexes + tri->numIndexes );
			const idDrawVert *verts = (const idDrawVert *)vertexCache.Position( tri->ambientCache );
			for ( int i = 0; i < tri->numVerts; i++ ) {
				const idDrawVert &vert = verts[i];
				const guiVertex_t vertex = {
					{ vert.xyz[0], vert.xyz[1], vert.xyz[2] },
					{ vert.st[0], vert.st[1] },
					{ vert.color[0], vert.color[1], vert.color[2], vert.color[3] }
				};
				rb->vertexes.push_back( vertex );
			}
		}
		draw.image = image->bindings;
		draw.blendBits = pStage->drawStateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS | GLS_COLORMASK | GLS_ALPHAMASK );
		rb->parms.push_back( parms );
		rb->drawCalls.push_back( draw );
	}
}

/*
================
RB_DrawView2D
================
*/
static void RB_DrawView2D( const drawSurfsCommand_t *cmd ) {
	const viewDef_t *viewDef = cmd->viewDef;

	backEnd.viewDef = cmd->viewDef;
	if ( viewDef->viewEntitys || r_skipRender.GetBool() ) {
		return;
	}

	const float left = (float)( tr.viewportOffset[0] + viewDef->viewport.x1 );
	const float bottom = (float)( tr.viewportOffset[1] + viewDef->viewport.y1 );
	const float width = (float)( viewDef->viewport.x2 + 1 - viewDef->viewport.x1 );
	const float height = (float)( viewDef->viewport.y2 + 1 - viewDef->viewport.y1 );
	const float top = rb->picture->getDesc().height - bottom - height;
	const nvrhi::Viewport viewport( left, left + width, top, top + height, 0.0f, 1.0f );

	for ( int i = 0; i < viewDef->numDrawSurfs; i++ ) {
		RB_DrawSurface2D( viewDef->drawSurfs[i], viewport );
	}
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
	if ( !rb->picture || size.x <= 0.0f || size.y <= 0.0f ) {
		return;
	}
	const int pictureHeight = rb->picture->getDesc().height;

	drawParms_t parms;
	RB_InitParms( parms );
	parms.mvp[0] = 2.0f / size.x;
	parms.mvp[5] = -2.0f / size.y;
	parms.mvp[12] = -1.0f - position.x * parms.mvp[0];
	parms.mvp[13] = 1.0f - position.y * parms.mvp[5];
	parms.vertexColor = 1;

	for ( const ImDrawList *list : drawData->CmdLists ) {
		const int firstVertex = (int)rb->vertexes.size();
		const int firstIndex = (int)rb->indexes.size();
		for ( const ImDrawVert &vert : list->VtxBuffer ) {
			guiVertex_t vertex = { { vert.pos.x, vert.pos.y, 0.0f }, { vert.uv.x, vert.uv.y } };
			memcpy( vertex.color, &vert.col, sizeof( vertex.color ) );
			rb->vertexes.push_back( vertex );
		}
		for ( const ImDrawIdx index : list->IdxBuffer ) {
			rb->indexes.push_back( index );
		}
		for ( const ImDrawCmd &cmd : list->CmdBuffer ) {
			const auto image = rb->images.find( (GLuint)cmd.GetTexID() );
			if ( cmd.UserCallback != NULL || image == rb->images.end() || !RB_UseImage( image->second ) ) {
				continue;
			}
			const int x = (int)( ( cmd.ClipRect.x - position.x ) * scale.x );
			const int y = (int)( ( cmd.ClipRect.y - position.y ) * scale.y );
			const int x2 = (int)( ( cmd.ClipRect.z - position.x ) * scale.x );
			const int y2 = (int)( ( cmd.ClipRect.w - position.y ) * scale.y );

			drawCall_t draw;
			draw.image = image->second.bindings;
			draw.blendBits = GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA;
			draw.viewport = nvrhi::Viewport( size.x * scale.x, size.y * scale.y );
			draw.scissor = RB_Rectangle( x, pictureHeight - y2, x2 - x, y2 - y );
			if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
				continue;
			}
			draw.firstIndex = firstIndex + cmd.IdxOffset;
			draw.numIndexes = cmd.ElemCount;
			draw.firstVertex = firstVertex + cmd.VtxOffset;
			rb->parms.push_back( parms );
			rb->drawCalls.push_back( draw );
		}
	}
#endif
}

/*
================
RB_ShowPicture

Ends the frame
================
*/
static void RB_ShowPicture() {
	rb->graphics->Guard( []() {
		nvrhi::IFramebuffer *target = rb->window->BeginFrame( glConfig.vidWidth, glConfig.vidHeight, GLimp_GetSwapInterval() != 0 );
		if ( rb->graphics->HasFailed() ) {
			return;
		}
		if ( target != NULL ) {
			RB_CopyRectangle( target, target->getFramebufferInfo().getViewport(), 0.0f, 0.0f, 1.0f, 1.0f );
		}
		{
			idWatchedStep step( "record the frame" );
			rb->commandList->open();
			RB_RecordDrawCalls();
			rb->commandList->close();
		}
		if ( target != NULL ) {
			rb->window->EndFrame( rb->commandList );
		} else {
			// for example if the window is minimized. Images can still be uploaded or copied
			rb->graphics->Execute( rb->commandList );
			rb->graphics->WaitForIdle();
			rb->device->runGarbageCollection();
		}
	} );
	RB_CheckDevice();
	rb->pictureStarted = false;
	RB_CreatePicture();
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
	}

	for ( const emptyCommand_t *cmd = (const emptyCommand_t *)cmds; cmd != NULL; cmd = (const emptyCommand_t *)cmd->next ) {
		switch ( cmd->commandId ) {
			case RC_NOP:
				break;
			case RC_DRAW_VIEW:
				RB_DrawView2D( (const drawSurfsCommand_t *)cmd );
				break;
			case RC_SET_BUFFER:
				backEnd.frameCount = ( (const setBufferCommand_t *)cmd )->frameCount;
				break;
			case RC_SWAP_BUFFERS:
				D3::ImGuiHooks::EndFrame();
				RB_ShowPicture();
				break;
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
idRenderBackend::IsWanted
================
*/
bool idRenderBackend::IsWanted() const {
	return idStr::Icmp( r_graphicsApi.GetString(), "opengl" ) != 0;
}

/*
================
idRenderBackend::GetApiName
================
*/
const char *idRenderBackend::GetApiName() const {
	const bool d3d12 = rb != NULL ? rb->d3d12 : idStr::Icmp( r_graphicsApi.GetString(), "d3d12" ) == 0;
	return d3d12 ? "DirectX 12" : "Vulkan";
}

/*
================
RB_CreateObjects

What doesn't depend on the window's size or on images
================
*/
static bool RB_CreateObjects( std::string &error ) {
	rb->commandList = rb->device->createCommandList();

	// these have to match the registers in gui.slang
	nvrhi::BindingLayoutDesc layoutDesc;
	layoutDesc.visibility = nvrhi::ShaderType::AllGraphics;
	layoutDesc.registerSpaceIsDescriptorSet = true;
	layoutDesc.bindings = { nvrhi::BindingLayoutItem::StructuredBuffer_SRV( 0 ) };
	rb->drawsLayout = rb->device->createBindingLayout( layoutDesc );
	layoutDesc.registerSpace = 1;
	layoutDesc.visibility = nvrhi::ShaderType::Pixel;
	layoutDesc.bindings = { nvrhi::BindingLayoutItem::Texture_SRV( 0 ), nvrhi::BindingLayoutItem::Sampler( 0 ) };
	rb->imageLayout = rb->device->createBindingLayout( layoutDesc );

	if ( !rb->compiler.Init( rb->d3d12, error ) || !RB_LoadShaders( error ) ) {
		return false;
	}

	const uint32_t stride = sizeof( guiVertex_t );
	const nvrhi::VertexAttributeDesc attributes[] = {
		nvrhi::VertexAttributeDesc().setName( "POSITION" ).setFormat( nvrhi::Format::RGB32_FLOAT ).setOffset( offsetof( guiVertex_t, xyz ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "TEXCOORD" ).setFormat( nvrhi::Format::RG32_FLOAT ).setOffset( offsetof( guiVertex_t, st ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "COLOR" ).setFormat( nvrhi::Format::RGBA8_UNORM ).setOffset( offsetof( guiVertex_t, color ) ).setElementStride( stride ),
		nvrhi::VertexAttributeDesc().setName( "DRAW" ).setFormat( nvrhi::Format::R32_UINT ).setBufferIndex( 1 ).setElementStride( sizeof( unsigned int ) ).setIsInstanced( true ),
	};
	rb->inputLayout = rb->device->createInputLayout( attributes, sizeof( attributes ) / sizeof( attributes[0] ) );
	return true;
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
	cmdSystem->AddCommand( "reloadShaders", R_ReloadShaders_f, CMD_FL_RENDERER, "compiles the shaders for Vulkan or DirectX 12 again" );
	// they are printed to the console instead
	graphicsMessages.printToStderr = false;

	graphicsDeviceParms_t parms;
	parms.d3d12 = idStr::Icmp( r_graphicsApi.GetString(), "d3d12" ) == 0;
	parms.validation = r_graphicsValidation.GetBool();
	parms.software = r_graphicsSoftware.GetBool();
	parms.vulkanInstanceExtensions.assign( window.vulkanExtensions, window.vulkanExtensions + window.numVulkanExtensions );
	if ( window.vulkanLibrary != NULL ) {
		parms.vulkanLibrary = window.vulkanLibrary;
	}

	graphicsWindow_t graphicsWindow;
	graphicsWindow.handle = window.handle;
	if ( window.createVulkanSurface != NULL ) {
		graphicsWindow.createVulkanSurface = window.createVulkanSurface;
	}

	common->Printf( "Initializing %s\n", GetApiName() );
	std::string error;
	bool started = false;
	rb = state = new renderBackendState_t;
	rb->d3d12 = parms.d3d12;
	{
		idWatchedStep step( "start the graphics system", 60 );
		rb->graphics.reset( idGraphicsDevice::Create( parms, error ) );
		if ( rb->graphics ) {
			rb->graphics->Guard( [&]() {
				rb->device = rb->graphics->GetDevice();
				rb->window.reset( rb->graphics->CreateViewport( graphicsWindow, error ) );
				if ( rb->window && RB_CreateObjects( error ) ) {
					RB_CreatePicture();
					// some drivers only read the shaders now
					started = RB_GetPipeline( 0, rb->pictureFramebuffer ) != NULL;
					if ( !started ) {
						error = "The graphics driver can't use shaders/gui.slang";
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
		common->Warning( "Can't use %s: %s", GetApiName(), error.c_str() );
		Shutdown();
		return false;
	}
	rb->renderer = rb->graphics->GetName();
	rb->vendor = GetApiName();
	Watchdog_SetReport( rb->graphics->GetReport() );
	common->Printf( "%s%s", rb->graphics->GetReport().c_str(), va( "Shader compiler: Slang %s\n", rb->compiler.GetVersion() ) );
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
	// nothing can be freed safely after the graphics system has stopped working
	if ( !rb->graphics || ( !rb->graphics->HasFailed() && rb->graphics->WaitForIdle() ) ) {
		delete state;
	}
	rb = state = NULL;
}
