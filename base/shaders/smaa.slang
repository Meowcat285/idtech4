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
	Smooth edges with SMAA, by Jorge Jimenez and others. SMAA.hlsl is their code, as it is in RBDOOM-3-BFG.

	The first shader finds edges in the finished 3D view, the second one how much each side of an edge covers
	the pixels next to it, and the third one mixes them.
*/

module smaa;

import common;
import surface;

[[vk::binding( 0, 1 )]]
Texture2D						image0 : register( t0, space1 );
[[vk::binding( 1, 1 )]]
Texture2D						image1 : register( t1, space1 );
[[vk::binding( 2, 1 )]]
Texture2D						image2 : register( t2, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					linearSampler : register( s0, space1 );

// the size of a pixel, and the size of the image in pixels
static float4					metrics;

#define SMAA_RT_METRICS			metrics
#define SMAA_PRESET_HIGH		1
#define SMAA_HLSL_4_1			1
#include "SMAA.hlsl"

// Pixels are only read in their middle where SMAA wants a point sampler, so the linear one gives the same
void Start( interpolated_t input ) {
	let pixel = draws[input.draw].viewOrigin.xy;
	metrics = float4( pixel, 1.0 / pixel );
	Init( linearSampler, linearSampler );
}

[shader( "fragment" )]
float4 EdgesPixel( interpolated_t input ) : SV_Target {
	Start( input );
	float4 offset[3];
	SMAAEdgeDetectionVS( input.texCoord.xy, offset );
	return float4( SMAAColorEdgeDetectionPS( input.texCoord.xy, offset, image0 ), 0.0, 0.0 );
}

[shader( "fragment" )]
float4 WeightsPixel( interpolated_t input ) : SV_Target {
	Start( input );
	float2 pixel;
	float4 offset[3];
	SMAABlendingWeightCalculationVS( input.texCoord.xy, pixel, offset );
	return SMAABlendingWeightCalculationPS( input.texCoord.xy, pixel, offset, image0, image1, image2, float4( 0.0 ) );
}

[shader( "fragment" )]
float4 BlendPixel( interpolated_t input ) : SV_Target {
	Start( input );
	float4 offset;
	SMAANeighborhoodBlendingVS( input.texCoord.xy, offset );
	return SMAANeighborhoodBlendingPS( input.texCoord.xy, offset, image0, image1 );
}
