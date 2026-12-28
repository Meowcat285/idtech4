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

#include "idlib/Timer.h"
#include "framework/FileSystem.h"

#include "gamesys/SysCvar.h"
#include "DeclDamage.h"
#include "Entity.h"
#include "Player.h"
#include "anim/Anim_Testmodel.h"
#include "WorldSpawn.h"
#include "Game_local.h"
#include "script/ScriptState.h"
#include "script/ScriptSystem.h"
#include "DeclDamage.h"
#include "script/ScriptDecl.h"
#include "script/ScriptThread.h"
#include "script/ScriptTypes.h"

// a function that runs longer than this without waiting is stuck in a loop
static const int MAX_SCRIPT_LINES	= 10000000;
// script functions that call each other
static const int MAX_SCRIPT_CALLS	= 1000;
// milliseconds between looking for changed scripts
static const int FILE_CHECK_TIME	= 500;
// functions to show for an error
static const int MAX_REPORTED_CALLS	= 16;
// scripts and C++ functions that call each other
static const int MAX_SCRIPT_DEPTH	= 64;

static const char *SCRIPT_CLASSES_NAME	= "generated classes";
static const char *SCRIPT_ENGINE_FILE	= "script/EngineClasses.as";

/*
================
IsEngineSection

True for the parts of the script classes that belong to the engine
================
*/
static bool IsEngineSection( const char *section ) {
	return idStr::Cmp( section, SCRIPT_CLASSES_NAME ) == 0 || idStr::Icmp( section, SCRIPT_ENGINE_FILE ) == 0;
}

/*
===============================================================================

	idScriptEventReturn

===============================================================================
*/

idScriptEventReturn *idScriptEventReturn::current = NULL;

/*
================
idScriptEventReturn::idScriptEventReturn
================
*/
idScriptEventReturn::idScriptEventReturn( void ) {
	floatValue = 0.0f;
	intValue = 0;
	vectorValue.Zero();
	entityValue = 0;
	previous = current;
	current = this;
}

/*
================
idScriptEventReturn::~idScriptEventReturn
================
*/
idScriptEventReturn::~idScriptEventReturn( void ) {
	current = previous;
}

/*
===============================================================================

	idScriptClass

===============================================================================
*/

/*
================
FindOwnFunction

Finds a function that a script class or one of its script base classes has, but ignores the ones
of the generated classes
================
*/
static asIScriptFunction *FindOwnFunction( const asITypeInfo *type, const char *decl ) {
	asIScriptFunction *function = type->GetMethodByDecl( decl, false );
	if ( function && !idClass::GetClass( function->GetObjectType()->GetName() ) ) {
		return function;
	}
	return NULL;
}

/*
================
idScriptClass::idScriptClass
================
*/
idScriptClass::idScriptClass( asITypeInfo *type, const idTypeInfo *nativeType, const idScriptNetwork &network ) {
	int		i;
	idStr	name;

	this->type = type;
	this->nativeType = nativeType;
	spawn = FindOwnFunction( type, "void Spawn()" );
	main = FindOwnFunction( type, "void Main()" );
	think = FindOwnFunction( type, "void Think()" );
	takeDamage = FindOwnFunction( type, "int TakeDamage( idDeclDamage@, int, idEntity@, idEntity@ )" );
	clientMain = FindOwnFunction( type, "void ClientMain()" );
	clientThink = FindOwnFunction( type, "void ClientThink()" );

	network.GetVariables( type, variables );
	networked = ( variables.Num() > 0 || network.HasFunctions( type ) );

	const int numEvents = idEventDef::NumEventCommands();
	eventMap = new asIScriptFunction *[ numEvents ];
	for( i = 0; i < numEvents; i++ ) {
		const idEventDef *ev = idEventDef::GetEventCommand( i );
		eventMap[ i ] = NULL;
		if ( Script_GetEventName( ev, name ) && type->GetMethodByName( name ) ) {
			eventMap[ i ] = FindOwnFunction( type, Script_GetEventDeclaration( ev ) );
		}
	}
}

/*
================
idScriptClass::~idScriptClass
================
*/
idScriptClass::~idScriptClass( void ) {
	delete[] eventMap;
}

/*
================
idScriptClass::GetBaseName
================
*/
const char *idScriptClass::GetBaseName( void ) const {
	return type->GetBaseType()->GetName();
}

/*
================
idScriptClass::GetName
================
*/
const char *idScriptClass::GetName( void ) const {
	return type->GetName();
}

/*
===============================================================================

	idScriptSystem

===============================================================================
*/

/*
================
idScriptSystem::idScriptSystem
================
*/
idScriptSystem::idScriptSystem( void ) {
	compiling = false;
	engine = NULL;
	module = NULL;
	moduleCount = 0;
	callDepth = 0;
	lineCount = 0;
	currentThread = NULL;
	threadCount = 0;
	nextFileCheck = 0;
	numNativeDeclTypes = 0;
}

/*
================
idScriptSystem::Init
================
*/
void idScriptSystem::Init( void ) {
	engine = asCreateScriptEngine();
	if ( !engine ) {
		gameLocal.Error( "Could not start AngelScript" );
	}

	engine->SetMessageCallback( asFUNCTION( MessageCallback ), this, asCALL_CDECL );
	engine->SetEngineProperty( asEP_MAX_CALL_STACK_SIZE, MAX_SCRIPT_CALLS );
	// InitGlobalVars() does it
	engine->SetEngineProperty( asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false );
	engine->SetTranslateAppExceptionCallback( asFUNCTION( TranslateException ), this, asCALL_CDECL );

	Script_RegisterApi( engine );
	Script_RegisterEvents( engine );
	Script_GenerateClasses( classSource );

	numNativeDeclTypes = declManager->GetNumDeclTypes();

	Compile();
}

/*
================
idScriptSystem::Shutdown
================
*/
void idScriptSystem::Shutdown( void ) {
	int i;

	if ( !engine ) {
		return;
	}

	FreeThreads();
	FreeSignals();
	FreeClasses();
	idDeclScript::ReleaseInstances();
	console.Shutdown();
	if ( module ) {
		module->Discard();
		module = NULL;
	}
	for( i = 0; i < freeContexts.Num(); i++ ) {
		freeContexts[ i ]->Release();
	}
	freeContexts.Clear();

	engine->ShutDownAndRelease();
	engine = NULL;
	Script_ShutdownApi();

	files.Clear();
	messages.Clear();
	classSource.Clear();
}

/*
================
idScriptSystem::FindFiles
================
*/
void idScriptSystem::FindFiles( idList<scriptFile_t> &list ) const {
	static const char *folders[] = { "script", "maps" };
	int i, j;

	list.Clear();
	for( i = 0; i < 2; i++ ) {
		idFileList *fileList = fileSystem->ListFilesTree( folders[ i ], ".as", true );
		for( j = 0; j < fileList->GetNumFiles(); j++ ) {
			scriptFile_t file;
			file.name = fileList->GetFile( j );
			file.timestamp = FILE_NOT_FOUND_TIMESTAMP;
			if ( fileSystem->ReadFile( file.name, NULL, &file.timestamp ) >= 0 ) {
				list.Append( file );
			}
		}
		fileSystem->FreeFileList( fileList );
	}
}

/*
================
idScriptSystem::FilesChanged
================
*/
bool idScriptSystem::FilesChanged( void ) const {
	int						i;
	idList<scriptFile_t>	newFiles;

	FindFiles( newFiles );
	if ( newFiles.Num() != files.Num() ) {
		return true;
	}
	for( i = 0; i < files.Num(); i++ ) {
		if ( files[ i ].name != newFiles[ i ].name || files[ i ].timestamp != newFiles[ i ].timestamp ) {
			return true;
		}
	}
	return false;
}

