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
	A material model like a project could add it: glowing stripes and hard edged lighting.
	Change and save this file while the program is running to see the result.
*/

module stripes;

import material;

public struct Model : IMaterialModel {
	[Field( "Stripe color", 0, 4 )]
	public float4		stripeColor = float4( 0.1, 0.9, 0.7, 1.0 );

	[Field( "Stripes", 1, 32 )]
	public float		stripes = 8.0;

	[Field( "Steps of light", 1, 8 )]
	public float		steps = 3.0;

	[Field( "Pattern", 0, 0 )]
	public Texture2D	pattern;

	public SamplerState	patternSampler;

	public surface_t GetSurface( pixel_t pixel ) {
		surface_t surface;
		let inside = smoothstep( 0.6, 0.7, abs( frac( pixel.texCoord.y * stripes ) * 2.0 - 1.0 ) );
		surface.baseColor = pixel.color.rgb * pattern.Sample( patternSampler, pixel.texCoord * 2.0 ).rgb;
		surface.normal = pixel.normal;
		surface.roughness = 0.5;
		surface.metallic = 0.0;
		surface.emissive = stripeColor.rgb * inside * 0.6;
		return surface;
	}

	public override float3 GetLight( surface_t surface, float3 toLight, float3 toViewer ) {
		let amount = saturate( dot( surface.normal, toLight ) );
		return surface.baseColor / PI * ceil( amount * steps ) / steps;
	}
};
