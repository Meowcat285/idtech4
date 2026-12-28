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

	Types that are marked with SCRIPT_TYPE and SCRIPT_ENUM

===============================================================================
*/

/*
================
Construct

These call a function of C++, which is the auxiliary pointer
================
*/
static void Construct( asIScriptGeneric *gen ) {
	const typeFunctions_t *functions = static_cast<const typeFunctions_t *>( gen->GetAuxiliary() );
	functions->construct( gen->GetObject() );
}

/*
================
Copy
================
*/
static void Copy( asIScriptGeneric *gen ) {
	const typeFunctions_t *functions = static_cast<const typeFunctions_t *>( gen->GetAuxiliary() );
	functions->copy( gen->GetObject(), gen->GetArgAddress( 0 ) );
}

/*
================
Assign
================
*/
static void Assign( asIScriptGeneric *gen ) {
	const typeFunctions_t *functions = static_cast<const typeFunctions_t *>( gen->GetAuxiliary() );
	functions->assign( gen->GetObject(), gen->GetArgAddress( 0 ) );
	gen->SetReturnAddress( gen->GetObject() );
}

/*
================
Destruct
================
*/
static void Destruct( asIScriptGeneric *gen ) {
	const typeFunctions_t *functions = static_cast<const typeFunctions_t *>( gen->GetAuxiliary() );
	functions->destruct( gen->GetObject() );
}

/*
================
Script_RegisterTypes
================
*/
void Script_RegisterTypes( asIScriptEngine *engine ) {
	int									i;
	idList<const idTypeDescription *>	types;

	idTypeDescription::GetTypes( types );
	for( i = 0; i < types.Num(); i++ ) {
		if ( types[ i ]->use != TYPE_SCRIPT || types[ i ]->IsEnum() ) {
			continue;
		}
		// plain data is copied by AngelScript and needs no destructor
		const typeFunctions_t &functions = *types[ i ]->functions;
		const asDWORD flags = asOBJ_VALUE | ( functions.isPlain ? asOBJ_POD : 0 );
		Script_CheckResult( engine->RegisterObjectType( types[ i ]->name, functions.size, flags ), types[ i ]->name );
	}
	idScriptReferenceType::Register( engine );
}

/*
================
Script_RegisterEnums
================
*/
void Script_RegisterEnums( asIScriptEngine *engine ) {
	int									i;
	idList<const idTypeDescription *>	types;

	idTypeDescription::GetTypes( types );
	for( i = 0; i < types.Num(); i++ ) {
		if ( types[ i ]->use != TYPE_SCRIPT || !types[ i ]->IsEnum() ) {
			continue;
		}
		Script_CheckResult( engine->RegisterEnum( types[ i ]->name ), types[ i ]->name );
		for( const enumValue_t *value = types[ i ]->values; value->name; value++ ) {
			Script_CheckResult( engine->RegisterEnumValue( types[ i ]->name, value->name, value->value ), value->name );
		}
	}
}

/*
================
Script_RegisterMembers
================
*/
void Script_RegisterMembers( asIScriptEngine *engine ) {
	int									i;
	idList<const idTypeDescription *>	types;
	idStr								decl;

	idTypeDescription::GetTypes( types );
	for( i = 0; i < types.Num(); i++ ) {
		if ( types[ i ]->use != TYPE_SCRIPT || types[ i ]->IsEnum() ) {
			continue;
		}
		const char *name = types[ i ]->name;
		typeFunctions_t *functions = const_cast<typeFunctions_t *>( types[ i ]->functions );

		if ( functions->construct && !idScriptFunctionDef::HasDefaultConstructor( name ) ) {
			Script_CheckResult( engine->RegisterObjectBehaviour( name, asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( Construct ), asCALL_GENERIC, functions ), name );
		}
		if ( !functions->isPlain ) {
			decl = va( "void f( const %s &in )", name );
			Script_CheckResult( engine->RegisterObjectBehaviour( name, asBEHAVE_CONSTRUCT, decl, asFUNCTION( Copy ), asCALL_GENERIC, functions ), name );
			decl = va( "%s &opAssign( const %s &in )", name, name );
			Script_CheckResult( engine->RegisterObjectMethod( name, decl, asFUNCTION( Assign ), asCALL_GENERIC, functions ), decl );
			Script_CheckResult( engine->RegisterObjectBehaviour( name, asBEHAVE_DESTRUCT, "void f()", asFUNCTION( Destruct ), asCALL_GENERIC, functions ), name );
		}
		for( const typeMember_t *member = types[ i ]->members; member->name; member++ ) {
			decl = va( "%s %s", Script_VarTypeName( member->type ), member->name );
			Script_CheckResult( engine->RegisterObjectProperty( name, decl, member->offset ), decl );
		}
	}
}