/*
================
idScriptSystem::CheckDeclClasses

All decls of a type that the engine has are objects of the same class, so only one can add fields
================
*/
bool idScriptSystem::CheckDeclClasses( asIScriptModule *newModule ) const {
	const asITypeInfo *	found = NULL;
	asUINT				i;

	for( i = 0; i < newModule->GetObjectTypeCount(); i++ ) {
		const asITypeInfo *type = newModule->GetObjectTypeByIndex( i );
		if ( ( type->GetFlags() & asOBJ_ABSTRACT ) || idStr::Cmp( Fields_DeclTypeName( type ), "damage" ) != 0 ) {
			continue;
		}
		if ( !found || type->DerivesFrom( found ) ) {
			found = type;
		} else if ( !found->DerivesFrom( type ) ) {
			engine->WriteMessage( "decl types", 0, 0, asMSGTYPE_ERROR, va( "the classes '%s' and '%s' both add fields to damage decls, so one has to inherit from the other", found->GetName(), type->GetName() ) );
			return false;
		}
	}
	return true;
}

/*
================
idScriptSystem::CompileModule
================
*/
asIScriptModule *idScriptSystem::CompileModule( void ) {
	int			i;
	void *		buffer;
	idTimer		timer;
	bool		ok = true;

	timer.Start();
	messages.Clear();
	newFields.Clear();
	newNetwork.Clear();
	FindFiles( files );

	asIScriptModule *newModule = engine->GetModule( va( "game%d", moduleCount++ ), asGM_ALWAYS_CREATE );
	newModule->AddScriptSection( SCRIPT_CLASSES_NAME, classSource, classSource.Length() );
	for( i = 0; i < files.Num(); i++ ) {
		const int length = fileSystem->ReadFile( files[ i ].name, &buffer );
		if ( length < 0 ) {
			continue;
		}
		idStr text = static_cast<const char *>( buffer );
		if ( !newFields.ReadFile( engine, files[ i ].name, text, newNetwork ) ) {
			ok = false;
		}
		newModule->AddScriptSection( files[ i ].name, text, text.Length() );
		fileSystem->FreeFile( buffer );
	}

	compiling = true;
	ok = ( ok && newModule->Build() >= 0 && CheckDeclClasses( newModule ) && newFields.FindTypes( newModule ) && newNetwork.FindTypes( newModule ) && InitGlobalVars( newModule ) );
	compiling = false;
	timer.Stop();
	if ( !ok ) {
		newModule->Discard();
		common->Warning( "The scripts have errors%s", module ? ", still using the last version that worked" : "" );
		return NULL;
	}

	gameLocal.Printf( "%d script files compiled in %u ms\n", files.Num(), timer.Milliseconds() );
	return newModule;
}

/*
================
idScriptSystem::InitGlobalVars
================
*/
bool idScriptSystem::InitGlobalVars( asIScriptModule *scriptModule ) {
	lineCount = 0;
	asIScriptContext *context = AllocContext();
	console.BeginDeclarations();
	const bool ok = ( scriptModule->ResetGlobalVars( context ) >= 0 );
	console.EndDeclarations( ok );
	FreeContext( context );
	return ok;
}

/*
================
idScriptSystem::SetModule
================
*/
void idScriptSystem::SetModule( asIScriptModule *newModule ) {
	FreeClasses();
	idDeclScript::ReleaseInstances();
	if ( module ) {
		module->Discard();
	}
	module = newModule;
	fields = newFields;
	network = newNetwork;
	FindClasses();
	RegisterDecls();
}

/*
================
idScriptSystem::Compile

Keeps the old scripts if the new ones have errors
================
*/
bool idScriptSystem::Compile( void ) {
	asIScriptModule *newModule = CompileModule();
	if ( newModule ) {
		SetModule( newModule );
	}
	return newModule != NULL;
}

/*
================
idScriptSystem::FreeClasses
================
*/
void idScriptSystem::FreeClasses( void ) {
	classes.DeleteContents( true );
}

/*
================
idScriptSystem::FindClasses
================
*/
void idScriptSystem::FindClasses( void ) {
	asUINT		i;
	idTypeInfo *nativeType;

	for( i = 0; i < module->GetObjectTypeCount(); i++ ) {
		asITypeInfo *type = module->GetObjectTypeByIndex( i );
		if ( idClass::GetClass( type->GetName() ) || ( type->GetFlags() & asOBJ_ABSTRACT ) ) {
			continue;
		}
		nativeType = NULL;
		for( const asITypeInfo *base = type->GetBaseType(); base && !nativeType; base = base->GetBaseType() ) {
			nativeType = idClass::GetClass( base->GetName() );
		}
		if ( nativeType ) {
			classes.Append( new idScriptClass( type, nativeType, network ) );
		}
	}
}

/*
================
idScriptSystem::RegisterDecls
================
*/
void idScriptSystem::RegisterDecls( void ) {
	asUINT i;

	const asITypeInfo *baseType = module->GetTypeInfoByName( "idDecl" );
	for( i = 0; i < module->GetObjectTypeCount(); i++ ) {
		const asITypeInfo *type = module->GetObjectTypeByIndex( i );
		if ( type == baseType || !type->DerivesFrom( baseType ) || ( type->GetFlags() & asOBJ_ABSTRACT ) ) {
			continue;
		}
		if ( idStr::Cmp( Fields_DeclTypeName( type ), type->GetName() ) != 0 ) {
			// it only adds fields to a type of the engine
			continue;
		}

		const declType_t declType = declManager->GetDeclTypeFromName( type->GetName() );
		if ( declType < numNativeDeclTypes ) {
			gameLocal.Warning( "script class '%s' can't be a decl type, because the engine has one with this name", type->GetName() );
		} else if ( declType == DECL_MAX_TYPES ) {
			// types stay when their class is removed, so it can come back
			declManager->RegisterDeclType( type->GetName(), idDeclAllocator<idDeclScript> );
		}
	}

	declManager->LoadNewTypes( true );
}

/*
================
idScriptSystem::FindDeclClass

If scripts add fields to a type of the engine, this is their class and not the one of the engine
================
*/
asITypeInfo *idScriptSystem::FindDeclClass( const char *declType ) const {
	asITypeInfo *	found = NULL;
	asUINT			i;

	if ( !module ) {
		return NULL;
	}
	const asITypeInfo *baseType = module->GetTypeInfoByName( "idDecl" );
	for( i = 0; i < module->GetObjectTypeCount(); i++ ) {
		asITypeInfo *type = module->GetObjectTypeByIndex( i );
		if ( type != baseType && type->DerivesFrom( baseType ) && !( type->GetFlags() & asOBJ_ABSTRACT ) && idStr::Icmp( Fields_DeclTypeName( type ), declType ) == 0
				&& ( !found || type->DerivesFrom( found ) ) ) {
			found = type;
		}
	}
	return found;
}

/*
================
idScriptSystem::GetDeclDescription
================
*/
const char *idScriptSystem::GetDeclDescription( const char *declType ) const {
	const asITypeInfo *type = FindDeclClass( declType );

	// a class can also only add fields to a type of the engine
	return ( type && idStr::Icmp( type->GetName(), declType ) == 0 ) ? fields.GetDeclDescription( type->GetName() ) : NULL;
}

