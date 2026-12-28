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

#ifndef __REFLECTIONMARKS_H__
#define __REFLECTIONMARKS_H__

/*
===============================================================================

	Marks for the types that the engine describes at runtime

	The marks are only for sys/cmake/reflect.py, which runs during the build. It
	writes a C++ file that adds the types to the registry in idlib/Reflection.h. For
	the compiler, the marks are empty. They only work in headers.

	A class or struct that scripts can use, with the variables that they get:

		SCRIPT_TYPE
		typedef struct trace_s {
			SCRIPT_VAR float		fraction;
			idMat3					endAxis;		// scripts can't use this one

			SCRIPT_VARS_INSIDE( point, normal )
			contactInfo_t			c;				// scripts use c.point as point
		} trace_t;

	The default constructor, the copy constructor, the assignment and the destructor
	come from C++. SCRIPT_CONSTRUCTOR in game/script/ScriptWrapper.h adds others.

	Entity classes only need marks at their variables, because scripts have all of
	these classes. The classes that inherit from the class have the variables too:

		class idBobber : public idEntity {
		public:
			CLASS_PROTOTYPE( idBobber );

			SCRIPT_VAR float		height;

	Variables can be of the type bool, int, float, idStr, idVec3 or idAngles.

	The values of an enum are found without marks:

		SCRIPT_ENUM
		typedef enum {
			MOOD_CALM,
			NOT_IN_SCRIPTS MOOD_INTERNAL,
			NUM_MOODS								// left out because of its name
		} mood_t;

	SCRIPT_ENUM is a type of its own in scripts. With SCRIPT_ENUM_CONSTANTS, scripts
	only get the values, as ints.

	Variables of an entity class or a decl can get their value from a key. Entities
	have it before the Spawn function of the class runs. The comment behind the
	variable is the description in the editor:

		KEY( "height", "16" )
		float					height;			// how far it moves up and down

		KEY_RANGE( "phase", "0", 0.0f, 1.0f )
		float					phase;			// where in the cycle it starts

		KEY_OPTIONS( "snd_top", FIELD_DECL, "", "sound" )
		idStr					topSound;		// played at the top

	The values of an enum with KEY_ENUM can be the value of a key. Their names are
	lower case and without the words that all of them start with, here calm and angry:

		KEY_ENUM
		typedef enum {
			MOOD_CALM,
			MOOD_ANGRY,
			NUM_MOODS
		} mood_t;

		KEY( "mood", "calm" )
		mood_t					mood;			// how it treats strangers

	Decls can also have an idStrList, for keys that can be there more than once. A
	struct with keys is for a block of a decl, see idDeclBlock::SetMembers.

	Keys without a variable are in a FIELD_TABLE, see idlib/Fields.h.

	SAVE_MEMBERS in front of an entity class puts all its variables in savegames,
	but not those of the classes that it inherits from:

		SAVE_MEMBERS
		class idBobber : public idEntity {
		public:
			CLASS_PROTOTYPE( idBobber );

		private:
			float				height;
			NOT_SAVED qhandle_t	lightHandle;	// made again by Restore

	Save and Restore are only needed for what this can't do. They run afterwards, so
	Restore can use the variables. The compiler reports types that can't be saved.

===============================================================================
*/

#define SCRIPT_TYPE
#define SCRIPT_VAR
#define SCRIPT_VARS_INSIDE( ... )
#define SCRIPT_ENUM
#define SCRIPT_ENUM_CONSTANTS
#define NOT_IN_SCRIPTS
#define KEY_ENUM
#define KEY( name, defaultValue )
#define KEY_RANGE( name, defaultValue, valueMin, valueMax )
#define KEY_OPTIONS( name, type, defaultValue, options )
#define SAVE_MEMBERS
#define NOT_SAVED

// the generated code gets access to private variables with this
template< class type > struct idTypeMembers;
#define TYPE_MEMBERS_FRIEND				template< class memberClass > friend struct idTypeMembers

#endif /* !__REFLECTIONMARKS_H__ */
