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
	The lights of a level, and how much of their light reaches a point. Everything is in the world's space.
*/

module light;

import common;
import shadow;

public static const float PI = 3.14159265;

// lightType_t in RenderWorld.h
public static const uint LIGHT_POINT = 0;
public static const uint LIGHT_SPOT = 1;
public static const uint LIGHT_DIRECTIONAL = 2;
public static const uint LIGHT_VOLUME = 3;
public static const uint LIGHT_RECT = 4;
public static const uint LIGHT_CAPSULE = 5;

// the same as in RenderBackend_local.h
public struct lightParms_t {
	public float4				projection[4];		// S, T, Q, and S for the falloff image
	public float3				origin;
	public float				inverseRadius;		// 1 / the distance where it ends
	public float3				direction;			// the way that it shines. For a volume, to the light in the surface's space
	public uint					type;
	public float				sourceRadius;
	public float				coneScale;			// for the cosine of the angle
	public float				coneOffset;
	public float				highlights;			// 0 for a light without any
	public uint					firstShadowView;	// see shadow.slang
	public uint					numShadowViews;		// 0 without shadows
	public float2				depthParms;			// see RB_SetDepthParms
	public float3				halfWidth;			// from the middle of a rect to its side, or of a capsule to the middle of its end
	public float				inverseArea;		// 1 / the area that is seen from the side where it's the largest
	public float3				halfHeight;			// only for a rect
	public uint					softShadow;			// which one in the images at half resolution, or 0. See FindSoftShadow
	public uint					hasImage;			// 0 if the image is just white
	public uint					shadowChannel;		// in the lightmaps, from 1 on. 0 if it only has shadow maps
	public uint					firstMovingCaster;	// what isn't in the baked shadows but reaches into the light
	public uint					numMovingCasters;
};

[[vk::binding( 7, 0 )]]
public StructuredBuffer<lightParms_t>	lights;
[[vk::binding( 9, 0 )]]
Texture2D<float4>				areaMatrixTable;	// see LtcTables.h
[[vk::binding( 10, 0 )]]
Texture2D<float4>				areaAmountTable;
[[vk::binding( 130, 0 )]]
SamplerState					tableSampler;

[[vk::binding( 21, 0 )]]
StructuredBuffer<float4>		movingCasters;		// balls, with the radius in w

static const float AREA_TABLE_SIZE = 64.0;

// a light as a surface sees it
public struct light_t {
	public float3				direction;			// from the surface to the light. For a large one, where most of its light comes from
	public float				size;				// the radius of what glows, divided by its distance. 0 for a point
	public float3				highlights;			// 1, or 0 for a light that has none. The texture of a rect gives them another color
	public bool					isArea;				// a rect or a capsule, and corners has its shape
	public float3				corners[4];			// from the surface to the corners
	public float				coverage;			// how much of the surroundings it fills. 1 is a whole half of them

	// how much a surface gets compared to one that faces the light
	public float Cosine( float3 normal ) {
		return isArea ? AreaCosine( dot( normal, direction ), coverage ) : saturate( dot( normal, direction ) );
	}
};

public lightParms_t GetLightParms( interactionParms_t parms ) {
	var light = lights[parms.light];
	if ( parms.hasOwnDepth != 0 ) {
		light.softShadow = 0;
	}
	return light;
}

/*
	If something that moves can be between a place and the light. Then the baked shadows aren't enough there.

	What a place sees of the light gets wider from the place to the light
*/
public bool CanHaveMovingShadow( lightParms_t parms, float3 position, float margin ) {
	let lightRadius = max( length( parms.halfWidth ) + length( parms.halfHeight ), parms.sourceRadius );
	let toLight = parms.origin - position;
	let inverseLength = 1.0 / max( length( toLight ), 0.01 );
	for ( uint i = 0; i < parms.numMovingCasters; i++ ) {
		let caster = movingCasters[parms.firstMovingCaster + i];
		let radius = caster.w + margin;
		let toCaster = caster.xyz - position;
		let place = saturate( dot( toCaster, toLight ) * inverseLength * inverseLength );
		let width = radius + lightRadius * saturate( place + radius * inverseLength );
		let away = toCaster - toLight * place;
		if ( dot( away, away ) < width * width ) {
			return true;
		}
	}
	return false;
}

