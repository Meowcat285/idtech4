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
	// only for the sides of a cube
	public float				cubeSize;			// from the middle of the side to its edge in the atlas, for a slope of 1
	public float				depthScale;			// the depth is depthScale - depthOffset / Q
	public float				depthOffset;
};

[[vk::binding( 2, 0 )]]
StructuredBuffer<shadowView_t>	shadowViews;
[[vk::binding( 3, 0 )]]
Texture2D<float>				shadowAtlas;
[[vk::binding( 8, 0 )]]
Texture2D<float>				cachedShadows;		// kept from earlier views, see ShadowCache.h
[[vk::binding( 11, 0 )]]
Texture2D<float4>				softShadows0;		// at half resolution, with one light in each channel. See softshadow.slang
[[vk::binding( 12, 0 )]]
Texture2D<float4>				softShadows1;
[[vk::binding( 13, 0 )]]
Texture2D<float>				depthCopy;
[[vk::binding( 128, 0 )]]
SamplerComparisonState			shadowSampler;

static const uint NUM_CUBE_SIDES = 6;
static const uint NUM_FIRST_SAMPLES = 6;		// if they are all the same, the others are too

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

	// Evenly spread over a disc, from its edge to the middle. Each one is turned by the golden angle
	var sum = 0.0;
	var direction = float2( 1.0, 0.0 );
	for ( uint i = 0; i < view.numSamples; i++ ) {
		if ( i == NUM_FIRST_SAMPLES && ( sum <= 0.0 || sum >= float( NUM_FIRST_SAMPLES ) ) ) {
			return saturate( sum );		// not at the edge of a shadow, which is true for most pixels
		}
		let radius = sqrt( ( float( view.numSamples - i ) - 0.5 ) / float( view.numSamples ) ) * view.blur;
		let position = coord.xy + direction * radius;
		direction = float2( direction.x * -0.73736888 - direction.y * 0.67549029, direction.x * 0.67549029 + direction.y * -0.73736888 );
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

static const uint NUM_AREA_SEARCH_SAMPLES = 16;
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

// What the samples need of the cube around a light. Most samples of a pixel are on the same side, so this only reads
// another one when that changes. Reading all of shadowView_t for each sample would take longer than the shadow map
struct shadowCube_t {
	uint						firstView;
	float						depthScale;
	float						depthOffset;
	uint						side;
	float4						bounds;
	float						size;
	bool						isCached;
	float2						atlasSize;

	[mutating]
	void SetSide( uint newSide ) {
		side = newSide;
		bounds = shadowViews[firstView + side].bounds;
		size = shadowViews[firstView + side].cubeSize;
		isCached = shadowViews[firstView + side].isCached != 0;

		uint width, height;
		if ( isCached ) {
			cachedShadows.GetDimensions( width, height );
		} else {
			shadowAtlas.GetDimensions( width, height );
		}
		atlasSize = float2( width, height );
	}

	// without any filter
	float LoadDepth( float2 coord ) {
		let texel = int3( int2( coord * atlasSize ), 0 );
		return isCached ? cachedShadows.Load( texel ) : shadowAtlas.Load( texel );
	}

	// The place in the shadow map and the depth, and the distance along the axis of the side. False if there is
	// nothing that throws a shadow. fromLight goes from the light to the place
	[mutating]
	bool Find( float3 fromLight, out float3 coord, out float distance ) {
		let newSide = CubeSide( fromLight );
		if ( newSide != side ) {
			SetSide( newSide );
		}

		// the same as RB_AddCubeSides
		let axis = side / 2;
		let place = axis == 0 ? fromLight.xyz : axis == 1 ? fromLight.yzx : fromLight.zxy;
		distance = max( abs( place.x ), 0.001 );
		coord.xy = ( bounds.xy + bounds.zw ) * 0.5 + float2( place.y, -place.z ) * ( size / distance );
		coord.xy = clamp( coord.xy, bounds.xy, bounds.zw );
		coord.z = depthScale - depthOffset / distance;
		return bounds.z > 0.0 && coord.z < 1.0;
	}
};

/*
	halfWidth and halfHeight go from the middle of the light to its sides
*/
public float AreaShadowFactor( float3 position, float3 normal, float3 lightOrigin, float3 halfWidth, float3 halfHeight, float2 screenPosition, uint firstView, uint numViews ) {
	if ( numViews != NUM_CUBE_SIDES ) {
		return 1.0;
	}

	let toLight = normalize( lightOrigin - position );
	let numSamples = shadowViews[firstView].numSamples;
	if ( numSamples <= 1 ) {
		return ShadowFactor( position, normal, toLight, lightOrigin, firstView, numViews );
	}

	// Everything stays on the surface, so that it doesn't shadow itself
	let cosine = dot( normal, toLight );
	let slope = toLight / max( cosine, 0.15 );
	let width = halfWidth - slope * dot( halfWidth, normal );
	let height = halfHeight - slope * dot( halfHeight, normal );

	let texelSize = shadowViews[firstView].texelSize * length( lightOrigin - position );
	let start = position - lightOrigin + normal * ( texelSize * 1.75 * ( 0.3 + sqrt( saturate( 1.0 - cosine * cosine ) ) ) );

	shadowCube_t cube;
	cube.firstView = firstView;
	cube.depthScale = shadowViews[firstView].depthScale;
	cube.depthOffset = shadowViews[firstView].depthOffset;
	cube.SetSide( CubeSide( start ) );

	let firstSample = float2( PixelNoise( screenPosition ), PixelNoise( screenPosition.yx + 47.0 ) );
	float3 coord;
	float distance;
	var blur = 0.0;
	var numBlockers = 0;
	for ( uint i = 0; i < NUM_AREA_SEARCH_SAMPLES; i++ ) {
		// most of them are close to the middle, to find what is close to the surface
		let part = float( i ) / float( NUM_AREA_SEARCH_SAMPLES );
		let place = AreaSample( i, firstSample );
		let sample = place * ( part * part / max( max( abs( place.x ), abs( place.y ) ), 0.001 ) );
		if ( !cube.Find( start + width * sample.x + height * sample.y, coord, distance ) ) {
			continue;
		}
		let depth = cube.LoadDepth( coord.xy );
		if ( depth < coord.z ) {
			// from the depth back to the distance
			let blocker = cube.depthOffset / ( cube.depthScale - depth );
			let blockerBlur = distance / max( blocker, 0.001 ) - 1.0;
			// If it's too close to the surface for its place here, no light goes from there to the surface. That's
			// the floor below a wall, for example
			if ( blockerBlur >= part * part ) {
				blur += min( blockerBlur, MAX_AREA_BLUR );
				numBlockers++;
			}
		}
	}
	if ( numBlockers == 0 ) {
		return 1.0;
	}
	blur /= float( numBlockers );
	if ( numBlockers == NUM_AREA_SEARCH_SAMPLES && blur <= 1.0 ) {
		return 0.0;			// the samples were on the whole light, and all of it is hidden
	}

	// not sharper than the shadows of other lights
	let smallest = shadowViews[firstView].blurTexels * texelSize;
	let blurredWidth = width * max( blur, smallest / max( length( width ), 0.001 ) );
	let blurredHeight = height * max( blur, smallest / max( length( height ), 0.001 ) );
	var sum = 0.0;
	for ( uint i = 0; i < numSamples; i++ ) {
		let sample = AreaSample( i, firstSample );
		if ( !cube.Find( start + blurredWidth * sample.x + blurredHeight * sample.y, coord, distance ) ) {
			sum += 1.0;
		} else if ( cube.isCached ) {
			sum += cachedShadows.SampleCmpLevelZero( shadowSampler, coord.xy, coord.z );
		} else {
			sum += shadowAtlas.SampleCmpLevelZero( shadowSampler, coord.xy, coord.z );
		}
	}
	return sum / float( numSamples );
}

/*
===============================================================================

	Soft shadows at half resolution

===============================================================================
*/

// a place on the screen
public struct screenPoint_t {
	public float2				position;			// in pixels
	public float				depth;
	public float2				depthSlope;			// how much the depth changes from one pixel to the next one
};

public screenPoint_t GetScreenPoint( float4 position ) {
	screenPoint_t screen;

	screen.position = position.xy;
	screen.depth = position.z;
	screen.depthSlope = float2( ddx( position.z ), ddy( position.z ) );
	return screen;
}

// Distances from the viewer that are farther apart than this belong to different surfaces. It's a part of the distance
static const float MAX_DEPTH_DIFFERENCE = 0.005;

// If a pixel with this depth is on the same surface. Along a flat surface, the depth changes by the same amount from
// pixel to pixel. depthParms are from RB_SetDepthParms
public bool IsSameSurface( screenPoint_t screen, float2 offset, float depth, float2 depthParms ) {
	let expected = screen.depth + dot( screen.depthSlope, offset );
	let inverseDistance = screen.depth * depthParms.x + depthParms.y;
	return abs( ( depth - expected ) * depthParms.x ) < MAX_DEPTH_DIFFERENCE * inverseDistance;
}

public static const float MIN_SOFT_SHADOW = 2.0 / 255.0;

/*
	Shadows for a pixel from the image at half resolution, whose pixels are the ones with even coordinates in the
	picture. Returns false if none of those around it is on the same surface. number counts the lights from 1.

	A pixel that none of the light goes to has a 0 there, and the others are from MIN_SOFT_SHADOW to 1. Otherwise, the
	side of a box that faces away from the light would change the shadows on the floor next to it.
*/
public bool FindSoftShadow( screenPoint_t screen, uint number, float2 depthParms, out float shadow ) {
	let pixel = int2( screen.position );
	let isOdd = pixel & 1;
	let channel = ( number - 1 ) % 4;

	var sum = 0.0;
	var numFound = 0.0;
	for ( int y = 0; y <= isOdd.y; y++ ) {
		for ( int x = 0; x <= isOdd.x; x++ ) {
			let place = pixel / 2 + int2( x, y );
			let depth = depthCopy.Load( int3( place * 2, 0 ) );
			if ( IsSameSurface( screen, float2( place * 2 - pixel ), depth, depthParms ) ) {
				let found = number <= 4 ? softShadows0.Load( int3( place, 0 ) )[channel] : softShadows1.Load( int3( place, 0 ) )[channel];
				if ( found > 0.0 ) {
					sum += found;
					numFound += 1.0;
				}
			}
		}
	}
	shadow = saturate( ( sum / max( numFound, 1.0 ) - MIN_SOFT_SHADOW ) / ( 1.0 - MIN_SOFT_SHADOW ) );
	return numFound > 0.0;
}
