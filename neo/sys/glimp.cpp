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

#include "sys/sys_sdl.h"
#include <SDL3/SDL_vulkan.h>

// backwards-compat with SDL2
#define SDL_WINDOW_ALLOW_HIGHDPI SDL_WINDOW_HIGH_PIXEL_DENSITY
typedef SDL_WindowFlags My_SDL_WindowFlags;

#include "sys/platform.h"
#include "framework/Licensee.h"
#include "framework/Project.h"

#include "renderer/tr_local.h"
#include "renderer/NVRHI/RenderBackend.h"

#include "sys/sys_imgui.h"

static SDL_Window *window = NULL;
#ifdef __APPLE__
static SDL_MetalView metalView = NULL;
#endif


extern idCVar in_grabKeyboard;

static void SetSDLIcon()
{
	#include "doom_icon.h" // contains the struct d3_icon

	SDL_Surface* icon = SDL_CreateSurfaceFrom(d3_icon.width, d3_icon.height,
	                                          SDL_PIXELFORMAT_RGBA32, (void*)d3_icon.pixel_data,
	                                          d3_icon.bytes_per_pixel*d3_icon.width);

	SDL_SetWindowIcon(window, icon);
	SDL_DestroySurface(icon);
}

#if !defined( __APPLE__ ) && !defined( _WIN32 )
/*
===================
CreateVulkanSurface
===================
*/
static unsigned long long CreateVulkanSurface( void *vulkanInstance, void *owner ) {
	VkSurfaceKHR surface = 0;
	if ( !SDL_Vulkan_CreateSurface( window, (VkInstance)vulkanInstance, NULL, &surface ) ) {
		common->Warning( "SDL_Vulkan_CreateSurface: %s", SDL_GetError() );
	}
	return (unsigned long long)surface;
}
#endif

/*
===================
GetWindowFlagsForAPI
===================
*/
static My_SDL_WindowFlags GetWindowFlagsForAPI() {
#if defined( __APPLE__ )
	return SDL_WINDOW_METAL;
#elif defined( _WIN32 )
	return 0;		// Vulkan and DirectX 12 can use any window
#else
	return SDL_WINDOW_VULKAN;
#endif
}

/*
===================
InitRenderBackend
===================
*/
static bool InitRenderBackend() {
	renderWindow_t renderWindow = {};
#if defined( __APPLE__ )
	metalView = SDL_Metal_CreateView( window );
	renderWindow.handle = SDL_Metal_GetLayer( metalView );
	// macOS has no Vulkan driver, so the app has one. If it isn't there, this uses Homebrew's or searches the system
	const char *basePath = SDL_GetBasePath();
	static idStr library, driver;
	library = va( "%s../Frameworks/libvulkan.1.dylib", basePath ? basePath : "" );
	driver = va( "%svulkan/icd.d/libkosmickrisp_icd.json", basePath ? basePath : "" );
	if ( SDL_GetPathInfo( library, NULL ) && SDL_GetPathInfo( driver, NULL ) ) {
		renderWindow.vulkanLibrary = library;
		SDL_setenv_unsafe( "VK_DRIVER_FILES", driver, 1 );
	} else if ( SDL_GetPathInfo( "/opt/homebrew/lib/libvulkan.1.dylib", NULL ) ) {
		// it finds Homebrew's drivers by itself
		renderWindow.vulkanLibrary = "/opt/homebrew/lib/libvulkan.1.dylib";
	}
#elif defined( _WIN32 )
	renderWindow.handle = SDL_GetPointerProperty( SDL_GetWindowProperties( window ), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL );
#else
	Uint32 numExtensions = 0;
	renderWindow.vulkanExtensions = SDL_Vulkan_GetInstanceExtensions( &numExtensions );
	renderWindow.numVulkanExtensions = numExtensions;
	renderWindow.createVulkanSurface = CreateVulkanSurface;
#endif
	return renderBackend.Init( renderWindow );
}

