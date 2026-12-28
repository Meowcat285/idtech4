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

#ifndef __FIELDS_H__
#define __FIELDS_H__

#include "idlib/containers/StrList.h"

/*
===============================================================================

	Fields

	Describe the values that can be edited in something: the keys of an entity
	class, the variables of a script class or the values of a decl. Editors build
	their controls from these lists, so they work for every type without knowing
	it.

	C++ code declares them in tables, which are found by the name of the class:

		FIELD_TABLE( idBobber )
			FIELD(			"height",	FIELD_FLOAT,	"32",	"how far it moves" )
			FIELD_RANGE(	"phase",	FIELD_FLOAT,	"0",	"where in the cycle it starts", 0.0f, 1.0f )
			FIELD_OPTIONS(	"skin",		FIELD_DECL,		"",		"skin of the model", "skin" )
		END_FIELD_TABLE

	If a key is only copied to a variable of the class, KEY at the variable in the
	header does both, see idlib/ReflectionMarks.h.

	Lists can also be put together at runtime, and all values are text like in an
	idDict.

===============================================================================
*/

typedef enum {
	FIELD_BOOL,
	FIELD_INT,
	FIELD_FLOAT,
	FIELD_STRING,
	FIELD_VECTOR,
	FIELD_ANGLES,
	FIELD_COLOR,			// three numbers from 0 to 1
	FIELD_CHOICE,			// one of the options
	FIELD_FLAGS,			// any of the options, separated by spaces, or none
	FIELD_ENTITY,			// name of an entity of the map, the option is the class that it needs to have
	FIELD_DECL,				// name of a decl, the option is the decl type
	FIELD_MODEL,			// a model file, or the entity's own brushes
	FIELD_FILE,				// the options are the extensions
	FIELD_FUNCTION,			// name of a script function
	FIELD_NUMBERS,			// any number of numbers, separated by spaces
	FIELD_PARM,				// changes over time: a number, two like 10 to 20 or the name of a table

	NUM_FIELD_TYPES
} fieldType_t;

// entry of a table in C++ code
typedef struct fieldDef_s {
	const char *			name;			// ends with a * for all keys that start with it, like target*
	fieldType_t				type;
	const char *			defaultValue;
	const char *			description;
	const char *			options;		// separated by semicolons
	float					valueMin;		// there is no range if both are the same
	float					valueMax;
	bool					isList;			// the key can be there more than once
} fieldDef_t;

class idField {
public:
	idStr					name;
	fieldType_t				type;
	idStr					defaultValue;
	idStr					description;
	idStrList				options;
	float					valueMin;
	float					valueMax;
	bool					isList;			// the key can be there more than once, only in decls
	idStr					source;			// name of the class that declared it
	idStr					label;			// what editors show, empty for a readable form of the name
	idStr					group;			// heading in editors, can be empty

							idField( void );
							idField( const fieldDef_t &def, const char *source );

	bool					HasRange( void ) const { return valueMin < valueMax; }
							// true for a key that this field describes
	bool					Matches( const char *key ) const;

	static const char *		TypeName( fieldType_t type );
};

class idFieldList {
public:
	void					Clear( void ) { fields.Clear(); }
	int						Num( void ) const { return fields.Num(); }
	const idField &			operator[]( int index ) const { return fields[ index ]; }
	idField &				operator[]( int index ) { return fields[ index ]; }

							// does nothing and returns false if there is one with this name already, so a class has
							// to come before the ones that it inherits from
	bool					Add( const idField &field );
							// adds the C++ table of a class and its variables with a KEY, returns false if it
							// has none
	bool					AddTable( const char *className );

							// returns -1 if no field describes the key
	int						Find( const char *key ) const;

private:
	idList<idField>			fields;
};

// registers a table while the program starts
class idFieldTable {
public:
							idFieldTable( const char *className, const fieldDef_t *defs );

	static const idFieldTable *Find( const char *className );
							// returns NULL if no row describes the key
	const fieldDef_t *		FindDef( const char *key ) const;

	const char *			className;
	const fieldDef_t *		defs;			// ends with an entry without a name

private:
	const idFieldTable *	next;

	static const idFieldTable *tables;
};

#define FIELD_TABLE( nameofclass )													\
	extern const fieldDef_t nameofclass##_fields[];									\
	static idFieldTable nameofclass##_fieldTable( #nameofclass, nameofclass##_fields );	\
	const fieldDef_t nameofclass##_fields[] = {

#define FIELD( name, type, defaultValue, description )								\
		{ name, type, defaultValue, description, "", 0.0f, 0.0f, false },
#define FIELD_RANGE( name, type, defaultValue, description, valueMin, valueMax )	\
		{ name, type, defaultValue, description, "", valueMin, valueMax, false },
#define FIELD_OPTIONS( name, type, defaultValue, description, options )				\
		{ name, type, defaultValue, description, options, 0.0f, 0.0f, false },
#define FIELD_LIST( name, type, description, options )								\
		{ name, type, "", description, options, 0.0f, 0.0f, true },

#define END_FIELD_TABLE																\
		{ NULL, FIELD_STRING, NULL, NULL, NULL, 0.0f, 0.0f, false }						\
	};

#endif /* !__FIELDS_H__ */
