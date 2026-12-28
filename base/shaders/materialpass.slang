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
Texture2D<float4>				lightFalloff;
[[vk::binding( 1, 1 )]]
Texture2D<float4>				lightProjection;
[[vk::binding( 128, 1 )]]
SamplerState					falloffSampler;
[[vk::binding( 129, 1 )]]
SamplerState					projectionSampler;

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
	public float				clipDistance : TEXCOORD5;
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
	output.clipDistance = dot( float4( input.position, 1.0 ), parms.clipPlane );
	output.draw = input.draw;
	return output;
}

[shader( "vertex" )]
interpolated_t MaterialLightVertex( vertex_t input ) {
	let parms = interactions[input.draw];
	let texCoord = float4( input.texCoord, 0.0, 1.0 );
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );
	output.texCoord = float2( dot( texCoord, parms.diffuseMatrix[0] ), dot( texCoord, parms.diffuseMatrix[1] ) );
	output.color = VertexColor( input.color, parms.vertexColor );
	SetWorldSpace( output, input, parms.modelMatrix );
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

viewedPoint_t GetViewedPoint( pixel_t pixel, surface_t surface, interpolated_t input ) {
	viewedPoint_t viewed;

	viewed.position = pixel.position;
	viewed.triangleNormal = pixel.normal;
	viewed.normal = surface.normal;
	viewed.toViewer = pixel.toViewer;
	viewed.roughness = surface.roughness;
	viewed.screen = GetScreenPoint( input.position );
	viewed.positionDx = ddx( input.worldPosition );
	viewed.positionDy = ddy( input.worldPosition );
	return viewed;
}

// of the triangle itself, because the one of the vertexes can be smooth
float3 GetTriangleNormal( interpolated_t input ) {
	let normal = normalize( cross( ddx( input.worldPosition ), ddy( input.worldPosition ) ) );
	return dot( normal, input.normal ) < 0.0 ? -normal : normal;
}

// one light on a surface, without the light's color
float3 LightSurface<Model : IMaterialModel, Images : ILightImages>( Model model, pixel_t pixel, surface_t surface, viewedPoint_t viewed, lightParms_t lightParms, Images images ) {
	light_t light;
	let amount = LightAmount( lightParms, viewed, images, light );

	if ( lightParms.type == LIGHT_VOLUME ) {
		// comes from everywhere, so there is no highlight
		let toLight = lightParms.direction.x * pixel.tangent + lightParms.direction.y * pixel.bitangent + lightParms.direction.z * pixel.normal;
		return amount * surface.baseColor * ( 1.0 - surface.metallic ) * surface.alpha * saturate( dot( surface.normal, toLight ) );
	}
	return amount * model.GetLight( surface, light, pixel.toViewer );
}

// For measuring. It's too dark to see, but the compiler can't leave out the surface
float3 SurfaceTest( surface_t surface ) {
	return ( surface.baseColor + surface.normal * 0.5 + 0.5 + surface.roughness + surface.metallic + surface.occlusion ) * 0.000001;
}

// one light, and its color is in diffuseColor
public float4 LightPixel<Model : IMaterialModel>( ParameterBlock<materialParms_t<Model>> material, interpolated_t input ) {
	let parms = interactions[input.draw];
	let test = ( parms.flags >> LIGHTING_TEST_SHIFT ) & LIGHTING_TEST_MASK;
	if ( ( parms.flags & LIGHTING_EARLY_OUT ) != 0 && !LightReaches( lights[parms.light], input.worldPosition, GetTriangleNormal( input ) ) ) {
		return float4( 0.0 );
	}
	let pixel = GetPixel( input, material.imageSampler, parms.viewOrigin );
	let surface = GetSurface( material.model, pixel );
	let viewed = GetViewedPoint( pixel, surface, input );

	if ( test == LIGHTING_TEST_SURFACE ) {
		return float4( SurfaceTest( surface ), 0.0 );
	} else if ( test != 0 ) {
		return float4( float3( 1.0 / 64.0 ), 0.0 );
	}

	ownLightImages_t images;
	images.projectionMap = lightProjection;
	images.projectionSampler = projectionSampler;
	images.falloffMap = lightFalloff;
	images.falloffSampler = falloffSampler;
	return float4( LightSurface( material.model, pixel, surface, viewed, GetLightParms( parms ), images ) * parms.diffuseColor.rgb, 0.0 );
}

// all lights at once
public float4 ClusteredLightPixel<Model : IMaterialModel>( ParameterBlock<materialParms_t<Model>> material, interpolated_t input ) {
	let parms = interactions[input.draw];
	let pixel = GetPixel( input, material.imageSampler, parms.viewOrigin );
	let surface = GetSurface( material.model, pixel );
	let viewed = GetViewedPoint( pixel, surface, input );
	let cluster = FindCluster( parms.light, pixel.position, input.position.xy );

	let test = ( parms.flags >> LIGHTING_TEST_SHIFT ) & LIGHTING_TEST_MASK;
	if ( test == LIGHTING_TEST_SURFACE ) {
		return float4( SurfaceTest( surface ), 0.0 );
	} else if ( test != 0 ) {
		return float4( float3( ( test == LIGHTING_TEST_LIGHTS ? float( cluster.num ) : 1.0 ) / 64.0 ), 0.0 );
	}

	let triangleNormal = GetTriangleNormal( input );
	var color = float3( 0.0 );
	for ( uint i = 0; i < cluster.num; i++ ) {
		var lightParms = lights[clusterLights[cluster.first + i]];
		if ( !LightReaches( lightParms, pixel.position, triangleNormal ) ) {
			continue;
		}
		if ( ( parms.flags & LIGHTING_LOCAL ) != 0 ) {
			lightParms.firstShadowView = lightParms.firstLocalView;
			lightParms.numShadowViews = lightParms.numLocalViews;
		}
		if ( ( parms.flags & ( LIGHTING_LOCAL | LIGHTING_NO_SOFT_SHADOWS ) ) != 0 || parms.hasOwnDepth != 0 ) {
			lightParms.softShadow = 0;
		}
		sharedLightImages_t images;
		images.image = lightParms.image;
		images.falloffImage = lightParms.falloffImage;
		color += LightSurface( material.model, pixel, surface, viewed, lightParms, images ) * lightParms.color;
	}
	return float4( color, 0.0 );
}
