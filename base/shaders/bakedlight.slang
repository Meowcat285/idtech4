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
	Light that was calculated before, see Lightmap.h. The faces of a level have it in lightmaps. Everything else gets it
	from a grid of probes, which know the light from all directions in one place.
*/

module bakedlight;

// drawParms_t::baked and interactionParms_t::baked, the same as in RenderBackend_local.h
public static const uint BAKED_GRID = 1;
public static const uint BAKED_LIGHTMAP = 2;
static const uint BAKED_SOURCE_MASK = 3;
static const uint BAKED_BOUNCE_ONLY = 4;			// the rest comes from lights that are drawn

// the same as in RenderBackend_local.h
struct bakedParms_t {
	float3						gridOrigin;
	float						gridSpacing;
	uint						gridSizeX;
	uint						gridSizeY;
	uint						gridSizeZ;
	uint						probesPerRow;		// in probeDistances
	float						pageSize;			// in texels
	uint						numPages;
	uint						unused1;
	uint						unused2;
};

// for each probe, see AddProbeLight in lightmapbake.slang
static const uint PROBE_SIZE = 7;
// the same as in lightmapbake.slang
static const float DISTANCE_SIZE = 8.0;
static const float DISTANCE_TILE = 10.0;

[[vk::binding( 14, 0 )]]
Texture2DArray<float4>			lightmaps;			// first all pages with all light, and then the light that was reflected
[[vk::binding( 15, 0 )]]
Texture2DArray<float4>			lightmapDirections;	// where it comes from, and how much of it
[[vk::binding( 16, 0 )]]
Texture2DArray<float4>			lightmapShadows;	// of up to four lights
[[vk::binding( 17, 0 )]]
StructuredBuffer<float4>		probeGrid;
[[vk::binding( 18, 0 )]]
Texture2D<float2>				probeDistances;		// how far away things are, and its square
[[vk::binding( 19, 0 )]]
StructuredBuffer<bakedParms_t>	bakedParms;
[[vk::binding( 129, 0 )]]
SamplerState					bakedSampler;

// a place on a surface
public struct bakedPoint_t {
	public uint					flags;				// drawParms_t::baked
	public uint					page;				// 0 if it isn't in a lightmap
	public float2				coord;				// in texels
	public float3				position;
	public float3				triangleNormal;

	public bool HasLight() {
		return flags != 0;
	}

	bool IsInLightmap() {
		return ( flags & BAKED_SOURCE_MASK ) == BAKED_LIGHTMAP && page != 0;
	}

	float3 GetLightmapCoord( uint layer ) {
		return float3( coord / bakedParms[0].pageSize, (float)layer );
	}

	// how much of a light arrives, or -1 if that isn't known. Channels start at 1
	public float GetShadow( uint channel ) {
		if ( channel == 0 || !IsInLightmap() ) {
			return -1.0;
		}
		return lightmapShadows.SampleLevel( bakedSampler, GetLightmapCoord( page - 1 ), 0.0 )[channel - 1];
	}

	// what a white surface reflects that faces this way
	public float3 GetLight( float3 normal ) {
		if ( !IsInLightmap() ) {
			return GetGridLight( normal );
		}
		if ( ( flags & BAKED_BOUNCE_ONLY ) != 0 ) {
			return lightmaps.SampleLevel( bakedSampler, GetLightmapCoord( bakedParms[0].numPages + page - 1 ), 0.0 ).rgb;
		}
		let light = lightmaps.SampleLevel( bakedSampler, GetLightmapCoord( page - 1 ), 0.0 ).rgb;
		let main = lightmapDirections.SampleLevel( bakedSampler, GetLightmapCoord( page - 1 ), 0.0 );
		let direction = main.xyz * 2.0 - 1.0;
		return light * lerp( 1.0, saturate( dot( normal, direction ) ) / max( dot( triangleNormal, direction ), 0.2 ), main.w );
	}

