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
	Exposure and tone mapping. Measures the brightness of the picture with a histogram in
	compute shaders, the way RBDOOM-3-BFG does it.
*/

module post;

static const uint NUM_BINS = 64;
static const float MIN_LOG = -10.0;
static const float MAX_LOG = 6.0;

struct exposure_t {
	float						value;
	uint						valid;
};

[[vk::binding( 256 )]]
cbuffer post_t : register( b0 ) {
	float4						postParms;		// how fast the exposure changes, unused
	uint4						postSize;		// width, height
};

[[vk::binding( 0 )]]
Texture2D<float4>				hdrTexture : register( t0 );
[[vk::binding( 1 )]]
StructuredBuffer<exposure_t>	exposureResult : register( t1 );
[[vk::binding( 384 )]]
RWStructuredBuffer<uint>		histogram : register( u0 );
[[vk::binding( 385 )]]
RWStructuredBuffer<exposure_t>	exposure : register( u1 );

[shader( "compute" )]
[numthreads( 8, 8, 1 )]
void HistogramCompute( uint3 id : SV_DispatchThreadID ) {
	if ( any( id.xy >= postSize.xy ) ) {
		return;
	}
	let luminance = dot( hdrTexture[id.xy].rgb, float3( 0.2126, 0.7152, 0.0722 ) );
	let position = saturate( ( log2( max( luminance, 0.00001 ) ) - MIN_LOG ) / ( MAX_LOG - MIN_LOG ) );
	InterlockedAdd( histogram[min( uint( position * NUM_BINS ), NUM_BINS - 1 )], 1 );
}

[shader( "compute" )]
[numthreads( 1, 1, 1 )]
void ExposureCompute() {
	float sum = 0.0;
	float count = 0.0;
	// the first bin is the background
	for ( uint i = 1; i < NUM_BINS; i++ ) {
		sum += float( histogram[i] ) * ( ( i + 0.5 ) / NUM_BINS * ( MAX_LOG - MIN_LOG ) + MIN_LOG );
		count += float( histogram[i] );
	}
	let average = count > 0.0 ? exp2( sum / count ) : 0.18;
	let wanted = clamp( 0.16 / average, 0.05, 20.0 );
	let old = exposure[0];
	exposure[0].value = old.valid != 0 ? lerp( old.value, wanted, postParms.x ) : wanted;
	exposure[0].valid = 1;
}

struct fullscreen_t {
	float4						position : SV_Position;
};

[shader( "vertex" )]
fullscreen_t PostVertex( uint id : SV_VertexID ) {
	fullscreen_t output;
	output.position = float4( id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0, 0.0, 1.0 );
	return output;
}

[shader( "fragment" )]
float4 TonemapPixel( fullscreen_t input ) : SV_Target {
	let color = hdrTexture[uint2( input.position.xy )].rgb * exposureResult[0].value;
	// the curve by Krzysztof Narkowicz that approximates ACES
	let mapped = saturate( ( color * ( 2.51 * color + 0.03 ) ) / ( color * ( 2.43 * color + 0.59 ) + 0.14 ) );
	return float4( select( mapped <= 0.0031308, mapped * 12.92, 1.055 * pow( mapped, 1.0 / 2.4 ) - 0.055 ), 1.0 );
}
