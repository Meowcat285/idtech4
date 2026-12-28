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
	What a material model is made of.

	A model is a file in shaders/materials with a struct called Model that implements IMaterialModel. Materials
	select it by the name of the file. The fields of the struct are the settings that they can have, and the
	engine reads their types, defaults and attributes from here.

	All colors are linear, and all positions and directions are in the world.
*/

module material;

__exported import probe;
__exported import light;

// what a setting does, for editors and lists
[__AttributeUsage( _AttributeTargets.Var )]
public struct HelpAttribute {
	string						text;
};

// what editors show for a setting. Without it, they make a readable name out of the one of the field
[__AttributeUsage( _AttributeTargets.Var )]
public struct LabelAttribute {
	string						text;
};

// a heading in editors, for this setting and the ones after it
[__AttributeUsage( _AttributeTargets.Var )]
public struct GroupAttribute {
	string						name;
};

// For an int or an enum. Materials have one of the names, and the shader gets its number. The first one is 0
[__AttributeUsage( _AttributeTargets.Var )]
public struct ChoicesAttribute {
	string						names;		// with semicolons between them
};

// the values that make sense
[__AttributeUsage( _AttributeTargets.Var )]
public struct RangeAttribute {
	float						minimum;
	float						maximum;
};

// Materials have colors as the screen shows them, like image editors do. With this attribute, the shader gets a
// linear one. It's for float3 and float4, where the alpha channel stays as it is
[__AttributeUsage( _AttributeTargets.Var )]
public struct ColorAttribute {
	int							unused = 0;
};

// An image with colors, and which one is used without the setting. The engine has _white, _black and _flat, which
// is a normal map without bumps
[__AttributeUsage( _AttributeTargets.Var )]
public struct ColorImageAttribute {
	string						defaultImage;
};

// an image with other values, like the roughness
[__AttributeUsage( _AttributeTargets.Var )]
public struct DataImageAttribute {
	string						defaultImage;
};

// for pixel_t.SampleNormal
[__AttributeUsage( _AttributeTargets.Var )]
public struct NormalImageAttribute {
	string						defaultImage;
};

// for a struct that doesn't need lights. The engine then never calls GetLight
[__AttributeUsage( _AttributeTargets.Struct )]
public struct UnlitAttribute {
	int							unused = 0;
};

// what is known about a pixel
public struct pixel_t {
	public float3				position;
	public float3				normal;				// of the triangle, without the normal map
	public float3				tangent;
	public float3				bitangent;
	public float3				toViewer;			// has a length of 1
	public float2				texCoord;			// scaled and moved as the material says
	public float4				color;				// of the vertexes, or white if the material doesn't have vertexColor
	public float2				screenPosition;		// in pixels, from the top left corner
	public float				time;				// in seconds
	public SamplerState			imageSampler;		// repeats or clamps the images as the material says

	public float4 Sample( Texture2D<float4> image ) {
		return image.Sample( imageSampler, texCoord );
	}

	// the direction from a normal map
	public float3 SampleNormal( Texture2D<float4> image, float strength = 1.0 ) {
		return SampleNormal( image, texCoord, strength );
	}

	public float3 SampleNormal( Texture2D<float4> image, float2 texCoord, float strength ) {
		// the X axis is in the alpha channel
		var direction = image.Sample( imageSampler, texCoord ).agb * 2.0 - 1.0;
		direction.xy *= strength;
		return normalize( direction.x * tangent + direction.y * bitangent + direction.z * normal );
	}
};

// What a model says about a pixel. The engine sets the values that are here before it calls GetSurface
public struct surface_t {
	public float3				baseColor = float3( 1.0 );
	public float				alpha = 1.0;		// holes for "blend masked", and how much is covered for "blend translucent"
	public float3				normal = float3( 0.0 );	// starts as the one of the triangle
	public float				roughness = 1.0;
	public float				metallic = 0.0;
	public float				occlusion = 1.0;	// how much of the light from everywhere gets into cracks and corners
	public float3				emissive = float3( 0.0 );	// light that comes from the surface itself
	public float4				custom = float4( 0.0 );		// for the model's own GetLight
};