/*
===================
DestroyWindow
===================
*/
static void DestroyWindow() {
#ifdef __APPLE__
	if ( metalView ) {
		SDL_Metal_DestroyView( metalView );
		metalView = NULL;
	}
#endif
	if ( window ) {
		SDL_DestroyWindow( window );
		window = NULL;
	}
}

/*
===================
CreateWindowForAPI
===================
*/
static bool CreateWindowForAPI( const glimpParms_t &parms ) {
	common->Printf( "Initializing %s subsystem\n", renderBackend.GetApiName() );

	assert(SDL_WasInit(SDL_INIT_VIDEO));

	My_SDL_WindowFlags flags = GetWindowFlagsForAPI();

	if (parms.fullScreen == 1)
	{
		// in SDL3 windows with SDL_WINDOW_FULLSCREEN set are fullscreen-desktop by default
		// and for exclusive fullscreen SDL_SetWindowFullscreenMode() must be called
		// after creating the window, so only set the flag if we want fullscreen-desktop mode
		if(parms.fullScreen && parms.fullScreenDesktop) {
			flags |= SDL_WINDOW_FULLSCREEN;
		}

	}

	r_windowResizable.ClearModified();
	flags |= SDL_WINDOW_ALLOW_HIGHDPI;

	if ( r_windowResizable.GetBool() ) {
		flags |= SDL_WINDOW_RESIZABLE;
	}

	if ( parms.fullScreen && parms.fullScreenDesktop ) {
		common->Printf( "Will create a pseudo-fullscreen window at the current desktop resolution\n" );
	} else {
		const char* windowMode = parms.fullScreen ? "fullscreen-" : "";
		common->Printf("Will create a %swindow with resolution %dx%d (r_mode = %d)\n",
					   windowMode, parms.width, parms.height, r_mode.GetInteger());
	}

	Uint32 selectedDisplay = 0;
	// try to put the window on the display the mousecursor currently is on
	{
		float x, y;
		int numDisplays = 0;
		SDL_DisplayID* displayIDs = SDL_GetDisplays(&numDisplays);

		SDL_GetGlobalMouseState(&x, &y);

		common->Printf("SDL detected %d displays: \n", numDisplays);
		bool found = false;
		for ( int j=0; j<numDisplays; ++j ) {
			SDL_Rect rect;
			SDL_DisplayID displayId_x = displayIDs[j];
			int numModes = 0;
			SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(displayId_x, &numModes);
			common->Printf( " Display %d (ID %u) has the following modes:\n", j, displayId_x );
			for ( int dmIdx=0; dmIdx < numModes; ++dmIdx ) {
				SDL_DisplayMode* mode = modes[dmIdx];
				common->Printf( " - %d x %d @ %g Hz, density %g \n", mode->w, mode->h, mode->refresh_rate, mode->pixel_density );
			}
			SDL_free( modes );
			if ( SDL_GetDisplayBounds(displayId_x, &rect) ) {
				common->Printf("  Currently: %dx%d at (%d, %d) to (%d, %d)\n", rect.w, rect.h,
				               rect.x, rect.y, rect.x+rect.w, rect.y+rect.h);
				if ( !found && x >= rect.x && x < rect.x + rect.w
					&& y >= rect.y && y < rect.y + rect.h )
				{
					selectedDisplay = j;
					found = true;
				}
			}
		}
		if(displayIDs != NULL) {
			SDL_DisplayID displayID = displayIDs[selectedDisplay];
			common->Printf("Will use display %u (%u) because mouse cursor is at (%g, %g).\n",
			               selectedDisplay, displayID, x, y);
			selectedDisplay = displayID;
			SDL_free(displayIDs);
		}
	}

	SDL_PropertiesID props = SDL_CreateProperties();
	const char *title = fileSystem->GetProject().GetName();
	SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title[0] ? title : ENGINE_VERSION);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_UNDEFINED_DISPLAY(selectedDisplay));
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_UNDEFINED_DISPLAY(selectedDisplay));
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, parms.width);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, parms.height);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags);

	window = SDL_CreateWindowWithProperties(props);
	SDL_DestroyProperties(props);
	if ( window == NULL ) {
		common->Warning( "Couldn't create a window for %s: %s", renderBackend.GetApiName(), SDL_GetError() );
		return false;
	}

	// handle exclusive fullscreen mode (windowed mode and fullscreen
	//  desktop were set when creating the window)
	// TODO: just call GLimp_SetScreenParms() ?
	if (parms.fullScreen && !parms.fullScreenDesktop) {
		SDL_DisplayID displayID = SDL_GetDisplayForWindow( window );
		SDL_DisplayMode mode = {};
		if ( SDL_GetClosestFullscreenDisplayMode(displayID, parms.width, parms.height,
		                                         parms.displayHz, true, &mode) )
		{
			if ( ! SDL_SetWindowFullscreenMode(window, &mode) ) {
				common->Warning("Can't set window fullscreen mode: %s\n", SDL_GetError());
				DestroyWindow();
				return false;
			}

			if ( ! SDL_SetWindowFullscreen(window, true) ) {
				common->Warning("Can't switch window to fullscreen mode: %s\n", SDL_GetError());
				DestroyWindow();
				return false;
			}
		} else {
			common->Warning("Can't get display mode: %s\n", SDL_GetError());
			DestroyWindow();
			return false;
		}
	}

	if ( ! SDL_SyncWindow(window) ) {
		common->Warning("SDL_SyncWindow() failed: %s\n", SDL_GetError());
		DestroyWindow();
		return false;
	}

	GLimp_SetSwapInterval( r_swapInterval.GetInteger() );
	r_swapInterval.ClearModified();

	// for HighDPI, window size and drawable size can differ
	GLimp_UpdateWindowSize();

	SetSDLIcon();

	// TODO: also check for fullscreen-desktop?
	glConfig.isFullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
	const char* fsStr = glConfig.isFullscreen ? "fullscreen " : "";
	if ( (int)glConfig.winWidth != glConfig.vidWidth ) {
		common->Printf( "Got a HighDPI %swindow with physical resolution %d x %d and virtual resolution %g x %g\n",
						fsStr, glConfig.vidWidth, glConfig.vidHeight, glConfig.winWidth, glConfig.winHeight );
	} else {
		common->Printf( "Got a %swindow with resolution %g x %g\n", fsStr, glConfig.winWidth, glConfig.winHeight );
	}

	glConfig.displayFrequency = 0;
	glConfig.isWayland = idStr::Icmp( SDL_GetCurrentVideoDriver(), "wayland" ) == 0;

	if ( !InitRenderBackend() ) {
		DestroyWindow();
		return false;
	}

	return true;
}

