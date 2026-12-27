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

/*
	Replaces sys/glimp.cpp when the engine doesn't own its windows. The editor creates them and tells
	renderBackend about them, see idViewportEngine::AddWindow.
*/

#include "sys/platform.h"
#include "renderer/NVRHI/RenderBackend.h"
#include "renderer/tr_local.h"

#include "tools/editor/ViewportEngine.h"
#include "tools/editor/glimp_host.h"

static viewportGraphics_t	hostGraphics;

/*
===================
GLimp_SetGraphics
===================
*/
void GLimp_SetGraphics( const viewportGraphics_s &graphics ) {
	hostGraphics = graphics;
}

/*
===================
GLimp_Init
===================
*/
bool GLimp_Init( glimpParms_t parms ) {
	renderWindow_t noWindow = {};

	noWindow.vulkanLibrary = hostGraphics.vulkanLibrary;
	noWindow.vulkanExtensions = &hostGraphics.vulkanExtension;
	noWindow.numVulkanExtensions = hostGraphics.vulkanExtension != NULL ? 1 : 0;
	if ( !renderBackend.Init( noWindow ) ) {
		// there is nothing else to try, and this becomes an exception that the editor catches
		common->FatalError( "Can't start %s. The output in the terminal says why.", renderBackend.GetApiName() );
	}

	glConfig.isFullscreen = false;
	glConfig.colorBits = 24;
	glConfig.alphabits = 8;
	glConfig.depthBits = 32;
	glConfig.stencilBits = 0;
	glConfig.displayFrequency = 0;
	glConfig.isWayland = false;
	glConfig.haveDebugContext = false;
	glConfig.shouldFillWindowAlpha = false;

	return true;
}

/*
===================
GLimp_SetScreenParms
===================
*/
bool GLimp_SetScreenParms( glimpParms_t parms ) {
	// the editor decides about the windows
	return true;
}

/*
===================
GLimp_Shutdown
===================
*/
void GLimp_Shutdown() {
	renderBackend.Shutdown();
}

/*
===================
GLimp_SwapBuffers
===================
*/
void GLimp_SwapBuffers() {
	// renderBackend does it
}

/*
===================
GLimp_SetGamma
===================
*/
void GLimp_SetGamma( unsigned short red[256], unsigned short green[256], unsigned short blue[256] ) {
	// never change the gamma of the whole desktop, use r_gammaInShader
}

/*
===================
GLimp_ResetGamma
===================
*/
void GLimp_ResetGamma() {
}

/*
===================
GLimp_ActivateContext
===================
*/
void GLimp_ActivateContext() {
}

/*
===================
GLimp_DeactivateContext
===================
*/
void GLimp_DeactivateContext() {
}

/*
===================
GLimp_ExtensionPointer
===================
*/
GLExtension_t GLimp_ExtensionPointer( const char *name ) {
	return (GLExtension_t)renderBackend.GetProcAddress( name );
}

/*
===================
GLimp_GrabInput
===================
*/
void GLimp_GrabInput( int flags ) {
	// input arrives through Qt
}

/*
===================
GLimp_SetSwapInterval
===================
*/
bool GLimp_SetSwapInterval( int interval ) {
	return interval == 0;
}

/*
===================
GLimp_GetSwapInterval
===================
*/
int GLimp_GetSwapInterval() {
	// waiting for vsync in every window would divide the frame rate by their number
	return 0;
}

/*
===================
GLimp_SetWindowResizable
===================
*/
bool GLimp_SetWindowResizable( bool enableResizable ) {
	return true;
}

/*
===================
GLimp_UpdateWindowSize
===================
*/
void GLimp_UpdateWindowSize() {
	// every frame has the size of its window
}

/*
===================
GLimp_GetCurState
===================
*/
glimpParms_t GLimp_GetCurState() {
	glimpParms_t ret = {};

	ret.width = glConfig.vidWidth;
	ret.height = glConfig.vidHeight;
	return ret;
}

/*
===================
GLimp_GetDisplayRefresh
===================
*/
float GLimp_GetDisplayRefresh() {
	return 0.0f;		// unknown, the editor has its own timer
}
