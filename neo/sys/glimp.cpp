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

// backwards-compat with SDL2
#define SDL_WINDOW_ALLOW_HIGHDPI SDL_WINDOW_HIGH_PIXEL_DENSITY
#define SDL_GL_DeleteContext SDL_GL_DestroyContext
typedef SDL_WindowFlags My_SDL_WindowFlags;

#include "sys/platform.h"
#include "framework/Licensee.h"

#include "renderer/tr_local.h"

#include "sys/sys_imgui.h"

#if defined(_WIN32) && defined(ID_ALLOW_TOOLS)
#include "sys/win32/win_local.h"

// SDL3 doesn't have SDL_syswm.h

// from SDL_windowsopengl.h (internal SDL2 header)
#ifndef WGL_ARB_pixel_format
#define WGL_NUMBER_PIXEL_FORMATS_ARB   0x2000
#define WGL_DRAW_TO_WINDOW_ARB         0x2001
#define WGL_DRAW_TO_BITMAP_ARB         0x2002
#define WGL_ACCELERATION_ARB           0x2003
#define WGL_NEED_PALETTE_ARB           0x2004
#define WGL_NEED_SYSTEM_PALETTE_ARB    0x2005
#define WGL_SWAP_LAYER_BUFFERS_ARB     0x2006
#define WGL_SWAP_METHOD_ARB            0x2007
#define WGL_NUMBER_OVERLAYS_ARB        0x2008
#define WGL_NUMBER_UNDERLAYS_ARB       0x2009
#define WGL_TRANSPARENT_ARB            0x200A
#define WGL_TRANSPARENT_RED_VALUE_ARB  0x2037
#define WGL_TRANSPARENT_GREEN_VALUE_ARB 0x2038
#define WGL_TRANSPARENT_BLUE_VALUE_ARB 0x2039
#define WGL_TRANSPARENT_ALPHA_VALUE_ARB 0x203A
#define WGL_TRANSPARENT_INDEX_VALUE_ARB 0x203B
#define WGL_SHARE_DEPTH_ARB            0x200C
#define WGL_SHARE_STENCIL_ARB          0x200D
#define WGL_SHARE_ACCUM_ARB            0x200E
#define WGL_SUPPORT_GDI_ARB            0x200F
#define WGL_SUPPORT_OPENGL_ARB         0x2010
#define WGL_DOUBLE_BUFFER_ARB          0x2011
#define WGL_STEREO_ARB                 0x2012
#define WGL_PIXEL_TYPE_ARB             0x2013
#define WGL_COLOR_BITS_ARB             0x2014
#define WGL_RED_BITS_ARB               0x2015
#define WGL_RED_SHIFT_ARB              0x2016
#define WGL_GREEN_BITS_ARB             0x2017
#define WGL_GREEN_SHIFT_ARB            0x2018
#define WGL_BLUE_BITS_ARB              0x2019
#define WGL_BLUE_SHIFT_ARB             0x201A
#define WGL_ALPHA_BITS_ARB             0x201B
#define WGL_ALPHA_SHIFT_ARB            0x201C
#define WGL_ACCUM_BITS_ARB             0x201D
#define WGL_ACCUM_RED_BITS_ARB         0x201E
#define WGL_ACCUM_GREEN_BITS_ARB       0x201F
#define WGL_ACCUM_BLUE_BITS_ARB        0x2020
#define WGL_ACCUM_ALPHA_BITS_ARB       0x2021
#define WGL_DEPTH_BITS_ARB             0x2022
#define WGL_STENCIL_BITS_ARB           0x2023
#define WGL_AUX_BUFFERS_ARB            0x2024
#define WGL_NO_ACCELERATION_ARB        0x2025
#define WGL_GENERIC_ACCELERATION_ARB   0x2026
#define WGL_FULL_ACCELERATION_ARB      0x2027
#define WGL_SWAP_EXCHANGE_ARB          0x2028
#define WGL_SWAP_COPY_ARB              0x2029
#define WGL_SWAP_UNDEFINED_ARB         0x202A
#define WGL_TYPE_RGBA_ARB              0x202B
#define WGL_TYPE_COLORINDEX_ARB        0x202C
#endif

#ifndef WGL_ARB_multisample
#define WGL_SAMPLE_BUFFERS_ARB         0x2041
#define WGL_SAMPLES_ARB                0x2042
#endif

#endif // _WIN32 and ID_ALLOW_TOOLS

static SDL_Window *window = NULL;
static SDL_GLContext context = NULL;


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


