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
static nvrhi::SamplerAddressMode AddressMode( textureRepeat_t repeat ) {
	switch ( repeat ) {
		case TR_REPEAT:				return nvrhi::SamplerAddressMode::Wrap;
		case TR_CLAMP_TO_BORDER:	return nvrhi::SamplerAddressMode::Border;
		default:					return nvrhi::SamplerAddressMode::Clamp;
	}
}

/*
================
RB_GetSampler
================
*/
nvrhi::ISampler *RB_GetSampler( const backendImage_t &image ) {
	const imageSampler_t &s = image.sampler;
	const std::string key = va( "%d %d %d %d %d %g", s.linearMin, s.linearMag, s.mipmaps, s.linearMipmaps, s.repeat, s.anisotropy );
	nvrhi::SamplerHandle &sampler = rb->samplers[key];
	if ( !sampler ) {
		nvrhi::SamplerDesc desc;
		desc.borderColor = nvrhi::Color( 0.0f );
		desc.minFilter = s.linearMin;
		desc.magFilter = s.linearMag;
		desc.mipFilter = s.mipmaps && s.linearMipmaps;
		desc.maxAnisotropy = desc.minFilter && desc.magFilter && desc.mipFilter ? s.anisotropy : 1.0f;
		desc.addressU = desc.addressV = AddressMode( s.repeat );
		sampler = rb->device->createSampler( desc );
	}
	return sampler;
}

/*
================
LinearFormat

Lets the graphics card turn the colors of an image into linear ones, before it filters them.
UNKNOWN if they already are linear
================
*/
static nvrhi::Format LinearFormat( nvrhi::Format format ) {
	switch ( format ) {
		case nvrhi::Format::RGBA8_UNORM:	return nvrhi::Format::SRGBA8_UNORM;
		case nvrhi::Format::BC1_UNORM:		return nvrhi::Format::BC1_UNORM_SRGB;
		case nvrhi::Format::BC2_UNORM:		return nvrhi::Format::BC2_UNORM_SRGB;
		case nvrhi::Format::BC3_UNORM:		return nvrhi::Format::BC3_UNORM_SRGB;
		case nvrhi::Format::BC7_UNORM:		return nvrhi::Format::BC7_UNORM_SRGB;
		default:							return nvrhi::Format::UNKNOWN;
	}
}

/*
================
RB_TextureItem
================
*/
static nvrhi::BindingSetItem RB_TextureItem( int slot, const backendImage_t &image, bool linearColors ) {
	return nvrhi::BindingSetItem::Texture_SRV( slot, image.texture, linearColors ? LinearFormat( image.format ) : nvrhi::Format::UNKNOWN,
		nvrhi::TextureSubresourceSet( 0, image.sampler.mipmaps ? image.texture->getDesc().mipLevels : 1, 0, image.NumSides() ) );
}

/*
================
RB_GetImageBindings
================
*/
nvrhi::IBindingSet *RB_GetImageBindings( backendImage_t &image ) {
	nvrhi::BindingSetHandle &bindings = rb->drawingScene ? image.linearBindings : image.bindings;
	if ( !bindings ) {
		nvrhi::BindingSetDesc desc;
		desc.bindings = { RB_TextureItem( 0, image, rb->drawingScene ), nvrhi::BindingSetItem::Sampler( 0, RB_GetSampler( image ) ) };
		bindings = rb->device->createBindingSet( desc, rb->imageLayouts[1] );
	}
	return bindings;
}

