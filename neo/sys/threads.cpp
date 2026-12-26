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

#include <thread>	// before the macros in idlib/Str.h

#include "sys/sys_sdl.h"


#include "sys/platform.h"
#include "framework/Common.h"

#include "sys/sys_public.h"

// the names that these had in SDL2
#define SDL_mutex SDL_Mutex
#define SDL_cond SDL_Condition
#define SDL_threadID SDL_ThreadID
#define SDL_CreateCond SDL_CreateCondition
#define SDL_DestroyCond SDL_DestroyCondition
#define SDL_CondWait SDL_WaitCondition
#define SDL_CondSignal SDL_SignalCondition


#if __cplusplus >= 201103
  // xthreadinfo::threadId doesn't use SDL_threadID directly so we don't drag SDL headers into sys_public.h
  // but we should still make sure that the type fits (in SDL3 it's Uint64)
  static_assert( sizeof(SDL_threadID) <= sizeof(xthreadInfo::threadId), "xthreadInfo::threadId has unsuitable type!" );
#endif

static SDL_mutex	*mutex[MAX_CRITICAL_SECTIONS] = { };
static SDL_cond		*cond[MAX_TRIGGER_EVENTS] = { };
static bool			signaled[MAX_TRIGGER_EVENTS] = { };
static bool			waiting[MAX_TRIGGER_EVENTS] = { };

static xthreadInfo	*thread[MAX_THREADS] = { };
static int			thread_count = 0;

static bool mainThreadIDset = false;
static SDL_threadID mainThreadID = -1;

/*
==============
Sys_Sleep
==============
*/
void Sys_Sleep(int msec) {
	SDL_Delay(msec);
}

/*
==============
Sys_Microseconds
==============
*/
uint64_t Sys_Microseconds() {
	return (uint64_t)(Sys_MillisecondsPrecise() * 1000.0);
}

/*
==============
Sys_Yield
==============
*/
void Sys_Yield() {
	std::this_thread::yield();
}

/*
==============
Sys_GetLogicalCpuCores
==============
*/
int Sys_GetLogicalCpuCores() {
	int cores = SDL_GetNumLogicalCPUCores();
	return cores > 0 ? cores : 1;
}

/*
==================
Sys_InitThreads
==================
*/
void Sys_InitThreads() {
	mainThreadID = SDL_GetCurrentThreadID();
	mainThreadIDset = true;

	// critical sections
	for (int i = 0; i < MAX_CRITICAL_SECTIONS; i++) {
		mutex[i] = SDL_CreateMutex();

		if (!mutex[i]) {
			Sys_Printf("ERROR: SDL_CreateMutex failed\n");
			return;
		}
	}

	// events
	for (int i = 0; i < MAX_TRIGGER_EVENTS; i++) {
		cond[i] = SDL_CreateCond();

		if (!cond[i]) {
			Sys_Printf("ERROR: SDL_CreateCond failed\n");
			return;
		}

		signaled[i] = false;
		waiting[i] = false;
	}

	// threads
	for (int i = 0; i < MAX_THREADS; i++)
		thread[i] = NULL;

	thread_count = 0;
}

/*
==================
Sys_ShutdownThreads
==================
*/
void Sys_ShutdownThreads() {
	// threads
	for (int i = 0; i < MAX_THREADS; i++) {
		if (!thread[i])
			continue;

		Sys_Printf("WARNING: Thread '%s' still running\n", thread[i]->name);
		// TODO no equivalent in SDL2
		thread[i] = NULL;
	}

	// events
	for (int i = 0; i < MAX_TRIGGER_EVENTS; i++) {
		SDL_DestroyCond(cond[i]);
		cond[i] = NULL;
		signaled[i] = false;
		waiting[i] = false;
	}

	// critical sections
	for (int i = 0; i < MAX_CRITICAL_SECTIONS; i++) {
		SDL_DestroyMutex(mutex[i]);
		mutex[i] = NULL;
	}
}

/*
==================
Sys_EnterCriticalSection
==================
*/
void Sys_EnterCriticalSection(int index) {
	assert(index >= 0 && index < MAX_CRITICAL_SECTIONS);

	SDL_LockMutex(mutex[index]); // in SDL3, this returns void and can't fail
}

