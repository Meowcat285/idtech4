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

#include <angelscript.h>
#include <new>
#include <type_traits>

#include "script/ScriptVars.h"

/*
===============================================================================

	Types and values of C++ that scripts can use

	A class or struct is listed once, with the variables that scripts can use:

		SCRIPT_TYPE( trace_t )
			SCRIPT_MEMBER( fraction, fraction )
			SCRIPT_MEMBER( point, c.point )
		END_SCRIPT_TYPE( trace_t )

	The default constructor, the copy constructor, the assignment and the destructor
	come from C++. SCRIPT_CONSTRUCTOR in ScriptWrapper.h adds other constructors, or
	replaces the default constructor.

	SCRIPT_REFERENCE_TYPE( idScriptCVar, idCVar ) is for objects that scripts only get
	pointers to. The engine keeps them, and scripts know them by the second name.

	Values are listed by their names, which scripts use too:

		SCRIPT_ENUM( connectionError_t, CONNECTION_OK, CONNECTION_LOST )
		SCRIPT_CONSTANTS( SIG_TOUCH, SIG_USE )
		SCRIPT_CONSTANT( MAX_PLAYERS, MAX_CLIENTS )

	An enum is a type of its own in scripts. Constants are ints, and can come from an
	enum, a const int or a define. C++ can't list what an enum contains, and scripts
	shouldn't get everything, like the number of values at the end.

===============================================================================
*/

#define SCRIPT_UNIQUE_NAME2( name, line )	name##line
#define SCRIPT_UNIQUE_NAME( name, line )	SCRIPT_UNIQUE_NAME2( name, line )

typedef struct scriptMember_s {
	const char *			name;
	scriptVarType_t			type;
	int						offset;
} scriptMember_t;

typedef void ( *scriptGeneric_t )( asIScriptGeneric *gen );

typedef struct scriptTypeInfo_s {
	int						size;
	asDWORD					flags;
	scriptGeneric_t			construct;			// these are NULL if C++ doesn't have it or scripts don't need it
	scriptGeneric_t			copy;
	scriptGeneric_t			assign;
	scriptGeneric_t			destruct;
} scriptTypeInfo_t;

// registers a type while the program starts
class idScriptTypeDef {
public:
							// info is NULL for a reference type
							idScriptTypeDef( const char *className, const char *scriptName, const scriptMember_t *members, const scriptTypeInfo_t *info );

							// all types have to exist before anything uses them
	static void				RegisterTypes( asIScriptEngine *engine );
	static void				RegisterMembers( asIScriptEngine *engine );
							// the name in scripts. Returns the same name if it isn't the class of a reference type
	static const char *		GetScriptName( const char *className );

private:
	const char *			className;
	const char *			scriptName;
	const scriptMember_t *	members;			// ends with an entry without a name
	const scriptTypeInfo_t *info;
	const idScriptTypeDef *	next;

	static const idScriptTypeDef *types;

	static void				GetSorted( idList<const idScriptTypeDef *> &list );
	static int				Compare( const idScriptTypeDef * const *a, const idScriptTypeDef * const *b );
};

// registers an enum or a list of constants while the program starts
class idScriptValueDef {
public:
							// the names are separated by commas. enumName is NULL for constants
							idScriptValueDef( const char *enumName, const char *names, const int *values, int numValues );

	static void				RegisterEnums( asIScriptEngine *engine );
							// adds the constants to the source of the script classes
	static void				GenerateConstants( idStr &source );

private:
	const char *			enumName;
	const char *			names;
	const int *				values;
	int						numValues;
	const idScriptValueDef *next;

	static const idScriptValueDef *defs;

	static void				GetSorted( idList<const idScriptValueDef *> &list );
	static int				Compare( const idScriptValueDef * const *a, const idScriptValueDef * const *b );
	void					GetNames( idStrList &list ) const;
};

template< int... values >
struct idScriptValues {
	static const int		NUM = sizeof...( values );
	static const int		list[];
};

template< int... values >
const int idScriptValues< values... >::list[] = { values... };

