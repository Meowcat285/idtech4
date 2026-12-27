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
	Standard PBR, with the same values as the materials of glTF.
*/

module pbr;

import material;

public struct Model : IMaterialModel {
	[Group( "Color" )]
	[Help( "The color of the surface. The alpha channel is for holes and transparency" )]
	[ColorImage( "_white" )]
	public Texture2D<float4>	baseColorMap;

	[Help( "Multiplied with the image" )]
	[Color]
	public float4				baseColor = float4( 1.0, 1.0, 1.0, 1.0 );

	[Group( "Bumps" )]
	[Help( "Normal map" )]
	[NormalImage( "_flat" )]
	public Texture2D<float4>	normalMap;

	[Help( "How strong the normal map is" )]
	[Range( 0.0, 4.0 )]
	public float				normalStrength = 1.0;

	[Group( "Roughness and metal" )]
	[Help( "Roughness in the green channel and metal in the blue one, like in glTF" )]
	[DataImage( "_white" )]
	public Texture2D<float4>	roughnessMetallicMap;

	[Help( "0 is as smooth as a mirror, and 1 has no highlights. Multiplied with the image" )]
	[Range( 0.0, 1.0 )]
	public float				roughness = 1.0;

	[Help( "0 for other materials, and 1 for metal. Multiplied with the image" )]
	[Range( 0.0, 1.0 )]
	public float				metallic = 0.0;

	[Group( "Ambient light" )]
	[Help( "Darker in cracks and corners, where less light from everywhere gets in. Only the red channel" )]
	[DataImage( "_white" )]
	public Texture2D<float4>	occlusionMap;

	[Group( "Glow" )]
	[Help( "Where the surface glows" )]
	[ColorImage( "_white" )]
	public Texture2D<float4>	emissiveMap;

	[Help( "Color of the glow, multiplied with the image" )]
	[Color]
	public float3				emissiveColor = float3( 0.0, 0.0, 0.0 );

	[Help( "Brightness of the glow. Above 1, it can be brighter than white" )]
	[Range( 0.0, 100.0 )]
	public float				emissiveStrength = 1.0;

	public void GetSurface( pixel_t pixel, inout surface_t surface ) {
		let color = pixel.Sample( baseColorMap ) * baseColor * pixel.color;
		let roughnessMetallic = pixel.Sample( roughnessMetallicMap );

		surface.baseColor = color.rgb;
		surface.alpha = color.a;
		surface.normal = pixel.SampleNormal( normalMap, normalStrength );
		surface.roughness = saturate( roughness * roughnessMetallic.g );
		surface.metallic = saturate( metallic * roughnessMetallic.b );
		surface.occlusion = pixel.Sample( occlusionMap ).r;
		surface.emissive = pixel.Sample( emissiveMap ).rgb * emissiveColor * emissiveStrength;
	}
};
