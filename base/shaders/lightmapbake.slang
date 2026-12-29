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
	Calculates the light of lightmaps and of the probe grid, see Lightmap_NVRHI.cpp. Rays are traced through a tree of
	boxes, so this works without ray tracing hardware.

	Each entry point works on the numbers from parms.first on. The engine splits the work, because drivers don't
	allow a call that takes too long.

	Light is stored as what a white surface reflects, like everywhere else in the engine. The light that a surface sends
	in every direction is then simply this multiplied by its color.
*/

module lightmapbake;

// the next ones are the same as in Lightmap.h

struct bakeNode_t {
	float3						mins;
	uint						first;
	float3						maxs;
	uint						next;
};

struct bakeTriangle_t {
	float3						corner;
	uint						page;
	float3						edge1;
	uint						isTwoSided;
	float3						edge2;
	uint						unused1;
	float2						coord;
	float2						coordEdge1;
	float2						coordEdge2;
	float2						unused2;
	float3						color;
	uint						unused3;
};

struct bakeTexel_t {
	float3						position;
	uint						coord;
	float3						inside;
	uint						page;
	float3						normal;
	uint						chart;
};

// the next two are the same as in Lightmap_NVRHI.cpp

struct bakeLight_t {
	float3						origin;
	uint						type;
	float3						direction;
	float						inverseRadius;
	float3						halfWidth;
	float						sourceRadius;
	float3						halfHeight;
	uint						castsShadows;
	float3						color;
	uint						channel;			// in the shadows, from 1 on. 0 if it isn't there
	float						coneScale;
	float						coneOffset;
	uint						isStatic;			// all of its light is baked, not just what walls reflect
	float						unused;
};

struct bakeParms_t {
	uint						first;
	uint						count;
	uint						light;				// or the first ray
	uint						numRays;
	uint						numLights;
	uint						pageSize;
	uint						numPages;
	uint						probesPerRow;
	float3						gridOrigin;
	float						gridSpacing;
	uint						gridSizeX;
	uint						gridSizeY;
	uint						seed;
	uint						totalRays;			// in the last round, and otherwise 0
	float3						sky;				// light from where nothing is
	uint						unused;
};

[[vk::binding( 0, 0 )]]
StructuredBuffer<bakeNode_t>		nodes;
[[vk::binding( 1, 0 )]]
StructuredBuffer<bakeTriangle_t>	triangles;
[[vk::binding( 2, 0 )]]
StructuredBuffer<bakeTexel_t>		texels;
[[vk::binding( 3, 0 )]]
StructuredBuffer<bakeLight_t>		lights;
[[vk::binding( 4, 0 )]]
StructuredBuffer<uint>				texelNumbers;	// for each place of all pages, from 1 on

// for each texel
[[vk::binding( 384, 0 )]]
RWStructuredBuffer<float4>			positions;		// where its rays start, and 0 if it's inside of something
[[vk::binding( 385, 0 )]]
RWStructuredBuffer<float4>			direct;			// from lights
[[vk::binding( 386, 0 )]]
RWStructuredBuffer<float4>			gathered;		// from other surfaces, with the number of rays
[[vk::binding( 387, 0 )]]
RWStructuredBuffer<float4>			directions;		// three for each texel, see AddDirection
[[vk::binding( 388, 0 )]]
RWStructuredBuffer<float4>			finished;		// all light that it gets
[[vk::binding( 389, 0 )]]
RWStructuredBuffer<uint>			shadows;		// one byte for each channel
[[vk::binding( 390, 0 )]]
RWStructuredBuffer<float4>			probeRays;		// the light that arrives, and how far it was. That is negative inside of something
[[vk::binding( 391, 0 )]]
RWStructuredBuffer<float4>			probeGrid;
[[vk::binding( 392, 0 )]] [[vk::image_format( "rg16f" )]]
RWTexture2D<float2>					probeDistances;
[[vk::binding( 393, 0 )]] [[vk::image_format( "rgba16f" )]]
RWTexture2DArray<float4>			lightmaps;
[[vk::binding( 394, 0 )]] [[vk::image_format( "rgba8" )]]
RWTexture2DArray<float4>			lightmapDirections;
[[vk::binding( 395, 0 )]] [[vk::image_format( "rgba8" )]]
RWTexture2DArray<float4>			lightmapShadows;
[[vk::binding( 396, 0 )]]
RWStructuredBuffer<float4>			staticLight;	// the part of the direct light that comes from static lights

