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

#ifndef __VIEWPORTENGINE_H__
#define __VIEWPORTENGINE_H__

/*
===============================================================================

	Boundary between the engine and the Qt host of the viewport prototype.

	Neither side includes the other's headers: idlib redefines common names
	(strcmp, Min, Max, ...) that Qt also uses, and the engine is built as C++11
	while Qt 6 needs C++17. So only plain types are allowed in here.

===============================================================================
*/

typedef struct viewportGraphics_s {
	const char *			api;				// "vulkan" or "d3d12"
	bool					software;			// Microsoft's software renderer for DirectX 12
	bool					validation;			// report wrong use of the graphics system
	const char *			vulkanLibrary;		// NULL for the system's
	const char *			vulkanExtension;	// that the window system needs, or NULL
} viewportGraphics_t;

typedef struct viewportWindow_s {
	void *					handle;				// HWND on Windows, CAMetalLayer * on macOS
	unsigned long long		(*createVulkanSurface)( void *vulkanInstance, void *owner );	// for other systems
	void *					owner;				// for createVulkanSurface, which keeps the surface
} viewportWindow_t;

typedef struct viewportCamera_s {
	float					target[3];			// the point that the camera orbits
	float					distance;
	float					pitch;				// in degrees, positive looks down
	float					yaw;
	float					fov;				// horizontal, in degrees
} viewportCamera_t;

class idViewportEngine {
public:
	virtual					~idViewportEngine() {}

							// no windows are needed for this. Returns false if the renderer couldn't start
	virtual bool			Init( const viewportGraphics_t &graphics, const char *basePath, const char *savePath ) = 0;
							// removes the windows, too
	virtual void			Shutdown() = 0;
							// why the renderer didn't start or stopped working, or an empty string
	virtual const char *	GetError() const = 0;

							// returns a number for RenderView, or -1
	virtual int				AddWindow( const viewportWindow_t &window ) = 0;
							// has to be called before the window goes away
	virtual void			RemoveWindow( int window ) = 0;

							// the size is in real pixels, not in scaled desktop units
	virtual void			RenderView( int window, const viewportCamera_t &camera, int width, int height, int time ) = 0;
							// Copies the last rendered view, 4 bytes per pixel. Starts with the bottom row
	virtual void			ReadPicture( int width, int height, unsigned char *pixels ) = 0;

							// x and y are fractions of the view size, from the top left.
							// Returns the name of the object that was hit, or NULL.
	virtual const char *	Select( const viewportCamera_t &camera, int width, int height, float x, float y ) = 0;

	virtual void			SetLight( float red, float green, float blue, float radius ) = 0;
	virtual void			SetShadows( bool enable ) = 0;

							// "Vulkan" or "DirectX 12"
	virtual const char *	GetApi() const = 0;
							// the graphics card
	virtual const char *	GetRenderer() const = 0;
};

extern idViewportEngine *	viewportEngine;

#endif /* !__VIEWPORTENGINE_H__ */
