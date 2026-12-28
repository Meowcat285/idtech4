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

// lightType_t in RenderWorld.h
public static const uint LIGHT_POINT = 0;
public static const uint LIGHT_SPOT = 1;
public static const uint LIGHT_DIRECTIONAL = 2;
public static const uint LIGHT_VOLUME = 3;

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
	public uint					unused1;
	public uint					unused2;
};

[[vk::binding( 7, 0 )]]
StructuredBuffer<lightParms_t>	lights;

// a light as a surface sees it
public struct light_t {
	public float3				direction;			// from the surface to the light
	public float				size;				// the radius of what glows, divided by its distance. 0 for a point
	public float				highlights;			// 1, or 0 for a light that has none
};

public lightParms_t GetLightParms( interactionParms_t parms ) {
	return lights[parms.light];
}

/*
	How much light a surface gets that faces the light. It has to be multiplied by the color of the light.

	The light gets darker with the square of the distance, as in the real world, and something like the window from "Real
	Shading in Unreal Engine 4" by Brian Karis makes it end at its radius.
*/
public float3 LightAmount( lightParms_t parms, float3 position, float3 normal, Texture2D<float4> projectionMap, SamplerState projectionSampler,
						Texture2D<float4> falloffMap, SamplerState falloffSampler, out light_t light ) {
	let point = float4( position, 1.0 );
	var amount = float3( 1.0 );

	light.highlights = parms.highlights;
	light.size = 0.0;
	if ( parms.type == LIGHT_VOLUME ) {
		light.direction = normal;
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

	return amount * ShadowFactor( position, normal, light.direction, parms.origin, parms.firstShadowView, parms.numShadowViews );
}
