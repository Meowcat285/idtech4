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

#include "framework/CVarSystem.h"
#include "framework/CmdSystem.h"

#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	idScriptCVar, idScriptCommand

===============================================================================
*/

/*
================
idScriptCVar::idScriptCVar
================
*/
idScriptCVar::idScriptCVar( const char *name ) {
	this->name = name;
	declared = found = wasDeclared = false;
	decl.flags = oldDecl.flags = 0;
	decl.valueMin = oldDecl.valueMin = 1;
	decl.valueMax = oldDecl.valueMax = -1;
}

/*
================
idScriptCommand::idScriptCommand
================
*/
idScriptCommand::idScriptCommand( const char *name ) {
	this->name = name;
	declared = found = wasDeclared = false;
	flags = oldFlags = 0;
	function = oldFunction = NULL;
}

/*
================
SameDeclaration
================
*/
static bool SameDeclaration( const scriptCVarDecl_t &a, const scriptCVarDecl_t &b ) {
	int i;

	if ( a.value != b.value || a.description != b.description || a.flags != b.flags ||
			a.valueMin != b.valueMin || a.valueMax != b.valueMax || a.valueStrings.Num() != b.valueStrings.Num() ) {
		return false;
	}
	for( i = 0; i < a.valueStrings.Num(); i++ ) {
		if ( a.valueStrings[ i ] != b.valueStrings[ i ] ) {
			return false;
		}
	}
	return true;
}

/*
===============================================================================

	idScriptConsole

===============================================================================
*/

/*
================
idScriptConsole::idScriptConsole
================
*/
idScriptConsole::idScriptConsole( void ) {
	declaring = false;
}

/*
================
idScriptConsole::Shutdown
================
*/
void idScriptConsole::Shutdown( void ) {
	int i;

	for( i = 0; i < cvars.Num(); i++ ) {
		UnregisterCVar( cvars[ i ] );
	}
	for( i = 0; i < commands.Num(); i++ ) {
		UnregisterCommand( commands[ i ] );
	}
	cvars.DeleteContents( true );
	commands.DeleteContents( true );
}

/*
================
idScriptConsole::GetCVar
================
*/
idScriptCVar *idScriptConsole::GetCVar( const char *name ) const {
	int i;

	for( i = 0; i < cvars.Num(); i++ ) {
		if ( cvars[ i ]->name.Icmp( name ) == 0 ) {
			return cvars[ i ];
		}
	}
	return NULL;
}

/*
================
idScriptConsole::GetCommand
================
*/
idScriptCommand *idScriptConsole::GetCommand( const char *name ) const {
	int i;

	for( i = 0; i < commands.Num(); i++ ) {
		if ( commands[ i ]->name.Icmp( name ) == 0 ) {
			return commands[ i ];
		}
	}
	return NULL;
}

/*
================
idScriptConsole::FindCVar
================
*/
idScriptCVar *idScriptConsole::FindCVar( const char *name ) {
	if ( !cvarSystem->Find( name ) ) {
		return NULL;
	}
	idScriptCVar *cvar = GetCVar( name );
	if ( !cvar ) {
		cvar = new idScriptCVar( name );
		cvars.Append( cvar );
	}
	return cvar;
}

/*
================
idScriptConsole::BeginDeclarations
================
*/
void idScriptConsole::BeginDeclarations( void ) {
	int i;

	for( i = 0; i < cvars.Num(); i++ ) {
		idScriptCVar *cvar = cvars[ i ];
		cvar->found = false;
		cvar->wasDeclared = cvar->declared;
		cvar->oldDecl = cvar->decl;
	}
	for( i = 0; i < commands.Num(); i++ ) {
		idScriptCommand *command = commands[ i ];
		command->found = false;
		command->wasDeclared = command->declared;
		command->oldDescription = command->description;
		command->oldFlags = command->flags;
		command->oldFunction = command->function;
		if ( command->oldFunction ) {
			command->oldFunction->AddRef();
		}
	}
	declaring = true;
}

/*
================
idScriptConsole::EndDeclarations
================
*/
void idScriptConsole::EndDeclarations( bool keep ) {
	int i;

	declaring = false;
	for( i = 0; i < cvars.Num(); i++ ) {
		idScriptCVar *cvar = cvars[ i ];
		if ( keep ? !cvar->found : !cvar->wasDeclared ) {
			UnregisterCVar( cvar );
		} else if ( !keep ) {
			RegisterCVar( cvar, cvar->oldDecl );
		}
	}
	for( i = 0; i < commands.Num(); i++ ) {
		idScriptCommand *command = commands[ i ];
		if ( keep ? !command->found : !command->wasDeclared ) {
			UnregisterCommand( command );
		} else if ( !keep ) {
			RegisterCommand( command, command->oldFunction, command->oldFlags, command->oldDescription );
		}
		if ( command->oldFunction ) {
			command->oldFunction->Release();
			command->oldFunction = NULL;
		}
	}
}

