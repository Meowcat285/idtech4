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
#include <angelscript.h>
#include <new>

#include "Entity.h"
#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptVars.h"

const idScriptMixin *idScriptMixin::mixins = NULL;

/*
================
Script_VarTypeName
================
*/
const char *Script_VarTypeName( memberType_t type ) {
	switch( type ) {
	case MEMBER_BOOL :		return "bool";
	case MEMBER_INT :		return "int";
	case MEMBER_FLOAT :		return "float";
	case MEMBER_STRING :	return "idStr";
	case MEMBER_VECTOR :	return "idVec3";
	case MEMBER_ANGLES :	return "idAngles";
	case MEMBER_OTHER :		break;
	}
	return "";
}

/*
================
GetVars

Returns a list that ends with an entry without a name
================
*/
static const typeMember_t *GetVars( const char *className ) {
	static const typeMember_t none = { NULL, MEMBER_OTHER, 0, false, NULL, NULL };

	const idTypeDescription *type = idTypeDescription::Find( className );
	return ( type && type->use == TYPE_ENTITY ) ? type->members : &none;
}

/*
================
GetAddress
================
*/
static void *GetAddress( const idEntity *ent, const typeMember_t &var ) {
	return Type_GetMember( static_cast<idClass *>( const_cast<idEntity *>( ent ) ), var );
}

/*
================
Script_ClearVars
================
*/
void Script_ClearVars( const char *className, idEntity *ent ) {
	int i;

	const typeMember_t *vars = GetVars( className );
	for( i = 0; vars[ i ].name; i++ ) {
		if ( !vars[ i ].inScripts ) {
			continue;
		}
		void *address = GetAddress( ent, vars[ i ] );
		switch( vars[ i ].type ) {
		case MEMBER_BOOL :		*static_cast<bool *>( address ) = false; break;
		case MEMBER_INT :		*static_cast<int *>( address ) = 0; break;
		case MEMBER_FLOAT :		*static_cast<float *>( address ) = 0.0f; break;
		case MEMBER_STRING :	static_cast<idStr *>( address )->Clear(); break;
		case MEMBER_VECTOR :	static_cast<idVec3 *>( address )->Zero(); break;
		case MEMBER_ANGLES :	static_cast<idAngles *>( address )->Zero(); break;
		case MEMBER_OTHER :		break;
		}
	}
}

/*
================
Script_SaveVars
================
*/
void Script_SaveVars( const char *className, const idEntity *ent, idSaveGame *savefile ) {
	int i;

	const typeMember_t *vars = GetVars( className );
	for( i = 0; vars[ i ].name; i++ ) {
		if ( !vars[ i ].inScripts ) {
			continue;
		}
		const void *address = GetAddress( ent, vars[ i ] );
		switch( vars[ i ].type ) {
		case MEMBER_BOOL :		savefile->WriteBool( *static_cast<const bool *>( address ) ); break;
		case MEMBER_INT :		savefile->WriteInt( *static_cast<const int *>( address ) ); break;
		case MEMBER_FLOAT :		savefile->WriteFloat( *static_cast<const float *>( address ) ); break;
		case MEMBER_STRING :	savefile->WriteString( *static_cast<const idStr *>( address ) ); break;
		case MEMBER_VECTOR :	savefile->WriteVec3( *static_cast<const idVec3 *>( address ) ); break;
		case MEMBER_ANGLES :	savefile->WriteAngles( *static_cast<const idAngles *>( address ) ); break;
		case MEMBER_OTHER :		break;
		}
	}
}

/*
================
Script_RestoreVars
================
*/
void Script_RestoreVars( const char *className, idEntity *ent, idRestoreGame *savefile ) {
	int i;

	const typeMember_t *vars = GetVars( className );
	for( i = 0; vars[ i ].name; i++ ) {
		if ( !vars[ i ].inScripts ) {
			continue;
		}
		void *address = GetAddress( ent, vars[ i ] );
		switch( vars[ i ].type ) {
		case MEMBER_BOOL :		savefile->ReadBool( *static_cast<bool *>( address ) ); break;
		case MEMBER_INT :		savefile->ReadInt( *static_cast<int *>( address ) ); break;
		case MEMBER_FLOAT :		savefile->ReadFloat( *static_cast<float *>( address ) ); break;
		case MEMBER_STRING :	savefile->ReadString( *static_cast<idStr *>( address ) ); break;
		case MEMBER_VECTOR :	savefile->ReadVec3( *static_cast<idVec3 *>( address ) ); break;
		case MEMBER_ANGLES :	savefile->ReadAngles( *static_cast<idAngles *>( address ) ); break;
		case MEMBER_OTHER :		break;
		}
	}
}