[[vk::push_constant]]
ConstantBuffer<bakeParms_t>			parms;

static const float PI = 3.14159265;
static const float SURFACE_OFFSET = 0.1;			// rays start this far in front of a surface
static const float NO_HIT = 1000000.0;
static const float SUN_DISTANCE = 100000.0;
static const uint NUM_LIGHT_SAMPLES = 64;
static const uint NUM_PROBE_RAYS = 256;				// the same as in Lightmap_NVRHI.cpp

// the same as lightType_t
static const uint LIGHT_POINT = 0;
static const uint LIGHT_SPOT = 1;
static const uint LIGHT_DIRECTIONAL = 2;
static const uint LIGHT_RECT = 4;
static const uint LIGHT_CAPSULE = 5;

/*
	Random numbers

	The same place always gets the same ones. Texels on both sides of a seam are at the same place, so they get the same light.
*/

uint Hash( uint value ) {
	let state = value * 747796405u + 2891336453u;
	let word = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}

float2 RandomStart( float3 position ) {
	let place = int3( round( position * 4.0 ) );
	let first = Hash( (uint)place.x + Hash( (uint)place.y + Hash( (uint)place.z + Hash( parms.seed ) ) ) );
	return float2( first >> 8, Hash( first ) >> 8 ) / 16777216.0;
}

// They fill the square evenly. The sequence is R2 by Martin Roberts
float2 SamplePoint( float2 start, uint number ) {
	// whole numbers, because a float isn't exact enough for thousands of samples
	let steps = uint2( number * 3242174889u, number * 2447445414u );
	return frac( start + float2( steps >> 8 ) / 16777216.0 );
}

float3x3 AxesAround( float3 normal ) {
	let side = normalize( cross( normal, abs( normal.z ) < 0.9 ? float3( 0.0, 0.0, 1.0 ) : float3( 1.0, 0.0, 0.0 ) ) );
	return float3x3( side, cross( normal, side ), normal );
}

float3 CosineDirection( float2 sample, float3 normal ) {
	let radius = sqrt( sample.x );
	let angle = 2.0 * PI * sample.y;
	return normalize( mul( float3( radius * cos( angle ), radius * sin( angle ), sqrt( max( 1.0 - sample.x, 0.0 ) ) ), AxesAround( normal ) ) );
}

/*
	Rays
*/

struct hit_t {
	float						distance;
	uint						triangle;
	float2						place;				// along the two edges
	bool						isBehind;			// it's the back of the triangle
};

hit_t TraceRay( float3 start, float3 direction, float maxDistance, bool anyHit ) {
	hit_t hit;
	hit.distance = maxDistance;
	hit.triangle = 0;
	hit.place = float2( 0.0 );
	hit.isBehind = false;

	let inverse = 1.0 / select( abs( direction ) > 0.0000001, direction, float3( 0.0000001 ) );
	let numNodes = nodes[0].next & 0xFFFFFF;
	uint number = 0;
	while ( number < numNodes ) {
		let node = nodes[number];
		let toMins = ( node.mins - start ) * inverse;
		let toMaxs = ( node.maxs - start ) * inverse;
		let near = min( toMins, toMaxs );
		let far = max( toMins, toMaxs );
		let enter = max( max( near.x, near.y ), max( near.z, 0.0 ) );
		let leave = min( min( far.x, far.y ), min( far.z, hit.distance ) );
		if ( enter > leave ) {
			number = node.next & 0xFFFFFF;
			continue;
		}
		number++;
		let numTriangles = node.next >> 24;
		for ( uint i = 0; i < numTriangles; i++ ) {
			let triangle = triangles[node.first + i];
			let across = cross( direction, triangle.edge2 );
			let facing = dot( triangle.edge1, across );
			if ( abs( facing ) < 0.0000001 ) {
				continue;
			}
			let offset = start - triangle.corner;
			let x = dot( offset, across ) / facing;
			let other = cross( offset, triangle.edge1 );
			let y = dot( direction, other ) / facing;
			let distance = dot( triangle.edge2, other ) / facing;
			if ( x < 0.0 || y < 0.0 || x + y > 1.0 || distance < 0.0 || distance >= hit.distance ) {
				continue;
			}
			hit.distance = distance;
			hit.triangle = node.first + i;
			hit.place = float2( x, y );
			hit.isBehind = facing < 0.0 && triangle.isTwoSided == 0;
			if ( anyHit ) {
				return hit;
			}
		}
	}
	return hit;
}

