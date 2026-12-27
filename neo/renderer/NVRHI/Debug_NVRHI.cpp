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

#include "RenderBackend_local.h"

/*
===============================================================================

	Debug drawing

	The debug tools are the ones for OpenGL in tr_rendertools.cpp. They draw single lines and triangles, so
	these replace the functions of OpenGL that they use for that. What is drawn in a row with the same state
	becomes one draw call.

	There are no stencil shadows, so the tools that count or outline them do nothing.

===============================================================================
*/

typedef std::array<float, 16> matrix_t;

struct vertexArray_t {
	const byte *				data = NULL;
	int							size = 0;			// number of components
	int							stride = 0;
};

static struct debugDraw_t {
	std::vector<matrix_t>		modelView;
	std::vector<matrix_t>		projection;
	bool						projectionMode = false;

	bool						depthTest = false;
	bool						scissorTest = false;
	bool						textured = false;
	bool						closer = false;		// GL_POLYGON_OFFSET_LINE or _FILL
	float						depthRange[2] = {};
	nvrhi::Viewport				viewport;
	nvrhi::Rect					scissor;

	vertexArray_t				vertexes;
	vertexArray_t				texCoords;
	idVec4						color;
	idVec2						texCoord;
	int							rasterPos[2] = {};	// in pixels, from the bottom left corner

	GLenum						primitive = 0;		// of the current glBegin
	std::vector<idDrawVert>		points;				// since glBegin
	size_t						nextDraw = 0;		// if this is the number of draw calls, the last one is from here
} dd;

/*
================
CurrentMatrix
================
*/
static matrix_t &CurrentMatrix() {
	return dd.projectionMode ? dd.projection.back() : dd.modelView.back();
}

/*
================
RB_ResetDebugDrawing
================
*/
static void RB_ResetDebugDrawing( const float *modelView, const float *projection ) {
	dd = debugDraw_t();
	dd.modelView.resize( 1 );
	dd.projection.resize( 1 );
	memcpy( dd.modelView[0].data(), modelView, sizeof( matrix_t ) );
	memcpy( dd.projection[0].data(), projection, sizeof( matrix_t ) );
	dd.depthRange[1] = 1.0f;
	dd.color.Set( 1.0f, 1.0f, 1.0f, 1.0f );
	dd.texCoord.Zero();
	dd.scissorTest = r_useScissor.GetBool();
	dd.scissor = nvrhi::Rect( rb->target->picture->getDesc().width, rb->target->picture->getDesc().height );
	dd.viewport = nvrhi::Viewport( (float)rb->target->picture->getDesc().width, (float)rb->target->picture->getDesc().height );

	RB_UnbindImages();
	backEnd.glState.tmu[backEnd.glState.currenttmu].textureType = TT_DISABLED;
	backEnd.glState.faceCulling = CT_FRONT_SIDED;
	backEnd.glState.glStateBits = GLS_DEFAULT;
	backEnd.currentSpace = NULL;
}

/*
================
RB_IsFacing

Lines have no sides, so this is for outlines of triangles
================
*/
static bool RB_IsFacing( const matrix_t &mvp, const idVec3 &a, const idVec3 &b, const idVec3 &c, nvrhi::RasterCullMode cull ) {
	if ( cull == nvrhi::RasterCullMode::None ) {
		return true;
	}
	idVec3 clip[3];		// X, Y and W
	const idVec3 *points[3] = { &a, &b, &c };
	for ( int i = 0; i < 3; i++ ) {
		const idVec3 &p = *points[i];
		clip[i][0] = p[0] * mvp[0] + p[1] * mvp[4] + p[2] * mvp[8] + mvp[12];
		clip[i][1] = p[0] * mvp[1] + p[1] * mvp[5] + p[2] * mvp[9] + mvp[13];
		clip[i][2] = p[0] * mvp[3] + p[1] * mvp[7] + p[2] * mvp[11] + mvp[15];
	}
	// also right if some of them are behind the viewer
	const float area = clip[0] * clip[1].Cross( clip[2] );
	const bool clockwise = area < 0.0f;
	return clockwise == ( cull == nvrhi::RasterCullMode::Back );
}

