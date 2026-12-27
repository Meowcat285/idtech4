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

#include "framework/async/NetworkSystem.h"
#include "Entity.h"
#include "Player.h"
#include "WorldSpawn.h"
#include "Game_local.h"
#include "script/ScriptDecl.h"
#include "script/ScriptNetwork.h"
#include "script/ScriptSystem.h"

static const int	SPAWNCOUNT_BITS		= 32 - GENTITYNUM_BITS;
static const int	CLASS_BITS			= 16;
static const int	FUNCTION_BITS		= 16;
static const int	DECL_BITS			= 16;

// bytes that a text can have, with the terminating zero
static const int	MAX_NET_TEXT		= 128;

/*
===============================================================================

	Values

===============================================================================
*/

// a value that was read, before it is put where it belongs
typedef struct netValue_s {
	bool					boolValue;
	int						intValue;
	float					floatValue;
	idStr					text;
	idVec3					vector;
	idAngles				angles;
	asIScriptObject *		object;			// not referenced
} netValue_t;

/*
================
Net_FindType
================
*/
static netValueType_t Net_FindType( asIScriptEngine *engine, int typeId ) {
	if ( typeId == asTYPEID_BOOL ) {
		return NETVALUE_BOOL;
	}
	if ( typeId == asTYPEID_INT32 || Fields_IsEnum( engine->GetTypeInfoById( typeId ) ) ) {
		return NETVALUE_INT;
	}
	if ( typeId == asTYPEID_FLOAT ) {
		return NETVALUE_FLOAT;
	}
	if ( Fields_IsType( engine, typeId, "idStr" ) ) {
		return NETVALUE_STRING;
	}
	if ( Fields_IsType( engine, typeId, "idVec3" ) ) {
		return NETVALUE_VECTOR;
	}
	if ( Fields_IsType( engine, typeId, "idAngles" ) ) {
		return NETVALUE_ANGLES;
	}
	if ( Fields_EntityClass( engine, typeId ) ) {
		return NETVALUE_ENTITY;
	}
	if ( Fields_DeclClass( engine, typeId ) ) {
		return NETVALUE_DECL;
	}
	return NETVALUE_NONE;
}

/*
================
Net_MaxBits

The most that a value can take
================
*/
static int Net_MaxBits( netValueType_t type ) {
	switch( type ) {
	case NETVALUE_BOOL :	return 1;
	case NETVALUE_STRING :	return MAX_NET_TEXT * 8;
	case NETVALUE_VECTOR :
	case NETVALUE_ANGLES :	return 3 * 32;
	case NETVALUE_DECL :	return CLASS_BITS + DECL_BITS;
	default :				return 32;
	}
}

/*
================
Net_WriteDecl
================
*/
static void Net_WriteDecl( asIScriptObject *instance, idBitMsgDelta &msg ) {
	int classNum = 0;
	int declNum = 0;

	if ( instance ) {
		const asITypeInfo *type = instance->GetObjectType();
		const idDecl *decl = NULL;
		const char *name = idDeclScript::GetInstanceName( instance );
		const declType_t declType = declManager->GetDeclTypeFromName( Fields_DeclTypeName( type ) );
		if ( name[ 0 ] && declType != DECL_MAX_TYPES ) {
			decl = declManager->FindType( declType, name, false );
		}
		if ( decl && decl->Index() < ( 1 << DECL_BITS ) ) {
			// the number of the decl type can be different on the other computer, but not the one of the class
			const asIScriptModule *module = type->GetModule();
			while( classNum < (int)module->GetObjectTypeCount() && module->GetObjectTypeByIndex( classNum ) != type ) {
				classNum++;
			}
			classNum++;
			declNum = decl->Index();
		} else {
			gameLocal.Warning( "a %s that isn't from a file can't be sent over the network", type->GetName() );
		}
	}
	msg.WriteBits( classNum, CLASS_BITS );
	msg.WriteBits( declNum, DECL_BITS );
}

