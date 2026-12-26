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
#ifndef __THREAD_H__
#define __THREAD_H__

#include <atomic>

#include "idlib/Str.h"
#include "sys/sys_public.h"

/*
===============================================================================

	Threads and what they need to work together.

	This is part of the engine and not of idLib, because the game library can't use it.

===============================================================================
*/

/*
================================================
idSysMutex provides a C++ wrapper to the low level system mutex functions.  A mutex is an
object that can only be locked by one thread at a time.  It's used to prevent two threads
from accessing the same piece of data simultaneously. The thread that locked it can lock it
again, and has to unlock it as often.
================================================
*/
class idSysMutex {
public:
					idSysMutex() { handle = Sys_MutexCreate(); }
					~idSysMutex() { Sys_MutexDestroy( handle ); }

	// returns false if blocking is false and another thread has locked the mutex
	bool			Lock( bool blocking = true ) { return Sys_MutexLock( handle, blocking ); }
	void			Unlock() { Sys_MutexUnlock( handle ); }

private:
	sysMutex_t *	handle;

					idSysMutex( const idSysMutex &s );
	void			operator=( const idSysMutex &s );
};

/*
================================================
idScopedCriticalSection is a helper class that automagically locks a mutex when it's created
and unlocks it when it goes out of scope.
================================================
*/
class idScopedCriticalSection {
public:
					idScopedCriticalSection( idSysMutex &m ) : mutex( &m ) { mutex->Lock(); }
					~idScopedCriticalSection() { mutex->Unlock(); }

private:
	idSysMutex *	mutex;

					idScopedCriticalSection( const idScopedCriticalSection &s );
	void			operator=( const idScopedCriticalSection &s );
};

/*
================================================
idSysSignal is a C++ wrapper for the low level system signal functions.  A signal is an object
that a thread can wait on for it to be raised.  It's used to indicate data is available or that
a thread has reached a specific point.
================================================
*/
class idSysSignal {
public:
	static const int	WAIT_INFINITE = -1;

					// with manualReset the signal stays raised until Clear() is called,
					// otherwise it's cleared when one thread has waited for it
					idSysSignal( bool manualReset = false ) { handle = Sys_SignalCreate( manualReset ); }
					~idSysSignal() { Sys_SignalDestroy( handle ); }

	void			Raise() { Sys_SignalRaise( handle ); }
	void			Clear() { Sys_SignalClear( handle ); }

	// Wait returns true if the object is in a signalled state and
	// returns false if the wait timed out. The timeout is in milliseconds.
	bool			Wait( int timeout = WAIT_INFINITE ) { return Sys_SignalWait( handle, timeout ); }

private:
	sysSignal_t *	handle;

					idSysSignal( const idSysSignal &s );
	void			operator=( const idSysSignal &s );
};

/*
================================================
idSysInterlockedInteger is an integer that several threads can read and change at the same time.

Everything a thread wrote before it changed the integer can be seen by the threads that read the
new value. ARM processors, like those in current Macs, don't guarantee that for normal variables,
not even for volatile ones.
================================================
*/
class idSysInterlockedInteger {
public:
					idSysInterlockedInteger() : value( 0 ) {}
					// copying is only here for idList, the copy as a whole isn't atomic
					idSysInterlockedInteger( const idSysInterlockedInteger &other ) : value( other.GetValue() ) {}
	void			operator=( const idSysInterlockedInteger &other ) { SetValue( other.GetValue() ); }

	// atomically increments the integer and returns the new value
	int				Increment() { return value.fetch_add( 1 ) + 1; }

	// atomically decrements the integer and returns the new value
	int				Decrement() { return value.fetch_sub( 1 ) - 1; }

	// atomically adds a value to the integer and returns the new value
	int				Add( int v ) { return value.fetch_add( v ) + v; }

	// atomically subtracts a value from the integer and returns the new value
	int				Sub( int v ) { return value.fetch_sub( v ) - v; }

	// returns the current value of the integer
	int				GetValue() const { return value.load(); }

	// sets a new value
	void			SetValue( int v ) { value.store( v ); }

private:
	std::atomic<int>	value;
};

