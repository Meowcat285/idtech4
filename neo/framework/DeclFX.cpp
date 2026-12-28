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
#include "idlib/math/Vector.h"
#include "framework/Common.h"
#include "framework/DeclEntityDef.h"
#include "renderer/ModelManager.h"

#include "framework/DeclFX.h"

FIELD_TABLE( idDeclFX )
	FIELD(			"bindto",					FIELD_STRING,	"",			"joint of the entity that the effect is bound to" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction )
	FIELD(			"delay",					FIELD_FLOAT,	"0",		"seconds until it starts" )
	FIELD(			"random",					FIELD_NUMBERS,	"",			"lowest and highest delay in seconds, replaces delay" )
	FIELD(			"duration",					FIELD_FLOAT,	"0",		"seconds until it ends" )
	FIELD(			"restart",					FIELD_BOOL,		"0",		"start again when it ends" )
	FIELD(			"fire",						FIELD_STRING,	"",			"name of an action that starts together with this one" )
	FIELD(			"offset",					FIELD_VECTOR,	"0 0 0",	"distance from the effect" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction_Light )
	FIELD_OPTIONS(	"material",					FIELD_DECL,		"",			"light material", "material" )
	FIELD(			"color",					FIELD_COLOR,	"0 0 0",	"color of the light" )
	FIELD(			"radius",					FIELD_FLOAT,	"0",		"how far the light reaches" )
	FIELD(			"brightness",				FIELD_FLOAT,	"3000",		"brightness of the light, in lumens" )
	FIELD(			"noshadows",				FIELD_BOOL,		"0",		"the light casts no shadows" )
	FIELD(			"fadeIn",					FIELD_FLOAT,	"0",		"seconds to fade in" )
	FIELD(			"fadeOut",					FIELD_FLOAT,	"0",		"seconds to fade out" )
	FIELD(			"use",						FIELD_STRING,	"",			"name of a light before this one that it changes" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction_Model )
	FIELD(			"model",					FIELD_MODEL,	"",			"model or particle system" )
	FIELD(			"axis",						FIELD_VECTOR,	"",			"direction that it points to in the world" )
	FIELD(			"angles",					FIELD_ANGLES,	"",			"angles in the world, instead of axis" )
	FIELD(			"trackorigin",				FIELD_BOOL,		"0",		"follow the entity" )
	FIELD(			"fadeIn",					FIELD_FLOAT,	"0",		"seconds to fade in" )
	FIELD(			"fadeOut",					FIELD_FLOAT,	"0",		"seconds to fade out" )
	FIELD(			"use",						FIELD_STRING,	"",			"name of a model before this one that it changes" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction_Decal )
	FIELD_OPTIONS(	"material",					FIELD_DECL,		"",			"material of the decal", "material" )
	FIELD(			"size",						FIELD_FLOAT,	"0",		"size of the decal" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction_Sound )
	FIELD_OPTIONS(	"sound",					FIELD_DECL,		"",			"sound to play", "sound" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction_Shake )
	FIELD(			"time",						FIELD_FLOAT,	"0",		"seconds that the view shakes" )
	FIELD(			"amplitude",				FIELD_FLOAT,	"0",		"how much the view shakes" )
	FIELD(			"distance",					FIELD_FLOAT,	"0",		"distance up to which players and objects are affected" )
	FIELD(			"impulse",					FIELD_FLOAT,	"0",		"pushes objects away" )
	FIELD(			"ignoreMaster",				FIELD_BOOL,		"0",		"leave out the entity that the effect is bound to" )
END_FIELD_TABLE

FIELD_TABLE( idFXAction_Entity )
	FIELD_OPTIONS(	"def",						FIELD_DECL,		"",			"entity to spawn", "entityDef" )
END_FIELD_TABLE