bool IsBlocked( float3 start, float3 end ) {
	let ray = end - start;
	let distance = length( ray );
	return distance > 0.02 && TraceRay( start, ray / distance, distance - 0.01, true ).distance < distance - 0.01;
}

/*
	Lights
*/

struct lightSample_t {
	float3						position;
	float						amount;				// for a surface that faces this way, without shadows
};

// The same light as in light.slang, but from one place on the lamp
lightSample_t SampleLight( bakeLight_t light, float3 position, float2 sample ) {
	let toOrigin = light.origin - position;
	lightSample_t result;
	result.position = light.origin;
	result.amount = 0.0;

	if ( light.type == LIGHT_RECT || light.type == LIGHT_CAPSULE ) {
		let width = light.halfWidth;
		let height = light.halfHeight;
		var toClosest = toOrigin - width * clamp( dot( toOrigin, width ) / max( dot( width, width ), 0.0001 ), -1.0, 1.0 );
		var side = height;
		if ( light.type == LIGHT_RECT ) {
			if ( dot( toOrigin, light.direction ) >= 0.0 ) {
				return result;
			}
			toClosest -= height * clamp( dot( toOrigin, height ) / max( dot( height, height ), 0.0001 ), -1.0, 1.0 );
		} else {
			side = cross( light.direction, toOrigin );
			side = length( side ) > 0.001 ? normalize( side ) * light.sourceRadius : AxesAround( light.direction )[0] * light.sourceRadius;
		}
		let fraction = dot( toClosest, toClosest ) * light.inverseRadius * light.inverseRadius;
		let window = saturate( 1.0 - fraction * fraction );
		result.position += width * ( sample.x * 2.0 - 1.0 ) + side * ( sample.y * 2.0 - 1.0 );
		let ray = result.position - position;
		let distanceSquared = max( dot( ray, ray ), 0.01 );
		let direction = ray / sqrt( distanceSquared );
		var facing = -dot( direction, light.direction );
		if ( light.type == LIGHT_CAPSULE ) {
			// its middle has another size from each side, and its ends look like a ball from everywhere
			let middle = 4.0 * length( width ) * light.sourceRadius;
			let ends = PI * light.sourceRadius * light.sourceRadius;
			facing = ( middle * length( cross( direction, light.direction ) ) + ends ) / ( middle + ends );
		}
		result.amount = window * window * max( facing, 0.0 ) / distanceSquared;
		return result;
	}

	if ( light.type == LIGHT_DIRECTIONAL ) {
		let axes = AxesAround( light.direction );
		let angle = 2.0 * PI * sample.y;
		let side = ( axes[0] * cos( angle ) + axes[1] * sin( angle ) ) * ( sqrt( sample.x ) * light.sourceRadius );
		result.position = position + ( side - light.direction ) * SUN_DISTANCE;
		result.amount = 1.0;
		return result;
	}

	let distanceSquared = max( dot( toOrigin, toOrigin ), 0.0001 );
	let fraction = distanceSquared * light.inverseRadius * light.inverseRadius;
	let window = saturate( 1.0 - fraction * fraction );
	let direction = toOrigin / sqrt( distanceSquared );
	result.amount = window * window / max( distanceSquared, max( light.sourceRadius * light.sourceRadius, 1.0 ) );
	if ( light.type == LIGHT_SPOT ) {
		let cone = saturate( -dot( direction, light.direction ) * light.coneScale + light.coneOffset );
		result.amount *= cone * cone;
	}
	// a disc that faces the surface
	let axes = AxesAround( direction );
	let angle = 2.0 * PI * sample.y;
	result.position += ( axes[0] * cos( angle ) + axes[1] * sin( angle ) ) * ( sqrt( sample.x ) * light.sourceRadius );
	return result;
}