/*
===============================================================================

	Rects and capsules, with the method and the tables from "Real-Time Polygonal-Light Shading with Linearly Transformed
	Cosines" by Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt.

	There is an exact formula for the light that a matte surface gets from a polygon. For a highlight, the polygon is
	distorted first, with a matrix from a table that turns the shape of the highlight into the one of a matte surface.

===============================================================================
*/

float2 AreaTableCoord( float2 coord ) {
	return coord * ( ( AREA_TABLE_SIZE - 1.0 ) / AREA_TABLE_SIZE ) + 0.5 / AREA_TABLE_SIZE;
}

// a part of the light can be below the surface's horizon, so this isn't just the cosine
float AreaCosine( float cosine, float coverage ) {
	return areaAmountTable.SampleLevel( tableSampler, AreaTableCoord( float2( cosine * 0.5 + 0.5, coverage ) ), 0.0 ).w;
}

// The edge between two corners. It works with the difference of the corners, so small lights far away stay exact
float3 AreaEdge( float3 from, float3 to ) {
	let scale = 1.0 / max( length( from ) * length( to ), 0.000001 );
	let cosine = dot( from, to ) * scale;
	let x = abs( cosine );
	let a = 0.8543985 + ( 0.4965155 + 0.0145206 * x ) * x;
	let b = 3.4175940 + ( 4.1616724 + x ) * x;
	let angle = cosine > 0.0 ? a / b : 0.5 / sqrt( max( 1.0 - x * x, 0.0000001 ) ) - a / b;

	return cross( from, to - from ) * ( scale * angle );
}

// points to where the light comes from, and its length is how much of the surroundings the light fills
float3 AreaVector( float3 corners[4] ) {
	return AreaEdge( corners[0], corners[1] ) + AreaEdge( corners[1], corners[2] )
			+ AreaEdge( corners[2], corners[3] ) + AreaEdge( corners[3], corners[0] );
}

/*
	How strong the highlight of a rect or a capsule is, compared to the light on a matte surface that faces it
*/
public float3 AreaHighlight( light_t light, float3 normal, float3 toViewer, float roughness, float3 f0 ) {
	let NdotV = clamp( dot( normal, toViewer ), 0.001, 1.0 );
	let coord = AreaTableCoord( float2( roughness, sqrt( 1.0 - NdotV ) ) );
	let entries = areaMatrixTable.SampleLevel( tableSampler, coord, 0.0 );
	let amounts = areaAmountTable.SampleLevel( tableSampler, coord, 0.0 );

	// any direction is right if the viewer looks straight at the surface
	var side = toViewer - normal * dot( normal, toViewer );
	if ( dot( side, side ) < 0.000001 ) {
		side = cross( normal, abs( normal.z ) < 0.9 ? float3( 0.0, 0.0, 1.0 ) : float3( 1.0, 0.0, 0.0 ) );
	}
	side = normalize( side );
	let other = cross( normal, side );

	float3 corners[4];
	for ( int i = 0; i < 4; i++ ) {
		let corner = float3( dot( light.corners[i], side ), dot( light.corners[i], other ), dot( light.corners[i], normal ) );
		corners[i] = float3( entries.x * corner.x + entries.z * corner.z, corner.y, entries.y * corner.x + entries.w * corner.z );
	}
	let vector = AreaVector( corners );
	let coverage = length( vector );
	let amount = coverage * AreaCosine( vector.z / max( coverage, 0.0000001 ), coverage );
	return ( f0 * amounts.x + ( 1.0 - f0 ) * amounts.y ) * ( amount / max( light.coverage, 0.0000001 ) );
}

