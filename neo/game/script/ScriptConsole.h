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

#ifndef __SCRIPTCONSOLE_H__
#define __SCRIPTCONSOLE_H__

/*
===============================================================================

	Script console

	The cvars, console commands and groups of statistics that scripts declare. They are declared by
	global variables, like cvars in C++:

		idCVar g_liftSpeed( "g_liftSpeed", "100", CVAR_FLOAT, "speed of the lift" );
		idCommand openGate( "openGate", OpenGate_f, CMD_FL_CHEAT, "opens the gate" );

	Groups of statistics for the command stat are declared in the same way:

		idStatGroup stat_lifts( "lifts", "how many lifts move" );

	The engine knows them by their name like all others. When the scripts are
	compiled again, only what changed is declared again, and a cvar keeps its
	value unless it was the default.

===============================================================================
*/

class asIScriptEngine;
class asIScriptFunction;
class idStatGroup;

typedef struct scriptCVarDecl_s {
	idStr					value;
	idStr					description;
	int						flags;
	float					valueMin;
	float					valueMax;
	idStrList				valueStrings;
} scriptCVarDecl_t;

// What idCVar is in scripts. It can also stand for a cvar of the engine, and finds it by its name each
// time, because cvars can disappear. These are never freed while scripts can run
class idScriptCVar {
public:
							idScriptCVar( const char *name );

	idStr					name;
	bool					declared;			// by a script
	bool					found;				// declared since BeginDeclarations
	scriptCVarDecl_t		decl;

	bool					wasDeclared;		// before BeginDeclarations
	scriptCVarDecl_t		oldDecl;
};

// what idCommand is in scripts
class idScriptCommand {
public:
							idScriptCommand( const char *name );

	idStr					name;
	bool					declared;
	bool					found;
	idStr					description;
	int						flags;
	asIScriptFunction *		function;

	bool					wasDeclared;
	idStr					oldDescription;
	int						oldFlags;
	asIScriptFunction *		oldFunction;
};

// what idStatGroup is in scripts
class idScriptStatGroup {
public:
							idScriptStatGroup( const char *name );
							~idScriptStatGroup();

	idStr					name;
	idStr					description;
	idStatGroup *			group;				// NULL if it isn't declared anymore
	bool					found;

	bool					wasDeclared;
	idStr					oldDescription;
};

class idScriptConsole {
public:
							idScriptConsole( void );

	void					Shutdown( void );

							// Everything has to be declared between these two, while the global variables of the
							// scripts are initialized. If that worked, everything that wasn't declared again is
							// removed, otherwise the old declarations are restored
	void					BeginDeclarations( void );
	void					EndDeclarations( bool keep );

							// these throw a script error if the name can't be used
	idScriptCVar *			DeclareCVar( const char *name, const scriptCVarDecl_t &decl );
	idScriptCommand *		DeclareCommand( const char *name, asIScriptFunction *function, int flags, const char *description );
	idScriptStatGroup *		DeclareStatGroup( const char *name, const char *description );

							// finds the cvars of the engine too, returns NULL if there is none
	idScriptCVar *			FindCVar( const char *name );

private:
	idList<idScriptCVar *>	cvars;
	idList<idScriptCommand *> commands;
	idList<idScriptStatGroup *> statGroups;
	bool					declaring;

	idScriptCVar *			GetCVar( const char *name ) const;
	idScriptCommand *		GetCommand( const char *name ) const;
	void					CheckName( const char *name ) const;

	static void				RegisterCVar( idScriptCVar *cvar, const scriptCVarDecl_t &decl );
	static void				UnregisterCVar( idScriptCVar *cvar );
	static void				RegisterCommand( idScriptCommand *command, asIScriptFunction *function, int flags, const char *description );
	static void				UnregisterCommand( idScriptCommand *command );

	static void				RegisterStatGroup( idScriptStatGroup *statGroup, const char *description );
	static void				UnregisterStatGroup( idScriptStatGroup *statGroup );

	static void				Command_f( const idCmdArgs &args );
	static void				CVarCompletion( const idCmdArgs &args, void(*callback)( const char *s ) );
};

#endif /* !__SCRIPTCONSOLE_H__ */
