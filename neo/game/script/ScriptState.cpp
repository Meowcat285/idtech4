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
#include <scriptarray/scriptarray.h>
#include <new>

#include "idlib/hashing/MD5.h"
#include "gamesys/SysCvar.h"
#include "Entity.h"
#include "Game_local.h"
#include "script/ScriptDecl.h"
#include "script/ScriptState.h"
#include "script/ScriptThread.h"

static const int OBJECT_NULL		= -1;
static const int OWNER_NONE			= -1;
static const int OWNER_GLOBAL		= -2;

typedef enum {
	VALUE_NONE,				// can't be saved
	VALUE_PRIMITIVE,
	VALUE_HANDLE,
	VALUE_MEMBER,			// object that belongs to the variable, its content is with the other objects
	VALUE_STRUCT,			// idStr, idVec3 etc.
	VALUE_CVAR				// handle to an idCVar
} scriptValueKind_t;

/*
===============================================================================

	idScriptStateBuffer

===============================================================================
*/

/*
================
idScriptStateBuffer::idScriptStateBuffer
================
*/
idScriptStateBuffer::idScriptStateBuffer( void ) {
	data.SetGranularity( 16384 );
	readPos = 0;
}

/*
================
idScriptStateBuffer::SetLength
================
*/
byte *idScriptStateBuffer::SetLength( int length ) {
	data.SetNum( length, false );
	return data.Ptr();
}

/*
================
idScriptStateBuffer::Write
================
*/
void idScriptStateBuffer::Write( const void *source, int length ) {
	const int start = data.Num();
	if ( length > 0 ) {
		data.SetNum( start + length, false );
		memcpy( data.Ptr() + start, source, length );
	}
}

/*
================
idScriptStateBuffer::WriteString
================
*/
void idScriptStateBuffer::WriteString( const char *value ) {
	const int length = idStr::Length( value );
	WriteInt( length );
	Write( value, length );
}

/*
================
idScriptStateBuffer::Read
================
*/
void idScriptStateBuffer::Read( void *dest, int length ) {
	if ( length < 0 || readPos + length > data.Num() ) {
		gameLocal.Error( "The saved state of the scripts is damaged" );
	}
	memcpy( dest, data.Ptr() + readPos, length );
	readPos += length;
}

/*
================
idScriptStateBuffer::ReadBool
================
*/
void idScriptStateBuffer::ReadBool( bool &value ) {
	int number;
	ReadInt( number );
	value = ( number != 0 );
}

/*
================
idScriptStateBuffer::ReadString
================
*/
void idScriptStateBuffer::ReadString( idStr &value ) {
	int length;
	ReadInt( length );
	if ( length < 0 || readPos + length > data.Num() ) {
		gameLocal.Error( "The saved state of the scripts is damaged" );
	}
	value.Empty();
	value.Append( reinterpret_cast<const char *>( data.Ptr() + readPos ), length );
	readPos += length;
}

/*
===============================================================================

	Helper functions

===============================================================================
*/

/*
================
IsArray
================
*/
static bool IsArray( const asITypeInfo *type ) {
	return ( type->GetFlags() & asOBJ_TEMPLATE ) && idStr::Cmp( type->GetName(), "array" ) == 0;
}

/*
================
GetValueKind
================
*/
static scriptValueKind_t GetValueKind( asIScriptEngine *engine, int typeId ) {
	if ( !( typeId & asTYPEID_MASK_OBJECT ) ) {
		return typeId == asTYPEID_VOID ? VALUE_NONE : VALUE_PRIMITIVE;
	}

	const asITypeInfo *type = engine->GetTypeInfoById( typeId );
	if ( !type ) {
		return VALUE_NONE;
	}
	if ( type->GetFlags() & ( asOBJ_SCRIPT_OBJECT | asOBJ_FUNCDEF ) || IsArray( type ) ) {
		return ( typeId & asTYPEID_OBJHANDLE || type->GetFlags() & asOBJ_FUNCDEF ) ? VALUE_HANDLE : VALUE_MEMBER;
	}
	if ( ( typeId & asTYPEID_OBJHANDLE ) && idStr::Cmp( type->GetName(), "idCVar" ) == 0 ) {
		return VALUE_CVAR;
	}
	return ( type->GetFlags() & asOBJ_VALUE ) ? VALUE_STRUCT : VALUE_NONE;
}

/*
================
WriteStruct
================
*/
static void WriteStruct( idScriptStateBuffer *file, const asITypeInfo *type, const void *address ) {
	const char *name = type->GetName();

	if ( idStr::Cmp( name, "idStr" ) == 0 ) {
		file->WriteString( *static_cast<const idStr *>( address ) );
	} else if ( idStr::Cmp( name, "idVec3" ) == 0 ) {
		file->WriteVec3( *static_cast<const idVec3 *>( address ) );
	} else if ( idStr::Cmp( name, "idAngles" ) == 0 ) {
		const idAngles &angles = *static_cast<const idAngles *>( address );
		file->WriteVec3( idVec3( angles.pitch, angles.yaw, angles.roll ) );
	} else if ( idStr::Cmp( name, "idDict" ) == 0 ) {
		const idDict &dict = *static_cast<const idDict *>( address );
		file->WriteInt( dict.GetNumKeyVals() );
		for( int i = 0; i < dict.GetNumKeyVals(); i++ ) {
			file->WriteString( dict.GetKeyVal( i )->GetKey() );
			file->WriteString( dict.GetKeyVal( i )->GetValue() );
		}
	} else if ( idStr::Cmp( name, "trace_t" ) == 0 ) {
		// only what scripts can use
		const trace_t &trace = *static_cast<const trace_t *>( address );
		file->WriteFloat( trace.fraction );
		file->WriteVec3( trace.endpos );
		file->WriteVec3( trace.c.point );
		file->WriteVec3( trace.c.normal );
		file->WriteInt( trace.c.contents );
		file->WriteInt( trace.c.entityNum );
	} else if ( idStr::Cmp( name, "idCmdArgs" ) == 0 ) {
		const idCmdArgs &args = *static_cast<const idCmdArgs *>( address );
		file->WriteInt( args.Argc() );
		for( int i = 0; i < args.Argc(); i++ ) {
			file->WriteString( args.Argv( i ) );
		}
	} else {
		assert( !"type can't be saved" );
	}
}