/*
===================
GLimp_Init
===================
*/
bool GLimp_Init(glimpParms_t parms) {
	common->Printf("Initializing OpenGL subsystem\n");

	assert(SDL_WasInit(SDL_INIT_VIDEO));

	My_SDL_WindowFlags flags = SDL_WINDOW_OPENGL;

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

	/* Doom3 has the nasty habit of modifying the default framebuffer's alpha channel and then
	 * relying on those modifications in blending operations (using GL_DST_(ONE_MINUS_)ALPHA).
	 * So far that hasn't been much of a problem, because Windows, macOS, X11 etc
	 * just ignore the alpha chan (unless maybe you explicitly tell a window it should be transparent).
	 * Unfortunately, Wayland by default *does* use the alpha channel, which often leads to
	 * rendering bugs (the window is partly transparent or very white in areas with low alpha).
	 * Mesa introduced an EGL extension that's supposed to fix that (EGL_EXT_present_opaque)
	 * and newer SDL2 versions use it by default (in the Wayland backend).
	 * Unfortunately, the implementation of that extension was broken (at least in Mesa before 24.1),
	 * seems like they just give you a visual without any alpha chan - which doesn't
	 * work for Doom3, as it needs a functioning alpha chan for blending operations, see above.
	 * See also: https://gitlab.freedesktop.org/mesa/mesa/-/issues/5886
	 *
	 * So to make sure dhewm3 (finally) works as expected on Wayland, we tell SDL2 to
	 * allow transparency and then fill the alpha-chan ourselves in RB_SwapBuffers()
	 * (unless the user disables that with r_fillWindowAlphaChan 0)
	 *
	 * NOTE: This bug is fixed in Mesa 24.1 and newer, and doesn't seem to occur with recent
	 *       NVIDIA drivers either, so for SDL3 (which should be mostly used with current drivers/mesa)
	 *       I don't enable this hack by default. If r_fillWindowAlphaChan == 1, it's enabled
	 *       when creating the window, though.
	 */
#ifdef SDL_HINT_VIDEO_EGL_ALLOW_TRANSPARENCY
	SDL_SetHint(SDL_HINT_VIDEO_EGL_ALLOW_TRANSPARENCY, "1");
#endif

	int colorbits = 24;
	int depthbits = 24;
	int stencilbits = 8;

	for (int i = 0; i < 16; i++) {

		int multisamples = parms.multiSamples;

		// 0 - default
		// 1 - minus colorbits
		// 2 - minus depthbits
		// 3 - minus stencil
		if ((i % 4) == 0 && i) {
			// one pass, reduce
			switch (i / 4) {
			case 2 :
				if (colorbits == 24)
					colorbits = 16;
				break;
			case 1 :
				if (depthbits == 24)
					depthbits = 16;
				else if (depthbits == 16)
					depthbits = 8;
			case 3 :
				if (stencilbits == 24)
					stencilbits = 16;
				else if (stencilbits == 16)
					stencilbits = 8;
			}
		}

		int tcolorbits = colorbits;
		int tdepthbits = depthbits;
		int tstencilbits = stencilbits;

		if ((i % 4) == 3) {
			// reduce colorbits
			if (tcolorbits == 24)
				tcolorbits = 16;
		}

		if ((i % 4) == 2) {
			// reduce depthbits
			if (tdepthbits == 24)
				tdepthbits = 16;
			else if (tdepthbits == 16)
				tdepthbits = 8;
		}

		if ((i % 4) == 1) {
			// reduce stencilbits
			if (tstencilbits == 24)
				tstencilbits = 16;
			else if (tstencilbits == 16)
				tstencilbits = 8;
			else
				tstencilbits = 0;
		}

		int channelcolorbits = 4;
		if (tcolorbits == 24)
			channelcolorbits = 8;

		int talphabits = channelcolorbits;

try_again:

		SDL_GL_SetAttribute(SDL_GL_RED_SIZE, channelcolorbits);
		SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, channelcolorbits);
		SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, channelcolorbits);
		SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
		SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, tdepthbits);
		SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, tstencilbits);

		SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, talphabits);

		SDL_GL_SetAttribute(SDL_GL_STEREO, parms.stereo ? 1 : 0);

		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, (multisamples > 1) ? 1 : 0);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, multisamples);


		if ( r_glDebugContext.GetBool() ) {
			common->Printf( "Requesting an OpenGL Debug Context (r_glDebugContext is enabled)\n" );
			SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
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
		SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, ENGINE_VERSION);
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_UNDEFINED_DISPLAY(selectedDisplay));
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_UNDEFINED_DISPLAY(selectedDisplay));
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, parms.width);
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, parms.height);
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags);

		// See above for the big comment about Wayland and alpha channels.
		// When using SDL3 I assume that people usually won't be affected by this bug,
		// because it's fixed in recent Mesa versions (and also works with the NVIDIA driver).
		// However, with `r_fillWindowAlphaChan 1` its usage can still be enforced
		// on Unix-like platforms (I don't think there's a point in this on Windows or Mac)
	  #if defined(__unix__) && !defined(__APPLE__)
		if ( cvarSystem->GetCVarInteger( "r_fillWindowAlphaChan" ) == 1 ) {
			SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_TRANSPARENT_BOOLEAN, true);
		}
	  #endif

		window = SDL_CreateWindowWithProperties(props);
		SDL_DestroyProperties(props);
		if (window == NULL) {
			common->Warning("Couldn't set GL mode %d/%d/%d with %dx MSAA: %s",
							channelcolorbits, tdepthbits, tstencilbits, multisamples, SDL_GetError());

			// before trying to reduce color channel size or whatever, first try reducing MSAA, if possible
			if (multisamples > 1) {
				multisamples = (multisamples <= 2) ? 0 : (multisamples/2);

				// using goto because enhancing that logic which reduces attributes
				// based on i (so it'd first try reducing MSAA) would be too painful
				goto try_again;
			}

			continue;
		} else {
			// creating the window succeeded, so adjust r_multiSamples to the value that was actually used
			parms.multiSamples = multisamples;
			r_multiSamples.SetInteger(multisamples);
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
					SDL_DestroyWindow(window);
					window = NULL;
					return false; // trying other color depth etc is unlikely to help with this issue
				}

				if ( ! SDL_SetWindowFullscreen(window, true) ) {
					common->Warning("Can't switch window to fullscreen mode: %s\n", SDL_GetError());
					SDL_DestroyWindow(window);
					window = NULL;
					return false; // trying other color depth etc is unlikely to help with this issue
				}
			} else {
				common->Warning("Can't get display mode: %s\n", SDL_GetError());
				SDL_DestroyWindow(window);
				window = NULL;
				return false; // trying other color depth etc is unlikely to help with this issue
			}
		}

		if ( ! SDL_SyncWindow(window) ) {
			common->Warning("SDL_SyncWindow() failed: %s\n", SDL_GetError());
			SDL_DestroyWindow(window);
			window = NULL;
			return false; // trying other color depth etc is unlikely to help with this issue
		}


		context = SDL_GL_CreateContext(window);

		GLimp_SetSwapInterval( r_swapInterval.GetInteger() );
		r_swapInterval.ClearModified();

		// for HighDPI, window size and drawable size can differ
		GLimp_UpdateWindowSize();

		SetSDLIcon(); // for SDL2  this must be done after creating the window

		// TODO: also check for fullscreen-desktop?
		glConfig.isFullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
		const char* fsStr = glConfig.isFullscreen ? "fullscreen " : "";
		if ( (int)glConfig.winWidth != glConfig.vidWidth ) {
			common->Printf( "Got a HighDPI %swindow with physical resolution %d x %d and virtual resolution %g x %g\n",
							fsStr, glConfig.vidWidth, glConfig.vidHeight, glConfig.winWidth, glConfig.winHeight );
		} else {
			common->Printf( "Got a %swindow with resolution %g x %g\n", fsStr, glConfig.winWidth, glConfig.winHeight );
		}