/*
================
Net_ReadDecl
================
*/
static asIScriptObject *Net_ReadDecl( const asIScriptModule *module, const idBitMsgDelta &msg ) {
	const int classNum = msg.ReadBits( CLASS_BITS ) - 1;
	const int declNum = msg.ReadBits( DECL_BITS );

	if ( classNum < 0 || classNum >= (int)module->GetObjectTypeCount() ) {
		return NULL;
	}
	const char *typeName = Fields_DeclTypeName( module->GetObjectTypeByIndex( classNum ) );
	if ( !gameLocal.scriptSystem.FindDeclClass( typeName ) ) {
		return NULL;
	}
	if ( declNum < 0 || declNum >= gameLocal.scriptSystem.GetNumDecls( typeName ) ) {
		return NULL;
	}
	return gameLocal.scriptSystem.GetDecl( typeName, declNum );
}

/*
================
Net_WriteValue
================
*/
static void Net_WriteValue( netValueType_t type, const void *address, idBitMsgDelta &msg ) {
	int i;

	switch( type ) {
	case NETVALUE_BOOL :
		msg.WriteBits( *static_cast<const bool *>( address ) ? 1 : 0, 1 );
		break;
	case NETVALUE_INT :
		msg.WriteInt( *static_cast<const int *>( address ) );
		break;
	case NETVALUE_FLOAT :
		msg.WriteFloat( *static_cast<const float *>( address ) );
		break;
	case NETVALUE_STRING :
		msg.WriteText( *static_cast<const idStr *>( address ), MAX_NET_TEXT );
		break;
	case NETVALUE_VECTOR :
	case NETVALUE_ANGLES :
		for( i = 0; i < 3; i++ ) {
			msg.WriteFloat( static_cast<const float *>( address )[ i ] );
		}
		break;
	case NETVALUE_ENTITY : {
		asIScriptObject *instance = *static_cast<asIScriptObject * const *>( address );
		const idEntity *ent = instance ? gameLocal.scriptSystem.GetEntity( instance ) : NULL;
		msg.WriteInt( ent ? gameLocal.GetSpawnId( ent ) : 0 );
		break;
	}
	case NETVALUE_DECL :
		Net_WriteDecl( *static_cast<asIScriptObject * const *>( address ), msg );
		break;
	default :
		break;
	}
}

/*
================
Net_ReadFloat

The other computer can send anything, and a script doesn't expect infinite numbers or NaN
================
*/
static float Net_ReadFloat( const idBitMsgDelta &msg ) {
	const float value = msg.ReadFloat();
	return FLOAT_IS_NAN( value ) ? 0.0f : value;
}

/*
================
Net_ReadValue

Returns the address of the value, for handles it is the one of the handle. Entities that don't exist
and objects of another class than the type says become null
================
*/
static void *Net_ReadValue( const asIScriptModule *module, netValueType_t type, int typeId, const idBitMsgDelta &msg, netValue_t &value ) {
	char	buffer[ MAX_NET_TEXT ];
	int		i;

	switch( type ) {
	case NETVALUE_BOOL :
		value.boolValue = ( msg.ReadBits( 1 ) != 0 );
		return &value.boolValue;
	case NETVALUE_INT :
		value.intValue = msg.ReadInt();
		return &value.intValue;
	case NETVALUE_FLOAT :
		value.floatValue = Net_ReadFloat( msg );
		return &value.floatValue;
	case NETVALUE_STRING :
		msg.ReadText( buffer, sizeof( buffer ) );
		value.text = buffer;
		return &value.text;
	case NETVALUE_VECTOR :
		for( i = 0; i < 3; i++ ) {
			value.vector[ i ] = Net_ReadFloat( msg );
		}
		return &value.vector;
	case NETVALUE_ANGLES :
		for( i = 0; i < 3; i++ ) {
			value.angles[ i ] = Net_ReadFloat( msg );
		}
		return &value.angles;
	default :
		break;
	}

	value.object = NULL;
	if ( type == NETVALUE_ENTITY ) {
		const int id = msg.ReadInt();
		idEntity *ent = gameLocal.entities[ id & ( MAX_GENTITIES - 1 ) ];
		if ( id && ent && gameLocal.GetSpawnId( ent ) == id ) {
			value.object = gameLocal.scriptSystem.GetInstance( ent );
		}
	} else {
		value.object = Net_ReadDecl( module, msg );
	}
	if ( value.object && !value.object->GetObjectType()->DerivesFrom( module->GetEngine()->GetTypeInfoById( typeId ) ) ) {
		value.object = NULL;
	}
	return &value.object;
}