struct lightSum_t {
	float						amount;				// with shadows
	float						shadow;				// 1 if nothing is in the way
	float4						arriving;			// The amount in the air there, and in xyz multiplied by its direction
};

// all of the light that a surface gets from a lamp, or a place in the air if the normal is 0
lightSum_t GetLampLight( bakeLight_t light, float3 position, float3 normal, uint numSamples, float2 start ) {
	lightSum_t sum;
	sum.amount = 0.0;
	sum.shadow = 0.0;
	sum.arriving = float4( 0.0 );
	if ( light.sourceRadius <= 0.0 && light.type != LIGHT_RECT ) {
		numSamples = 1;
	}

	var unshadowed = 0.0;
	for ( uint i = 0; i < numSamples; i++ ) {
		let sample = SampleLight( light, position, SamplePoint( start, i ) );
		let direction = normalize( sample.position - position );
		let amount = sample.amount * ( any( normal != 0.0 ) ? max( dot( direction, normal ), 0.0 ) : 1.0 );
		if ( amount <= 0.0 ) {
			continue;
		}
		unshadowed += amount;
		if ( light.castsShadows == 0 || !IsBlocked( position, sample.position ) ) {
			sum.amount += amount;
			sum.arriving += float4( direction, 1.0 ) * sample.amount;
		}
	}
	if ( unshadowed > 0.0 ) {
		sum.shadow = sum.amount / unshadowed;
	}
	sum.amount /= (float)numSamples;
	sum.arriving /= (float)numSamples;
	return sum;
}

// what comes back from a surface that a ray has hit
float3 GetReflectedLight( hit_t hit, float3 position, float2 start ) {
	let triangle = triangles[hit.triangle];
	if ( hit.isBehind ) {
		return float3( 0.0 );
	}
	if ( triangle.page != 0 ) {
		let coord = min( uint2( max( triangle.coord + hit.place.x * triangle.coordEdge1 + hit.place.y * triangle.coordEdge2, float2( 0.0 ) ) ), uint2( parms.pageSize - 1 ) );
		let number = texelNumbers[( ( triangle.page - 1 ) * parms.pageSize + coord.y ) * parms.pageSize + coord.x];
		return number == 0 ? float3( 0.0 ) : finished[number - 1].rgb * triangle.color;
	}
	// it isn't in a lightmap
	let normal = normalize( cross( triangle.edge1, triangle.edge2 ) );
	var light = float3( 0.0 );
	for ( uint i = 0; i < parms.numLights; i++ ) {
		light += GetLampLight( lights[i], position + normal * SURFACE_OFFSET, normal, 1, start ).amount * lights[i].color;
	}
	return light * triangle.color;
}

float Brightness( float3 color ) {
	return dot( color, float3( 0.2126, 0.7152, 0.0722 ) );
}

/*
	Texels
*/

// The average of the light from all directions, and in xyz the average of the light multiplied by its direction
void AddDirection( uint number, float4 arriving, float3 color ) {
	for ( uint i = 0; i < 3; i++ ) {
		directions[number * 3 + i] = directions[number * 3 + i] + arriving * color[i];
	}
}

