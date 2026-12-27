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
nvrhi::ISampler *RB_GetSampler( const backendImage_t &image ) {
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
RB_TextureItem
================
*/
static nvrhi::BindingSetItem RB_TextureItem( int slot, const backendImage_t &image ) {
	const bool mipmaps = image.minFilter != GL_LINEAR && image.minFilter != GL_NEAREST;
	return nvrhi::BindingSetItem::Texture_SRV( slot, image.texture, nvrhi::Format::UNKNOWN,
		nvrhi::TextureSubresourceSet( 0, mipmaps ? image.texture->getDesc().mipLevels : 1, 0, image.NumSides() ) );
}

/*
================
RB_GetImageSet
================
*/
nvrhi::IBindingSet *RB_GetImageSet( backendImage_t * const *images, int numImages ) {
	imageSetKey_t key = {};
	for ( int i = 0; i < numImages; i++ ) {
		key[i * 2] = images[i]->texture;
		key[i * 2 + 1] = RB_GetSampler( *images[i] );
	}

	imageSet_t &set = rb->imageSets[key];
	set.frameUsed = rb->frameNum;
	if ( !set.bindings ) {
		nvrhi::BindingSetDesc desc;
		for ( int i = 0; i < numImages; i++ ) {
			desc.bindings.push_back( RB_TextureItem( i, *images[i] ) );
			desc.bindings.push_back( nvrhi::BindingSetItem::Sampler( i, RB_GetSampler( *images[i] ) ) );
		}
		set.bindings = rb->device->createBindingSet( desc, rb->imageLayouts[numImages] );
	}
	return set.bindings;
}

/*
================
RB_FreeUnusedImageSets

They keep their textures, also if the image was deleted
================
*/
void RB_FreeUnusedImageSets() {
	static const int MAX_UNUSED_FRAMES = 300;

	if ( rb->frameNum % MAX_UNUSED_FRAMES != 0 ) {
		return;
	}
	for ( auto set = rb->imageSets.begin(); set != rb->imageSets.end(); ) {
		if ( rb->frameNum - set->second.frameUsed > MAX_UNUSED_FRAMES ) {
			set = rb->imageSets.erase( set );
		} else {
			++set;
		}
	}
}

/*
================
RB_UseImage

Returns false if the image can't be used
================
*/
bool RB_UseImage( backendImage_t &image ) {
	const int numSides = image.NumSides();
	if ( image.width <= 0 || image.height <= 0 || image.levels.size() % numSides != 0 ) {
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
					&& old.mipLevels * numSides == image.levels.size() && old.arraySize == numSides && old.isRenderTarget == image.isTarget;
		}
		if ( !reuse ) {
			nvrhi::TextureDesc desc;
			desc.width = image.width;
			desc.height = image.height;
			desc.mipLevels = (uint32_t)image.levels.size() / numSides;
			if ( image.isCube ) {
				desc.dimension = nvrhi::TextureDimension::TextureCube;
				desc.arraySize = numSides;
			}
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
		nvrhi::BindingSetDesc desc;
		desc.bindings = { RB_TextureItem( 0, image ), nvrhi::BindingSetItem::Sampler( 0, RB_GetSampler( image ) ) };
		image.bindings = rb->device->createBindingSet( desc, rb->imageLayouts[1] );
	}
	image.frameUsed = rb->frameNum;
	return true;
}

/*
================
RB_BoundImage

3D textures aren't supported, because nothing uses them
================
*/
static backendImage_t *RB_BoundImage( GLenum target ) {
	if ( rb == NULL ) {
		return NULL;
	}
	const bool isCube = target == GL_TEXTURE_CUBE_MAP_EXT
						|| ( target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X_EXT && target < GL_TEXTURE_CUBE_MAP_POSITIVE_X_EXT + 6 );
	if ( !isCube && target != GL_TEXTURE_2D ) {
		return NULL;
	}
	const auto image = rb->images.find( isCube ? rb->boundCubeMap : rb->boundImage );
	return image != rb->images.end() ? &image->second : NULL;
}

/*
================
RB_UnbindImages
================
*/
void RB_UnbindImages() {
	tmu_t &tmu = backEnd.glState.tmu[backEnd.glState.currenttmu];
	tmu.current2DMap = tmu.currentCubeMap = tmu.current3DMap = -1;
	rb->boundImage = rb->boundCubeMap = 0;
}

/*
================
RB_FindBoundImage
================
*/
backendImage_t *RB_FindBoundImage() {
	backendImage_t *image = RB_BoundImage( rb->boundCubeMap != 0 ? GL_TEXTURE_CUBE_MAP_EXT : GL_TEXTURE_2D );
	return image != NULL && RB_UseImage( *image ) ? image : NULL;
}

/*
================
RB_FindImage
================
*/
backendImage_t *RB_FindImage( idImage *image ) {
	RB_UnbindImages();
	if ( image != NULL ) {
		image->Bind();		// may load it
	}
	return RB_FindBoundImage();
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
static imageLevel_t *RB_SetImageLevel( backendImage_t &image, GLenum target, int level, int width, int height, nvrhi::Format format ) {
	const bool isCube = target != GL_TEXTURE_2D;
	const int side = isCube ? target - GL_TEXTURE_CUBE_MAP_POSITIVE_X_EXT : 0;
	if ( level == 0 && side == 0 ) {
		image.levels.clear();
		image.isCube = isCube;
		image.width = width;
		image.height = height;
		image.format = format;
	} else if ( isCube != image.isCube || level * image.NumSides() + side != (int)image.levels.size() || format != image.format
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
	if ( rb == NULL ) {
		return;
	}
	if ( target == GL_TEXTURE_2D ) {
		rb->boundImage = name;
	} else if ( target == GL_TEXTURE_CUBE_MAP_EXT ) {
		rb->boundCubeMap = name;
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
	imageLevel_t *data = RB_SetImageLevel( *image, target, level, width, height, nvrhi::Format::RGBA8_UNORM );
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
	if ( imageLevel_t *data = RB_SetImageLevel( *image, target, level, width, height, format ) ) {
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
	void *debugFunction = RB_GetDebugFunction( name );
	return debugFunction != NULL ? debugFunction : (void *)GL_Nothing;
}
