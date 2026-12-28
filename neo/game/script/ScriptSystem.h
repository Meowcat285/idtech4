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

#ifndef __SCRIPTSYSTEM_H__
#define __SCRIPTSYSTEM_H__

/*
===============================================================================

	Script system

	Runs the game code that projects write in AngelScript. All .as files in
	script/ and maps/ are compiled together into one module.

	Every C++ entity class has a script class with the same name, which is
	generated from its events. A script class that inherits from one of them can
	be used as the spawnclass of an entityDef, like a C++ class. An entity has at
	most one script object, which is only created when a script needs it.

	Script objects don't hold a pointer to their entity but its spawn id, so a
	script that keeps using a removed entity gets an error instead of crashing.

===============================================================================
*/

#include <exception>

#include "script/ScriptConsole.h"
#include "script/ScriptFields.h"
#include "script/ScriptNetwork.h"

class asIScriptContext;
class asIScriptEngine;
class asIScriptFunction;
class asIScriptGeneric;
class asIScriptModule;
class asIScriptObject;
class asITypeInfo;
struct asSMessageInfo;

class idDeclDamage;
class idEntity;
class idEventDef;
class idTypeInfo;
class idScriptThread;
class idSaveGame;
class idRestoreGame;

// thrown by gameLocal.Error() while a script calls a C++ function, and turned into a script error
class idScriptException {
public:
	idStr					text;

							idScriptException( const char *text ) : text( text ) {}
};

// error or warning from the compiler or a running script
typedef struct scriptMessage_s {
	idStr					fileName;
	int						line;
	int						column;
	bool					warning;
	idStr					text;
} scriptMessage_t;

//
// Signals
//
SCRIPT_ENUM_CONSTANTS
typedef enum {
	SIG_TOUCH,				// object was touched
	SIG_USE,				// object was used
	SIG_TRIGGER,			// object was activated
	SIG_REMOVED,			// object was removed from the game
	SIG_DAMAGE,				// object was damaged
	SIG_BLOCKED,			// object was blocked

	SIG_MOVER_POS1,			// mover at position 1 (door closed)
	SIG_MOVER_POS2,			// mover at position 2 (door open)
	SIG_MOVER_1TO2,			// mover changing from position 1 to 2
	SIG_MOVER_2TO1,			// mover changing from position 2 to 1

	NUM_SIGNALS
} signalNum_t;

// function that runs when something happens to an entity
typedef struct scriptSignal_s {
	int						entityId;			// spawn id
	int						signalnum;
	asIScriptFunction *		function;
} scriptSignal_t;

// receives what an event returns while it is in scope, see idScriptSystem::ReturnFloat etc.
class idScriptEventReturn {
public:
	float					floatValue;
	int						intValue;
	idVec3					vectorValue;
	idStr					stringValue;
	int						entityValue;		// spawn id

							idScriptEventReturn( void );
							~idScriptEventReturn( void );

	static idScriptEventReturn *current;

private:
	idScriptEventReturn *	previous;
};

// script class that can be spawned
class idScriptClass {
public:
							idScriptClass( asITypeInfo *type, const idTypeInfo *nativeType, const idScriptNetwork &network );
							~idScriptClass( void );

	const char *			GetName( void ) const;
							// the script or C++ class that it inherits from
	const char *			GetBaseName( void ) const;

	asITypeInfo *			type;
	const idTypeInfo *		nativeType;			// closest C++ class that it inherits from

							// NULL if the class doesn't have the function
	asIScriptFunction *		spawn;
	asIScriptFunction *		main;
	asIScriptFunction *		think;
	asIScriptFunction *		takeDamage;
	asIScriptFunction *		clientMain;			// these run on every computer that shows the game to a player
	asIScriptFunction *		clientThink;
	asIScriptFunction **	eventMap;			// functions that replace events, by event number

	bool					networked;			// has variables or functions that use the network
	idList<netVariable_t>	variables;			// replicated ones
};

// field that holds another entity, which may not have spawned yet
typedef struct scriptEntityField_s {
	int						entityId;			// spawn id of the entity that has the field
	idStr					member;				// empty for all of them
} scriptEntityField_t;

// a call of a script function, gives the context and the object back, also if there is an exception
class idScriptCall {
public:
	asIScriptContext *		context;

							// the object is NULL for global functions
							idScriptCall( asIScriptFunction *function, asIScriptObject *object );
							~idScriptCall( void );

private:
	asIScriptObject *		object;
};

class idScriptSystem {
public:
							idScriptSystem( void );

	void					Init( void );
	void					Shutdown( void );

							// compiles the scripts again if any of the files changed, no map can be running
	void					MapStart( void );
	void					MapShutdown( void );
	void					RunFrame( void );

							// compiles the scripts again and goes on with them where the old ones were.
							// Returns false if they have errors, and keeps the old ones
	bool					Reload( void );

	void					Save( idSaveGame *savefile ) const;
							// after all other objects of the game
	void					Restore( idRestoreGame *savefile );