/*
================
ReadStruct
================
*/
static void ReadStruct( idScriptStateBuffer *file, const asITypeInfo *type, void *address ) {
	const char *name = type->GetName();

	if ( idStr::Cmp( name, "idStr" ) == 0 ) {
		file->ReadString( *static_cast<idStr *>( address ) );
	} else if ( idStr::Cmp( name, "idVec3" ) == 0 ) {
		file->ReadVec3( *static_cast<idVec3 *>( address ) );
	} else if ( idStr::Cmp( name, "idAngles" ) == 0 ) {
		idVec3 angles;
		file->ReadVec3( angles );
		static_cast<idAngles *>( address )->Set( angles.x, angles.y, angles.z );
	} else if ( idStr::Cmp( name, "idDict" ) == 0 ) {
		idDict &dict = *static_cast<idDict *>( address );
		int num;
		idStr key, value;
		file->ReadInt( num );
		dict.Clear();
		for( int i = 0; i < num; i++ ) {
			file->ReadString( key );
			file->ReadString( value );
			dict.Set( key, value );
		}
	} else if ( idStr::Cmp( name, "trace_t" ) == 0 ) {
		trace_t &trace = *static_cast<trace_t *>( address );
		file->ReadFloat( trace.fraction );
		file->ReadVec3( trace.endpos );
		file->ReadVec3( trace.c.point );
		file->ReadVec3( trace.c.normal );
		file->ReadInt( trace.c.contents );
		file->ReadInt( trace.c.entityNum );
	} else if ( idStr::Cmp( name, "idCmdArgs" ) == 0 ) {
		idCmdArgs &args = *static_cast<idCmdArgs *>( address );
		int num;
		idStr arg;
		file->ReadInt( num );
		args.Clear();
		for( int i = 0; i < num; i++ ) {
			file->ReadString( arg );
			args.AppendArg( arg );
		}
	}
}

/*
================
ConstructStruct
================
*/
static void ConstructStruct( const asITypeInfo *type, void *address ) {
	const char *name = type->GetName();

	if ( idStr::Cmp( name, "idStr" ) == 0 ) {
		new( address ) idStr;
	} else if ( idStr::Cmp( name, "idDict" ) == 0 ) {
		new( address ) idDict;
	} else {
		memset( address, 0, type->GetSize() );
	}
}

/*
================
GetCodeChecksum

Only includes what has to be the same for a function to go on where it was, which are the
instructions and variables, but not constants or the numbers of functions
================
*/
static int GetCodeChecksum( asIScriptFunction *function ) {
	idStr		text;
	asUINT		i, length;
	const char *name;
	int			typeId;

	asDWORD *code = function->GetByteCode( &length );
	for( i = 0; code && i < length; ) {
		const int op = *reinterpret_cast<asBYTE *>( code + i );
		text += va( "%d ", op );
		i += asBCTypeSize[ asBCInfo[ op ].type ];
	}
	for( i = 0; i < function->GetVarCount(); i++ ) {
		function->GetVar( i, &name, &typeId );
		text += va( "%s %s;", function->GetVarDecl( i ), name ? name : "" );
	}
	return MD5_BlockChecksum( text.c_str(), text.Length() );
}

/*
================
GetFunctionType
================
*/
static const char *GetFunctionType( const asIScriptFunction *function ) {
	return function->GetObjectType() ? function->GetObjectType()->GetName() : "";
}

/*
===============================================================================

	idScriptStateWriter

===============================================================================
*/

/*
================
idScriptStateWriter::idScriptStateWriter
================
*/
idScriptStateWriter::idScriptStateWriter( asIScriptModule *module, idScriptStateBuffer *file ) {
	this->module = module;
	this->file = file;
	engine = module->GetEngine();
}

/*
================
idScriptStateWriter::FindObject
================
*/
int idScriptStateWriter::FindObject( const void *pointer ) const {
	int i;

	for( i = objectHash.First( (int)( (intptr_t)pointer >> 4 ) ); i != -1; i = objectHash.Next( i ) ) {
		if ( objects[ i ].pointer == pointer ) {
			return i;
		}
	}
	return OBJECT_NULL;
}

