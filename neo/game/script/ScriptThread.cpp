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
#include <angelscript.h>

#include "gamesys/SysCvar.h"
#include "Entity.h"
#include "Game_local.h"
#include "script/ScriptState.h"
#include "script/ScriptThread.h"

/*
================
idScriptThread::idScriptThread
================
*/
idScriptThread::idScriptThread( int threadNum, asIScriptFunction *function, asIScriptObject *object, int ownerId, const char *name ) {
	this->threadNum = threadNum;
	this->name = name;
	this->ownerId = ownerId;
	this->object = NULL;
	dying = false;
	manual = false;
	context = gameLocal.scriptSystem.AllocContext();
	SetObject( object );
	Start( function );
}

/*
================
idScriptThread::idScriptThread
================
*/
idScriptThread::idScriptThread( void ) {
	threadNum = 0;
	ownerId = 0;
	object = NULL;
	dying = false;
	manual = false;
	waitingUntil = 0;
	waitingForEntity = 0;
	waitingForThread = 0;
	context = gameLocal.scriptSystem.AllocContext();
}

/*
================
idScriptThread::Save
================
*/
void idScriptThread::Save( idScriptStateBuffer *file ) const {
	file->WriteInt( threadNum );
	file->WriteString( name );
	file->WriteInt( ownerId );
	file->WriteBool( manual );
	file->WriteInt( waitingUntil );
	file->WriteInt( waitingForEntity );
	file->WriteInt( waitingForThread );
}

/*
================
idScriptThread::Restore
================
*/
void idScriptThread::Restore( idScriptStateBuffer *file ) {
	file->ReadInt( threadNum );
	file->ReadString( name );
	file->ReadInt( ownerId );
	file->ReadBool( manual );
	file->ReadInt( waitingUntil );
	file->ReadInt( waitingForEntity );
	file->ReadInt( waitingForThread );
}

/*
================
idScriptThread::SetObject
================
*/
void idScriptThread::SetObject( asIScriptObject *object ) {
	this->object = object;
	if ( object ) {
		object->AddRef();
	}
}

/*
================
idScriptThread::Start
================
*/
void idScriptThread::Start( asIScriptFunction *function ) {
	waitingUntil = 0;
	waitingForEntity = 0;
	waitingForThread = 0;
	context->Prepare( function );
	if ( object ) {
		context->SetObject( object );
	}
}

/*
================
idScriptThread::~idScriptThread
================
*/
idScriptThread::~idScriptThread( void ) {
	context->Abort();
	gameLocal.scriptSystem.FreeContext( context );
	if ( object ) {
		object->Release();
	}
}

/*
================
idScriptThread::IsReady
================
*/
bool idScriptThread::IsReady( void ) {
	if ( dying || gameLocal.time < waitingUntil ) {
		return false;
	}
	if ( context->GetState() == asEXECUTION_ACTIVE ) {
		// it is running right now, and called something that wants to run it
		return false;
	}
	if ( waitingForThread ) {
		if ( gameLocal.scriptSystem.GetThread( waitingForThread ) ) {
			return false;
		}
		waitingForThread = 0;
	}
	if ( waitingForEntity ) {
		const int entityNum = waitingForEntity & ( MAX_GENTITIES - 1 );
		if ( gameLocal.entities[ entityNum ] && gameLocal.GetSpawnId( gameLocal.entities[ entityNum ] ) == waitingForEntity ) {
			return false;
		}
		// the entity was removed
		waitingForEntity = 0;
	}
	return true;
}

/*
================
idScriptThread::Execute
================
*/
void idScriptThread::Execute( void ) {
	if ( gameLocal.scriptSystem.Execute( context ) != asEXECUTION_SUSPENDED ) {
		dying = true;
	}
}

/*
================
idScriptThread::End

The thread is deleted at the end of the frame, because it may be running right now
================
*/
void idScriptThread::End( void ) {
	dying = true;
	context->Abort();
}

/*
================
idScriptThread::WaitMS
================
*/
void idScriptThread::WaitMS( int time ) {
	waitingUntil = gameLocal.time + time;
	context->Suspend();
}

/*
================
idScriptThread::WaitForEntity
================
*/
void idScriptThread::WaitForEntity( idEntity *ent ) {
	waitingForEntity = gameLocal.GetSpawnId( ent );
	context->Suspend();
}

/*
================
idScriptThread::WaitForThread
================
*/
void idScriptThread::WaitForThread( int num ) {
	waitingForThread = num;
	context->Suspend();
}

/*
================
idScriptThread::ObjectMoveDone
================
*/
void idScriptThread::ObjectMoveDone( idEntity *ent ) {
	if ( waitingForEntity == gameLocal.GetSpawnId( ent ) ) {
		waitingForEntity = 0;
	}
}

/*
================
idScriptThread::GetStatus
================
*/
idStr idScriptThread::GetStatus( void ) const {
	if ( dying ) {
		return "ended";
	}
	if ( waitingForEntity ) {
		const idEntity *ent = gameLocal.entities[ waitingForEntity & ( MAX_GENTITIES - 1 ) ];
		return va( "waiting for '%s'", ent ? ent->GetName() : "a removed entity" );
	}
	if ( waitingForThread ) {
		return va( "waiting for thread %d", waitingForThread );
	}
	if ( waitingUntil > gameLocal.time ) {
		return va( "waiting for %.2f seconds", MS2SEC( waitingUntil - gameLocal.time ) );
	}
	return "running";
}