// finds out where the rays of a texel start
[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void PrepareTexels( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let number = parms.first + id.x;
	let texel = texels[number];

	// The middle of a texel at the edge of a face can be behind the next wall
	var position = texel.position + texel.normal * SURFACE_OFFSET;
	let inside = texel.inside + texel.normal * SURFACE_OFFSET;
	let outward = position - inside;
	if ( length( outward ) > 0.01 && IsBlocked( inside - normalize( outward ) * SURFACE_OFFSET, position ) ) {
		position = inside - normalize( outward ) * 0.25;
	}

	// what is under a wall sees that wall from the inside
	var numBehind = 0;
	for ( uint i = 0; i < 32; i++ ) {
		let hit = TraceRay( position, CosineDirection( SamplePoint( float2( 0.5 ), i ), texel.normal ), NO_HIT, false );
		if ( hit.distance < NO_HIT && hit.isBehind ) {
			numBehind++;
		}
	}
	positions[number] = float4( position, numBehind > 8 ? 0.0 : 1.0 );
	direct[number] = float4( 0.0 );
	gathered[number] = float4( 0.0 );
	staticLight[number] = float4( 0.0 );
	for ( uint i = 0; i < 3; i++ ) {
		directions[number * 3 + i] = float4( 0.0 );
	}
	finished[number] = float4( 0.0 );
	shadows[number] = 0;
}

// adds the light of one lamp
[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void LightTexels( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let number = parms.first + id.x;
	let place = positions[number];
	let light = lights[parms.light];
	let sum = GetLampLight( light, place.xyz, texels[number].normal, NUM_LIGHT_SAMPLES, RandomStart( place.xyz ) );
	if ( light.channel != 0 ) {
		shadows[number] = shadows[number] | (uint)round( sum.shadow * 255.0 ) << ( ( light.channel - 1 ) * 8 );
	}
	direct[number] = direct[number] + float4( sum.amount * light.color, 0.0 );
	if ( light.isStatic != 0 ) {
		staticLight[number] = staticLight[number] + float4( sum.amount * light.color, 0.0 );
		// a surface that faces the light gets four times as much as the average
		AddDirection( number, sum.arriving * 0.25, light.color );
	}
}

// forgets the light that surfaces have reflected, so that the next round can start
[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void ClearGathered( uint3 id : SV_DispatchThreadID ) {
	if ( id.x < parms.count ) {
		gathered[parms.first + id.x] = float4( 0.0 );
	}
}

[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void GatherTexels( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let number = parms.first + id.x;
	let place = positions[number];
	let start = RandomStart( place.xyz );
	var sum = float4( 0.0 );
	for ( uint i = 0; i < parms.numRays; i++ ) {
		let sample = SamplePoint( start, parms.light + i );
		let ray = CosineDirection( sample, texels[number].normal );
		let hit = TraceRay( place.xyz, ray, NO_HIT, false );
		let light = hit.distance < NO_HIT ? GetReflectedLight( hit, place.xyz + ray * hit.distance, sample.yx ) : parms.sky;
		sum += float4( light, 1.0 );
		if ( parms.totalRays != 0 ) {
			// there are more rays where the cosine is larger, so those have to count less
			let share = 0.25 / max( dot( ray, texels[number].normal ), 0.05 );
			AddDirection( number, float4( ray, 1.0 ) * ( share / (float)parms.totalRays ), light );
		}
	}
	gathered[number] = gathered[number] + sum;
}

struct texelLight_t {
	float3						direct;
	float3						staticLight;
	float3						reflected;
	float4						directions[3];
	float4						shadows;
};

// Texels that are inside of something get the light of their neighbors, and the noise of the rays gets blurred a bit
texelLight_t GetTexelLight( uint number ) {
	let texel = texels[number];
	let coord = int2( texel.coord & 0xFFFF, texel.coord >> 16 );
	let isValid = positions[number].w != 0.0;
	texelLight_t light;
	light.direct = float3( 0.0 );
	light.staticLight = float3( 0.0 );
	for ( uint i = 0; i < 3; i++ ) {
		light.directions[i] = float4( 0.0 );
	}
	light.reflected = float3( 0.0 );
	light.shadows = float4( 0.0 );

	var total = 0.0;
	for ( int radius = 1; radius <= 4 && total == 0.0; radius++ ) {
		for ( int y = -radius; y <= radius; y++ ) {
			for ( int x = -radius; x <= radius; x++ ) {
				let place = coord + int2( x, y );
				if ( any( place < 0 ) || any( place >= (int)parms.pageSize ) ) {
					continue;
				}
				let other = texelNumbers[( ( texel.page - 1 ) * parms.pageSize + (uint)place.y ) * parms.pageSize + (uint)place.x];
				if ( other == 0 || texels[other - 1].chart != texel.chart || positions[other - 1].w == 0.0 ) {
					continue;
				}
				let weight = exp( -0.5 * (float)( x * x + y * y ) );
				light.reflected += gathered[other - 1].rgb / max( gathered[other - 1].w, 1.0 ) * weight;
				light.direct += direct[other - 1].rgb * weight;
				light.staticLight += staticLight[other - 1].rgb * weight;
				for ( uint i = 0; i < 3; i++ ) {
					light.directions[i] += directions[( other - 1 ) * 3 + i] * weight;
				}
				light.shadows += UnpackShadows( shadows[other - 1] ) * weight;
				total += weight;
			}
		}
	}
	if ( total > 0.0 ) {
		light.direct /= total;
		light.staticLight /= total;
		light.reflected /= total;
		light.shadows /= total;
	}
	if ( isValid || total == 0.0 ) {
		light.direct = direct[number].rgb;
		light.staticLight = staticLight[number].rgb;
		light.shadows = UnpackShadows( shadows[number] );
	}
	if ( total == 0.0 ) {
		// no neighbor knows better, as in the folds of a curtain
		light.reflected = gathered[number].rgb / max( gathered[number].w, 1.0 );
		for ( uint i = 0; i < 3; i++ ) {
			light.directions[i] = directions[number * 3 + i];
		}
	}
	return light;
}

float4 UnpackShadows( uint packed ) {
	return float4( float( packed & 0xFF ), float( ( packed >> 8 ) & 0xFF ), float( ( packed >> 16 ) & 0xFF ), float( packed >> 24 ) ) / 255.0;
}

// what the rays of the next round find
[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void FinishRound( uint3 id : SV_DispatchThreadID ) {
	if ( id.x < parms.count ) {
		let light = GetTexelLight( parms.first + id.x );
		finished[parms.first + id.x] = float4( light.direct + light.reflected, 0.0 );
	}
}

[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void WriteLightmaps( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let number = parms.first + id.x;
	let texel = texels[number];
	let light = GetTexelLight( number );
	let coord = uint3( texel.coord & 0xFFFF, texel.coord >> 16, texel.page - 1 );

	lightmaps[coord] = float4( light.staticLight + light.reflected, Brightness( light.direct + light.reflected ) );
	for ( uint i = 0; i < 3; i++ ) {
		let direction = light.directions[i].xyz / max( light.directions[i].w, 0.0000001 );
		lightmapDirections[uint3( coord.xy, coord.z * 3 + i )] = float4( direction * 0.5 + 0.5, 1.0 );
	}
	lightmapShadows[coord] = light.shadows;
}

/*
	The probe grid
*/

float3 ProbePosition( uint probe ) {
	let cell = uint3( probe % parms.gridSizeX, ( probe / parms.gridSizeX ) % parms.gridSizeY, probe / ( parms.gridSizeX * parms.gridSizeY ) );
	return parms.gridOrigin + float3( cell ) * parms.gridSpacing;
}

float3 ProbeRay( uint number ) {
	let z = 1.0 - ( 2.0 * (float)number + 1.0 ) / (float)NUM_PROBE_RAYS;
	let radius = sqrt( max( 1.0 - z * z, 0.0 ) );
	let angle = (float)number * 2.39996323;			// the golden angle
	return float3( radius * cos( angle ), radius * sin( angle ), z );
}

[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void TraceProbes( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let number = parms.first + id.x;
	let start = ProbePosition( number / NUM_PROBE_RAYS );
	let ray = ProbeRay( number % NUM_PROBE_RAYS );
	let hit = TraceRay( start, ray, NO_HIT, false );
	var light = parms.sky;
	if ( hit.distance < NO_HIT ) {
		light = GetReflectedLight( hit, start + ray * hit.distance, float2( 0.5 ) );
	}
	probeRays[number] = float4( light, hit.isBehind ? -hit.distance : hit.distance );
}

/*
	What a probe has for red, green and blue: the average light, and in xyz the average of the light multiplied by its
	direction, see GetProbeLight in bakedlight.slang
*/
[shader( "compute" )]
[numthreads( 8, 1, 1 )]
void LightProbes( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let probe = parms.first + id.x;
	let position = ProbePosition( probe );
	float4 all[3] = { float4( 0.0 ), float4( 0.0 ), float4( 0.0 ) };
	var numBehind = 0;
	for ( uint i = 0; i < NUM_PROBE_RAYS; i++ ) {
		let light = probeRays[probe * NUM_PROBE_RAYS + i];
		let ray = float4( ProbeRay( i ), 1.0 ) / (float)NUM_PROBE_RAYS;
		if ( light.w < 0.0 ) {
			numBehind++;
		}
		for ( int j = 0; j < 3; j++ ) {
			all[j] += ray * light[j];
		}
	}

	for ( uint i = 0; i < parms.numLights; i++ ) {
		if ( lights[i].isStatic == 0 ) {
			continue;
		}
		let sum = GetLampLight( lights[i], position, float3( 0.0 ), 16, float2( 0.5 ) );
		for ( int j = 0; j < 3; j++ ) {
			// a surface that faces the light gets four times as much as the average
			all[j] += sum.arriving * ( lights[i].color[j] * 0.25 );
		}
	}
	for ( int j = 0; j < 3; j++ ) {
		probeGrid[probe * 4 + j] = all[j];
	}
	probeGrid[probe * 4 + 3] = float4( numBehind * 10 > (int)NUM_PROBE_RAYS ? 0.0 : 1.0, 0.0, 0.0, 0.0 );
}

// one pixel of the distances. Each probe has 8 x 8 for all directions, and a border for the filter
[shader( "compute" )]
[numthreads( 64, 1, 1 )]
void WriteProbeDistances( uint3 id : SV_DispatchThreadID ) {
	if ( id.x >= parms.count ) {
		return;
	}
	let number = parms.first + id.x;
	let probe = number / 100;
	let pixel = uint2( number % 10, ( number / 10 ) % 10 );

	var flat = ( float2( pixel ) - 0.5 ) / 8.0 * 2.0 - 1.0;
	if ( abs( flat.x ) > 1.0 ) {
		flat = float2( sign( flat.x ) * ( 2.0 - abs( flat.x ) ), -flat.y );
	}
	if ( abs( flat.y ) > 1.0 ) {
		flat = float2( -flat.x, sign( flat.y ) * ( 2.0 - abs( flat.y ) ) );
	}
	var direction = float3( flat, 1.0 - abs( flat.x ) - abs( flat.y ) );
	if ( direction.z < 0.0 ) {
		direction.xy = ( 1.0 - abs( flat.yx ) ) * select( flat >= 0.0, float2( 1.0 ), float2( -1.0 ) );
	}
	direction = normalize( direction );

	var sum = float3( 0.0 );
	for ( uint i = 0; i < NUM_PROBE_RAYS; i++ ) {
		// nobody asks for more than the size of a cell
		let distance = min( abs( probeRays[probe * NUM_PROBE_RAYS + i].w ), parms.gridSpacing * 2.0 );
		let weight = pow( saturate( dot( ProbeRay( i ), direction ) ), 50.0 );
		sum += float3( distance, distance * distance, 1.0 ) * weight;
	}
	let tile = uint2( probe % parms.probesPerRow, probe / parms.probesPerRow );
	probeDistances[tile * 10 + pixel] = sum.xy / max( sum.z, 0.00001 );
}
