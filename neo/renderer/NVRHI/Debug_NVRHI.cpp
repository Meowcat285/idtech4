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
#include "DebugDraw.h"

/*
===============================================================================

	Debug drawing

	The functions in DebugDraw.h, which tr_rendertools.cpp uses. What is drawn in a row with the same state
	becomes one draw call.

===============================================================================
*/

typedef std::array<float, 16> matrix_t;

static struct debugDraw_t {
	std::vector<matrix_t>		modelView;
	std::vector<matrix_t>		projection;
	bool						projectionMode = false;

	int							stateBits = GLS_DEFAULT;
	cullType_t					cullType = CT_FRONT_SIDED;
	bool						depthTest = false;
	bool						scissorTest = false;
	bool						textured = false;
	bool						closer = false;
	float						depthRange[2] = {};
	nvrhi::Viewport				viewport;
	nvrhi::Rect					scissor;

	idVec4						color = idVec4( 1.0f, 1.0f, 1.0f, 1.0f );
	idVec2						texCoord = idVec2( 0.0f, 0.0f );

	debugPrimitive_t			primitive = DD_LINES;	// of the current DD_Begin
	std::vector<idDrawVert>		points;				// since DD_Begin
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
	dd.scissorTest = r_useScissor.GetBool();
	dd.scissor = nvrhi::Rect( rb->target->picture->getDesc().width, rb->target->picture->getDesc().height );
	dd.viewport = nvrhi::Viewport( (float)rb->target->picture->getDesc().width, (float)rb->target->picture->getDesc().height );

	rb->boundImage = 0;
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
	const int stateBits = dd.stateBits;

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
	const int boundImage = rb->boundImage;
	backendImage_t *image = dd.textured ? RB_FindBoundImage() : NULL;
	if ( image != NULL && image->isCube ) {
		return;
	}
	if ( image == NULL ) {
		image = RB_FindImage( globalImages->whiteImage );
		rb->boundImage = boundImage;
		if ( image == NULL ) {
			return;
		}
	}
	draw.images = RB_GetImageBindings( *image );

	const nvrhi::RasterCullMode cull = backEnd.viewDef != NULL ? RB_CullMode( dd.cullType ) : nvrhi::RasterCullMode::None;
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
===============================================================================