/*
================
RB_AddLine

Only the part that is in the view, because Mesa's software driver draws lines wrong that start behind the
viewer. Both points are already in the vertexes
================
*/
static void RB_AddLine( unsigned int start, unsigned int end, const matrix_t &mvp ) {
	const idDrawVert a = rb->vertexes[start];
	const idDrawVert b = rb->vertexes[end];
	idVec4 clip[2];
	for ( int i = 0; i < 2; i++ ) {
		const idVec3 &p = i == 0 ? a.xyz : b.xyz;
		for ( int j = 0; j < 4; j++ ) {
			clip[i][j] = p[0] * mvp[j] + p[1] * mvp[4 + j] + p[2] * mvp[8 + j] + mvp[12 + j];
		}
	}

	float first = 0.0f, last = 1.0f;
	for ( int plane = 0; plane < 6; plane++ ) {
		const float sign = ( plane & 1 ) ? -1.0f : 1.0f;
		const float d1 = clip[0][3] + sign * clip[0][plane / 2];
		const float d2 = clip[1][3] + sign * clip[1][plane / 2];
		if ( d1 < 0.0f && d2 < 0.0f ) {
			return;
		}
		if ( d1 < 0.0f ) {
			first = Max( first, d1 / ( d1 - d2 ) );
		} else if ( d2 < 0.0f ) {
			last = Min( last, d1 / ( d1 - d2 ) );
		}
	}
	if ( first >= last ) {
		return;
	}

	if ( first > 0.0f ) {
		start = (unsigned int)rb->vertexes.size();
		rb->vertexes.push_back( a );
		rb->vertexes.back().xyz = a.xyz + first * ( b.xyz - a.xyz );
	}
	if ( last < 1.0f ) {
		end = (unsigned int)rb->vertexes.size();
		rb->vertexes.push_back( b );
		rb->vertexes.back().xyz = a.xyz + last * ( b.xyz - a.xyz );
	}
	rb->indexes.push_back( start );
	rb->indexes.push_back( end );
}