/*
================
FindCommandName
================
*/
static const char *	commandToFind;
static bool			commandFound;

static void FindCommandName( const char *name ) {
	if ( idStr::Icmp( name, commandToFind ) == 0 ) {
		commandFound = true;
	}
}

/*
================
idScriptConsole::CheckName

The console looks for a command first, so a cvar with the same name could not be used there
================
*/
void idScriptConsole::CheckName( const char *name ) const {
	const char *c;

	if ( !declaring ) {
		throw idScriptException( va( "'%s' has to be a global variable", name ) );
	}
	for( c = name; *c; c++ ) {
		if ( !idStr::CharIsAlpha( *c ) && !idStr::CharIsNumeric( *c ) && *c != '_' ) {
			break;
		}
	}
	if ( !name[ 0 ] || *c ) {
		throw idScriptException( va( "'%s' can't be a name in the console, only letters, digits and _ can be used", name ) );
	}

	// one that the scripts had before doesn't matter, because it is removed if it isn't declared again
	const idScriptCVar *cvar = GetCVar( name );
	if ( cvar && cvar->declared ) {
		if ( cvar->found ) {
			throw idScriptException( va( "there is another cvar or command '%s' in the scripts", name ) );
		}
	} else {
		const idCVar *engineCVar = cvarSystem->Find( name );
		if ( engineCVar && ( engineCVar->GetFlags() & CVAR_STATIC ) ) {
			throw idScriptException( va( "the engine has a cvar '%s'. FindCVar() returns it", name ) );
		}
	}

	const idScriptCommand *command = GetCommand( name );
	if ( command && command->declared ) {
		if ( command->found ) {
			throw idScriptException( va( "there is another cvar or command '%s' in the scripts", name ) );
		}
	} else {
		commandToFind = name;
		commandFound = false;
		cmdSystem->CommandCompletion( FindCommandName );
		if ( commandFound ) {
			throw idScriptException( va( "the engine has a command '%s'", name ) );
		}
	}
}

/*
================
idScriptConsole::DeclareCVar
================
*/
idScriptCVar *idScriptConsole::DeclareCVar( const char *name, const scriptCVarDecl_t &decl ) {
	CheckName( name );

	idScriptCVar *cvar = GetCVar( name );
	if ( !cvar ) {
		cvar = new idScriptCVar( name );
		cvars.Append( cvar );
	}
	RegisterCVar( cvar, decl );
	cvar->found = true;
	return cvar;
}

/*
================
idScriptConsole::DeclareCommand
================
*/
idScriptCommand *idScriptConsole::DeclareCommand( const char *name, asIScriptFunction *function, int flags, const char *description ) {
	CheckName( name );
	if ( !function || function->GetFuncType() == asFUNC_DELEGATE ) {
		throw idScriptException( va( "the command '%s' needs a global function", name ) );
	}

	idScriptCommand *command = GetCommand( name );
	if ( !command ) {
		command = new idScriptCommand( name );
		commands.Append( command );
	}
	RegisterCommand( command, function, flags, description );
	command->found = true;
	return command;
}

/*
================
idScriptConsole::RegisterCVar
================
*/
void idScriptConsole::RegisterCVar( idScriptCVar *cvar, const scriptCVarDecl_t &decl ) {
	int						i;
	idList<const char *>	strings;
	const idCVar *			engineCVar;

	if ( cvar->declared && SameDeclaration( cvar->decl, decl ) ) {
		return;
	}

	UnregisterCVar( cvar );
	cvar->decl = decl;
	cvar->declared = true;

	// the constructor registers it, and the engine copies everything
	const int flags = decl.flags | CVAR_GAME;
	if ( decl.valueStrings.Num() ) {
		for( i = 0; i < decl.valueStrings.Num(); i++ ) {
			strings.Append( decl.valueStrings[ i ] );
		}
		strings.Append( NULL );
		engineCVar = new idCVar( cvar->name, decl.value, flags, decl.description, strings.Ptr(), CVarCompletion );
	} else if ( decl.valueMin < decl.valueMax ) {
		engineCVar = new idCVar( cvar->name, decl.value, flags, decl.description, decl.valueMin, decl.valueMax );
	} else {
		engineCVar = new idCVar( cvar->name, decl.value, flags, decl.description );
	}
	delete engineCVar;
}

