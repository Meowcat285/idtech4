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

#include "gamesys/SysCvar.h"
#include "Entity.h"
#include "Game_local.h"
#include "DeclDamage.h"
#include "script/ScriptSystem.h"
#include "script/ScriptVars.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Script classes for the C++ entity classes, generated from their events, from
	their variables in SCRIPT_VARS and from the functions in SCRIPT_METHOD

===============================================================================
*/

/*
================
Script_GetEventName
================
*/
bool Script_GetEventName( const idEventDef *ev, idStr &name ) {
	name = ev->GetName();
	// the C++ code keeps the ones with a name in brackets for itself
	if ( name[ 0 ] == '<' || name[ 0 ] == '_' ) {
		return false;
	}

	// functions in the engine start with an upper case letter
	name[ 0 ] = idStr::ToUpper( name[ 0 ] );
	return true;
}

/*
================
EventReturnType
================
*/
static const char *EventReturnType( const idEventDef *ev, const char *entityType ) {
	switch( ev->GetReturnType() ) {
	case D_EVENT_BOOL :			return "bool";
	case D_EVENT_INTEGER :		return "int";
	case D_EVENT_FLOAT :		return "float";
	case D_EVENT_VECTOR :		return "idVec3";
	case D_EVENT_STRING :		return "idStr";
	case D_EVENT_ENTITY :
	case D_EVENT_ENTITY_NULL :	return entityType;
	default :					return "void";
	}
}

/*
================
EventParms
================
*/
static idStr EventParms( const idEventDef *ev, const char *entityType ) {
	idStr		parms;
	int			i;
	const char *type;

	for( i = 0; i < ev->GetNumArgs(); i++ ) {
		switch( ev->GetArgFormat()[ i ] ) {
		case D_EVENT_INTEGER :		type = "int"; break;
		case D_EVENT_FLOAT :		type = "float"; break;
		case D_EVENT_VECTOR :		type = "const idVec3 &in"; break;
		case D_EVENT_STRING :		type = "const idStr &in"; break;
		case D_EVENT_TRACE :		type = "const trace_t &in"; break;
		default :					type = entityType; break;
		}
		parms += va( "%s%s a%d", i ? ", " : "", type, i );
	}
	return parms;
}

/*
================
Script_GetEventDeclaration
================
*/
idStr Script_GetEventDeclaration( const idEventDef *ev ) {
	idStr name;

	Script_GetEventName( ev, name );
	return va( "%s %s( %s )", EventReturnType( ev, "idEntity@" ), name.c_str(), EventParms( ev, "idEntity@" ).c_str() );
}

/*
================
CallEvent

Called by the generated classes, with the event as auxiliary pointer. The first parameter is the
spawn id of the entity, the others are the ones of the event. Entities are passed as spawn ids.
================
*/
static void CallEvent( asIScriptGeneric *gen ) {
	const idEventDef *	ev = static_cast<const idEventDef *>( gen->GetAuxiliary() );
	const char *		format = ev->GetArgFormat();
	intptr_t			data[ D_EVENT_MAXARGS ];
	idVec3				vectors[ D_EVENT_MAXARGS ];
	idStr				strings[ D_EVENT_MAXARGS ];
	trace_t				trace;
	int					i;

	idEntity *ent = Script_NeedSelf( gen->GetArgDWord( 0 ) );

	for( i = 0; i < ev->GetNumArgs(); i++ ) {
		data[ i ] = 0;
		switch( format[ i ] ) {
		case D_EVENT_INTEGER :
			data[ i ] = static_cast<int>( gen->GetArgDWord( i + 1 ) );
			break;
		case D_EVENT_FLOAT :
			*reinterpret_cast<float *>( &data[ i ] ) = gen->GetArgFloat( i + 1 );
			break;
		case D_EVENT_VECTOR :
			// copied because some events change it
			vectors[ i ] = *static_cast<idVec3 *>( gen->GetArgAddress( i + 1 ) );
			data[ i ] = reinterpret_cast<intptr_t>( &vectors[ i ] );
			break;
		case D_EVENT_STRING :
			strings[ i ] = *static_cast<idStr *>( gen->GetArgAddress( i + 1 ) );
			data[ i ] = reinterpret_cast<intptr_t>( strings[ i ].c_str() );
			break;
		case D_EVENT_TRACE :
			trace = *static_cast<trace_t *>( gen->GetArgAddress( i + 1 ) );
			data[ i ] = reinterpret_cast<intptr_t>( &trace );
			break;
		default : {
			idEntity *arg = Script_EntityForId( gen->GetArgDWord( i + 1 ) );
			if ( !arg && format[ i ] == D_EVENT_ENTITY ) {
				throw idScriptException( va( "'%s' needs an entity, but got null", ev->GetName() ) );
			}
			data[ i ] = reinterpret_cast<intptr_t>( arg );
			break;
		}
		}
	}

	idScriptEventReturn result;
	ent->ProcessNativeEventArgPtr( ev, data );

	switch( ev->GetReturnType() ) {
	case D_EVENT_BOOL :
		gen->SetReturnByte( result.floatValue != 0.0f );
		break;
	case D_EVENT_INTEGER :
		gen->SetReturnDWord( result.intValue );
		break;
	case D_EVENT_FLOAT :
		gen->SetReturnFloat( result.floatValue );
		break;
	case D_EVENT_VECTOR :
		new( gen->GetAddressOfReturnLocation() ) idVec3( result.vectorValue );
		break;
	case D_EVENT_STRING :
		new( gen->GetAddressOfReturnLocation() ) idStr( result.stringValue );
		break;
	case D_EVENT_ENTITY :
	case D_EVENT_ENTITY_NULL :
		gen->SetReturnDWord( result.entityValue );
		break;
	}
}