/*
===============================================================================

	Types that are declared with SCRIPT_REFERENCE_TYPE

===============================================================================
*/

const idScriptReferenceType *idScriptReferenceType::types = NULL;

/*
================
idScriptReferenceType::idScriptReferenceType
================
*/
idScriptReferenceType::idScriptReferenceType( const char *className, const char *scriptName ) {
	this->className = className;
	this->scriptName = scriptName;
	next = types;
	types = this;
}

/*
================
idScriptReferenceType::GetScriptName
================
*/
const char *idScriptReferenceType::GetScriptName( const char *className ) {
	for( const idScriptReferenceType *type = types; type; type = type->next ) {
		if ( idStr::Cmp( type->className, className ) == 0 ) {
			return type->scriptName;
		}
	}
	return className;
}

/*
================
idScriptReferenceType::Register
================
*/
void idScriptReferenceType::Register( asIScriptEngine *engine ) {
	for( const idScriptReferenceType *type = types; type; type = type->next ) {
		Script_CheckResult( engine->RegisterObjectType( type->scriptName, 0, asOBJ_REF | asOBJ_NOCOUNT ), type->scriptName );
	}
}

/*
===============================================================================

	Values that are declared with SCRIPT_CONSTANTS and SCRIPT_CONSTANT, or marked with
	SCRIPT_ENUM_CONSTANTS

===============================================================================
*/

const idScriptConstants *idScriptConstants::lists = NULL;

/*
================
idScriptConstants::idScriptConstants
================
*/
idScriptConstants::idScriptConstants( const char *names, const int *values, int numValues ) {
	this->names = names;
	this->values = values;
	this->numValues = numValues;
	next = lists;
	lists = this;
}

/*
================
idScriptConstants::Compare
================
*/
int idScriptConstants::Compare( const idScriptConstants * const *a, const idScriptConstants * const *b ) {
	return idStr::Cmp( ( *a )->names, ( *b )->names );
}

/*
================
idScriptConstants::GetNames
================
*/
void idScriptConstants::GetNames( idStrList &list ) const {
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
		common->Error( "The script constants '%s' have to be names", names );
	}
}

/*
================
idScriptConstants::Generate
================
*/
void idScriptConstants::Generate( idStr &source ) {
	int									i, j;
	idList<const idTypeDescription *>	types;
	idList<const idScriptConstants *>	sorted;
	idStrList							names;

	idTypeDescription::GetTypes( types );
	for( i = 0; i < types.Num(); i++ ) {
		if ( types[ i ]->use != TYPE_SCRIPT_CONSTANTS ) {
			continue;
		}
		for( const enumValue_t *value = types[ i ]->values; value->name; value++ ) {
			source += va( "const int %s = %d;\n", value->name, value->value );
		}
	}

	// the order that they register in depends on the compiler
	for( const idScriptConstants *list = lists; list; list = list->next ) {
		sorted.Append( list );
	}
	sorted.Sort( Compare );
	for( i = 0; i < sorted.Num(); i++ ) {
		sorted[ i ]->GetNames( names );
		for( j = 0; j < names.Num(); j++ ) {
			source += va( "const int %s = %d;\n", names[ j ].c_str(), sorted[ i ]->values[ j ] );
		}
	}
}