/*
================
idScriptStateWriter::AddObject
================
*/
int idScriptStateWriter::AddObject( void *pointer, asITypeInfo *type ) {
	scriptStateObject_t object;

	if ( !pointer ) {
		return OBJECT_NULL;
	}
	int num = FindObject( pointer );
	if ( num != OBJECT_NULL ) {
		return num;
	}

	object.pointer = pointer;
	object.type = type;
	object.owner = OWNER_NONE;
	object.element = -1;
	object.size = 0;
	object.functionObject = OBJECT_NULL;
	object.resolved = true;

	if ( type->GetFlags() & asOBJ_FUNCDEF ) {
		object.kind = SCRIPTOBJECT_FUNCTION;
		object.typeName = type->GetName();
	} else if ( IsArray( type ) ) {
		object.kind = SCRIPTOBJECT_ARRAY;
		object.typeName = engine->GetTypeDeclaration( type->GetTypeId(), true );
		object.size = static_cast<CScriptArray *>( pointer )->GetSize();
	} else {
		// the variable could be of a parent class
		object.kind = SCRIPTOBJECT_CLASS;
		object.type = static_cast<asIScriptObject *>( pointer )->GetObjectType();
		object.typeName = engine->GetTypeDeclaration( object.type->GetTypeId(), true );
		if ( object.type->DerivesFrom( module->GetTypeInfoByName( "idDecl" ) ) ) {
			// objects that a script created itself have no name
			object.functionName = idDeclScript::GetInstanceName( static_cast<asIScriptObject *>( pointer ) );
			if ( object.functionName.Length() ) {
				object.kind = SCRIPTOBJECT_DECL;
			}
		}
	}

	num = objects.Append( object );
	objectHash.Add( (int)( (intptr_t)pointer >> 4 ), num );
	return num;
}

/*
================
idScriptStateWriter::AddValue
================
*/
void idScriptStateWriter::AddValue( void *address, int typeId, int owner, const char *member, int element ) {
	asITypeInfo *type = engine->GetTypeInfoById( typeId );

	switch( GetValueKind( engine, typeId ) ) {
	case VALUE_HANDLE :
		AddObject( *static_cast<void **>( address ), type );
		break;
	case VALUE_MEMBER : {
		const int num = AddObject( address, type );
		if ( num != OBJECT_NULL ) {
			objects[ num ].owner = owner;
			objects[ num ].member = member;
			objects[ num ].element = element;
		}
		break;
	}
	default :
		break;
	}
}

/*
================
idScriptStateWriter::AddMembers
================
*/
void idScriptStateWriter::AddMembers( int num ) {
	asUINT i;

	// the list can move while objects are added
	void *pointer = objects[ num ].pointer;

	switch( objects[ num ].kind ) {
	case SCRIPTOBJECT_CLASS : {
		asIScriptObject *object = static_cast<asIScriptObject *>( pointer );
		for( i = 0; i < object->GetPropertyCount(); i++ ) {
			AddValue( object->GetAddressOfProperty( i ), object->GetPropertyTypeId( i ), num, object->GetPropertyName( i ), -1 );
		}
		break;
	}
	case SCRIPTOBJECT_ARRAY : {
		CScriptArray *array = static_cast<CScriptArray *>( pointer );
		for( i = 0; i < array->GetSize(); i++ ) {
			AddValue( array->At( i ), array->GetElementTypeId(), num, "", i );
		}
		break;
	}
	case SCRIPTOBJECT_FUNCTION : {
		asIScriptFunction *function = static_cast<asIScriptFunction *>( pointer );
		if ( function->GetFuncType() == asFUNC_DELEGATE ) {
			const int object = AddObject( function->GetDelegateObject(), function->GetDelegateObjectType() );
			objects[ num ].functionObject = object;
			function = function->GetDelegateFunction();
		}
		objects[ num ].functionType = GetFunctionType( function );
		objects[ num ].functionName = function->GetDeclaration( false, true );
		break;
	}
	case SCRIPTOBJECT_DECL :
		break;
	}
}

/*
================
idScriptStateWriter::AddThread
================
*/
void idScriptStateWriter::AddThread( const idScriptThread *thread ) {
	asIScriptContext *	context = thread->GetContext();
	asUINT				level;
	int					i, typeId;
	asETypeModifiers	modifiers;

	if ( thread->GetObject() ) {
		AddObject( thread->GetObject(), thread->GetObject()->GetObjectType() );
	}
	if ( context->GetState() != asEXECUTION_SUSPENDED ) {
		return;
	}
	for( level = 0; level < context->GetCallstackSize(); level++ ) {
		if ( context->GetThisPointer( level ) ) {
			AddObject( context->GetThisPointer( level ), engine->GetTypeInfoById( context->GetThisTypeId( level ) ) );
		}
		for( i = 0; i < context->GetVarCount( level ); i++ ) {
			context->GetVar( i, level, NULL, &typeId, &modifiers );
			void *address = context->GetAddressOfVar( i, level );
			if ( address && !( modifiers & asTM_INOUTREF ) ) {
				AddValue( address, typeId, OWNER_NONE, "", -1 );
			}
		}
	}
}

/*
================
idScriptStateWriter::WriteHandle
================
*/
void idScriptStateWriter::WriteHandle( const void *pointer ) {
	file->WriteInt( pointer ? FindObject( pointer ) : OBJECT_NULL );
}

/*
================
idScriptStateWriter::WriteValue

The kind and size are written too, so that it can be skipped
================
*/
void idScriptStateWriter::WriteValue( void *address, int typeId ) {
	const scriptValueKind_t	kind = GetValueKind( engine, typeId );
	idScriptStateBuffer *	previous = file;
	idScriptStateBuffer	memory;

	previous->WriteString( engine->GetTypeDeclaration( typeId, true ) );

	file = &memory;
	switch( kind ) {
	case VALUE_PRIMITIVE :
		file->Write( address, engine->GetSizeOfPrimitiveType( typeId ) );
		break;
	case VALUE_HANDLE :
		WriteHandle( *static_cast<void **>( address ) );
		break;
	case VALUE_MEMBER :
		WriteHandle( address );
		break;
	case VALUE_STRUCT :
		WriteStruct( file, engine->GetTypeInfoById( typeId ), address );
		break;
	case VALUE_CVAR : {
		const idScriptCVar *cvar = *static_cast<idScriptCVar **>( address );
		file->WriteString( cvar ? cvar->name.c_str() : "" );
		break;
	}
	default :
		break;
	}
	file = previous;

	file->WriteInt( memory.Length() );
	file->Write( memory.Ptr(), memory.Length() );
}

