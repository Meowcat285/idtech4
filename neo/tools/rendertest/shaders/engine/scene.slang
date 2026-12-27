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
	The part of the renderer that every material model shares: constants, skinning, shadows and lights.
	The registers have to match idTestScene.

	NVRHI expects textures, samplers, constants and buffers at different binding numbers in Vulkan. The
	compiler's options for that (-fvk-t-shift and so on) give everything in a ParameterBlock the same
	number, so the numbers are written here instead.
*/

module scene;

__exported import material;

public static const int NUM_LIGHTS = 2;
static const uint NO_NUMBER = 0xffffffff;

[[vk::binding( 256 )]]
cbuffer view_t : register( b0 ) {
	float4x4				viewProjection;
	float4x4				lightProjection[NUM_LIGHTS];
	float4					lightPosition[NUM_LIGHTS];		// w: 1 / shadow map size
	float4					lightColor[NUM_LIGHTS];
	float4					eyePosition;
};

struct object_t {
	float4x4				modelMatrix;
	float4					color;
	float4					parms;							// roughness, metallic, 1 for skinned, light for the shadow map
};

// written for every draw call, like the render parms of RBDOOM-3-BFG
[[vk::binding( 257 )]]
cbuffer draw_t : register( b1 ) {
	object_t				drawObject;
};

[[vk::binding( 0 )]]
StructuredBuffer<float4>	joints : register( t0 );		// three rows for each joint
[[vk::binding( 1 )]]
Texture2DArray<float>		shadowMaps : register( t1 );
// written once for all draw calls, like the engine does it
[[vk::binding( 2 )]]
StructuredBuffer<object_t>	objects : register( t2 );
[[vk::binding( 128 )]]
SamplerComparisonState		shadowSampler : register( s0 );

public struct vertex_t {
	public float3			position : POSITION;
	public float3			normal : NORMAL;
	public float2			texCoord : TEXCOORD0;
	public uint4			jointIndexes : JOINTS;
	public float4			jointWeights : WEIGHTS;
	public uint				number : NUMBER;				// in objects, or NO_NUMBER for drawObject
};

public struct interpolated_t {
	public float4			clip : SV_Position;
	public float3			position : POSITION;
	public float3			normal : NORMAL;
	public float2			texCoord : TEXCOORD0;
	public nointerpolation float4	color : COLOR0;
	public nointerpolation float2	roughMetal : COLOR1;
};

/*
================
GetObject
================
*/
object_t GetObject( vertex_t input ) {
	if ( input.number == NO_NUMBER ) {
		return drawObject;
	}
	return objects[input.number];
}

/*
================
TransformVertex
================
*/
interpolated_t TransformVertex( vertex_t input, object_t object, float4x4 projection ) {
	var position = float4( input.position, 1.0 );
	var normal = input.normal;

	if ( object.parms.z > 0.5 ) {
		float3x4 joint = {};
		for ( int i = 0; i < 4; i++ ) {
			let row = input.jointIndexes[i] * 3;
			joint += float3x4( joints[row], joints[row + 1], joints[row + 2] ) * input.jointWeights[i];
		}
		position = float4( mul( joint, position ), 1.0 );
		normal = mul( float3x3( joint ), normal );
	}

	interpolated_t output;
	let world = mul( object.modelMatrix, position );
	output.clip = mul( projection, world );
	output.position = world.xyz;
	output.normal = mul( float3x3( object.modelMatrix ), normal );
	output.texCoord = input.texCoord;
	output.color = object.color;
	output.roughMetal = object.parms.xy;
	return output;
}

[shader( "vertex" )]
interpolated_t SceneVertex( vertex_t input ) {
	return TransformVertex( input, GetObject( input ), viewProjection );
}

[shader( "vertex" )]
float4 ShadowVertex( vertex_t input ) : SV_Position {
	let object = GetObject( input );
	return TransformVertex( input, object, lightProjection[int( object.parms.w )] ).clip;
}

/*
================
GetShadow

Returns 0 for a pixel that the light doesn't reach
================
*/
float GetShadow( float3 position, float3 normal, int light ) {
	let clip = mul( lightProjection[light], float4( position + normal * 1.5, 1.0 ) );
	if ( clip.w <= 0.0 ) {
		return 0.0;
	}
	let projected = clip.xyz / clip.w;
	let texCoord = projected.xy * float2( 0.5, -0.5 ) + 0.5;
	// the edge of the cone
	let edge = 1.0 - smoothstep( 0.8, 1.0, length( projected.xy ) );
	if ( edge <= 0.0 ) {
		return 0.0;
	}

	float lit = 0.0;
	for ( int y = -1; y <= 1; y++ ) {
		for ( int x = -1; x <= 1; x++ ) {
			let offset = float2( x, y ) * lightPosition[light].w * 1.5;
			lit += shadowMaps.SampleCmpLevelZero( shadowSampler, float3( texCoord + offset, light ), projected.z - 0.0005 );
		}
	}
	return lit / 9.0 * edge;
}

/*
================
ShadePixel
================
*/
public float4 ShadePixel<Model : IMaterialModel>( ParameterBlock<Model> model, interpolated_t input ) {
	pixel_t pixel;
	pixel.position = input.position;
	pixel.normal = normalize( input.normal );
	pixel.toViewer = normalize( eyePosition.xyz - input.position );
	pixel.texCoord = input.texCoord;
	pixel.color = input.color;
	pixel.roughMetal = input.roughMetal;

	let surface = model.GetSurface( pixel );
	var color = surface.emissive + surface.baseColor * 0.04;
	for ( int i = 0; i < NUM_LIGHTS; i++ ) {
		let toLight = lightPosition[i].xyz - pixel.position;
		let distanceSquared = max( dot( toLight, toLight ), 1.0 );
		let light = lightColor[i].rgb / distanceSquared * GetShadow( pixel.position, pixel.normal, i );
		color += model.GetLight( surface, toLight / sqrt( distanceSquared ), pixel.toViewer ) * light;
	}
	return float4( color, 1.0 );
}
