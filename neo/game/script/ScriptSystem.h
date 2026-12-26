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

class asIScriptContext;
class asIScriptEngine;
class asIScriptFunction;
class asIScriptModule;
class asIScriptObject;
class asITypeInfo;
struct asSMessageInfo;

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

// receives what an event returns while it is in scope, see idThread::ReturnFloat etc.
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
							idScriptClass( asITypeInfo *type, const idTypeInfo *nativeType );
							~idScriptClass( void );

	const char *			GetName( void ) const;

	asITypeInfo *			type;
	const idTypeInfo *		nativeType;			// closest C++ class that it inherits from

							// NULL if the class doesn't have the function
	asIScriptFunction *		spawn;
	asIScriptFunction *		main;
	asIScriptFunction *		think;
	asIScriptFunction **	eventMap;			// functions that replace events, by event number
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
	void					AttachEntity( idEntity *ent, const idScriptClass *scriptClass );
	void					DetachEntity( idEntity *ent );
	void					ThinkEntity( idEntity *ent );
	bool					ProcessEvent( idEntity *ent, const idEventDef *ev, intptr_t *data );

							// functions that maps and GUIs call by name. These are functions of the script
							// class that the worldspawn has, or global ones. They run as a new thread
	bool					HasFunction( const char *name ) const;
	bool					StartFunction( const char *name );

							// functions without parameters of the script class of an entity
	bool					StartEntityFunction( idEntity *ent, const char *name );

	int						CurrentThreadNum( void ) const;
	void					ObjectMoveDone( int threadNum, idEntity *ent );

							// for console commands of scripts
	void					CallCommand( asIScriptFunction *function, const idCmdArgs &args );

	static void				ReloadScripts_f( const idCmdArgs &args );
	static void				ScriptExec_f( const idCmdArgs &args );
	static void				ListScriptThreads_f( const idCmdArgs &args );
	static void				ListScriptClasses_f( const idCmdArgs &args );
	static void				WriteScriptApi_f( const idCmdArgs &args );

	// ---------------------- used by the script system itself -------------------

	asIScriptEngine *		GetEngine( void ) const { return engine; }
	idScriptConsole &		GetConsole( void ) { return console; }
	const idList<scriptMessage_t> &GetMessages( void ) const { return messages; }

	asIScriptContext *		AllocContext( void );
	void					FreeContext( asIScriptContext *context );
							// returns the state of the context, after reporting an error in the script
	int						Execute( asIScriptContext *context );

	asIScriptObject *		GetInstance( idEntity *ent );
	idEntity *				GetEntity( asIScriptObject *instance ) const;

	int						StartThread( asIScriptFunction *function, asIScriptObject *object, const char *name );
	idScriptThread *		GetThread( int threadNum ) const;
							// returns NULL if the running function isn't a thread, so that it can't wait
	idScriptThread *		GetWaitingThread( void ) const;
	void					KillThread( int threadNum );

private:
	typedef struct scriptFile_s {
		idStr				name;
		ID_TIME_T			timestamp;
	} scriptFile_t;

	asIScriptEngine *		engine;
	asIScriptModule *		module;
	int						moduleCount;		// makes the names of modules unique
	idList<scriptFile_t>	files;
	idList<scriptMessage_t>	messages;
	idList<idScriptClass *>	classes;
	idStr					classSource;		// generated script classes

	idScriptConsole			console;

	idList<asIScriptContext *> freeContexts;
	int						callDepth;
	int						lineCount;			// lines that were executed, to find infinite loops
	std::exception_ptr		engineException;	// passes engine errors through scripts

	idList<idScriptThread *> threads;
	idScriptThread *		currentThread;
	int						threadCount;
	unsigned int			nextFileCheck;		// real time

	void					FindFiles( idList<scriptFile_t> &list ) const;
	bool					FilesChanged( void ) const;
							// returns NULL if there are errors
	asIScriptModule *		CompileModule( void );
	void					SetModule( asIScriptModule *newModule );
							// returns false after an error
	bool					InitGlobalVars( asIScriptModule *scriptModule );
	bool					Compile( void );
	void					FreeClasses( void );
	void					FindClasses( void );
	asIScriptFunction *		FindFunction( const char *name, asIScriptObject **object ) const;
	asIScriptObject *		CreateInstance( idEntity *ent, asITypeInfo *type );
	bool					CallFunction( asIScriptFunction *function, asIScriptObject *object );
	void					FreeThreads( void );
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
bool						Script_EventReturnsBool( const idEventDef *ev );
void						Script_RegisterEvents( asIScriptEngine *engine );
void						Script_GenerateClasses( idStr &source );

// ScriptApi.cpp

void						Script_RegisterApi( asIScriptEngine *engine );
void						Script_ShutdownApi( void );
void						Script_CheckResult( int result, const char *what );
							// returns NULL for id 0, and raises a script error if the entity was removed
idEntity *					Script_EntityForId( int id );
int							Script_IdForEntity( const idEntity *ent );

#endif /* !__SCRIPTSYSTEM_H__ */
