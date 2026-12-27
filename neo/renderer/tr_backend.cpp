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
#include "renderer/NVRHI/DebugDraw.h"
#include "renderer/NVRHI/RenderBackend.h"

#ifndef ID_NVRHI
idRenderBackend	renderBackend;		// never active
#endif

frameData_t		*frameData;
backEndState_t	backEnd;

/*
=============
RB_GetClearColor

Clears the screen for debugging. Automatically enabled with several other debug tools
that might leave unrendered portions of the screen. Returns false if it doesn't have to be cleared
=============
*/
bool RB_GetClearColor( idVec3 &color ) {
	if ( !r_clear.GetFloat() && idStr::Length( r_clear.GetString() ) == 1 && !r_lockSurfaces.GetBool() && !r_singleArea.GetBool() && !r_showOverDraw.GetBool() ) {
		return false;
	}
	if ( sscanf( r_clear.GetString(), "%f %f %f", &color[0], &color[1], &color[2] ) == 3 ) {
		return true;
	}
	if ( r_clear.GetInteger() == 2 ) {
		color.Set( 0.0f, 0.0f, 0.0f );
	} else if ( r_showOverDraw.GetBool() ) {
		color.Set( 1.0f, 1.0f, 1.0f );
	} else {
		color.Set( 0.4f, 0.0f, 0.25f );
	}
	return true;
}

/*
===============
RB_ShowImages

Draw all the images to the screen, on top of whatever
was there.  This is used to test for texture thrashing.
===============
*/
void RB_ShowImages( void ) {
	int		i;
	idImage	*image;
	float	x, y, w, h;

	DD_SetMatrix( DD_PROJECTION );
	DD_LoadIdentity();
	DD_Ortho( 0, glConfig.vidWidth, glConfig.vidHeight, 0, 0, 1 );
	DD_SetMatrix( DD_MODELVIEW );
	DD_LoadIdentity();

	DD_State( GLS_DEPTHFUNC_ALWAYS | GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA );
	DD_Cull( CT_TWO_SIDED );
	DD_SetDepthTest( false );
	DD_SetTextured( true );
	DD_Color( 1.0f, 1.0f, 1.0f );

	for ( i = 0 ; i < globalImages->images.Num() ; i++ ) {
		image = globalImages->images[i];

		if ( image->texnum == idImage::TEXTURE_NOT_LOADED && image->partialImage == NULL ) {
			continue;
		}

		w = glConfig.vidWidth / 20;
		h = glConfig.vidHeight / 15;
		x = i % 20 * w;
		y = i / 20 * h;

		// show in proportional size in mode 2
		if ( r_showImages.GetInteger() == 2 ) {
			w *= image->uploadWidth / 512.0f;
			h *= image->uploadHeight / 512.0f;
		}

		image->Bind();
		DD_Begin( DD_QUADS );
		DD_TexCoord( 0, 0 );
		DD_Vertex( x, y );
		DD_TexCoord( 1, 0 );
		DD_Vertex( x + w, y );
		DD_TexCoord( 1, 1 );
		DD_Vertex( x + w, y + h );
		DD_TexCoord( 0, 1 );
		DD_Vertex( x, y + h );
		DD_End();
	}
}

/*
====================
RB_ExecuteBackEndCommands

This function will be called syncronously if running without
smp extensions, or asyncronously by another thread.
====================
*/
int		backEndStartTime, backEndFinishTime;
void RB_ExecuteBackEndCommands( const emptyCommand_t *cmds ) {
	if ( cmds->commandId == RC_NOP && !cmds->next ) {
		return;
	}

	backEndStartTime = Sys_Milliseconds();

	// upload any image loads that have completed
	globalImages->CompleteBackgroundImageLoads();

	if ( renderBackend.IsActive() ) {
		renderBackend.ExecuteBackEndCommands( cmds );
	}

	// stop rendering on this thread
	backEndFinishTime = Sys_Milliseconds();
	backEnd.pc.msec = backEndFinishTime - backEndStartTime;
}
