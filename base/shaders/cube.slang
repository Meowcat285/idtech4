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
	One stage of a material with a cube map: skies and reflections.
*/

module cube;

import common;

[[vk::binding( 0, 1 )]]
TextureCube<float4>				cubeMap : register( t0, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					cubeSampler : register( s0, space1 );
[[vk::binding( 1, 1 )]]
Texture2D<float4>				bumpMap : register( t1, space1 );
[[vk::binding( 129, 1 )]]
SamplerState					bumpSampler : register( s1, space1 );

struct cubeInterpolated_t {
	float4						position : SV_Position;
	float3						texCoord : TEXCOORD0;
	float4						color : COLOR;
	nointerpolation uint		draw : DRAW;
};

struct reflectInterpolated_t {
	float4						position : SV_Position;
	float2						texCoord : TEXCOORD0;
	float3						toView : TEXCOORD1;		// this and the others are in the world's space
	float3						normal : TEXCOORD2;
	float3						tangent : TEXCOORD3;
	float3						bitangent : TEXCOORD4;
	float4						color : COLOR;
	nointerpolation uint		draw : DRAW;
};

[shader( "vertex" )]
cubeInterpolated_t CubeVertex( vertex_t input ) {
	let parms = draws[input.draw];
	let texCoord = float4( input.normal, 1.0 );
	cubeInterpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.texCoord = float3( dot( texCoord, parms.texMatrixS ), dot( texCoord, parms.texMatrixT ), texCoord.z );
	output.color = saturate( parms.color ) * VertexColor( input.color, parms.vertexColor );
	output.draw = input.draw;
	return output;
}

[shader( "fragment" )]
float4 CubePixel( cubeInterpolated_t input ) : SV_Target {
	let color = cubeMap.Sample( cubeSampler, input.texCoord ) * input.color;

	if ( FailsAlphaTest( color.a, draws[input.draw] ) ) {
		discard;
	}
	return color;
}

float3 ToWorld( float3 direction, drawParms_t parms ) {
	return float3( dot( direction, parms.modelMatrix[0].xyz ), dot( direction, parms.modelMatrix[1].xyz ), dot( direction, parms.modelMatrix[2].xyz ) );
}

[shader( "vertex" )]
reflectInterpolated_t ReflectVertex( vertex_t input ) {
	let parms = draws[input.draw];
	reflectInterpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.texCoord = input.texCoord;
	output.toView = ToWorld( parms.viewOrigin.xyz - input.position, parms );
	output.normal = ToWorld( input.normal, parms );
	output.tangent = ToWorld( input.tangent, parms );
	output.bitangent = ToWorld( input.bitangent, parms );
	output.color = saturate( parms.color ) * VertexColor( input.color, parms.vertexColor );
	output.draw = input.draw;
	return output;
}

float4 Reflection( float3 normal, reflectInterpolated_t input ) {
	let direction = 2.0 * dot( normal, input.toView ) * normal - input.toView;
	let color = cubeMap.Sample( cubeSampler, direction ) * input.color;

	if ( FailsAlphaTest( color.a, draws[input.draw] ) ) {
		discard;
	}
	return color;
}

[shader( "fragment" )]
float4 ReflectPixel( reflectInterpolated_t input ) : SV_Target {
	return Reflection( normalize( input.normal ), input );
}

[shader( "fragment" )]
float4 BumpyReflectPixel( reflectInterpolated_t input ) : SV_Target {
	// the X axis is in the alpha channel
	let bump = bumpMap.Sample( bumpSampler, input.texCoord ).agb * 2.0 - 1.0;

	return Reflection( normalize( bump.x * input.tangent + bump.y * input.bitangent + bump.z * input.normal ), input );
}
