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
	The usual metallic and roughness model
*/

module standard;

import material;

public struct Model : IMaterialModel {
	[Field( "Base color", 0, 1 )]
	public float4		baseColor = float4( 1.0 );

	[Field( "Texture scale", 0.1, 16 )]
	public float		textureScale = 1.0;

	[Field( "Base color texture", 0, 0 )]
	public Texture2D	baseColorTexture;

	public SamplerState	textureSampler;

	public surface_t GetSurface( pixel_t pixel ) {
		surface_t surface;
		surface.baseColor = baseColor.rgb * pixel.color.rgb * baseColorTexture.Sample( textureSampler, pixel.texCoord * textureScale ).rgb;
		surface.normal = pixel.normal;
		surface.roughness = pixel.roughMetal.x;
		surface.metallic = pixel.roughMetal.y;
		surface.emissive = float3( 0.0 );
		return surface;
	}
};