/*
================
idScriptConsole::UnregisterCVar
================
*/
void idScriptConsole::UnregisterCVar( idScriptCVar *cvar ) {
	if ( cvar->declared ) {
		cvarSystem->Unregister( cvar->name );
		cvar->declared = false;
	}
}

/*
================
idScriptConsole::RegisterCommand
================
*/
void idScriptConsole::RegisterCommand( idScriptCommand *command, asIScriptFunction *function, int flags, const char *description ) {
	function->AddRef();
	if ( command->declared && command->flags == flags && command->description == description ) {
		command->function->Release();
		command->function = function;
		return;
	}

	UnregisterCommand( command );
	command->function = function;
	command->flags = flags;
	command->description = description;
	command->declared = true;
	cmdSystem->AddCommand( command->name, Command_f, flags | CMD_FL_GAME, description );
}

/*
================
idScriptConsole::UnregisterCommand
================
*/
void idScriptConsole::UnregisterCommand( idScriptCommand *command ) {
	if ( command->declared ) {
		cmdSystem->RemoveCommand( command->name );
		command->function->Release();
		command->function = NULL;
		command->declared = false;
	}
}

/*
================
idScriptConsole::Command_f
================
*/
void idScriptConsole::Command_f( const idCmdArgs &args ) {
	const idScriptCommand *command = gameLocal.scriptSystem.GetConsole().GetCommand( args.Argv( 0 ) );

	if ( !command || !command->declared ) {
		return;
	}
	if ( gameLocal.GameState() != GAMESTATE_ACTIVE ) {
		gameLocal.Printf( "'%s' only works while a map is running\n", command->name.c_str() );
		return;
	}
	gameLocal.scriptSystem.CallCommand( command->function, args );
}

/*
================
idScriptConsole::CVarCompletion
================
*/
void idScriptConsole::CVarCompletion( const idCmdArgs &args, void(*callback)( const char *s ) ) {
	int i;

	const idScriptCVar *cvar = gameLocal.scriptSystem.GetConsole().GetCVar( args.Argv( 0 ) );
	if ( cvar ) {
		for( i = 0; i < cvar->decl.valueStrings.Num(); i++ ) {
			callback( va( "%s %s", args.Argv( 0 ), cvar->decl.valueStrings[ i ].c_str() ) );
		}
	}
}

/*
===============================================================================

	Script functions

===============================================================================
*/

/*
================
CVar_Declare
================
*/
static idScriptCVar *CVar_Declare( const idStr &name, const idStr &value, int flags, const idStr &description ) {
	scriptCVarDecl_t decl;

	decl.value = value;
	decl.description = description;
	decl.flags = flags;
	decl.valueMin = 1;
	decl.valueMax = -1;
	return gameLocal.scriptSystem.GetConsole().DeclareCVar( name, decl );
}

/*
================
CVar_DeclareRange
================
*/
static idScriptCVar *CVar_DeclareRange( const idStr &name, const idStr &value, int flags, const idStr &description, float valueMin, float valueMax ) {
	scriptCVarDecl_t decl;

	if ( valueMin >= valueMax ) {
		throw idScriptException( va( "the minimum of the cvar '%s' isn't less than the maximum", name.c_str() ) );
	}
	decl.value = value;
	decl.description = description;
	decl.flags = flags;
	decl.valueMin = valueMin;
	decl.valueMax = valueMax;
	return gameLocal.scriptSystem.GetConsole().DeclareCVar( name, decl );
}

/*
================
CVar_DeclareStrings
================
*/
static idScriptCVar *CVar_DeclareStrings( const idStr &name, const idStr &value, int flags, const idStr &description, const CScriptArray &valueStrings ) {
	asUINT				i;
	scriptCVarDecl_t	decl;

	if ( flags & ( CVAR_BOOL | CVAR_INTEGER | CVAR_FLOAT ) ) {
		throw idScriptException( va( "the cvar '%s' has a list of texts, so it can't be a number", name.c_str() ) );
	}
	decl.value = value;
	decl.description = description;
	decl.flags = flags;
	decl.valueMin = 1;
	decl.valueMax = -1;
	for( i = 0; i < valueStrings.GetSize(); i++ ) {
		decl.valueStrings.Append( *static_cast<const idStr *>( valueStrings.At( i ) ) );
	}
	return gameLocal.scriptSystem.GetConsole().DeclareCVar( name, decl );
}