/*
================
idScriptStateWriter::WriteMembers
================
*/
void idScriptStateWriter::WriteMembers( const scriptStateObject_t &object ) {
	asUINT i;

	if ( object.kind == SCRIPTOBJECT_CLASS ) {
		asIScriptObject *instance = static_cast<asIScriptObject *>( object.pointer );
		file->WriteInt( instance->GetPropertyCount() );
		for( i = 0; i < instance->GetPropertyCount(); i++ ) {
			file->WriteString( instance->GetPropertyName( i ) );
			WriteValue( instance->GetAddressOfProperty( i ), instance->GetPropertyTypeId( i ) );
		}
	} else if ( object.kind == SCRIPTOBJECT_ARRAY ) {
		CScriptArray *array = static_cast<CScriptArray *>( object.pointer );
		for( i = 0; i < array->GetSize(); i++ ) {
			WriteValue( array->At( i ), array->GetElementTypeId() );
		}
	}
}

/*
================
idScriptStateWriter::WriteFrame

Writes the variables of a running function. Returns false if it can't go on from here
================
*/
bool idScriptStateWriter::WriteFrame( asIScriptContext *context, int level, idScriptStateBuffer *frameFile ) {
	int					i, j, typeId, offset;
	asETypeModifiers	modifiers;
	asIScriptFunction *	function;
	asDWORD				framePointer, programPointer, stackPointer, stackIndex;
	bool				onHeap;
	bool				ok = true;
	idScriptStateBuffer *	previous = file;

	if ( context->GetCallStateRegisters( level, &framePointer, &function, &programPointer, &stackPointer, &stackIndex ) < 0 ||
			context->GetArgsOnStackCount( level ) != 0 ) {
		return false;
	}

	file = frameFile;
	file->WriteUnsignedInt( framePointer );
	file->WriteUnsignedInt( programPointer );
	file->WriteUnsignedInt( stackPointer );
	file->WriteUnsignedInt( stackIndex );
	WriteHandle( context->GetThisPointer( level ) );

	file->WriteInt( context->GetVarCount( level ) );
	for( i = 0; i < context->GetVarCount( level ); i++ ) {
		const char *name;
		context->GetVar( i, level, &name, &typeId, &modifiers, &onHeap, &offset );
		void *address = context->GetAddressOfVar( i, level );

		if ( modifiers & asTM_INOUTREF ) {
			// parameters refer to a variable of the calling function
			int variable = -1;
			if ( address && level + 1 < (int)context->GetCallstackSize() ) {
				for( j = 0; j < context->GetVarCount( level + 1 ) && variable == -1; j++ ) {
					if ( context->GetAddressOfVar( j, level + 1 ) == address ) {
						variable = j;
					}
				}
			}
			if ( variable == -1 && ( offset <= 0 || ( name && name[ 0 ] && context->IsVarInScope( i, level ) ) ) ) {
				ok = false;
			}
			file->WriteBool( variable != -1 );
			file->WriteInt( variable );
			continue;
		}

		const scriptValueKind_t kind = GetValueKind( engine, typeId );
		const bool used = ( address != NULL && kind != VALUE_NONE );
		if ( address && kind == VALUE_NONE && onHeap ) {
			ok = false;
		}
		file->WriteBool( used );
		if ( used ) {
			WriteValue( address, typeId );
		}
	}

	file = previous;
	return ok;
}

/*
================
idScriptStateWriter::WriteThread
================
*/
void idScriptStateWriter::WriteThread( const idScriptThread *thread ) {
	asIScriptContext *	context = thread->GetContext();
	idScriptStateBuffer	memory;
	int					i;
	const int			numFrames = context->GetCallstackSize();
	asDWORD				stackPointer = 0, argumentsSize = 0;
	asQWORD				valueRegister = 0;
	void *				objectRegister = NULL;
	bool				resume = false;

	thread->Save( file );
	WriteHandle( thread->GetObject() );

	// the function that it was started with
	const asIScriptFunction *function = context->GetFunction( numFrames - 1 );
	file->WriteString( GetFunctionType( function ) );
	file->WriteString( function->GetDeclaration( false, true ) );

	const bool started = ( context->GetState() == asEXECUTION_SUSPENDED );
	if ( started ) {
		context->GetStateRegisters( 0, NULL, NULL, &stackPointer, &argumentsSize, &valueRegister, &objectRegister, NULL );
		resume = ( objectRegister == NULL );
		for( i = numFrames - 1; i >= 0 && resume; i-- ) {
			resume = WriteFrame( context, i, &memory );
		}
	}

	file->WriteBool( started );
	file->WriteBool( resume );
	if ( resume ) {
		file->WriteUnsignedInt( stackPointer );
		file->WriteUnsignedInt( argumentsSize );
		file->Write( &valueRegister, sizeof( valueRegister ) );
		file->WriteInt( numFrames );
		for( i = numFrames - 1; i >= 0; i-- ) {
			asIScriptFunction *called = context->GetFunction( i );
			file->WriteString( GetFunctionType( called ) );
			file->WriteString( called->GetDeclaration( false, true ) );
			file->WriteInt( GetCodeChecksum( called ) );
		}
		file->WriteInt( memory.Length() );
		file->Write( memory.Ptr(), memory.Length() );
	}
}

