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
	What the engine's shaders share. The structures have to match RenderBackend_local.h.
*/

module common;

// one draw call, except for lights
public struct drawParms_t {
	public float4x4				mvp;				// for row vectors, with OpenGL's range of depths
	public float4				texMatrixS;
	public float4				texMatrixT;
	public float4				color;
	public float4				modelMatrix[3];		// from the model's space to the world's, one row for each axis
	public float4				viewOrigin;			// in the model's space
	public float4				clipPlane;			// in the model's space. What is behind it isn't drawn
	public uint					vertexColor;
	public uint					alphaTest;
	public uint					texGen;
	public uint					opaque;				// writes an alpha of 1
	public float				alphaReference;		// for ALPHATEST_GREATER
	public float				gammaExponent;		// for the whole picture
	public float				brightness;
	public uint					linearColor;		// color and the vertexes' colors are for a picture with linear colors
	public uint					firstProbe;			// see probe.slang
	public uint					numProbes;
	public uint					light;				// only for soft shadows
	public uint					unused;
};

public static const uint VERTEXCOLOR_IGNORE = 0;
public static const uint VERTEXCOLOR_MODULATE = 1;
public static const uint VERTEXCOLOR_INVERSE_MODULATE = 2;

public static const uint ALPHATEST_NONE = 0;
public static const uint ALPHATEST_EQ_255 = 1;
public static const uint ALPHATEST_LT_128 = 2;
public static const uint ALPHATEST_GE_128 = 3;
public static const uint ALPHATEST_GREATER = 4;

public static const uint TEXGEN_EXPLICIT = 0;
public static const uint TEXGEN_NORMAL = 1;			// for cube maps
public static const uint TEXGEN_SCREEN = 2;

// one light that shines on one surface
public struct interactionParms_t {
	public float4x4				mvp;
	public float4				modelMatrix[3];		// from the model's space to the world's, one row for each axis
	public float4				viewOrigin;			// in the world, and the time
	public float4				bumpMatrix[2];
	public float4				diffuseMatrix[2];
	public float4				specularMatrix[2];
	public float4				diffuseColor;
	public float4				specularColor;
	public uint					vertexColor;
	public uint					light;				// see light.slang. With clustered lighting, the number of the grid
	public uint					hasOwnDepth;		// a weapon, which isn't where its depth says
	public uint					flags;
};

// for interactionParms_t.flags
public static const uint LIGHTING_LOCAL = 1;			// gets no shadows from others of its kind
public static const uint LIGHTING_NO_SOFT_SHADOWS = 2;	// it isn't in the depth buffer
// These are only for measuring. See r_lightingTest
public static const uint LIGHTING_TEST_SHIFT = 2;
public static const uint LIGHTING_TEST_MASK = 3;
public static const uint LIGHTING_TEST_SURFACE = 1;		// no lights, only what is done before them
public static const uint LIGHTING_TEST_COUNT = 2;		// how often the surface was calculated
public static const uint LIGHTING_TEST_LIGHTS = 3;		// how many lights were calculated
public static const uint LIGHTING_EARLY_OUT = 16;		// stops before the surface where the light doesn't get to


[[vk::binding( 0, 0 )]]
public StructuredBuffer<drawParms_t>		draws;
[[vk::binding( 1, 0 )]]
public StructuredBuffer<interactionParms_t>	interactions;

// idDrawVert
public struct vertex_t {
	public float3				position : POSITION;
	public float2				texCoord : TEXCOORD;
	public float3				normal : NORMAL;
	public float3				tangent : TANGENT;
	public float3				bitangent : BITANGENT;
	public float4				color : COLOR;
	public uint					draw : DRAW;		// where the parameters are
};

/*
	Every shader has to use this for its position. Only the surfaces that have exactly the same
	depth as before are lit, so all of them have to calculate it in the same way.
*/
public float4 ClipPosition( float3 position, float4x4 mvp ) {
	precise float4 clip = position.x * mvp[0] + position.y * mvp[1] + position.z * mvp[2] + mvp[3];
	precise float4 result = float4( clip.xy, ( clip.z + clip.w ) * 0.5, clip.w );
	return result;
}

// the same as R_LinearColor
public float3 LinearColor( float3 color ) {
	let positive = max( color, float3( 0.0 ) );
	return select( positive <= 0.04045, positive / 12.92, pow( ( positive + 0.055 ) / 1.055, float3( 2.4 ) ) );
}

public float3 ScreenColor( float3 color ) {
	let positive = max( color, float3( 0.0 ) );
	return select( positive <= 0.0031308, positive * 12.92, 1.055 * pow( positive, float3( 1.0 / 2.4 ) ) - 0.055 );
}

public float4 VertexColor( float4 color, uint mode ) {
	if ( mode == VERTEXCOLOR_MODULATE ) {
		return color;
	}
	if ( mode == VERTEXCOLOR_INVERSE_MODULATE ) {
		return float4( 1.0 - color.rgb, color.a );
	}
	return float4( 1.0 );
}

// what the image of a stage is multiplied by
public float4 StageColor( float4 vertexColor, drawParms_t parms ) {
	let color = VertexColor( vertexColor, parms.vertexColor );
	if ( parms.linearColor == 0 ) {
		return saturate( parms.color ) * color;
	}
	// these can be brighter than the screen, but an alpha above 1 would break the blending
	return float4( LinearColor( parms.color.rgb * color.rgb ), saturate( parms.color.a ) * color.a );
}

public bool FailsAlphaTest( float alpha, drawParms_t parms ) {
	switch ( parms.alphaTest ) {
		case ALPHATEST_EQ_255:	return alpha < 1.0;
		case ALPHATEST_LT_128:	return alpha >= 0.5;
		case ALPHATEST_GE_128:	return alpha < 0.5;
		case ALPHATEST_GREATER:	return alpha <= parms.alphaReference;
		default:				return false;
	}
}
