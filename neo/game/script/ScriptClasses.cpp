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
#include "Player.h"
#include "ai/AI.h"
#include "Game_local.h"
#include "DeclDamage.h"
#include "script/ScriptSystem.h"

/*
===============================================================================

	Script classes for the C++ entity classes, generated from their events

===============================================================================
*/

// events that the C++ code keeps for itself have a name in brackets. Scripts can use these anyway.
// Events without a name here are used by the generated classes in another way
typedef struct {
	const char *	event;
	const char *	name;
} eventName_t;

static const eventName_t scriptEventNames[] = {
	{ "<touch>",			"Touch" },
	{ "<teamblocked>",		"TeamBlocked" },
	{ "<partblocked>",		"PartBlocked" },
	{ "<reachedpos>",		"ReachedPos" },
	{ "<reachedang>",		"ReachedAng" },
	{ NULL,					NULL }
};

// events have no type for bools. The ones that start with is, has, can or test are found by name
static const char *boolEvents[] = {
	"touches",
	"playAnim",
	"playCycle",
	"idleAnim",
	"inAnimState",
	"animDone",
	"becomeRagdoll",
	"attackMelee",
	"meleeAttackToJoint",
	"facingIdeal",
	"enemyInCombatCone",
	"entityInAttackCone",
	"enemyPositionValid",
	NULL
};

/*
================
Script_GetEventName
================
*/
bool Script_GetEventName( const idEventDef *ev, idStr &name ) {
	int i;

	name = ev->GetName();
	for( i = 0; scriptEventNames[ i ].event; i++ ) {
		if ( name.Cmp( scriptEventNames[ i ].event ) == 0 ) {
			name = scriptEventNames[ i ].name;
			return scriptEventNames[ i ].name != NULL;
		}
	}
	if ( name[ 0 ] == '<' || name[ 0 ] == '_' ) {
		return false;
	}

	// functions in the engine start with an upper case letter
	name[ 0 ] = idStr::ToUpper( name[ 0 ] );
	return true;
}

