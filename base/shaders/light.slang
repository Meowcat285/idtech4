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
	// only for clustered lighting, where a surface has no parameters of its own for each light
	public float3				color;
	public uint					image;				// in lightImages + 1, or 0 for a white one
	public uint					falloffImage;
	public uint					firstLocalView;		// shadow maps for surfaces that don't get shadows from others of their kind
	public uint					numLocalViews;
	public uint					unused;
};

// the same as in RenderBackend_local.h
public struct clusterGrid_t {
	public float3				viewOrigin;
	public uint					firstCluster;
	public float3				viewForward;
	public float				sliceScale;
	public float2				tileScale;			// from pixels to tiles
	public float2				tileOffset;
	public uint3				size;
	public float				sliceOffset;
};

[[vk::binding( 7, 0 )]]
public StructuredBuffer<lightParms_t>	lights;
[[vk::binding( 9, 0 )]]
Texture2D<float4>				areaMatrixTable;	// see LtcTables.h
[[vk::binding( 10, 0 )]]
Texture2D<float4>				areaAmountTable;
[[vk::binding( 130, 0 )]]
SamplerState					tableSampler;

[[vk::binding( 14, 0 )]]
public StructuredBuffer<clusterGrid_t>	clusterGrids;	// one for each view
[[vk::binding( 15, 0 )]]
public StructuredBuffer<uint>	clusterLights;		// for each cluster its first one * 256 + their number, and then the numbers of the lights
[[vk::binding( 16, 0 )]]
Texture2DArray<float4>			lightImages;		// copies of the textures of all lights
[[vk::binding( 131, 0 )]]
SamplerState					lightImageSampler;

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
	Where the images of a light come from
*/
public interface ILightImages {
	float3						GetProjected( float2 coord, float2 dx, float2 dy );
	float3						GetFalloff( float coord );
	float3						GetLevel( float2 coord, float level );
	float2						GetSize();
};

// textures of its own, which are set for each light
public struct ownLightImages_t : ILightImages {
	public Texture2D<float4>	projectionMap;
	public SamplerState			projectionSampler;
	public Texture2D<float4>	falloffMap;
	public SamplerState			falloffSampler;

	public float3 GetProjected( float2 coord, float2 dx, float2 dy ) {
		return projectionMap.SampleGrad( projectionSampler, coord, dx, dy ).rgb;
	}
	public float3 GetFalloff( float coord ) {
		return falloffMap.SampleLevel( falloffSampler, float2( coord, 0.5 ), 0.0 ).rgb;
	}
	public float3 GetLevel( float2 coord, float level ) {
		return projectionMap.SampleLevel( projectionSampler, coord, level ).rgb;
	}
	public float2 GetSize() {
		uint width, height;
		projectionMap.GetDimensions( width, height );
		return float2( width, height );
	}
};

// all lights have theirs in the same texture
public struct sharedLightImages_t : ILightImages {
	public uint					image;
	public uint					falloffImage;

	public float3 GetProjected( float2 coord, float2 dx, float2 dy ) {
		return image == 0 ? float3( 1.0 ) : lightImages.SampleGrad( lightImageSampler, float3( coord, float( image - 1 ) ), dx, dy ).rgb;
	}
	public float3 GetFalloff( float coord ) {
		return falloffImage == 0 ? float3( 1.0 ) : lightImages.SampleLevel( lightImageSampler, float3( coord, 0.5, float( falloffImage - 1 ) ), 0.0 ).rgb;
	}
	public float3 GetLevel( float2 coord, float level ) {
		return image == 0 ? float3( 1.0 ) : lightImages.SampleLevel( lightImageSampler, float3( coord, float( image - 1 ) ), level ).rgb;
	}
	public float2 GetSize() {
		uint width, height, layers;
		lightImages.GetDimensions( width, height, layers );
		return float2( width, height );
	}
};

/*
===============================================================================

	Clusters

	The space in front of the viewer is divided into boxes: tiles on the screen, and slices that get longer with the
	distance. Each of them has a list of the lights that can reach it. See Clusters_NVRHI.cpp

===============================================================================
*/

public struct cluster_t {
	public uint					first;				// in clusterLights
	public uint					num;
};

