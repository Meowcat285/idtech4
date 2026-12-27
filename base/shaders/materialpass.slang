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
	What the engine puts around a material model. The engine adds the parameters of the material and a function for
	each kind of drawing, because they need the model's type. See idShaderCompiler::CompileModel.
*/

module materialpass;

__exported import material;
import common;
import shadow;

// only for lights
[[vk::binding( 0, 1 )]]
Texture2D<float4>				lightFalloff : register( t0, space1 );
[[vk::binding( 1, 1 )]]
Texture2D<float4>				lightProjection : register( t1, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					falloffSampler : register( s0, space1 );
[[vk::binding( 129, 1 )]]
SamplerState					projectionSampler : register( s1, space1 );

public struct materialParms_t<Model : IMaterialModel> {
	public Model				model;
	public SamplerState			imageSampler;
};

public struct interpolated_t {
	public float4				position : SV_Position;
	public float2				texCoord : TEXCOORD0;
	public float4				color : COLOR;
	public float3				worldPosition : TEXCOORD1;
	public float3				normal : TEXCOORD2;
	public float3				tangent : TEXCOORD3;
	public float3				bitangent : TEXCOORD4;
	public float4				lightCoord : TEXCOORD5;		// S, T, Q, and S for the falloff image
	public float				clipDistance : TEXCOORD6;
	public nointerpolation uint	draw : DRAW;
};

float3 ToWorld( float3 direction, float4 modelMatrix[3] ) {
	return float3( dot( direction, modelMatrix[0].xyz ), dot( direction, modelMatrix[1].xyz ), dot( direction, modelMatrix[2].xyz ) );
}

void SetWorldSpace( inout interpolated_t output, vertex_t input, float4 modelMatrix[3] ) {
	let position = float4( input.position, 1.0 );

	output.worldPosition = float3( dot( position, modelMatrix[0] ), dot( position, modelMatrix[1] ), dot( position, modelMatrix[2] ) );
	output.normal = ToWorld( input.normal, modelMatrix );
	output.tangent = ToWorld( input.tangent, modelMatrix );
	output.bitangent = ToWorld( input.bitangent, modelMatrix );
}

// for everything but lights
[shader( "vertex" )]
interpolated_t MaterialVertex( vertex_t input ) {
	let parms = draws[input.draw];
	let texCoord = float4( input.texCoord, 0.0, 1.0 );
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.texCoord = float2( dot( texCoord, parms.texMatrixS ), dot( texCoord, parms.texMatrixT ) );
	output.color = VertexColor( input.color, parms.vertexColor );
	SetWorldSpace( output, input, parms.modelMatrix );
	output.lightCoord = float4( 0.0 );
	output.clipDistance = dot( float4( input.position, 1.0 ), parms.clipPlane );
	output.draw = input.draw;
	return output;
}

[shader( "vertex" )]
interpolated_t MaterialLightVertex( vertex_t input ) {
	let parms = interactions[input.draw];
	let position = float4( input.position, 1.0 );
	let texCoord = float4( input.texCoord, 0.0, 1.0 );
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.texCoord = float2( dot( texCoord, parms.diffuseMatrix[0] ), dot( texCoord, parms.diffuseMatrix[1] ) );
	output.color = VertexColor( input.color, parms.vertexColor );
	SetWorldSpace( output, input, parms.modelMatrix );
	output.lightCoord = float4( dot( position, parms.lightProjection[0] ), dot( position, parms.lightProjection[1] ),
								dot( position, parms.lightProjection[2] ), dot( position, parms.lightProjection[3] ) );
	output.clipDistance = 0.0;
	output.draw = input.draw;
	return output;
}

pixel_t GetPixel( interpolated_t input, SamplerState imageSampler, float4 viewOrigin ) {
	pixel_t pixel;

	pixel.position = input.worldPosition;
	pixel.normal = normalize( input.normal );
	pixel.tangent = normalize( input.tangent );
	pixel.bitangent = normalize( input.bitangent );
	pixel.toViewer = normalize( viewOrigin.xyz - input.worldPosition );
	pixel.texCoord = input.texCoord;
	pixel.color = float4( LinearColor( input.color.rgb ), input.color.a );
	pixel.screenPosition = input.position.xy;
	pixel.time = viewOrigin.w;
	pixel.imageSampler = imageSampler;
	return pixel;
}

surface_t GetSurface<Model : IMaterialModel>( Model model, pixel_t pixel ) {
	surface_t surface = {};

	surface.normal = pixel.normal;
	model.GetSurface( pixel, surface );
	return surface;
}

// for the depth buffer, if the surface has holes
public float4 DepthPixel<Model : IMaterialModel>( ParameterBlock<materialParms_t<Model>> material, interpolated_t input ) {
	let parms = draws[input.draw];
	let surface = GetSurface( material.model, GetPixel( input, material.imageSampler, parms.viewOrigin ) );

	if ( input.clipDistance < 0.0 || surface.alpha < parms.alphaReference ) {
		discard;
	}
	return float4( 0.0, 0.0, 0.0, 1.0 );
}

public void ShadowPixel<Model : IMaterialModel>( ParameterBlock<materialParms_t<Model>> material, interpolated_t input ) {
	let parms = draws[input.draw];

	if ( GetSurface( material.model, GetPixel( input, material.imageSampler, parms.viewOrigin ) ).alpha < parms.alphaReference ) {
		discard;
	}
}

// the light that comes from the surface itself, and what it gets from everywhere
public float4 GlowPixel<Model : IMaterialModel>( ParameterBlock<materialParms_t<Model>> material, interpolated_t input ) {
	let parms = draws[input.draw];
	let pixel = GetPixel( input, material.imageSampler, parms.viewOrigin );
	let surface = GetSurface( material.model, pixel );

	var color = surface.emissive;
	if ( parms.numProbes > 0 ) {
		color += material.model.GetAmbient( surface, GetSurroundings( pixel.position, parms.firstProbe, parms.numProbes ), pixel.toViewer );
	}
	return float4( parms.linearColor != 0 ? color : ScreenColor( color ), saturate( surface.alpha ) );
}

// one light, and its color is in diffuseColor
public float4 LightPixel<Model : IMaterialModel>( ParameterBlock<materialParms_t<Model>> material, interpolated_t input ) {
	let parms = interactions[input.draw];
	let pixel = GetPixel( input, material.imageSampler, parms.viewOrigin );
	let surface = GetSurface( material.model, pixel );

	var light = lightProjection.Sample( projectionSampler, input.lightCoord.xy / input.lightCoord.z ).rgb;
	light *= lightFalloff.Sample( falloffSampler, float2( input.lightCoord.w, 0.5 ) ).rgb;
	light *= ShadowFactor( pixel.position, pixel.normal, parms.globalLightOrigin.xyz, parms.firstShadowView, parms.numShadowViews );
	light *= parms.diffuseColor.rgb;

	if ( parms.ambientDirection.w != 0.0 ) {
		// comes from everywhere, so there is no highlight
		let ambient = parms.ambientDirection.xyz;
		let toLight = normalize( ambient.x * pixel.tangent + ambient.y * pixel.bitangent + ambient.z * pixel.normal );
		return float4( light * surface.baseColor * ( 1.0 - surface.metallic ) * surface.alpha * saturate( dot( surface.normal, toLight ) ), 0.0 );
	}
	return float4( light * material.model.GetLight( surface, normalize( parms.globalLightOrigin.xyz - pixel.position ), pixel.toViewer ), 0.0 );
}
