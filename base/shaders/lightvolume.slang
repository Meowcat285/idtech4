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
	Fog, and lights that blend their images with what is behind them. Both draw the surfaces inside of the light
	again.
*/

module lightvolume;

import common;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				projectedMap : register( t0, space1 );
[[vk::binding( 1, 1 )]]
Texture2D<float4>				falloffMap : register( t1, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					projectedSampler : register( s0, space1 );
[[vk::binding( 129, 1 )]]
SamplerState					falloffSampler : register( s1, space1 );

struct interpolated_t {
	float4						position : SV_Position;
	float3						projected : TEXCOORD0;		// S, T and Q
	float2						falloff : TEXCOORD1;
	nointerpolation float4		color : COLOR;
};

[shader( "vertex" )]
interpolated_t LightVolumeVertex( vertex_t input ) {
	let parms = draws[input.draw];
	let position = float4( input.position, 1.0 );
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.projected = float3( dot( position, parms.texMatrixS ), dot( position, parms.texMatrixT ), dot( position, parms.modelMatrix[0] ) );
	output.falloff = float2( dot( position, parms.modelMatrix[1] ), dot( position, parms.modelMatrix[2] ) );
	output.color = float4( LinearColor( parms.color.rgb ), saturate( parms.color.a ) );
	return output;
}

[shader( "fragment" )]
float4 LightVolumePixel( interpolated_t input ) : SV_Target {
	return projectedMap.Sample( projectedSampler, input.projected.xy / input.projected.z )
			* falloffMap.Sample( falloffSampler, input.falloff ) * input.color;
}