// The functions that every C++ class has. The bool says if it has this one
template< class type, bool exists >
struct idScriptDefaultConstructor {
	static scriptGeneric_t	Get( void ) { return NULL; }
};

template< class type >
struct idScriptDefaultConstructor< type, true > {
	static void				Function( asIScriptGeneric *gen ) { new( gen->GetObject() ) type(); }
	static scriptGeneric_t	Get( void ) { return Function; }
};

template< class type, bool exists >
struct idScriptCopy {
	static scriptGeneric_t	GetConstructor( void ) { return NULL; }
	static scriptGeneric_t	GetAssign( void ) { return NULL; }
	static scriptGeneric_t	GetDestructor( void ) { return NULL; }
};

template< class type >
struct idScriptCopy< type, true > {
	static void				Construct( asIScriptGeneric *gen ) { new( gen->GetObject() ) type( *static_cast<const type *>( gen->GetArgAddress( 0 ) ) ); }
	static void				Assign( asIScriptGeneric *gen ) {
		type *self = static_cast<type *>( gen->GetObject() );
		*self = *static_cast<const type *>( gen->GetArgAddress( 0 ) );
		gen->SetReturnAddress( self );
	}
	static void				Destruct( asIScriptGeneric *gen ) { static_cast<type *>( gen->GetObject() )->~type(); }
	static scriptGeneric_t	GetConstructor( void ) { return Construct; }
	static scriptGeneric_t	GetAssign( void ) { return Assign; }
	static scriptGeneric_t	GetDestructor( void ) { return Destruct; }
};

template< class type >
const scriptTypeInfo_t *Script_GetTypeInfo( void ) {
	// plain data is copied by AngelScript and needs no destructor
	static const bool PLAIN = std::is_trivially_copyable< type >::value;
	static const scriptTypeInfo_t info = {
		sizeof( type ),
		asOBJ_VALUE | asGetTypeTraits< type >() | ( PLAIN ? asOBJ_POD : 0 ),
		idScriptDefaultConstructor< type, std::is_default_constructible< type >::value >::Get(),
		idScriptCopy< type, !PLAIN >::GetConstructor(),
		idScriptCopy< type, !PLAIN >::GetAssign(),
		idScriptCopy< type, !PLAIN >::GetDestructor()
	};
	return &info;
}

#define SCRIPT_TYPE( nameofclass )													\
	struct nameofclass##_scriptMembers {											\
		typedef nameofclass			scriptType_t;									\
		static const scriptMember_t	list[];											\
	};																				\
	const scriptMember_t nameofclass##_scriptMembers::list[] = {

#define SCRIPT_MEMBER( name, member )												\
		{ #name, idScriptVarType< decltype( static_cast<scriptType_t *>( NULL )->member ) >::TYPE, asOFFSET( scriptType_t, member ) },

#define END_SCRIPT_TYPE( nameofclass )												\
		{ NULL, SCRIPT_VAR_BOOL, 0 }												\
	};																				\
	static idScriptTypeDef nameofclass##_scriptType( #nameofclass, #nameofclass, nameofclass##_scriptMembers::list, Script_GetTypeInfo< nameofclass >() );

#define SCRIPT_REFERENCE_TYPE( nameofclass, scriptName )							\
	static idScriptTypeDef nameofclass##_scriptType( #nameofclass, #scriptName, NULL, NULL );

#define SCRIPT_ENUM( nameofenum, ... )												\
	static idScriptValueDef nameofenum##_scriptEnum( #nameofenum, #__VA_ARGS__, idScriptValues< __VA_ARGS__ >::list, idScriptValues< __VA_ARGS__ >::NUM );

#define SCRIPT_CONSTANTS( ... )														\
	static idScriptValueDef SCRIPT_UNIQUE_NAME( scriptConstants_, __LINE__ )( NULL, #__VA_ARGS__, idScriptValues< __VA_ARGS__ >::list, idScriptValues< __VA_ARGS__ >::NUM );

#define SCRIPT_CONSTANT( name, value )												\
	static idScriptValueDef name##_scriptConstant( NULL, #name, idScriptValues< value >::list, 1 );

#endif /* !__SCRIPTTYPES_H__ */
