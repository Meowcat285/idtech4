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
	The glow of bright places. Smaller and smaller copies of them are blurred and added up, see RB_DrawBloom.
	The filters are from "Next Generation Post Processing in Call of Duty: Advanced Warfare" by Jorge Jimenez.

	viewOrigin.xy is the size of a pixel of the source, and modelMatrix[0] has the coordinates of its outermost pixels.
*/

module bloom;

import common;
import surface;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				source : register( t0, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					sourceSampler : register( s0, space1 );

float3 Read( float2 texCoord, float2 offset, drawParms_t parms ) {
	let position = clamp( texCoord + offset * parms.viewOrigin.xy, parms.modelMatrix[0].xy, parms.modelMatrix[0].zw );
	// a graphics card can store infinite values, and they would spread over the whole picture
	return clamp( source.SampleLevel( sourceSampler, position, 0.0 ).rgb, 0.0, 60000.0 );
}

// Single bright pixels would flicker when something moves, so they count less than the ones around them
float Calm( float3 color ) {
	return 1.0 / ( 1.0 + max( color.r, max( color.g, color.b ) ) );
}

/*
	Half the size. Five squares of 4 x 4 pixels overlap, and the one in the middle counts as much as the
	others together
*/
float3 Smaller( float2 texCoord, drawParms_t parms, bool calm ) {
	let a = Read( texCoord, float2( -2.0, -2.0 ), parms );
	let b = Read( texCoord, float2( 0.0, -2.0 ), parms );
	let c = Read( texCoord, float2( 2.0, -2.0 ), parms );
	let d = Read( texCoord, float2( -2.0, 0.0 ), parms );
	let e = Read( texCoord, float2( 0.0, 0.0 ), parms );
	let f = Read( texCoord, float2( 2.0, 0.0 ), parms );
	let g = Read( texCoord, float2( -2.0, 2.0 ), parms );
	let h = Read( texCoord, float2( 0.0, 2.0 ), parms );
	let i = Read( texCoord, float2( 2.0, 2.0 ), parms );
	let j = Read( texCoord, float2( -1.0, -1.0 ), parms );
	let k = Read( texCoord, float2( 1.0, -1.0 ), parms );
	let l = Read( texCoord, float2( -1.0, 1.0 ), parms );
	let m = Read( texCoord, float2( 1.0, 1.0 ), parms );

	float3 squares[5] = {
		( j + k + l + m ) * 0.25,
		( a + b + d + e ) * 0.25,
		( b + c + e + f ) * 0.25,
		( d + e + g + h ) * 0.25,
		( e + f + h + i ) * 0.25,
	};
	var sum = float3( 0.0 );
	var weights = 0.0;
	for ( int n = 0; n < 5; n++ ) {
		var weight = n == 0 ? 0.5 : 0.125;
		if ( calm ) {
			weight *= Calm( squares[n] * parms.brightness );
		}
		sum += squares[n] * weight;
		weights += weight;
	}
	return sum / weights;
}

// alphaReference is how bright something has to be to glow
[shader( "fragment" )]
float4 BloomStartPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let color = Smaller( input.texCoord.xy, parms, true ) * parms.brightness;
	let peak = max( color.r, max( color.g, color.b ) );
	return float4( color * ( max( peak - parms.alphaReference, 0.0 ) / max( peak, 0.0001 ) ), 1.0 );
}

[shader( "fragment" )]
float4 BloomSmallerPixel( interpolated_t input ) : SV_Target {
	return float4( Smaller( input.texCoord.xy, draws[input.draw], false ), 1.0 );
}

// brightness is how much of the smaller image replaces the larger one
[shader( "fragment" )]
float4 BloomLargerPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	var sum = float3( 0.0 );
	for ( int y = -1; y <= 1; y++ ) {
		for ( int x = -1; x <= 1; x++ ) {
			sum += Read( input.texCoord.xy, float2( x, y ), parms ) * float( ( 2 - abs( x ) ) * ( 2 - abs( y ) ) );
		}
	}
	return float4( sum / 16.0, parms.brightness );
}