#if defined(_WIN32) && defined(ID_ALLOW_TOOLS)


		// The tools are Win32 specific.  If building the tools
		// then we know we are win32 and we have to include this
		// config to get the editors to work.

		HWND hwnd = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
		HDC hdc = (HDC)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HDC_POINTER, NULL);
		if ( hwnd && hdc ) {
			win32.hWnd = hwnd;
			win32.hDC = hdc;
			// NOTE: hInstance is set in main()
			win32.hGLRC = qwglGetCurrentContext();

			int pfIdx = GetPixelFormat(win32.hDC);
			PIXELFORMATDESCRIPTOR src = {};
			if (DescribePixelFormat(win32.hDC, pfIdx, sizeof(PIXELFORMATDESCRIPTOR), &win32.pfd) == 0)
			{
				common->Warning("DescribePixelFormat() failed: %d!\n", GetLastError());
				PIXELFORMATDESCRIPTOR src =
				{
					sizeof(PIXELFORMATDESCRIPTOR),	// size of this pfd
					1,								// version number
					PFD_DRAW_TO_WINDOW |			// support window
					PFD_SUPPORT_OPENGL |			// support OpenGL
					PFD_DOUBLEBUFFER,				// double buffered
					PFD_TYPE_RGBA,					// RGBA type
					32,								// 32-bit color depth
					0, 0, 0, 0, 0, 0,				// color bits ignored
					8,								// 8 bit destination alpha
					0,								// shift bit ignored
					0,								// no accumulation buffer
					0, 0, 0, 0, 					// accum bits ignored
					24,								// 24-bit z-buffer
					8,								// 8-bit stencil buffer
					0,								// no auxiliary buffer
					PFD_MAIN_PLANE,					// main layer
					0,								// reserved
					0, 0, 0							// layer masks ignored
				};
				memcpy(&win32.pfd, &src, sizeof(PIXELFORMATDESCRIPTOR));
			}
			
			win32.piAttribIList = NULL;

			win32.wglGetPixelFormatAttribivARB = (BOOL(WINAPI*)(HDC,int,int,UINT,const int*,int*))SDL_GL_GetProcAddress("wglGetPixelFormatAttribivARB");
			win32.wglChoosePixelFormatARB = (BOOL(WINAPI*)(HDC,const int*,const FLOAT*,UINT,int*piFormats,UINT*))SDL_GL_GetProcAddress("wglChoosePixelFormatARB");

			if(win32.wglGetPixelFormatAttribivARB != NULL && win32.wglChoosePixelFormatARB != NULL) {
				const int queryAttributes[] = {
					// equivalents of all the SDL_GL_* attributes we set above (and ones set implicitly)
					WGL_DRAW_TO_WINDOW_ARB,
					WGL_RED_BITS_ARB,
					WGL_GREEN_BITS_ARB,
					WGL_BLUE_BITS_ARB,
					WGL_ALPHA_BITS_ARB,
					WGL_DOUBLE_BUFFER_ARB,
					WGL_DEPTH_BITS_ARB,
					WGL_STENCIL_BITS_ARB,
					// WGL_ACCUM_*_BITS_ARB - not used
					WGL_STEREO_ARB,
					WGL_SAMPLE_BUFFERS_ARB,
					WGL_SAMPLES_ARB,
					// WGL_FRAMEBUFFER_SRGB_CAPABLE_ARB - not used
					WGL_ACCELERATION_ARB,
				};
				enum { NUM_ATTRIBUTES = sizeof(queryAttributes)/sizeof(queryAttributes[0]) };
				int queryResults[NUM_ATTRIBUTES] = {};
				
				win32.wglGetPixelFormatAttribivARB(win32.hDC, pfIdx, PFD_MAIN_PLANE, NUM_ATTRIBUTES, queryAttributes, queryResults);
				
				static int attribIList[2*NUM_ATTRIBUTES+2] = {}; // +2 for terminating 0, 0 pair
				for(int i=0; i<NUM_ATTRIBUTES; ++i) {
					attribIList[i*2] = queryAttributes[i];
					attribIList[i*2+1] = queryResults[i];
				}
				win32.piAttribIList = attribIList;
			}
		} else {
			// TODO: can we just disable them?
			common->Error("SDL_GetWindowWMInfo(), which is needed for Tools to work, failed!");
		}		
