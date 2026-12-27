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

#ifndef __SCRIPTTHREAD_H__
#define __SCRIPTTHREAD_H__

class asIScriptContext;
class asIScriptFunction;
class asIScriptObject;
class idEntity;
class idScriptStateBuffer;

/*
===============================================================================

	Script thread

	A script function that can wait. It runs until it waits for something or
	ends, and is continued in a later frame. Threads that run a function of an
	entity end when the entity is removed.

	The states of actors are manual threads: the actor runs them when it thinks,
	and not the script system.

===============================================================================
*/

class idScriptThread {
public:
							idScriptThread( int threadNum, asIScriptFunction *function, asIScriptObject *object, int ownerId, const char *name );
							idScriptThread( void );		// followed by Restore() and SetObject()
							~idScriptThread( void );

							// without the object and the running functions, see idScriptStateWriter
	void					Save( idScriptStateBuffer *file ) const;
	void					Restore( idScriptStateBuffer *file );
	void					SetObject( asIScriptObject *object );
							// runs from the start again and doesn't wait for anything
	void					Start( asIScriptFunction *function );

	int						GetThreadNum( void ) const { return threadNum; }
	int						GetOwnerId( void ) const { return ownerId; }
	const char *			GetName( void ) const { return name.c_str(); }
	asIScriptContext *		GetContext( void ) const { return context; }
	asIScriptObject *		GetObject( void ) const { return object; }
	bool					IsDying( void ) const { return dying; }
	bool					IsManual( void ) const { return manual; }
	void					SetManual( bool manual ) { this->manual = manual; }

	bool					IsReady( void );
	void					Execute( void );
	void					End( void );

	void					WaitMS( int time );
	void					WaitForEntity( idEntity *ent );
	void					WaitForThread( int num );
	void					ObjectMoveDone( idEntity *ent );

	idStr					GetStatus( void ) const;

private:
	int						threadNum;			// more than 0
	idStr					name;
	int						ownerId;			// spawn id of the entity, or 0
	asIScriptObject *		object;
	asIScriptContext *		context;
	bool					dying;
	bool					manual;				// only runs when idScriptSystem::RunThread is called

	int						waitingUntil;
	int						waitingForEntity;	// spawn id, or 0
	int						waitingForThread;	// or 0
};

#endif /* !__SCRIPTTHREAD_H__ */
