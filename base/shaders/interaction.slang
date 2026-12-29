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
import light;
import shadow;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				bumpMap;
[[vk::binding( 1, 1 )]]
Texture2D<float4>				diffuseMap;
[[vk::binding( 2, 1 )]]
Texture2D<float4>				specularMap;
[[vk::binding( 3, 1 )]]
Texture2D<float4>				lightFalloff;
[[vk::binding( 4, 1 )]]
Texture2D<float4>				lightProjection;
[[vk::binding( 128, 1 )]]
SamplerState					bumpSampler;
[[vk::binding( 129, 1 )]]
SamplerState					diffuseSampler;
[[vk::binding( 130, 1 )]]
SamplerState					specularSampler;
[[vk::binding( 131, 1 )]]
SamplerState					falloffSampler;
[[vk::binding( 132, 1 )]]
SamplerState					projectionSampler;

struct interpolated_t {
	float4						position : SV_Position;
	float2						bumpCoord : TEXCOORD0;
	float2						diffuseCoord : TEXCOORD1;
	float2						specularCoord : TEXCOORD2;
	float4						color : COLOR;
	float3						worldPosition : TEXCOORD3;
	float3						normal : TEXCOORD4;
	float3						tangent : TEXCOORD5;
	float3						bitangent : TEXCOORD6;
	nointerpolation uint		draw : DRAW;
};

float2 TexCoord( float2 texCoord, float4 rows[2] ) {
	let st = float4( texCoord, 0.0, 1.0 );

	return float2( dot( st, rows[0] ), dot( st, rows[1] ) );
}

float3 ToWorld( float4 vector, float4 modelMatrix[3] ) {
	return float3( dot( vector, modelMatrix[0] ), dot( vector, modelMatrix[1] ), dot( vector, modelMatrix[2] ) );
}

[shader( "vertex" )]
interpolated_t InteractionVertex( vertex_t input ) {
	let parms = interactions[input.draw];
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.bumpCoord = TexCoord( input.texCoord, parms.bumpMatrix );
	output.diffuseCoord = TexCoord( input.texCoord, parms.diffuseMatrix );
	output.specularCoord = TexCoord( input.texCoord, parms.specularMatrix );
	output.color = VertexColor( input.color, parms.vertexColor );
	output.worldPosition = ToWorld( float4( input.position, 1.0 ), parms.modelMatrix );
	output.normal = ToWorld( float4( input.normal, 0.0 ), parms.modelMatrix );
	output.tangent = ToWorld( float4( input.tangent, 0.0 ), parms.modelMatrix );
	output.bitangent = ToWorld( float4( input.bitangent, 0.0 ), parms.modelMatrix );
	output.draw = input.draw;
	return output;
}

float3 GetBump( interpolated_t input ) {
	// the X axis is in the alpha channel
	return normalize( bumpMap.Sample( bumpSampler, input.bumpCoord ).agb * 2.0 - 1.0 );
}

float3 GetNormal( interpolated_t input, float3 bump ) {
	return normalize( bump.x * input.tangent + bump.y * input.bitangent + bump.z * input.normal );
}

// these surfaces have no roughness of their own
static const float ROUGHNESS = 0.8;			// looks about as wide as the highlight

[shader( "fragment" )]
float4 InteractionPixel( interpolated_t input ) : SV_Target {
	let parms = interactions[input.draw];
	let lightParms = GetLightParms( parms );
	if ( !LightReaches( lightParms, input.worldPosition ) ) {
		return float4( 0.0 );
	}
	if ( parms.viewMode == VIEWMODE_LIGHT_COMPLEXITY ) {
		return float4( 1.0, 0.0, 0.0, 0.0 );
	}
	let bump = GetBump( input );
	let normal = GetNormal( input, bump );

	viewedPoint_t viewed;
	viewed.position = input.worldPosition;
	viewed.triangleNormal = normalize( input.normal );
	viewed.normal = normal;
	viewed.toViewer = normalize( parms.viewOrigin.xyz - input.worldPosition );
	viewed.roughness = ROUGHNESS;
	viewed.screen = GetScreenPoint( input.position );

	light_t light;
	var amount = LightAmount( lightParms, viewed, lightProjection, projectionSampler, lightFalloff, falloffSampler, light );
	let diffuse = diffuseMap.Sample( diffuseSampler, input.diffuseCoord ).rgb * parms.diffuseColor.rgb;
	if ( lightParms.type == LIGHT_VOLUME ) {
		// comes from everywhere, so there is no highlight
		return float4( amount * saturate( dot( bump, lightParms.direction ) ) * diffuse * input.color.rgb, 0.0 );
	}
	amount *= light.Cosine( normal );

	let toHighlight = light.isArea ? normalize( ClosestOnArea( light.corners, reflect( -viewed.toViewer, normal ) ) ) : light.direction;
	let halfway = normalize( toHighlight + viewed.toViewer );
	let highlight = saturate( saturate( dot( halfway, normal ) ) * 4.0 - 3.0 );
	let specular = highlight * highlight * 4.0 * light.highlights * specularMap.Sample( specularSampler, input.specularCoord ).rgb * parms.specularColor.rgb;

	return float4( amount * ( diffuse + specular ) * input.color.rgb, 0.0 );
}

// the view modes that show one value of a surface, see ShowSurface in materialpass.slang
[shader( "fragment" )]
float4 ShowInteractionPixel( interpolated_t input ) : SV_Target {
	let parms = interactions[input.draw];
	var color = float3( 0.0 );

	switch ( parms.viewMode ) {
		case VIEWMODE_UNLIT:
		case VIEWMODE_BASE_COLOR:
			color = diffuseMap.Sample( diffuseSampler, input.diffuseCoord ).rgb * parms.diffuseColor.rgb * input.color.rgb;
			break;
		case VIEWMODE_ROUGHNESS:
			color = LinearColor( float3( ROUGHNESS ) );
			break;
		case VIEWMODE_OCCLUSION:
			color = float3( 1.0 );
			break;
		case VIEWMODE_WORLD_NORMAL:
			color = LinearColor( GetNormal( input, GetBump( input ) ) * 0.5 + 0.5 );
			break;
	}
	return float4( color, 1.0 );
}
