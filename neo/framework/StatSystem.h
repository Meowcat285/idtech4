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

#ifndef __STATSYSTEM_H__
#define __STATSYSTEM_H__

#include "framework/Common.h"

/*
===============================================================================

	Groups of statistics that can be shown on the screen, like in Unreal.

	Enter "stat <name>" in the console to show a group, and again to hide it. Several
	can be shown at once. The cvar com_stats has the names of those that are shown.

	A group is declared by a static variable, next to the code that has the numbers:

		static idStatGroup stat_lifts( "lifts", "how many lifts move" );

		if ( stat_lifts.IsShown() ) {
			common->ShowDebugStat( "Lifts", "moving", "%i", numMoving );
		}

	Or with a function that is called once for each picture while the group is shown:

		static idStatGroup stat_lifts( "lifts", "how many lifts move", ShowLifts );

	Like with CVars, the engine and the game library each have their own list of
	groups, and idStatGroup::staticGroups has to be defined in both.

===============================================================================
*/

typedef void (*statFunction_t)( void );

class idStatGroup {
public:
							// Only for static variables. Registers it later, with RegisterStaticGroups
							idStatGroup( const char *name, const char *description, statFunction_t function = NULL );
							// For groups that come and go. Has to be registered with statSystem->Register
							struct dynamic_t {};
							idStatGroup( dynamic_t, const char *name, const char *description );

	const char *			GetName( void ) const { return name; }
	const char *			GetDescription( void ) const { return description; }

							// doesn't change during a frame
	bool					IsShown( void ) const { return shown; }

							// Registers all groups of the engine or of the game library
	static void				RegisterStaticGroups( void );
							// before the game library is unloaded
	static void				UnregisterStaticGroups( void );

private:
	friend class			idStatSystemLocal;

	const char *			name;
	const char *			description;
	statFunction_t			function;
	bool					shown;
	idStatGroup *			next;

	static idStatGroup *	staticGroups;
};

class idStatSystem {
public:
	virtual					~idStatSystem( void ) {}

	virtual void			Init( void ) = 0;

							// Returns false if there is another group with this name.
	virtual bool			Register( idStatGroup *group ) = 0;
	virtual void			Unregister( idStatGroup *group ) = 0;

							// Changes com_stats, so it also works for a group that is registered later.
	virtual void			SetShown( const char *name, bool shown ) = 0;
	virtual bool			IsShown( const char *name ) const = 0;

							// At the start of a frame. From then on, IsShown of the groups has the values of com_stats.
	virtual void			BeginFrame( void ) = 0;
							// For each picture, calls the functions of the groups that are shown.
	virtual void			ShowStats( void ) = 0;
};

extern idStatSystem *		statSystem;

ID_INLINE idStatGroup::idStatGroup( const char *name, const char *description, statFunction_t function ) {
	this->name = name;
	this->description = description;
	this->function = function;
	shown = false;
	next = staticGroups;
	staticGroups = this;
}

ID_INLINE idStatGroup::idStatGroup( dynamic_t, const char *name, const char *description ) {
	this->name = name;
	this->description = description;
	function = NULL;
	shown = false;
	next = NULL;
}

ID_INLINE void idStatGroup::RegisterStaticGroups( void ) {
	for ( idStatGroup *group = staticGroups; group; group = group->next ) {
		if ( !statSystem->Register( group ) ) {
			common->Warning( "there are two groups of statistics with the name '%s'", group->name );
		}
	}
}

ID_INLINE void idStatGroup::UnregisterStaticGroups( void ) {
	for ( idStatGroup *group = staticGroups; group; group = group->next ) {
		statSystem->Unregister( group );
	}
}

#endif /* !__STATSYSTEM_H__ */
