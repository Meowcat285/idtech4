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

#ifndef __PROJECT_H__
#define __PROJECT_H__

#include "idlib/Dict.h"
#include "idlib/Str.h"
#include "idlib/containers/StrList.h"

/*
===============================================================================

	Project

	A project is a folder that holds everything that belongs to one game:

	MyGame/
		MyGame.idproject	the project file, describes the project
		content/			maps, defs, scripts, materials, guis, ...
		binaries/			game library of the project, only for C++ projects
		source/				source of that library, only for C++ projects

	The project file is a list of key / value pairs:

	project 1 {
		"name"			"My Game"
		"startMap"		"start"
	}

	The number is the version of the format. Only "name" is required.

	"name"			title of the game
	"folder"		folder below the save path for savegames, configs and
					screenshots, made from the name if it isn't set. Exported games
					always have it
	"startMap"		map that a new game starts on, relative to content/maps
	"mainMenu"		gui to use as main menu. Without one the game goes straight to
					the start map and the engine's own menu opens with escape
	"gameLibrary"	name of the library in binaries/, without extension. Projects
					without one run on the game library that ships with the engine
	"shippingHidden"	commands and cvars that players can't use, separated by
					spaces. * stands for any text. Only used in shipping versions
	"shipping"		1 in shipping versions, the launcher sets it when it exports one

	Keys that the engine doesn't know are kept, so tools can store their own.

	This class only depends on idLib, so tools can use it without the engine.

===============================================================================
*/

const int PROJECT_VERSION				= 1;

#define PROJECT_FILE_EXTENSION			".idproject"
#define PROJECT_CONTENT_FOLDER			"content"
#define PROJECT_BINARIES_FOLDER			"binaries"

class idProject {
public:
	void				Clear( void );

						// osPath is the full path of the project file
	bool				Load( const char *osPath );
	bool				Save( const char *osPath ) const;

						// reads the text of a project file, name is used in error messages
	bool				Parse( const char *text, int length, const char *name );
	void				Write( idStr &text ) const;

	bool				IsLoaded( void ) const { return settings.GetNumKeyVals() > 0; }

						// why the last Load, Save or Parse failed
	const char *		GetError( void ) const { return error; }

						// folder that the project file is in
	const char *		GetRootPath( void ) const { return rootPath; }

	const char *		GetName( void ) const { return settings.GetString( "name" ); }
	const char *		GetFolder( void ) const { return folder; }
	const char *		GetStartMap( void ) const { return settings.GetString( "startMap" ); }
	const char *		GetMainMenu( void ) const { return settings.GetString( "mainMenu" ); }
	const char *		GetGameLibrary( void ) const { return settings.GetString( "gameLibrary" ); }
	bool				IsShipping( void ) const { return settings.GetBool( "shipping" ); }
	void				GetShippingHidden( idStrList &names ) const;

						// call Validate after changing these
	idDict				settings;
	bool				Validate( void );

private:
	idStr				rootPath;
	idStr				folder;
	mutable idStr		error;
};

#endif /* !__PROJECT_H__ */