// the place on a rect or a capsule that is closest to a ray from the surface
public float3 ClosestOnArea( float3 corners[4], float3 ray ) {
	let middle = ( corners[0] + corners[2] ) * 0.5;
	let width = ( corners[1] - corners[0] ) * 0.5;
	let height = ( corners[3] - corners[0] ) * 0.5;
	let normal = normalize( cross( width, height ) );
	let speed = dot( ray, normal );
	let time = dot( middle, normal ) / ( abs( speed ) > 0.0001 ? speed : 0.0001 );

	// a ray that never gets there is closest to a side
	let offset = time > 0.0 ? ray * time - middle : ( ray - normal * speed ) * 100000.0;
	return middle + width * clamp( dot( offset, width ) / dot( width, width ), -1.0, 1.0 )
				+ height * clamp( dot( offset, height ) / dot( height, height ), -1.0, 1.0 );
}

// across the capsule, as seen from the surface
float3 CapsuleSide( lightParms_t parms, float3 toOrigin ) {
	let side = cross( parms.direction, toOrigin );
	if ( dot( side, side ) < 0.000001 * dot( toOrigin, toOrigin ) ) {
		// it points at the surface, so all sides are the same
		return normalize( cross( parms.direction, abs( parms.direction.z ) < 0.9 ? float3( 0.0, 0.0, 1.0 ) : float3( 1.0, 0.0, 0.0 ) ) );
	}
	return normalize( side );
}

/*
	A capsule looks almost like a rect that always turns to the surface. Its round ends have the area of a longer rect
*/
void SetCapsuleCorners( lightParms_t parms, float3 toOrigin, inout light_t light ) {
	let from = toOrigin - parms.halfWidth;
	let to = toOrigin + parms.halfWidth;
	let side = CapsuleSide( parms, toOrigin );

	// the ends face the surface. If it's seen from its tip, the closer end can hide the other one
	let fromEnd = normalize( cross( from, side ) ) * ( parms.sourceRadius * PI / 4.0 );
	let toEnd = normalize( cross( to, side ) ) * ( parms.sourceRadius * PI / 4.0 );
	var first = from - fromEnd;
	var last = to + toEnd;
	if ( dot( cross( first, to - toEnd ), side ) > 0.0 ) {
		first = to - toEnd;
	}
	if ( dot( cross( last, from + fromEnd ), side ) < 0.0 ) {
		last = from + fromEnd;
	}
	light.corners[0] = first + side * parms.sourceRadius;
	light.corners[1] = last + side * parms.sourceRadius;
	light.corners[2] = last - side * parms.sourceRadius;
	light.corners[3] = first - side * parms.sourceRadius;
}

// the color of a rect's texture around a place on it
float3 RectColor( lightParms_t parms, float3 place, float spread, Texture2D<float4> image, SamplerState imageSampler ) {
	uint width, height;
	image.GetDimensions( width, height );
	let size = float2( length( parms.halfWidth ), length( parms.halfHeight ) ) * 2.0;
	let pixels = float2( width, height );
	let blurred = clamp( spread * pixels / size, 1.0, pixels );
	let level = log2( max( blurred.x, blurred.y ) );

	// nothing from the other side of the image
	let limit = 1.0 - min( exp2( level ) / pixels, 1.0 );
	let offset = place - parms.origin;
	let x = clamp( dot( offset, parms.halfWidth ) / dot( parms.halfWidth, parms.halfWidth ), -limit.x, limit.x );
	let y = clamp( dot( offset, parms.halfHeight ) / dot( parms.halfHeight, parms.halfHeight ), -limit.y, limit.y );
	let point = float4( parms.origin + x * parms.halfWidth + y * parms.halfHeight, 1.0 );
	return image.SampleLevel( imageSampler, float2( dot( point, parms.projection[0] ), dot( point, parms.projection[1] ) ), level ).rgb;
}

// from the surface to the closest place on a rect, or on the line in the middle of a capsule
float3 ToClosest( lightParms_t parms, float3 toOrigin ) {
	let width = parms.halfWidth;
	let height = parms.halfHeight;
	let toLine = toOrigin - width * clamp( dot( toOrigin, width ) / max( dot( width, width ), 0.0001 ), -1.0, 1.0 );

	if ( parms.type != LIGHT_RECT ) {
		return toLine;
	}
	return toLine - height * clamp( dot( toOrigin, height ) / max( dot( height, height ), 0.0001 ), -1.0, 1.0 );
}

