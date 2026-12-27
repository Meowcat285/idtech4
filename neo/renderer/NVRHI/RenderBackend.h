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
	Draws with Vulkan or DirectX 12 instead of OpenGL.

	The rest of the renderer still calls OpenGL's functions for its images. While this is active, those
	functions are the ones from GetProcAddress, which keep the images for Vulkan or DirectX 12. OpenGL
	functions that draw something do nothing then, because ExecuteBackEndCommands replaces them.

	Shadows are shadow maps instead of shadow volumes, see Shadow_NVRHI.cpp.

	Stages of materials with programs for OpenGL are skipped.
*/

struct ImDrawData;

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
						// if the user has chosen something else than OpenGL
	bool				IsWanted() const;
						// Prints a warning and returns false if it doesn't work on this computer.
						// The window is number 0. Without a handle or a function there is none, but it can
						// still draw pictures, and glReadPixels returns the last one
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

						// "Vulkan" or "DirectX 12"
	const char *		GetApiName() const;
						// never returns NULL. Functions that aren't needed do nothing and return 0
	void *				GetProcAddress( const char *name ) const;

						// an emptyCommand_t list, like for RB_ExecuteBackEndCommands
	void				ExecuteBackEndCommands( const void *cmds );
						// on top of everything that was drawn so far in this frame
	void				DrawImGui( const ImDrawData *drawData );

private:
	renderBackendState_t *	state;						// not initialized, because it's zero for a global object
};

#else

// for programs without a window
class idRenderBackend {
public:
	bool				IsWanted() const { return false; }
	bool				Init( const renderWindow_t &window ) { return false; }
	void				Shutdown() {}
	int					AddWindow( const renderWindow_t &window ) { return -1; }
	void				RemoveWindow( int number ) {}
	void				UseWindow( int number ) {}
	bool				IsActive() const { return false; }
	const char *		GetApiName() const { return ""; }
	void *				GetProcAddress( const char *name ) const { return NULL; }
	void				ExecuteBackEndCommands( const void *cmds ) {}
	void				DrawImGui( const ImDrawData *drawData ) {}
};

#endif

extern idRenderBackend	renderBackend;

#endif /* !__RENDERBACKEND_H__ */