/*
================
Net_SetVariable
================
*/
static void Net_SetVariable( asIScriptObject *instance, const netVariable_t &variable, const void *value ) {
	void *address = instance->GetAddressOfProperty( variable.property );

	switch( variable.type ) {
	case NETVALUE_BOOL :
		*static_cast<bool *>( address ) = *static_cast<const bool *>( value );
		break;
	case NETVALUE_INT :
		*static_cast<int *>( address ) = *static_cast<const int *>( value );
		break;
	case NETVALUE_FLOAT :
		*static_cast<float *>( address ) = *static_cast<const float *>( value );
		break;
	case NETVALUE_STRING :
		*static_cast<idStr *>( address ) = *static_cast<const idStr *>( value );
		break;
	case NETVALUE_VECTOR :
		*static_cast<idVec3 *>( address ) = *static_cast<const idVec3 *>( value );
		break;
	case NETVALUE_ANGLES :
		*static_cast<idAngles *>( address ) = *static_cast<const idAngles *>( value );
		break;
	default : {
		asIScriptObject **handle = static_cast<asIScriptObject **>( address );
		asIScriptObject *previous = *handle;
		*handle = *static_cast<asIScriptObject * const *>( value );
		if ( *handle ) {
			( *handle )->AddRef();
		}
		if ( previous ) {
			previous->Release();
		}
		break;
	}
	}
}

/*
===============================================================================

	idScriptNetwork

===============================================================================
*/

/*
================
idScriptNetwork::Clear
================
*/
void idScriptNetwork::Clear( void ) {
	variables.Clear();
	functions.Clear();
}

/*
================
idScriptNetwork::AddVariable
================
*/
void idScriptNetwork::AddVariable( const char *className, const char *name, const char *fileName, int line, int column ) {
	netMember_t &member = variables.Alloc();
	member.className = className;
	member.name = name;
	member.fileName = fileName;
	member.line = line;
	member.column = column;
	member.target = REMOTE_CLIENTS;
	member.function = NULL;
}

/*
================
idScriptNetwork::AddFunction
================
*/
void idScriptNetwork::AddFunction( remoteTarget_t target, const char *className, const char *name, const char *fileName, int line, int column ) {
	netMember_t &member = functions.Alloc();
	member.className = className;
	member.name = name;
	member.fileName = fileName;
	member.line = line;
	member.column = column;
	member.target = target;
	member.function = NULL;
}

/*
================
Net_EntityType

Returns NULL if there is no entity class with this name
================
*/
static const asITypeInfo *Net_EntityType( asIScriptModule *module, const char *className ) {
	const asITypeInfo *type = module->GetTypeInfoByName( className );
	return ( type && type->DerivesFrom( module->GetTypeInfoByName( "idEntity" ) ) ) ? type : NULL;
}

/*
================
idScriptNetwork::FindVariableType

Returns an error or an empty string
================
*/
idStr idScriptNetwork::FindVariableType( asIScriptModule *module, const netMember_t &variable ) const {
	asIScriptEngine *engine = module->GetEngine();
	int typeId;

	const asITypeInfo *type = Net_EntityType( module, variable.className );
	const int property = type ? Fields_FindProperty( type, variable.name ) : -1;
	if ( property < 0 ) {
		return "only variables of entity classes can be replicated";
	}
	type->GetProperty( property, NULL, &typeId );
	if ( Net_FindType( engine, typeId ) == NETVALUE_NONE ) {
		return va( "'%s' can't be replicated, because of its type %s", variable.name.c_str(), engine->GetTypeDeclaration( typeId ) );
	}
	return "";
}