// the actions that an effect can have, each one is a block with this type
static const struct {
	const char *	name;
	int				type;
	const char *	dataKey;		// what it plays, shows or spawns
	const char *	fields;
} fxActionTypes[] = {
	{ "light",			FX_LIGHT,			"material",		"idFXAction_Light" },
	{ "attachlight",	FX_ATTACHLIGHT,		"material",		"idFXAction_Light" },
	{ "model",			FX_MODEL,			"model",		"idFXAction_Model" },
	{ "particle",		FX_PARTICLE,		"model",		"idFXAction_Model" },
	{ "attachentity",	FX_ATTACHENTITY,	"model",		"idFXAction_Model" },
	{ "decal",			FX_DECAL,			"material",		"idFXAction_Decal" },
	{ "sound",			FX_SOUND,			"sound",		"idFXAction_Sound" },
	{ "shake",			FX_SHAKE,			"",				"idFXAction_Shake" },
	{ "launch",			FX_LAUNCH,			"def",			"idFXAction_Entity" }
};

static const int numFXActionTypes = sizeof( fxActionTypes ) / sizeof( fxActionTypes[0] );

DECL_DECLARATION( idDeclFX );

/*
=================
idDeclFX::Size
=================
*/
size_t idDeclFX::Size( void ) const {
	return sizeof( idDeclFX );
}

/*
===============
idDeclFX::Print
===============
*/
void idDeclFX::Print( void ) const {
	const idDeclFX *list = this;

	common->Printf("%d events\n", list->events.Num() );
	for( int i = 0; i < list->events.Num(); i++ ) {
		switch( list->events[i].type ) {
			case FX_LIGHT:
				common->Printf("FX_LIGHT %s\n", list->events[i].data.c_str());
				break;
			case FX_PARTICLE:
				common->Printf("FX_PARTICLE %s\n", list->events[i].data.c_str());
				break;
			case FX_MODEL:
				common->Printf("FX_MODEL %s\n", list->events[i].data.c_str());
				break;
			case FX_SOUND:
				common->Printf("FX_SOUND %s\n", list->events[i].data.c_str());
				break;
			case FX_DECAL:
				common->Printf("FX_DECAL %s\n", list->events[i].data.c_str());
				break;
			case FX_SHAKE:
				common->Printf("FX_SHAKE %s\n", list->events[i].data.c_str());
				break;
			case FX_ATTACHLIGHT:
				common->Printf("FX_ATTACHLIGHT %s\n", list->events[i].data.c_str());
				break;
			case FX_ATTACHENTITY:
				common->Printf("FX_ATTACHENTITY %s\n", list->events[i].data.c_str());
				break;
			case FX_LAUNCH:
				common->Printf("FX_LAUNCH %s\n", list->events[i].data.c_str());
				break;
		}
	}
}

/*
===============
idDeclFX::List
===============
*/
void idDeclFX::List( void ) const {
	common->Printf("%s, %d stages\n", GetName(), events.Num() );
}

/*
================
idDeclFX::GetBlockFields
================
*/
bool idDeclFX::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	int i;

	if ( !blockType[0] ) {
		return fields.AddTable( "idDeclFX" );
	}
	for( i = 0; i < numFXActionTypes; i++ ) {
		if ( idStr::Icmp( fxActionTypes[i].name, blockType ) == 0 ) {
			fields.AddTable( fxActionTypes[i].fields );
			fields.AddTable( "idFXAction" );
			return true;
		}
	}
	return false;
}

/*
================
idDeclFX::GetBlockTypes
================
*/
void idDeclFX::GetBlockTypes( const char *blockType, idStrList &types ) const {
	int i;

	if ( !blockType[0] ) {
		for( i = 0; i < numFXActionTypes; i++ ) {
			types.Append( fxActionTypes[i].name );
		}
	}
}