/*
================
RB_GetImageSet
================
*/
nvrhi::IBindingSet *RB_GetImageSet( backendImage_t * const *images, int numImages, int colorImages ) {
	if ( !rb->drawingScene ) {
		colorImages = 0;
	}
	imageSetKey_t key = {};
	for ( int i = 0; i < numImages; i++ ) {
		key.first[i * 2] = images[i]->texture;
		key.first[i * 2 + 1] = RB_GetSampler( *images[i] );
	}
	key.second = colorImages;

	imageSet_t &set = rb->imageSets[key];
	set.frameUsed = rb->frameNum;
	if ( !set.bindings ) {
		nvrhi::BindingSetDesc desc;
		for ( int i = 0; i < numImages; i++ ) {
			desc.bindings.push_back( RB_TextureItem( i, *images[i], ( colorImages & ( 1 << i ) ) != 0 ) );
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

	if ( image.isTarget && image.levels.empty() && ( !image.framebuffer || image.texture->getDesc().format != image.format ) ) {
		// it wasn't a target for such colors before, so it needs another texture, which has to have some content
		image.levels.resize( 1 );
		image.levels[0].resize( image.width * image.height * nvrhi::getFormatInfo( image.format ).bytesPerBlock );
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
			desc.isTypeless = LinearFormat( image.format ) != nvrhi::Format::UNKNOWN;
			desc.initialState = nvrhi::ResourceStates::ShaderResource;
			desc.keepInitialState = true;
			desc.debugName = "Image";
			image.texture = rb->device->createTexture( desc );
			image.framebuffer = nullptr;
			image.bindings = nullptr;
			image.linearBindings = nullptr;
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

	image.frameUsed = rb->frameNum;
	return true;
}

/*
================
RB_ImageForNumber
================
*/
static backendImage_t *RB_ImageForNumber( int number ) {
	if ( rb == NULL ) {
		return NULL;
	}
	const auto image = rb->images.find( number );
	return image != rb->images.end() ? &image->second : NULL;
}

/*
================
RB_FindBoundImage
================
*/
backendImage_t *RB_FindBoundImage() {
	backendImage_t *image = RB_ImageForNumber( rb->boundImage );
	return image != NULL && RB_UseImage( *image ) ? image : NULL;
}

/*
================
RB_FindImage
================
*/
backendImage_t *RB_FindImage( idImage *image ) {
	rb->boundImage = 0;
	if ( image != NULL ) {
		image->Bind();		// may load it
	}
	return RB_FindBoundImage();
}

/*
================
ConvertPixels

Makes RGBA pixels
================
*/
static void ConvertPixels( imageLevel_t &level, imageFormat_t format, int numPixels, const byte *pixels ) {
	level.assign( numPixels * 4, 0 );
	if ( pixels == NULL ) {
		return;
	}

	byte *out = level.data();
	for ( int i = 0; i < numPixels; i++, out += 4 ) {
		switch ( format ) {
			case FMT_RGBA8:
				memcpy( out, pixels + i * 4, 4 );
				break;
			case FMT_RGB8:
				memcpy( out, pixels + i * 4, 3 );
				out[3] = 255;
				break;
			case FMT_BGRA8:
				out[0] = pixels[i * 4 + 2];
				out[1] = pixels[i * 4 + 1];
				out[2] = pixels[i * 4 + 0];
				out[3] = pixels[i * 4 + 3];
				break;
			case FMT_BGR8:
				out[0] = pixels[i * 3 + 2];
				out[1] = pixels[i * 3 + 1];
				out[2] = pixels[i * 3 + 0];
				out[3] = 255;
				break;
			case FMT_ALPHA8:
				out[0] = out[1] = out[2] = 255;
				out[3] = pixels[i];
				break;
			default:
				break;
		}
	}
}

/*
===============================================================================

	What idImage uses. Images can still be deleted after the graphics system has been shut down, where
	these do nothing.

===============================================================================
*/

/*
================
idRenderBackend::CreateImage
================
*/
int idRenderBackend::CreateImage() {
	if ( rb == NULL ) {
		return 0;
	}
	rb->images[++rb->lastImage];
	return rb->lastImage;
}

/*
================
idRenderBackend::DeleteImage

Draw calls that still use the image keep what they need of it
================
*/
void idRenderBackend::DeleteImage( int image ) {
	if ( rb != NULL ) {
		rb->images.erase( image );
	}
}

/*
================
idRenderBackend::BindImage
================
*/
void idRenderBackend::BindImage( int image ) {
	if ( rb != NULL ) {
		rb->boundImage = image;
	}
}

/*
================
idRenderBackend::SetImageLevel
================
*/
void idRenderBackend::SetImageLevel( int number, int side, int level, imageFormat_t imageFormat, int width, int height, const byte *data, int size ) {
	backendImage_t *image = RB_ImageForNumber( number );
	if ( image == NULL ) {
		return;
	}

	nvrhi::Format format;
	switch ( imageFormat ) {
		case FMT_DXT1:	format = nvrhi::Format::BC1_UNORM; break;
		case FMT_DXT3:	format = nvrhi::Format::BC2_UNORM; break;
		case FMT_DXT5:	format = nvrhi::Format::BC3_UNORM; break;
		case FMT_BC7:	format = nvrhi::Format::BC7_UNORM; break;
		default:		format = nvrhi::Format::RGBA8_UNORM; break;
	}

	const bool isCube = side >= 0;
	if ( level == 0 && side <= 0 ) {
		image->levels.clear();
		image->isCube = isCube;
		image->width = width;
		image->height = height;
		image->format = format;
	} else if ( isCube != image->isCube || level * image->NumSides() + Max( side, 0 ) != (int)image->levels.size() || format != image->format
				|| width != Max( image->width >> level, 1 ) || height != Max( image->height >> level, 1 ) ) {
		return;		// it doesn't fit to the levels before it
	}

	image->levels.emplace_back();
	if ( format == nvrhi::Format::RGBA8_UNORM ) {
		ConvertPixels( image->levels.back(), imageFormat, width * height, data );
	} else {
		image->levels.back().assign( data, data + size );
	}
}

/*
================
idRenderBackend::SetImageSampler
================
*/
void idRenderBackend::SetImageSampler( int number, const imageSampler_t &sampler ) {
	backendImage_t *image = RB_ImageForNumber( number );
	if ( image != NULL ) {
		image->sampler = sampler;
		image->bindings = nullptr;
		image->linearBindings = nullptr;
	}
}

/*
================
idRenderBackend::CopyToImage
================
*/
void idRenderBackend::CopyToImage( int number, int imageX, int imageY, int x, int y, int width, int height ) {
	backendImage_t *image = RB_ImageForNumber( number );
	if ( image != NULL ) {
		RB_CopyPicture( *image, imageX, imageY, x, y, width, height );
	}
}

/*
================
idRenderBackend::ReadPixels
================
*/
void idRenderBackend::ReadPixels( int x, int y, int width, int height, int components, byte *pixels ) {
	if ( rb != NULL ) {
		RB_ReadPicture( x, y, width, height, components, pixels );
	}
}
