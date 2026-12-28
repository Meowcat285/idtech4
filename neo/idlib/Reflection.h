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

#ifndef __REFLECTION_H__
#define __REFLECTION_H__

#include <new>
#include <type_traits>

#include "idlib/Fields.h"
#include "idlib/ReflectionMarks.h"
#include "idlib/Str.h"
#include "idlib/containers/List.h"
#include "idlib/math/Angles.h"
#include "idlib/math/Vector.h"

/*
===============================================================================

	Registry of types

	Describes C++ classes and enums at runtime. It's plain data, and what reads it
	doesn't depend on how it was made: sys/cmake/reflect.py writes it from the marks
	in idlib/ReflectionMarks.h.

	The engine and the game library each have a registry with their own types.

===============================================================================
*/

typedef enum {
	MEMBER_BOOL,
	MEMBER_INT,
	MEMBER_FLOAT,
	MEMBER_STRING,
	MEMBER_VECTOR,
	MEMBER_ANGLES,
	MEMBER_OTHER				// can only be saved
} memberType_t;

struct savedType_s;				// how the game library saves a type, see game/gamesys/SavedTypes.h

typedef struct typeMember_s {
	const char *			name;
	memberType_t			type;
	int						offset;				// from the start of the object. For entity classes from their idClass
	bool					inScripts;
	const fieldDef_t *		key;				// NULL if it doesn't get its value from a key
	const savedType_s *		saved;				// NULL if it isn't in savegames
} typeMember_t;

typedef struct enumValue_s {
	const char *			name;
	int						value;
} enumValue_t;

// what C++ does with an object
typedef struct typeFunctions_s {
	int						size;
	bool					isPlain;			// can be copied like memory
	void					( *construct )( void *object );	// NULL without a default constructor
	void					( *copy )( void *object, const void *other );
	void					( *assign )( void *object, const void *other );
	void					( *destruct )( void *object );
} typeFunctions_t;

typedef enum {
	TYPE_ENTITY,								// a class that inherits from idClass
	TYPE_DECL,									// a decl type
	TYPE_SCRIPT,								// a type that scripts can use
	TYPE_SCRIPT_CONSTANTS						// an enum of which scripts only get the values
} typeUse_t;

class idTypeDescription {
public:
							// These add it to the registry, and are for global variables. The lists end with an
							// entry without a name
							idTypeDescription( const char *name, typeUse_t use, const typeMember_t *members, const typeFunctions_t *functions );
							idTypeDescription( const char *name, typeUse_t use, const enumValue_t *values );

	const char *			name;
	typeUse_t				use;
	const typeMember_t *	members;			// NULL for an enum
	const typeFunctions_t *	functions;			// NULL for entity classes, decls and enums
	const enumValue_t *		values;				// NULL for a class

	bool					IsEnum( void ) const { return values != NULL; }

							// returns NULL if there is no type with this name
	static const idTypeDescription *Find( const char *name );
							// all types, sorted by name
	static void				GetTypes( idList<const idTypeDescription *> &list );

private:
	const idTypeDescription *next;

	static const idTypeDescription *types;

	static int				Compare( const idTypeDescription * const *a, const idTypeDescription * const *b );
};

ID_INLINE void *Type_GetMember( void *object, const typeMember_t &member ) {
	return static_cast<byte *>( object ) + member.offset;
}

ID_INLINE const void *Type_GetMember( const void *object, const typeMember_t &member ) {
	return static_cast<const byte *>( object ) + member.offset;
}

							// sets a member from the text of a key. The type can't be MEMBER_OTHER
void						Type_SetMember( void *object, const typeMember_t &member, const char *text );

							// returns what describes this key of a class, a member or a row in its FIELD_TABLE,
							// or NULL. Doesn't look in the classes that it inherits from
const fieldDef_t *			Type_FindKey( const char *className, const char *key );

/*
===============================================================================

	For the generated code

===============================================================================
*/

template< class type, bool isDescribed >
constexpr memberType_t Type_GetMemberType( void ) {
	if constexpr( std::is_same_v< type, bool > ) {
		return MEMBER_BOOL;
	} else if constexpr( std::is_same_v< type, int > ) {
		return MEMBER_INT;
	} else if constexpr( std::is_same_v< type, float > ) {
		return MEMBER_FLOAT;
	} else if constexpr( std::is_same_v< type, idStr > ) {
		return MEMBER_STRING;
	} else if constexpr( std::is_same_v< type, idVec3 > ) {
		return MEMBER_VECTOR;
	} else if constexpr( std::is_same_v< type, idAngles > ) {
		return MEMBER_ANGLES;
	} else {
		static_assert( !isDescribed, "variables for scripts or with a key have to be of the type bool, int, float, idStr, idVec3 or idAngles" );
		return MEMBER_OTHER;
	}
}

template< class type >
constexpr fieldType_t Type_GetFieldType( void ) {
	switch( Type_GetMemberType< type, true >() ) {
	case MEMBER_BOOL :		return FIELD_BOOL;
	case MEMBER_INT :		return FIELD_INT;
	case MEMBER_FLOAT :		return FIELD_FLOAT;
	case MEMBER_VECTOR :	return FIELD_VECTOR;
	case MEMBER_ANGLES :	return FIELD_ANGLES;
	default :				return FIELD_STRING;
	}
}

// offsetof is only for simple structs. There is no object at this address, it's only used to calculate
#define TYPE_FAKE_OBJECT				reinterpret_cast<type_t *>( 0x10000 )

// an entry of idTypeMembers<type>::list, where type_t is the class and base_t what the offset is from
#define TYPE_MEMBER( name, member, inScripts, key, saved )												\
	{ #name, Type_GetMemberType< decltype( TYPE_FAKE_OBJECT->member ), inScripts >(),					\
		static_cast<int>( reinterpret_cast<const byte *>( &TYPE_FAKE_OBJECT->member )					\
			- reinterpret_cast<const byte *>( static_cast<base_t *>( TYPE_FAKE_OBJECT ) ) ),			\
		inScripts, key, saved }

#define TYPE_SAVED( member )			Type_GetSavedType< decltype( TYPE_FAKE_OBJECT->member ) >()

template< class type >
void ( *Type_GetConstructor( void ) )( void *object ) {
	if constexpr( std::is_default_constructible_v< type > ) {
		return []( void *object ) { new( object ) type(); };
	} else {
		return NULL;
	}
}

template< class type >
const typeFunctions_t *Type_GetFunctions( void ) {
	static const typeFunctions_t functions = {
		.size = sizeof( type ),
		.isPlain = std::is_trivially_copyable_v< type >,
		.construct = Type_GetConstructor< type >(),
		.copy = []( void *object, const void *other ) { new( object ) type( *static_cast<const type *>( other ) ); },
		.assign = []( void *object, const void *other ) { *static_cast<type *>( object ) = *static_cast<const type *>( other ); },
		.destruct = []( void *object ) { static_cast<type *>( object )->~type(); }
	};
	return &functions;
}

#endif /* !__REFLECTION_H__ */