/*
================
idScriptSystem::FindDeclType
================
*/
declType_t idScriptSystem::FindDeclType( const char *typeName ) const {
	const declType_t type = declManager->GetDeclTypeFromName( typeName );

	if ( compiling ) {
		ThrowError( "global variables can't get decls when they are created, because the decls are loaded later" );
		return DECL_MAX_TYPES;
	}
	if ( type == DECL_MAX_TYPES || ( type < numNativeDeclTypes && type != idDeclDamage::DeclType() ) || !FindDeclClass( typeName ) ) {
		ThrowError( va( "there is no script class '%s' that is a decl type", typeName ) );
		return DECL_MAX_TYPES;
	}
	return type;
}

/*
================
idScriptSystem::FindDecl
================
*/
asIScriptObject *idScriptSystem::FindDecl( const char *typeName, const char *name ) {
	const declType_t type = FindDeclType( typeName );
	if ( type == DECL_MAX_TYPES || !name[ 0 ] ) {
		return NULL;
	}

	const idDecl *decl = declManager->FindType( type, name, false );
	// a decl that was removed from its file is still known, but has no text
	return ( decl && !decl->IsImplicit() ) ? static_cast<const idDeclScript *>( decl )->GetInstance() : NULL;
}

/*
================
idScriptSystem::GetNumDecls
================
*/
int idScriptSystem::GetNumDecls( const char *typeName ) {
	const declType_t type = FindDeclType( typeName );

	return ( type != DECL_MAX_TYPES ) ? declManager->GetNumDecls( type ) : 0;
}

/*
================
idScriptSystem::GetDecl
================
*/
asIScriptObject *idScriptSystem::GetDecl( const char *typeName, int index ) {
	const declType_t type = FindDeclType( typeName );
	if ( type == DECL_MAX_TYPES ) {
		return NULL;
	}
	if ( index < 0 || index >= declManager->GetNumDecls( type ) ) {
		ThrowError( va( "there is no %s with the number %d", typeName, index ) );
		return NULL;
	}

	const idDecl *decl = declManager->DeclByIndex( type, index );
	return decl->IsImplicit() ? NULL : static_cast<const idDeclScript *>( decl )->GetInstance();
}

/*
================
idScriptSystem::GetBlockFields
================
*/
bool idScriptSystem::GetBlockFields( asITypeInfo *type, const char *path, idFieldList &list ) {
	const asITypeInfo *blockType = fields.FindBlockClass( type, path );
	if ( !blockType ) {
		return false;
	}

	// only shows which values the constructor sets
	asIScriptObject *instance = static_cast<asIScriptObject *>( engine->CreateScriptObject( blockType ) );
	for( ; blockType; blockType = blockType->GetBaseType() ) {
		fields.GetFields( blockType, instance, list );
	}
	if ( instance ) {
		instance->Release();
	}
	return true;
}

/*
================
idScriptSystem::MapStart
================
*/
void idScriptSystem::MapStart( void ) {
	if ( ( module && !FilesChanged() ) || !Compile() ) {
		// a new module starts with new variables, but a map that is played again needs a reset
		if ( module ) {
			InitGlobalVars( module );
		}
	}
	nextFileCheck = 0;
}

/*
================
idScriptSystem::MapShutdown
================
*/
void idScriptSystem::MapShutdown( void ) {
	if ( !engine ) {
		return;
	}
	FreeThreads();
	FreeSignals();
	entityFields.Clear();
	engine->GarbageCollect();
}

/*
================
idScriptSystem::RunFrame
================
*/
void idScriptSystem::RunFrame( void ) {
	int i;

	SetEntityFields();

	// the other computers would still have the old scripts
	if ( g_reloadScripts.GetBool() && !gameLocal.isMultiplayer && sys->GetMilliseconds() >= nextFileCheck ) {
		nextFileCheck = sys->GetMilliseconds() + FILE_CHECK_TIME;
		if ( FilesChanged() ) {
			Reload();
		}
	}

	// threads that are started by another thread are added to the end, so they run in this frame too
	for( i = 0; i < threads.Num(); i++ ) {
		if ( !threads[ i ]->IsManual() && threads[ i ]->IsReady() ) {
			ExecuteThread( threads[ i ] );
		}
	}

	for( i = threads.Num() - 1; i >= 0; i-- ) {
		if ( threads[ i ]->IsDying() ) {
			delete threads[ i ];
			threads.RemoveIndex( i );
		}
	}

	engine->GarbageCollect( asGC_ONE_STEP );
}

/*
================
idScriptSystem::Reload
================
*/
bool idScriptSystem::Reload( void ) {
	int					i;
	idScriptStateBuffer	state;

	asIScriptModule *newModule = CompileModule();
	if ( !newModule ) {
		return false;
	}

	if ( module ) {
		idScriptStateWriter( module, &state ).Write( threads, signals );
		FreeThreads();
		FreeSignals();
		for( i = 0; i < MAX_GENTITIES; i++ ) {
			idEntity *ent = gameLocal.entities[ i ];
			if ( ent && ent->scriptInstance ) {
				ent->scriptInstance->Release();
				ent->scriptInstance = NULL;
				ent->scriptClass = NULL;
			}
		}
		engine->GarbageCollect();
	}

	const bool restore = ( module != NULL );
	SetModule( newModule );
	if ( restore ) {
		idScriptStateReader( module, &state ).Read( threads, signals, true );
	}
	return true;
}

/*
================
idScriptSystem::Save
================
*/
void idScriptSystem::Save( idSaveGame *savefile ) const {
	idScriptStateBuffer state;

	savefile->WriteInt( threadCount );
	if ( module ) {
		idScriptStateWriter( module, &state ).Write( threads, signals );
	}
	savefile->WriteInt( state.Length() );
	savefile->Write( state.Ptr(), state.Length() );
}

/*
================
idScriptSystem::Restore
================
*/
void idScriptSystem::Restore( idRestoreGame *savefile ) {
	int					length;
	idScriptStateBuffer	state;

	savefile->ReadInt( threadCount );
	savefile->ReadInt( length );
	if ( length <= 0 ) {
		return;
	}
	savefile->Read( state.SetLength( length ), length );
	if ( module ) {
		idScriptStateReader( module, &state ).Read( threads, signals, false );
	}
}

/*
================
idScriptSystem::ThrowError
================
*/
void idScriptSystem::ThrowError( const char *text ) const {
	if ( asGetActiveContext() ) {
		throw idScriptException( text );
	}
}

/*
================
idScriptSystem::MessageCallback
================
*/
void idScriptSystem::MessageCallback( const asSMessageInfo *msg, void *param ) {
	idScriptSystem *self = static_cast<idScriptSystem *>( param );
	scriptMessage_t message;

	if ( msg->type == asMSGTYPE_INFORMATION ) {
		// says which function the next messages are about
		common->Printf( "%s(%d): %s\n", msg->section, msg->row, msg->message );
		return;
	}

	message.fileName = msg->section;
	message.line = msg->row;
	message.column = msg->col;
	message.warning = ( msg->type == asMSGTYPE_WARNING );
	message.text = msg->message;
	self->messages.Append( message );

	common->Printf( "%s%s(%d,%d): %s: %s\n", message.warning ? S_COLOR_YELLOW : S_COLOR_RED,
						msg->section, msg->row, msg->col, message.warning ? "warning" : "error", msg->message );
}

/*
================
idScriptSystem::LineCallback
================
*/
void idScriptSystem::LineCallback( asIScriptContext *context, void *param ) {
	idScriptSystem *self = static_cast<idScriptSystem *>( param );

	if ( ++self->lineCount > MAX_SCRIPT_LINES ) {
		// SetException() only works while the script calls a C++ function
		self->lineCount = 0;
		self->ReportError( context, "runs for too long without waiting, probably an infinite loop" );
		context->Abort();
	}
}

