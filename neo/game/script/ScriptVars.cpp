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

const idScriptVarTable *idScriptVarTable::tables = NULL;
const idScriptMixin *idScriptMixin::mixins = NULL;

/*
================
Script_VarTypeName
================
*/
const char *Script_VarTypeName( scriptVarType_t type ) {
	switch( type ) {
	case SCRIPT_VAR_BOOL :		return "bool";
	case SCRIPT_VAR_INT :		return "int";
	case SCRIPT_VAR_FLOAT :		return "float";
	case SCRIPT_VAR_STRING :	return "idStr";
	case SCRIPT_VAR_VECTOR :	return "idVec3";
	case SCRIPT_VAR_ANGLES :	return "idAngles";
	}
	return "";
}

/*
================
idScriptVarTable::idScriptVarTable
================
*/
idScriptVarTable::idScriptVarTable( const char *className, const scriptVar_t *vars ) {
	this->className = className;
	this->vars = vars;
	next = tables;
	tables = this;
}

/*
================
idScriptVarTable::Find
================
*/
const scriptVar_t *idScriptVarTable::Find( const char *className ) {
	for( const idScriptVarTable *table = tables; table; table = table->next ) {
		if ( idStr::Cmp( table->className, className ) == 0 ) {
			return table->vars;
		}
	}
	return NULL;
}

/*
================
idScriptVarTable::Clear
================
*/
void idScriptVarTable::Clear( const scriptVar_t *vars, idEntity *ent ) {
	int i;

	for( i = 0; vars[ i ].name; i++ ) {
		void *address = vars[ i ].address( ent );
		switch( vars[ i ].type ) {
		case SCRIPT_VAR_BOOL :		*static_cast<bool *>( address ) = false; break;
		case SCRIPT_VAR_INT :		*static_cast<int *>( address ) = 0; break;
		case SCRIPT_VAR_FLOAT :		*static_cast<float *>( address ) = 0.0f; break;
		case SCRIPT_VAR_STRING :	static_cast<idStr *>( address )->Clear(); break;
		case SCRIPT_VAR_VECTOR :	static_cast<idVec3 *>( address )->Zero(); break;
		case SCRIPT_VAR_ANGLES :	static_cast<idAngles *>( address )->Zero(); break;
		}
	}
}

/*
================
idScriptVarTable::Save
================
*/
void idScriptVarTable::Save( const scriptVar_t *vars, const idEntity *ent, idSaveGame *savefile ) {
	int i;

	for( i = 0; vars[ i ].name; i++ ) {
		const void *address = vars[ i ].address( const_cast<idEntity *>( ent ) );
		switch( vars[ i ].type ) {
		case SCRIPT_VAR_BOOL :		savefile->WriteBool( *static_cast<const bool *>( address ) ); break;
		case SCRIPT_VAR_INT :		savefile->WriteInt( *static_cast<const int *>( address ) ); break;
		case SCRIPT_VAR_FLOAT :		savefile->WriteFloat( *static_cast<const float *>( address ) ); break;
		case SCRIPT_VAR_STRING :	savefile->WriteString( *static_cast<const idStr *>( address ) ); break;
		case SCRIPT_VAR_VECTOR :	savefile->WriteVec3( *static_cast<const idVec3 *>( address ) ); break;
		case SCRIPT_VAR_ANGLES :	savefile->WriteAngles( *static_cast<const idAngles *>( address ) ); break;
		}
	}
}

