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
	The interface between the engine and a material model.

	A model is one file: a struct that implements IMaterialModel. The fields of the struct are what a
	material can set. They are read through reflection, so an editor can show them without any other list.
*/

module material;

// how an editor shows a field
[__AttributeUsage( _AttributeTargets.Var )]
public struct FieldAttribute {
	string	label;
	float	minimum;
	float	maximum;
};

// what the model knows about the pixel
public struct pixel_t {
	public float3	position;		// in the world
	public float3	normal;
	public float3	toViewer;
	public float2	texCoord;
	public float4	color;			// of the object
	public float2	roughMetal;		// of the object
};

// what the lighting needs to know about it
public struct surface_t {
	public float3	baseColor;
	public float3	normal;
	public float	roughness;
	public float	metallic;
	public float3	emissive;
};

public static const float PI = 3.14159265;

/*
================
StandardLight

GGX, the same as the metallic and roughness materials of glTF
================
*/
public float3 StandardLight( surface_t surface, float3 toLight, float3 toViewer ) {
	let halfway = normalize( toLight + toViewer );
	let NdotL = saturate( dot( surface.normal, toLight ) );
	let NdotV = max( dot( surface.normal, toViewer ), 0.001 );
	let NdotH = saturate( dot( surface.normal, halfway ) );
	let VdotH = saturate( dot( toViewer, halfway ) );

	let a = max( surface.roughness * surface.roughness, 0.002 );
	let a2 = a * a;
	let d = NdotH * NdotH * ( a2 - 1.0 ) + 1.0;
	let distribution = a2 / ( PI * d * d );
	let visibility = 0.5 / max( NdotL * sqrt( NdotV * NdotV * ( 1.0 - a2 ) + a2 ) + NdotV * sqrt( NdotL * NdotL * ( 1.0 - a2 ) + a2 ), 0.0001 );
	let f0 = lerp( float3( 0.04 ), surface.baseColor, surface.metallic );
	let fresnel = f0 + ( 1.0 - f0 ) * pow( 1.0 - VdotH, 5.0 );

	let diffuse = surface.baseColor * ( 1.0 - surface.metallic ) * ( 1.0 - fresnel ) / PI;
	return ( diffuse + distribution * visibility * fresnel ) * NdotL;
}

public interface IMaterialModel {
	surface_t	GetSurface( pixel_t pixel );

	// how much of the light from one direction goes to the viewer. A model only needs its own if it looks different
	float3		GetLight( surface_t surface, float3 toLight, float3 toViewer ) {
		return StandardLight( surface, toLight, toViewer );
	}
};