/*
==================
Sys_LeaveCriticalSection
==================
*/
void Sys_LeaveCriticalSection(int index) {
	assert(index >= 0 && index < MAX_CRITICAL_SECTIONS);

	SDL_UnlockMutex(mutex[index]); // in SDL3, this returns void and can't fail
}

/*
======================================================
wait and trigger events
we use a single lock to manipulate the conditions, CRITICAL_SECTION_SYS

the semantics match the win32 version. signals raised while no one is waiting stay raised until a wait happens (which then does a simple pass-through)

NOTE: we use the same mutex for all the events. I don't think this would become much of a problem
cond_wait unlocks atomically with setting the wait condition, and locks it back before exiting the function
the potential for time wasting lock waits is very low
======================================================
*/

/*
==================
Sys_WaitForEvent
==================
*/
void Sys_WaitForEvent(int index) {
	assert(index >= 0 && index < MAX_TRIGGER_EVENTS);

	Sys_EnterCriticalSection(CRITICAL_SECTION_SYS);

	assert(!waiting[index]);	// WaitForEvent from multiple threads? that wouldn't be good
	if (signaled[index]) {
		// emulate windows behaviour: signal has been raised already. clear and keep going
		signaled[index] = false;
	} else {
		waiting[index] = true;
		SDL_CondWait(cond[index], mutex[CRITICAL_SECTION_SYS]); // in SDL3, this returns void and can't fail
		waiting[index] = false;
	}

	Sys_LeaveCriticalSection(CRITICAL_SECTION_SYS);
}

/*
==================
Sys_TriggerEvent
==================
*/
void Sys_TriggerEvent(int index) {
	assert(index >= 0 && index < MAX_TRIGGER_EVENTS);

	Sys_EnterCriticalSection(CRITICAL_SECTION_SYS);

	if (waiting[index]) {
		SDL_CondSignal(cond[index]); // in SDL3, this returns void and can't fail
	} else {
		// emulate windows behaviour: if no thread is waiting, leave the signal on so next wait keeps going
		signaled[index] = true;
	}

	Sys_LeaveCriticalSection(CRITICAL_SECTION_SYS);
}

/*
==================
Sys_CreateThread
==================
*/
void Sys_CreateThread(xthread_t function, void *parms, xthreadInfo& info, const char *name, int stackSize) {
	Sys_EnterCriticalSection();

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)function);
	SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, parms);
	SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, name);
	SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, stackSize);
	SDL_Thread *t = SDL_CreateThreadWithProperties(props);
	SDL_DestroyProperties(props);

	if (!t) {
		common->Error("ERROR: SDL_thread for '%s' failed\n", name);
		Sys_LeaveCriticalSection();
		return;
	}

	info.name = name;
	info.threadHandle = t;
	info.threadId = SDL_GetThreadID(t);

	if (thread_count < MAX_THREADS)
		thread[thread_count++] = &info;
	else
		common->DPrintf("WARNING: MAX_THREADS reached\n");

	Sys_LeaveCriticalSection();
}

/*
==================
Sys_DestroyThread
==================
*/
void Sys_DestroyThread(xthreadInfo& info) {
	assert(info.threadHandle);

	SDL_WaitThread(info.threadHandle, NULL);

	info.name = NULL;
	info.threadHandle = NULL;
	info.threadId = 0;

	Sys_EnterCriticalSection();

	for (int i = 0; i < thread_count; i++) {
		if (&info == thread[i]) {
			thread[i] = NULL;

			int j;
			for (j = i + 1; j < thread_count; j++)
				thread[j - 1] = thread[j];

			thread[j - 1] = NULL;
			thread_count--;

			break;
		}
	}

	Sys_LeaveCriticalSection( );
}

/*
==================
Sys_GetThreadName
find the name of the calling thread
==================
*/
const char *Sys_GetThreadName(int *index) {
	const char *name;

	Sys_EnterCriticalSection();

	SDL_threadID id = SDL_GetCurrentThreadID();

	for (int i = 0; i < thread_count; i++) {
		if (id == thread[i]->threadId) {
			if (index)
				*index = i;

			name = thread[i]->name;

			Sys_LeaveCriticalSection();

			return name;
		}
	}

	if (index)
		*index = -1;

	Sys_LeaveCriticalSection();

	return "main";
}