/*
================
idScriptNetwork::FindFunction

Returns an error or an empty string
================
*/
idStr idScriptNetwork::FindFunction( asIScriptModule *module, netMember_t &member ) const {
	asIScriptEngine *	engine = module->GetEngine();
	const char *		name = member.name;
	const char *		parmName;
	const char *		varName;
	int					bits = FUNCTION_BITS;
	int					typeId;
	asDWORD				flags;
	asUINT				i;

	const asITypeInfo *type = Net_EntityType( module, member.className );
	if ( !type ) {
		return "only functions of entity classes can run on another computer";
	}
	if ( member.name == "Spawn" || member.name == "Main" || member.name == "Think" || member.name == "ClientMain" || member.name == "ClientThink" ) {
		return va( "'%s' can't run on another computer, because the engine calls it", name );
	}
	for( i = 0; i < type->GetMethodCount(); i++ ) {
		asIScriptFunction *function = type->GetMethodByIndex( i, false );
		if ( function->GetObjectType() != type || member.name != function->GetName() ) {
			continue;
		}
		if ( member.function ) {
			return va( "'%s' runs on another computer, so the class can't have two functions with this name", name );
		}
		member.function = function;
	}
	if ( !member.function ) {
		return va( "'%s' can't run on another computer", name );
	}

	for( i = 0; i < member.function->GetParamCount(); i++ ) {
		member.function->GetParam( i, &typeId, &flags, &parmName );
		const netValueType_t valueType = Net_FindType( engine, typeId );
		if ( valueType == NETVALUE_NONE || ( flags & asTM_OUTREF ) ) {
			return va( "'%s' runs on another computer, so it can't have a parameter of type %s%s", name,
						engine->GetTypeDeclaration( typeId ), ( flags & asTM_OUTREF ) ? "&" : "" );
		}
		// CallRemote() finds the values as the first variables of the function
		varName = NULL;
		if ( !parmName || !parmName[ 0 ] || member.function->GetVar( i, &varName ) < 0 || idStr::Cmp( varName, parmName ) != 0 ) {
			return va( "'%s' runs on another computer, so all its parameters need a name", name );
		}
		bits += Net_MaxBits( valueType );
	}
	if ( bits > MAX_EVENT_PARAM_SIZE * 8 ) {
		return va( "the parameters of '%s' can take %d bytes, but only %d can be sent", name, bits / 8, MAX_EVENT_PARAM_SIZE );
	}
	return "";
}

/*
================
Net_StateHeaderBits
================
*/
static int Net_StateHeaderBits( void ) {
	return SPAWNCOUNT_BITS + CLASS_BITS + 32 + 1;
}