							// turns an error into a script error if a script is running, otherwise it just returns
	void					ThrowError( const char *text ) const;

	const idScriptClass *	FindClass( const char *name ) const;
							// adds the fields of a script class and of the ones that it inherits from. Returns the
							// first C++ class of them, or NULL if there is no such script class
	const idTypeInfo *		GetClassFields( const char *name, idFieldList &list );
							// finds a script class that is a decl type
	asITypeInfo *			FindDeclClass( const char *declType ) const;
							// what a decl type from a script is for, or NULL if it isn't from a script
	const char *			GetDeclDescription( const char *declType ) const;
							// returns NULL if there is no such decl, and turns an unknown type into a script error
	asIScriptObject *		FindDecl( const char *typeName, const char *name );
	int						GetNumDecls( const char *typeName );
	asIScriptObject *		GetDecl( const char *typeName, int index );
							// Goes through the shapes for the map editor. Start with 0. Returns NULL after the last one
	asITypeInfo *			GetMeshShape( int index ) const;
							// Runs the Build function of a shape. Returns false after an error, which is in the console
	bool					BuildMeshShape( const idDeclBlock &shape, const idVec3 &size, const char *material, idMapMesh &mesh );
							// adds the fields of a decl class, or of the blocks with this path in it
	bool					GetBlockFields( asITypeInfo *type, const char *path, idFieldList &list );
	void					AttachEntity( idEntity *ent, const idScriptClass *scriptClass );
	void					DetachEntity( idEntity *ent );
							// sets the fields that refer to other entities, after a group of entities was spawned
	void					SetEntityFields( void );
							// ends the threads and starts again, for players that respawn. The variables keep their values
	void					ResetEntity( idEntity *ent );
	void					ThinkEntity( idEntity *ent );
							// lets the script class of the entity react to damage and change how much health it takes.
							// The entities can be NULL. Returns the amount to take
	int						TakeDamage( idEntity *ent, const idDeclDamage *damageDef, int amount, idEntity *inflictor, idEntity *attacker );
	bool					ProcessEvent( idEntity *ent, const idEventDef *ev, intptr_t *data );

							// functions that maps and GUIs call by name. These are functions of the script
							// class that the worldspawn has, or global ones. They run as a new thread
	bool					HasFunction( const char *name ) const;
							// the function runs with the other threads, or right now until it waits for something.
							// Returns false if there is no such function
	bool					StartFunction( const char *name, bool now = false );

							// functions without parameters of the script class of an entity
	bool					HasEntityFunction( const idEntity *ent, const char *name ) const;
	bool					StartEntityFunction( idEntity *ent, const char *name, bool now = false );
							// Functions of entity classes that are frame commands. Returns NULL if at least one class
							// has such a command and these are possible arguments for it, otherwise an error
	const char *			CheckFrameCommand( const char *name, const idStrList &args ) const;
	void					StartFrameCommand( idEntity *ent, const char *name, const idStrList &args );
							// adds a line of text for each command
	void					GetFrameCommands( idStrList &lines ) const;

							// for states of actors. The thread only runs when RunThread is called. Returns
							// the number of the thread, or 0 if there is no such function
	int						StartState( idEntity *ent, const char *name );

							// returns false if the thread has ended or still waits for something
	bool					RunThread( int threadNum );
	void					KillThread( int threadNum );
	int						CurrentThreadNum( void ) const;
	void					ObjectMoveDone( int threadNum, idEntity *ent );

							// functions that run when something happens to an entity
	void					SetSignal( idEntity *ent, signalNum_t signalnum, asIScriptFunction *function );
	void					ClearSignal( idEntity *ent, signalNum_t signalnum );
	void					ClearSignals( idEntity *ent );
	bool					HasSignal( const idEntity *ent, signalNum_t signalnum ) const;
	void					Signal( idEntity *ent, signalNum_t signalnum );

							// what an event of an entity returns to the caller
	static void				ReturnString( const char *text );
	static void				ReturnFloat( float value );
	static void				ReturnInt( int value );
	static void				ReturnVector( const idVec3 &vec );
	static void				ReturnEntity( const idEntity *ent );

							// for console commands of scripts
	void					CallCommand( asIScriptFunction *function, const idCmdArgs &args );

	static void				ReloadScripts_f( const idCmdArgs &args );
	static void				ScriptExec_f( const idCmdArgs &args );
	static void				ListScriptThreads_f( const idCmdArgs &args );
	static void				ListScriptClasses_f( const idCmdArgs &args );
	static void				WriteScriptApi_f( const idCmdArgs &args );

	// ---------------------- used by the script system itself -------------------

