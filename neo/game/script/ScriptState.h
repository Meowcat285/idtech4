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

#ifndef __SCRIPTSTATE_H__
#define __SCRIPTSTATE_H__

/*
===============================================================================

	Script state

	Writes the script objects, the global variables and the threads of a running
	map to a file, and restores them. That is used for savegames, and to go on
	with changed scripts while a map is running.

	Everything is found by its name when it is restored, because the scripts can
	be different ones. Variables that are gone or have another type now are
	skipped, new ones keep their default. A thread only goes on where it was if
	the functions that it is running have the same code, apart from constants.
	Otherwise it starts again.

===============================================================================
*/

class asIScriptContext;
class asIScriptEngine;
class asIScriptFunction;
class asIScriptModule;
class asIScriptObject;
class asITypeInfo;

class idEntity;
class idScriptThread;

// the engine's memory files can't be used by the game library
class idScriptStateBuffer {
public:
							idScriptStateBuffer( void );

	const byte *			Ptr( void ) const { return data.Ptr(); }
	int						Length( void ) const { return data.Num(); }
	int						Tell( void ) const { return readPos; }
	void					Seek( int pos ) { readPos = pos; }
							// changes the length and returns the memory to write to
	byte *					SetLength( int length );

	void					Write( const void *source, int length );
	void					WriteInt( int value ) { Write( &value, sizeof( value ) ); }
	void					WriteUnsignedInt( unsigned int value ) { Write( &value, sizeof( value ) ); }
	void					WriteFloat( float value ) { Write( &value, sizeof( value ) ); }
	void					WriteBool( bool value ) { WriteInt( value ); }
	void					WriteVec3( const idVec3 &value ) { Write( &value, sizeof( value ) ); }
	void					WriteString( const char *value );

	void					Read( void *dest, int length );
	void					ReadInt( int &value ) { Read( &value, sizeof( value ) ); }
	void					ReadUnsignedInt( unsigned int &value ) { Read( &value, sizeof( value ) ); }
	void					ReadFloat( float &value ) { Read( &value, sizeof( value ) ); }
	void					ReadBool( bool &value );
	void					ReadVec3( idVec3 &value ) { Read( &value, sizeof( value ) ); }
	void					ReadString( idStr &value );

private:
	idList<byte>			data;
	int						readPos;
};

typedef enum {
	SCRIPTOBJECT_CLASS,
	SCRIPTOBJECT_ARRAY,
	SCRIPTOBJECT_FUNCTION,
	SCRIPTOBJECT_DECL			// belongs to a decl, so only its name is written
} scriptObjectKind_t;

// object that handles can refer to
typedef struct scriptStateObject_s {
	scriptObjectKind_t		kind;
	void *					pointer;			// the reader has a reference to it, the writer doesn't
	asITypeInfo *			type;
	idStr					typeName;
	int						owner;				// object that has this one as a member, OWNER_NONE or OWNER_GLOBAL
	idStr					member;				// name of the variable
	int						element;			// number in the array, or -1

	int						size;				// of an array
	idStr					functionType;		// class of the function, or empty
	idStr					functionName;		// declaration, or the name of a decl
	int						functionObject;		// or OBJECT_NULL
	idStrList				newMembers;			// variables of the class that were not saved
	bool					resolved;
} scriptStateObject_t;

class idScriptStateWriter {
public:
							idScriptStateWriter( asIScriptModule *module, idScriptStateBuffer *file );

	void					Write( const idList<idScriptThread *> &threads, const idList<scriptSignal_t> &signals );

private:
	asIScriptModule *		module;
	asIScriptEngine *		engine;
	idScriptStateBuffer *	file;
	idList<scriptStateObject_t> objects;
	idHashIndex				objectHash;

	int						AddObject( void *pointer, asITypeInfo *type );
	int						FindObject( const void *pointer ) const;
	void					AddValue( void *address, int typeId, int owner, const char *member, int element );
	void					AddMembers( int num );
	void					AddThread( const idScriptThread *thread );

	void					WriteHandle( const void *pointer );
	void					WriteValue( void *address, int typeId );
	void					WriteMembers( const scriptStateObject_t &object );
	void					WriteThread( const idScriptThread *thread );
	bool					WriteFrame( asIScriptContext *context, int level, idScriptStateBuffer *file );
};

class idScriptStateReader {
public:
							idScriptStateReader( asIScriptModule *module, idScriptStateBuffer *file );
							~idScriptStateReader( void );

							// the threads and signals are added to the lists. Think functions run again if they were stopped
							// by an error when the scripts are reloaded
	void					Read( idList<idScriptThread *> &threads, idList<scriptSignal_t> &signals, bool reload );

private:
	asIScriptModule *		module;
	asIScriptEngine *		engine;
	idScriptStateBuffer *	file;
	idList<scriptStateObject_t> objects;

	void *					Resolve( int num );
	void					ReadHandle( void **address, int typeId );
	void					ReadValue( void *address, int typeId );
	void					ReadMembers( scriptStateObject_t &object );
	void					ReadEntity( bool reload );
	idScriptThread *		ReadThread( void );
	bool					ReadFrames( asIScriptContext *context );
	void					ReadFrame( asIScriptContext *context );
	asIScriptFunction *		FindFunction( const char *type, const char *name, bool isVirtual = false ) const;
};

#endif /* !__SCRIPTSTATE_H__ */