/*
================
idScriptVarTable::Restore
================
*/
void idScriptVarTable::Restore( const scriptVar_t *vars, idEntity *ent, idRestoreGame *savefile ) {
	int i;

	for( i = 0; vars[ i ].name; i++ ) {
		void *address = vars[ i ].address( ent );
		switch( vars[ i ].type ) {
		case SCRIPT_VAR_BOOL :		savefile->ReadBool( *static_cast<bool *>( address ) ); break;
		case SCRIPT_VAR_INT :		savefile->ReadInt( *static_cast<int *>( address ) ); break;
		case SCRIPT_VAR_FLOAT :		savefile->ReadFloat( *static_cast<float *>( address ) ); break;
		case SCRIPT_VAR_STRING :	savefile->ReadString( *static_cast<idStr *>( address ) ); break;
		case SCRIPT_VAR_VECTOR :	savefile->ReadVec3( *static_cast<idVec3 *>( address ) ); break;
		case SCRIPT_VAR_ANGLES :	savefile->ReadAngles( *static_cast<idAngles *>( address ) ); break;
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
	const scriptVar_t *	var = static_cast<const scriptVar_t *>( gen->GetAuxiliary() );
	const void *		address = var->address( Script_NeedSelf( gen->GetArgDWord( 0 ) ) );
	void *				result = gen->GetAddressOfReturnLocation();

	switch( var->type ) {
	case SCRIPT_VAR_BOOL :		new( result ) bool( *static_cast<const bool *>( address ) ); break;
	case SCRIPT_VAR_INT :		new( result ) int( *static_cast<const int *>( address ) ); break;
	case SCRIPT_VAR_FLOAT :		new( result ) float( *static_cast<const float *>( address ) ); break;
	case SCRIPT_VAR_STRING :	new( result ) idStr( *static_cast<const idStr *>( address ) ); break;
	case SCRIPT_VAR_VECTOR :	new( result ) idVec3( *static_cast<const idVec3 *>( address ) ); break;
	case SCRIPT_VAR_ANGLES :	new( result ) idAngles( *static_cast<const idAngles *>( address ) ); break;
	}
}

/*
================
SetVar
================
*/
static void SetVar( asIScriptGeneric *gen ) {
	const scriptVar_t *	var = static_cast<const scriptVar_t *>( gen->GetAuxiliary() );
	void *				address = var->address( Script_NeedSelf( gen->GetArgDWord( 0 ) ) );

	switch( var->type ) {
	case SCRIPT_VAR_BOOL :		*static_cast<bool *>( address ) = ( gen->GetArgByte( 1 ) != 0 ); break;
	case SCRIPT_VAR_INT :		*static_cast<int *>( address ) = gen->GetArgDWord( 1 ); break;
	case SCRIPT_VAR_FLOAT :		*static_cast<float *>( address ) = gen->GetArgFloat( 1 ); break;
	case SCRIPT_VAR_STRING :	*static_cast<idStr *>( address ) = *static_cast<const idStr *>( gen->GetArgAddress( 1 ) ); break;
	case SCRIPT_VAR_VECTOR :	*static_cast<idVec3 *>( address ) = *static_cast<const idVec3 *>( gen->GetArgAddress( 1 ) ); break;
	case SCRIPT_VAR_ANGLES :	*static_cast<idAngles *>( address ) = *static_cast<const idAngles *>( gen->GetArgAddress( 1 ) ); break;
	}
}

/*
================
idScriptVarTable::Register

Makes two global functions for every variable, only for the generated classes
================
*/
void idScriptVarTable::Register( asIScriptEngine *engine ) {
	int		i;
	idStr	decl;

	engine->SetDefaultNamespace( "__var" );
	for( const idScriptVarTable *table = tables; table; table = table->next ) {
		for( i = 0; table->vars[ i ].name; i++ ) {
			const scriptVar_t &	var = table->vars[ i ];
			const char *		type = Script_VarTypeName( var.type );
			const bool			isObject = ( var.type == SCRIPT_VAR_STRING || var.type == SCRIPT_VAR_VECTOR || var.type == SCRIPT_VAR_ANGLES );

			decl = va( "%s Get_%s_%s( int self )", type, table->className, var.name );
			Script_CheckResult( engine->RegisterGlobalFunction( decl, asFUNCTION( GetVar ), asCALL_GENERIC, const_cast<scriptVar_t *>( &var ) ), decl );
			decl = va( isObject ? "void Set_%s_%s( int self, const %s &in value )" : "void Set_%s_%s( int self, %s value )", table->className, var.name, type );
			Script_CheckResult( engine->RegisterGlobalFunction( decl, asFUNCTION( SetVar ), asCALL_GENERIC, const_cast<scriptVar_t *>( &var ) ), decl );
		}
	}
	engine->SetDefaultNamespace( "" );
}

/*
================
idScriptVarTable::Generate
================
*/
void idScriptVarTable::Generate( const char *className, idStr &source ) {
	int i;

	const scriptVar_t *vars = Find( className );
	for( i = 0; vars && vars[ i ].name; i++ ) {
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
