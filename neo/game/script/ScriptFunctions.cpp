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

#include "gamesys/Class.h"
#include "Entity.h"
#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptTypes.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Functions that are declared with SCRIPT_FUNCTION, SCRIPT_METHOD, SCRIPT_CONSTRUCTOR,
	SCRIPT_CONVERSION, SCRIPT_FACTORY and SCRIPT_FUNCDEF

===============================================================================
*/

idScriptFunctionDef *idScriptFunctionDef::functions = NULL;

/*
================
idScriptFunctionDef::idScriptFunctionDef
================
*/
idScriptFunctionDef::idScriptFunctionDef( scriptDefKind_t kind, const char *className, const char *returnType, const char *name, const char *parms, void ( *function )( asIScriptGeneric *gen ) ) {
	this->kind = kind;
	this->className = className;
	this->returnType = returnType;
	this->name = name;
	this->parms = parms;
	this->function = function;
	next = functions;
	functions = this;
}

/*
================
IsEntityClass
================
*/
static bool IsEntityClass( const char *name ) {
	const idTypeInfo *type = idClass::GetClass( name );
	return type && type->IsType( idEntity::Type );
}

/*
================
ParseParm

Reads something like "const idStr &name DEFAULT( "" )". The type that a function returns has no name
================
*/
static void ParseParm( idStr text, bool hasName, scriptParm_t &parm ) {
	int i;

	const int defaultStart = text.Find( "DEFAULT(" );
	if ( defaultStart >= 0 ) {
		parm.defaultValue = text.Mid( defaultStart + 8, text.Last( ')' ) - defaultStart - 8 );
		parm.defaultValue.Strip( ' ' );
		text.CapLength( defaultStart );
	}
	text.Strip( ' ' );

	parm.isConst = ( text.Cmpn( "const ", 6 ) == 0 );
	if ( parm.isConst ) {
		text = text.Right( text.Length() - 6 );
	}
	if ( hasName ) {
		for( i = text.Length(); i > 0 && ( idStr::CharIsAlpha( text[ i - 1 ] ) || idStr::CharIsNumeric( text[ i - 1 ] ) || text[ i - 1 ] == '_' ); i-- ) {
		}
		parm.name = text.Right( text.Length() - i );
		text.CapLength( i );
		text.StripTrailing( ' ' );
	}
	parm.isReference = ( text.Length() && text[ text.Length() - 1 ] == '&' );
	parm.isPointer = ( text.Length() && text[ text.Length() - 1 ] == '*' );
	if ( parm.isReference || parm.isPointer ) {
		text.CapLength( text.Length() - 1 );
		text.StripTrailing( ' ' );
	}
	if ( text.Cmpn( "SCRIPT_ARRAY(", 13 ) == 0 ) {
		text = text.Mid( 13, text.Length() - 14 );
		text.Strip( ' ' );
		text = "array<" + text + ">";
	}
	if ( text.Cmpn( "SCRIPT_CALLBACK(", 16 ) == 0 ) {
		text = text.Mid( 16, text.Length() - 17 );
		text.Strip( ' ' );
	}
	parm.type = idScriptReferenceType::GetScriptName( text );
	parm.isEntity = ( ( parm.isReference || parm.isPointer ) && IsEntityClass( text ) );
}

/*
================
idScriptFunctionDef::GetParms
================
*/
void idScriptFunctionDef::GetParms( idList<scriptParm_t> &list, scriptParm_t &result ) const {
	int		i, start, depth;
	bool	quoted;

	ParseParm( returnType, false, result );

	list.Clear();
	depth = 0;
	quoted = false;
	start = 1;
	for( i = 0; parms[ i ]; i++ ) {
		if ( parms[ i ] == '"' ) {
			quoted = !quoted;
		} else if ( quoted ) {
			continue;
		} else if ( parms[ i ] == '(' ) {
			depth++;
		} else if ( ( parms[ i ] == ',' && depth == 1 ) || ( parms[ i ] == ')' && --depth == 0 ) ) {
			idStr text( parms, start, i );
			text.Strip( ' ' );
			start = i + 1;
			if ( text.Length() && text.Cmp( "void" ) != 0 ) {
				ParseParm( text, true, list.Alloc() );
			}
		}
	}
}

/*
================
idScriptFunctionDef::IsNative
================
*/
bool idScriptFunctionDef::IsNative( const idList<scriptParm_t> &list, const scriptParm_t &result ) const {
	int i;

	if ( result.isEntity || result.type.Cmp( "scriptDecl_t" ) == 0 ) {
		return true;
	}
	for( i = 0; i < list.Num(); i++ ) {
		if ( list[ i ].isEntity ) {
			return true;
		}
	}
	return false;
}

/*
================
idScriptFunctionDef::GetNativeName
================
*/
idStr idScriptFunctionDef::GetNativeName( void ) const {
	return className ? va( "%s_%s", className, name ) : name;
}