/*
================
idScriptNetwork::FindTypes
================
*/
bool idScriptNetwork::FindTypes( asIScriptModule *module ) {
	asIScriptEngine *		engine = module->GetEngine();
	idList<netVariable_t>	list;
	idStr					error;
	bool					ok = true;
	int						i, j;
	asUINT					k;

	for( i = 0; i < variables.Num(); i++ ) {
		error = FindVariableType( module, variables[ i ] );
		if ( error.Length() ) {
			engine->WriteMessage( variables[ i ].fileName, variables[ i ].line, variables[ i ].column, asMSGTYPE_ERROR, error );
			ok = false;
		}
	}
	for( i = 0; i < functions.Num(); i++ ) {
		error = FindFunction( module, functions[ i ] );
		if ( error.Length() ) {
			engine->WriteMessage( functions[ i ].fileName, functions[ i ].line, functions[ i ].column, asMSGTYPE_ERROR, error );
			ok = false;
		}
	}
	if ( functions.Num() >= ( 1 << FUNCTION_BITS ) ) {
		engine->WriteMessage( "", 0, 0, asMSGTYPE_ERROR, "too many functions that run on another computer" );
		ok = false;
	}
	if ( !ok ) {
		return false;
	}

	// a function that replaces one of these has to run in the same place
	for( i = 0; i < functions.Num(); i++ ) {
		const asIScriptFunction *function = functions[ i ].function;
		for( k = 0; k < module->GetObjectTypeCount(); k++ ) {
			const asITypeInfo *type = module->GetObjectTypeByIndex( k );
			if ( type == function->GetObjectType() || !type->DerivesFrom( function->GetObjectType() ) ) {
				continue;
			}
			const asIScriptFunction *other = type->GetMethodByDecl( function->GetDeclaration( false, false, false ), false );
			if ( !other || other->GetObjectType() != type ) {
				continue;
			}
			for( j = 0; j < functions.Num() && functions[ j ].function != other; j++ ) {
			}
			if ( j == functions.Num() || functions[ j ].target != functions[ i ].target ) {
				static const char *names[] = { "server", "client", "clients" };
				engine->WriteMessage( functions[ i ].fileName, functions[ i ].line, functions[ i ].column, asMSGTYPE_ERROR,
										va( "class '%s' replaces '%s', and needs [%s] in front of it too", type->GetName(),
										function->GetName(), names[ functions[ i ].target ] ) );
				ok = false;
			}
		}
	}

	for( k = 0; k < module->GetObjectTypeCount(); k++ ) {
		int bits = Net_StateHeaderBits();
		GetVariables( module->GetObjectTypeByIndex( k ), list );
		for( i = 0; i < list.Num(); i++ ) {
			bits += Net_MaxBits( list[ i ].type );
		}
		if ( bits > MAX_ENTITY_STATE_SIZE * 8 ) {
			const char *className = module->GetObjectTypeByIndex( k )->GetName();
			for( j = 0; j < variables.Num() - 1 && variables[ j ].className != className; j++ ) {
			}
			engine->WriteMessage( variables[ j ].fileName, variables[ j ].line, variables[ j ].column, asMSGTYPE_ERROR,
									va( "the replicated variables of class '%s' can take %d bytes, but only %d can be sent. A text counts as %d",
									className, bits / 8, MAX_ENTITY_STATE_SIZE, MAX_NET_TEXT ) );
			ok = false;
		}
	}
	return ok;
}

/*
================
idScriptNetwork::GetVariables
================
*/
void idScriptNetwork::GetVariables( const asITypeInfo *type, idList<netVariable_t> &list ) const {
	int		i, j, typeId;

	list.Clear();
	if ( !variables.Num() ) {
		return;
	}
	for( i = 0; i < (int)type->GetPropertyCount(); i++ ) {
		const char *name;
		type->GetProperty( i, &name, &typeId );
		for( j = 0; j < variables.Num(); j++ ) {
			if ( variables[ j ].name != name ) {
				continue;
			}
			const asITypeInfo *base = type;
			while( base && variables[ j ].className != base->GetName() ) {
				base = base->GetBaseType();
			}
			if ( base ) {
				netVariable_t &variable = list.Alloc();
				variable.property = i;
				variable.type = Net_FindType( type->GetEngine(), typeId );
				break;
			}
		}
	}
}

