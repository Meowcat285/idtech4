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
#include "idlib/containers/List.h"
#include "idlib/containers/StrList.h"
#include "framework/CmdSystem.h"
#include "framework/Common.h"
#include "framework/CVarSystem.h"

#include "framework/StatSystem.h"

static idCVar com_stats( "com_stats", "", CVAR_SYSTEM | CVAR_ARCHIVE | CVAR_NOCHEAT, "names of the groups of statistics that are shown, with spaces between them. The command stat changes it" );

idStatGroup *	idStatGroup::staticGroups = NULL;

class idStatSystemLocal : public idStatSystem {
public:
	virtual void			Init( void );
	virtual bool			Register( idStatGroup *group );
	virtual void			Unregister( idStatGroup *group );
	virtual void			SetShown( const char *name, bool shown );
	virtual bool			IsShown( const char *name ) const;
	virtual void			BeginFrame( void );
	virtual void			ShowStats( void );

private:
	idList<idStatGroup *>	groups;				// sorted by name

	idStatGroup *			Find( const char *name ) const;
	void					List( void ) const;

	static void				GetShownNames( idStrList &names );
	static void				Stat_f( const idCmdArgs &args );
	static void				ArgCompletion_Stat( const idCmdArgs &args, void(*callback)( const char *s ) );
};

static idStatSystemLocal	statSystemLocal;
idStatSystem *				statSystem = &statSystemLocal;

/*
================
idStatSystemLocal::Init
================
*/
void idStatSystemLocal::Init( void ) {
	cmdSystem->AddCommand( "stat", Stat_f, CMD_FL_SYSTEM, "shows or hides groups of statistics: stat <name>. Without a name it lists them, and 'stat none' hides all", ArgCompletion_Stat );
	idStatGroup::RegisterStaticGroups();
}

/*
================
idStatSystemLocal::Find
================
*/
idStatGroup *idStatSystemLocal::Find( const char *name ) const {
	for ( int i = 0; i < groups.Num(); i++ ) {
		if ( idStr::Icmp( groups[i]->name, name ) == 0 ) {
			return groups[i];
		}
	}
	return NULL;
}

/*
================
idStatSystemLocal::Register
================
*/
bool idStatSystemLocal::Register( idStatGroup *group ) {
	int i;

	if ( Find( group->name ) ) {
		return false;
	}
	// the order of the source files is up to the linker
	for ( i = 0; i < groups.Num() && idStr::Icmp( groups[i]->name, group->name ) < 0; i++ ) {
	}
	groups.Insert( group, i );
	com_stats.SetModified();
	return true;
}

/*
================
idStatSystemLocal::Unregister

The name stays in com_stats, so that the group is shown again if it comes back
================
*/
void idStatSystemLocal::Unregister( idStatGroup *group ) {
	group->shown = false;
	groups.Remove( group );
}

/*
================
idStatSystemLocal::GetShownNames
================
*/
void idStatSystemLocal::GetShownNames( idStrList &names ) {
	idCmdArgs args( com_stats.GetString(), false );

	names.Clear();
	for ( int i = 0; i < args.Argc(); i++ ) {
		names.Append( args.Argv( i ) );
	}
}

/*
================
idStatSystemLocal::IsShown
================
*/
bool idStatSystemLocal::IsShown( const char *name ) const {
	idStrList names;

	GetShownNames( names );
	for ( int i = 0; i < names.Num(); i++ ) {
		if ( names[i].Icmp( name ) == 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
idStatSystemLocal::SetShown
================
*/
void idStatSystemLocal::SetShown( const char *name, bool shown ) {
	idStrList	names;
	idStr		value;

	GetShownNames( names );
	if ( shown ) {
		names.Append( name );
	}
	for ( int i = 0; i < names.Num(); i++ ) {
		// also leaves out the old one if it is added again
		if ( names[i].Icmp( name ) != 0 || ( shown && i == names.Num() - 1 ) ) {
			value += value.Length() ? " " : "";
			value += names[i];
		}
	}
	com_stats.SetString( value );
}

/*
================
idStatSystemLocal::BeginFrame
================
*/
void idStatSystemLocal::BeginFrame( void ) {
	if ( !com_stats.IsModified() ) {
		return;
	}
	com_stats.ClearModified();
	for ( int i = 0; i < groups.Num(); i++ ) {
		groups[i]->shown = IsShown( groups[i]->name );
	}
}

/*
================
idStatSystemLocal::ShowStats
================
*/
void idStatSystemLocal::ShowStats( void ) {
	for ( int i = 0; i < groups.Num(); i++ ) {
		if ( groups[i]->shown && groups[i]->function ) {
			groups[i]->function();
		}
	}
}

/*
================
idStatSystemLocal::List
================
*/
void idStatSystemLocal::List( void ) const {
	for ( int i = 0; i < groups.Num(); i++ ) {
		common->Printf( "%c %-16s %s\n", IsShown( groups[i]->name ) ? '*' : ' ', groups[i]->name, groups[i]->description );
	}
	common->Printf( "'stat <name>' shows or hides one, 'stat none' hides all. Those with a * are shown.\n" );
}

/*
================
idStatSystemLocal::Stat_f
================
*/
void idStatSystemLocal::Stat_f( const idCmdArgs &args ) {
	if ( args.Argc() < 2 ) {
		statSystemLocal.List();
		return;
	}
	for ( int i = 1; i < args.Argc(); i++ ) {
		const char *name = args.Argv( i );
		const idStatGroup *group = statSystemLocal.Find( name );

		if ( group ) {
			statSystemLocal.SetShown( group->name, !statSystemLocal.IsShown( group->name ) );
		} else if ( idStr::Icmp( name, "none" ) == 0 ) {
			com_stats.SetString( "" );
		} else {
			common->Printf( "there are no statistics '%s'. 'stat' without a name lists all\n", name );
		}
	}
}

/*
================
idStatSystemLocal::ArgCompletion_Stat
================
*/
void idStatSystemLocal::ArgCompletion_Stat( const idCmdArgs &args, void(*callback)( const char *s ) ) {
	for ( int i = 0; i < statSystemLocal.groups.Num(); i++ ) {
		callback( va( "%s %s", args.Argv( 0 ), statSystemLocal.groups[i]->name ) );
	}
	callback( va( "%s none", args.Argv( 0 ) ) );
}