/*
================
RB_AddDebugGeometry

Indexes are for points, and make lines or triangles
================
*/
static void RB_AddDebugGeometry( const std::vector<idDrawVert> &points, const std::vector<unsigned int> &indexes, bool lines ) {
	if ( indexes.empty() || dd.modelView.empty() ) {
		return;
	}
	const int stateBits = backEnd.glState.glStateBits;

	drawCall_t draw;
	drawParms_t parms;
	RB_InitParms( parms );
	parms.vertexColor = VERTEXCOLOR_MODULATE;

	matrix_t projection = dd.projection.back();
	if ( dd.closer ) {
		// graphics cards only have an offset for triangles. This is the same as moving everything 0.2% closer
		projection[14] *= 1.002f;
	}
	matrix_t mvp;
	myGlMultMatrix( dd.modelView.back().data(), projection.data(), mvp.data() );
	memcpy( parms.mvp, mvp.data(), sizeof( parms.mvp ) );

	// this must not change what is bound
	const tmu_t tmu = backEnd.glState.tmu[backEnd.glState.currenttmu];
	const GLuint boundImage = rb->boundImage;
	const GLuint boundCubeMap = rb->boundCubeMap;
	const bool textured = dd.textured;
	if ( textured && tmu.textureType == TT_CUBIC ) {
		return;
	}
	rb->boundCubeMap = 0;
	backendImage_t *image = textured ? RB_FindBoundImage() : NULL;
	rb->boundCubeMap = boundCubeMap;
	if ( image == NULL ) {
		image = RB_FindImage( globalImages->whiteImage );
		backEnd.glState.tmu[backEnd.glState.currenttmu] = tmu;
		rb->boundImage = boundImage;
		rb->boundCubeMap = boundCubeMap;
		dd.textured = textured;
		if ( image == NULL ) {
			return;
		}
	}
	draw.images = image->bindings;

	const nvrhi::RasterCullMode cull = backEnd.viewDef != NULL ? RB_CullMode( (cullType_t)backEnd.glState.faceCulling ) : nvrhi::RasterCullMode::None;
	const bool outlines = !lines && ( stateBits & GLS_POLYMODE_LINE ) != 0;
	draw.lines = lines || outlines;
	draw.cull = draw.lines ? nvrhi::RasterCullMode::None : cull;
	draw.depthTest = dd.depthTest;
	draw.stateBits = stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS | GLS_COLORMASK | GLS_ALPHAMASK
									| GLS_DEPTHMASK | GLS_DEPTHFUNC_EQUAL | GLS_DEPTHFUNC_ALWAYS );
	draw.viewport = dd.viewport;
	draw.viewport.minZ = dd.depthRange[0];
	draw.viewport.maxZ = dd.depthRange[1];
	draw.scissor = dd.scissorTest ? dd.scissor : nvrhi::Rect( rb->target->picture->getDesc().width, rb->target->picture->getDesc().height );
	if ( draw.scissor.minX >= draw.scissor.maxX || draw.scissor.minY >= draw.scissor.maxY ) {
		return;
	}

	const unsigned int firstVertex = (unsigned int)rb->vertexes.size();
	const int firstIndex = (int)rb->indexes.size();
	rb->vertexes.insert( rb->vertexes.end(), points.begin(), points.end() );
	if ( outlines ) {
		for ( size_t i = 0; i + 2 < indexes.size(); i += 3 ) {
			if ( !RB_IsFacing( mvp, points[indexes[i]].xyz, points[indexes[i + 1]].xyz, points[indexes[i + 2]].xyz, cull ) ) {
				continue;
			}
			for ( int j = 0; j < 3; j++ ) {
				RB_AddLine( firstVertex + indexes[i + j], firstVertex + indexes[i + ( j + 1 ) % 3], mvp );
			}
		}
	} else if ( lines ) {
		for ( size_t i = 0; i + 1 < indexes.size(); i += 2 ) {
			RB_AddLine( firstVertex + indexes[i], firstVertex + indexes[i + 1], mvp );
		}
	} else {
		for ( const unsigned int index : indexes ) {
			rb->indexes.push_back( firstVertex + index );
		}
	}
	draw.geometry.firstIndex = firstIndex;
	draw.geometry.numIndexes = (int)rb->indexes.size() - firstIndex;
	if ( draw.geometry.numIndexes == 0 ) {
		return;
	}

	if ( dd.nextDraw == rb->drawCalls.size() && dd.nextDraw > 0 ) {
		drawCall_t &last = rb->drawCalls.back();
		if ( last.geometry.firstIndex + last.geometry.numIndexes == firstIndex && last.lines == draw.lines && last.images == draw.images
				&& last.stateBits == draw.stateBits && last.depthTest == draw.depthTest && last.cull == draw.cull
				&& last.viewport == draw.viewport && last.scissor == draw.scissor
				&& memcmp( &rb->parms[last.parms], &parms, sizeof( parms ) ) == 0 ) {
			last.geometry.numIndexes += draw.geometry.numIndexes;
			return;
		}
	}
	RB_AddDrawCall( draw, parms );
	dd.nextDraw = rb->drawCalls.size();
}

/*
================
RB_AddDebugPoint
================
*/
static void RB_AddDebugPoint( float x, float y, float z ) {
	idDrawVert vert;
	vert.Clear();
	vert.xyz.Set( x, y, z );
	vert.st = dd.texCoord;
	for ( int i = 0; i < 4; i++ ) {
		vert.color[i] = idMath::FtoiFast( idMath::ClampFloat( 0.0f, 1.0f, dd.color[i] ) * 255.0f );
	}
	dd.points.push_back( vert );
}

/*
===============================================================================

	Replacements for OpenGL's functions. Without a graphics system, or outside of the debug tools, they
	do nothing.

===============================================================================
*/

/*
================
GL_Begin
================
*/
static void APIENTRY GL_Begin( GLenum primitive ) {
	dd.primitive = primitive;
	dd.points.clear();
}