#endif // defined(_WIN32) && defined(ID_ALLOW_TOOLS)

		idStr msaaStr;
		if (parms.multiSamples > 0)
			msaaStr = idStr::Format("%dx MSAA", parms.multiSamples);
		else
			msaaStr = "no MSAA";


		common->Printf("Requested %d color bits per chan, %d alpha %d depth, %d stencil and %s\n",
						channelcolorbits, talphabits, tdepthbits, tstencilbits, msaaStr.c_str());

		{
			int r, g, b, a, d, s, msaa;
			SDL_GL_GetAttribute(SDL_GL_RED_SIZE, &r);
			SDL_GL_GetAttribute(SDL_GL_GREEN_SIZE, &g);
			SDL_GL_GetAttribute(SDL_GL_BLUE_SIZE, &b);
			SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &a);
			SDL_GL_GetAttribute(SDL_GL_DEPTH_SIZE, &d);
			SDL_GL_GetAttribute(SDL_GL_STENCIL_SIZE, &s);
			SDL_GL_GetAttribute(SDL_GL_MULTISAMPLEBUFFERS, &msaa);
			if (msaa) {
				SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &msaa);
			}

			if (msaa > 0)
				msaaStr = idStr::Format("%dx MSAA", msaa);
			else
				msaaStr = "no MSAA";

			common->Printf("Got %d stencil bits, %d depth bits, color bits: r%d g%d b%d a%d and %s\n", s, d, r, g, b, a, msaaStr.c_str());

			glConfig.colorBits = r+g+b; // a bit imprecise, but seems to be used only in GfxInfo_f()
			glConfig.alphabits = a;
			glConfig.depthBits = d;
			glConfig.stencilBits = s;
			r_multiSamples.SetInteger(msaa);
		}

		glConfig.displayFrequency = 0;

		// for r_fillWindowAlphaChan -1, see also the big comment above
		glConfig.shouldFillWindowAlpha = false;
		glConfig.isWayland = false;
		const char* videoDriver = SDL_GetCurrentVideoDriver();
		if (idStr::Icmp(videoDriver, "wayland") == 0) {
			glConfig.isWayland = true;
		}

		glConfig.haveDebugContext = false;
		int cflags = 0;
		if ( SDL_GL_GetAttribute( SDL_GL_CONTEXT_FLAGS, &cflags ) ) {
			glConfig.haveDebugContext = (cflags & SDL_GL_CONTEXT_DEBUG_FLAG) != 0;
			if ( glConfig.haveDebugContext )
				common->Printf( "Got a debug context!\n" );
			else if( r_glDebugContext.GetBool() ) {
				common->Warning( "Requested a debug context, but didn't get one!\n" );
			}
		}
		break;
	}

	if (!window) {
		common->Warning("No usable GL mode found: %s", SDL_GetError());
		return false;
	}

	D3::ImGuiHooks::Init(window, context);

	return true;
}