/*
================
idDeclFX::ParseAction
================
*/
void idDeclFX::ParseAction( const idDeclBlock &block, idFXSingleAction &action ) const {
	float	random[2] = { 0.0f, 0.0f };
	int		i;

	action.type = -1;
	action.sibling = -1;
	for( i = 0; i < numFXActionTypes; i++ ) {
		if ( idStr::Icmp( fxActionTypes[i].name, block.GetType() ) == 0 ) {
			action.type = fxActionTypes[i].type;
			action.data = block.GetString( fxActionTypes[i].dataKey, "<none>" );
			break;
		}
	}

	action.name = block.GetName()[0] ? block.GetName() : "<none>";
	action.fire = block.GetString( "fire", "<none>" );

	block.GetFloats( "random", random, 2 );
	action.random1 = random[0];
	action.random2 = random[1];
	action.delay = block.GetFloat( "delay" );
	action.duration = block.GetFloat( "duration" );
	action.restart = block.GetFloat( "restart" );
	action.size = block.GetFloat( "size" );
	action.fadeInTime = block.GetFloat( "fadeIn" );
	action.fadeOutTime = block.GetFloat( "fadeOut" );

	action.shakeTime = block.GetFloat( "time" );
	action.shakeAmplitude = block.GetFloat( "amplitude" );
	action.shakeDistance = block.GetFloat( "distance" );
	action.shakeImpulse = block.GetFloat( "impulse" );
	action.shakeIgnoreMaster = block.GetBool( "ignoreMaster" );

	action.lightRadius = block.GetFloat( "radius" );
	action.lightBrightness = block.GetFloat( "brightness", 3000.0f );
	action.lightColor = vec3_origin;
	block.GetFloats( "color", action.lightColor.ToFloatPtr(), 3 );

	action.offset = vec3_origin;
	block.GetFloats( "offset", action.offset.ToFloatPtr(), 3 );

	action.axis = mat3_identity;
	action.explicitAxis = false;
	if ( block.HasKey( "axis" ) ) {
		idVec3 axis( 0.0f, 0.0f, 1.0f );
		block.GetFloats( "axis", axis.ToFloatPtr(), 3 );
		axis.Normalize();
		action.axis = axis.ToMat3();
		action.explicitAxis = true;
	} else if ( block.HasKey( "angles" ) ) {
		idAngles angles( 0.0f, 0.0f, 0.0f );
		block.GetFloats( "angles", angles.ToFloatPtr(), 3 );
		action.axis = angles.ToMat3();
		action.explicitAxis = true;
	}

	action.noshadows = block.GetBool( "noshadows" );
	action.trackOrigin = block.GetBool( "trackorigin" );

	// continue with the light or model of an action before this one
	if ( block.HasKey( "use" ) ) {
		const char *use = block.GetString( "use" );
		for( i = 0; i < events.Num(); i++ ) {
			if ( events[i].type == action.type && events[i].name.Icmp( use ) == 0 ) {
				action.sibling = i;
				action.data = events[i].data;
				action.lightColor = events[i].lightColor;
				action.lightRadius = events[i].lightRadius;
				action.lightBrightness = events[i].lightBrightness;
			}
		}
		if ( action.sibling == -1 ) {
			common->Warning( "fx '%s': there is no %s '%s' before the one that uses it", GetName(), block.GetType(), use );
		}
	}

	if ( action.data == "<none>" ) {
		return;
	}

	// precache what it needs
	switch( action.type ) {
		case FX_LIGHT:
		case FX_ATTACHLIGHT:
		case FX_DECAL:
			declManager->FindMaterial( action.data );
			break;
		case FX_MODEL:
		case FX_PARTICLE:
		case FX_ATTACHENTITY:
			renderModelManager->FindModel( action.data );
			break;
		case FX_LAUNCH:
			declManager->FindType( idDeclEntityDef::DeclType(), action.data );
			break;
		case FX_SOUND:
			declManager->FindSound( action.data );
			break;
	}
}

/*
================
idDeclFX::Parse
================
*/
bool idDeclFX::Parse( const char *text, const int textLength ) {
	idDeclBlock	block;
	int			i;

	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}

	joint = block.GetString( "bindto" );

	for( i = 0; i < block.NumBlocks(); i++ ) {
		idFXSingleAction action;
		ParseAction( block.GetBlock( i ), action );
		// there was a warning for unknown types already
		if ( action.type != -1 ) {
			events.Append( action );
		}
	}
	return true;
}

/*
===================
idDeclFX::DefaultDefinition
===================
*/
const char *idDeclFX::DefaultDefinition( void ) const {
	return
		"{\n"
	"\t"	"model {\n"
	"\t\t"		"duration\t5\n"
	"\t\t"		"model\t\t_default\n"
	"\t"	"}\n"
		"}";
}

/*
===================
idDeclFX::FreeData
===================
*/
void idDeclFX::FreeData( void ) {
	events.Clear();
}
