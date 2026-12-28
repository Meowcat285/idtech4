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
	(strcmp, Min, Max, ...) that Qt also uses. So only plain types are allowed in here.
	All text is UTF-8, and pointers to text are valid until the next call.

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

// the same as fieldType_t in idlib/Fields.h
typedef enum {
	EDITFIELD_BOOL,
	EDITFIELD_INT,
	EDITFIELD_FLOAT,
	EDITFIELD_STRING,
	EDITFIELD_VECTOR,
	EDITFIELD_ANGLES,
	EDITFIELD_COLOR,
	EDITFIELD_CHOICE,
	EDITFIELD_FLAGS,
	EDITFIELD_ENTITY,
	EDITFIELD_DECL,
	EDITFIELD_MODEL,
	EDITFIELD_FILE,
	EDITFIELD_FUNCTION,
	EDITFIELD_NUMBERS,
	EDITFIELD_PARM,
	NUM_EDITFIELDS,
	// only in the editor: the class of an entityDef
	EDITFIELD_CLASS = NUM_EDITFIELDS
} editorFieldType_t;

typedef struct editorClass_s {
	const char *			name;
	const char *			baseName;			// the class that it inherits from
	bool					isScript;
} editorClass_t;

typedef struct editorField_s {
	const char *			name;				// ends with a * for all keys that start with it
	editorFieldType_t		type;
	const char *			defaultValue;		// for an entityDef the inherited value, if there is one
	const char *			description;
	const char *			options;			// separated by semicolons
	float					valueMin;			// there is no range if both are the same
	float					valueMax;
	bool					isList;
	const char *			source;				// the class that has it
} editorField_t;

// Receives the parts of a decl in the order of its text. All positions are bytes from its start
class idDeclVisitor {
public:
	virtual					~idDeclVisitor() {}

							// the body starts after the opening brace. The first block is the decl itself
	virtual void			BeginBlock( const char *type, const char *name, int start, int bodyStart, int end ) = 0;
	virtual void			EndBlock() = 0;
							// goes from the key to the end of the value, which starts there too if it's empty
	virtual void			Value( const char *key, const char *value, int start, int valueStart, int end ) = 0;
};

class idFieldVisitor {
public:
	virtual					~idFieldVisitor() {}

	virtual void			Field( const editorField_t &field ) = 0;
							// a type of block that can be inside
	virtual void			BlockType( const char *type ) = 0;
							// an inherited key that no field describes
	virtual void			Inherited( const char *key, const char *value ) = 0;
};

typedef struct editorCommand_s {
	const char *			name;
	const char *			description;
	bool					isCVar;				// the rest is only for cvars
	editorFieldType_t		type;				// EDITFIELD_BOOL, _INT, _FLOAT or _STRING
	bool					isReadOnly;			// can't be changed in the console
	const char *			value;
	const char *			defaultValue;
	const char *			options;			// separated by semicolons
	float					valueMin;			// there is no range if both are the same
	float					valueMax;
} editorCommand_t;

// a curve through points, like a table
typedef struct editorCurve_s {
	const char *			type;				// linear, spline or step
	const float *			points;				// x and y of each one
	int						numPoints;
	bool					clamp;
	float					xMin;				// SampleCurve changes the range of x if it comes from the points
	float					xMax;
	float					yMin;
	float					yMax;
} editorCurve_t;

class idCommandVisitor {
public:
	virtual					~idCommandVisitor() {}

	virtual void			Command( const editorCommand_t &command ) = 0;
};

class idArgumentVisitor {
public:
	virtual					~idArgumentVisitor() {}

							// the name of the command and one argument that it can have
	virtual void			Argument( const char *line ) = 0;
};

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
							// goes through all commands and cvars, in no particular order
	virtual void			ListCommands( idCommandVisitor &visitor ) = 0;
							// Goes through what can follow the name of the command in this line. Many commands don't tell.
							// The result can have more than what fits to the start of an argument
	virtual void			ListArguments( const char *line, idArgumentVisitor &visitor ) = 0;

	virtual int				NumDeclTypes() const = 0;
	virtual const char *	GetDeclTypeName( int type ) const = 0;
							// what the type is for, can be empty
	virtual const char *	GetDeclTypeDescription( int type ) const = 0;
	virtual bool			IsScriptDeclType( int type ) const = 0;
							// goes through all decls that are in a file. Start with an index of -1. Returns the next
							// index and fills in the decl, or returns -1 after the last one
	virtual int				NextDecl( int type, int index, editorDecl_t &decl ) = 0;

							// the text in the file with its type and name, and the comments before them. NULL if there is no such decl
	virtual const char *	GetDeclText( const char *type, const char *name ) = 0;
							// Returns false if a file with this text would have anything else than this one decl.
							// GetError says why
	virtual bool			CheckDeclText( const char *type, const char *name, const char *text ) = 0;
							// returns false if the text has an error, or if the type doesn't use the common format
	virtual bool			ParseDecl( const char *type, const char *text, idDeclVisitor &visitor ) = 0;
							// Goes through the keys that a block can have. The path has the types of the blocks around it
							// too, like "column/text", and is empty for the decl itself. The text is needed because
							// the keys of an entityDef depend on its class. Returns false if the type has no list of keys.
							// What is in a level also has types for this, like levelEntity
	virtual bool			GetDeclFields( const char *type, const char *name, const char *text, const char *blockPath, idFieldVisitor &visitor ) = 0;
							// Goes through the classes that an entityDef can have, first the ones from scripts. Start
							// with 0. Returns false after the last one
	virtual bool			GetEntityClass( int index, editorClass_t &entityClass ) = 0;
							// how a key, a name or a value is written in a decl, with quotes if it needs them
	virtual const char *	FormatWord( const char *word, bool isValue ) = 0;
							// the usual folder for new decls of a type, or NULL if there can't be new ones
	virtual const char *	GetDeclFolder( const char *type ) = 0;
							// reads a file again, also if it seems to be the same
	virtual void			ReloadDeclFile( const char *fileName ) = 0;

							// Loads any image that the engine can read, as 4 bytes for each pixel. The name can also be
							// an image program of a material. Call FreeImage afterwards
	virtual unsigned char *	ReadImage( const char *name, int &width, int &height ) = 0;
	virtual void			FreeImage( unsigned char *pixels ) = 0;
							// the image that stands for a material, or an empty text
	virtual const char *	GetMaterialImage( const char *name ) = 0;

							// Calculates the curve like the game does, but without repeating it outside of its range
	virtual void			SampleCurve( editorCurve_t &curve, const float *inputs, float *outputs, int num ) = 0;
};

extern idEditorEngine *		editorEngine;

#endif /* !__EDITORENGINE_H__ */
