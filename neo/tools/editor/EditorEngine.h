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

#ifndef __EDITORENGINE_H__
#define __EDITORENGINE_H__

/*
===============================================================================

	Boundary between the engine and the Qt side of the editor.

	Neither side includes the other's headers: idlib redefines common names
	(strcmp, Min, Max, ...) that Qt also uses, and the engine is built as C++11
	while Qt 6 needs C++17. So only plain types are allowed in here. All text is
	UTF-8, and pointers to text are valid until the next call.

	The engine runs without a map, a session or a window. It loads the game
	library of the project, which compiles the scripts and with them the decl
	types that they add.

===============================================================================
*/

typedef struct editorPaths_s {
	const char *			project;			// project file
	const char *			engine;				// folder that has base/ in it
	const char *			gameLibrary;		// folder with the engine's own game library
	const char *			save;				// for anything that the engine writes on its own
} editorPaths_t;

typedef struct editorDecl_s {
	int						type;				// index of the decl type
	const char *			name;
	const char *			fileName;			// relative to the content folder
	int						line;
} editorDecl_t;

// receives everything that the engine prints, also from other threads
class idEditorHost {
public:
	virtual					~idEditorHost() {}

							// can be a part of a line, and have color codes like ^1
	virtual void			Print( const char *text ) = 0;
};

class idEditorEngine {
public:
	virtual					~idEditorEngine() {}

							// returns false if the project can't be opened, GetError says why
	virtual bool			Init( idEditorHost *host, const editorPaths_t &paths ) = 0;
	virtual void			Shutdown() = 0;
	virtual const char *	GetError() const = 0;
							// true after an error that the engine can't recover from. Nothing else works then
	virtual bool			HasFailed() const = 0;

	virtual const char *	GetProjectName() const = 0;

							// reads the decl files that changed, are new or were deleted, and compiles the scripts
							// again if that's wanted. If they have errors, the old ones stay in use
	virtual void			Reload( bool scripts ) = 0;
							// runs a console command
	virtual void			ExecuteCommand( const char *text ) = 0;

	virtual int				NumDeclTypes() const = 0;
	virtual const char *	GetDeclTypeName( int type ) const = 0;
							// goes through all decls that are in a file. Start with an index of -1. Returns the next
							// index and fills in the decl, or returns -1 after the last one
	virtual int				NextDecl( int type, int index, editorDecl_t &decl ) = 0;

							// Loads any image that the engine can read, as 4 bytes for each pixel. The name can also be
							// an image program of a material. Call FreeImage afterwards
	virtual unsigned char *	ReadImage( const char *name, int &width, int &height ) = 0;
	virtual void			FreeImage( unsigned char *pixels ) = 0;
							// the image that stands for a material, or an empty text
	virtual const char *	GetMaterialImage( const char *name ) = 0;
};

extern idEditorEngine *		editorEngine;

#endif /* !__EDITORENGINE_H__ */