/*
================
Script_EventReturnsBool
================
*/
bool Script_EventReturnsBool( const idEventDef *ev ) {
	static const char *prefixes[] = { "is", "has", "can", "test", NULL };
	int			i;
	const char *name = ev->GetName();

	if ( ev->GetReturnType() != D_EVENT_INTEGER && ev->GetReturnType() != D_EVENT_FLOAT ) {
		return false;
	}
	for( i = 0; prefixes[ i ]; i++ ) {
		const int length = idStr::Length( prefixes[ i ] );
		if ( idStr::Cmpn( name, prefixes[ i ], length ) == 0 && idStr::CharIsUpper( name[ length ] ) ) {
			return true;
		}
	}
	for( i = 0; boolEvents[ i ]; i++ ) {
		if ( idStr::Cmp( name, boolEvents[ i ] ) == 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
EventReturnType
================
*/
static const char *EventReturnType( const idEventDef *ev, const char *entityType ) {
	if ( Script_EventReturnsBool( ev ) ) {
		return "bool";
	}
	switch( ev->GetReturnType() ) {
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

	idEntity *ent = Script_EntityForId( gen->GetArgDWord( 0 ) );
	if ( !ent ) {
		throw idScriptException( "the object has no entity yet. Use Spawn() instead of the constructor" );
	}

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

	if ( Script_EventReturnsBool( ev ) ) {
		gen->SetReturnByte( result.floatValue != 0.0f );
		return;
	}
	switch( ev->GetReturnType() ) {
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
Script_GetBools
================
*/
const scriptBool_t *Script_GetBools( const idTypeInfo *type ) {
	if ( type->IsType( idPlayer::Type ) ) {
		return idPlayer::scriptBools;
	}
	if ( type->IsType( idAI::Type ) ) {
		return idAI::scriptBools;
	}
	return NULL;
}

/*
================
GenerateBools
================
*/
static void GenerateBools( const idTypeInfo *type, idStr &source ) {
	int i;

	const scriptBool_t *bools = Script_GetBools( type );
	if ( !bools || Script_GetBools( idClass::GetClass( type->superclass ) ) ) {
		return;
	}
	for( i = 0; bools[ i ].name; i++ ) {
		source += va( "\tbool %s {\n"
					"\t\tget const { return __native::GetBool( __id, %d ); }\n"
					"\t\tset { __native::SetBool( __id, %d, value ); }\n"
					"\t}\n", bools[ i ].name, i, i );
	}
}

/*
================
Script_GenerateClasses
================
*/
void Script_GenerateClasses( idStr &source ) {
	int i;

	source =
		"int __GetId( idEntity@ ent ) { return ent is null ? 0 : ent.__id; }\n"
		"idEntity@ __GetEntity( int id ) { idEntity@ ent; __native::GetInstance( id, @ent ); return ent; }\n"
		"\n"
		"idEntity@ FindEntity( const idStr &in name ) { return __GetEntity( __native::FindEntity( name ) ); }\n"
		"idEntity@ SpawnEntity( const idStr &in classname ) { idDict args; return SpawnEntity( classname, args ); }\n"
		"idEntity@ SpawnEntity( const idStr &in classname, const idDict &in args ) { return __GetEntity( __native::SpawnEntity( classname, args ) ); }\n"
		"idPlayer@ GetPlayer( int num ) { return cast<idPlayer>( __GetEntity( __native::GetPlayer( num ) ) ); }\n"
		"idPlayer@ GetLocalPlayer() { return cast<idPlayer>( __GetEntity( __native::GetLocalPlayer() ) ); }\n"
		"idWorldspawn@ GetWorld() { return cast<idWorldspawn>( __GetEntity( __native::GetWorld() ) ); }\n"
		"void Trigger( idEntity@ ent ) { __native::Trigger( __GetId( ent ) ); }\n"
		"void SetSignal( idEntity@ ent, int signal, threadFunc_t@ function ) { __native::SetSignal( __GetId( ent ), signal, function ); }\n"
		"void ClearSignal( idEntity@ ent, int signal ) { __native::ClearSignal( __GetId( ent ), signal ); }\n"
		"void WaitFor( idEntity@ ent ) { __native::WaitFor( __GetId( ent ) ); }\n"
		"void SetCamera( idEntity@ camera ) { __native::SetCamera( __GetId( camera ) ); }\n"
		"abstract class idDecl {\n"
		"	idStr __name;\n"
		"	const idStr GetName() const { return __name; }\n"
		"}\n"
		"idDecl@ FindDecl( const idStr &in type, const idStr &in name ) { idDecl@ decl; __native::FindDecl( type, name, @decl ); return decl; }\n"
		"idDecl@ GetDecl( const idStr &in type, int index ) { idDecl@ decl; __native::GetDecl( type, index, @decl ); return decl; }\n"
		"trace_t TracePoint( const idVec3 &in start, const idVec3 &in end, int contentMask, idEntity@ passEntity = null ) {\n"
		"	return __native::TracePoint( start, end, contentMask, __GetId( passEntity ) );\n"
		"}\n"
		"trace_t TraceBounds( const idVec3 &in start, const idVec3 &in end, const idVec3 &in mins, const idVec3 &in maxs, int contentMask, idEntity@ passEntity = null ) {\n"
		"	return __native::TraceBounds( start, end, mins, maxs, contentMask, __GetId( passEntity ) );\n"
		"}\n"
		"idEntity@ GetTraceEntity( const trace_t &in trace ) { return __GetEntity( __native::GetTraceEntity( trace ) ); }\n"
		"void Damage( idEntity@ target, idEntity@ inflictor, idEntity@ attacker, const idVec3 &in dir, const idStr &in damageDef, float scale = 1 ) {\n"
		"	__native::Damage( __GetId( target ), __GetId( inflictor ), __GetId( attacker ), dir, damageDef, scale );\n"
		"}\n"
		"void RadiusDamage( const idVec3 &in origin, idEntity@ inflictor, idEntity@ attacker, idEntity@ ignore, const idStr &in damageDef, float power = 1 ) {\n"
		"	__native::RadiusDamage( origin, __GetId( inflictor ), __GetId( attacker ), __GetId( ignore ), damageDef, power );\n"
		"}\n"
		"\n";
	idDeclDamage::GenerateClass( source );

	for( i = 0; i < idClass::GetNumTypes(); i++ ) {
		const idTypeInfo *type = idClass::GetType( i );
		if ( !type->IsType( idEntity::Type ) ) {
			continue;
		}

		if ( type == &idEntity::Type ) {
			// __id has to be the first property, see idScriptSystem::GetEntity
			source +=
				"class idEntity {\n"
				"	int __id;\n"
				"	int health {\n"
				"		get const { return __native::GetHealth( __id ); }\n"
				"		set { __native::SetHealth( __id, value ); }\n"
				"	}\n"
				"	bool IsValid() const { return __native::IsValid( __id ); }\n"
				"	idPlayer@ GetOwningPlayer() const { return cast<idPlayer>( __GetEntity( __native::GetOwningPlayer( __id ) ) ); }\n"
				"	void SetOwningPlayer( idPlayer@ player ) { __native::SetOwningPlayer( __id, __GetId( player ) ); }\n"
				"	void Spawn() {}\n"
				"	void Main() {}\n"
				"	void Think() {}\n"
				"	int TakeDamage( idDeclDamage@ damage, int amount, idEntity@ inflictor, idEntity@ attacker ) { return amount; }\n"
				"	void ClientMain() {}\n"
				"	void ClientThink() {}\n";
			GenerateEvents( &idClass::Type, source );
			GenerateEvent( &EV_Activate, source );
			GenerateEvent( &EV_Touch, source );
		} else {
			source += va( "class %s : %s {\n", type->classname, type->superclass );
		}
		if ( type == &idAI::Type ) {
			source +=
				"	void WaitAction( const idStr &in action ) { SetWaitState( action ); while( IsWaitingForAction() ) { WaitFrame(); } }\n"
				"	void WaitMove() { while( !IsMoveDone() ) { WaitFrame(); } }\n";
		}
		GenerateBools( type, source );
		GenerateEvents( type, source );
		source += "}\n\n";
	}
}
