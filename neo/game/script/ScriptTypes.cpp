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

#include "Entity.h"
#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptTypes.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Types that are declared with SCRIPT_TYPE and SCRIPT_REFERENCE_TYPE

===============================================================================
*/

const idScriptTypeDef *idScriptTypeDef::types = NULL;

/*
================
idScriptTypeDef::idScriptTypeDef
================
*/
idScriptTypeDef::idScriptTypeDef( const char *className, const char *scriptName, const scriptMember_t *members, const scriptTypeInfo_t *info ) {
	this->className = className;
	this->scriptName = scriptName;
	this->members = members;
	this->info = info;
	next = types;
	types = this;
}

/*
================
idScriptTypeDef::Compare
================
*/
int idScriptTypeDef::Compare( const idScriptTypeDef * const *a, const idScriptTypeDef * const *b ) {
	return idStr::Cmp( ( *a )->scriptName, ( *b )->scriptName );
}

/*
================
idScriptTypeDef::GetSorted

The order that they register in depends on the compiler
================
*/
void idScriptTypeDef::GetSorted( idList<const idScriptTypeDef *> &list ) {
	list.Clear();
	for( const idScriptTypeDef *def = types; def; def = def->next ) {
		list.Append( def );
	}
	list.Sort( Compare );
}

/*
================
idScriptTypeDef::GetScriptName
================
*/
const char *idScriptTypeDef::GetScriptName( const char *className ) {
	for( const idScriptTypeDef *def = types; def; def = def->next ) {
		if ( idStr::Cmp( def->className, className ) == 0 ) {
			return def->scriptName;
		}
	}
	return className;
}

/*
================
idScriptTypeDef::RegisterTypes
================
*/
void idScriptTypeDef::RegisterTypes( asIScriptEngine *engine ) {
	int									i;
	idList<const idScriptTypeDef *>		list;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		const idScriptTypeDef &def = *list[ i ];
		const int size = def.info ? def.info->size : 0;
		const asDWORD flags = def.info ? def.info->flags : static_cast<asDWORD>( asOBJ_REF | asOBJ_NOCOUNT );
		Script_CheckResult( engine->RegisterObjectType( def.scriptName, size, flags ), def.scriptName );
	}
}

/*
================
idScriptTypeDef::RegisterMembers
================
*/
void idScriptTypeDef::RegisterMembers( asIScriptEngine *engine ) {
	int									i;
	idList<const idScriptTypeDef *>		list;
	idStr								decl;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		const char *name = list[ i ]->scriptName;
		const scriptTypeInfo_t *info = list[ i ]->info;
		if ( !info ) {
			continue;
		}

		if ( info->construct && !idScriptFunctionDef::HasDefaultConstructor( name ) ) {
			Script_CheckResult( engine->RegisterObjectBehaviour( name, asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( info->construct ), asCALL_GENERIC ), name );
		}
		if ( info->copy ) {
			decl = va( "void f( const %s &in )", name );
			Script_CheckResult( engine->RegisterObjectBehaviour( name, asBEHAVE_CONSTRUCT, decl, asFUNCTION( info->copy ), asCALL_GENERIC ), name );
		}
		if ( info->assign ) {
			decl = va( "%s &opAssign( const %s &in )", name, name );
			Script_CheckResult( engine->RegisterObjectMethod( name, decl, asFUNCTION( info->assign ), asCALL_GENERIC ), decl );
		}
		if ( info->destruct ) {
			Script_CheckResult( engine->RegisterObjectBehaviour( name, asBEHAVE_DESTRUCT, "void f()", asFUNCTION( info->destruct ), asCALL_GENERIC ), name );
		}
		for( const scriptMember_t *member = list[ i ]->members; member->name; member++ ) {
			decl = va( "%s %s", Script_VarTypeName( member->type ), member->name );
			Script_CheckResult( engine->RegisterObjectProperty( name, decl, member->offset ), decl );
		}
	}
}

/*
===============================================================================

	Values that are declared with SCRIPT_ENUM, SCRIPT_CONSTANTS and SCRIPT_CONSTANT

===============================================================================
*/

const idScriptValueDef *idScriptValueDef::defs = NULL;

/*
================
idScriptValueDef::idScriptValueDef
================
*/
idScriptValueDef::idScriptValueDef( const char *enumName, const char *names, const int *values, int numValues ) {
	this->enumName = enumName;
	this->names = names;
	this->values = values;
	this->numValues = numValues;
	next = defs;
	defs = this;
}

/*
================
idScriptValueDef::Compare
================
*/
int idScriptValueDef::Compare( const idScriptValueDef * const *a, const idScriptValueDef * const *b ) {
	return idStr::Cmp( ( *a )->names, ( *b )->names );
}

/*
================
idScriptValueDef::GetSorted

The order that they register in depends on the compiler
================
*/
void idScriptValueDef::GetSorted( idList<const idScriptValueDef *> &list ) {
	list.Clear();
	for( const idScriptValueDef *def = defs; def; def = def->next ) {
		list.Append( def );
	}
	list.Sort( Compare );
}

/*
================
idScriptValueDef::GetNames
================
*/
void idScriptValueDef::GetNames( idStrList &list ) const {
	int			start, end;
	const idStr	text = names;

	list.Clear();
	for( start = 0; start < text.Length(); start = end + 1 ) {
		end = text.Find( ',', start );
		if ( end < 0 ) {
			end = text.Length();
		}
		idStr name = text.Mid( start, end - start );
		name.StripTrailingWhitespace();
		name.StripLeading( ' ' );
		name.StripLeading( '\t' );
		list.Append( name );
	}
	if ( list.Num() != numValues ) {
		common->Error( "The script values '%s' have to be names", names );
	}
}

/*
================
idScriptValueDef::RegisterEnums
================
*/
void idScriptValueDef::RegisterEnums( asIScriptEngine *engine ) {
	int									i, j;
	idList<const idScriptValueDef *>	list;
	idStrList							names;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		const idScriptValueDef &def = *list[ i ];
		if ( !def.enumName ) {
			continue;
		}
		def.GetNames( names );
		Script_CheckResult( engine->RegisterEnum( def.enumName ), def.enumName );
		for( j = 0; j < names.Num(); j++ ) {
			Script_CheckResult( engine->RegisterEnumValue( def.enumName, names[ j ], def.values[ j ] ), names[ j ] );
		}
	}
}

/*
================
idScriptValueDef::GenerateConstants
================
*/
void idScriptValueDef::GenerateConstants( idStr &source ) {
	int									i, j;
	idList<const idScriptValueDef *>	list;
	idStrList							names;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		if ( list[ i ]->enumName ) {
			continue;
		}
		list[ i ]->GetNames( names );
		for( j = 0; j < names.Num(); j++ ) {
			source += va( "const int %s = %d;\n", names[ j ].c_str(), list[ i ]->values[ j ] );
		}
	}
}