/*
================
Command_Declare
================
*/
static void Command_Declare( asIScriptGeneric *gen ) {
	const idStr &name = *static_cast<idStr *>( gen->GetArgAddress( 0 ) );
	asIScriptFunction *function = static_cast<asIScriptFunction *>( gen->GetArgAddress( 1 ) );
	const idStr &description = *static_cast<idStr *>( gen->GetArgAddress( 3 ) );

	gen->SetReturnAddress( gameLocal.scriptSystem.GetConsole().DeclareCommand( name, function, gen->GetArgDWord( 2 ), description ) );
}

/*
================
NeedCVar
================
*/
static idCVar &NeedCVar( const idScriptCVar &self ) {
	idCVar *cvar = cvarSystem->Find( self.name );
	if ( !cvar ) {
		throw idScriptException( va( "there is no cvar '%s' anymore", self.name.c_str() ) );
	}
	return *cvar;
}

static idStr	CVar_GetName( const idScriptCVar &self ) { return self.name; }
static idStr	CVar_GetString( const idScriptCVar &self ) { return NeedCVar( self ).GetString(); }
static bool		CVar_GetBool( const idScriptCVar &self ) { return NeedCVar( self ).GetBool(); }
static int		CVar_GetInteger( const idScriptCVar &self ) { return NeedCVar( self ).GetInteger(); }
static float	CVar_GetFloat( const idScriptCVar &self ) { return NeedCVar( self ).GetFloat(); }
static void		CVar_SetString( idScriptCVar &self, const idStr &value ) { NeedCVar( self ).SetString( value ); }
static void		CVar_SetBool( idScriptCVar &self, bool value ) { NeedCVar( self ).SetBool( value ); }
static void		CVar_SetInteger( idScriptCVar &self, int value ) { NeedCVar( self ).SetInteger( value ); }
static void		CVar_SetFloat( idScriptCVar &self, float value ) { NeedCVar( self ).SetFloat( value ); }
static bool		CVar_IsModified( const idScriptCVar &self ) { return NeedCVar( self ).IsModified(); }
static void		CVar_ClearModified( idScriptCVar &self ) { NeedCVar( self ).ClearModified(); }

static idScriptCVar *Api_FindCVar( const idStr &name ) { return gameLocal.scriptSystem.GetConsole().FindCVar( name ); }

// the command runs later, because it could end the map that the script belongs to
static void		Api_ExecuteCommand( const idStr &text ) { cmdSystem->BufferCommandText( CMD_EXEC_APPEND, text + "\n" ); }

// the arguments point into the object, so they can't just be copied
static void		CmdArgs_Copy( asIScriptGeneric *gen ) {
	idCmdArgs *args = new( gen->GetObject() ) idCmdArgs;
	*args = *static_cast<const idCmdArgs *>( gen->GetArgAddress( 0 ) );
}
static idCmdArgs &CmdArgs_Assign( idCmdArgs &self, const idCmdArgs &args ) { self = args; return self; }
static int		CmdArgs_Argc( const idCmdArgs &self ) { return self.Argc(); }
static idStr	CmdArgs_Argv( const idCmdArgs &self, int arg ) { return self.Argv( arg ); }
static idStr	CmdArgs_Args( const idCmdArgs &self, int start, int end ) { return self.Args( idMath::ClampInt( 0, self.Argc(), start ), end ); }

#define FACTORY( type, decl, function )	Script_CheckResult( engine->RegisterObjectBehaviour( type, asBEHAVE_FACTORY, decl, function, asCALL_GENERIC ), decl )
#define METHOD( type, decl, function )	Script_CheckResult( engine->RegisterObjectMethod( type, decl, SCRIPT_METHOD( function ), asCALL_GENERIC ), decl )
#define FUNCTION( decl, function )		Script_CheckResult( engine->RegisterGlobalFunction( decl, SCRIPT_FUNCTION( function ), asCALL_GENERIC ), decl )
#define FLAG( type, name )				Script_CheckResult( engine->RegisterEnumValue( type, #name, name ), #name )

