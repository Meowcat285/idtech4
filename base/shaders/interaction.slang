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
	One light that shines on one surface: diffuse and specular light on a bump mapped surface.
*/

module interaction;

import common;
import shadow;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				bumpMap : register( t0, space1 );
[[vk::binding( 1, 1 )]]
Texture2D<float4>				diffuseMap : register( t1, space1 );
[[vk::binding( 2, 1 )]]
Texture2D<float4>				specularMap : register( t2, space1 );
[[vk::binding( 3, 1 )]]
Texture2D<float4>				lightFalloff : register( t3, space1 );
[[vk::binding( 4, 1 )]]
Texture2D<float4>				lightProjection : register( t4, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					bumpSampler : register( s0, space1 );
[[vk::binding( 129, 1 )]]
SamplerState					diffuseSampler : register( s1, space1 );
[[vk::binding( 130, 1 )]]
SamplerState					specularSampler : register( s2, space1 );
[[vk::binding( 131, 1 )]]
SamplerState					falloffSampler : register( s3, space1 );
[[vk::binding( 132, 1 )]]
SamplerState					projectionSampler : register( s4, space1 );

struct interpolated_t {
	float4						position : SV_Position;
	float3						toLight : TEXCOORD0;		// in the surface's space
	float3						halfAngle : TEXCOORD1;		// in the surface's space
	float4						lightCoord : TEXCOORD2;		// S, T, Q, and S for the falloff image
	float2						bumpCoord : TEXCOORD3;
	float2						diffuseCoord : TEXCOORD4;
	float2						specularCoord : TEXCOORD5;
	float4						color : COLOR;
	float3						worldPosition : TEXCOORD6;
	float3						worldNormal : TEXCOORD7;
	nointerpolation uint		draw : DRAW;
};

float2 TexCoord( float2 texCoord, float4 rows[2] ) {
	let st = float4( texCoord, 0.0, 1.0 );

	return float2( dot( st, rows[0] ), dot( st, rows[1] ) );
}

float3 ToSurface( float3 direction, vertex_t input ) {
	return float3( dot( direction, input.tangent ), dot( direction, input.bitangent ), dot( direction, input.normal ) );
}

[shader( "vertex" )]
interpolated_t InteractionVertex( vertex_t input ) {
	let parms = interactions[input.draw];
	let position = float4( input.position, 1.0 );
	let toLight = parms.lightOrigin.xyz - input.position;
	let toView = parms.viewOrigin.xyz - input.position;
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.toLight = ToSurface( toLight, input );
	output.halfAngle = ToSurface( normalize( toLight ) + normalize( toView ), input );
	output.lightCoord = float4( dot( position, parms.lightProjection[0] ), dot( position, parms.lightProjection[1] ),
								dot( position, parms.lightProjection[2] ), dot( position, parms.lightProjection[3] ) );
	output.bumpCoord = TexCoord( input.texCoord, parms.bumpMatrix );
	output.diffuseCoord = TexCoord( input.texCoord, parms.diffuseMatrix );
	output.specularCoord = TexCoord( input.texCoord, parms.specularMatrix );
	output.color = VertexColor( input.color, parms.vertexColor );
	output.worldPosition = float3( dot( position, parms.modelMatrix[0] ), dot( position, parms.modelMatrix[1] ), dot( position, parms.modelMatrix[2] ) );
	output.worldNormal = float3( dot( input.normal, parms.modelMatrix[0].xyz ), dot( input.normal, parms.modelMatrix[1].xyz ), dot( input.normal, parms.modelMatrix[2].xyz ) );
	output.draw = input.draw;
	return output;
}

[shader( "fragment" )]
float4 InteractionPixel( interpolated_t input ) : SV_Target {
	let parms = interactions[input.draw];

	// the X axis is in the alpha channel
	let normal = normalize( bumpMap.Sample( bumpSampler, input.bumpCoord ).agb * 2.0 - 1.0 );
	let toLight = parms.ambientDirection.w != 0.0 ? parms.ambientDirection.xyz : normalize( input.toLight );

	var light = lightProjection.Sample( projectionSampler, input.lightCoord.xy / input.lightCoord.z ).rgb;
	light *= lightFalloff.Sample( falloffSampler, float2( input.lightCoord.w, 0.5 ) ).rgb;
	light *= saturate( dot( toLight, normal ) );
	light *= ShadowFactor( input.worldPosition, normalize( input.worldNormal ), parms.globalLightOrigin.xyz, parms.firstShadowView, parms.numShadowViews );

	let diffuse = diffuseMap.Sample( diffuseSampler, input.diffuseCoord ).rgb * parms.diffuseColor.rgb;

	// the same curve as the image _specularTable
	let highlight = saturate( saturate( dot( normalize( input.halfAngle ), normal ) ) * 4.0 - 3.0 );
	let specular = highlight * highlight * 2.0 * specularMap.Sample( specularSampler, input.specularCoord ).rgb * parms.specularColor.rgb;

	return float4( light * ( diffuse + specular ) * input.color.rgb, 1.0 );
}