/*
================
Script_RegisterEvents

Makes a global function for every event, only for the generated classes
================
*/
void Script_RegisterEvents( asIScriptEngine *engine ) {
	int		i;
	idStr	name;

	engine->SetDefaultNamespace( "__event" );
	for( i = 0; i < idEventDef::NumEventCommands(); i++ ) {
		const idEventDef *ev = idEventDef::GetEventCommand( i );
		if ( !Script_GetEventName( ev, name ) ) {
			continue;
		}
		const idStr parms = EventParms( ev, "int" );
		const idStr decl = va( "%s %s( int self%s%s )", EventReturnType( ev, "int" ), name.c_str(), parms.Length() ? ", " : "", parms.c_str() );
		Script_CheckResult( engine->RegisterGlobalFunction( decl, asFUNCTION( CallEvent ), asCALL_GENERIC, const_cast<idEventDef *>( ev ) ), decl );
	}
	engine->SetDefaultNamespace( "" );
}

/*
================
HandlesEvent

Checks if a class or one of the classes that it inherits from has the event. Every script entity
has Activate and Touch, so that they work on any entity, although idEntity doesn't handle them
================
*/
static bool HandlesEvent( const idTypeInfo *type, const idEventDef *ev ) {
	if ( type && type->IsType( idEntity::Type ) && ( ev == &EV_Activate || ev == &EV_Touch ) ) {
		return true;
	}
	for( ; type; type = type->super ) {
		for( const idEventFunc<idClass> *func = type->eventCallbacks; func->event; func++ ) {
			if ( func->event->GetEventNum() == ev->GetEventNum() ) {
				return true;
			}
		}
	}
	return false;
}

/*
================
GenerateEvent
================
*/
static void GenerateEvent( const idEventDef *ev, idStr &source ) {
	idStr	name;
	int		i;

	if ( !Script_GetEventName( ev, name ) ) {
		return;
	}

	idStr args = "__id";
	for( i = 0; i < ev->GetNumArgs(); i++ ) {
		const char format = ev->GetArgFormat()[ i ];
		const bool entity = ( format == D_EVENT_ENTITY || format == D_EVENT_ENTITY_NULL );
		args += va( entity ? ", __GetId( a%d )" : ", a%d", i );
	}
	const idStr call = va( "__event::%s( %s )", name.c_str(), args.c_str() );

	source += "\t" + Script_GetEventDeclaration( ev ) + " { ";
	switch( ev->GetReturnType() ) {
	case 0 :
		source += call + "; }\n";
		break;
	case D_EVENT_ENTITY :
	case D_EVENT_ENTITY_NULL :
		source += "return __GetEntity( " + call + " ); }\n";
		break;
	default :
		source += "return " + call + "; }\n";
		break;
	}
}

/*
================
GenerateEvents
================
*/
static void GenerateEvents( const idTypeInfo *type, idStr &source ) {
	idList<int>	done;

	for( const idEventFunc<idClass> *func = type->eventCallbacks; func->event; func++ ) {
		const int num = func->event->GetEventNum();
		if ( !HandlesEvent( type->super, func->event ) && done.FindIndex( num ) < 0 ) {
			done.Append( num );
			GenerateEvent( func->event, source );
		}
	}
}

/*
================
Script_GenerateClasses

script/EngineClasses.as has the parts that are the same for every game
================
*/
void Script_GenerateClasses( idStr &source ) {
	int i;

	source.Clear();
	idScriptValueDef::GenerateConstants( source );
	idScriptFunctionDef::GenerateFunctions( source );
	idDeclDamage::GenerateClass( source );

	for( i = 0; i < idClass::GetNumTypes(); i++ ) {
		const idTypeInfo *	type = idClass::GetType( i );
		const char *		name = type->classname;
		if ( !type->IsType( idEntity::Type ) ) {
			continue;
		}

		idStrList parents;
		if ( type != &idEntity::Type ) {
			parents.Append( type->superclass );
		}
		if ( idScriptMixin::Has( name ) ) {
			parents.Append( va( "%s_Script", name ) );
		}
		source += va( "class %s%s", name, parents.Num() ? " : " : "" );
		for( int j = 0; j < parents.Num(); j++ ) {
			source += ( j ? ", " : "" ) + parents[ j ];
		}
		source += " {\n";

		idScriptVarTable::Generate( name, source );
		idScriptFunctionDef::GenerateMethods( name, source );
		if ( type == &idEntity::Type ) {
			GenerateEvents( &idClass::Type, source );
			GenerateEvent( &EV_Activate, source );
			GenerateEvent( &EV_Touch, source );
		}
		GenerateEvents( type, source );
		source += "}\n\n";
	}
}