/*
===================
GLimp_Init
===================
*/
bool GLimp_Init(glimpParms_t parms) {
	if ( !CreateWindowForAPI( parms ) ) {
#ifdef _WIN32
		// there is another one to try
		const idStr api = cvarSystem->GetCVarString( "r_graphicsApi" );
		const idStr name = renderBackend.GetApiName();
		cvarSystem->SetCVarString( "r_graphicsApi", api.Icmp( "d3d12" ) == 0 ? "vulkan" : "d3d12" );
		common->Warning( "Can't use %s, trying %s", name.c_str(), renderBackend.GetApiName() );
		if ( !CreateWindowForAPI( parms ) ) {
			cvarSystem->SetCVarString( "r_graphicsApi", api );
			return false;
		}
#else
		return false;
#endif
	}

	D3::ImGuiHooks::Init(window);

	return true;
}

/*
===================
GLimp_SetScreenParms
===================
*/
bool GLimp_SetScreenParms(glimpParms_t parms) {
	glimpParms_t curState = GLimp_GetCurState();

	bool wantFullscreenDesktop = parms.fullScreen && parms.fullScreenDesktop;

	// TODO: parms.displayHz ?

	if ( curState.fullScreenDesktop && wantFullscreenDesktop ) {
		return true; // nothing to do (resolution is not configurable in that mode)
	}

	if ( !parms.fullScreen ) { // we want windowed mode
		if ( curState.fullScreen &&
			SDL_SetWindowFullscreen( window, 0 ) == false
		) {
			common->Warning( "GLimp_SetScreenParms(): Couldn't switch to windowed mode, SDL error: %s\n", SDL_GetError() );
			return false;
		}
		SDL_RestoreWindow( window ); // make sure we're not maximized, then setting the size wouldn't work
		SDL_SetWindowSize( window, parms.width, parms.height );
		SDL_SyncWindow( window );
	} else { // we want some kind of fullscreen mode

		// it's probably safest to first switch to windowed mode
		if ( curState.fullScreen ) {
			SDL_SetWindowFullscreen( window, 0 );
		}

		if ( wantFullscreenDesktop ) {
			SDL_SetWindowFullscreenMode( window, NULL ); // setting it to NULL enables fullscreen desktop mode
			SDL_SetWindowFullscreen( window, true );
			// TODO: check return values

			if ( ! SDL_SyncWindow( window ) ) {
				common->Warning( "SDL_SyncWindow() failed: %s\n", SDL_GetError() );
				//TODO: probably not SDL_DestroyWindow( window );
				//window = NULL;
				return false;
			}
		} else { // want real fullscreen
			SDL_DisplayID displayID = SDL_GetDisplayForWindow( window );
			SDL_DisplayMode mode = {};
			if ( SDL_GetClosestFullscreenDisplayMode( displayID, parms.width, parms.height,
			                                         parms.displayHz, true, &mode ) )
			{
				if ( ! SDL_SetWindowFullscreenMode( window, &mode ) ) {
					common->Warning( "Can't set window fullscreen mode: %s\n", SDL_GetError() );
					//TODO: probably not SDL_DestroyWindow( window );
					//window = NULL;
					return false;
				}

				if ( ! SDL_SetWindowFullscreen( window, true ) ) {
					common->Warning( "Can't switch window to fullscreen mode: %s\n", SDL_GetError() );
					//TODO: probably not SDL_DestroyWindow( window );
					//window = NULL;
					return false;
				}

				if ( ! SDL_SyncWindow( window ) ) {
					common->Warning( "SDL_SyncWindow() failed: %s\n", SDL_GetError() );
					//TODO: probably not SDL_DestroyWindow( window );
					//window = NULL;
					return false;
				}

			} else {
				if ( parms.displayHz != 0 ) {
					common->Warning( "Can't get display mode for %d x %d @ %dHz: %s\n", parms.width,
					                 parms.height, parms.displayHz, SDL_GetError() );
				} else {
					common->Warning( "Can't get display mode for %d x %d: %s\n", parms.width,
					                 parms.height, SDL_GetError() );
				}
				//TODO: probably not SDL_DestroyWindow( window );
				//window = NULL;
				return false;
			}
		}

	}

	glConfig.isFullscreen = (SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN) != 0;

	return true;

}

