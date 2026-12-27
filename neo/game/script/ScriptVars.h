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

#include "idlib/Reflection.h"

/*
===============================================================================

	Variables of C++ entity classes that scripts can use like their own

	They are marked with SCRIPT_VAR in the class, see idlib/ReflectionMarks.h, and the
	script class gets a property for each.

	SCRIPT_MIXIN( idBobber ) adds what the script code "mixin class idBobber_Script"
	contains to the script class, for functions that are easier to write as a script.

===============================================================================
*/

class asIScriptEngine;
class idEntity;
class idRestoreGame;
class idSaveGame;

// These handle the variables that are marked in this class, but not those of the classes that it inherits from
void						Script_ClearVars( const char *className, idEntity *ent );
void						Script_SaveVars( const char *className, const idEntity *ent, idSaveGame *savefile );
void						Script_RestoreVars( const char *className, idEntity *ent, idRestoreGame *savefile );

void						Script_RegisterVars( asIScriptEngine *engine );
							// adds the properties to the source of the script class
void						Script_GenerateVars( const char *className, idStr &source );

const char *				Script_VarTypeName( memberType_t type );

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

#define SCRIPT_MIXIN( nameofclass )													\
	static idScriptMixin nameofclass##_scriptMixin( #nameofclass );

#endif /* !__SCRIPTVARS_H__ */