/*
================
GL_End
================
*/
static void APIENTRY GL_End() {
	const unsigned int num = (unsigned int)dd.points.size();
	std::vector<unsigned int> indexes;
	bool lines = false;

	if ( rb == NULL || dd.modelView.empty() ) {
		dd.points.clear();
		return;
	}
	switch ( dd.primitive ) {
		case GL_LINES:
			lines = true;
			for ( unsigned int i = 0; i + 1 < num; i += 2 ) {
				indexes.insert( indexes.end(), { i, i + 1 } );
			}
			break;
		case GL_LINE_STRIP:
		case GL_LINE_LOOP:
			lines = true;
			for ( unsigned int i = 0; i + 1 < num; i++ ) {
				indexes.insert( indexes.end(), { i, i + 1 } );
			}
			if ( dd.primitive == GL_LINE_LOOP && num > 2 ) {
				indexes.insert( indexes.end(), { num - 1, 0 } );
			}
			break;
		case GL_TRIANGLES:
			for ( unsigned int i = 0; i + 2 < num; i += 3 ) {
				indexes.insert( indexes.end(), { i, i + 1, i + 2 } );
			}
			break;
		case GL_QUADS:
			for ( unsigned int i = 0; i + 3 < num; i += 4 ) {
				indexes.insert( indexes.end(), { i, i + 1, i + 2, i, i + 2, i + 3 } );
			}
			break;
		case GL_POLYGON:
			if ( backEnd.glState.glStateBits & GLS_POLYMODE_LINE ) {
				// only around it, not between its triangles
				lines = true;
				for ( unsigned int i = 0; i < num; i++ ) {
					indexes.insert( indexes.end(), { i, ( i + 1 ) % num } );
				}
				break;
			}
			for ( unsigned int i = 1; i + 1 < num; i++ ) {
				indexes.insert( indexes.end(), { 0, i, i + 1 } );
			}
			break;
	}
	RB_AddDebugGeometry( dd.points, indexes, lines );
	dd.points.clear();
}

/*
================
GL_Vertex3f
================
*/
static void APIENTRY GL_Vertex3f( GLfloat x, GLfloat y, GLfloat z ) {
	RB_AddDebugPoint( x, y, z );
}

/*
================
GL_Vertex3fv
================
*/
static void APIENTRY GL_Vertex3fv( const GLfloat *v ) {
	RB_AddDebugPoint( v[0], v[1], v[2] );
}

/*
================
GL_Vertex2f
================
*/
static void APIENTRY GL_Vertex2f( GLfloat x, GLfloat y ) {
	RB_AddDebugPoint( x, y, 0.0f );
}

/*
================
GL_TexCoord2f
================
*/
static void APIENTRY GL_TexCoord2f( GLfloat s, GLfloat t ) {
	dd.texCoord.Set( s, t );
}

/*
================
GL_TexCoord2fv
================
*/
static void APIENTRY GL_TexCoord2fv( const GLfloat *st ) {
	dd.texCoord.Set( st[0], st[1] );
}

/*
================
GL_Color3f
================
*/
static void APIENTRY GL_Color3f( GLfloat r, GLfloat g, GLfloat b ) {
	dd.color.Set( r, g, b, 1.0f );
}

/*
================
GL_Color3fv
================
*/
static void APIENTRY GL_Color3fv( const GLfloat *color ) {
	dd.color.Set( color[0], color[1], color[2], 1.0f );
}

/*
================
GL_Color4f
================
*/
static void APIENTRY GL_Color4f( GLfloat r, GLfloat g, GLfloat b, GLfloat a ) {
	dd.color.Set( r, g, b, a );
}

/*
================
GL_Color4fv
================
*/
static void APIENTRY GL_Color4fv( const GLfloat *color ) {
	dd.color.Set( color[0], color[1], color[2], color[3] );
}

/*
================
GL_Color4ubv
================
*/
static void APIENTRY GL_Color4ubv( const GLubyte *color ) {
	dd.color.Set( color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, color[3] / 255.0f );
}

/*
================
GL_SetCapability
================
*/
static void GL_SetCapability( GLenum capability, bool enable ) {
	switch ( capability ) {
		case GL_DEPTH_TEST:
			dd.depthTest = enable;
			break;
		case GL_SCISSOR_TEST:
			dd.scissorTest = enable;
			break;
		case GL_TEXTURE_2D:
			dd.textured = enable;
			break;
		case GL_POLYGON_OFFSET_LINE:
		case GL_POLYGON_OFFSET_FILL:
			dd.closer = enable;
			break;
	}
}

/*
================
GL_Enable
================
*/
static void APIENTRY GL_Enable( GLenum capability ) {
	GL_SetCapability( capability, true );
}