/*
==================
Sys_IsMainThread
returns true if the current thread is the main thread
==================
*/
bool Sys_IsMainThread() {
	if ( mainThreadIDset )
		return SDL_GetCurrentThreadID() == mainThreadID;
	// if this is called before mainThreadID is set, we haven't created
	// any threads yet so it should be the main thread
	return true;
}

/*
======================================================
mutexes and signals for idSysMutex and idSysSignal

SDL's mutexes are recursive on every platform, like the critical sections of Windows
======================================================
*/

/*
==================
Sys_MutexCreate
==================
*/
sysMutex_t *Sys_MutexCreate() {
	SDL_mutex *mutex = SDL_CreateMutex();
	if (!mutex) {
		Sys_Error("SDL_CreateMutex failed: %s", SDL_GetError());
	}
	return (sysMutex_t *)mutex;
}

/*
==================
Sys_MutexDestroy
==================
*/
void Sys_MutexDestroy(sysMutex_t *mutex) {
	SDL_DestroyMutex((SDL_mutex *)mutex);
}

/*
==================
Sys_MutexLock
returns false if the mutex is locked by another thread and blocking is false
==================
*/
bool Sys_MutexLock(sysMutex_t *mutex, bool blocking) {
	if (!blocking)
		return SDL_TryLockMutex((SDL_mutex *)mutex);

	SDL_LockMutex((SDL_mutex *)mutex);
	return true;
}

/*
==================
Sys_MutexUnlock
==================
*/
void Sys_MutexUnlock(sysMutex_t *mutex) {
	SDL_UnlockMutex((SDL_mutex *)mutex);
}

struct sysSignal_t {
	SDL_mutex	*mutex;
	SDL_cond	*cond;
	bool		manualReset;	// stays raised until Sys_SignalClear(), otherwise until one thread waited for it
	bool		raised;
};

/*
==================
Sys_SignalCreate
==================
*/
sysSignal_t *Sys_SignalCreate(bool manualReset) {
	sysSignal_t *signal = new sysSignal_t;
	signal->mutex = SDL_CreateMutex();
	signal->cond = SDL_CreateCond();
	signal->manualReset = manualReset;
	signal->raised = false;
	if (!signal->mutex || !signal->cond) {
		Sys_Error("Creating a signal failed: %s", SDL_GetError());
	}
	return signal;
}

/*
==================
Sys_SignalDestroy
==================
*/
void Sys_SignalDestroy(sysSignal_t *signal) {
	SDL_DestroyCond(signal->cond);
	SDL_DestroyMutex(signal->mutex);
	delete signal;
}

/*
==================
Sys_SignalRaise
==================
*/
void Sys_SignalRaise(sysSignal_t *signal) {
	SDL_LockMutex(signal->mutex);
	signal->raised = true;
	if (signal->manualReset) {
		SDL_BroadcastCondition(signal->cond);
	} else {
		SDL_CondSignal(signal->cond);
	}
	SDL_UnlockMutex(signal->mutex);
}

/*
==================
Sys_SignalClear
==================
*/
void Sys_SignalClear(sysSignal_t *signal) {
	SDL_LockMutex(signal->mutex);
	signal->raised = false;
	SDL_UnlockMutex(signal->mutex);
}

/*
==================
Sys_SignalWait
timeout is in milliseconds, negative waits forever. returns false if the signal wasn't raised in time
==================
*/
bool Sys_SignalWait(sysSignal_t *signal, int timeout) {
	Uint64 end = SDL_GetTicks() + Max(timeout, 0);

	SDL_LockMutex(signal->mutex);

	// waiting for a condition can end without a reason, so it has to be checked every time
	while (!signal->raised) {
		if (timeout < 0) {
			SDL_CondWait(signal->cond, signal->mutex);
			continue;
		}
		Uint64 now = SDL_GetTicks();
		if (now >= end)
			break;
		SDL_WaitConditionTimeout(signal->cond, signal->mutex, (Sint32)(end - now));
	}

	bool raised = signal->raised;
	if (raised && !signal->manualReset)
		signal->raised = false;

	SDL_UnlockMutex(signal->mutex);

	return raised;
}