/*
================================================
idSysInterlockedPointer is a pointer that several threads can read and change at the same time.
================================================
*/
template< typename T >
class idSysInterlockedPointer {
public:
					idSysInterlockedPointer() : ptr( NULL ) {}

	// atomically sets the pointer and returns the previous pointer value
	T *				Set( T *newPtr ) { return ptr.exchange( newPtr ); }

	// atomically sets the pointer to 'newPtr' only if the previous pointer is equal to 'comparePtr'
	// ptr = ( ptr == comparePtr ) ? newPtr : ptr
	// returns the previous pointer value
	T *				CompareExchange( T *comparePtr, T *newPtr ) { ptr.compare_exchange_strong( comparePtr, newPtr ); return comparePtr; }

	// returns the current value of the pointer
	T *				Get() const { return ptr.load(); }

private:
	std::atomic<T *>	ptr;
};

/*
================================================
idSysThread is an abstract base class, to be extended by classes implementing the
idSysThread::Run() method.

	class idMyThread : public idSysThread {
	public:
		virtual int Run() {
			// run thread code here
			return 0;
		}
		// specify thread data here
	};

	idMyThread thread;
	thread.StartThread( "myThread" );

A worker thread is a thread that waits in place (without consuming CPU)
until work is available. A worker thread is implemented as normal, except that, instead of
calling the StartThread() method, the StartWorkerThread() method is called to start the thread.
Note that the Sys_CreateThread function does not support the concept of worker threads.

	class idMyWorkerThread : public idSysThread {
	public:
		virtual int Run() {
			// run thread code here
			return 0;
		}
		// specify thread data here
	};

	idMyWorkerThread thread;
	thread.StartWorkerThread( "myWorkerThread" );

	// main thread loop
	for ( ; ; ) {
		// setup work for the thread here (by modifying class data on the thread)
		thread.SignalWork();           // kick in the worker thread
		// run other code in the main thread here (in parallel with the worker thread)
		thread.WaitForThread();        // wait for the worker thread to finish
		// use results from worker thread here
	}

In the above example, the thread does not continuously run in parallel with the main Thread,
but only for a certain period of time in a very controlled manner. Work is set up for the
Thread and then the thread is signalled to process that work while the main thread continues.
After doing other work, the main thread can wait for the worker thread to finish, if it has not
finished already. When the worker thread is done, the main thread can safely use the results
from the worker thread.

A class with its own data should call StopThread() in its destructor. The destructor of
idSysThread does that too, but by then the data that Run() may still be using is gone.
================================================
*/
class idSysThread {
public:
					idSysThread();
	virtual			~idSysThread();

	const char *	GetName() const { return name.c_str(); }
	bool			IsRunning() const { return isRunning; }
	bool			IsTerminating() const { return isTerminating; }

	//------------------------
	// Thread Start/Stop/Wait
	//------------------------

	// Linux only shows the first 15 characters of the name. The stack size is in bytes,
	// 0 uses the default of the operating system, which is only 512 KB on macOS.
	bool			StartThread( const char *name, int stackSize = 0 );
	bool			StartWorkerThread( const char *name, int stackSize = 0 );

	void			StopThread( bool wait = true );

	// This can be called from multiple other threads. However, in the case
	// of a worker thread, the work being "done" has little meaning if other
	// threads are continuously signalling more work.
	void			WaitForThread();

	//------------------------
	// Worker Thread
	//------------------------

	// Signals the thread to notify work is available.
	// This can be called from multiple other threads.
	void			SignalWork();

	// Returns true if the work is done without waiting.
	// This can be called from multiple other threads. However, the work
	// being "done" has little meaning if other threads are continuously
	// signalling more work.
	bool			IsWorkDone();

protected:
	// The routine that performs the work.
	virtual int		Run();

private:
	idStr				name;
	xthreadInfo			threadInfo;
	bool				isWorker;
	std::atomic<bool>	isRunning;
	std::atomic<bool>	isTerminating;
	bool				moreWorkToDo;		// protected by signalMutex
	idSysSignal			signalWorkerDone;
	idSysSignal			signalMoreWorkToDo;
	idSysMutex			signalMutex;

	void				JoinThread();

	static int			ThreadProc( void *parms );

						idSysThread( const idSysThread &s );
	void				operator=( const idSysThread &s );
};

#endif	/* !__THREAD_H__ */
