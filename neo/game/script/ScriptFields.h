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

#ifndef __SCRIPTFIELDS_H__
#define __SCRIPTFIELDS_H__

#include "idlib/Fields.h"

/*
===============================================================================

	Script fields

	Variables of script classes that can be set in the entityDef and in the map.
	A description in front of the variable makes it a field:

		class RelayCore : idRotater {
			[field "distance at which the player picks it up" min 0]
			float	pickupDistance = 72;

	A class that is a decl type can have a description too:

		[decl "what a weapon fires, and how"]
		class WeaponDef : idDecl {

	A shape for the map editor has one with the word shape, see ScriptMesh.cpp.

	The variables of decl classes can also be lists, and a list of objects holds
	blocks. A class that is only used for blocks can have fields too.

	A function of an entity class with [frameCommand "description"] in front can be
	used as a frame command in model decls, see anim/FrameCommand.h.

	AngelScript doesn't know this syntax, so the descriptions are read and
	replaced by spaces before it compiles a file. That keeps the line and column
	of everything else. The words for multiplayer games in ScriptNetwork.h are read
	in the same way.

===============================================================================
*/

class asIScriptEngine;
class asIScriptModule;
class asIScriptObject;
class asITypeInfo;
class idDeclBlock;
class idScriptNetwork;

typedef struct scriptField_s {
	idStr					className;
	idStr					member;			// name of the variable, the key can have another one
	idField					field;
	bool					typeGiven;		// otherwise the type of the variable says it
	idStr					blockClass;		// class of the blocks if the variable is a list of them
	idStr					fileName;
	int						line;
	int						column;
} scriptField_t;

typedef struct {
	idStr					className;
	idStr					description;
	bool					isShape;		// for the map editor
	idStr					fileName;
	int						line;
	int						column;
} scriptDeclType_t;

typedef struct {
	idStr					className;
	idStr					name;
	idStr					description;
	idStr					fileName;
	int						line;
	int						column;
} scriptFrameCommand_t;

class idScriptFields {
public:
	void					Clear( void ) { fields.Clear(); declTypes.Clear(); frameCommands.Clear(); }

							// Returns false after an error, which goes to the messages of the script engine. What
							// is about multiplayer games goes to the network object, see ScriptNetwork.h
	bool					ReadFile( asIScriptEngine *engine, const char *fileName, idStr &text, idScriptNetwork &network );
							// checks the types of the variables after the module is compiled, returns false after an error
	bool					FindTypes( asIScriptModule *module );

							// adds the fields of a class, but not the ones of the classes that it inherits from. The
							// defaults come from an object of the class that it is for, which can be NULL
	void					GetFields( const asITypeInfo *type, asIScriptObject *instance, idFieldList &list ) const;

							// Sets the variables that have a key. With entities it sets only the ones that hold
							// other entities, because all entities of a map have to exist for that, and otherwise
							// only the rest. Returns true if there are any left that hold entities
	bool					SetValues( asIScriptObject *instance, const idDict &args, bool entities ) const;
							// sets one variable if it is a field, with the same meaning
	bool					SetValue( asIScriptObject *instance, const char *member, const idDict &args, bool entities ) const;

							// for decls and the blocks in them: sets all variables, and creates the objects of blocks
	void					SetBlockValues( asIScriptObject *instance, const idDeclBlock &block, const char *owner ) const;
							// class of the blocks with this path, like "stage/light". Returns NULL if there are none
	const asITypeInfo *		FindBlockClass( const asITypeInfo *type, const char *path ) const;
							// adds the types of the blocks that a class can have
	void					GetBlockTypes( const asITypeInfo *type, idStrList &types ) const;
							// what a decl type or a shape is for, empty if its class doesn't say it
	const char *			GetDeclDescription( const char *className ) const;

	int						NumFrameCommands( void ) const { return frameCommands.Num(); }
	const scriptFrameCommand_t &GetFrameCommand( int index ) const { return frameCommands[ index ]; }

private:
	idList<scriptField_t>	fields;
	idList<scriptDeclType_t>	declTypes;		// only the ones with a description
	idList<scriptFrameCommand_t> frameCommands;

	bool					CheckFrameCommands( asIScriptModule *module ) const;

	const scriptField_t *	FindField( const asITypeInfo *type, const char *member ) const;
	bool					SetFieldValue( asIScriptObject *instance, int property, const scriptField_t &field, const idDict &args, bool entities ) const;
};

// also used for the values that go over the network

							// returns -1 if the class has no such variable
int							Fields_FindProperty( const asITypeInfo *type, const char *name );
							// return NULL if it isn't a handle to a class of this kind
asITypeInfo *				Fields_EntityClass( asIScriptEngine *engine, int typeId );
asITypeInfo *				Fields_DeclClass( asIScriptEngine *engine, int typeId );
							// Returns the decl type that the objects of a class belong to. That is the name of the class,
							// unless it inherits from the class of a type that the engine has
const char *				Fields_DeclTypeName( const asITypeInfo *type );
bool						Fields_IsType( asIScriptEngine *engine, int typeId, const char *name );
bool						Fields_IsEnum( const asITypeInfo *type );

#endif /* !__SCRIPTFIELDS_H__ */
