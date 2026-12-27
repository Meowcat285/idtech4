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

#ifndef __SCRIPTVARS_H__
#define __SCRIPTVARS_H__

/*
===============================================================================

	Variables of C++ entity classes that scripts can use like their own

	The class lists them once, and the script class gets a property for each:

		class idBobber : public idEntity {
		public:
			CLASS_PROTOTYPE( idBobber );
			SCRIPT_VARS_PROTOTYPE( idBobber );
			...

		SCRIPT_VARS( idBobber )
			SCRIPT_VAR( height )
			SCRIPT_VAR( isMoving )
		END_SCRIPT_VARS( idBobber )

	They can be of the type bool, int, float, idStr, idVec3 or idAngles. The classes
	that inherit from the class have them too.

	SCRIPT_MIXIN( idBobber ) adds what the script code "mixin class idBobber_Script"
	contains to the script class, for functions that are easier to write as a script.

===============================================================================
*/

class asIScriptEngine;
class idEntity;
class idRestoreGame;
class idSaveGame;

typedef enum {
	SCRIPT_VAR_BOOL,
	SCRIPT_VAR_INT,
	SCRIPT_VAR_FLOAT,
	SCRIPT_VAR_STRING,
	SCRIPT_VAR_VECTOR,
	SCRIPT_VAR_ANGLES
} scriptVarType_t;

// has no value for types that scripts can't use
template< class type > struct idScriptVarType;
template<> struct idScriptVarType< bool > { static const scriptVarType_t TYPE = SCRIPT_VAR_BOOL; };
template<> struct idScriptVarType< int > { static const scriptVarType_t TYPE = SCRIPT_VAR_INT; };
template<> struct idScriptVarType< float > { static const scriptVarType_t TYPE = SCRIPT_VAR_FLOAT; };
template<> struct idScriptVarType< idStr > { static const scriptVarType_t TYPE = SCRIPT_VAR_STRING; };
template<> struct idScriptVarType< idVec3 > { static const scriptVarType_t TYPE = SCRIPT_VAR_VECTOR; };
template<> struct idScriptVarType< idAngles > { static const scriptVarType_t TYPE = SCRIPT_VAR_ANGLES; };

typedef struct scriptVar_s {
	const char *			name;
	scriptVarType_t			type;
	void *					( *address )( idEntity *ent );
} scriptVar_t;

// finds the variable in an entity. The entity has to be of the class
template< class type, class memberType, memberType member >
struct idScriptVarAddress {
	static void *Get( idEntity *ent ) { return &( static_cast<type *>( ent )->*member ); }
};

// registers the variables of a class while the program starts
class idScriptVarTable {
public:
							idScriptVarTable( const char *className, const scriptVar_t *vars );

							// the list ends with an entry without a name. Returns NULL for classes that have none
	static const scriptVar_t *Find( const char *className );

	static void				Clear( const scriptVar_t *vars, idEntity *ent );
	static void				Save( const scriptVar_t *vars, const idEntity *ent, idSaveGame *savefile );
	static void				Restore( const scriptVar_t *vars, idEntity *ent, idRestoreGame *savefile );

	static void				Register( asIScriptEngine *engine );
							// adds the properties to the source of the script class
	static void				Generate( const char *className, idStr &source );

private:
	const char *			className;
	const scriptVar_t *		vars;
	const idScriptVarTable *next;

	static const idScriptVarTable *tables;
};

// registers that a class has a mixin while the program starts
class idScriptMixin {
public:
							explicit idScriptMixin( const char *className );

	static bool				Has( const char *className );

private:
	const char *			className;
	const idScriptMixin *	next;

	static const idScriptMixin *mixins;
};

const char *				Script_VarTypeName( scriptVarType_t type );

#define SCRIPT_VARS_PROTOTYPE( nameofclass )										\
	typedef nameofclass scriptVarClass_t;											\
	static const scriptVar_t scriptVars[]

#define SCRIPT_VARS( nameofclass )													\
	const scriptVar_t nameofclass::scriptVars[] = {

#define SCRIPT_VAR( name )															\
		{ #name, idScriptVarType< decltype( scriptVarClass_t::name ) >::TYPE,		\
			idScriptVarAddress< scriptVarClass_t, decltype( &scriptVarClass_t::name ), &scriptVarClass_t::name >::Get },

#define END_SCRIPT_VARS( nameofclass )												\
		{ NULL, SCRIPT_VAR_BOOL, NULL }												\
	};																				\
	static idScriptVarTable nameofclass##_scriptVars( #nameofclass, nameofclass::scriptVars );

#define SCRIPT_MIXIN( nameofclass )													\
	static idScriptMixin nameofclass##_scriptMixin( #nameofclass );

#endif /* !__SCRIPTVARS_H__ */