/*
================
GetVar

Called by the generated classes, with the variable as auxiliary pointer and the spawn id of the entity
================
*/
static void GetVar( asIScriptGeneric *gen ) {
	const typeMember_t *	var = static_cast<const typeMember_t *>( gen->GetAuxiliary() );
	const void *		address = GetAddress( Script_NeedSelf( gen->GetArgDWord( 0 ) ), *var );
	void *				result = gen->GetAddressOfReturnLocation();

	switch( var->type ) {
	case MEMBER_BOOL :		new( result ) bool( *static_cast<const bool *>( address ) ); break;
	case MEMBER_INT :		new( result ) int( *static_cast<const int *>( address ) ); break;
	case MEMBER_FLOAT :		new( result ) float( *static_cast<const float *>( address ) ); break;
	case MEMBER_STRING :	new( result ) idStr( *static_cast<const idStr *>( address ) ); break;
	case MEMBER_VECTOR :	new( result ) idVec3( *static_cast<const idVec3 *>( address ) ); break;
	case MEMBER_ANGLES :	new( result ) idAngles( *static_cast<const idAngles *>( address ) ); break;
	case MEMBER_OTHER :		break;
	}
}

/*
================
SetVar
================
*/
static void SetVar( asIScriptGeneric *gen ) {
	const typeMember_t *	var = static_cast<const typeMember_t *>( gen->GetAuxiliary() );
	void *				address = GetAddress( Script_NeedSelf( gen->GetArgDWord( 0 ) ), *var );

	switch( var->type ) {
	case MEMBER_BOOL :		*static_cast<bool *>( address ) = ( gen->GetArgByte( 1 ) != 0 ); break;
	case MEMBER_INT :		*static_cast<int *>( address ) = gen->GetArgDWord( 1 ); break;
	case MEMBER_FLOAT :		*static_cast<float *>( address ) = gen->GetArgFloat( 1 ); break;
	case MEMBER_STRING :	*static_cast<idStr *>( address ) = *static_cast<const idStr *>( gen->GetArgAddress( 1 ) ); break;
	case MEMBER_VECTOR :	*static_cast<idVec3 *>( address ) = *static_cast<const idVec3 *>( gen->GetArgAddress( 1 ) ); break;
	case MEMBER_ANGLES :	*static_cast<idAngles *>( address ) = *static_cast<const idAngles *>( gen->GetArgAddress( 1 ) ); break;
	case MEMBER_OTHER :		break;
	}
}

/*
================
Script_RegisterVars

Makes two global functions for every variable, only for the generated classes
================
*/
void Script_RegisterVars( asIScriptEngine *engine ) {
	int									i;
	idList<const idTypeDescription *>	types;
	idStr								decl;

	idTypeDescription::GetTypes( types );
	engine->SetDefaultNamespace( "__var" );
	for( i = 0; i < types.Num(); i++ ) {
		if ( types[ i ]->use != TYPE_ENTITY ) {
			continue;
		}
		for( const typeMember_t *var = types[ i ]->members; var->name; var++ ) {
			if ( !var->inScripts ) {
				continue;
			}
			const char *	type = Script_VarTypeName( var->type );
			const bool		isObject = ( var->type == MEMBER_STRING || var->type == MEMBER_VECTOR || var->type == MEMBER_ANGLES );

			decl = va( "%s Get_%s_%s( int self )", type, types[ i ]->name, var->name );
			Script_CheckResult( engine->RegisterGlobalFunction( decl, asFUNCTION( GetVar ), asCALL_GENERIC, const_cast<typeMember_t *>( var ) ), decl );
			decl = va( isObject ? "void Set_%s_%s( int self, const %s &in value )" : "void Set_%s_%s( int self, %s value )", types[ i ]->name, var->name, type );
			Script_CheckResult( engine->RegisterGlobalFunction( decl, asFUNCTION( SetVar ), asCALL_GENERIC, const_cast<typeMember_t *>( var ) ), decl );
		}
	}
	engine->SetDefaultNamespace( "" );
}

/*
================
Script_GenerateVars
================
*/
void Script_GenerateVars( const char *className, idStr &source ) {
	int i;

	const typeMember_t *vars = GetVars( className );
	for( i = 0; vars[ i ].name; i++ ) {
		if ( !vars[ i ].inScripts ) {
			continue;
		}
		source += va( "\t%s %s {\n", Script_VarTypeName( vars[ i ].type ), vars[ i ].name );
		source += va( "\t\tget const { return __var::Get_%s_%s( __id ); }\n", className, vars[ i ].name );
		source += va( "\t\tset { __var::Set_%s_%s( __id, value ); }\n\t}\n", className, vars[ i ].name );
	}
}

/*
================
idScriptMixin::idScriptMixin
================
*/
idScriptMixin::idScriptMixin( const char *className ) {
	this->className = className;
	next = mixins;
	mixins = this;
}

/*
================
idScriptMixin::Has
================
*/
bool idScriptMixin::Has( const char *className ) {
	for( const idScriptMixin *mixin = mixins; mixin; mixin = mixin->next ) {
		if ( idStr::Cmp( mixin->className, className ) == 0 ) {
			return true;
		}
	}
	return false;
}