/*
================
idScriptSystem::TranslateException

Called in the catch block when a C++ function that a script called throws an exception
================
*/
void idScriptSystem::TranslateException( asIScriptContext *context, void *param ) {
	idScriptSystem *self = static_cast<idScriptSystem *>( param );

	try {
		throw;
	} catch( idScriptException &exception ) {
		context->SetException( exception.text );
	} catch( ... ) {
		// The engine is stopping the game. This continues in Execute(), after the script has ended
		self->engineException = std::current_exception();
		context->SetException( "engine error", false );
	}
}

/*
================
idScriptSystem::ReportError

Reports an error at the line that the context runs
================
*/
void idScriptSystem::ReportError( asIScriptContext *context, const char *text ) {
	scriptMessage_t	message;
	const char *	section;
	asUINT			i;

	message.line = context->GetLineNumber( 0, &message.column, &section );
	message.fileName = section ? section : "";
	message.warning = false;
	message.text = text;

	// errors in the generated classes belong to the script that called them
	for( i = 0; i < context->GetCallstackSize() && IsEngineSection( message.fileName ); i++ ) {
		message.line = context->GetLineNumber( i, &message.column, &section );
		message.fileName = section ? section : "";
	}
	messages.Append( message );

	common->Printf( S_COLOR_RED "%s(%d,%d): script error: %s\n", message.fileName.c_str(), message.line, message.column, message.text.c_str() );
	for( i = 0; i < context->GetCallstackSize(); i++ ) {
		if ( i >= (asUINT)MAX_REPORTED_CALLS ) {
			common->Printf( "    ... and %d more\n", (int)( context->GetCallstackSize() - i ) );
			break;
		}
		const int line = context->GetLineNumber( i, NULL, &section );
		if ( section && !IsEngineSection( section ) ) {
			common->Printf( "    %s(%d): %s\n", section, line, context->GetFunction( i )->GetDeclaration( true, true ) );
		}
	}
}

/*
================
idScriptSystem::AllocContext
================
*/
asIScriptContext *idScriptSystem::AllocContext( void ) {
	asIScriptContext *context;

	if ( freeContexts.Num() ) {
		context = freeContexts[ freeContexts.Num() - 1 ];
		freeContexts.RemoveIndex( freeContexts.Num() - 1 );
		return context;
	}

	context = engine->CreateContext();
	context->SetLineCallback( asFUNCTION( LineCallback ), this, asCALL_CDECL );
	return context;
}

/*
================
idScriptSystem::FreeContext
================
*/
void idScriptSystem::FreeContext( asIScriptContext *context ) {
	context->Unprepare();
	freeContexts.Append( context );
}

/*
================
idScriptSystem::Execute
================
*/
int idScriptSystem::Execute( asIScriptContext *context ) {
	int result;

	if ( callDepth >= MAX_SCRIPT_DEPTH ) {
		ThrowError( "scripts and events call each other endlessly" );
	}

	if ( callDepth == 0 ) {
		lineCount = 0;
	}
	callDepth++;
	result = context->Execute();
	callDepth--;

	if ( engineException ) {
		std::exception_ptr exception = engineException;
		engineException = nullptr;
		std::rethrow_exception( exception );
	}

	if ( result == asEXECUTION_EXCEPTION ) {
		ReportError( context, context->GetExceptionString() );
	}
	return result;
}

/*
================
idScriptCall::idScriptCall
================
*/
idScriptCall::idScriptCall( asIScriptFunction *function, asIScriptObject *object ) {
	this->object = object;
	if ( object ) {
		// the entity could be removed while the function runs
		object->AddRef();
	}
	context = gameLocal.scriptSystem.AllocContext();
	context->Prepare( function );
	if ( object ) {
		context->SetObject( object );
	}
}

/*
================
idScriptCall::~idScriptCall
================
*/
idScriptCall::~idScriptCall( void ) {
	gameLocal.scriptSystem.FreeContext( context );
	if ( object ) {
		object->Release();
	}
}

/*
================
idScriptSystem::CallFunction

Calls a function without parameters that can't wait. Returns false if it had an error
================
*/
bool idScriptSystem::CallFunction( asIScriptFunction *function, asIScriptObject *object ) {
	idScriptCall call( function, object );
	return Execute( call.context ) == asEXECUTION_FINISHED;
}

/*
================
idScriptSystem::CallCommand
================
*/
void idScriptSystem::CallCommand( asIScriptFunction *function, const idCmdArgs &args ) {
	idScriptCall call( function, NULL );
	call.context->SetArgAddress( 0, const_cast<idCmdArgs *>( &args ) );
	Execute( call.context );
}

/*
================
idScriptSystem::FindClass
================
*/
const idScriptClass *idScriptSystem::FindClass( const char *name ) const {
	int i;

	for( i = 0; i < classes.Num(); i++ ) {
		if ( idStr::Cmp( classes[ i ]->GetName(), name ) == 0 ) {
			return classes[ i ];
		}
	}
	return NULL;
}

/*
================
idScriptSystem::CreateInstance
================
*/
asIScriptObject *idScriptSystem::CreateInstance( idEntity *ent, asITypeInfo *type ) {
	asIScriptFunction *factory = type->GetFactoryByDecl( va( "%s@ %s()", type->GetName(), type->GetName() ) );
	if ( !factory ) {
		common->Warning( "Script class '%s' needs a constructor without parameters", type->GetName() );
		return NULL;
	}

	idScriptCall call( factory, NULL );
	if ( Execute( call.context ) != asEXECUTION_FINISHED ) {
		return NULL;
	}

	asIScriptObject *instance = *static_cast<asIScriptObject **>( call.context->GetAddressOfReturnValue() );
	instance->AddRef();
	*static_cast<int *>( instance->GetAddressOfProperty( 0 ) ) = gameLocal.GetSpawnId( ent );
	return instance;
}

/*
================
idScriptSystem::GetInstance

Entities without a script class get an object of the generated class
================
*/
asIScriptObject *idScriptSystem::GetInstance( idEntity *ent ) {
	const idTypeInfo *type;

	if ( !ent->scriptInstance && module ) {
		for( type = ent->GetType(); type; type = type->super ) {
			asITypeInfo *scriptType = module->GetTypeInfoByName( type->classname );
			if ( scriptType ) {
				ent->scriptInstance = CreateInstance( ent, scriptType );
				break;
			}
		}
	}
	return ent->scriptInstance;
}

/*
================
idScriptSystem::GetEntity

Returns NULL if the object isn't an entity or if the entity was removed
================
*/
idEntity *idScriptSystem::GetEntity( asIScriptObject *instance ) const {
	if ( !module || !instance->GetObjectType()->DerivesFrom( module->GetTypeInfoByName( "idEntity" ) ) ) {
		return NULL;
	}

	const int id = *static_cast<int *>( instance->GetAddressOfProperty( 0 ) );
	idEntity *ent = gameLocal.entities[ id & ( MAX_GENTITIES - 1 ) ];
	return ( id && ent && gameLocal.GetSpawnId( ent ) == id ) ? ent : NULL;
}

/*
================
idScriptSystem::SetEntityFields

Sets the fields that hold other entities, which can spawn after the entity that has the field
================
*/
void idScriptSystem::SetEntityFields( void ) {
	int i;

	// creating the script objects of the other entities doesn't spawn anything
	for( i = 0; i < entityFields.Num(); i++ ) {
		// it could be gone already
		idEntity *ent = gameLocal.entities[ entityFields[ i ].entityId & ( MAX_GENTITIES - 1 ) ];
		if ( ent && ent->scriptInstance && gameLocal.GetSpawnId( ent ) == entityFields[ i ].entityId ) {
			if ( entityFields[ i ].member.Length() ) {
				fields.SetValue( ent->scriptInstance, entityFields[ i ].member, ent->spawnArgs, true );
			} else {
				fields.SetValues( ent->scriptInstance, ent->spawnArgs, true );
			}
		}
	}
	entityFields.Clear();
}

