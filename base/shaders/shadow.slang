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

/*
===============================================================================

	Shadows of rects and capsules

	The shadow maps are drawn from the middle of the light. A shadow gets softer with the distance between the surface
	and what is in front of it, because more and more of the light can be seen past it. So this first looks for how
	far away that is, and then blurs the shadow with the shape of the light.

===============================================================================
*/

static const uint NUM_AREA_SEARCH_SAMPLES = 24;
static const uint NUM_AREA_SAMPLES = 32;
static const float MAX_AREA_BLUR = 2.0;			// in sizes of the light

// Evenly spread over a square from -1 to 1. Each pixel has other places, because the edges of the samples would
// be visible otherwise
float2 AreaSample( uint number, float2 start ) {
	return frac( start + float( number + 1 ) * float2( 0.7548776662, 0.5698402910 ) ) * 2.0 - 1.0;
}

// Pixels next to each other have very different numbers from 0 to 1. It's from "Next Generation Post Processing in Call
// of Duty: Advanced Warfare" by Jorge Jimenez
float PixelNoise( float2 screenPosition ) {
	return frac( 52.9829189 * frac( dot( screenPosition, float2( 0.06711056, 0.00583715 ) ) ) );
}

float LoadDepth( Texture2D<float> atlas, float2 coord ) {
	uint width, height;
	atlas.GetDimensions( width, height );
	return atlas.Load( int3( int2( coord * float2( width, height ) ), 0 ) );
}

// The place in a shadow map, and the distance along the axis of the map's side. False if the map has nothing there
bool AreaShadowCoord( float3 position, float3 lightOrigin, uint firstView, out shadowView_t view, out float3 coord, out float distance ) {
	let point = float4( position, 1.0 );

	view = shadowViews[firstView + CubeSide( position - lightOrigin )];
	distance = dot( point, view.toAtlas[3] );
	coord = float3( 0.0 );
	if ( view.bounds.z <= 0.0 || distance <= 0.0 ) {
		return false;
	}
	coord = float3( dot( point, view.toAtlas[0] ), dot( point, view.toAtlas[1] ), dot( point, view.toAtlas[2] ) ) / distance;
	coord.xy = clamp( coord.xy, view.bounds.xy, view.bounds.zw );
	return coord.z < 1.0;
}

/*
	halfWidth and halfHeight go from the middle of the light to its sides
*/
public float AreaShadowFactor( float3 position, float3 normal, float3 lightOrigin, float3 halfWidth, float3 halfHeight, float2 screenPosition, uint firstView, uint numViews ) {
	if ( numViews != NUM_CUBE_SIDES ) {
		return 1.0;
	}

	let toLight = normalize( lightOrigin - position );
	let middle = shadowViews[firstView + CubeSide( position - lightOrigin )];
	if ( middle.numSamples <= 1 ) {
		return ShadowFactor( position, normal, toLight, lightOrigin, firstView, numViews );
	}

	// Everything stays on the surface, so that it doesn't shadow itself
	let cosine = dot( normal, toLight );
	let slope = toLight / max( cosine, 0.15 );
	let width = halfWidth - slope * dot( halfWidth, normal );
	let height = halfHeight - slope * dot( halfHeight, normal );

	// a side of the cube without anything that throws shadows has no size for its texels
	var texelSize = 0.0;
	for ( uint i = 0; i < NUM_CUBE_SIDES; i++ ) {
		texelSize = max( texelSize, shadowViews[firstView + i].texelSize );
	}
	texelSize *= length( lightOrigin - position );
	let start = position + normal * ( texelSize * 1.75 * ( 0.3 + sqrt( saturate( 1.0 - cosine * cosine ) ) ) );

	let firstSample = float2( PixelNoise( screenPosition ), PixelNoise( screenPosition.yx + 47.0 ) );
	shadowView_t view;
	float3 coord;
	float distance;
	var blur = 0.0;
	var numBlockers = 0.0;
	for ( uint i = 0; i < NUM_AREA_SEARCH_SAMPLES; i++ ) {
		// most of them are close to the middle, to find what is close to the surface
		let part = float( i ) / float( NUM_AREA_SEARCH_SAMPLES );
		let place = AreaSample( i, firstSample );
		let sample = place * ( part * part / max( max( abs( place.x ), abs( place.y ) ), 0.001 ) );
		if ( !AreaShadowCoord( start + width * sample.x + height * sample.y, lightOrigin, firstView, view, coord, distance ) ) {
			continue;
		}
		let depth = view.isCached != 0 ? LoadDepth( cachedShadows, coord.xy ) : LoadDepth( shadowAtlas, coord.xy );
		if ( depth < coord.z ) {
			// from the depth back to the distance, see SetPerspectiveDepth
			let scale = length( view.toAtlas[2].xyz );
			let blocker = ( scale * view.toAtlas[3].w - view.toAtlas[2].w ) / ( scale - depth );
			let blockerBlur = distance / max( blocker, 0.001 ) - 1.0;
			// If it's too close to the surface for its place here, no light goes from there to the surface. That's
			// the floor below a wall, for example
			if ( blockerBlur >= part * part ) {
				blur += min( blockerBlur, MAX_AREA_BLUR );
				numBlockers += 1.0;
			}
		}
	}
	if ( numBlockers == 0.0 ) {
		return 1.0;
	}
	blur /= numBlockers;

	// not sharper than the shadows of other lights
	let smallest = middle.blurTexels * texelSize;
	let blurredWidth = width * max( blur, smallest / max( length( width ), 0.001 ) );
	let blurredHeight = height * max( blur, smallest / max( length( height ), 0.001 ) );
	var sum = 0.0;
	for ( uint i = 0; i < NUM_AREA_SAMPLES; i++ ) {
		let sample = AreaSample( i, firstSample );
		if ( !AreaShadowCoord( start + blurredWidth * sample.x + blurredHeight * sample.y, lightOrigin, firstView, view, coord, distance ) ) {
			sum += 1.0;
		} else if ( view.isCached != 0 ) {
			sum += cachedShadows.SampleCmpLevelZero( shadowSampler, coord.xy, coord.z );
		} else {
			sum += shadowAtlas.SampleCmpLevelZero( shadowSampler, coord.xy, coord.z );
		}
	}
	return sum / float( NUM_AREA_SAMPLES );
}
