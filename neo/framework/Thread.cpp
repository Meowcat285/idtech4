/*
===========================================================================

Doom 3 BFG Edition GPL Source Code
Copyright (C) 1993-2012 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 BFG Edition GPL Source Code ("Doom 3 BFG Edition Source Code").

Doom 3 BFG Edition Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 BFG Edition Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 BFG Edition Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 BFG Edition Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 BFG Edition Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "sys/platform.h"
#include "idlib/Lib.h"
#include "framework/Common.h"

#include "framework/Thread.h"

/*
========================
idSysThread::idSysThread
========================
*/
idSysThread::idSysThread() :
		isWorker( false ),
		isRunning( false ),
		isTerminating( false ),
		moreWorkToDo( false ),
		signalWorkerDone( true ) {
	memset( &threadInfo, 0, sizeof( threadInfo ) );
}

/*
========================
idSysThread::~idSysThread
========================
*/
idSysThread::~idSysThread() {
	StopThread( true );
	JoinThread();
}

/*
========================
idSysThread::StartThread
========================
*/
bool idSysThread::StartThread( const char *name_, int stackSize ) {
	if ( isRunning ) {
		return false;
	}

	// clean up the previous thread
	JoinThread();

	name = name_;
	isTerminating = false;
	isRunning = true;

	Sys_CreateThread( ThreadProc, this, threadInfo, name.c_str(), stackSize );
	return true;
}

/*
========================
idSysThread::StartWorkerThread
========================
*/
bool idSysThread::StartWorkerThread( const char *name_, int stackSize ) {
	if ( isRunning ) {
		return false;
	}

	isWorker = true;
	moreWorkToDo = false;
	signalWorkerDone.Clear();
	signalMoreWorkToDo.Clear();

	bool result = StartThread( name_, stackSize );

	signalWorkerDone.Wait( idSysSignal::WAIT_INFINITE );

	return result;
}

/*
========================
idSysThread::StopThread
========================
*/
void idSysThread::StopThread( bool wait ) {
	if ( !isRunning ) {
		return;
	}
	if ( isWorker ) {
		signalMutex.Lock();
		moreWorkToDo = true;
		signalWorkerDone.Clear();
		isTerminating = true;
		signalMoreWorkToDo.Raise();
		signalMutex.Unlock();
	} else {
		isTerminating = true;
	}
	if ( wait ) {
		JoinThread();
	}
}

/*
========================
idSysThread::WaitForThread
========================
*/
void idSysThread::WaitForThread() {
	if ( isWorker ) {
		signalWorkerDone.Wait( idSysSignal::WAIT_INFINITE );
	} else {
		JoinThread();
	}
}

/*
========================
idSysThread::JoinThread
========================
*/
void idSysThread::JoinThread() {
	if ( threadInfo.threadHandle != NULL ) {
		Sys_DestroyThread( threadInfo );
	}
}

/*
========================
idSysThread::SignalWork
========================
*/
void idSysThread::SignalWork() {
	if ( isWorker ) {
		signalMutex.Lock();
		moreWorkToDo = true;
		signalWorkerDone.Clear();
		signalMoreWorkToDo.Raise();
		signalMutex.Unlock();
	}
}

/*
========================
idSysThread::IsWorkDone
========================
*/
bool idSysThread::IsWorkDone() {
	// a timeout of 0 will return immediately with true if signaled
	return isWorker && signalWorkerDone.Wait( 0 );
}

/*
========================
idSysThread::ThreadProc
========================
*/
int idSysThread::ThreadProc( void *parms ) {
	idSysThread *thread = static_cast<idSysThread *>( parms );
	int retVal = 0;

	try {
		if ( thread->isWorker ) {
			for ( ; ; ) {
				thread->signalMutex.Lock();
				if ( thread->moreWorkToDo ) {
					thread->moreWorkToDo = false;
					thread->signalMoreWorkToDo.Clear();
					thread->signalMutex.Unlock();
				} else {
					thread->signalWorkerDone.Raise();
					thread->signalMutex.Unlock();
					thread->signalMoreWorkToDo.Wait( idSysSignal::WAIT_INFINITE );
					continue;
				}

				if ( thread->isTerminating ) {
					break;
				}

				retVal = thread->Run();
			}
		} else {
			retVal = thread->Run();
		}
	} catch ( idException &ex ) {
		// Only the main thread can recover from errors, so terminate the whole process. This doesn't
		// call exit(), because that would destroy what the other threads are still using.
		Sys_Printf( "Fatal error in thread %s: %s\n", thread->GetName(), ex.error );
		fflush( NULL );
		_Exit( EXIT_FAILURE );
	}

	thread->isRunning = false;
	if ( thread->isWorker ) {
		thread->signalWorkerDone.Raise();
	}

	return retVal;
}

/*
========================
idSysThread::Run
========================
*/
int idSysThread::Run() {
	// The Run() is not pure virtual because on destruction of a derived class
	// the virtual function pointer will be set to NULL before the idSysThread
	// destructor actually stops the thread.
	return 0;
}