/*
================
Script_RegisterConsoleTypes
================
*/
void Script_RegisterConsoleTypes( asIScriptEngine *engine ) {
	Script_CheckResult( engine->RegisterObjectType( "idCVar", 0, asOBJ_REF | asOBJ_NOCOUNT ), "idCVar" );
	Script_CheckResult( engine->RegisterObjectType( "idCommand", 0, asOBJ_REF | asOBJ_NOCOUNT ), "idCommand" );
	Script_CheckResult( engine->RegisterObjectType( "idCmdArgs", sizeof( idCmdArgs ), asOBJ_VALUE | asGetTypeTraits<idCmdArgs>() ), "idCmdArgs" );

	Script_CheckResult( engine->RegisterEnum( "cvarFlags_t" ), "cvarFlags_t" );
	FLAG( "cvarFlags_t", CVAR_BOOL );
	FLAG( "cvarFlags_t", CVAR_INTEGER );
	FLAG( "cvarFlags_t", CVAR_FLOAT );
	FLAG( "cvarFlags_t", CVAR_USERINFO );
	FLAG( "cvarFlags_t", CVAR_SERVERINFO );
	FLAG( "cvarFlags_t", CVAR_NETWORKSYNC );
	FLAG( "cvarFlags_t", CVAR_NOCHEAT );
	FLAG( "cvarFlags_t", CVAR_INIT );
	FLAG( "cvarFlags_t", CVAR_ROM );
	FLAG( "cvarFlags_t", CVAR_ARCHIVE );

	Script_CheckResult( engine->RegisterEnum( "cmdFlags_t" ), "cmdFlags_t" );
	FLAG( "cmdFlags_t", CMD_FL_CHEAT );
	FLAG( "cmdFlags_t", CMD_FL_GAME );
}

/*
================
Script_RegisterConsoleApi
================
*/
void Script_RegisterConsoleApi( asIScriptEngine *engine ) {
	Script_CheckResult( engine->RegisterObjectBehaviour( "idCmdArgs", asBEHAVE_CONSTRUCT, "void f()", SCRIPT_CONSTRUCTOR( idCmdArgs ), asCALL_GENERIC ), "idCmdArgs" );
	Script_CheckResult( engine->RegisterObjectBehaviour( "idCmdArgs", asBEHAVE_CONSTRUCT, "void f( const idCmdArgs &in )", asFUNCTION( CmdArgs_Copy ), asCALL_GENERIC ), "idCmdArgs" );
	Script_CheckResult( engine->RegisterObjectBehaviour( "idCmdArgs", asBEHAVE_DESTRUCT, "void f()", SCRIPT_DESTRUCTOR( idCmdArgs ), asCALL_GENERIC ), "idCmdArgs" );
	METHOD( "idCmdArgs", "idCmdArgs &opAssign( const idCmdArgs &in )", CmdArgs_Assign );
	METHOD( "idCmdArgs", "int Argc() const", CmdArgs_Argc );
	METHOD( "idCmdArgs", "idStr Argv( int arg ) const", CmdArgs_Argv );
	METHOD( "idCmdArgs", "idStr Args( int start = 1, int end = -1 ) const", CmdArgs_Args );

	FACTORY( "idCVar", "idCVar @f( const idStr &in name, const idStr &in value, int flags, const idStr &in description )", SCRIPT_FUNCTION( CVar_Declare ) );
	FACTORY( "idCVar", "idCVar @f( const idStr &in name, const idStr &in value, int flags, const idStr &in description, float valueMin, float valueMax )", SCRIPT_FUNCTION( CVar_DeclareRange ) );
	FACTORY( "idCVar", "idCVar @f( const idStr &in name, const idStr &in value, int flags, const idStr &in description, const array<idStr> &in valueStrings )", SCRIPT_FUNCTION( CVar_DeclareStrings ) );
	METHOD( "idCVar", "idStr GetName() const", CVar_GetName );
	METHOD( "idCVar", "idStr GetString() const", CVar_GetString );
	METHOD( "idCVar", "bool GetBool() const", CVar_GetBool );
	METHOD( "idCVar", "int GetInteger() const", CVar_GetInteger );
	METHOD( "idCVar", "float GetFloat() const", CVar_GetFloat );
	METHOD( "idCVar", "void SetString( const idStr &in value )", CVar_SetString );
	METHOD( "idCVar", "void SetBool( bool value )", CVar_SetBool );
	METHOD( "idCVar", "void SetInteger( int value )", CVar_SetInteger );
	METHOD( "idCVar", "void SetFloat( float value )", CVar_SetFloat );
	METHOD( "idCVar", "bool IsModified() const", CVar_IsModified );
	METHOD( "idCVar", "void ClearModified()", CVar_ClearModified );
	FUNCTION( "idCVar @FindCVar( const idStr &in name )", Api_FindCVar );

	Script_CheckResult( engine->RegisterFuncdef( "void cmdFunction_t( const idCmdArgs &in args )" ), "cmdFunction_t" );
	FACTORY( "idCommand", "idCommand @f( const idStr &in name, cmdFunction_t @+function, int flags, const idStr &in description )", asFUNCTION( Command_Declare ) );
	FUNCTION( "void ExecuteCommand( const idStr &in text )", Api_ExecuteCommand );
}