/*
================
idScriptStateWriter::Write
================
*/
void idScriptStateWriter::Write( const idList<idScriptThread *> &threads, const idList<scriptSignal_t> &signals ) {
	int				i, typeId, num;
	asUINT			j;
	const char *	name;
	const char *	nameSpace;
	bool			isConst;
	idEntity *		ent;

	// find everything that handles can refer to
	for( j = 0; j < module->GetGlobalVarCount(); j++ ) {
		module->GetGlobalVar( j, &name, &nameSpace, &typeId, &isConst );
		if ( !isConst ) {
			AddValue( module->GetAddressOfGlobalVar( j ), typeId, OWNER_GLOBAL, va( "%s::%s", nameSpace, name ), -1 );
		}
	}
	num = 0;
	for( i = 0; i < MAX_GENTITIES; i++ ) {
		ent = gameLocal.entities[ i ];
		if ( ent && ent->scriptInstance ) {
			AddObject( ent->scriptInstance, ent->scriptInstance->GetObjectType() );
			num++;
		}
	}
	int numThreads = 0;
	for( i = 0; i < threads.Num(); i++ ) {
		if ( !threads[ i ]->IsDying() ) {
			AddThread( threads[ i ] );
			numThreads++;
		}
	}
	asITypeInfo *functionType = engine->GetTypeInfoById( engine->GetTypeIdByDecl( "threadFunc_t" ) );
	for( i = 0; i < signals.Num(); i++ ) {
		AddObject( signals[ i ].function, functionType );
	}
	for( i = 0; i < objects.Num(); i++ ) {
		AddMembers( i );
	}

	file->WriteInt( objects.Num() );
	for( i = 0; i < objects.Num(); i++ ) {
		const scriptStateObject_t &object = objects[ i ];
		file->WriteInt( object.kind );
		file->WriteString( object.typeName );
		file->WriteInt( object.owner );
		file->WriteString( object.member );
		file->WriteInt( object.element );
		file->WriteInt( object.size );
		file->WriteString( object.functionType );
		file->WriteString( object.functionName );
		file->WriteInt( object.functionObject );
	}
	for( i = 0; i < objects.Num(); i++ ) {
		WriteMembers( objects[ i ] );
	}

	int numGlobals = 0;
	for( j = 0; j < module->GetGlobalVarCount(); j++ ) {
		module->GetGlobalVar( j, NULL, NULL, NULL, &isConst );
		numGlobals += !isConst;
	}
	file->WriteInt( numGlobals );
	for( j = 0; j < module->GetGlobalVarCount(); j++ ) {
		module->GetGlobalVar( j, &name, &nameSpace, &typeId, &isConst );
		if ( !isConst ) {
			file->WriteString( va( "%s::%s", nameSpace, name ) );
			WriteValue( module->GetAddressOfGlobalVar( j ), typeId );
		}
	}

	file->WriteInt( num );
	for( i = 0; i < MAX_GENTITIES; i++ ) {
		ent = gameLocal.entities[ i ];
		if ( ent && ent->scriptInstance ) {
			file->WriteInt( i );
			file->WriteString( ent->scriptClass ? ent->scriptClass->GetName() : "" );
			WriteHandle( ent->scriptInstance );
		}
	}

	file->WriteInt( numThreads );
	for( i = 0; i < threads.Num(); i++ ) {
		if ( !threads[ i ]->IsDying() ) {
			WriteThread( threads[ i ] );
		}
	}

	file->WriteInt( signals.Num() );
	for( i = 0; i < signals.Num(); i++ ) {
		file->WriteInt( signals[ i ].entityId );
		file->WriteInt( signals[ i ].signalnum );
		WriteHandle( signals[ i ].function );
	}
}

/*
===============================================================================

	idScriptStateReader

===============================================================================
*/