/*
	False if a light can't have an effect on a place, because it's too far away or not where it shines. Shaders ask this
	first and leave out everything else then, even the images of the material. That's safe because lights get dark
	before they end: next to a pixel that was left out, it doesn't matter if an image is read a bit too sharp or blurred.
*/
public bool LightReaches( lightParms_t parms, float3 position ) {
	let toOrigin = parms.origin - position;

	switch ( parms.type ) {
		case LIGHT_POINT:
			return dot( toOrigin, toOrigin ) * parms.inverseRadius * parms.inverseRadius < 1.0;
		case LIGHT_SPOT:
			return dot( toOrigin, toOrigin ) * parms.inverseRadius * parms.inverseRadius < 1.0
					&& -dot( normalize( toOrigin ), parms.direction ) * parms.coneScale + parms.coneOffset > 0.0;
		case LIGHT_RECT:
		case LIGHT_CAPSULE: {
			if ( parms.type == LIGHT_RECT && dot( toOrigin, parms.direction ) >= 0.0 ) {
				return false;		// behind it
			}
			let toClosest = ToClosest( parms, toOrigin );
			return dot( toClosest, toClosest ) * parms.inverseRadius * parms.inverseRadius < 1.0;
		}
		default:
			return true;
	}
}

/*
	How much of a rect or a capsule can be seen from a place. Returns false where none of its light goes anyway
*/
public bool FindAreaShadow( lightParms_t parms, float3 position, float3 normal, float2 screenPosition, out float shadow ) {
	shadow = 0.0;
	let toOrigin = parms.origin - position;
	var width = parms.halfWidth;
	var height = parms.halfHeight;

	if ( parms.type == LIGHT_RECT ) {
		if ( dot( toOrigin, parms.direction ) >= 0.0 ) {
			return false;
		}
	} else {
		width += parms.direction * parms.sourceRadius;
		height = CapsuleSide( parms, toOrigin ) * parms.sourceRadius;
	}
	if ( length( toOrigin ) - length( width ) - length( height ) > 1.0 / parms.inverseRadius
			|| dot( toOrigin, normal ) + abs( dot( width, normal ) ) + abs( dot( height, normal ) ) <= 0.0 ) {
		return false;
	}
	shadow = AreaShadowFactor( position, normal, parms.origin, width, height, screenPosition, parms.firstShadowView, parms.numShadowViews );
	return true;
}

/*
	The same as LightAmount, for a rect or a capsule
*/
float3 AreaLightAmount( lightParms_t parms, viewedPoint_t viewed, Texture2D<float4> projectionMap, SamplerState projectionSampler, inout light_t light ) {
	let toOrigin = parms.origin - viewed.position;
	let width = parms.halfWidth;
	let height = parms.halfHeight;
	let toClosest = ToClosest( parms, toOrigin );

	light.isArea = true;
	if ( parms.type == LIGHT_RECT ) {
		if ( dot( toOrigin, parms.direction ) >= 0.0 ) {
			return float3( 0.0 );		// behind it
		}
		light.corners[0] = toOrigin + width - height;
		light.corners[1] = toOrigin - width - height;
		light.corners[2] = toOrigin - width + height;
		light.corners[3] = toOrigin + width + height;
	} else {
		SetCapsuleCorners( parms, toOrigin, light );
	}

	let fraction = dot( toClosest, toClosest ) * parms.inverseRadius * parms.inverseRadius;
	let window = saturate( 1.0 - fraction * fraction );
	let vector = AreaVector( light.corners );
	light.coverage = length( vector );
	if ( window <= 0.0 || light.coverage <= 0.0 ) {
		return float3( 0.0 );
	}
	light.direction = vector / light.coverage;
	var amount = float3( window * window * light.coverage * parms.inverseArea * PI );

	if ( parms.type == LIGHT_RECT && parms.hasImage != 0 ) {
		let ray = reflect( -viewed.toViewer, viewed.normal );
		let toReflected = ClosestOnArea( light.corners, ray );
		let color = RectColor( parms, viewed.position + toClosest, length( toClosest ), projectionMap, projectionSampler );
		let reflected = RectColor( parms, viewed.position + toReflected, length( toReflected ) * viewed.roughness * viewed.roughness * 2.0, projectionMap, projectionSampler );
		amount *= color;
		light.highlights *= reflected / max( color, 0.001 );
	}
	if ( viewed.bakedShadow >= 0.0 ) {
		return amount * viewed.bakedShadow;
	}
	float shadow;
	if ( parms.softShadow == 0 || !FindSoftShadow( viewed.screen, parms.softShadow, parms.depthParms, shadow ) ) {
		FindAreaShadow( parms, viewed.position, viewed.triangleNormal, viewed.screen.position, shadow );
	}
	return amount * shadow;
}

