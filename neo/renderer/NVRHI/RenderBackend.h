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

#ifndef __RENDERBACKEND_H__
#define __RENDERBACKEND_H__

#include <stdint.h>

/*
	Draws with Vulkan.

	Shadows are shadow maps, see Shadow_NVRHI.cpp. The debug tools draw with the functions in DebugDraw.h.
*/

#include "renderer/Image.h"
#include "renderer/RenderWorld.h"

struct ImDrawData;
class idMaterialModel;
class idRenderWorldLocal;

// What the owner of the window knows about it, which is sys/glimp.cpp or the editor
struct renderWindow_t {
	void *				handle;							// HWND on Windows, CAMetalLayer * on macOS
	unsigned long long	(*createVulkanSurface)( void *vulkanInstance, void *owner );	// for other systems
	void *				owner;							// for createVulkanSurface
	bool				keepVulkanSurface;				// the owner destroys that surface

						// these are for all windows, so only Init uses them
	const char * const *vulkanExtensions;				// that createVulkanSurface needs
	int					numVulkanExtensions;
	const char *		vulkanLibrary;					// NULL for the system's
};

#ifdef ID_NVRHI

struct renderBackendState_t;

class idRenderBackend {
public:
						// Prints a warning and returns false if it doesn't work on this computer.
						// The window is number 0. Without a handle or a function there is none, but it can
						// still draw pictures, and ReadPixels returns the last one
	bool				Init( const renderWindow_t &window );
	void				Shutdown();
	bool				IsActive() const { return state != NULL; }

	// for programs with more than one window
						// returns its number, or -1 with a warning
	int					AddWindow( const renderWindow_t &window );
						// before the window goes away
	void				RemoveWindow( int number );
						// The next frames are shown there. Only between frames
	void				UseWindow( int number );

						// for the player, if Init returned false or there was no window for it
	void				SetStartError( const char *error );
	const char *		GetStartError() const;
						// the name of the graphics card, and the version of the graphics system
	const char *		GetRenderer() const;

	// for idImage. Images are numbers, and 0 is none
	int					CreateImage();
	void				DeleteImage( int image );
						// The largest level comes first. Side is -1 if it's not a cube map, and otherwise all six sides
						// of a level come before the next smaller level. Without data it's black and transparent
	void				SetImageLevel( int image, int side, int level, imageFormat_t format, int width, int height, const byte *data, int size );
	void				SetImageSampler( int image, const imageSampler_t &sampler );
						// from what was drawn so far. Coordinates start at the bottom left corner
	void				CopyToImage( int image, int imageX, int imageY, int x, int y, int width, int height );
						// for the functions in DebugDraw.h
	void				BindImage( int image );
						// from the last finished picture. RGB or RGBA
	void				ReadPixels( int x, int y, int width, int height, int components, byte *pixels );

						// Fills in everything but the name and the index from the model's shader. If there is an
						// error, it prints a warning, returns false and leaves the model as it is. This also works
						// before Init
	bool				ReadMaterialModel( idMaterialModel &model );
						// Between frames, for programs in which shaders can be edited: loads those again whose
						// files have changed
	void				ReloadChangedShaders();
						// All shaders that the engine and the project have. The results are in
						// shadercache/. This also works before Init
	void				CompileShaders();

						// an emptyCommand_t list
	void				ExecuteBackEndCommands( const void *cmds );
						// on top of everything that was drawn so far in this frame
	void				DrawImGui( const ImDrawData *drawData );

	// see Lightmap.h
						// starts with it, or again. The next frames do the work
	void				BakeLighting( idRenderWorldLocal *world, float texelSize, int numRays, int pageSize, lightMobility_t mobility );
						// before the world goes away
	void				FreeBakedLighting( const idRenderWorldLocal *world );
						// NULL if nothing is baked
	const idRenderWorldLocal *	GetBakedWorld() const;

private:
	renderBackendState_t *	state;						// not initialized, because it's zero for a global object
};

#else

// for programs without a window
class idRenderBackend {
public:
	bool				Init( const renderWindow_t &window ) { return false; }
	void				Shutdown() {}
	int					AddWindow( const renderWindow_t &window ) { return -1; }
	void				RemoveWindow( int number ) {}
	void				UseWindow( int number ) {}
	bool				IsActive() const { return false; }
	void				SetStartError( const char *error ) {}
	const char *		GetStartError() const { return ""; }
	const char *		GetRenderer() const { return ""; }
	int					CreateImage() { return 0; }
	void				DeleteImage( int image ) {}
	void				SetImageLevel( int image, int side, int level, imageFormat_t format, int width, int height, const byte *data, int size ) {}
	void				SetImageSampler( int image, const imageSampler_t &sampler ) {}
	void				CopyToImage( int image, int imageX, int imageY, int x, int y, int width, int height ) {}
	void				BindImage( int image ) {}
	void				ReadPixels( int x, int y, int width, int height, int components, byte *pixels ) {}
	bool				ReadMaterialModel( idMaterialModel &model ) { return false; }
	void				ReloadChangedShaders() {}
	void				CompileShaders() {}
	void				ExecuteBackEndCommands( const void *cmds ) {}
	void				DrawImGui( const ImDrawData *drawData ) {}
	void				BakeLighting( idRenderWorldLocal *world, float texelSize, int numRays, int pageSize, lightMobility_t mobility ) {}
	void				FreeBakedLighting( const idRenderWorldLocal *world ) {}
	const idRenderWorldLocal *	GetBakedWorld() const { return NULL; }
};

#endif

extern idRenderBackend	renderBackend;

#endif /* !__RENDERBACKEND_H__ */
