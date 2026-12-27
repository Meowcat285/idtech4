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
	Turns what a probe has captured into the images that probe.slang reads.
*/

module probefilter;

import common;
import surface;

[[vk::binding( 0, 1 )]]
TextureCube<float4>				captured : register( t0, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					capturedSampler : register( s0, space1 );

static const float PI = 3.14159265;

// the direction of a pixel on one side of a cube map
float3 SideDirection( float2 texCoord, uint side ) {
	let s = texCoord.x * 2.0 - 1.0;
	let t = texCoord.y * 2.0 - 1.0;

	switch ( side ) {
		case 0:		return normalize( float3( 1.0, -t, -s ) );
		case 1:		return normalize( float3( -1.0, -t, s ) );
		case 2:		return normalize( float3( s, 1.0, t ) );
		case 3:		return normalize( float3( s, -1.0, -t ) );
		case 4:		return normalize( float3( s, -t, 1.0 ) );
		default:	return normalize( float3( -s, -t, -1.0 ) );
	}
}

// evenly spread points
float2 SamplePoint( uint number, uint count ) {
	return float2( ( (float)number + 0.5 ) / (float)count, (float)reversebits( number ) * 2.3283064365386963e-10 );
}

// from the space of a direction to the world
float3 AroundDirection( float3 local, float3 direction ) {
	let other = abs( direction.z ) < 0.9 ? float3( 0.0, 0.0, 1.0 ) : float3( 1.0, 0.0, 0.0 );
	let right = normalize( cross( other, direction ) );
	return local.x * right + local.y * cross( direction, right ) + local.z * direction;
}

// Which level has pixels of the size that one sample stands for. That way, a few samples are enough
float SampleLevelFor( float probability, uint count, float size ) {
	let samplePart = 1.0 / ( (float)count * max( probability, 0.0001 ) );
	let pixelPart = 4.0 * PI / ( 6.0 * size * size );
	return max( 0.5 * log2( samplePart / pixelPart ) + 1.0, 0.0 );
}

// a level that is half as large. captured only has the one before
[shader( "fragment" )]
float4 ProbeSmallerPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	return float4( captured.SampleLevel( capturedSampler, SideDirection( input.texCoord.xy, parms.alphaTest ), 0.0 ).rgb, 1.0 );
}

// Reflections for a roughness of brightness, as if the surface was seen from the front. See "Real Shading in
// Unreal Engine 4" by Brian Karis
[shader( "fragment" )]
float4 ProbeReflectionPixel( interpolated_t input ) : SV_Target {
	let numSamples = 64u;
	let parms = draws[input.draw];
	let direction = SideDirection( input.texCoord.xy, parms.alphaTest );
	let a = parms.brightness * parms.brightness;
	let a2 = a * a;

	if ( parms.brightness == 0.0 ) {
		return float4( captured.SampleLevel( capturedSampler, direction, 0.0 ).rgb, 1.0 );
	}
	var sum = float3( 0.0 );
	var weights = 0.0;
	for ( uint i = 0; i < numSamples; i++ ) {
		let point = SamplePoint( i, numSamples );
		let cosine = sqrt( ( 1.0 - point.y ) / ( 1.0 + ( a2 - 1.0 ) * point.y ) );
		let sine = sqrt( max( 1.0 - cosine * cosine, 0.0 ) );
		let halfway = float3( cos( point.x * 2.0 * PI ) * sine, sin( point.x * 2.0 * PI ) * sine, cosine );
		let toLight = float3( 2.0 * cosine * halfway.xy, 2.0 * cosine * cosine - 1.0 );
		if ( toLight.z > 0.0 ) {
			let d = cosine * cosine * ( a2 - 1.0 ) + 1.0;
			let level = SampleLevelFor( a2 / ( PI * d * d ) * 0.25, numSamples, parms.alphaReference );
			sum += captured.SampleLevel( capturedSampler, AroundDirection( toLight, direction ), level ).rgb * toLight.z;
			weights += toLight.z;
		}
	}
	return float4( sum / max( weights, 0.001 ), 1.0 );
}

// the light on a surface that isn't shiny
[shader( "fragment" )]
float4 ProbeLightPixel( interpolated_t input ) : SV_Target {
	let numSamples = 256u;
	let parms = draws[input.draw];
	let direction = SideDirection( input.texCoord.xy, parms.alphaTest );

	var sum = float3( 0.0 );
	for ( uint i = 0; i < numSamples; i++ ) {
		let point = SamplePoint( i, numSamples );
		let cosine = sqrt( 1.0 - point.y );
		let sine = sqrt( point.y );
		let toLight = float3( cos( point.x * 2.0 * PI ) * sine, sin( point.x * 2.0 * PI ) * sine, cosine );
		sum += captured.SampleLevel( capturedSampler, AroundDirection( toLight, direction ), SampleLevelFor( cosine / PI, numSamples, parms.alphaReference ) ).rgb;
	}
	return float4( sum / (float)numSamples, 1.0 );
}