/*
================
GL_Disable
================
*/
static void APIENTRY GL_Disable( GLenum capability ) {
	GL_SetCapability( capability, false );
}

/*
================
GL_MatrixMode
================
*/
static void APIENTRY GL_MatrixMode( GLenum mode ) {
	dd.projectionMode = mode == GL_PROJECTION;
}

/*
================
GL_LoadMatrixf
================
*/
static void APIENTRY GL_LoadMatrixf( const GLfloat *matrix ) {
	if ( !dd.modelView.empty() ) {
		memcpy( CurrentMatrix().data(), matrix, sizeof( matrix_t ) );
	}
}

/*
================
GL_LoadIdentity
================
*/
static void APIENTRY GL_LoadIdentity() {
	GL_LoadMatrixf( mat4_identity.ToFloatPtr() );
}

/*
================
GL_PushMatrix
================
*/
static void APIENTRY GL_PushMatrix() {
	if ( !dd.modelView.empty() ) {
		std::vector<matrix_t> &matrixes = dd.projectionMode ? dd.projection : dd.modelView;
		const matrix_t top = matrixes.back();
		matrixes.push_back( top );
	}
}

/*
================
GL_PopMatrix
================
*/
static void APIENTRY GL_PopMatrix() {
	std::vector<matrix_t> &matrixes = dd.projectionMode ? dd.projection : dd.modelView;
	if ( matrixes.size() > 1 ) {
		matrixes.pop_back();
	}
}

/*
================
GL_Ortho
================
*/
static void APIENTRY GL_Ortho( GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar ) {
	if ( dd.modelView.empty() ) {
		return;
	}
	matrix_t ortho = {};
	ortho[0] = (float)( 2.0 / ( right - left ) );
	ortho[5] = (float)( 2.0 / ( top - bottom ) );
	ortho[10] = (float)( -2.0 / ( zFar - zNear ) );
	ortho[12] = (float)( -( right + left ) / ( right - left ) );
	ortho[13] = (float)( -( top + bottom ) / ( top - bottom ) );
	ortho[14] = (float)( -( zFar + zNear ) / ( zFar - zNear ) );
	ortho[15] = 1.0f;
	const matrix_t old = CurrentMatrix();
	myGlMultMatrix( ortho.data(), old.data(), CurrentMatrix().data() );
}

/*
================
GL_DepthRange
================
*/
static void APIENTRY GL_DepthRange( GLclampd zNear, GLclampd zFar ) {
	dd.depthRange[0] = (float)zNear;
	dd.depthRange[1] = (float)zFar;
}

/*
================
GL_Viewport
================
*/
static void APIENTRY GL_Viewport( GLint x, GLint y, GLsizei width, GLsizei height ) {
	if ( rb != NULL && rb->target->picture ) {
		const float top = (float)rb->target->picture->getDesc().height - y - height;
		dd.viewport = nvrhi::Viewport( (float)x, (float)( x + width ), top, top + height, 0.0f, 1.0f );
	}
}

/*
================
GL_Scissor
================
*/
static void APIENTRY GL_Scissor( GLint x, GLint y, GLsizei width, GLsizei height ) {
	if ( rb != NULL && rb->target->picture ) {
		dd.scissor = RB_Rectangle( x, y, width, height );
	}
}

/*
================
GL_VertexPointer
================
*/
static void APIENTRY GL_VertexPointer( GLint size, GLenum type, GLsizei stride, const GLvoid *data ) {
	dd.vertexes.data = (const byte *)data;
	dd.vertexes.size = size;
	dd.vertexes.stride = stride;
}

/*
================
GL_TexCoordPointer
================
*/
static void APIENTRY GL_TexCoordPointer( GLint size, GLenum type, GLsizei stride, const GLvoid *data ) {
	dd.texCoords.data = (const byte *)data;
	dd.texCoords.size = size;
	dd.texCoords.stride = stride;
}