/*
================
idScriptFunctionDef::Compare
================
*/
int idScriptFunctionDef::Compare( const idScriptFunctionDef * const *a, const idScriptFunctionDef * const *b ) {
	int result = idStr::Cmp( ( *a )->className ? ( *a )->className : "", ( *b )->className ? ( *b )->className : "" );
	if ( result == 0 ) {
		result = idStr::Cmp( ( *a )->name, ( *b )->name );
	}
	return ( result != 0 ) ? result : idStr::Cmp( ( *a )->parms, ( *b )->parms );
}

/*
================
idScriptFunctionDef::GetSorted

The order that they register in depends on the compiler
================
*/
void idScriptFunctionDef::GetSorted( idList<const idScriptFunctionDef *> &list ) {
	list.Clear();
	for( const idScriptFunctionDef *def = functions; def; def = def->next ) {
		list.Append( def );
	}
	list.Sort( Compare );
}

/*
================
ScriptTypeOf

The type as it is written in a script. Functions in the namespace __native have spawn ids for entities
================
*/
static idStr ScriptTypeOf( const scriptParm_t &parm, bool isResult, bool native ) {
	if ( parm.isEntity ) {
		return native ? idStr( "int" ) : parm.type + "@";
	}
	if ( parm.isPointer ) {
		// the engine releases what it was given with a +
		return parm.type + ( isResult || !native ? "@" : "@+" );
	}
	if ( parm.isReference ) {
		return isResult ? parm.type + "&" : "const " + parm.type + " &in";
	}
	return parm.type;
}

/*
================
idScriptFunctionDef::GetDecl

The declaration that the engine gets. Constructors and factories can have any name there
================
*/
idStr idScriptFunctionDef::GetDecl( void ) const {
	int						i;
	idList<scriptParm_t>	list;
	scriptParm_t			result;
	idStr					decl;

	GetParms( list, result );
	const bool isMethod = ( kind == SCRIPT_DEF_FUNCTION && className );
	const bool isEntityMethod = ( isMethod && IsEntityClass( className ) );
	const bool returnsDecl = ( result.type.Cmp( "scriptDecl_t" ) == 0 );
	const bool native = ( isEntityMethod || IsNative( list, result ) );

	if ( native && className && !isEntityMethod ) {
		common->Error( "The function '%s%s' of '%s' can't use entities", name, parms, className );
	}
	if ( isMethod && !list.Num() ) {
		common->Error( "The method '%s' of '%s' needs the object as its first parameter", name, className );
	}

	decl = ( returnsDecl ? idStr( "void" ) : ScriptTypeOf( result, true, true ) ) + " ";
	if ( !name[ 0 ] ) {
		decl += "f";
	} else {
		decl += native ? GetNativeName() : idStr( name );
	}
	decl += "(";
	if ( isEntityMethod ) {
		decl += "int self";
	}
	for( i = isMethod ? 1 : 0; i < list.Num(); i++ ) {
		const scriptParm_t &parm = list[ i ];
		if ( parm.isReference && !parm.isConst && !parm.isEntity ) {
			common->Error( "The script function '%s' can't change its parameter '%s'", name[ 0 ] ? name : className, parm.name.c_str() );
		}
		decl += ( decl[ decl.Length() - 1 ] == '(' ) ? "" : ", ";
		decl += ScriptTypeOf( parm, false, true ) + " " + parm.name;
		if ( !native && parm.defaultValue.Length() ) {
			decl += " = " + parm.defaultValue;
		}
	}
	if ( returnsDecl ) {
		decl += ( decl[ decl.Length() - 1 ] == '(' ) ? "?&out result" : ", ?&out result";
	}
	decl += ")";

	if ( isMethod && !isEntityMethod && list[ 0 ].isConst ) {
		decl += " const";
	}
	if ( kind == SCRIPT_DEF_CONVERSION ) {
		decl += " explicit";
	}
	return decl;
}

/*
================
idScriptFunctionDef::HasDefaultConstructor
================
*/
bool idScriptFunctionDef::HasDefaultConstructor( const char *className ) {
	idList<scriptParm_t>	parms;
	scriptParm_t			result;

	for( const idScriptFunctionDef *def = functions; def; def = def->next ) {
		if ( def->kind == SCRIPT_DEF_CONSTRUCTOR && idStr::Cmp( def->className, className ) == 0 ) {
			def->GetParms( parms, result );
			if ( !parms.Num() ) {
				return true;
			}
		}
	}
	return false;
}

/*
================
idScriptFunctionDef::RegisterFuncdefs

Before the other functions, which can have them as parameters
================
*/
void idScriptFunctionDef::RegisterFuncdefs( asIScriptEngine *engine ) {
	int									i;
	idList<const idScriptFunctionDef *>	list;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		if ( list[ i ]->kind == SCRIPT_DEF_FUNCDEF ) {
			const idStr decl = list[ i ]->GetDecl();
			Script_CheckResult( engine->RegisterFuncdef( decl ), decl );
		}
	}
}

