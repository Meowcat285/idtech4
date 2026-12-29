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
	Turns the linear colors of a 3D view, which can be brighter than a screen, into the colors of the screen.
*/

module tonemap;

import common;
import surface;

[[vk::binding( 0, 1 )]]
Texture2D<float4>				scene;
[[vk::binding( 128, 1 )]]
SamplerState					sceneSampler;
[[vk::binding( 1, 1 )]]
Texture2D<float4>				bloom;
[[vk::binding( 129, 1 )]]
SamplerState					bloomSampler;

// the same as toneMapping_t
static const uint TONEMAP_NONE = 0;
static const uint TONEMAP_NEUTRAL = 1;
static const uint TONEMAP_FILMIC = 2;
static const uint TONEMAP_COUNT = 3;			// for view modes, the red channel is a number

// what 0, 1, 2 and so on look like, in the colors of the screen. The same as COUNT_COLORS in ViewModes.cpp
static const float3 countColors[9] = {
	float3( 0.0, 0.0, 0.0 ), float3( 0.1, 0.2, 0.7 ), float3( 0.0, 0.55, 0.7 ),
	float3( 0.1, 0.65, 0.2 ), float3( 0.9, 0.85, 0.1 ), float3( 1.0, 0.5, 0.0 ),
	float3( 0.85, 0.1, 0.05 ), float3( 0.9, 0.2, 0.8 ), float3( 1.0, 1.0, 1.0 )
};

/*
	Leaves colors alone until they get close to white, so that materials look like they were painted. Brighter ones
	come closer and closer to white, and lose their saturation. Based on the Khronos PBR neutral tone mapper, without
	its offset for the reflections of dark surfaces.
*/
float3 NeutralCurve( float3 color ) {
	let start = 0.8;
	let desaturation = 0.15;
	let peak = max( color.r, max( color.g, color.b ) );

	if ( peak < start ) {
		return color;
	}
	let range = 1.0 - start;
	let newPeak = 1.0 - range * range / ( peak + range - start );
	let white = 1.0 - 1.0 / ( desaturation * ( peak - newPeak ) + 1.0 );
	return lerp( color * ( newPeak / peak ), float3( newPeak ), white );
}

// from RBDOOM-3-BFG's tonemap.ps.hlsl, and https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/
float3 FilmicCurve( float3 color ) {
	return saturate( ( color * ( 2.51 * color + 0.03 ) ) / ( color * ( 2.43 * color + 0.59 ) + 0.14 ) );
}

// less than one step of an 8 bit color, so that dark gradients have no visible bands
float Dither( float2 position ) {
	return ( frac( 52.9829189 * frac( dot( position, float2( 0.06711056, 0.00583715 ) ) ) ) - 0.5 ) / 255.0;
}

// Middle gray stays the same with every contrast
float3 CorrectColor( float3 color, float3 tint, float saturation, float contrast ) {
	let gray = 0.18;
	let brightness = dot( color, float3( 0.2126, 0.7152, 0.0722 ) );
	let tinted = max( lerp( float3( brightness ), color, saturation ), float3( 0.0 ) ) * tint;
	return contrast == 1.0 ? tinted : gray * pow( tinted / gray, float3( contrast ) );
}

/*
	alphaReference is the strength of the bloom, alphaTest the curve, color the tint, and viewOrigin.zw are the
	saturation and the contrast
*/
[shader( "fragment" )]
float4 ToneMapPixel( interpolated_t input ) : SV_Target {
	let parms = draws[input.draw];
	let source = scene.Sample( sceneSampler, input.texCoord.xy );
	if ( parms.alphaTest == TONEMAP_COUNT ) {
		let place = clamp( source.r * parms.brightness, 0.0, 8.0 );
		let first = min( uint( place ), 7 );
		return float4( lerp( countColors[first], countColors[first + 1], place - float( first ) ), 1.0 );
	}
	let coverage = parms.opaque != 0 ? ( source.a > 0.0 ? 1.0 : 0.0 ) : saturate( source.a );

	// a graphics card can store infinite values, and dividing those doesn't work
	var color = clamp( source.rgb * parms.brightness, 0.0, 60000.0 );
	if ( parms.alphaReference > 0.0 ) {
		color += bloom.Sample( bloomSampler, input.texCoord.xy ).rgb * parms.alphaReference;
	}
	color = CorrectColor( color, parms.color.rgb, parms.viewOrigin.z, parms.viewOrigin.w );
	switch ( parms.alphaTest ) {
		case TONEMAP_NEUTRAL:
			color = NeutralCurve( color );
			break;
		case TONEMAP_FILMIC:
			color = FilmicCurve( color );
			break;
	}
	color = ScreenColor( color );
	if ( any( color > 0.0 ) ) {
		color += Dither( input.position.xy );
	}
	return float4( saturate( color ), coverage );
}