/*
================
idScriptSystem::AddEntityField
================
*/
void idScriptSystem::AddEntityField( const idEntity *ent, const char *member ) {
	scriptEntityField_t &field = entityFields.Alloc();
	field.entityId = gameLocal.GetSpawnId( ent );
	field.member = member;
}

/*
================
idScriptSystem::GetClassFields
================
*/
const idTypeInfo *idScriptSystem::GetClassFields( const char *name, idFieldList &list ) {
	const idScriptClass *scriptClass = FindClass( name );
	if ( !scriptClass ) {
		return NULL;
	}

	// this object doesn't belong to an entity, and only shows which values its constructor sets
	asIScriptObject *instance = static_cast<asIScriptObject *>( engine->CreateScriptObject( scriptClass->type ) );
	for( const asITypeInfo *type = scriptClass->type; type; type = type->GetBaseType() ) {
		fields.GetFields( type, instance, list );
	}
	if ( instance ) {
		instance->Release();
	}
	return scriptClass->nativeType;
}

/*
================
idScriptSystem::AttachEntity

Gives an entity that was just spawned the script class from its spawnclass
================
*/
void idScriptSystem::AttachEntity( idEntity *ent, const idScriptClass *scriptClass ) {
	assert( !ent->scriptClass );

	// an event could have created an object of the C++ class while the entity spawned
	if ( ent->scriptInstance ) {
		ent->scriptInstance->Release();
	}
	ent->scriptInstance = CreateInstance( ent, scriptClass->type );
	if ( !ent->scriptInstance ) {
		return;
	}
	ent->scriptClass = scriptClass;
	if ( scriptClass->networked ) {
		// otherwise the clients wouldn't know about it
		ent->fl.networkSync = true;
	}

	if ( fields.SetValues( ent->scriptInstance, ent->spawnArgs, false ) ) {
		AddEntityField( ent, "" );
		if ( gameLocal.GameState() == GAMESTATE_ACTIVE ) {
			SetEntityFields();
		}
	}

	StartEntity( ent );
}

/*
================
idScriptSystem::StartEntity
================
*/
void idScriptSystem::StartEntity( idEntity *ent ) {
	const idScriptClass *scriptClass = ent->scriptClass;

	if ( scriptClass->spawn ) {
		CallFunction( scriptClass->spawn, ent->scriptInstance );
	}
	// the server runs the game, and the clients only show it
	if ( scriptClass->main && !gameLocal.isClient ) {
		StartThread( scriptClass->main, ent->scriptInstance, ent->GetName() );
	}
	if ( scriptClass->clientMain && gameLocal.IsShownHere() ) {
		StartThread( scriptClass->clientMain, ent->scriptInstance, va( "%s ClientMain", ent->GetName() ) );
	}
	if ( scriptClass->think || scriptClass->clientThink ) {
		ent->BecomeActive( TH_SCRIPT );
	}
}

/*
================
idScriptSystem::EndEntityThreads
================
*/
void idScriptSystem::EndEntityThreads( idEntity *ent ) {
	int i;

	const int id = *static_cast<int *>( ent->scriptInstance->GetAddressOfProperty( 0 ) );
	for( i = 0; i < threads.Num(); i++ ) {
		if ( threads[ i ]->GetOwnerId() == id ) {
			threads[ i ]->End();
		}
	}
}

/*
================
idScriptSystem::DetachEntity
================
*/
void idScriptSystem::DetachEntity( idEntity *ent ) {
	if ( !ent->scriptInstance ) {
		return;
	}

	EndEntityThreads( ent );
	ent->scriptClass = NULL;
	ent->scriptInstance->Release();
	ent->scriptInstance = NULL;
}

/*
================
idScriptSystem::ResetEntity
================
*/
void idScriptSystem::ResetEntity( idEntity *ent ) {
	const idScriptClass *scriptClass = FindClass( ent->spawnArgs.GetString( "spawnclass" ) );

	if ( scriptClass && ent->scriptClass == scriptClass ) {
		EndEntityThreads( ent );
		StartEntity( ent );
		return;
	}
	DetachEntity( ent );
	if ( scriptClass ) {
		AttachEntity( ent, scriptClass );
	}
}

/*
================
idScriptSystem::ThinkEntity
================
*/
void idScriptSystem::ThinkEntity( idEntity *ent ) {
	const idScriptClass *scriptClass = ent->scriptClass;

	if ( !scriptClass ) {
		return;
	}
	if ( ( scriptClass->think && !gameLocal.isClient && !CallFunction( scriptClass->think, ent->scriptInstance ) ) ||
			( ent->scriptClass == scriptClass && scriptClass->clientThink && gameLocal.IsShownHere() && !CallFunction( scriptClass->clientThink, ent->scriptInstance ) ) ) {
		// don't print the same error in every frame
		ent->BecomeInactive( TH_SCRIPT );
	}
}

/*
================
idScriptSystem::TakeDamage

If the function has an error, the damage stays as it was
================
*/
int idScriptSystem::TakeDamage( idEntity *ent, const idDeclDamage *damageDef, int amount, idEntity *inflictor, idEntity *attacker ) {
	const idScriptClass *scriptClass = ent->scriptClass;

	// the server decides about damage
	if ( !scriptClass || !scriptClass->takeDamage || gameLocal.isClient ) {
		return amount;
	}

	idScriptCall call( scriptClass->takeDamage, ent->scriptInstance );
	call.context->SetArgObject( 0, damageDef->GetInstance() );
	call.context->SetArgDWord( 1, amount );
	call.context->SetArgObject( 2, inflictor && inflictor != gameLocal.world ? GetInstance( inflictor ) : NULL );
	call.context->SetArgObject( 3, attacker && attacker != gameLocal.world ? GetInstance( attacker ) : NULL );
	if ( Execute( call.context ) != asEXECUTION_FINISHED ) {
		return amount;
	}
	return Max( 0, static_cast<int>( call.context->GetReturnDWord() ) );
}

/*
================
idScriptSystem::ProcessEvent

Returns false if the script class of the entity doesn't replace the event
================
*/
bool idScriptSystem::ProcessEvent( idEntity *ent, const idEventDef *ev, intptr_t *data ) {
	asIScriptFunction *	function = ent->scriptClass->eventMap[ ev->GetEventNum() ];
	const char *		format = ev->GetArgFormat();
	idStr				strings[ D_EVENT_MAXARGS ];
	trace_t				emptyTrace;
	int					i;

	if ( !function ) {
		return false;
	}

	idScriptCall call( function, ent->scriptInstance );
	for( i = 0; i < ev->GetNumArgs(); i++ ) {
		switch( format[ i ] ) {
		case D_EVENT_INTEGER :
			call.context->SetArgDWord( i, static_cast<int>( data[ i ] ) );
			break;
		case D_EVENT_FLOAT :
			call.context->SetArgFloat( i, *reinterpret_cast<float *>( &data[ i ] ) );
			break;
		case D_EVENT_VECTOR :
			call.context->SetArgAddress( i, reinterpret_cast<void *>( data[ i ] ) );
			break;
		case D_EVENT_STRING :
			strings[ i ] = reinterpret_cast<const char *>( data[ i ] );
			call.context->SetArgAddress( i, &strings[ i ] );
			break;
		case D_EVENT_TRACE :
			if ( !data[ i ] ) {
				memset( &emptyTrace, 0, sizeof( emptyTrace ) );
				emptyTrace.fraction = 1.0f;
				emptyTrace.c.entityNum = ENTITYNUM_NONE;
			}
			call.context->SetArgAddress( i, data[ i ] ? reinterpret_cast<void *>( data[ i ] ) : &emptyTrace );
			break;
		default : {
			idEntity *arg = reinterpret_cast<idEntity *>( data[ i ] );
			call.context->SetArgObject( i, arg ? GetInstance( arg ) : NULL );
			break;
		}
		}
	}

	if ( Execute( call.context ) != asEXECUTION_FINISHED ) {
		return true;
	}

	switch( ev->GetReturnType() ) {
	case D_EVENT_BOOL :
		ReturnInt( call.context->GetReturnByte() );
		break;
	case D_EVENT_INTEGER :
		ReturnInt( call.context->GetReturnDWord() );
		break;
	case D_EVENT_FLOAT :
		ReturnFloat( call.context->GetReturnFloat() );
		break;
	case D_EVENT_VECTOR :
		ReturnVector( *static_cast<idVec3 *>( call.context->GetReturnObject() ) );
		break;
	case D_EVENT_STRING :
		ReturnString( *static_cast<idStr *>( call.context->GetReturnObject() ) );
		break;
	case D_EVENT_ENTITY :
	case D_EVENT_ENTITY_NULL : {
		asIScriptObject *instance = static_cast<asIScriptObject *>( call.context->GetReturnObject() );
		ReturnEntity( instance ? GetEntity( instance ) : NULL );
		break;
	}
	}
	return true;
}