	/*
		A blend of the probes around it. Those that something hides, or that are behind the surface, don't count, or light would
		get through walls. The test with the distances is the one of variance shadow maps, as in "Dynamic Diffuse Global
		Illumination with Ray-Traced Irradiance Fields" by Zander Majercik and others
	*/
	float3 GetGridLight( float3 normal ) {
		let parms = bakedParms[0];
		let size = int3( (int)parms.gridSizeX, (int)parms.gridSizeY, (int)parms.gridSizeZ );
		let start = position + triangleNormal * ( parms.gridSpacing * 0.15 );
		let place = clamp( ( start - parms.gridOrigin ) / parms.gridSpacing, float3( 0.0 ), float3( size - 1 ) );
		let first = min( int3( place ), max( size - 2, int3( 0 ) ) );
		let between = place - float3( first );

		float4 sums[3] = { float4( 0.0 ), float4( 0.0 ), float4( 0.0 ) };
		var total = 0.0;
		let offset = ( flags & BAKED_BOUNCE_ONLY ) != 0 ? 3 : 0;
		for ( int i = 0; i < 8; i++ ) {
			let corner = int3( i & 1, ( i >> 1 ) & 1, i >> 2 );
			let cell = min( first + corner, size - 1 );
			let number = (uint)( cell.x + size.x * ( cell.y + size.y * cell.z ) );
			let isValid = probeGrid[number * PROBE_SIZE + 6].x;
			if ( isValid <= 0.0 ) {
				continue;
			}
			let shares = lerp( 1.0 - between, between, float3( corner ) );
			let toProbe = parms.gridOrigin + float3( cell ) * parms.gridSpacing - start;
			let distance = max( length( toProbe ), 0.001 );
			let facing = dot( toProbe / distance, triangleNormal ) * 0.5 + 0.5;
			var weight = max( shares.x * shares.y * shares.z, 0.0001 ) * ( facing * facing + 0.05 );

			let seen = GetDistances( number, -toProbe / distance, parms );
			if ( distance > seen.x + 1.0 ) {
				let variance = max( seen.y - seen.x * seen.x, 1.0 );
				let chance = variance / ( variance + ( distance - seen.x ) * ( distance - seen.x ) );
				weight *= max( chance * chance * chance, 0.0001 );
			}
			for ( int j = 0; j < 3; j++ ) {
				sums[j] += probeGrid[number * PROBE_SIZE + offset + j] * weight;
			}
			total += weight;
		}
		if ( total <= 0.0 ) {
			return float3( 0.0 );
		}
		return float3( GetProbeLight( sums[0] / total, normal ), GetProbeLight( sums[1] / total, normal ), GetProbeLight( sums[2] / total, normal ) );
	}

	float2 GetDistances( uint probe, float3 direction, bakedParms_t parms ) {
		let tile = float2( (float)( probe % parms.probesPerRow ), (float)( probe / parms.probesPerRow ) );
		var flat = direction.xy / ( abs( direction.x ) + abs( direction.y ) + abs( direction.z ) );
		if ( direction.z < 0.0 ) {
			flat = ( 1.0 - abs( flat.yx ) ) * select( flat >= 0.0, float2( 1.0 ), float2( -1.0 ) );
		}
		uint width, height;
		probeDistances.GetDimensions( width, height );
		let coord = tile * DISTANCE_TILE + 1.0 + ( flat * 0.5 + 0.5 ) * DISTANCE_SIZE;
		return probeDistances.SampleLevel( bakedSampler, coord / float2( width, height ), 0.0 );
	}
};

/*
	One color of a probe has the average light in w, and in xyz where it comes from. The formula makes a surface that
	faces away from a single light dark, which a simple sum doesn't. It is from "Reconstructing Diffuse Lighting from
	Spherical Harmonic Data" by Geomerics
*/
float GetProbeLight( float4 probe, float3 normal ) {
	let length = length( probe.xyz );
	if ( probe.w <= 0.0 || length <= 0.0 ) {
		return max( probe.w, 0.0 );
	}
	let share = min( length / probe.w, 1.0 );
	let facing = saturate( 0.5 + 0.5 * dot( probe.xyz / length, normal ) );
	let power = 1.0 + 2.0 * share;
	let even = ( 1.0 - share ) / ( 1.0 + share );
	return probe.w * ( even + ( 1.0 - even ) * ( power + 1.0 ) * pow( facing, power ) );
}
