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
#include "script/ScriptVars.h"

FIELD_TABLE( idDeclDamage_Surface )
	FIELD_OPTIONS(	"sound",				FIELD_DECL,		"",		"sound of the hit", "sound" )
	FIELD_LIST(		"wound",				FIELD_DECL,		"material that is put on the model, one is picked at random", "material" )
	FIELD_LIST(		"splat",				FIELD_DECL,		"material that is put on the walls and floor around it, one is picked at random", "material" )
	FIELD_OPTIONS(	"particle",				FIELD_DECL,		"",		"particle that comes out of the wound", "particle" )
END_FIELD_TABLE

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
	int i, j, type;

	block.SetMembers( "idDeclDamage", this );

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

	const typeMember_t *members = idTypeDescription::Find( "idDeclDamage" )->members;

	source += "class idDeclDamage : idDecl {\n";
	for( i = 0; members[ i ].name; i++ ) {
		const char *type = Script_VarTypeName( members[ i ].type );

		source += va( "\t%s %s { get const { %s value; __native::GetDamageValue( __name, %d, value ); return value; } }\n", type, members[ i ].key->name, type, i );
	}
	source += "}\n\n";
}

/*
================
idDeclDamage::GetScriptValue
================
*/
void idDeclDamage::GetScriptValue( int index, void *value ) const {
	const typeMember_t &member = idTypeDescription::Find( "idDeclDamage" )->members[ index ];
	const void *address = Type_GetMember( this, member );

	switch( member.type ) {
	case MEMBER_BOOL :		*static_cast<bool *>( value ) = *static_cast<const bool *>( address ); break;
	case MEMBER_INT :		*static_cast<int *>( value ) = *static_cast<const int *>( address ); break;
	case MEMBER_FLOAT :		*static_cast<float *>( value ) = *static_cast<const float *>( address ); break;
	case MEMBER_STRING :	*static_cast<idStr *>( value ) = *static_cast<const idStr *>( address ); break;
	case MEMBER_VECTOR :	*static_cast<idVec3 *>( value ) = *static_cast<const idVec3 *>( address ); break;
	case MEMBER_ANGLES :	*static_cast<idAngles *>( value ) = *static_cast<const idAngles *>( address ); break;
	case MEMBER_OTHER :		break;
	}
}