/*
================
idScriptSystem::FindFunction
================
*/
asIScriptFunction *idScriptSystem::FindFunction( const char *name, asIScriptObject **object ) const {
	asIScriptFunction *function;

	*object = NULL;
	if ( !module ) {
		return NULL;
	}

	const char *decl = va( "void %s()", name );
	if ( gameLocal.world && gameLocal.world->scriptClass ) {
		function = FindOwnFunction( gameLocal.world->scriptClass->type, decl );
		if ( function ) {
			*object = gameLocal.world->scriptInstance;
			return function;
		}
	}
	return module->GetFunctionByDecl( decl );
}

/*
================
idScriptSystem::HasFunction
================
*/
bool idScriptSystem::HasFunction( const char *name ) const {
	asIScriptObject *object;
	return FindFunction( name, &object ) != NULL;
}

/*
================
idScriptSystem::StartFunction
================
*/
bool idScriptSystem::StartFunction( const char *name, bool now ) {
	asIScriptObject *object;
	asIScriptFunction *function = FindFunction( name, &object );

	if ( !function ) {
		return false;
	}
	const int threadNum = StartThread( function, object, name );
	if ( now ) {
		RunThread( threadNum );
	}
	return true;
}

/*
================
FindEntityFunction
================
*/
static asIScriptFunction *FindEntityFunction( const idEntity *ent, const char *name ) {
	return ent->scriptClass ? ent->scriptClass->type->GetMethodByDecl( va( "void %s()", name ), false ) : NULL;
}

/*
================
idScriptSystem::HasEntityFunction
================
*/
bool idScriptSystem::HasEntityFunction( const idEntity *ent, const char *name ) const {
	return FindEntityFunction( ent, name ) != NULL;
}

/*
================
idScriptSystem::StartEntityFunction
================
*/
bool idScriptSystem::StartEntityFunction( idEntity *ent, const char *name, bool now ) {
	asIScriptFunction *function = FindEntityFunction( ent, name );
	if ( !function ) {
		return false;
	}
	const int threadNum = StartThread( function, ent->scriptInstance, name );
	if ( now ) {
		RunThread( threadNum );
	}
	return true;
}

/*
================
CheckFrameCommandArgs

Returns NULL or an error
================
*/
static const char *CheckFrameCommandArgs( const asIScriptFunction *function, const idStrList &args ) {
	int typeId;
	int i;

	if ( args.Num() != (int)function->GetParamCount() ) {
		return va( "Frame command '%s' needs %d values and not %d", function->GetName(), (int)function->GetParamCount(), args.Num() );
	}
	for( i = 0; i < args.Num(); i++ ) {
		function->GetParam( i, &typeId );
		if ( typeId <= asTYPEID_DOUBLE && !idStr::IsNumeric( args[ i ] ) ) {
			return va( "'%s' isn't a number for frame command '%s'", args[ i ].c_str(), function->GetName() );
		}
	}
	return NULL;
}

/*
================
idScriptSystem::CheckFrameCommand
================
*/
const char *idScriptSystem::CheckFrameCommand( const char *name, const idStrList &args ) const {
	const char *	error = NULL;
	int				i;

	if ( !module ) {
		// the scripts have errors, which are reported already. The command could be in there
		return NULL;
	}
	for( i = 0; i < fields.NumFrameCommands(); i++ ) {
		const scriptFrameCommand_t &command = fields.GetFrameCommand( i );
		if ( command.name != name ) {
			continue;
		}
		error = CheckFrameCommandArgs( module->GetTypeInfoByName( command.className )->GetMethodByName( name ), args );
		if ( !error ) {
			return NULL;
		}
	}
	return error ? error : va( "Unknown command '%s'", name );
}

/*
================
idScriptSystem::StartFrameCommand
================
*/
void idScriptSystem::StartFrameCommand( idEntity *ent, const char *name, const idStrList &args ) {
	int					i, typeId;
	const asITypeInfo *	type;
	asIScriptFunction *	function = NULL;

	for( type = ent->scriptClass ? ent->scriptClass->type : NULL; type && !function; type = type->GetBaseType() ) {
		for( i = 0; i < fields.NumFrameCommands(); i++ ) {
			const scriptFrameCommand_t &command = fields.GetFrameCommand( i );
			if ( command.name == name && command.className == type->GetName() ) {
				// calls the function of a class that inherits from this one if it has its own
				function = type->GetMethodByName( name );
				break;
			}
		}
	}
	if ( !function ) {
		if ( !ent->IsType( idTestModel::Type ) ) {
			gameLocal.Warning( "entity '%s' has no frame command '%s'", ent->name.c_str(), name );
		}
		return;
	}
	const char *error = CheckFrameCommandArgs( function, args );
	if ( error ) {
		gameLocal.Warning( "entity '%s': %s", ent->name.c_str(), error );
		return;
	}

	const int threadNum = StartThread( function, ent->scriptInstance, name );
	asIScriptContext *context = GetThread( threadNum )->GetContext();
	for( i = 0; i < args.Num(); i++ ) {
		function->GetParam( i, &typeId );
		if ( typeId == asTYPEID_BOOL ) {
			context->SetArgByte( i, atoi( args[ i ] ) != 0 );
		} else if ( typeId == asTYPEID_INT32 ) {
			context->SetArgDWord( i, atoi( args[ i ] ) );
		} else if ( typeId == asTYPEID_FLOAT ) {
			context->SetArgFloat( i, atof( args[ i ] ) );
		} else {
			// copies it
			context->SetArgObject( i, const_cast<idStr *>( &args[ i ] ) );
		}
	}
	RunThread( threadNum );
}

/*
================
idScriptSystem::GetFrameCommands
================
*/
void idScriptSystem::GetFrameCommands( idStrList &lines ) const {
	int		i, typeId;
	asUINT	j;

	for( i = 0; module && i < fields.NumFrameCommands(); i++ ) {
		const scriptFrameCommand_t &command = fields.GetFrameCommand( i );
		const asIScriptFunction *function = module->GetTypeInfoByName( command.className )->GetMethodByName( command.name, false );
		idStr usage = command.name;
		for( j = 0; j < function->GetParamCount(); j++ ) {
			const char *parmName;
			function->GetParam( j, &typeId, NULL, &parmName );
			usage += va( " <%s>", parmName && parmName[ 0 ] ? parmName : engine->GetTypeDeclaration( typeId ) );
		}
		lines.Append( va( "%-40s %s (%s)", usage.c_str(), command.description.c_str(), command.className.c_str() ) );
	}
}

