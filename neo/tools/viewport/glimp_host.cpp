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
	Replaces sys/glimp.cpp when the engine doesn't own its window. The host creates the
	windows and the OpenGL context, the renderer only borrows them.
*/

#include "sys/platform.h"
#include "renderer/tr_local.h"

#include "tools/viewport/ViewportEngine.h"
#include "tools/viewport/glimp_host.h"

static idViewportHost *	host = NULL;
static int				swapInterval = 0;

/*
===================
GLimp_SetHost
===================
*/
void GLimp_SetHost( idViewportHost *viewportHost ) {
	host = viewportHost;
}

/*
===================
GLimp_Init
===================
*/
bool GLimp_Init( glimpParms_t parms ) {
	viewportFormat_t format;

	if ( !host ) {
		common->Warning( "GLimp_Init: no viewport host" );
		return false;
	}

	host->ActivateContext();
	host->GetFormat( format );

	common->Printf( "Using the host's OpenGL context: %d color bits, %d alpha, %d depth, %d stencil, %dx MSAA\n",
					format.colorBits, format.alphaBits, format.depthBits, format.stencilBits, format.multiSamples );

	if ( format.stencilBits < 8 || format.depthBits < 16 ) {
		common->Warning( "GLimp_Init: the host's context has no usable depth or stencil buffer" );
		return false;
	}

	GLimp_UpdateWindowSize();

	glConfig.isFullscreen = false;
	glConfig.colorBits = format.colorBits;
	glConfig.alphabits = format.alphaBits;
	glConfig.depthBits = format.depthBits;
	glConfig.stencilBits = format.stencilBits;
	glConfig.displayFrequency = 0;
	glConfig.isWayland = false;
	glConfig.haveDebugContext = false;

	// The renderer needs destination alpha and leaves arbitrary values in it. Desktops that
	// blend windows would show those as holes, so have RB_SwapBuffers() make it opaque.
	glConfig.shouldFillWindowAlpha = true;

	return true;
}

/*
===================
GLimp_SetScreenParms
===================
*/
bool GLimp_SetScreenParms( glimpParms_t parms ) {
	// the host decides about the window
	return true;
}

/*
===================
GLimp_Shutdown
===================
*/
void GLimp_Shutdown() {
	// the context belongs to the host
}

/*
===================
GLimp_SwapBuffers
===================
*/
void GLimp_SwapBuffers() {
	host->SwapBuffers();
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
	host->ActivateContext();
}

/*
===================
GLimp_DeactivateContext
===================
*/
void GLimp_DeactivateContext() {
	host->DeactivateContext();
}

/*
===================
GLimp_ExtensionPointer
===================
*/
GLExtension_t GLimp_ExtensionPointer( const char *name ) {
	return (GLExtension_t)host->GetProcAddress( name );
}

/*
===================
GLimp_GrabInput
===================
*/
void GLimp_GrabInput( int flags ) {
	// input arrives through the host
}

/*
===================
GLimp_SetSwapInterval
===================
*/
bool GLimp_SetSwapInterval( int interval ) {
	// fixed when the host creates the context
	swapInterval = 0;
	return interval == 0;
}

/*
===================
GLimp_GetSwapInterval
===================
*/
int GLimp_GetSwapInterval() {
	return swapInterval;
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
	viewportFormat_t format;

	host->GetFormat( format );
	glConfig.vidWidth = format.width;
	glConfig.vidHeight = format.height;
	glConfig.winWidth = format.width;
	glConfig.winHeight = format.height;
}

/*
===================
GLimp_GetCurState
===================
*/
glimpParms_t GLimp_GetCurState() {
	glimpParms_t		ret = {};
	viewportFormat_t	format;

	host->GetFormat( format );
	ret.width = format.width;
	ret.height = format.height;
	ret.multiSamples = format.multiSamples;
	ret.displayHz = (int)( format.displayHz + 0.5f );
	return ret;
}

/*
===================
GLimp_GetDisplayRefresh
===================
*/
float GLimp_GetDisplayRefresh() {
	viewportFormat_t format;

	host->GetFormat( format );
	return format.displayHz;
}