	asIScriptEngine *		GetEngine( void ) const { return engine; }
							// false if no scripts were compiled without errors yet
	bool					HasScripts( void ) const { return module != NULL; }
	idScriptConsole &		GetConsole( void ) { return console; }
	const idScriptFields &	GetFields( void ) const { return fields; }
	const idScriptNetwork &	GetNetwork( void ) const { return network; }
							// the numbers of classes are the same on all computers that have the same scripts
	int						GetClassNum( const idScriptClass *scriptClass ) const { return classes.FindIndex( const_cast<idScriptClass *>( scriptClass ) ); }
	const idScriptClass *	GetClassByNum( int num ) const { return ( num >= 0 && num < classes.Num() ) ? classes[ num ] : NULL; }
							// sets a field that holds another entity before the next frame
	void					AddEntityField( const idEntity *ent, const char *member );
	const idList<scriptMessage_t> &GetMessages( void ) const { return messages; }

	asIScriptContext *		AllocContext( void );
	void					FreeContext( asIScriptContext *context );
							// returns the state of the context, after reporting an error in the script
	int						Execute( asIScriptContext *context );

	asIScriptObject *		GetInstance( idEntity *ent );
	idEntity *				GetEntity( asIScriptObject *instance ) const;

	int						StartThread( asIScriptFunction *function, asIScriptObject *object, const char *name );
							// the function can be one that belongs to an object
	int						StartThread( asIScriptFunction *function );
	idScriptThread *		GetThread( int threadNum ) const;
							// returns NULL if the running function isn't a thread, so that it can't wait
	idScriptThread *		GetWaitingThread( void ) const;
	const idList<scriptSignal_t> &GetSignals( void ) const { return signals; }

private:
	typedef struct scriptFile_s {
		idStr				name;
		ID_TIME_T			timestamp;
	} scriptFile_t;

	asIScriptEngine *		engine;
	asIScriptModule *		module;
	int						moduleCount;		// makes the names of modules unique
	bool					compiling;
	idList<scriptFile_t>	files;
	idList<scriptMessage_t>	messages;
	idList<idScriptClass *>	classes;
	idStr					classSource;		// generated script classes

	idScriptConsole			console;

	idScriptFields			fields;
	idScriptFields			newFields;			// of the module that is being compiled
	idScriptNetwork			network;
	idScriptNetwork			newNetwork;
	idList<scriptEntityField_t> entityFields;	// fields that wait for other entities

	idList<asIScriptContext *> freeContexts;
	int						callDepth;
	int						lineCount;			// lines that were executed, to find infinite loops
	std::exception_ptr		engineException;	// passes engine errors through scripts

	idList<idScriptThread *> threads;
	idScriptThread *		currentThread;
	int						threadCount;
	idList<scriptSignal_t>	signals;
	unsigned int			nextFileCheck;		// real time
	int						numNativeDeclTypes;	// scripts registered the types after these

	void					FindFiles( idList<scriptFile_t> &list ) const;
	bool					FilesChanged( void ) const;
							// returns NULL if there are errors
	asIScriptModule *		CompileModule( void );
	bool					CheckDeclClasses( asIScriptModule *newModule ) const;
	void					SetModule( asIScriptModule *newModule );
							// returns false after an error
	bool					InitGlobalVars( asIScriptModule *scriptModule );
	bool					Compile( void );
							// makes the decl classes known to the decl manager, and loads their files
	void					RegisterDecls( void );
	declType_t				FindDeclType( const char *typeName ) const;
	void					FreeClasses( void );
	void					FindClasses( void );
	asIScriptFunction *		FindFunction( const char *name, asIScriptObject **object ) const;
	asIScriptObject *		CreateInstance( idEntity *ent, asITypeInfo *type );
	bool					CallFunction( asIScriptFunction *function, asIScriptObject *object );
							// calls Spawn and starts Main and ClientMain
	void					StartEntity( idEntity *ent );
	void					EndEntityThreads( idEntity *ent );
	void					FreeThreads( void );
	void					FreeSignals( void );
	void					ExecuteThread( idScriptThread *thread );
	void					ReportError( asIScriptContext *context, const char *text );

	static void				MessageCallback( const asSMessageInfo *msg, void *param );
	static void				LineCallback( asIScriptContext *context, void *param );
	static void				TranslateException( asIScriptContext *context, void *param );
};

// ScriptClasses.cpp

// name that scripts use for an event, returns false if they can't use it
bool						Script_GetEventName( const idEventDef *ev, idStr &name );
							// the function that a script class needs to have to replace an event
idStr						Script_GetEventDeclaration( const idEventDef *ev );
void						Script_RegisterEvents( asIScriptEngine *engine );
void						Script_GenerateClasses( idStr &source );

// ScriptApi.cpp

void						Script_RegisterApi( asIScriptEngine *engine );
void						Script_ShutdownApi( void );
void						Script_CheckResult( int result, const char *what );
							// returns NULL for id 0, and raises a script error if the entity was removed
idEntity *					Script_EntityForId( int id );
							// the entity that a method was called for, which can't be null
idEntity *					Script_NeedSelf( int id );
int							Script_IdForEntity( const idEntity *ent );
							// the function that was passed as a threadFunc_t
asIScriptFunction *			Script_NeedThreadFunction( asIScriptGeneric *gen, int parm );

#endif /* !__SCRIPTSYSTEM_H__ */