/*
================
GL_DrawElements

Only triangles
================
*/
static void APIENTRY GL_DrawElements( GLenum mode, GLsizei count, GLenum type, const GLvoid *data ) {
	const glIndex_t *source = (const glIndex_t *)data;
	if ( rb == NULL || dd.modelView.empty() || mode != GL_TRIANGLES || source == NULL || dd.vertexes.data == NULL || dd.vertexes.size < 3 ) {
		return;
	}

	int numVerts = 0;
	for ( int i = 0; i < count; i++ ) {
		numVerts = Max( numVerts, (int)source[i] + 1 );
	}
	const std::vector<unsigned int> indexes( source, source + count );
	dd.points.clear();
	for ( int i = 0; i < numVerts; i++ ) {
		if ( dd.textured && dd.texCoords.data != NULL ) {
			GL_TexCoord2fv( (const float *)( dd.texCoords.data + i * dd.texCoords.stride ) );
		}
		GL_Vertex3fv( (const float *)( dd.vertexes.data + i * dd.vertexes.stride ) );
	}
	RB_AddDebugGeometry( dd.points, indexes, false );
	dd.points.clear();
}

/*
================
GL_RasterPos2f

Only for the lower left corner of the picture and close to it
================
*/
static void APIENTRY GL_RasterPos2f( GLfloat x, GLfloat y ) {
	if ( rb == NULL || dd.modelView.empty() ) {
		return;
	}
	matrix_t mvp;
	myGlMultMatrix( dd.modelView.back().data(), dd.projection.back().data(), mvp.data() );
	const float clipX = x * mvp[0] + y * mvp[4] + mvp[12];
	const float clipY = x * mvp[1] + y * mvp[5] + mvp[13];
	dd.rasterPos[0] = (int)( ( clipX * 0.5f + 0.5f ) * rb->target->picture->getDesc().width );
	dd.rasterPos[1] = (int)( ( clipY * 0.5f + 0.5f ) * rb->target->picture->getDesc().height );
}

/*
================
GL_DrawPixels
================
*/
static void APIENTRY GL_DrawPixels( GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid *pixels ) {
	if ( rb == NULL || dd.modelView.empty() || format != GL_RGBA || type != GL_UNSIGNED_BYTE ) {
		return;
	}
	if ( rb->pixelsImage == 0 ) {
		qglGenTextures( 1, &rb->pixelsImage );
	}
	const debugDraw_t old = dd;

	RB_UnbindImages();
	qglBindTexture( GL_TEXTURE_2D, rb->pixelsImage );
	qglTexImage2D( GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, format, type, pixels );
	qglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
	qglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );

	const float pictureWidth = (float)rb->target->picture->getDesc().width;
	const float pictureHeight = (float)rb->target->picture->getDesc().height;
	const int oldCulling = backEnd.glState.faceCulling;
	backEnd.glState.faceCulling = CT_TWO_SIDED;
	dd.textured = true;
	dd.scissorTest = false;
	dd.projectionMode = false;
	GL_LoadIdentity();
	dd.projectionMode = true;
	GL_LoadIdentity();
	GL_Ortho( 0.0, pictureWidth, 0.0, pictureHeight, -1.0, 1.0 );
	GL_Viewport( 0, 0, (int)pictureWidth, (int)pictureHeight );

	const float x1 = (float)dd.rasterPos[0], x2 = x1 + width;
	const float y1 = (float)dd.rasterPos[1], y2 = y1 + height;
	GL_Begin( GL_QUADS );
	GL_TexCoord2f( 0.0f, 0.0f );
	GL_Vertex2f( x1, y1 );
	GL_TexCoord2f( 1.0f, 0.0f );
	GL_Vertex2f( x2, y1 );
	GL_TexCoord2f( 1.0f, 1.0f );
	GL_Vertex2f( x2, y2 );
	GL_TexCoord2f( 0.0f, 1.0f );
	GL_Vertex2f( x1, y2 );
	GL_End();

	const size_t nextDraw = dd.nextDraw;
	dd = old;
	dd.nextDraw = nextDraw;
	backEnd.glState.faceCulling = oldCulling;
	RB_UnbindImages();
}

