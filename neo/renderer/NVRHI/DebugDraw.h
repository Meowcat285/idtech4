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

#ifndef __DEBUGDRAW_H__
#define __DEBUGDRAW_H__

#include "renderer/tr_local.h"

/*
===============================================================================

	What the debug tools draw with, one line or triangle at a time. They run after a view was drawn, see
	RB_RenderDebugTools. Outside of them these functions do nothing.

	Positions in the picture are in pixels from its bottom left corner.

===============================================================================
*/

typedef enum {
	DD_LINES,
	DD_LINE_LOOP,
	DD_TRIANGLES,
	DD_QUADS,
	DD_POLYGON
} debugPrimitive_t;

typedef enum {
	DD_MODELVIEW,
	DD_PROJECTION
} debugMatrix_t;

#ifdef ID_NVRHI

void	DD_Begin( debugPrimitive_t primitive );
void	DD_End();
void	DD_Vertex( float x, float y, float z = 0.0f );
void	DD_Vertex( const float *xyz );
void	DD_TexCoord( float s, float t );
void	DD_TexCoord( const float *st );
void	DD_Color( float r, float g, float b, float a = 1.0f );
void	DD_Color( const idVec4 &color );
void	DD_ColorBytes( const byte *color );
		// with the texture coordinates of the vertexes, and the current color
void	DD_DrawTriangles( const idDrawVert *verts, int numIndexes, const glIndex_t *indexes );
		// RGB, alpha is ignored. The first row is the bottom one, and the position is that of the lower left corner
void	DD_DrawPicture( int x, int y, int width, int height, const byte *pixels );
		// GLS_* bits
void	DD_State( int stateBits );
void	DD_Cull( cullType_t cullType );
void	DD_SetDepthTest( bool enable );
void	DD_SetScissorTest( bool enable );
		// if it's off, the bound image is ignored
void	DD_SetTextured( bool enable );
		// draws it a bit in front of surfaces that are in the same place
void	DD_SetCloser( bool enable );
void	DD_DepthRange( float zNear, float zFar );
void	DD_Scissor( int x, int y, int width, int height );
		// which one the functions after this change
void	DD_SetMatrix( debugMatrix_t matrix );
void	DD_LoadMatrix( const float *matrix );
void	DD_LoadIdentity();
void	DD_PushMatrix();
void	DD_PopMatrix();
void	DD_Ortho( float left, float right, float bottom, float top, float zNear, float zFar );

#else

inline void DD_Begin( debugPrimitive_t primitive ) {}
inline void DD_End() {}
inline void DD_Vertex( float x, float y, float z = 0.0f ) {}
inline void DD_Vertex( const float *xyz ) {}
inline void DD_TexCoord( float s, float t ) {}
inline void DD_TexCoord( const float *st ) {}
inline void DD_Color( float r, float g, float b, float a = 1.0f ) {}
inline void DD_Color( const idVec4 &color ) {}
inline void DD_ColorBytes( const byte *color ) {}
inline void DD_DrawTriangles( const idDrawVert *verts, int numIndexes, const glIndex_t *indexes ) {}
inline void DD_DrawPicture( int x, int y, int width, int height, const byte *pixels ) {}
inline void DD_State( int stateBits ) {}
inline void DD_Cull( cullType_t cullType ) {}
inline void DD_SetDepthTest( bool enable ) {}
inline void DD_SetScissorTest( bool enable ) {}
inline void DD_SetTextured( bool enable ) {}
inline void DD_SetCloser( bool enable ) {}
inline void DD_DepthRange( float zNear, float zFar ) {}
inline void DD_Scissor( int x, int y, int width, int height ) {}
inline void DD_SetMatrix( debugMatrix_t matrix ) {}
inline void DD_LoadMatrix( const float *matrix ) {}
inline void DD_LoadIdentity() {}
inline void DD_PushMatrix() {}
inline void DD_PopMatrix() {}
inline void DD_Ortho( float left, float right, float bottom, float top, float zNear, float zFar ) {}

#endif

#endif /* !__DEBUGDRAW_H__ */
