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

#include "sys/platform.h"
#include "framework/CmdSystem.h"
#include "framework/Common.h"
#include "renderer/tr_local.h"

/*
===============================================================================

	What 3D views show, like the view modes of the Unreal Engine.

	A new mode needs a number in viewMode_t and a line in the table below, which is also what the menu of the level
	editor is made of. If it shows something that no other mode does, the shaders need its number too, see
	common.slang and ShowSurface in materialpass.slang.

===============================================================================
*/

// in the order of viewMode_t
static const viewModeInfo_t viewModes[] = {
	{ "lit", "Lit", "", "The normal picture",
		VMF_LIGHTS | VMF_GLOW | VMF_TRANSPARENT | VMF_EFFECTS },
	{ "unlit", "Unlit", "", "The colors of the materials and what glows, without any lights",
		VMF_GLOW | VMF_TRANSPARENT | VMF_EXACT_COLORS },
	{ "wireframe", "Wireframe", "", "The edges of all triangles, also through walls. Animated models are orange",
		VMF_THROUGH_WALLS | VMF_EXACT_COLORS },

	{ "detailLighting", "Detail Lighting", "Lighting", "The lights on gray materials that keep their bumps and their roughness",
		VMF_LIGHTS | VMF_TRANSPARENT },
	{ "lightingOnly", "Lighting Only", "Lighting", "The lights on gray and matte materials without bumps",
		VMF_LIGHTS | VMF_TRANSPARENT },
	{ "reflections", "Reflections", "Lighting", "Everything is a mirror, which shows what the probes have captured",
		VMF_LIGHTS | VMF_TRANSPARENT },

	{ "lightComplexity", "Light Complexity", "Performance", "How many lights reach each place. Every one of them takes time, also where it's in the shadow",
		VMF_LIGHTS | VMF_TRANSPARENT | VMF_COUNT },
	{ "overdraw", "Overdraw", "Performance", "How often each pixel is drawn, without the lights. Solid surfaces count once, so more than that is see-through things on top of each other",
		VMF_COUNT },

	{ "baseColor", "Base Color", "Material", "The color of the materials", VMF_EXACT_COLORS },
	{ "roughness", "Roughness", "Material", "Black is as smooth as a mirror, and white has no highlights", VMF_EXACT_COLORS },
	{ "metallic", "Metallic", "Material", "White is metal", VMF_EXACT_COLORS },
	{ "occlusion", "Ambient Occlusion", "Material", "Dark where the material says that less light from everywhere gets in", VMF_EXACT_COLORS },
	{ "emissive", "Emissive", "Material", "Only what glows by itself", VMF_GLOW | VMF_TRANSPARENT | VMF_EXACT_COLORS },

	{ "worldNormal", "World Normal", "Geometry", "Where surfaces face, with their bumps. Red is X, green Y and blue Z", VMF_EXACT_COLORS },
	{ "depth", "Depth", "Geometry", "Black is close, and white is 3000 units away or more", VMF_EXACT_COLORS },
};
static_assert( sizeof( viewModes ) / sizeof( viewModes[0] ) == NUM_VIEWMODES, "each mode needs a line" );

const idVec3 COUNT_COLORS[NUM_COUNT_COLORS] = {
	idVec3( 0.0f, 0.0f, 0.0f ), idVec3( 0.1f, 0.2f, 0.7f ), idVec3( 0.0f, 0.55f, 0.7f ),
	idVec3( 0.1f, 0.65f, 0.2f ), idVec3( 0.9f, 0.85f, 0.1f ), idVec3( 1.0f, 0.5f, 0.0f ),
	idVec3( 0.85f, 0.1f, 0.05f ), idVec3( 0.9f, 0.2f, 0.8f ), idVec3( 1.0f, 1.0f, 1.0f )
};

// a cvar wants its values like this
static struct viewModeNames_t {
	const char *	names[NUM_VIEWMODES + 1];

	viewModeNames_t( void ) {
		for ( int i = 0; i < NUM_VIEWMODES; i++ ) {
			names[i] = viewModes[i].name;
		}
		names[NUM_VIEWMODES] = NULL;
	}
} viewModeNames;

/*
================
ArgCompletion_ViewMode
================
*/
static void ArgCompletion_ViewMode( const idCmdArgs &args, void(*callback)( const char *s ) ) {
	for ( int i = 0; i < NUM_VIEWMODES; i++ ) {
		callback( va( "%s %s", args.Argv( 0 ), viewModes[i].name ) );
	}
}

static idCVar r_viewMode( "r_viewMode", "lit", CVAR_RENDERER, "what 3D views show. The command viewMode lists the modes", viewModeNames.names, ArgCompletion_ViewMode );

/*
================
R_GetViewModeInfo
================
*/
const viewModeInfo_t &R_GetViewModeInfo( viewMode_t mode ) {
	return viewModes[ mode ];
}

/*
================
R_FindViewMode

A view can have its own mode. All others have the one of r_viewMode
================
*/
viewMode_t R_FindViewMode( const renderView_t &view ) {
	const int mode = view.viewMode != VIEWMODE_LIT ? view.viewMode : r_viewMode.GetInteger();
	return mode > 0 && mode < NUM_VIEWMODES ? (viewMode_t)mode : VIEWMODE_LIT;
}

/*
================
R_CountStep

Many particles in front of each other are normal, and that many lights aren't
================
*/
float R_CountStep( viewMode_t mode ) {
	return mode == VIEWMODE_OVERDRAW ? 2.0f : 1.0f;
}

/*
================
R_ViewMode_f
================
*/
static void R_ViewMode_f( const idCmdArgs &args ) {
	if ( args.Argc() == 2 ) {
		for ( int i = 0; i < NUM_VIEWMODES; i++ ) {
			if ( idStr::Icmp( args.Argv( 1 ), viewModes[i].name ) == 0 ) {
				r_viewMode.SetString( viewModes[i].name );
				return;
			}
		}
		common->Printf( "There is no view mode '%s'\n", args.Argv( 1 ) );
	}
	common->Printf( "usage: viewMode <name>\n" );
	for ( int i = 0; i < NUM_VIEWMODES; i++ ) {
		common->Printf( "%c %-16s %s\n", i == r_viewMode.GetInteger() ? '*' : ' ', viewModes[i].name, viewModes[i].help );
	}
}

/*
================
R_InitViewModes
================
*/
void R_InitViewModes( void ) {
	cmdSystem->AddCommand( "viewMode", R_ViewMode_f, CMD_FL_RENDERER, "changes what 3D views show, for example to a wireframe", ArgCompletion_ViewMode );
}