public cluster_t FindCluster( uint gridNumber, float3 position, float2 screenPosition ) {
	let grid = clusterGrids[gridNumber];
	let distance = max( dot( position - grid.viewOrigin, grid.viewForward ), 1.0 );
	let place = int3( int2( screenPosition * grid.tileScale + grid.tileOffset ), int( floor( log2( distance ) * grid.sliceScale + grid.sliceOffset ) ) );
	let cell = uint3( clamp( place, int3( 0 ), int3( grid.size ) - 1 ) );
	let packed = clusterLights[grid.firstCluster + ( cell.z * grid.size.y + cell.y ) * grid.size.x + cell.x];

	cluster_t cluster;
	cluster.first = grid.firstCluster + ( packed >> 8 );
	cluster.num = packed & 255;
	return cluster;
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
float3 RectColor<Images : ILightImages>( lightParms_t parms, float3 place, float spread, Images images ) {
	let size = float2( length( parms.halfWidth ), length( parms.halfHeight ) ) * 2.0;
	let pixels = images.GetSize();
	let blurred = clamp( spread * pixels / size, 1.0, pixels );
	let level = log2( max( blurred.x, blurred.y ) );

	// nothing from the other side of the image
	let limit = 1.0 - min( exp2( level ) / pixels, 1.0 );
	let offset = place - parms.origin;
	let x = clamp( dot( offset, parms.halfWidth ) / dot( parms.halfWidth, parms.halfWidth ), -limit.x, limit.x );
	let y = clamp( dot( offset, parms.halfHeight ) / dot( parms.halfHeight, parms.halfHeight ), -limit.y, limit.y );
	let point = float4( parms.origin + x * parms.halfWidth + y * parms.halfHeight, 1.0 );
	return images.GetLevel( float2( dot( point, parms.projection[0] ), dot( point, parms.projection[1] ) ), level );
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
float3 AreaLightAmount<Images : ILightImages>( lightParms_t parms, viewedPoint_t viewed, Images images, inout light_t light ) {
	let toOrigin = parms.origin - viewed.position;
	let width = parms.halfWidth;
	let height = parms.halfHeight;
	float3 toClosest;

	light.isArea = true;
	if ( parms.type == LIGHT_RECT ) {
		if ( dot( toOrigin, parms.direction ) >= 0.0 ) {
			return float3( 0.0 );		// behind it
		}
		light.corners[0] = toOrigin + width - height;
		light.corners[1] = toOrigin - width - height;
		light.corners[2] = toOrigin - width + height;
		light.corners[3] = toOrigin + width + height;
		toClosest = toOrigin - width * clamp( dot( toOrigin, width ) / dot( width, width ), -1.0, 1.0 )
							- height * clamp( dot( toOrigin, height ) / dot( height, height ), -1.0, 1.0 );
	} else {
		SetCapsuleCorners( parms, toOrigin, light );
		toClosest = toOrigin - width * clamp( dot( toOrigin, width ) / max( dot( width, width ), 0.0001 ), -1.0, 1.0 );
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

	if ( parms.type == LIGHT_RECT ) {
		let ray = reflect( -viewed.toViewer, viewed.normal );
		let toReflected = ClosestOnArea( light.corners, ray );
		let color = RectColor( parms, viewed.position + toClosest, length( toClosest ), images );
		let reflected = RectColor( parms, viewed.position + toReflected, length( toReflected ) * viewed.roughness * viewed.roughness * 2.0, images );
		amount *= color;
		light.highlights *= reflected / max( color, 0.001 );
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
	public float3				positionDx;			// how much the position changes from one pixel to the next one
	public float3				positionDy;
};

float2 ProjectedCoord( lightParms_t parms, float3 position ) {
	let point = float4( position, 1.0 );
	return float2( dot( point, parms.projection[0] ), dot( point, parms.projection[1] ) ) / dot( point, parms.projection[2] );
}

/*
	False if none of the light gets to a triangle's pixel, which is a lot faster than finding out how much does. A triangle
	that faces away from the light gets nothing, even if its normal map has bumps that face the light
*/
public bool LightReaches( lightParms_t parms, float3 position, float3 triangleNormal ) {
	if ( parms.type == LIGHT_VOLUME ) {
		return true;
	}
	if ( parms.type == LIGHT_DIRECTIONAL ) {
		return dot( triangleNormal, parms.direction ) < 0.0;
	}
	let toLight = parms.origin - position;
	let isArea = parms.type == LIGHT_RECT || parms.type == LIGHT_CAPSULE;
	let size = isArea ? length( parms.halfWidth ) + length( parms.halfHeight ) : 0.0;
	let range = ( 1.0 / parms.inverseRadius ) + size;
	if ( dot( toLight, toLight ) >= range * range ) {
		return false;
	}
	let extra = isArea ? abs( dot( triangleNormal, parms.halfWidth ) ) + abs( dot( triangleNormal, parms.halfHeight ) ) + parms.sourceRadius : 0.0;
	if ( dot( triangleNormal, toLight ) + extra <= 0.0 ) {
		return false;
	}
	if ( parms.type == LIGHT_RECT ) {
		return dot( toLight, parms.direction ) < 0.0;
	}
	if ( parms.type == LIGHT_SPOT ) {
		return -dot( toLight, parms.direction ) * parms.coneScale + parms.coneOffset * length( toLight ) > 0.0;
	}
	return true;
}

/*
	How much light a surface gets that faces the light. It has to be multiplied by the color of the light.

	The light gets darker with the square of the distance, as in the real world, and something like the window from "Real
	Shading in Unreal Engine 4" by Brian Karis makes it end at its radius.
*/
public float3 LightAmount<Images : ILightImages>( lightParms_t parms, viewedPoint_t viewed, Images images, out light_t light ) {
	let position = viewed.position;
	let point = float4( position, 1.0 );
	var amount = float3( 1.0 );

	light = {};
	light.direction = viewed.triangleNormal;
	light.highlights = float3( parms.highlights );
	if ( parms.type == LIGHT_RECT || parms.type == LIGHT_CAPSULE ) {
		return AreaLightAmount( parms, viewed, images, light );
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
		let coord = ProjectedCoord( parms, position );
		amount *= images.GetProjected( coord, ProjectedCoord( parms, position + viewed.positionDx ) - coord, ProjectedCoord( parms, position + viewed.positionDy ) - coord );
	}
	if ( parms.type == LIGHT_SPOT ) {
		let cone = saturate( -dot( light.direction, parms.direction ) * parms.coneScale + parms.coneOffset );
		amount *= cone * cone;
	} else if ( parms.type == LIGHT_VOLUME ) {
		let depth = dot( point, parms.projection[3] );
		amount *= images.GetFalloff( depth );

		// not outside of the box
		let place = float3( dot( point, parms.projection[0] ), dot( point, parms.projection[1] ), depth );
		if ( any( abs( place - 0.5 ) > 0.5 ) ) {
			amount = float3( 0.0 );
		}
	}

	if ( all( amount <= 0.0 ) ) {
		return float3( 0.0 );		// it's outside of the light, so its shadows don't matter
	}
	return amount * ShadowFactor( position, viewed.triangleNormal, light.direction, parms.origin, parms.firstShadowView, parms.numShadowViews );
}
