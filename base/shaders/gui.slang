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
	Everything that is drawn in 2D: images, text, videos and the settings menu.
*/

module gui;

// the same as drawParms_t in RenderBackend_NVRHI.cpp
struct drawParms_t {
	float4x4					mvp;				// for row vectors, with OpenGL's range of depths
	float4						texMatrixS;
	float4						texMatrixT;
	float4						color;
	uint						vertexColor;
	uint						alphaTest;
	uint						opaque;				// writes an alpha of 1
	uint						unused;
};

static const uint VERTEXCOLOR_IGNORE = 0;
static const uint VERTEXCOLOR_MODULATE = 1;
static const uint VERTEXCOLOR_INVERSE_MODULATE = 2;

static const uint ALPHATEST_NONE = 0;
static const uint ALPHATEST_EQ_255 = 1;
static const uint ALPHATEST_LT_128 = 2;
static const uint ALPHATEST_GE_128 = 3;

[[vk::binding( 0, 0 )]]
StructuredBuffer<drawParms_t>	draws : register( t0, space0 );
[[vk::binding( 0, 1 )]]
Texture2D<float4>				image : register( t0, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					imageSampler : register( s0, space1 );

struct vertex_t {
	float3						position : POSITION;
	float2						texCoord : TEXCOORD;
	float4						color : COLOR;
	uint						draw : DRAW;		// the same for all vertexes of a draw call
};

struct interpolated_t {
	float4						position : SV_Position;
	float2						texCoord : TEXCOORD;
	float4						color : COLOR;
	nointerpolation uint		draw : DRAW;
};

[shader( "vertex" )]
interpolated_t GuiVertex( vertex_t input ) {
	let parms = draws[input.draw];
	let texCoord = float4( input.texCoord, 0.0, 1.0 );
	interpolated_t output;

	output.position = mul( float4( input.position, 1.0 ), parms.mvp );
	output.position.z = ( output.position.z + output.position.w ) * 0.5;
	output.texCoord = float2( dot( texCoord, parms.texMatrixS ), dot( texCoord, parms.texMatrixT ) );
	output.color = parms.color;
	if ( parms.vertexColor == VERTEXCOLOR_MODULATE ) {
		output.color *= input.color;
	} else if ( parms.vertexColor == VERTEXCOLOR_INVERSE_MODULATE ) {
		output.color *= float4( 1.0 - input.color.rgb, input.color.a );
	}
	output.draw = input.draw;
	return output;
}

[shader( "fragment" )]
float4 GuiPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	var color = image.Sample( imageSampler, input.texCoord ) * saturate( input.color );

	if ( ( parms.alphaTest == ALPHATEST_EQ_255 && color.a < 1.0 )
		|| ( parms.alphaTest == ALPHATEST_LT_128 && color.a >= 0.5 )
		|| ( parms.alphaTest == ALPHATEST_GE_128 && color.a < 0.5 ) ) {
		discard;
	}
	if ( parms.opaque != 0 ) {
		color.a = 1.0;
	}
	return color;
}
