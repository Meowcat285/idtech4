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
#include "sys/platform.h"

#include "renderer/tr_local.h"

/*
	The dedicated server and the map compiler have no window.
*/

bool GLimp_Init( glimpParms_t parms ) {
	return true;
}

bool GLimp_SetScreenParms( glimpParms_t parms ) {
	return true;
}

void GLimp_Shutdown( void ) {
}

void GLimp_GrabInput( int flags ) {
}

bool GLimp_SetSwapInterval( int swapInterval ) {
	return false;
}

int GLimp_GetSwapInterval( void ) {
	return 0;
}

void GLimp_UpdateWindowSize( void ) {
}

bool GLimp_SetWindowResizable( bool enableResizable ) {
	return false;
}

glimpParms_t GLimp_GetCurState( void ) {
	glimpParms_t parms = {};
	return parms;
}

float GLimp_GetDisplayRefresh( void ) {
	return 0.0f;
}