/*
================
idScriptFunctionDef::Register
================
*/
void idScriptFunctionDef::Register( asIScriptEngine *engine ) {
	int									i;
	idList<const idScriptFunctionDef *>	list;
	idList<scriptParm_t>				parms;
	scriptParm_t						result;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		const idScriptFunctionDef &	def = *list[ i ];
		const asSFuncPtr			function = asFUNCTION( def.function );

		if ( def.kind == SCRIPT_DEF_FUNCDEF ) {
			continue;
		}

		const idStr decl = def.GetDecl();
		if ( def.kind != SCRIPT_DEF_FUNCTION ) {
			const asEBehaviours behaviour = ( def.kind == SCRIPT_DEF_FACTORY ) ? asBEHAVE_FACTORY : asBEHAVE_CONSTRUCT;
			const char *name = idScriptReferenceType::GetScriptName( def.className );
			Script_CheckResult( engine->RegisterObjectBehaviour( name, behaviour, decl, function, asCALL_GENERIC ), va( "%s: %s", name, decl.c_str() ) );
			continue;
		}

		def.GetParms( parms, result );
		if ( def.className && !IsEntityClass( def.className ) ) {
			Script_CheckResult( engine->RegisterObjectMethod( def.className, decl, function, asCALL_GENERIC ), decl );
			continue;
		}
		engine->SetDefaultNamespace( ( def.className || def.IsNative( parms, result ) ) ? "__native" : "" );
		Script_CheckResult( engine->RegisterGlobalFunction( decl, function, asCALL_GENERIC ), decl );
		engine->SetDefaultNamespace( "" );
	}
}

/*
================
idScriptFunctionDef::Generate
================
*/
void idScriptFunctionDef::Generate( idStr &source ) const {
	int						i;
	idList<scriptParm_t>	parms;
	scriptParm_t			result;
	idStr					decl, args;

	GetParms( parms, result );
	const bool returnsDecl = ( result.type.Cmp( "scriptDecl_t" ) == 0 );

	decl = returnsDecl ? idStr( "idDecl@" ) : ScriptTypeOf( result, true, false );
	decl += va( " %s(", name );
	args = className ? "__id" : "";
	for( i = className ? 1 : 0; i < parms.Num(); i++ ) {
		const scriptParm_t &parm = parms[ i ];
		decl += ( decl[ decl.Length() - 1 ] == '(' ) ? " " : ", ";
		decl += ScriptTypeOf( parm, false, false ) + " " + parm.name;
		if ( parm.defaultValue.Length() ) {
			decl += " = " + parm.defaultValue;
		}
		args += args.Length() ? ", " : "";
		args += parm.isEntity ? "__GetId( " + parm.name + " )" : parm.name;
	}
	decl += ( decl[ decl.Length() - 1 ] == '(' ) ? ")" : " )";
	if ( className && parms[ 0 ].isConst ) {
		decl += " const";
	}

	source += ( className ? "\t" : "" ) + decl + " { ";
	if ( returnsDecl ) {
		source += "idDecl@ result; __native::" + GetNativeName() + "( " + args + ( args.Length() ? ", " : "" ) + "@result ); return result; }\n";
		return;
	}

	const idStr call = "__native::" + GetNativeName() + ( args.Length() ? "( " + args + " )" : idStr( "()" ) );
	if ( result.isEntity && result.type.Cmp( "idEntity" ) != 0 ) {
		source += "return cast<" + result.type + ">( __GetEntity( " + call + " ) ); }\n";
	} else if ( result.isEntity ) {
		source += "return __GetEntity( " + call + " ); }\n";
	} else {
		source += ( result.type.Cmp( "void" ) != 0 ? "return " : "" ) + call + "; }\n";
	}
}

/*
================
idScriptFunctionDef::GenerateFunctions
================
*/
void idScriptFunctionDef::GenerateFunctions( idStr &source ) {
	int									i;
	idList<const idScriptFunctionDef *>	list;
	idList<scriptParm_t>				parms;
	scriptParm_t						result;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		list[ i ]->GetParms( parms, result );
		if ( list[ i ]->kind == SCRIPT_DEF_FUNCTION && !list[ i ]->className && list[ i ]->IsNative( parms, result ) ) {
			list[ i ]->Generate( source );
		}
	}
}

/*
================
idScriptFunctionDef::GenerateMethods
================
*/
void idScriptFunctionDef::GenerateMethods( const char *className, idStr &source ) {
	int									i;
	idList<const idScriptFunctionDef *>	list;

	GetSorted( list );
	for( i = 0; i < list.Num(); i++ ) {
		if ( list[ i ]->kind == SCRIPT_DEF_FUNCTION && list[ i ]->className && idStr::Cmp( list[ i ]->className, className ) == 0 ) {
			list[ i ]->Generate( source );
		}
	}
}