/*
================
FindGlobalVar
================
*/
static int FindGlobalVar( asIScriptModule *module, const char *fullName ) {
	asUINT			i;
	const char *	name;
	const char *	nameSpace;
	bool			isConst;

	for( i = 0; i < module->GetGlobalVarCount(); i++ ) {
		module->GetGlobalVar( i, &name, &nameSpace, NULL, &isConst );
		if ( !isConst && idStr::Cmp( va( "%s::%s", nameSpace, name ), fullName ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
FindProperty
================
*/
static int FindProperty( const asIScriptObject *object, const char *name ) {
	asUINT i;

	for( i = 0; i < object->GetPropertyCount(); i++ ) {
		if ( idStr::Cmp( object->GetPropertyName( i ), name ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
idScriptStateReader::idScriptStateReader
================
*/
idScriptStateReader::idScriptStateReader( asIScriptModule *module, idScriptStateBuffer *file ) {
	this->module = module;
	this->file = file;
	engine = module->GetEngine();
}

/*
================
idScriptStateReader::~idScriptStateReader
================
*/
idScriptStateReader::~idScriptStateReader( void ) {
	int i;

	for( i = 0; i < objects.Num(); i++ ) {
		if ( objects[ i ].pointer ) {
			engine->ReleaseScriptObject( objects[ i ].pointer, objects[ i ].type );
		}
	}
}

/*
================
idScriptStateReader::FindFunction
================
*/
asIScriptFunction *idScriptStateReader::FindFunction( const char *typeName, const char *name, bool isVirtual ) const {
	if ( !typeName[ 0 ] ) {
		return module->GetFunctionByDecl( name );
	}
	const asITypeInfo *type = module->GetTypeInfoByName( typeName );
	return type ? type->GetMethodByDecl( name, isVirtual ) : NULL;
}

/*
================
idScriptStateReader::Resolve

Creates an object, or finds it if it is a member of another one. Returns NULL if the scripts
don't have it anymore
================
*/
void *idScriptStateReader::Resolve( int num ) {
	void *	pointer = NULL;
	int		i, typeId;

	if ( num < 0 || num >= objects.Num() ) {
		return NULL;
	}
	scriptStateObject_t &object = objects[ num ];
	if ( object.resolved ) {
		return object.pointer;
	}
	object.resolved = true;

	if ( object.kind == SCRIPTOBJECT_FUNCTION ) {
		// AngelScript can only call functions that a child class could replace through a function handle
		asIScriptFunction *function = FindFunction( object.functionType, object.functionName, true );
		object.type = module->GetTypeInfoByName( object.typeName );
		for( i = 0; !object.type && i < (int)engine->GetFuncdefCount(); i++ ) {
			// the engine doesn't find these by name
			if ( object.typeName == engine->GetFuncdefByIndex( i )->GetName() ) {
				object.type = engine->GetFuncdefByIndex( i );
			}
		}
		if ( !function || !object.type ) {
			return NULL;
		}
		if ( object.functionObject != OBJECT_NULL ) {
			void *self = Resolve( object.functionObject );
			object.pointer = self ? engine->CreateDelegate( function, self ) : NULL;
		} else {
			function->AddRef();
			object.pointer = function;
		}
		return object.pointer;
	}

	object.type = module->GetTypeInfoByDecl( object.typeName );
	if ( !object.type ) {
		return NULL;
	}

	if ( object.kind == SCRIPTOBJECT_DECL ) {
		const char *declType = Fields_DeclTypeName( object.type );
		if ( gameLocal.scriptSystem.FindDeclClass( declType ) ) {
			asIScriptObject *decl = gameLocal.scriptSystem.FindDecl( declType, object.functionName );
			if ( decl ) {
				decl->AddRef();
			}
			object.pointer = decl;
		}
		return object.pointer;
	}

	if ( object.owner == OWNER_NONE ) {
		if ( object.kind == SCRIPTOBJECT_ARRAY ) {
			pointer = CScriptArray::Create( object.type, object.size );
		} else {
			// new variables of the class get their default from the constructor
			pointer = engine->CreateScriptObject( object.type );
			if ( !pointer ) {
				pointer = engine->CreateUninitializedScriptObject( object.type );
			}
		}
		object.pointer = pointer;
		return pointer;
	}

	typeId = 0;
	if ( object.owner == OWNER_GLOBAL ) {
		i = FindGlobalVar( module, object.member );
		if ( i >= 0 ) {
			module->GetGlobalVar( i, NULL, NULL, &typeId );
			pointer = module->GetAddressOfGlobalVar( i );
		}
	} else {
		void *owner = Resolve( object.owner );
		if ( owner && objects[ object.owner ].kind == SCRIPTOBJECT_ARRAY ) {
			CScriptArray *array = static_cast<CScriptArray *>( owner );
			typeId = array->GetElementTypeId();
			pointer = array->At( object.element );
		} else if ( owner ) {
			asIScriptObject *instance = static_cast<asIScriptObject *>( owner );
			i = FindProperty( instance, object.member );
			if ( i >= 0 ) {
				typeId = instance->GetPropertyTypeId( i );
				pointer = instance->GetAddressOfProperty( i );
			}
		}
	}
	if ( !pointer || typeId != object.type->GetTypeId() ) {
		return NULL;
	}
	if ( object.kind == SCRIPTOBJECT_ARRAY ) {
		static_cast<CScriptArray *>( pointer )->Resize( object.size );
	}
	engine->AddRefScriptObject( pointer, object.type );
	object.pointer = pointer;
	return pointer;
}

/*
================
idScriptStateReader::ReadHandle
================
*/
void idScriptStateReader::ReadHandle( void **address, int typeId ) {
	int		num;
	void *	pointer = NULL;

	file->ReadInt( num );
	asITypeInfo *type = engine->GetTypeInfoById( typeId );
	void *source = Resolve( num );
	if ( source ) {
		if ( type->GetFlags() & asOBJ_FUNCDEF ) {
			if ( objects[ num ].type == type ) {
				pointer = source;
				engine->AddRefScriptObject( pointer, type );
			}
		} else {
			// stays null if the class doesn't inherit from this one anymore
			engine->RefCastObject( source, objects[ num ].type, type, &pointer );
		}
	}
	if ( *address ) {
		engine->ReleaseScriptObject( *address, type );
	}
	*address = pointer;
}

/*
================
idScriptStateReader::ReadValue

Skips the value if the variable is gone, so that there is no address, or has another type
================
*/
void idScriptStateReader::ReadValue( void *address, int typeId ) {
	idStr	typeName;
	int		size;

	file->ReadString( typeName );
	file->ReadInt( size );
	const int end = file->Tell() + size;

	if ( address && typeName == engine->GetTypeDeclaration( typeId, true ) ) {
		switch( GetValueKind( engine, typeId ) ) {
		case VALUE_PRIMITIVE :
			file->Read( address, size );
			break;
		case VALUE_HANDLE :
			ReadHandle( static_cast<void **>( address ), typeId );
			break;
		case VALUE_STRUCT :
			ReadStruct( file, engine->GetTypeInfoById( typeId ), address );
			break;
		case VALUE_CVAR : {
			idStr name;
			file->ReadString( name );
			*static_cast<idScriptCVar **>( address ) = gameLocal.scriptSystem.GetConsole().FindCVar( name );
			break;
		}
		default :
			break;
		}
	}
	file->Seek( end );
}

/*
================
idScriptStateReader::ReadMembers
================
*/
void idScriptStateReader::ReadMembers( scriptStateObject_t &object ) {
	int		i, num;
	idStr	name;

	if ( object.kind == SCRIPTOBJECT_CLASS ) {
		asIScriptObject *instance = static_cast<asIScriptObject *>( object.pointer );
		idList<bool> found;
		found.AssureSize( instance ? instance->GetPropertyCount() : 0, false );

		file->ReadInt( num );
		for( i = 0; i < num; i++ ) {
			file->ReadString( name );
			const int index = instance ? FindProperty( instance, name ) : -1;
			if ( index >= 0 ) {
				found[ index ] = true;
			}
			ReadValue( index >= 0 ? instance->GetAddressOfProperty( index ) : NULL, index >= 0 ? instance->GetPropertyTypeId( index ) : 0 );
		}
		for( i = 0; i < found.Num(); i++ ) {
			if ( !found[ i ] ) {
				object.newMembers.Append( instance->GetPropertyName( i ) );
			}
		}
	} else if ( object.kind == SCRIPTOBJECT_ARRAY ) {
		CScriptArray *array = static_cast<CScriptArray *>( object.pointer );
		for( i = 0; i < object.size; i++ ) {
			ReadValue( array ? array->At( i ) : NULL, array ? array->GetElementTypeId() : 0 );
		}
	}
}

/*
================
idScriptStateReader::ReadEntity
================
*/
void idScriptStateReader::ReadEntity( bool reload ) {
	int		i, entityNum, num;
	idStr	className;

	file->ReadInt( entityNum );
	file->ReadString( className );
	file->ReadInt( num );

	idEntity *ent = gameLocal.entities[ entityNum ];
	asIScriptObject *instance = static_cast<asIScriptObject *>( Resolve( num ) );
	if ( !ent ) {
		return;
	}
	if ( className.Length() ) {
		const idScriptClass *scriptClass = gameLocal.scriptSystem.FindClass( className );
		if ( !scriptClass || !instance || !ent->IsType( *scriptClass->nativeType ) ) {
			gameLocal.Warning( "'%s' has no script anymore, because its class '%s' was removed or has another parent", ent->GetName(), className.c_str() );
			ent->BecomeInactive( TH_SCRIPT );
			return;
		}
		ent->scriptClass = scriptClass;
		if ( reload ) {
			if ( scriptClass->think ) {
				ent->BecomeActive( TH_SCRIPT );
			} else {
				ent->BecomeInactive( TH_SCRIPT );
			}
		}
	}
	if ( instance ) {
		instance->AddRef();
		ent->scriptInstance = instance;

		// fields that the class didn't have before
		const idStrList &newMembers = objects[ num ].newMembers;
		for( i = 0; i < newMembers.Num(); i++ ) {
			if ( gameLocal.scriptSystem.GetFields().SetValue( instance, newMembers[ i ], ent->spawnArgs, false ) ) {
				gameLocal.scriptSystem.AddEntityField( ent, newMembers[ i ] );
			}
		}
	}
}

/*
================
idScriptStateReader::ReadFrame

Restores the parameters and variables of the function on top of the stack. The slots have random
content before
================
*/
void idScriptStateReader::ReadFrame( asIScriptContext *context ) {
	int					i, num, typeId, offset;
	asETypeModifiers	modifiers;
	bool				onHeap, used;

	for( i = 0; i < context->GetVarCount(); i++ ) {
		context->GetVar( i, 0, NULL, &typeId, &modifiers, &onHeap, &offset );
		const scriptValueKind_t kind = GetValueKind( engine, typeId );
		if ( onHeap || kind == VALUE_HANDLE || kind == VALUE_MEMBER || kind == VALUE_CVAR || ( modifiers & asTM_INOUTREF ) ) {
			*static_cast<void **>( context->GetAddressOfVar( i, 0, true, true ) ) = NULL;
		}
	}

	file->ReadInt( num );
	for( i = 0; i < num; i++ ) {
		file->ReadBool( used );
		context->GetVar( i, 0, NULL, &typeId, &modifiers, &onHeap, &offset );
		void *slot = context->GetAddressOfVar( i, 0, true, true );

		if ( modifiers & asTM_INOUTREF ) {
			int variable;
			file->ReadInt( variable );
			if ( used ) {
				*static_cast<void **>( slot ) = context->GetAddressOfVar( variable, 1 );
			}
			continue;
		}
		if ( !used ) {
			continue;
		}

		asITypeInfo *type = engine->GetTypeInfoById( typeId );
		switch( GetValueKind( engine, typeId ) ) {
		case VALUE_MEMBER : {
			// the variable has a reference to an object of its own
			idStr	typeName;
			int		size;
			file->ReadString( typeName );
			file->ReadInt( size );
			ReadHandle( static_cast<void **>( slot ), typeId );
			break;
		}
		case VALUE_STRUCT :
			if ( onHeap ) {
				void *&pointer = *static_cast<void **>( slot );
				if ( !pointer ) {
					pointer = engine->CreateScriptObject( type );
				}
				ReadValue( pointer, typeId );
			} else {
				ConstructStruct( type, slot );
				ReadValue( slot, typeId );
			}
			break;
		default :
			ReadValue( slot, typeId );
			break;
		}
	}
}

/*
================
idScriptStateReader::ReadFrames

Returns false if the thread can't go on where it was, because a function has changed
================
*/
bool idScriptStateReader::ReadFrames( asIScriptContext *context ) {
	int				i, numFrames, checksum, size, self;
	unsigned int	framePointer, programPointer, stackPointer, stackIndex, originalStackPointer, argumentsSize;
	asQWORD			valueRegister;
	idStr			type, name;
	bool			ok = true;
	idList<asIScriptFunction *> functions;

	file->ReadUnsignedInt( originalStackPointer );
	file->ReadUnsignedInt( argumentsSize );
	file->Read( &valueRegister, sizeof( valueRegister ) );
	file->ReadInt( numFrames );
	for( i = 0; i < numFrames; i++ ) {
		file->ReadString( type );
		file->ReadString( name );
		file->ReadInt( checksum );
		asIScriptFunction *function = FindFunction( type, name );
		if ( !function || GetCodeChecksum( function ) != checksum ) {
			ok = false;
		}
		functions.Append( function );
	}
	file->ReadInt( size );
	if ( !ok ) {
		file->Seek( file->Tell() + size );
		return false;
	}

	// the function that was called last comes last
	context->StartDeserialization();
	for( i = 0; i < numFrames; i++ ) {
		file->ReadUnsignedInt( framePointer );
		file->ReadUnsignedInt( programPointer );
		file->ReadUnsignedInt( stackPointer );
		file->ReadUnsignedInt( stackIndex );
		file->ReadInt( self );

		void *object = Resolve( self );
		if ( object && i == 0 ) {
			// the context only has a reference to the object of the first function
			engine->AddRefScriptObject( object, objects[ self ].type );
		}
		context->PushFunction( functions[ i ], object );
		context->SetCallStateRegisters( 0, framePointer, functions[ i ], programPointer, stackPointer, stackIndex );
		ReadFrame( context );
	}
	context->SetStateRegisters( 0, NULL, functions[ 0 ], originalStackPointer, argumentsSize, valueRegister, NULL, NULL );
	context->FinishDeserialization();
	return true;
}

/*
================
idScriptStateReader::ReadThread

Returns NULL if the function of the thread is gone
================
*/
idScriptThread *idScriptStateReader::ReadThread( void ) {
	int		num;
	idStr	type, name;
	bool	started, resume;

	idScriptThread *thread = new idScriptThread;
	thread->Restore( file );
	file->ReadInt( num );
	asIScriptObject *object = static_cast<asIScriptObject *>( Resolve( num ) );
	file->ReadString( type );
	file->ReadString( name );
	file->ReadBool( started );
	file->ReadBool( resume );

	thread->SetObject( object );
	if ( resume && ReadFrames( thread->GetContext() ) ) {
		return thread;
	}

	asIScriptFunction *function = FindFunction( type, name );
	if ( !function || function->GetParamCount() || ( num != OBJECT_NULL && !object ) ) {
		gameLocal.Printf( "script thread '%s' ended, because its function is gone\n", thread->GetName() );
		delete thread;
		return NULL;
	}
	if ( started ) {
		gameLocal.Printf( "script thread '%s' starts again, because it can't go on where it was\n", thread->GetName() );
	}
	thread->Start( function );
	return thread;
}

/*
================
idScriptStateReader::Read
================
*/
void idScriptStateReader::Read( idList<idScriptThread *> &threads, idList<scriptSignal_t> &signals, bool reload ) {
	int		i, num, kind;
	idStr	name;

	file->ReadInt( num );
	objects.SetNum( num );
	for( i = 0; i < num; i++ ) {
		scriptStateObject_t &object = objects[ i ];
		file->ReadInt( kind );
		object.kind = static_cast<scriptObjectKind_t>( kind );
		file->ReadString( object.typeName );
		file->ReadInt( object.owner );
		file->ReadString( object.member );
		file->ReadInt( object.element );
		file->ReadInt( object.size );
		file->ReadString( object.functionType );
		file->ReadString( object.functionName );
		file->ReadInt( object.functionObject );
		object.pointer = NULL;
		object.type = NULL;
		object.resolved = false;
	}
	for( i = 0; i < num; i++ ) {
		Resolve( i );
	}
	for( i = 0; i < objects.Num(); i++ ) {
		ReadMembers( objects[ i ] );
	}

	file->ReadInt( num );
	for( i = 0; i < num; i++ ) {
		int typeId = 0;
		file->ReadString( name );
		const int index = FindGlobalVar( module, name );
		if ( index >= 0 ) {
			module->GetGlobalVar( index, NULL, NULL, &typeId );
		}
		ReadValue( index >= 0 ? module->GetAddressOfGlobalVar( index ) : NULL, typeId );
	}

	file->ReadInt( num );
	for( i = 0; i < num; i++ ) {
		ReadEntity( reload );
	}

	file->ReadInt( num );
	for( i = 0; i < num; i++ ) {
		idScriptThread *thread = ReadThread();
		if ( thread ) {
			threads.Append( thread );
		}
	}

	const int functionTypeId = engine->GetTypeIdByDecl( "threadFunc_t@" );
	file->ReadInt( num );
	for( i = 0; i < num; i++ ) {
		scriptSignal_t signal;
		void *function = NULL;
		file->ReadInt( signal.entityId );
		file->ReadInt( signal.signalnum );
		ReadHandle( &function, functionTypeId );
		if ( function ) {
			signal.function = static_cast<asIScriptFunction *>( function );
			signals.Append( signal );
		}
	}
}
