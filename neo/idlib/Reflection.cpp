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
#include "idlib/Reflection.h"

const idTypeDescription *idTypeDescription::types = NULL;

/*
================
idTypeDescription::idTypeDescription
================
*/
idTypeDescription::idTypeDescription( const char *name, typeUse_t use, const typeMember_t *members, const typeFunctions_t *functions ) {
	this->name = name;
	this->use = use;
	this->members = members;
	this->functions = functions;
	values = NULL;
	next = types;
	types = this;
}

/*
================
idTypeDescription::idTypeDescription
================
*/
idTypeDescription::idTypeDescription( const char *name, typeUse_t use, const enumValue_t *values ) {
	this->name = name;
	this->use = use;
	this->values = values;
	members = NULL;
	functions = NULL;
	next = types;
	types = this;
}

/*
================
idTypeDescription::Find
================
*/
const idTypeDescription *idTypeDescription::Find( const char *name ) {
	for( const idTypeDescription *type = types; type; type = type->next ) {
		if ( idStr::Cmp( type->name, name ) == 0 ) {
			return type;
		}
	}
	return NULL;
}

/*
================
idTypeDescription::Compare
================
*/
int idTypeDescription::Compare( const idTypeDescription * const *a, const idTypeDescription * const *b ) {
	return idStr::Cmp( ( *a )->name, ( *b )->name );
}

/*
================
idTypeDescription::GetTypes

The order that they were added in depends on the compiler
================
*/
void idTypeDescription::GetTypes( idList<const idTypeDescription *> &list ) {
	list.Clear();
	for( const idTypeDescription *type = types; type; type = type->next ) {
		list.Append( type );
	}
	list.Sort( Compare );
}
