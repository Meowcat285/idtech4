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

#include "Game_local.h"
#include "DeclDamage.h"

FIELD_TABLE( idDeclDamage )
	FIELD(			"damage",				FIELD_INT,		"20",	"health that it takes" )
	FIELD(			"selfDamageScale",		FIELD_FLOAT,	"1",	"factor for the damage if players hurt themselves" )
	FIELD(			"noGod",				FIELD_BOOL,		"0",	"also hurts players in god mode" )
	FIELD(			"ignorePlayer",			FIELD_BOOL,		"0",	"doesn't hurt players" )
	FIELD(			"knockback",			FIELD_INT,		"20",	"how hard it pushes players away" )
	FIELD(			"radius",				FIELD_FLOAT,	"0",	"how far it reaches as an explosion, 0 if it only hurts what it hits" )
	FIELD(			"push",					FIELD_FLOAT,	"-1",	"how hard an explosion pushes physics objects away, -1 for 100 times the damage" )
	FIELD(			"attackerDamageScale",	FIELD_FLOAT,	"0.5",	"factor for the damage to an attacker inside the radius" )
	FIELD(			"attackerPushScale",	FIELD_FLOAT,	"0",	"factor for how hard it pushes the attacker away" )
	FIELD(			"gib",					FIELD_BOOL,		"0",	"tears characters apart if it takes them far below 0 health" )
	FIELD(			"gibNonSolid",			FIELD_BOOL,		"0",	"the parts of torn characters stay in place and touch nothing" )
	FIELD(			"kickDir",				FIELD_VECTOR,	"0 0 0",	"direction of the knockback of an AI's melee attack, relative to where it looks" )
	FIELD_OPTIONS(	"hitSound",				FIELD_DECL,		"",		"sound of an AI's melee attack that hits", "sound" )
	FIELD_OPTIONS(	"missSound",			FIELD_DECL,		"",		"sound of an AI's melee attack that misses", "sound" )
	FIELD_OPTIONS(	"shatterSound",			FIELD_DECL,		"",		"sound of glass that it hits, instead of the one that the glass has", "sound" )
	FIELD(			"doubleVisionTime",		FIELD_FLOAT,	"0",	"how long players see double, multiplied by g_dvTime" )
	FIELD(			"kickTime",				FIELD_FLOAT,	"0",	"how long the view of players is turned by the hit, multiplied by g_kickTime" )
	FIELD(			"kickAmplitude",		FIELD_FLOAT,	"0",	"how far it turns the view, 0 for the default" )
	FIELD(			"blobTime",				FIELD_FLOAT,	"0",	"how long players have a blob on their screen, multiplied by g_blobTime" )
	FIELD_OPTIONS(	"blobMaterial",			FIELD_DECL,		"",		"material of the blob", "material" )
	FIELD(			"blobX",				FIELD_FLOAT,	"0",	"left side of the blob on a screen with 640 by 480 units" )
	FIELD(			"blobY",				FIELD_FLOAT,	"0",	"top of the blob on a screen with 640 by 480 units" )
	FIELD(			"blobWidth",			FIELD_FLOAT,	"0",	"width of the blob" )
	FIELD(			"blobHeight",			FIELD_FLOAT,	"0",	"height of the blob" )
END_FIELD_TABLE

FIELD_TABLE( idDeclDamage_Surface )
	FIELD_OPTIONS(	"sound",				FIELD_DECL,		"",		"sound of the hit", "sound" )
	FIELD_LIST(		"wound",				FIELD_DECL,		"material that is put on the model, one is picked at random", "material" )
	FIELD_LIST(		"splat",				FIELD_DECL,		"material that is put on the walls and floor around it, one is picked at random", "material" )
	FIELD_OPTIONS(	"particle",				FIELD_DECL,		"",		"particle that comes out of the wound", "particle" )
END_FIELD_TABLE

// where the fields of the engine are. Their defaults are in the table above
typedef struct damageValue_s {
	const char *			name;
	int idDeclDamage::*		intValue;
	float idDeclDamage::*	floatValue;
	bool idDeclDamage::*	boolValue;
	idStr idDeclDamage::*	textValue;
	idVec3 idDeclDamage::*	vectorValue;

							damageValue_s( const char *name, int idDeclDamage::*value ) : name( name ), intValue( value ), floatValue( NULL ), boolValue( NULL ), textValue( NULL ), vectorValue( NULL ) {}
							damageValue_s( const char *name, float idDeclDamage::*value ) : name( name ), intValue( NULL ), floatValue( value ), boolValue( NULL ), textValue( NULL ), vectorValue( NULL ) {}
							damageValue_s( const char *name, bool idDeclDamage::*value ) : name( name ), intValue( NULL ), floatValue( NULL ), boolValue( value ), textValue( NULL ), vectorValue( NULL ) {}
							damageValue_s( const char *name, idStr idDeclDamage::*value ) : name( name ), intValue( NULL ), floatValue( NULL ), boolValue( NULL ), textValue( value ), vectorValue( NULL ) {}
							damageValue_s( const char *name, idVec3 idDeclDamage::*value ) : name( name ), intValue( NULL ), floatValue( NULL ), boolValue( NULL ), textValue( NULL ), vectorValue( value ) {}
} damageValue_t;

