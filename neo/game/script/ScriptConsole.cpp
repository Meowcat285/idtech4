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
idScriptStatGroup::idScriptStatGroup
================
*/
idScriptStatGroup::idScriptStatGroup( const char *name ) {
	this->name = name;
	group = NULL;
	found = wasDeclared = false;
}

/*
================
idScriptStatGroup::~idScriptStatGroup
================
*/
idScriptStatGroup::~idScriptStatGroup() {
	delete group;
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
	for( i = 0; i < statGroups.Num(); i++ ) {
		UnregisterStatGroup( statGroups[ i ] );
	}
	cvars.DeleteContents( true );
	commands.DeleteContents( true );
	statGroups.DeleteContents( true );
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
	for( i = 0; i < statGroups.Num(); i++ ) {
		idScriptStatGroup *statGroup = statGroups[ i ];
		statGroup->found = false;
		statGroup->wasDeclared = statGroup->group != NULL;
		statGroup->oldDescription = statGroup->description;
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
	for( i = 0; i < statGroups.Num(); i++ ) {
		idScriptStatGroup *statGroup = statGroups[ i ];
		if ( keep ? !statGroup->found : !statGroup->wasDeclared ) {
			UnregisterStatGroup( statGroup );
		} else if ( !keep ) {
			RegisterStatGroup( statGroup, statGroup->oldDescription );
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
idScriptConsole::DeclareStatGroup
================
*/
idScriptStatGroup *idScriptConsole::DeclareStatGroup( const char *name, const char *description ) {
	int i;

	if ( !declaring ) {
		throw idScriptException( va( "'%s' has to be a global variable", name ) );
	}
	for( i = 0; name[ i ] && ( idStr::CharIsAlpha( name[ i ] ) || idStr::CharIsNumeric( name[ i ] ) || name[ i ] == '_' ); i++ ) {
	}
	if ( !name[ 0 ] || name[ i ] || idStr::Icmp( name, "none" ) == 0 ) {
		throw idScriptException( va( "'%s' can't be the name of a group of statistics", name ) );
	}

	idScriptStatGroup *statGroup = NULL;
	for( i = 0; i < statGroups.Num(); i++ ) {
		if ( statGroups[ i ]->name.Icmp( name ) == 0 ) {
			statGroup = statGroups[ i ];
		}
	}
	if ( !statGroup ) {
		statGroup = new idScriptStatGroup( name );
		statGroups.Append( statGroup );
	}
	if ( statGroup->found ) {
		throw idScriptException( va( "there is another group of statistics '%s' in the scripts", name ) );
	}
	RegisterStatGroup( statGroup, description );
	statGroup->found = true;
	return statGroup;
}

/*
================
idScriptConsole::RegisterStatGroup
================
*/
void idScriptConsole::RegisterStatGroup( idScriptStatGroup *statGroup, const char *description ) {
	if ( statGroup->group && statGroup->description == description ) {
		return;
	}
	UnregisterStatGroup( statGroup );
	statGroup->description = description;
	statGroup->group = new idStatGroup( idStatGroup::dynamic_t(), statGroup->name, statGroup->description );
	if ( !statSystem->Register( statGroup->group ) ) {
		delete statGroup->group;
		statGroup->group = NULL;
		throw idScriptException( va( "the engine has a group of statistics '%s'", statGroup->name.c_str() ) );
	}
}

/*
================
idScriptConsole::UnregisterStatGroup
================
*/
void idScriptConsole::UnregisterStatGroup( idScriptStatGroup *statGroup ) {
	if ( statGroup->group ) {
		statSystem->Unregister( statGroup->group );
		delete statGroup->group;
		statGroup->group = NULL;
	}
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

SCRIPT_REFERENCE_TYPE( idScriptCVar, idCVar )
SCRIPT_REFERENCE_TYPE( idScriptCommand, idCommand )
SCRIPT_REFERENCE_TYPE( idScriptStatGroup, idStatGroup )

SCRIPT_FUNCDEF( void, cmdFunction_t, ( const idCmdArgs &args ) )

/*
================
idCVar
================
*/
SCRIPT_FACTORY( idScriptCVar, ( const idStr &name, const idStr &value, int flags, const idStr &description ) ) {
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
idCVar
================
*/
SCRIPT_FACTORY( idScriptCVar, ( const idStr &name, const idStr &value, int flags, const idStr &description, float valueMin, float valueMax ) ) {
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
idCVar
================
*/
SCRIPT_FACTORY( idScriptCVar, ( const idStr &name, const idStr &value, int flags, const idStr &description, const SCRIPT_ARRAY( idStr ) &valueStrings ) ) {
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
idCommand
================
*/
SCRIPT_FACTORY( idScriptCommand, ( const idStr &name, SCRIPT_CALLBACK( cmdFunction_t ) *function, int flags, const idStr &description ) ) {
	return gameLocal.scriptSystem.GetConsole().DeclareCommand( name, function, flags, description );
}

/*
================
idStatGroup
================
*/
SCRIPT_FACTORY( idScriptStatGroup, ( const idStr &name, const idStr &description ) ) {
	return gameLocal.scriptSystem.GetConsole().DeclareStatGroup( name, description );
}

SCRIPT_METHOD( bool, idStatGroup, IsShown, ( const idScriptStatGroup &self ) ) { return self.group && self.group->IsShown(); }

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

SCRIPT_METHOD( idStr, idCVar, GetName, ( const idScriptCVar &self ) ) { return self.name; }
SCRIPT_METHOD( idStr, idCVar, GetString, ( const idScriptCVar &self ) ) { return NeedCVar( self ).GetString(); }
SCRIPT_METHOD( bool, idCVar, GetBool, ( const idScriptCVar &self ) ) { return NeedCVar( self ).GetBool(); }
SCRIPT_METHOD( int, idCVar, GetInteger, ( const idScriptCVar &self ) ) { return NeedCVar( self ).GetInteger(); }
SCRIPT_METHOD( float, idCVar, GetFloat, ( const idScriptCVar &self ) ) { return NeedCVar( self ).GetFloat(); }
SCRIPT_METHOD( void, idCVar, SetString, ( idScriptCVar &self, const idStr &value ) ) { NeedCVar( self ).SetString( value ); }
SCRIPT_METHOD( void, idCVar, SetBool, ( idScriptCVar &self, bool value ) ) { NeedCVar( self ).SetBool( value ); }
SCRIPT_METHOD( void, idCVar, SetInteger, ( idScriptCVar &self, int value ) ) { NeedCVar( self ).SetInteger( value ); }
SCRIPT_METHOD( void, idCVar, SetFloat, ( idScriptCVar &self, float value ) ) { NeedCVar( self ).SetFloat( value ); }
SCRIPT_METHOD( bool, idCVar, IsModified, ( const idScriptCVar &self ) ) { return NeedCVar( self ).IsModified(); }
SCRIPT_METHOD( void, idCVar, ClearModified, ( idScriptCVar &self ) ) { NeedCVar( self ).ClearModified(); }

SCRIPT_FUNCTION( idScriptCVar *, FindCVar, ( const idStr &name ) ) { return gameLocal.scriptSystem.GetConsole().FindCVar( name ); }

// the command runs later, because it could end the map that the script belongs to
SCRIPT_FUNCTION( void, ExecuteCommand, ( const idStr &text ) ) { cmdSystem->BufferCommandText( CMD_EXEC_APPEND, text + "\n" ); }

SCRIPT_METHOD( int, idCmdArgs, Argc, ( const idCmdArgs &self ) ) { return self.Argc(); }
SCRIPT_METHOD( idStr, idCmdArgs, Argv, ( const idCmdArgs &self, int arg ) ) { return self.Argv( arg ); }
SCRIPT_METHOD( idStr, idCmdArgs, Args, ( const idCmdArgs &self, int start DEFAULT( 1 ), int end DEFAULT( -1 ) ) ) { return self.Args( idMath::ClampInt( 0, self.Argc(), start ), end ); }