	See DebugDraw.h

===============================================================================
*/

/*
================
DD_Begin
================
*/
void DD_Begin( debugPrimitive_t primitive ) {
	dd.primitive = primitive;
	dd.points.clear();
}

/*
================
DD_End
================
*/
void DD_End() {
	const unsigned int num = (unsigned int)dd.points.size();
	std::vector<unsigned int> indexes;
	bool lines = false;

	if ( dd.modelView.empty() ) {
		dd.points.clear();
		return;
	}
	switch ( dd.primitive ) {
		case DD_LINES:
			lines = true;
			for ( unsigned int i = 0; i + 1 < num; i += 2 ) {
				indexes.insert( indexes.end(), { i, i + 1 } );
			}
			break;
		case DD_LINE_LOOP:
			lines = true;
			for ( unsigned int i = 0; i + 1 < num; i++ ) {
				indexes.insert( indexes.end(), { i, i + 1 } );
			}
			if ( num > 2 ) {
				indexes.insert( indexes.end(), { num - 1, 0 } );
			}
			break;
		case DD_TRIANGLES:
			for ( unsigned int i = 0; i + 2 < num; i += 3 ) {
				indexes.insert( indexes.end(), { i, i + 1, i + 2 } );
			}
			break;
		case DD_QUADS:
			for ( unsigned int i = 0; i + 3 < num; i += 4 ) {
				indexes.insert( indexes.end(), { i, i + 1, i + 2, i, i + 2, i + 3 } );
			}
			break;
		case DD_POLYGON:
			if ( dd.stateBits & GLS_POLYMODE_LINE ) {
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
DD_Vertex
================
*/
void DD_Vertex( float x, float y, float z ) {
	if ( dd.modelView.empty() ) {
		return;
	}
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
================
DD_Vertex
================
*/
void DD_Vertex( const float *xyz ) {
	DD_Vertex( xyz[0], xyz[1], xyz[2] );
}

/*
================
DD_TexCoord
================
*/
void DD_TexCoord( float s, float t ) {
	dd.texCoord.Set( s, t );
}

/*
================
DD_TexCoord
================
*/
void DD_TexCoord( const float *st ) {
	dd.texCoord.Set( st[0], st[1] );
}

/*
================
DD_Color
================
*/
void DD_Color( float r, float g, float b, float a ) {
	dd.color.Set( r, g, b, a );
}

/*
================
DD_Color
================
*/
void DD_Color( const idVec4 &color ) {
	dd.color = color;
}

/*
================
DD_ColorBytes
================
*/
void DD_ColorBytes( const byte *color ) {
	dd.color.Set( color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, color[3] / 255.0f );
}

/*
================
DD_DrawTriangles
================
*/
void DD_DrawTriangles( const idDrawVert *verts, int numIndexes, const glIndex_t *indexes ) {
	int numVerts = 0;
	for ( int i = 0; i < numIndexes; i++ ) {
		numVerts = Max( numVerts, (int)indexes[i] + 1 );
	}
	dd.points.clear();
	for ( int i = 0; i < numVerts; i++ ) {
		DD_TexCoord( verts[i].st.ToFloatPtr() );
		DD_Vertex( verts[i].xyz.ToFloatPtr() );
	}
	RB_AddDebugGeometry( dd.points, std::vector<unsigned int>( indexes, indexes + numIndexes ), false );
	dd.points.clear();
}

/*
================
DD_DrawPicture
================
*/
void DD_DrawPicture( int x, int y, int width, int height, const byte *pixels ) {
	if ( dd.modelView.empty() ) {
		return;
	}
	if ( rb->pixelsImage == 0 ) {
		rb->pixelsImage = renderBackend.CreateImage();
	}
	imageSampler_t sampler;
	sampler.linearMin = sampler.linearMag = false;
	renderBackend.SetImageLevel( rb->pixelsImage, -1, 0, FMT_RGB8, width, height, pixels, width * height * 4 );
	renderBackend.SetImageSampler( rb->pixelsImage, sampler );

	const debugDraw_t old = dd;
	const int oldImage = rb->boundImage;
	const float pictureWidth = (float)rb->target->picture->getDesc().width;
	const float pictureHeight = (float)rb->target->picture->getDesc().height;
	rb->boundImage = rb->pixelsImage;
	dd.stateBits = GLS_DEPTHFUNC_ALWAYS;
	dd.cullType = CT_TWO_SIDED;
	dd.depthTest = false;
	dd.textured = true;
	dd.scissorTest = false;
	dd.closer = false;
	dd.viewport = nvrhi::Viewport( pictureWidth, pictureHeight );
	DD_Color( 1.0f, 1.0f, 1.0f );
	DD_SetMatrix( DD_MODELVIEW );
	DD_LoadIdentity();
	DD_SetMatrix( DD_PROJECTION );
	DD_LoadIdentity();
	DD_Ortho( 0.0f, pictureWidth, 0.0f, pictureHeight, -1.0f, 1.0f );

	DD_Begin( DD_QUADS );
	DD_TexCoord( 0.0f, 0.0f );
	DD_Vertex( x, y );
	DD_TexCoord( 1.0f, 0.0f );
	DD_Vertex( x + width, y );
	DD_TexCoord( 1.0f, 1.0f );
	DD_Vertex( x + width, y + height );
	DD_TexCoord( 0.0f, 1.0f );
	DD_Vertex( x, y + height );
	DD_End();

	const size_t nextDraw = dd.nextDraw;
	dd = old;
	dd.nextDraw = nextDraw;
	rb->boundImage = oldImage;
}

/*
================
DD_State
================
*/
void DD_State( int stateBits ) {
	dd.stateBits = stateBits;
}

/*
================
DD_Cull
================
*/
void DD_Cull( cullType_t cullType ) {
	dd.cullType = cullType;
}

/*
================
DD_SetDepthTest
================
*/
void DD_SetDepthTest( bool enable ) {
	dd.depthTest = enable;
}

/*
================
DD_SetScissorTest
================
*/
void DD_SetScissorTest( bool enable ) {
	dd.scissorTest = enable;
}

/*
================
DD_SetTextured
================
*/
void DD_SetTextured( bool enable ) {
	dd.textured = enable;
}

/*
================
DD_SetCloser
================
*/
void DD_SetCloser( bool enable ) {
	dd.closer = enable;
}

/*
================
DD_DepthRange
================
*/
void DD_DepthRange( float zNear, float zFar ) {
	dd.depthRange[0] = zNear;
	dd.depthRange[1] = zFar;
}

/*
================
DD_Scissor
================
*/
void DD_Scissor( int x, int y, int width, int height ) {
	if ( !dd.modelView.empty() ) {
		dd.scissor = RB_Rectangle( x, y, width, height );
	}
}

/*
================
DD_SetMatrix
================
*/
void DD_SetMatrix( debugMatrix_t matrix ) {
	dd.projectionMode = matrix == DD_PROJECTION;
}

/*
================
DD_LoadMatrix
================
*/
void DD_LoadMatrix( const float *matrix ) {
	if ( !dd.modelView.empty() ) {
		memcpy( CurrentMatrix().data(), matrix, sizeof( matrix_t ) );
	}
}

/*
================
DD_LoadIdentity
================
*/
void DD_LoadIdentity() {
	DD_LoadMatrix( mat4_identity.ToFloatPtr() );
}

/*
================
DD_PushMatrix
================
*/
void DD_PushMatrix() {
	if ( !dd.modelView.empty() ) {
		std::vector<matrix_t> &matrixes = dd.projectionMode ? dd.projection : dd.modelView;
		const matrix_t top = matrixes.back();
		matrixes.push_back( top );
	}
}

/*
================
DD_PopMatrix
================
*/
void DD_PopMatrix() {
	std::vector<matrix_t> &matrixes = dd.projectionMode ? dd.projection : dd.modelView;
	if ( matrixes.size() > 1 ) {
		matrixes.pop_back();
	}
}

/*
================
DD_Ortho
================
*/
void DD_Ortho( float left, float right, float bottom, float top, float zNear, float zFar ) {
	if ( dd.modelView.empty() ) {
		return;
	}
	matrix_t ortho = {};
	ortho[0] = 2.0f / ( right - left );
	ortho[5] = 2.0f / ( top - bottom );
	ortho[10] = -2.0f / ( zFar - zNear );
	ortho[12] = -( right + left ) / ( right - left );
	ortho[13] = -( top + bottom ) / ( top - bottom );
	ortho[14] = -( zFar + zNear ) / ( zFar - zNear );
	ortho[15] = 1.0f;
	const matrix_t old = CurrentMatrix();
	myGlMultMatrix( ortho.data(), old.data(), CurrentMatrix().data() );
}

/*
===============================================================================

	Running the tools

===============================================================================
*/

/*
================
RB_ShowDepth

r_showDepth and the view mode for it. Black is close, white is 3000 units away or more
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
	if ( r_showDepth.GetBool() || viewDef->renderView.viewMode == VIEWMODE_DEPTH ) {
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