/*
================
idScriptSystem::StartState
================
*/
int idScriptSystem::StartState( idEntity *ent, const char *name ) {
	asIScriptFunction *function = FindEntityFunction( ent, name );
	if ( !function ) {
		return 0;
	}
	const int threadNum = StartThread( function, ent->scriptInstance, va( "%s %s", ent->GetName(), name ) );
	GetThread( threadNum )->SetManual( true );
	return threadNum;
}

/*
================
idScriptSystem::StartThread
================
*/
int idScriptSystem::StartThread( asIScriptFunction *function, asIScriptObject *object, const char *name ) {
	idEntity *owner = object ? GetEntity( object ) : NULL;

	threadCount++;
	threads.Append( new idScriptThread( threadCount, function, object, owner ? gameLocal.GetSpawnId( owner ) : 0, name ) );
	return threadCount;
}

/*
================
idScriptSystem::StartThread
================
*/
int idScriptSystem::StartThread( asIScriptFunction *function ) {
	if ( function->GetFuncType() != asFUNC_DELEGATE ) {
		return StartThread( function, NULL, function->GetName() );
	}
	asIScriptFunction *target = function->GetDelegateFunction();
	return StartThread( target, static_cast<asIScriptObject *>( function->GetDelegateObject() ), target->GetName() );
}

/*
================
idScriptSystem::ExecuteThread
================
*/
void idScriptSystem::ExecuteThread( idScriptThread *thread ) {
	idScriptThread *previous = currentThread;

	currentThread = thread;
	try {
		thread->Execute();
	} catch( ... ) {
		currentThread = previous;
		throw;
	}
	currentThread = previous;
}

/*
================
idScriptSystem::RunThread
================
*/
bool idScriptSystem::RunThread( int threadNum ) {
	idScriptThread *thread = GetThread( threadNum );
	if ( !thread || !thread->IsReady() ) {
		return false;
	}
	ExecuteThread( thread );
	return true;
}

/*
================
idScriptSystem::GetThread
================
*/
idScriptThread *idScriptSystem::GetThread( int threadNum ) const {
	int i;

	for( i = 0; i < threads.Num(); i++ ) {
		if ( threads[ i ]->GetThreadNum() == threadNum && !threads[ i ]->IsDying() ) {
			return threads[ i ];
		}
	}
	return NULL;
}

/*
================
idScriptSystem::GetWaitingThread
================
*/
idScriptThread *idScriptSystem::GetWaitingThread( void ) const {
	if ( currentThread && currentThread->GetContext() == asGetActiveContext() ) {
		return currentThread;
	}
	return NULL;
}

/*
================
idScriptSystem::KillThread
================
*/
void idScriptSystem::KillThread( int threadNum ) {
	idScriptThread *thread = GetThread( threadNum );
	if ( thread ) {
		thread->End();
	}
}

/*
================
idScriptSystem::FreeThreads
================
*/
void idScriptSystem::FreeThreads( void ) {
	threads.DeleteContents( true );
}

/*
================
idScriptSystem::FreeSignals
================
*/
void idScriptSystem::FreeSignals( void ) {
	int i;

	for( i = 0; i < signals.Num(); i++ ) {
		signals[ i ].function->Release();
	}
	signals.Clear();
}

/*
================
idScriptSystem::SetSignal

An entity can have more than one function for the same signal
================
*/
void idScriptSystem::SetSignal( idEntity *ent, signalNum_t signalnum, asIScriptFunction *function ) {
	scriptSignal_t signal;

	signal.entityId = gameLocal.GetSpawnId( ent );
	signal.signalnum = signalnum;
	signal.function = function;
	function->AddRef();
	signals.Append( signal );
}

/*
================
idScriptSystem::ClearSignal
================
*/
void idScriptSystem::ClearSignal( idEntity *ent, signalNum_t signalnum ) {
	int i;

	const int entityId = gameLocal.GetSpawnId( ent );
	for( i = signals.Num() - 1; i >= 0; i-- ) {
		if ( signals[ i ].entityId == entityId && signals[ i ].signalnum == signalnum ) {
			signals[ i ].function->Release();
			signals.RemoveIndex( i );
		}
	}
}

/*
================
idScriptSystem::ClearSignals
================
*/
void idScriptSystem::ClearSignals( idEntity *ent ) {
	int i;

	for( i = 0; i < NUM_SIGNALS && signals.Num(); i++ ) {
		ClearSignal( ent, static_cast<signalNum_t>( i ) );
	}
}

