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
	The soft shadows of rects and capsules read the shadow maps many times. That is only done for every second pixel in
	both directions, before the lights are drawn. See RB_DrawSoftShadows and FindSoftShadow.

	The parameters of a draw call: modelMatrix[0].xy has the values from RB_SetDepthParms, and viewOrigin is where the
	viewer is. A pixel is at viewOrigin + distance * ( modelMatrix[1] + x * texMatrixS + y * texMatrixT ).
*/

module softshadow;

import common;
import surface;
import shadow;
import light;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				image;				// the shadows, if they are blurred
[[vk::binding( 1, 1 )]]
Texture2D<float>				depthImage;

float LoadDepth( int2 pixel ) {
	return depthImage.Load( int3( pixel, 0 ) );
}

// At an edge, the pixel on one side is on the same surface, and the one on the other side isn't
float DepthSlope( int2 pixel, float depth, int2 step ) {
	let after = LoadDepth( pixel + step ) - depth;
	let before = depth - LoadDepth( pixel - step );
	return abs( after ) < abs( before ) ? after : before;
}

screenPoint_t GetScreenPoint( int2 pixel ) {
	screenPoint_t screen;

	screen.position = float2( pixel ) + 0.5;
	screen.depth = LoadDepth( pixel );
	screen.depthSlope.x = DepthSlope( pixel, screen.depth, int2( 1, 0 ) );
	screen.depthSlope.y = DepthSlope( pixel, screen.depth, int2( 0, 1 ) );
	return screen;
}

// from the viewer to a place with this depth
float3 FromViewer( drawParms_t parms, float2 pixel, float depth ) {
	let ray = parms.modelMatrix[1].xyz + pixel.x * parms.texMatrixS.xyz + pixel.y * parms.texMatrixT.xyz;
	return ray / ( depth * parms.modelMatrix[0].x + parms.modelMatrix[0].y );
}

// the light is in all channels, and the draw call only writes one
[shader( "fragment" )]
float4 SoftShadowPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let screen = GetScreenPoint( int2( input.position.xy ) * 2 );
	if ( screen.depth >= 1.0 ) {
		return float4( 0.0 );		// nothing is there
	}

	let place = FromViewer( parms, screen.position, screen.depth );
	let right = FromViewer( parms, screen.position + float2( 1.0, 0.0 ), screen.depth + screen.depthSlope.x );
	let below = FromViewer( parms, screen.position + float2( 0.0, 1.0 ), screen.depth + screen.depthSlope.y );
	var normal = normalize( cross( right - place, below - place ) );
	if ( dot( normal, place ) > 0.0 ) {
		normal = -normal;
	}
	let light = lights[parms.light];
	let position = parms.viewOrigin.xyz + place;
	if ( light.shadowChannel != 0 && !CanHaveMovingShadow( light, position, 4.0 ) ) {
		return float4( 0.0 );		// it's in the lightmap
	}
	float shadow;
	if ( !FindAreaShadow( light, position, normal, input.position.xy, shadow ) ) {
		return float4( 0.0 );
	}
	return float4( lerp( MIN_SOFT_SHADOW, 1.0, shadow ) );
}

// Every pixel has read the shadow maps in other places, so the ones around it make the edges of shadows smooth
[shader( "fragment" )]
float4 SoftShadowBlurPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let pixel = int2( input.position.xy );
	let screen = GetScreenPoint( pixel * 2 );

	var sum = image.Load( int3( pixel, 0 ) );
	let isLit = sum > 0.0;
	var weights = float4( 1.0 );
	for ( int y = -1; y <= 1; y++ ) {
		for ( int x = -1; x <= 1; x++ ) {
			let offset = int2( x, y );
			if ( any( offset != 0 ) && IsSameSurface( screen, float2( offset * 2 ), LoadDepth( ( pixel + offset ) * 2 ), parms.modelMatrix[0].xy ) ) {
				let other = image.Load( int3( pixel + offset, 0 ) );
				sum += other;
				weights += select( other > 0.0, float4( 1.0 ), float4( 0.0 ) );
			}
		}
	}
	return select( isLit, sum / weights, float4( 0.0 ) );
}
