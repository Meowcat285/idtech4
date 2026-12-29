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
	What a probe has captured around it: the light that comes from everywhere, and reflections.
*/

module probe;

import common;
__exported import bakedlight;

// the same as in RenderBackend_local.h
public struct probeParms_t {
	public float4				toBox[3];			// from the world to the box, which goes from -1 to 1 in each direction
	public float4				radius;				// of the box in the world, and how far it fades out
	public float4				origin;				// where it was captured
	public float				strength;
	public uint					slot;
	public uint					hasBox;				// 0 if it is for every place
	public uint					unused;
};

[[vk::binding( 4, 0 )]]
StructuredBuffer<probeParms_t>	probes;
[[vk::binding( 5, 0 )]]
TextureCubeArray<float4>		probeReflections;	// smaller levels are for rougher surfaces
[[vk::binding( 6, 0 )]]
TextureCubeArray<float4>		probeLight;		// from the whole half in front of a surface
[[vk::binding( 129, 0 )]]
SamplerState					probeSampler;

// the same as NUM_PROBE_LEVELS in Probe_NVRHI.cpp
static const float LAST_LEVEL = 5.0;

// what is around a point
public struct surroundings_t {
	internal float3				position;
	internal uint				firstProbe;
	internal uint				numProbes;
	internal bakedPoint_t		baked;

	// how much of a probe the point gets
	internal float GetWeight( probeParms_t parms ) {
		if ( parms.hasBox == 0 ) {
			return 1.0;
		}
		let outside = max( ( abs( GetBoxPosition( parms ) ) - 1.0 ) * parms.radius.xyz, float3( 0.0 ) );
		return saturate( 1.0 - max( outside.x, max( outside.y, outside.z ) ) / max( parms.radius.w, 0.01 ) );
	}

	internal float3 GetBoxPosition( probeParms_t parms ) {
		let point = float4( position, 1.0 );
		return float3( dot( point, parms.toBox[0] ), dot( point, parms.toBox[1] ), dot( point, parms.toBox[2] ) );
	}

	// The light from all directions in front of a surface that faces this way. A white surface that isn't shiny
	// has the same color
	public float3 GetLight( float3 normal ) {
		if ( baked.HasLight() ) {
			return baked.GetLight( normal );
		}
		return GetProbesLight( normal );
	}

	float3 GetProbesLight( float3 normal ) {
		var light = float3( 0.0 );
		var left = 1.0;

		// the smallest one is the first one, and the others get what it leaves
		for ( uint i = 0; i < numProbes && left > 0.0; i++ ) {
			let parms = probes[firstProbe + i];
			let weight = GetWeight( parms ) * left;
			if ( weight > 0.0 ) {
				light += probeLight.SampleLevel( probeSampler, float4( normal, (float)parms.slot ), 0.0 ).rgb * ( weight * parms.strength );
				left -= weight;
			}
		}
		return light;
	}

	// What a mirror would show in this direction. It's more blurred if the roughness is higher
	public float3 GetReflection( float3 direction, float roughness ) {
		var light = float3( 0.0 );
		var left = 1.0;

		for ( uint i = 0; i < numProbes && left > 0.0; i++ ) {
			let parms = probes[firstProbe + i];
			let weight = GetWeight( parms ) * left;
			if ( weight > 0.0 ) {
				var fromProbe = direction;
				if ( parms.hasBox != 0 ) {
					// where the reflection is on the walls of the box, as the probe sees it
					let start = clamp( GetBoxPosition( parms ), float3( -1.0 ), float3( 1.0 ) );
					let step = float3( dot( direction, parms.toBox[0].xyz ), dot( direction, parms.toBox[1].xyz ), dot( direction, parms.toBox[2].xyz ) );
					let distances = ( select( step > 0.0, float3( 1.0 ), float3( -1.0 ) ) - start ) / select( abs( step ) > 0.000001, step, float3( 0.000001 ) );
					let distance = min( abs( distances.x ), min( abs( distances.y ), abs( distances.z ) ) );
					fromProbe = position + direction * distance - parms.origin.xyz;
				}
				light += probeReflections.SampleLevel( probeSampler, float4( fromProbe, (float)parms.slot ), roughness * LAST_LEVEL ).rgb * ( weight * parms.strength );
				left -= weight;
			}
		}
		return baked.HasLight() ? light * baked.GetReflectionShare( GetProbesLight( baked.triangleNormal ) ) : light;
	}
};

public surroundings_t GetSurroundings( float3 position, uint firstProbe, uint numProbes, bakedPoint_t baked ) {
	surroundings_t surroundings;

	surroundings.position = position;
	surroundings.firstProbe = firstProbe;
	surroundings.numProbes = numProbes;
	surroundings.baked = baked;
	return surroundings;
}
