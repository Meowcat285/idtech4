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
#include "idlib/Dict.h"
#include "idlib/math/Angles.h"
#include "framework/Common.h"
#include "framework/DeclManager.h"

#include "renderer/RenderWorld.h"

// by lightType_t, for the key light_type
static const char *lightTypeNames[NUM_LIGHT_TYPES] = { "point", "spot", "directional", "volume", "rect", "capsule" };

// by lightMobility_t, for the key mobility
static const char *mobilityNames[NUM_LIGHT_MOBILITIES] = { "movable", "stationary", "static" };

/*
================
R_InitRenderLight

For lights that the code makes. The values are the same as the defaults of the entities
================
*/
void R_InitRenderLight( renderLight_t *renderLight, lightType_t type ) {
	memset( (void *)renderLight, 0, sizeof( *renderLight ) );
	renderLight->type = type;
	renderLight->axis.Identity();
	renderLight->mobility = R_IsAreaLight( type ) ? LIGHT_STATIC : LIGHT_MOVABLE;
	renderLight->brightness = R_IsLightInLumens( type ) ? 1500.0f : 100.0f;
	renderLight->temperature = NEUTRAL_LIGHT_TEMPERATURE;
	renderLight->radius = 300.0f;
	renderLight->sourceRadius = 2.0f;
	renderLight->innerAngle = 30.0f;
	renderLight->outerAngle = 45.0f;
	renderLight->shadowDistance = 4096.0f;
	if ( type == LIGHT_RECT ) {
		renderLight->size.Set( 0.0f, 48.0f, 24.0f );
	} else if ( type == LIGHT_CAPSULE ) {
		renderLight->size.Set( 48.0f, 0.0f, 0.0f );
		renderLight->sourceRadius = 1.0f;
	} else {
		renderLight->size.Set( 600.0f, 600.0f, 600.0f );
	}
	for ( int i = 0; i < 4; i++ ) {
		renderLight->shaderParms[i] = 1.0f;
	}
}

/*
================
R_ParseSpawnArgsToRenderLight

The game, the editor and the map compiler all use this one, so they have the same lights
================
*/
void R_ParseSpawnArgsToRenderLight( const idDict *args, renderLight_t *renderLight, int time ) {
	lightType_t type = LIGHT_POINT;
	const char *typeName = args->GetString( "light_type", lightTypeNames[LIGHT_POINT] );
	int i;
	for ( i = 0; i < NUM_LIGHT_TYPES; i++ ) {
		if ( idStr::Icmp( typeName, lightTypeNames[i] ) == 0 ) {
			type = (lightType_t)i;
			break;
		}
	}
	if ( i == NUM_LIGHT_TYPES ) {
		common->Warning( "light '%s' has the unknown light_type '%s'", args->GetString( "name" ), typeName );
	}
	R_InitRenderLight( renderLight, type );

	args->GetVector( "origin", "", renderLight->origin );

	// get the rotation matrix in either full form, or single angle form
	idMat3 mat;
	if ( !args->GetMatrix( "rotation", "1 0 0 0 1 0 0 0 1", mat ) ) {
		mat = idAngles( 0.0f, idMath::AngleNormalize360( args->GetFloat( "angle", "0" ) ), 0.0f ).ToMat3();
	}

	// fix degenerate identity matrices
	mat[0].FixDegenerateNormal();
	mat[1].FixDegenerateNormal();
	mat[2].FixDegenerateNormal();

	renderLight->axis = mat;

	// a key that isn't there leaves the default
	const struct {
		const char *	key;
		float *			value;
		float			minimum;
		float			maximum;
	} numbers[] = {
		{ "brightness",			&renderLight->brightness,		0.0f,		idMath::INFINITY },
		{ "temperature",		&renderLight->temperature,		1700.0f,	25000.0f },
		{ "radius",				&renderLight->radius,			1.0f,		MAX_WORLD_COORD },
		{ "source_radius",		&renderLight->sourceRadius,		0.0f,		MAX_WORLD_COORD },
		{ "outer_angle",		&renderLight->outerAngle,		1.0f,		85.0f },
		{ "inner_angle",		&renderLight->innerAngle,		0.0f,		85.0f },
		{ "shadow_distance",	&renderLight->shadowDistance,	64.0f,		MAX_WORLD_COORD },
		{ "width",				&renderLight->size.y,			0.5f,		MAX_WORLD_COORD },
		{ "height",				&renderLight->size.z,			0.5f,		MAX_WORLD_COORD },
		{ "length",				&renderLight->size.x,			0.0f,		MAX_WORLD_COORD }
	};
	for ( const auto &number : numbers ) {
		if ( args->FindKey( number.key ) != NULL ) {
			*number.value = idMath::ClampFloat( number.minimum, number.maximum, args->GetFloat( number.key ) );
		}
	}
	renderLight->innerAngle = Min( renderLight->innerAngle, renderLight->outerAngle );

	idVec3 vector;
	if ( type == LIGHT_VOLUME && args->GetVector( "size", "", vector ) ) {
		renderLight->size.Set( Max( vector.x, 1.0f ), Max( vector.y, 1.0f ), Max( vector.z, 1.0f ) );
	}

	// check for other attributes
	args->GetVector( "_color", "1 1 1", vector );
	renderLight->shaderParms[ SHADERPARM_RED ]		= vector[0];
	renderLight->shaderParms[ SHADERPARM_GREEN ]	= vector[1];
	renderLight->shaderParms[ SHADERPARM_BLUE ]		= vector[2];
	args->GetFloat( "shaderParm3", "1", renderLight->shaderParms[ SHADERPARM_TIMESCALE ] );
	if ( !args->GetFloat( "shaderParm4", "0", renderLight->shaderParms[ SHADERPARM_TIMEOFFSET ] ) ) {
		// offset the start time of the shader to sync it to the game time
		renderLight->shaderParms[ SHADERPARM_TIMEOFFSET ] = -MS2SEC( time );
	}

	args->GetFloat( "shaderParm5", "0", renderLight->shaderParms[5] );
	args->GetFloat( "shaderParm6", "0", renderLight->shaderParms[6] );
	args->GetFloat( "shaderParm7", "0", renderLight->shaderParms[ SHADERPARM_MODE ] );
	args->GetBool( "noshadows", "0", renderLight->noShadows );
	args->GetBool( "nospecular", "0", renderLight->noSpecular );
	const char *mobility = args->GetString( "mobility" );
	for ( i = 0; i < NUM_LIGHT_MOBILITIES && mobility[0] != '\0'; i++ ) {
		if ( idStr::Icmp( mobility, mobilityNames[i] ) == 0 ) {
			renderLight->mobility = (lightMobility_t)i;
			break;
		}
	}
	if ( i == NUM_LIGHT_MOBILITIES ) {
		common->Warning( "light '%s' has the unknown mobility '%s'", args->GetString( "name" ), mobility );
	}

	const char *texture = args->GetString( "texture", "lights/default" );
	// allow this to be NULL
	renderLight->shader = declManager->FindMaterial( texture, false );
}