/*
================
idScriptSystem::HasSignal
================
*/
bool idScriptSystem::HasSignal( const idEntity *ent, signalNum_t signalnum ) const {
	int i;

	for( i = 0; i < signals.Num(); i++ ) {
		if ( signals[ i ].signalnum == signalnum && signals[ i ].entityId == gameLocal.GetSpawnId( ent ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idScriptSystem::Signal

The functions run as new threads
================
*/
void idScriptSystem::Signal( idEntity *ent, signalNum_t signalnum ) {
	int i;

	for( i = 0; i < signals.Num(); i++ ) {
		if ( signals[ i ].signalnum == signalnum && signals[ i ].entityId == gameLocal.GetSpawnId( ent ) ) {
			StartThread( signals[ i ].function );
		}
	}
}

/*
================
idScriptSystem::ReturnString
================
*/
void idScriptSystem::ReturnString( const char *text ) {
	if ( idScriptEventReturn::current ) {
		idScriptEventReturn::current->stringValue = text;
	}
}

/*
================
idScriptSystem::ReturnFloat
================
*/
void idScriptSystem::ReturnFloat( float value ) {
	if ( idScriptEventReturn::current ) {
		idScriptEventReturn::current->floatValue = value;
		idScriptEventReturn::current->intValue = static_cast<int>( value );
	}
}

/*
================
idScriptSystem::ReturnInt
================
*/
void idScriptSystem::ReturnInt( int value ) {
	if ( idScriptEventReturn::current ) {
		idScriptEventReturn::current->floatValue = value;
		idScriptEventReturn::current->intValue = value;
	}
}

/*
================
idScriptSystem::ReturnVector
================
*/
void idScriptSystem::ReturnVector( const idVec3 &vec ) {
	if ( idScriptEventReturn::current ) {
		idScriptEventReturn::current->vectorValue = vec;
	}
}

/*
================
idScriptSystem::ReturnEntity
================
*/
void idScriptSystem::ReturnEntity( const idEntity *ent ) {
	if ( idScriptEventReturn::current ) {
		idScriptEventReturn::current->entityValue = Script_IdForEntity( ent );
	}
}

/*
================
idScriptSystem::CurrentThreadNum
================
*/
int idScriptSystem::CurrentThreadNum( void ) const {
	return currentThread ? currentThread->GetThreadNum() : 0;
}

/*
================
idScriptSystem::ObjectMoveDone
================
*/
void idScriptSystem::ObjectMoveDone( int threadNum, idEntity *ent ) {
	idScriptThread *thread = GetThread( threadNum );
	if ( thread ) {
		thread->ObjectMoveDone( ent );
	}
}

/*
===============================================================================

	Console commands

===============================================================================
*/

/*
================
idScriptSystem::ScriptExec_f
================
*/
void idScriptSystem::ScriptExec_f( const idCmdArgs &args ) {
	idScriptSystem &	self = gameLocal.scriptSystem;
	asIScriptFunction *	function;

	if ( !gameLocal.CheatsOk() ) {
		return;
	}
	if ( args.Argc() < 2 ) {
		gameLocal.Printf( "usage: scriptExec \"<script>\", with 'text' for strings in the script\n" );
		return;
	}
	if ( !self.module ) {
		gameLocal.Printf( "the scripts have errors\n" );
		return;
	}

	const idStr source = va( "void ConsoleFunction() {\n%s;\n}", args.Args() );
	if ( self.module->CompileFunction( "console", source, -1, 0, &function ) >= 0 ) {
		self.StartThread( function, NULL, "console" );
		function->Release();
	}
}

static idCommand command_scriptExec( "scriptExec", idScriptSystem::ScriptExec_f, CMD_FL_CHEAT, "executes a line of AngelScript" );

/*
================
idScriptSystem::ListScriptThreads_f
================
*/
void idScriptSystem::ListScriptThreads_f( const idCmdArgs &args ) {
	const idList<idScriptThread *> &threads = gameLocal.scriptSystem.threads;
	int i;

	for( i = 0; i < threads.Num(); i++ ) {
		gameLocal.Printf( "%4d: %-30s %s\n", threads[ i ]->GetThreadNum(), threads[ i ]->GetName(), threads[ i ]->GetStatus().c_str() );
	}
	gameLocal.Printf( "%d script threads\n", threads.Num() );
}

static idCommand command_listScriptThreads( "listScriptThreads", idScriptSystem::ListScriptThreads_f, 0, "lists the threads of AngelScript code" );

/*
================
idScriptSystem::ListScriptClasses_f
================
*/
void idScriptSystem::ListScriptClasses_f( const idCmdArgs &args ) {
	const idList<idScriptClass *> &classes = gameLocal.scriptSystem.classes;
	int i;

	for( i = 0; i < classes.Num(); i++ ) {
		gameLocal.Printf( "%-30s %-30s %s\n", classes[ i ]->GetName(), classes[ i ]->GetBaseName(), classes[ i ]->nativeType->classname );
	}
	gameLocal.Printf( "%d script classes\n", classes.Num() );
}

static idCommand command_listScriptClasses( "listScriptClasses", idScriptSystem::ListScriptClasses_f, 0, "lists the entity classes that are written in AngelScript" );

/*
================
IsGeneratedFunction
================
*/
static bool IsGeneratedFunction( const asIScriptFunction *function ) {
	const char *section = NULL;
	function->GetDeclaredAt( &section, NULL, NULL );
	return section && IsEngineSection( section );
}

/*
================
idScriptSystem::ReloadScripts_f
================
*/
void idScriptSystem::ReloadScripts_f( const idCmdArgs &args ) {
	if ( gameLocal.isMultiplayer ) {
		gameLocal.Printf( "scripts can't change in a multiplayer game, because all computers need the same ones\n" );
		return;
	}
	gameLocal.scriptSystem.Reload();
}

static idCommand command_reloadScripts( "reloadScripts", idScriptSystem::ReloadScripts_f, CMD_FL_CHEAT, "compiles the AngelScript files again and goes on with them" );

/*
================
idScriptSystem::WriteScriptApi_f

Writes everything that scripts can use to a text file, to look things up
================
*/
void idScriptSystem::WriteScriptApi_f( const idCmdArgs &args ) {
	idScriptSystem &		self = gameLocal.scriptSystem;
	const char *			fileName = "script_api.txt";
	idStr					text;
	asUINT					i, j;

	// scripts are compiled when a map starts
	if ( !self.module && !self.Compile() ) {
		return;
	}

	text = "Types\n=====\n";
	for( i = 0; i < self.engine->GetObjectTypeCount(); i++ ) {
		const asITypeInfo *type = self.engine->GetObjectTypeByIndex( i );
		text += va( "\n%s\n", type->GetName() );
		for( j = 0; j < type->GetFactoryCount() + type->GetBehaviourCount(); j++ ) {
			const asIScriptFunction *function;
			asEBehaviours behaviour = asBEHAVE_FACTORY;
			if ( j < type->GetFactoryCount() ) {
				function = type->GetFactoryByIndex( j );
			} else {
				function = type->GetBehaviourByIndex( j - type->GetFactoryCount(), &behaviour );
			}
			if ( !( type->GetFlags() & asOBJ_TEMPLATE ) && ( behaviour == asBEHAVE_CONSTRUCT || j < type->GetFactoryCount() ) ) {
				const char *parameters = strchr( function->GetDeclaration( false, false, true ), '(' );
				text += va( "\t%s%s\n", type->GetName(), parameters );
			}
		}
		for( j = 0; j < type->GetPropertyCount(); j++ ) {
			text += va( "\t%s\n", type->GetPropertyDeclaration( j ) );
		}
		for( j = 0; j < type->GetMethodCount(); j++ ) {
			text += va( "\t%s\n", type->GetMethodByIndex( j )->GetDeclaration( false, false, true ) );
		}
	}

	for( i = 0; i < self.engine->GetEnumCount(); i++ ) {
		const asITypeInfo *type = self.engine->GetEnumByIndex( i );
		text += va( "\n%s\n", type->GetName() );
		for( j = 0; j < type->GetEnumValueCount(); j++ ) {
			text += va( "\t%s\n", type->GetEnumValueByIndex( j, NULL ) );
		}
	}

	text += "\nConstants\n=========\n\n";
	idScriptConstants::Generate( text );

	text += "\nTypes of functions\n==================\n\n";
	for( i = 0; i < self.engine->GetFuncdefCount(); i++ ) {
		const asITypeInfo *type = self.engine->GetFuncdefByIndex( i );
		if ( !type->GetParentType() ) {
			text += va( "%s\n", type->GetFuncdefSignature()->GetDeclaration( false, false, true ) );
		}
	}

	text += "\nFunctions\n=========\n\n";
	for( i = 0; i < self.engine->GetGlobalFunctionCount(); i++ ) {
		const asIScriptFunction *function = self.engine->GetGlobalFunctionByIndex( i );
		if ( function->GetNamespace()[ 0 ] == '\0' ) {
			text += va( "%s\n", function->GetDeclaration( false, false, true ) );
		}
	}
	for( i = 0; self.module && i < self.module->GetFunctionCount(); i++ ) {
		const asIScriptFunction *function = self.module->GetFunctionByIndex( i );
		if ( idStr::Cmpn( function->GetName(), "__", 2 ) != 0 && IsGeneratedFunction( function ) ) {
			text += va( "%s\n", function->GetDeclaration( false, false, true ) );
		}
	}

	text += "\nEntity classes\n==============\n";
	for( i = 0; self.module && i < self.module->GetObjectTypeCount(); i++ ) {
		const asITypeInfo *type = self.module->GetObjectTypeByIndex( i );
		if ( !idClass::GetClass( type->GetName() ) ) {
			continue;
		}
		const asITypeInfo *base = type->GetBaseType();
		text += va( "\n%s%s%s\n", type->GetName(), base ? " : " : "", base ? base->GetName() : "" );
		for( j = 0; j < type->GetMethodCount(); j++ ) {
			const asIScriptFunction *function = type->GetMethodByIndex( j, false );
			if ( function->GetObjectType() == type ) {
				text += va( "\t%s\n", function->GetDeclaration( false, false, true ) );
			}
		}
	}

	fileSystem->WriteFile( fileName, text.c_str(), text.Length(), "fs_savepath" );
	gameLocal.Printf( "wrote %s\n", fileSystem->RelativePathToOSPath( fileName, "fs_savepath" ) );
}

static idCommand command_writeScriptApi( "writeScriptApi", idScriptSystem::WriteScriptApi_f, 0, "writes a list of everything that scripts can use to a text file" );