/*
================
StandardLight

GGX, as in the metallic and roughness materials of glTF. A white surface that faces the light and has no highlight
returns 1, so the usual division by PI isn't there.

A light with a size has the highlight of the point on it that is closest to the reflection, which is the method for spheres
from "Real Shading in Unreal Engine 4" by Brian Karis. See light.slang for those of rects and capsules
================
*/
public float3 StandardLight( surface_t surface, light_t light, float3 toViewer ) {
	// a surface that is too smooth would only have a highlight in some pixels
	let a = max( surface.roughness * surface.roughness, 0.004 );
	let f0 = lerp( float3( 0.04 ), surface.baseColor, surface.metallic );

	// a transparent surface still has highlights
	let diffuse = surface.baseColor * ( 1.0 - surface.metallic ) * surface.alpha;
	if ( light.isArea ) {
		let VdotH = saturate( dot( toViewer, normalize( light.direction + toViewer ) ) );
		let fresnel = f0 + ( 1.0 - f0 ) * pow( 1.0 - VdotH, 5.0 );
		return diffuse * ( 1.0 - fresnel ) * light.Cosine( surface.normal )
				+ AreaHighlight( light, surface.normal, toViewer, sqrt( a ), f0 ) * light.highlights;
	}

	var toHighlight = light.direction;
	var highlights = light.highlights;
	if ( light.size > 0.0 ) {
		let reflection = reflect( -toViewer, surface.normal );
		let toRay = dot( light.direction, reflection ) * reflection - light.direction;
		toHighlight = normalize( light.direction + toRay * saturate( light.size / max( length( toRay ), 0.0001 ) ) );
		// the same amount of light in a larger highlight
		let wider = a / saturate( a + light.size / 3.0 );
		highlights *= wider * wider;
	}

	let halfway = normalize( toHighlight + toViewer );
	let NdotL = saturate( dot( surface.normal, toHighlight ) );
	let NdotV = max( dot( surface.normal, toViewer ), 0.001 );
	let NdotH = saturate( dot( surface.normal, halfway ) );
	let VdotH = saturate( dot( toViewer, halfway ) );

	let a2 = a * a;
	let d = NdotH * NdotH * ( a2 - 1.0 ) + 1.0;
	let distribution = a2 / ( d * d );
	let visibility = 0.5 / max( NdotL * sqrt( NdotV * NdotV * ( 1.0 - a2 ) + a2 ) + NdotV * sqrt( NdotL * NdotL * ( 1.0 - a2 ) + a2 ), 0.0001 );
	let fresnel = f0 + ( 1.0 - f0 ) * pow( 1.0 - VdotH, 5.0 );

	return diffuse * ( 1.0 - fresnel ) * light.Cosine( surface.normal ) + distribution * visibility * fresnel * highlights * NdotL;
}

/*
================
StandardAmbient

Light that comes from everywhere, and reflections. The approximation for the reflections is from "Physically Based
Shading on Mobile" by Brian Karis
================
*/
public float3 StandardAmbient( surface_t surface, surroundings_t surroundings, float3 toViewer ) {
	let NdotV = saturate( dot( surface.normal, toViewer ) );
	let f0 = lerp( float3( 0.04 ), surface.baseColor, surface.metallic );

	let r = surface.roughness * float4( -1.0, -0.0275, -0.572, 0.022 ) + float4( 1.0, 0.0425, 1.04, -0.04 );
	let a = min( r.x * r.x, exp2( -9.28 * NdotV ) ) * r.x + r.y;
	let reflected = f0 * ( r.z - 1.04 * a ) + ( r.w + 1.04 * a );

	let diffuse = surface.baseColor * ( 1.0 - surface.metallic ) * ( 1.0 - saturate( reflected ) ) * surface.alpha;
	return ( diffuse * surroundings.GetLight( surface.normal )
			+ reflected * surroundings.GetReflection( reflect( -toViewer, surface.normal ), surface.roughness ) ) * surface.occlusion;
}

public interface IMaterialModel {
	// Called once for each pixel, and again for each light. It only has to change what isn't right already
	void						GetSurface( pixel_t pixel, inout surface_t surface );

	// How much of the light from a light goes to the viewer. A model only needs its own if it reflects light in
	// another way. The engine multiplies it by the light's color, its shadows and how much of it gets here
	float3						GetLight( surface_t surface, light_t light, float3 toViewer ) {
		return StandardLight( surface, light, toViewer );
	}

	// How much of the light from everywhere goes to the viewer. It's called once for each pixel, and only where the
	// level has a probe
	float3						GetAmbient( surface_t surface, surroundings_t surroundings, float3 toViewer ) {
		return StandardAmbient( surface, surroundings, toViewer );
	}
};
