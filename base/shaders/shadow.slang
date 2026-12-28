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
	How much of a light reaches a point, from the light's shadow maps.
*/

module shadow;

import common;

// the same as in RenderBackend_local.h
public struct shadowView_t {
	public float4				toAtlas[4];			// from the world to S, T, the depth and Q
	public float4				bounds;				// in the atlas: left, top, right and bottom. All 0 if there is nothing
	public float				texelSize;			// of one texel in the world, for a Q of 1
	public float				blur;				// radius in the atlas
	public float				blurTexels;
	public uint					numSamples;
	public uint					isCached;			// it's in cachedShadows
	public uint					unused0;
	public uint					unused1;
	public uint					unused2;
};

[[vk::binding( 2, 0 )]]
StructuredBuffer<shadowView_t>	shadowViews;
[[vk::binding( 3, 0 )]]
Texture2D<float>				shadowAtlas;
[[vk::binding( 8, 0 )]]
Texture2D<float>				cachedShadows;		// kept from earlier views, see ShadowCache.h
[[vk::binding( 128, 0 )]]
SamplerComparisonState			shadowSampler;

static const uint NUM_CUBE_SIDES = 6;

// which side of a cube around the light the direction goes through
uint CubeSide( float3 direction ) {
	let size = abs( direction );

	if ( size.x >= size.y && size.x >= size.z ) {
		return direction.x >= 0.0 ? 0 : 1;
	}
	if ( size.y >= size.z ) {
		return direction.y >= 0.0 ? 2 : 3;
	}
	return direction.z >= 0.0 ? 4 : 5;
}

float SampleShadow( Texture2D<float> atlas, shadowView_t view, float3 coord ) {
	if ( view.numSamples <= 1 ) {
		return atlas.SampleCmpLevelZero( shadowSampler, coord.xy, coord.z );
	}

	// evenly spread over a disc
	var sum = 0.0;
	for ( uint i = 0; i < view.numSamples; i++ ) {
		let radius = sqrt( ( float( i ) + 0.5 ) / float( view.numSamples ) ) * view.blur;
		let angle = float( i ) * 2.39996323;
		let position = coord.xy + float2( cos( angle ), sin( angle ) ) * radius;
		sum += atlas.SampleCmpLevelZero( shadowSampler, clamp( position, view.bounds.xy, view.bounds.zw ), coord.z );
	}
	return sum / float( view.numSamples );
}

/*
	Everything is in the world's space. A light has the six sides of a cube, or some views where the first
	one that has the point is the sharpest.
*/
public float ShadowFactor( float3 position, float3 normal, float3 toLight, float3 lightOrigin, uint firstView, uint numViews ) {
	if ( numViews == 0 ) {
		return 1.0;
	}

	// A surface must not shadow itself. The more it is tilted, the more its depth changes within the blur
	let cosine = dot( normal, toLight );
	let offset = normal * sqrt( saturate( 1.0 - cosine * cosine ) );
	let isCube = numViews == NUM_CUBE_SIDES;

	for ( uint i = isCube ? CubeSide( position - lightOrigin ) : 0; i < numViews; i++ ) {
		let view = shadowViews[firstView + i];
		let distance = dot( float4( position, 1.0 ), view.toAtlas[3] );
		if ( distance > 0.0 && view.bounds.z > 0.0 ) {
			let shifted = float4( position + offset * ( distance * view.texelSize * ( view.blurTexels + 1.75 ) ), 1.0 );
			let coord = float3( dot( shifted, view.toAtlas[0] ), dot( shifted, view.toAtlas[1] ), dot( shifted, view.toAtlas[2] ) )
						/ dot( shifted, view.toAtlas[3] );
			if ( all( coord.xy >= view.bounds.xy ) && all( coord.xy <= view.bounds.zw ) && coord.z < 1.0 ) {
				if ( view.isCached != 0 ) {
					return SampleShadow( cachedShadows, view, coord );
				}
				return SampleShadow( shadowAtlas, view, coord );
			}
		}
		if ( isCube ) {
			break;
		}
	}
	return 1.0;
}