float GLimp_GetDisplayRefresh()
{
	if ( window == NULL ) {
		return -1.0f; // TODO: or 0? this is special though and ideally shouldn't happen
	}
	My_SDL_WindowFlags winFlags = SDL_GetWindowFlags( window );
	bool isFullscreen = (winFlags & SDL_WINDOW_FULLSCREEN) != 0;
	if ( isFullscreen ) {
		const SDL_DisplayMode* fullscreenMode = SDL_GetWindowFullscreenMode( window );
		if (fullscreenMode != NULL) {
			return fullscreenMode->refresh_rate;
		}
	}
	// if we get here, it's windowed mode or fullscreen desktop
	int curdisplay = SDL_GetDisplayForWindow( window );
	if ( curdisplay == 0 ) {
		common->Warning( "GLimp_GetDisplayRefresh(): Can't get display for window, falling back to primary display: %s\n", SDL_GetError() );
		/* There are some obscure setups were SDL is
		   unable to get the current display,one X11
		   server with several screen is one of these,
		   so add a fallback to the first display. */
		curdisplay = SDL_GetPrimaryDisplay();
	}
	const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode( curdisplay );
	if ( mode == NULL ) {
		common->Warning( "GLimp_GetDisplayRefresh(): Can't get display mode for window: %s\n", SDL_GetError() );
		return 0.0f;
	}
	return mode->refresh_rate;
}

