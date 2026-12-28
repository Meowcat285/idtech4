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

#ifndef __SCRIPTTYPES_H__
#define __SCRIPTTYPES_H__

#include "idlib/Reflection.h"

class asIScriptEngine;

/*
===============================================================================

	Types and values of C++ that scripts can use

	Classes, structs and enums are marked in their headers, see idlib/ReflectionMarks.h.
	This is for what the marks can't describe.

	SCRIPT_REFERENCE_TYPE( idScriptCVar, idCVar ) is for objects that scripts only get
	pointers to. The engine keeps them, and scripts know them by the second name.

	Values that aren't in an enum are listed by their names, which scripts use too. The
	second macro gives a value another name:

		SCRIPT_CONSTANTS( BUTTON_ATTACK, BUTTON_RUN )
		SCRIPT_CONSTANT( MAX_PLAYERS, MAX_CLIENTS )

	Constants are ints, and can come from a const int or a define.

===============================================================================
*/

#define SCRIPT_UNIQUE_NAME2( name, line )	name##line
#define SCRIPT_UNIQUE_NAME( name, line )	SCRIPT_UNIQUE_NAME2( name, line )

// registers a reference type while the program starts
class idScriptReferenceType {
public:
							idScriptReferenceType( const char *className, const char *scriptName );

	static void				Register( asIScriptEngine *engine );
							// the name in scripts. Returns the same name if it isn't the class of a reference type
	static const char *		GetScriptName( const char *className );

private:
	const char *			className;
	const char *			scriptName;
	const idScriptReferenceType *next;

	static const idScriptReferenceType *types;
};

// registers a list of constants while the program starts
class idScriptConstants {
public:
							// the names are separated by commas
							idScriptConstants( const char *names, const int *values, int numValues );

							// adds the constants to the source of the script classes, together with those of enums
	static void				Generate( idStr &source );

private:
	const char *			names;
	const int *				values;
	int						numValues;
	const idScriptConstants *next;

	static const idScriptConstants *lists;

	static int				Compare( const idScriptConstants * const *a, const idScriptConstants * const *b );
	void					GetNames( idStrList &list ) const;
};

template< int... values >
struct idScriptValues {
	static const int		NUM = sizeof...( values );
	static const int		list[];
};

template< int... values >
const int idScriptValues< values... >::list[] = { values... };

// All types have to exist before anything uses them
void						Script_RegisterTypes( asIScriptEngine *engine );
void						Script_RegisterEnums( asIScriptEngine *engine );
							// constructors, variables and what else a type has
void						Script_RegisterMembers( asIScriptEngine *engine );

#define SCRIPT_REFERENCE_TYPE( nameofclass, scriptName )							\
	static idScriptReferenceType nameofclass##_scriptType( #nameofclass, #scriptName );

#define SCRIPT_CONSTANTS( ... )														\
	static idScriptConstants SCRIPT_UNIQUE_NAME( scriptConstants_, __LINE__ )( #__VA_ARGS__, idScriptValues< __VA_ARGS__ >::list, idScriptValues< __VA_ARGS__ >::NUM );

#define SCRIPT_CONSTANT( name, value )												\
	static idScriptConstants name##_scriptConstant( #name, idScriptValues< value >::list, 1 );

#endif /* !__SCRIPTTYPES_H__ */
