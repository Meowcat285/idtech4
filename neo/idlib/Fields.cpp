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

#include "sys/platform.h"
#include "idlib/Fields.h"
#include "idlib/Reflection.h"

const idFieldTable *idFieldTable::tables = NULL;

/*
================
idField::idField
================
*/
idField::idField( void ) {
	type		= FIELD_STRING;
	valueMin	= 0.0f;
	valueMax	= 0.0f;
	isList		= false;
}

/*
================
idField::idField
================
*/
idField::idField( const fieldDef_t &def, const char *source ) {
	const char *start, *end;

	name			= def.name;
	type			= def.type;
	defaultValue	= def.defaultValue;
	description		= def.description;
	valueMin		= def.valueMin;
	valueMax		= def.valueMax;
	isList			= def.isList;
	this->source	= source;

	for( start = def.options; *start; start = *end ? end + 1 : end ) {
		for( end = start; *end && *end != ';'; end++ ) {
		}
		options.Append( idStr( start, 0, end - start ) );
	}
}

/*
================
MatchesName
================
*/
static bool MatchesName( const char *name, const char *key ) {
	const int length = idStr::Length( name );

	if ( length && name[ length - 1 ] == '*' ) {
		return idStr::Icmpn( name, key, length - 1 ) == 0;
	}
	return idStr::Icmp( name, key ) == 0;
}

/*
================
idField::Matches
================
*/
bool idField::Matches( const char *key ) const {
	return MatchesName( name, key );
}

/*
================
idField::TypeName
================
*/
const char *idField::TypeName( fieldType_t type ) {
	static const char *names[ NUM_FIELD_TYPES ] = {
		"bool", "int", "float", "string", "vector", "angles", "color", "choice", "flags", "entity", "decl", "model", "file", "function", "numbers", "parm"
	};

	return ( type >= 0 && type < NUM_FIELD_TYPES ) ? names[ type ] : "unknown";
}

/*
================
idFieldList::Add
================
*/
bool idFieldList::Add( const idField &field ) {
	int i;

	for( i = 0; i < fields.Num(); i++ ) {
		if ( fields[ i ].name.Icmp( field.name ) == 0 ) {
			return false;
		}
	}
	fields.Append( field );
	return true;
}

/*
================
idFieldList::AddTable
================
*/
bool idFieldList::AddTable( const char *className ) {
	bool found = false;

	const idFieldTable *table = idFieldTable::Find( className );
	if ( table ) {
		for( const fieldDef_t *def = table->defs; def->name; def++ ) {
			Add( idField( *def, className ) );
		}
		found = true;
	}

	const idTypeDescription *type = idTypeDescription::Find( className );
	if ( type && type->members ) {
		for( const typeMember_t *member = type->members; member->name; member++ ) {
			if ( member->key ) {
				Add( idField( *member->key, className ) );
				found = true;
			}
		}
	}
	return found;
}

/*
================
idFieldList::Find
================
*/
int idFieldList::Find( const char *key ) const {
	int i;

	// a field with exactly this name is better than one for all keys that start with something
	for( i = 0; i < fields.Num(); i++ ) {
		if ( fields[ i ].name.Icmp( key ) == 0 ) {
			return i;
		}
	}
	for( i = 0; i < fields.Num(); i++ ) {
		if ( fields[ i ].Matches( key ) ) {
			return i;
		}
	}
	return -1;
}

/*
================
idFieldTable::idFieldTable
================
*/
idFieldTable::idFieldTable( const char *className, const fieldDef_t *defs ) {
	this->className	= className;
	this->defs		= defs;
	next			= tables;
	tables			= this;
}

/*
================
idFieldTable::Find
================
*/
const idFieldTable *idFieldTable::Find( const char *className ) {
	const idFieldTable *table;

	for( table = tables; table; table = table->next ) {
		if ( idStr::Cmp( table->className, className ) == 0 ) {
			return table;
		}
	}
	return NULL;
}

/*
================
idFieldTable::FindDef
================
*/
const fieldDef_t *idFieldTable::FindDef( const char *key ) const {
	const fieldDef_t *def;

	// a row with exactly this name is better than one for all keys that start with something
	for( def = defs; def->name; def++ ) {
		if ( idStr::Icmp( def->name, key ) == 0 ) {
			return def;
		}
	}
	for( def = defs; def->name; def++ ) {
		if ( MatchesName( def->name, key ) ) {
			return def;
		}
	}
	return NULL;
}