// sets a glimpParms_t based on the current true state (according to SDL)
// Note: here, ret.fullScreenDesktop is only true if currently in fullscreen desktop mode
//       (and ret.fullScreen is true as well)
glimpParms_t GLimp_GetCurState()
{
	glimpParms_t ret = {};

	My_SDL_WindowFlags winFlags = SDL_GetWindowFlags( window );
	ret.fullScreen = (winFlags & SDL_WINDOW_FULLSCREEN) != 0;

	if (ret.fullScreen) {
		const SDL_DisplayMode* fullscreenMode = SDL_GetWindowFullscreenMode( window );
		if (fullscreenMode != NULL) {
			ret.width = fullscreenMode->w;
			ret.height = fullscreenMode->h;
			ret.displayHz = roundf(fullscreenMode->refresh_rate);
		} else {
			// SDL_WINDOW_FULLSCREEN is set, but SDL_GetWindowFullscreenMode() returns NULL
			// => fullscreen desktop mode
			ret.fullScreenDesktop = true;
		}
	}

	if ( ret.width == 0 && ret.height == 0 ) { // windowed mode, fullscreen-desktop mode or SDL_GetWindowDisplayMode() failed
		SDL_GetWindowSize( window, &ret.width, &ret.height );
	}

	if ( ret.displayHz == 0 ) {
		ret.displayHz = roundf(GLimp_GetDisplayRefresh());
	}

	assert( ret.width == glConfig.winWidth && ret.height == glConfig.winHeight );
	assert( ret.fullScreen == glConfig.isFullscreen );


	return ret;
}

/*
===================
GLimp_Shutdown
===================
*/
void GLimp_Shutdown() {

	D3::ImGuiHooks::Shutdown();

	common->Printf("Shutting down %s subsystem\n", renderBackend.GetApiName());

	renderBackend.Shutdown();

	DestroyWindow();
}

void GLimp_GrabInput(int flags) {
	if (!window) {
		common->Warning("GLimp_GrabInput called without window");
		return;
	}
	if (flags & GRAB_HIDECURSOR) {
		SDL_HideCursor();
	} else {
		SDL_ShowCursor();
	}
	SDL_SetWindowRelativeMouseMode( window, (flags & GRAB_RELATIVEMOUSE) != 0 );
	if (flags & GRAB_GRABMOUSE) {
		SDL_SetWindowMouseGrab( window, true );
		SDL_SetWindowKeyboardGrab( window, in_grabKeyboard.GetBool() );
	} else {
		SDL_SetWindowMouseGrab( window, false );
		SDL_SetWindowKeyboardGrab( window, false );
	}
	if (flags & GRAB_ENABLETEXTINPUT) {
		SDL_StartTextInput( window );
	} else {
		SDL_StopTextInput( window );
	}
}

static int cur_swapInterval = 0;
bool GLimp_SetSwapInterval( int swapInterval )
{
	cur_swapInterval = swapInterval; // renderBackend looks at it in every frame
	return true;
}

int GLimp_GetSwapInterval()
{
	return cur_swapInterval;
}

bool GLimp_SetWindowResizable( bool enableResizable )
{
	SDL_SetWindowResizable( window, enableResizable );
	return true;
}

void GLimp_UpdateWindowSize()
{
	My_SDL_WindowFlags winFlags = SDL_GetWindowFlags( window );

	SDL_GetWindowSizeInPixels( window, &glConfig.vidWidth, &glConfig.vidHeight );

	const SDL_DisplayMode* fullscreenMode = SDL_GetWindowFullscreenMode( window );
	if ( (winFlags & SDL_WINDOW_FULLSCREEN) != 0 && fullscreenMode != NULL) {
		glConfig.winWidth = fullscreenMode->w;
		glConfig.winHeight = fullscreenMode->h;
	}
	  else {
		int ww=0, wh=0;
		SDL_GetWindowSize( window, &ww, &wh );
		glConfig.winWidth = ww;
		glConfig.winHeight = wh;
	}
}