/*
================
idScriptNetwork::HasFunctions
================
*/
bool idScriptNetwork::HasFunctions( const asITypeInfo *type ) const {
	int i;

	for( i = 0; i < functions.Num(); i++ ) {
		if ( type->DerivesFrom( functions[ i ].function->GetObjectType() ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idScriptNetwork::Send
================
*/
void idScriptNetwork::Send( const idEntity *ent, const idBitMsg &msg, int clientNum ) const {
	idBitMsg	outMsg;
	byte		msgBuf[ MAX_GAME_MESSAGE_SIZE ];

	outMsg.Init( msgBuf, sizeof( msgBuf ) );
	outMsg.BeginWriting();
	outMsg.WriteByte( GAME_RELIABLE_MESSAGE_EVENT );
	outMsg.WriteBits( gameLocal.GetSpawnId( ent ), 32 );
	outMsg.WriteByte( idEntity::EVENT_SCRIPTFUNCTION );
	outMsg.WriteInt( gameLocal.time );
	outMsg.WriteBits( msg.GetSize(), idMath::BitsForInteger( MAX_EVENT_PARAM_SIZE ) );
	outMsg.WriteData( msg.GetData(), msg.GetSize() );

	if ( gameLocal.isClient ) {
		networkSystem->ClientSendReliableMessage( outMsg );
	} else {
		networkSystem->ServerSendReliableMessage( clientNum, outMsg );
	}
}

/*
================
idScriptNetwork::CallRemote
================
*/
bool idScriptNetwork::CallRemote( idEntity *ent, int index ) const {
	idBitMsg		msg;
	idBitMsgDelta	deltaMsg;
	byte			msgBuf[ MAX_EVENT_PARAM_SIZE ];
	int				clientNum = -1;
	int				typeId;
	asUINT			i;

	const netMember_t &member = functions[ index ];

	if ( member.target == REMOTE_SERVER ) {
		if ( !gameLocal.isClient ) {
			return false;
		}
		if ( ent->GetOwningPlayer() != gameLocal.GetLocalPlayer() ) {
			gameLocal.Warning( "'%s' of entity '%s' wasn't called on the server, because this player doesn't own the entity", member.name.c_str(), ent->GetName() );
			return true;
		}
		if ( !gameLocal.isNewFrame ) {
			// it was sent when this frame ran for the first time
			return true;
		}
	} else {
		if ( gameLocal.isClient || !gameLocal.isMultiplayer ) {
			return false;
		}
		if ( member.target == REMOTE_OWNER ) {
			const idPlayer *owner = ent->GetOwningPlayer();
			if ( !owner ) {
				gameLocal.Warning( "'%s' of entity '%s' wasn't called, because no player owns the entity", member.name.c_str(), ent->GetName() );
				return true;
			}
			if ( owner == gameLocal.GetLocalPlayer() ) {
				return false;
			}
			clientNum = owner->entityNumber;
		}
	}

	// the function was called by its script and just started, so its parameters still have their values
	asIScriptContext *context = asGetActiveContext();
	msg.Init( msgBuf, sizeof( msgBuf ) );
	msg.BeginWriting();
	deltaMsg.Init( NULL, NULL, &msg );
	deltaMsg.WriteBits( index, FUNCTION_BITS );
	for( i = 0; i < member.function->GetParamCount(); i++ ) {
		member.function->GetParam( i, &typeId );
		Net_WriteValue( Net_FindType( context->GetEngine(), typeId ), context->GetAddressOfVar( i ), deltaMsg );
	}
	Send( ent, msg, clientNum );

	return !( member.target == REMOTE_CLIENTS && gameLocal.IsShownHere() );
}

/*
================
idScriptNetwork::ReceiveCall
================
*/
void idScriptNetwork::ReceiveCall( idEntity *ent, int clientNum, const idBitMsg &msg ) const {
	idBitMsgDelta		deltaMsg;
	idList<netValue_t>	values;
	int					i, typeId;
	asDWORD				flags;

	deltaMsg.Init( NULL, NULL, &msg );
	const int index = deltaMsg.ReadBits( FUNCTION_BITS );

	if ( index < 0 || index >= functions.Num() || !ent->scriptClass ||
			!ent->scriptClass->type->DerivesFrom( functions[ index ].function->GetObjectType() ) ) {
		common->DWarning( "entity '%s' has no function with the number %d", ent->GetName(), index );
		return;
	}
	const netMember_t &member = functions[ index ];

	if ( clientNum >= 0 ) {
		// anything can come from a client
		const idPlayer *owner = ent->GetOwningPlayer();
		if ( member.target != REMOTE_SERVER || !owner || owner->entityNumber != clientNum ) {
			common->DWarning( "client %d can't call '%s' of entity '%s'", clientNum, member.name.c_str(), ent->GetName() );
			return;
		}
	} else if ( member.target == REMOTE_SERVER ) {
		return;
	}

	idScriptCall call( member.function, ent->scriptInstance );
	asIScriptEngine *engine = call.context->GetEngine();
	const int numParms = member.function->GetParamCount();

	// the list can't grow later, because the context points to the values
	values.SetNum( numParms );
	for( i = 0; i < numParms; i++ ) {
		member.function->GetParam( i, &typeId, &flags );
		const netValueType_t type = Net_FindType( engine, typeId );
		void *address = Net_ReadValue( member.function->GetModule(), type, typeId, deltaMsg, values[ i ] );
		if ( flags & asTM_INREF ) {
			call.context->SetArgAddress( i, address );
		} else if ( type == NETVALUE_BOOL ) {
			call.context->SetArgByte( i, values[ i ].boolValue );
		} else if ( type == NETVALUE_INT ) {
			call.context->SetArgDWord( i, values[ i ].intValue );
		} else if ( type == NETVALUE_FLOAT ) {
			call.context->SetArgFloat( i, values[ i ].floatValue );
		} else if ( type == NETVALUE_ENTITY || type == NETVALUE_DECL ) {
			call.context->SetArgObject( i, values[ i ].object );
		} else {
			call.context->SetArgObject( i, address );
		}
	}
	gameLocal.scriptSystem.Execute( call.context );
}

/*
================
idScriptNetwork::WriteToSnapshot
================
*/
void idScriptNetwork::WriteToSnapshot( const idEntity *ent, idBitMsgDelta &msg ) const {
	int i;

	const idScriptClass *scriptClass = ent->scriptClass;
	const idPlayer *owner = ent->GetOwningPlayer();

	msg.WriteBits( gameLocal.spawnIds[ ent->entityNumber ], SPAWNCOUNT_BITS );
	msg.WriteBits( gameLocal.scriptSystem.GetClassNum( scriptClass ), CLASS_BITS );
	msg.WriteInt( owner ? gameLocal.GetSpawnId( owner ) : 0 );
	msg.WriteBits( ent->IsHidden() ? 1 : 0, 1 );
	for( i = 0; i < scriptClass->variables.Num(); i++ ) {
		const netVariable_t &variable = scriptClass->variables[ i ];
		Net_WriteValue( variable.type, ent->scriptInstance->GetAddressOfProperty( variable.property ), msg );
	}
}

/*
================
idScriptNetwork::ReadFromSnapshot
================
*/
void idScriptNetwork::ReadFromSnapshot( int entityNum, const idBitMsgDelta &msg ) const {
	netValue_t	value;
	int			i;

	const int spawnCount = msg.ReadBits( SPAWNCOUNT_BITS );
	const int classNum = msg.ReadBits( CLASS_BITS );
	const int ownerId = msg.ReadInt();
	const bool hidden = ( msg.ReadBits( 1 ) != 0 );

	const idScriptClass *scriptClass = gameLocal.scriptSystem.GetClassByNum( classNum );
	if ( !scriptClass ) {
		gameLocal.Error( "the server sent an unknown script class %d for entity %d", classNum, entityNum );
		return;
	}

	// the entity can be missing if the message that spawns or removes it comes earlier or later
	idEntity *ent = gameLocal.entities[ entityNum ];
	if ( ent && ( gameLocal.spawnIds[ entityNum ] != spawnCount || ent->scriptClass != scriptClass ) ) {
		ent = NULL;
	}
	if ( ent ) {
		ent->SetOwningPlayer( ownerId );
		if ( hidden != ent->IsHidden() && !ent->IsType( idPlayer::Type ) ) {
			if ( hidden ) {
				ent->Hide();
			} else {
				ent->Show();
			}
		}
	}

	for( i = 0; i < scriptClass->variables.Num(); i++ ) {
		const netVariable_t &variable = scriptClass->variables[ i ];
		int typeId;
		scriptClass->type->GetProperty( variable.property, NULL, &typeId );
		const void *address = Net_ReadValue( scriptClass->type->GetModule(), variable.type, typeId, msg, value );
		if ( ent ) {
			Net_SetVariable( ent->scriptInstance, variable, address );
		}
	}
}