// what a light has to know about a point of a surface
public struct viewedPoint_t {
	public float3				position;
	public float3				triangleNormal;
	public float3				normal;				// with the normal map
	public float3				toViewer;
	public float				roughness;
	public screenPoint_t		screen;
	public float				bakedShadow;		// negative if the shadow maps are needed
};

/*
	How much light a surface gets that faces the light. It has to be multiplied by the color of the light.

	The light gets darker with the square of the distance, as in the real world, and something like the window from "Real
	Shading in Unreal Engine 4" by Brian Karis makes it end at its radius.
*/
public float3 LightAmount( lightParms_t parms, viewedPoint_t viewed, Texture2D<float4> projectionMap, SamplerState projectionSampler,
						Texture2D<float4> falloffMap, SamplerState falloffSampler, out light_t light ) {
	let position = viewed.position;
	let point = float4( position, 1.0 );
	var amount = float3( 1.0 );

	light = {};
	light.direction = viewed.triangleNormal;
	light.highlights = float3( parms.highlights );
	if ( parms.type == LIGHT_RECT || parms.type == LIGHT_CAPSULE ) {
		return AreaLightAmount( parms, viewed, projectionMap, projectionSampler, light );
	}
	if ( parms.type == LIGHT_VOLUME ) {
		// a flat surface gets all of it
		amount /= parms.direction.z;
	} else if ( parms.type == LIGHT_DIRECTIONAL ) {
		light.direction = -parms.direction;
	} else {
		let toLight = parms.origin - position;
		let distanceSquared = max( dot( toLight, toLight ), 0.0001 );
		let fraction = distanceSquared * parms.inverseRadius * parms.inverseRadius;
		let window = saturate( 1.0 - fraction * fraction );

		light.direction = toLight / sqrt( distanceSquared );
		light.size = parms.sourceRadius / sqrt( distanceSquared );
		amount = float3( window * window / max( distanceSquared, max( parms.sourceRadius * parms.sourceRadius, 1.0 ) ) );
	}

	if ( parms.type == LIGHT_SPOT || parms.type == LIGHT_VOLUME ) {
		let coord = float3( dot( point, parms.projection[0] ), dot( point, parms.projection[1] ), dot( point, parms.projection[2] ) );
		amount *= projectionMap.Sample( projectionSampler, coord.xy / coord.z ).rgb;
	}
	if ( parms.type == LIGHT_SPOT ) {
		let cone = saturate( -dot( light.direction, parms.direction ) * parms.coneScale + parms.coneOffset );
		amount *= cone * cone;
	} else if ( parms.type == LIGHT_VOLUME ) {
		let depth = dot( point, parms.projection[3] );
		amount *= falloffMap.Sample( falloffSampler, float2( depth, 0.5 ) ).rgb;

		// not outside of the box
		let place = float3( dot( point, parms.projection[0] ), dot( point, parms.projection[1] ), depth );
		if ( any( abs( place - 0.5 ) > 0.5 ) ) {
			amount = float3( 0.0 );
		}
	}

	if ( all( amount <= 0.0 ) ) {
		return float3( 0.0 );		// it's outside of the light, so its shadows don't matter
	}
	if ( viewed.bakedShadow >= 0.0 ) {
		return amount * viewed.bakedShadow;
	}
	return amount * ShadowFactor( position, viewed.triangleNormal, light.direction, parms.origin, parms.firstShadowView, parms.numShadowViews );
}