/*
===================
GLimp_SetScreenParms
===================
*/
bool GLimp_SetScreenParms(glimpParms_t parms) {
	glimpParms_t curState = GLimp_GetCurState();

	if( parms.multiSamples != -1 && parms.multiSamples != curState.multiSamples ) {
		// if MSAA settings have changed, we really need a vid_restart
		return false;
	}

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
	int curMultiSamples = 0;

	if ( SDL_GL_GetAttribute( SDL_GL_MULTISAMPLEBUFFERS, &curMultiSamples ) && curMultiSamples > 0 ) {
		if ( ! SDL_GL_GetAttribute( SDL_GL_MULTISAMPLESAMPLES, &curMultiSamples ) ) {
			curMultiSamples = 0; // SDL_GL_GetAttribute() call failed, assume no MSAA
		}
	} else {
		curMultiSamples = 0; // SDL_GL_GetAttribute() call failed, assume no MSAA
	}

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

	ret.multiSamples = curMultiSamples;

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

	common->Printf("Shutting down OpenGL subsystem\n");

	if (context) {
		SDL_GL_DeleteContext(context);
		context = NULL;
	}

	if (window) {
		SDL_DestroyWindow(window);
		window = NULL;
	}
}

/*
===================
GLimp_SwapBuffers
===================
*/
void GLimp_SwapBuffers() {
	D3P_BeginCPUSample(SDL_GL_SwapWindow);
	SDL_GL_SwapWindow(window);
	D3P_EndCPUSample(SDL_GL_SwapWindow);

	D3P_NAMED_FRAMEMARK("Render Frame");
}

// SDL3 doesn't support hardware gamma

/*
=================
GLimp_SetGamma
=================
*/
void GLimp_SetGamma(unsigned short red[256], unsigned short green[256], unsigned short blue[256]) {
	if ( ! r_gammaInShader.GetBool() ) {
		common->Warning( "This build of dhewm3 uses SDL3, which does not support hardware gamma." );
		common->Warning( "If you want to adjust gamma or brightness, enable r_gammaInShader" );
	}
}

/*
=================
GLimp_ResetGamma

Restore original system gamma setting
=================
*/
void GLimp_ResetGamma() {
}


/*
=================
GLimp_ActivateContext
=================
*/
void GLimp_ActivateContext() {
	common->DPrintf("TODO: GLimp_ActivateContext\n");
}

/*
=================
GLimp_DeactivateContext
=================
*/
void GLimp_DeactivateContext() {
	common->DPrintf("TODO: GLimp_DeactivateContext\n");
}

/*
===================
GLimp_ExtensionPointer
===================
*/
GLExtension_t GLimp_ExtensionPointer(const char *name) {
	assert(SDL_WasInit(SDL_INIT_VIDEO));

	return (GLExtension_t)SDL_GL_GetProcAddress(name);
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
	if ( ! SDL_GL_SetSwapInterval( swapInterval ) ) {
		common->Warning( "SDL_GL_SetSwapInterval( %d ) not supported", swapInterval );
		cur_swapInterval = 0;
		return false;
	}
	cur_swapInterval = swapInterval;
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