static const damageValue_t damageValues[] = {
	damageValue_t( "damage",				&idDeclDamage::damage ),
	damageValue_t( "selfDamageScale",		&idDeclDamage::selfDamageScale ),
	damageValue_t( "noGod",					&idDeclDamage::noGod ),
	damageValue_t( "ignorePlayer",			&idDeclDamage::ignorePlayer ),
	damageValue_t( "knockback",				&idDeclDamage::knockback ),
	damageValue_t( "radius",				&idDeclDamage::radius ),
	damageValue_t( "push",					&idDeclDamage::push ),
	damageValue_t( "attackerDamageScale",	&idDeclDamage::attackerDamageScale ),
	damageValue_t( "attackerPushScale",		&idDeclDamage::attackerPushScale ),
	damageValue_t( "gib",					&idDeclDamage::gib ),
	damageValue_t( "gibNonSolid",			&idDeclDamage::gibNonSolid ),
	damageValue_t( "kickDir",				&idDeclDamage::kickDir ),
	damageValue_t( "hitSound",				&idDeclDamage::hitSound ),
	damageValue_t( "missSound",				&idDeclDamage::missSound ),
	damageValue_t( "shatterSound",			&idDeclDamage::shatterSound ),
	damageValue_t( "doubleVisionTime",		&idDeclDamage::doubleVisionTime ),
	damageValue_t( "kickTime",				&idDeclDamage::kickTime ),
	damageValue_t( "kickAmplitude",			&idDeclDamage::kickAmplitude ),
	damageValue_t( "blobTime",				&idDeclDamage::blobTime ),
	damageValue_t( "blobMaterial",			&idDeclDamage::blobMaterial ),
	damageValue_t( "blobX",					&idDeclDamage::blobX ),
	damageValue_t( "blobY",					&idDeclDamage::blobY ),
	damageValue_t( "blobWidth",				&idDeclDamage::blobWidth ),
	damageValue_t( "blobHeight",			&idDeclDamage::blobHeight )
};

static const int NUM_DAMAGE_VALUES = sizeof( damageValues ) / sizeof( damageValues[ 0 ] );

DECL_DECLARATION( idDeclDamage );

/*
================
idDeclDamage::idDeclDamage
================
*/
idDeclDamage::idDeclDamage( void ) {
	SetValues( idDeclBlock() );
}

/*
================
idDeclDamage::Size
================
*/
size_t idDeclDamage::Size( void ) const {
	return sizeof( *this );
}

/*
================
idDeclDamage::FreeData
================
*/
void idDeclDamage::FreeData( void ) {
	SetValues( idDeclBlock() );
	idDeclScript::FreeData();
}

/*
================
idDeclDamage::GetBlockFields
================
*/
bool idDeclDamage::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	bool found = idDeclScript::GetBlockFields( blockType, fields );

	if ( !blockType[ 0 ] ) {
		found |= fields.AddTable( "idDeclDamage" );
	} else if ( idStr::Icmp( blockType, "surface" ) == 0 ) {
		found |= fields.AddTable( "idDeclDamage_Surface" );
	}
	return found;
}

/*
================
idDeclDamage::GetBlockTypes
================
*/
void idDeclDamage::GetBlockTypes( const char *blockType, idStrList &types ) const {
	if ( !blockType[ 0 ] ) {
		types.Append( "surface" );
	}
	idDeclScript::GetBlockTypes( blockType, types );
}

/*
================
idDeclDamage::SetValues

What isn't in the block gets its default
================
*/
void idDeclDamage::SetValues( const idDeclBlock &block ) {
	idFieldList	fields;
	int			i, j, type;

	fields.AddTable( "idDeclDamage" );
	for( i = 0; i < NUM_DAMAGE_VALUES; i++ ) {
		const damageValue_t &	value = damageValues[ i ];
		const char *			defaultValue = fields[ fields.Find( value.name ) ].defaultValue;

		if ( value.intValue ) {
			this->*value.intValue = block.GetInt( value.name, atoi( defaultValue ) );
		} else if ( value.floatValue ) {
			this->*value.floatValue = block.GetFloat( value.name, atof( defaultValue ) );
		} else if ( value.boolValue ) {
			this->*value.boolValue = block.GetBool( value.name, atoi( defaultValue ) != 0 );
		} else if ( value.textValue ) {
			this->*value.textValue = block.GetString( value.name, defaultValue );
		} else {
			( this->*value.vectorValue ).Zero();
			block.GetFloats( value.name, ( this->*value.vectorValue ).ToFloatPtr(), 3 );
		}
	}

	for( i = 0; i < MAX_SURFACE_TYPES; i++ ) {
		surfaces[ i ] = damageSurface_t();
	}
	for( i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );
		if ( idStr::Icmp( child.GetType(), "surface" ) != 0 ) {
			continue;
		}
		for( type = 0; type < MAX_SURFACE_TYPES && idStr::Icmp( child.GetName(), idGameLocal::sufaceTypeNames[ type ] ) != 0; type++ ) {
		}
		if ( type == MAX_SURFACE_TYPES ) {
			gameLocal.Warning( "damage '%s' in %s: there is no type of surface '%s'", GetName(), GetFileName(), child.GetName() );
			continue;
		}
		damageSurface_t &surface = surfaces[ type ];
		surface.sound = child.GetString( "sound" );
		surface.particle = child.GetString( "particle" );
		for( j = child.FindValue( "wound" ); j != -1; j = child.FindValue( "wound", j ) ) {
			surface.wounds.Append( child.GetValue( j ).value );
		}
		for( j = child.FindValue( "splat" ); j != -1; j = child.FindValue( "splat", j ) ) {
			surface.splats.Append( child.GetValue( j ).value );
		}
	}
}

