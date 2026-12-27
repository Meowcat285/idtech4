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
	One stage of a material: images, text, videos, and glowing or transparent surfaces. Also fills the
	depth buffer.
*/

module surface;

import common;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				image : register( t0, space1 );
[[vk::binding( 128, 1 )]]
SamplerState					imageSampler : register( s0, space1 );
[[vk::binding( 1, 1 )]]
Texture2D<float>				sceneDepth : register( t1, space1 );	// only for the shaders that need distances

public struct interpolated_t {
	public float4				position : SV_Position;
	public float4				texCoord : TEXCOORD0;
	public float4				color : COLOR;
	public float				clipDistance : TEXCOORD1;
	public nointerpolation uint	draw : DRAW;
};

[shader( "vertex" )]
public interpolated_t SurfaceVertex( vertex_t input ) {
	let parms = draws[input.draw];
	interpolated_t output;

	output.position = ClipPosition( input.position, parms.mvp );

	var texCoord = float4( input.texCoord, 0.0, 1.0 );
	if ( parms.texGen == TEXGEN_NORMAL ) {
		texCoord = float4( input.normal, 1.0 );
	} else if ( parms.texGen == TEXGEN_SCREEN ) {
		texCoord = float4( output.position.xy, 0.0, output.position.w );
	}
	output.texCoord = float4( dot( texCoord, parms.texMatrixS ), dot( texCoord, parms.texMatrixT ), texCoord.zw );
	output.color = StageColor( input.color, parms );
	output.clipDistance = dot( float4( input.position, 1.0 ), parms.clipPlane );
	output.draw = input.draw;
	return output;
}

[shader( "fragment" )]
float4 SurfacePixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	var color = image.Sample( imageSampler, input.texCoord.xy / input.texCoord.w ) * input.color;

	if ( FailsAlphaTest( color.a, parms ) ) {
		discard;
	}
	if ( parms.opaque != 0 ) {
		color.a = 1.0;
	}
	return color;
}

// how far away something is, from its value in the depth buffer
float Distance( float depth, drawParms_t parms ) {
	return 1.0 / max( depth * parms.modelMatrix[0].x + parms.modelMatrix[0].y, 1.0 / 30000.0 );
}

/*
	Fades out where the particle touches something, and close to the viewer. From The Dark Mod's soft_particle.vfp,
	(C) 2005-2016 Broken Glass Studios (The Dark Mod Team), released under a revised BSD license and GPLv3.

	viewOrigin has the radius, 1 / the distance over which it fades, 1 / the radius, and 1 for smoke
*/
[shader( "fragment" )]
float4 SoftParticlePixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let sceneDistance = Distance( sceneDepth.Load( int3( int2( input.position.xy ), 0 ) ), parms );
	let particleDistance = Distance( input.position.z, parms );
	let fade = saturate( ( sceneDistance - particleDistance + parms.viewOrigin.x ) * parms.viewOrigin.y )
				* saturate( particleDistance * parms.viewOrigin.z );

	var color = image.Sample( imageSampler, input.texCoord.xy / input.texCoord.w ) * input.color;
	if ( parms.viewOrigin.w != 0.0 ) {
		color.a *= fade;
	} else {
		color.rgb *= fade;
	}
	return color;
}

// for r_showDepth
[shader( "fragment" )]
float4 ShowDepthPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let sceneDistance = Distance( sceneDepth.Load( int3( int2( input.position.xy ), 0 ) ), parms );
	return float4( float3( saturate( sceneDistance / 3000.0 ) ), 1.0 );
}

// without a discard, the graphics card can skip hidden pixels earlier
[shader( "fragment" )]
float4 DepthPixel( interpolated_t input ) : SV_Target {
	return float4( input.color.rgb, 1.0 );
}

// for surfaces with holes, and for what a mirror shows
[shader( "fragment" )]
float4 DepthTestPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let alpha = image.Sample( imageSampler, input.texCoord.xy / input.texCoord.w ).a * input.color.a;

	if ( input.clipDistance < 0.0 || FailsAlphaTest( alpha, parms ) ) {
		discard;
	}
	return float4( input.color.rgb, 1.0 );
}

// for shadow maps of surfaces with holes
[shader( "fragment" )]
void ShadowTestPixel( interpolated_t input ) {
	let alpha = image.Sample( imageSampler, input.texCoord.xy / input.texCoord.w ).a * input.color.a;

	if ( FailsAlphaTest( alpha, draws[input.draw] ) ) {
		discard;
	}
}

// copies the finished picture to the window
[shader( "fragment" )]
float4 PicturePixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let color = saturate( image.Sample( imageSampler, input.texCoord.xy ).rgb * parms.brightness );

	return float4( pow( color, float3( parms.gammaExponent ) ), 1.0 );
}