static const struct {
	const char *	name;
	void *			function;
} glFunctions[] = {
	{ "glBegin", (void *)GL_Begin },
	{ "glEnd", (void *)GL_End },
	{ "glVertex3f", (void *)GL_Vertex3f },
	{ "glVertex3fv", (void *)GL_Vertex3fv },
	{ "glVertex2f", (void *)GL_Vertex2f },
	{ "glTexCoord2f", (void *)GL_TexCoord2f },
	{ "glTexCoord2fv", (void *)GL_TexCoord2fv },
	{ "glColor3f", (void *)GL_Color3f },
	{ "glColor3fv", (void *)GL_Color3fv },
	{ "glColor4f", (void *)GL_Color4f },
	{ "glColor4fv", (void *)GL_Color4fv },
	{ "glColor4ubv", (void *)GL_Color4ubv },
	{ "glEnable", (void *)GL_Enable },
	{ "glDisable", (void *)GL_Disable },
	{ "glMatrixMode", (void *)GL_MatrixMode },
	{ "glLoadMatrixf", (void *)GL_LoadMatrixf },
	{ "glLoadIdentity", (void *)GL_LoadIdentity },
	{ "glPushMatrix", (void *)GL_PushMatrix },
	{ "glPopMatrix", (void *)GL_PopMatrix },
	{ "glOrtho", (void *)GL_Ortho },
	{ "glDepthRange", (void *)GL_DepthRange },
	{ "glViewport", (void *)GL_Viewport },
	{ "glScissor", (void *)GL_Scissor },
	{ "glVertexPointer", (void *)GL_VertexPointer },
	{ "glTexCoordPointer", (void *)GL_TexCoordPointer },
	{ "glDrawElements", (void *)GL_DrawElements },
	{ "glRasterPos2f", (void *)GL_RasterPos2f },
	{ "glDrawPixels", (void *)GL_DrawPixels },
};

/*
================
RB_GetDebugFunction
================
*/
void *RB_GetDebugFunction( const char *name ) {
	for ( const auto &function : glFunctions ) {
		if ( strcmp( function.name, name ) == 0 ) {
			return function.function;
		}
	}
	return NULL;
}

/*
===============================================================================

	Running the tools

===============================================================================
*/

/*
================
RB_ShowDepth

r_showDepth. Black is close, white is 3000 units away or more
================
*/
static void RB_ShowDepth() {
	const unsigned int indexes[6] = { 0, 1, 2, 0, 2, 3 };
	drawCall_t draw;
	drawParms_t parms;

	RB_InitParms( parms );
	RB_SetDepthParms( parms );
	draw.shader = SHADER_SHOW_DEPTH;
	draw.images = RB_CopyDepth( NULL );
	draw.viewport = RB_ViewViewport();
	draw.scissor = RB_ViewScissor( backEnd.viewDef->scissor );
	draw.geometry.firstVertex = (int)rb->vertexes.size();
	draw.geometry.firstIndex = (int)rb->indexes.size();
	draw.geometry.numIndexes = 6;
	for ( int i = 0; i < 4; i++ ) {
		idDrawVert vert;
		vert.Clear();
		vert.xyz.Set( i == 0 || i == 3 ? -1.0f : 1.0f, i < 2 ? -1.0f : 1.0f, 0.0f );
		rb->vertexes.push_back( vert );
	}
	rb->indexes.insert( rb->indexes.end(), indexes, indexes + 6 );
	RB_AddDrawCall( draw, parms );
}

/*
================
RB_DrawDebugTools
================
*/
void RB_DrawDebugTools( const viewDef_t *viewDef ) {
	if ( !viewDef->viewEntitys ) {
		return;
	}
	if ( r_showDepth.GetBool() ) {
		RB_ShowDepth();
	}
	RB_ResetDebugDrawing( viewDef->worldSpace.modelViewMatrix, viewDef->projectionMatrix );
	dd.viewport = RB_ViewViewport();
	dd.depthTest = true;
	RB_RenderDebugTools( viewDef->drawSurfs, viewDef->numDrawSurfs );
	dd = debugDraw_t();
}

/*
================
RB_DrawAllImages

r_showImages
================
*/
void RB_DrawAllImages() {
	if ( r_showImages.GetInteger() == 0 || !rb->target->picture ) {
		return;
	}
	RB_ResetDebugDrawing( mat4_identity.ToFloatPtr(), mat4_identity.ToFloatPtr() );
	RB_ShowImages();
	dd = debugDraw_t();
}