/*
================
idDeclDamage::Parse
================
*/
bool idDeclDamage::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}
	SetValues( block );

	// without scripts that work, there are only the fields of the engine
	if ( gameLocal.scriptSystem.HasScripts() ) {
		if ( !CreateInstance() ) {
			return false;
		}
		SetInstanceValues( block );
	}

	if ( gameLocal.GameState() == GAMESTATE_STARTUP || gameLocal.GameState() == GAMESTATE_ACTIVE ) {
		CacheMedia();
	}
	return true;
}

/*
================
idDeclDamage::CacheMedia
================
*/
void idDeclDamage::CacheMedia( void ) const {
	const idStr *	sounds[] = { &hitSound, &missSound, &shatterSound };
	int				i, j;

	for( i = 0; i < 3; i++ ) {
		if ( sounds[ i ]->Length() ) {
			declManager->FindSound( *sounds[ i ] );
		}
	}
	if ( blobMaterial.Length() ) {
		declManager->FindMaterial( blobMaterial );
	}
	for( i = 0; i < MAX_SURFACE_TYPES; i++ ) {
		const damageSurface_t &surface = surfaces[ i ];
		if ( surface.sound.Length() ) {
			declManager->FindSound( surface.sound );
		}
		if ( surface.particle.Length() ) {
			declManager->FindType( idDeclParticle::DeclType(), surface.particle );
		}
		for( j = 0; j < surface.wounds.Num(); j++ ) {
			declManager->FindMaterial( surface.wounds[ j ] );
		}
		for( j = 0; j < surface.splats.Num(); j++ ) {
			declManager->FindMaterial( surface.splats[ j ] );
		}
	}
}

/*
================
idDeclDamage::GetSurfaceWound
================
*/
const char *idDeclDamage::GetSurfaceWound( int surfaceType ) const {
	const idStrList &wounds = surfaces[ surfaceType ].wounds;

	return wounds.Num() ? wounds[ gameLocal.random.RandomInt( wounds.Num() ) ].c_str() : "";
}

/*
================
idDeclDamage::GetSurfaceSplat
================
*/
const char *idDeclDamage::GetSurfaceSplat( int surfaceType ) const {
	const idStrList &splats = surfaces[ surfaceType ].splats;

	return splats.Num() ? splats[ gameLocal.random.RandomInt( splats.Num() ) ].c_str() : "";
}

/*
================
idDeclDamage::GenerateClass
================
*/
void idDeclDamage::GenerateClass( idStr &source ) {
	int i;

	source += "class idDeclDamage : idDecl {\n";
	for( i = 0; i < NUM_DAMAGE_VALUES; i++ ) {
		const damageValue_t &	value = damageValues[ i ];
		const char *			type = value.intValue ? "int" : value.floatValue ? "float" : value.boolValue ? "bool" : value.textValue ? "idStr" : "idVec3";

		source += va( "\t%s %s { get const { %s value; __native::GetDamageValue( __name, %d, value ); return value; } }\n", type, value.name, type, i );
	}
	source += "}\n\n";
}

/*
================
idDeclDamage::GetScriptValue
================
*/
void idDeclDamage::GetScriptValue( int index, void *address ) const {
	const damageValue_t &value = damageValues[ index ];

	if ( value.intValue ) {
		*static_cast<int *>( address ) = this->*value.intValue;
	} else if ( value.floatValue ) {
		*static_cast<float *>( address ) = this->*value.floatValue;
	} else if ( value.boolValue ) {
		*static_cast<bool *>( address ) = this->*value.boolValue;
	} else if ( value.textValue ) {
		*static_cast<idStr *>( address ) = this->*value.textValue;
	} else {
		*static_cast<idVec3 *>( address ) = this->*value.vectorValue;
	}
}
