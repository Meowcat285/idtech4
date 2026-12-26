/*
===========================================================================

Doom 3 BFG Edition GPL Source Code
Copyright (C) 1993-2012 id Software LLC, a ZeniMax Media company.
Copyright (C) 2020 Robert Beckebans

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
#include "idlib/containers/List.h"
#include "idlib/containers/StaticList.h"
#include "framework/Common.h"
#include "framework/CVarSystem.h"
#include "framework/Thread.h"

#include "framework/ParallelJobList.h"

static idCVar jobs_longJobMicroSec( "jobs_longJobMicroSec", "10000", CVAR_SYSTEM | CVAR_INTEGER | CVAR_NOCHEAT, "print a warning for jobs that take more than this number of microseconds, 0 = never" );
static idCVar jobs_prioritize( "jobs_prioritize", "1", CVAR_SYSTEM | CVAR_BOOL | CVAR_NOCHEAT, "prioritize job lists" );

const int MAX_JOB_THREADS		= 32;
const int MAX_AUTO_JOB_THREADS	= 8;				// there usually aren't enough jobs for more
const int JOB_THREAD_STACK_SIZE	= 2 * 1024 * 1024;	// the engine uses _alloca() for up to ID_MAX_ALLOCA_SIZE

static idCVar jobs_numThreads( "jobs_numThreads", "-1", CVAR_SYSTEM | CVAR_INTEGER | CVAR_NOCHEAT, "number of threads used to crunch through jobs, 0 = run jobs on the thread that submits them, -1 = depends on the number of CPU cores", -1, MAX_JOB_THREADS );

/*
================================================================================================

	Job and Joblist names

================================================================================================
*/

static const int MAX_REGISTERED_JOBS = 128;
static struct registeredJob_t {
	jobRun_t		function;
	const char *	name;
} registeredJobs[MAX_REGISTERED_JOBS];
static int numRegisteredJobs;

/*
========================
GetJobListName
========================
*/
static const char *GetJobListName( jobListId_t id ) {
	switch ( id ) {
		case JOBLIST_RENDERER_FRONTEND:	return "JOBLIST_RENDERER_FRONTEND";
		case JOBLIST_RENDERER_BACKEND:	return "JOBLIST_RENDERER_BACKEND";
		case JOBLIST_UTILITY:			return "JOBLIST_UTILITY";
		default:						return "unknown";
	}
}

/*
========================
IsRegisteredJob
========================
*/
static bool IsRegisteredJob( jobRun_t function ) {
	for ( int i = 0; i < numRegisteredJobs; i++ ) {
		if ( registeredJobs[i].function == function ) {
			return true;
		}
	}
	return false;
}

/*
========================
RegisterJob
========================
*/
void RegisterJob( jobRun_t function, const char *name ) {
	if ( IsRegisteredJob( function ) ) {
		return;
	}
	if ( numRegisteredJobs >= MAX_REGISTERED_JOBS ) {
		assert( 0 );	// increase MAX_REGISTERED_JOBS
		return;
	}
	registeredJobs[numRegisteredJobs].function = function;
	registeredJobs[numRegisteredJobs].name = name;
	numRegisteredJobs++;
}

/*
========================
GetJobName
========================
*/
static const char *GetJobName( jobRun_t function ) {
	for ( int i = 0; i < numRegisteredJobs; i++ ) {
		if ( registeredJobs[i].function == function ) {
			return registeredJobs[i].name;
		}
	}
	return "unknown";
}

/*
========================
idParallelJobRegistration::idParallelJobRegistration
========================
*/
idParallelJobRegistration::idParallelJobRegistration( jobRun_t function, const char *name ) {
	RegisterJob( function, name );
}

/*
================================================================================================

idParallelJobList_Threads

================================================================================================
*/

struct threadJobListState_t {
								threadJobListState_t() :
									jobList( NULL ),
									version( -1 ),
									signalIndex( 0 ),
									lastJobIndex( 0 ),
									nextJobIndex( -1 ) {}
								threadJobListState_t( idParallelJobList_Threads *_jobList, int _version ) :
									jobList( _jobList ),
									version( _version ),
									signalIndex( 0 ),
									lastJobIndex( 0 ),
									nextJobIndex( -1 ) {}
	idParallelJobList_Threads *	jobList;
	int							version;
	int							signalIndex;
	int							lastJobIndex;
	int							nextJobIndex;
};

struct threadStats_t {
	unsigned int	numExecutedJobs;
	unsigned int	numExecutedSyncs;
	uint64_t		submitTime;
	uint64_t		startTime;
	uint64_t		endTime;
	uint64_t		waitTime;

	// every thread only changes its own entries
	uint64_t		threadExecTime[MAX_JOB_THREADS];
	uint64_t		threadTotalTime[MAX_JOB_THREADS];
	uint64_t		threadLongestJobTime[MAX_JOB_THREADS];
	jobRun_t		threadLongestJob[MAX_JOB_THREADS];
};

class idParallelJobList_Threads {
public:
							idParallelJobList_Threads( jobListId_t id, jobListPriority_t priority, unsigned int maxJobs, unsigned int maxSyncs );
							~idParallelJobList_Threads();

	//------------------------
	// These are called from the one thread that manages this list.
	//------------------------
	void					AddJob( jobRun_t function, void *data );
	void					InsertSyncPoint( jobSyncType_t syncType );
	void					Submit( idParallelJobList_Threads *waitForJobList, int parallelism );
	void					Wait();
	bool					TryWait();
	bool					IsSubmitted() const { return !done; }

	const threadStats_t &	GetStats() const { return threadStats; }

	jobListId_t				GetId() const { return listId; }
	jobListPriority_t		GetPriority() const { return listPriority; }
	int						GetVersion() const { return version.GetValue(); }

	//------------------------
	// This is thread safe and called from the job threads.
	//------------------------
	bool					WaitForOtherJobList() const;

	enum runResult_t {
		RUN_OK			= 0,
		RUN_PROGRESS	= BIT( 0 ),
		RUN_DONE		= BIT( 1 ),
		RUN_STALLED		= BIT( 2 )
	};

	int						RunJobs( unsigned int threadNum, threadJobListState_t &state, bool singleJob );

private:
	static const int		NUM_DONE_GUARDS = 4;	// cycle through 4 guards so we can cyclicly chain job lists

	bool					done;					// false from Submit() to Wait()
	bool					hasSignal;
	jobListId_t				listId;
	jobListPriority_t		listPriority;
	unsigned int			maxJobs;
	unsigned int			maxSyncs;
	unsigned int			numJobs;				// without those for signals and syncs
	unsigned int			numSyncs;
	int						lastSignalJob;
	idSysInterlockedPointer<idSysInterlockedInteger>	waitForGuard;
	idSysInterlockedInteger	doneGuards[NUM_DONE_GUARDS];	// 1 from Submit() until the last job is done
	int						currentDoneGuard;
	idSysInterlockedInteger	version;
	struct job_t {
		jobRun_t	function;
		void *		data;
	};
	idList< job_t >						jobList;
	idList< idSysInterlockedInteger >	signalJobCount;		// jobs left before each signal, and before the end of the list
	idSysInterlockedInteger				currentJob;
	idSysInterlockedInteger				fetchLock;
	idSysInterlockedInteger				numThreadsExecuting;

	idSysInterlockedInteger				started;
	threadStats_t						deferredThreadStats;
	threadStats_t						threadStats;

	int						RunJobsInternal( unsigned int threadNum, threadJobListState_t &state, bool singleJob );
	void					PrintLongJobs() const;

	static void				Nop( void *data ) {}

	static int				JOB_SIGNAL;
	static int				JOB_SYNCHRONIZE;
};

int idParallelJobList_Threads::JOB_SIGNAL;
int idParallelJobList_Threads::JOB_SYNCHRONIZE;

// hands a list over to the manager
static void SubmitJobList( idParallelJobList_Threads *jobList, int parallelism );

/*
========================
idParallelJobList_Threads::idParallelJobList_Threads
========================
*/
idParallelJobList_Threads::idParallelJobList_Threads( jobListId_t id, jobListPriority_t priority, unsigned int maxJobs, unsigned int maxSyncs ) :
	done( true ),
	hasSignal( false ),
	listId( id ),
	listPriority( priority ),
	maxJobs( maxJobs ),
	maxSyncs( maxSyncs ),
	numJobs( 0 ),
	numSyncs( 0 ),
	lastSignalJob( 0 ),
	currentDoneGuard( 0 ) {

	assert( listPriority != JOBLIST_PRIORITY_NONE );

	jobList.Resize( maxJobs + maxSyncs * 2 + 1 );	// syncs go in as dummy jobs
	signalJobCount.Resize( maxSyncs + 1 );			// need one extra for submit

	memset( &deferredThreadStats, 0, sizeof( threadStats_t ) );
	memset( &threadStats, 0, sizeof( threadStats_t ) );
}

/*
========================
idParallelJobList_Threads::~idParallelJobList_Threads
========================
*/
idParallelJobList_Threads::~idParallelJobList_Threads() {
	Wait();
}

/*
========================
idParallelJobList_Threads::AddJob
========================
*/
void idParallelJobList_Threads::AddJob( jobRun_t function, void *data ) {
	assert( done );
#if defined( _DEBUG )
	// make sure there isn't already a job with the same function and data in the list
	if ( jobList.Num() < 1000 ) {	// don't do this N^2 slow check on big lists
		for ( int i = 0; i < jobList.Num(); i++ ) {
			assert( jobList[i].function != function || jobList[i].data != data );
		}
	}
#endif
	job_t &job = jobList.Alloc();
	job.function = function;
	job.data = data;
	numJobs++;
}

/*
========================
idParallelJobList_Threads::InsertSyncPoint
========================
*/
void idParallelJobList_Threads::InsertSyncPoint( jobSyncType_t syncType ) {
	assert( done );
	switch( syncType ) {
		case SYNC_SIGNAL: {
			assert( !hasSignal );
			if ( jobList.Num() ) {
				signalJobCount.Alloc().SetValue( jobList.Num() - lastSignalJob );
				lastSignalJob = jobList.Num();
				job_t &job = jobList.Alloc();
				job.function = Nop;
				job.data = &JOB_SIGNAL;
				hasSignal = true;
			}
			break;
		}
		case SYNC_SYNCHRONIZE: {
			if ( hasSignal ) {
				job_t &job = jobList.Alloc();
				job.function = Nop;
				job.data = &JOB_SYNCHRONIZE;
				hasSignal = false;
				numSyncs++;
			}
			break;
		}
		default: {
			break;
		}
	}
}

/*
========================
idParallelJobList_Threads::Submit
========================
*/
void idParallelJobList_Threads::Submit( idParallelJobList_Threads *waitForJobList, int parallelism ) {
	assert( done );
	assert( numSyncs <= maxSyncs );
	assert( numJobs <= maxJobs );
	assert( fetchLock.GetValue() == 0 );

	done = false;
	currentJob.SetValue( 0 );

	memset( &deferredThreadStats, 0, sizeof( deferredThreadStats ) );
	deferredThreadStats.numExecutedJobs = numJobs;
	deferredThreadStats.numExecutedSyncs = numSyncs;
	deferredThreadStats.submitTime = Sys_Microseconds();
	started.SetValue( 0 );

	if ( jobList.Num() == 0 ) {
		return;
	}

	if ( waitForJobList != NULL ) {
		waitForGuard.Set( &waitForJobList->doneGuards[waitForJobList->currentDoneGuard] );
	} else {
		waitForGuard.Set( NULL );
	}

	currentDoneGuard = ( currentDoneGuard + 1 ) & ( NUM_DONE_GUARDS - 1 );
	doneGuards[currentDoneGuard].SetValue( 1 );

	signalJobCount.Alloc().SetValue( jobList.Num() - lastSignalJob );

	SubmitJobList( this, parallelism );
}

/*
========================
idParallelJobList_Threads::Wait
========================
*/
void idParallelJobList_Threads::Wait() {
	if ( done ) {
		// never submitted, or already waited for
		return;
	}

	if ( jobList.Num() > 0 ) {
		bool waited = false;
		uint64_t waitStart = Sys_Microseconds();

		while ( signalJobCount[signalJobCount.Num() - 1].GetValue() > 0 ) {
			Sys_Yield();
			waited = true;
		}
		// job threads that still have this list queued won't touch the jobs anymore
		version.Increment();
		while ( numThreadsExecuting.GetValue() > 0 ) {
			Sys_Yield();
			waited = true;
		}

		jobList.SetNum( 0, false );
		signalJobCount.SetNum( 0, false );
		numJobs = 0;
		numSyncs = 0;
		lastSignalJob = 0;
		hasSignal = false;

		deferredThreadStats.waitTime = waited ? ( Sys_Microseconds() - waitStart ) : 0;
	}
	threadStats = deferredThreadStats;
	done = true;

	PrintLongJobs();
}

/*
========================
idParallelJobList_Threads::TryWait
========================
*/
bool idParallelJobList_Threads::TryWait() {
	if ( !done && jobList.Num() > 0 && signalJobCount[signalJobCount.Num() - 1].GetValue() > 0 ) {
		return false;
	}
	Wait();
	return true;
}

/*
========================
idParallelJobList_Threads::PrintLongJobs

The job threads can't print this themselves, because printing isn't thread safe.
========================
*/
void idParallelJobList_Threads::PrintLongJobs() const {
#ifndef _DEBUG
	int longJobMicroSec = jobs_longJobMicroSec.GetInteger();
	if ( longJobMicroSec <= 0 || listId == JOBLIST_UTILITY || !Sys_IsMainThread() ) {
		return;
	}
	for ( int i = 0; i < MAX_JOB_THREADS; i++ ) {
		if ( threadStats.threadLongestJobTime[i] > (uint64_t)longJobMicroSec ) {
			common->Printf( "%1.1f milliseconds for a single '%s' job from job list %s on thread %d\n",
				threadStats.threadLongestJobTime[i] * ( 1.0f / 1000.0f ), GetJobName( threadStats.threadLongestJob[i] ), GetJobListName( listId ), i );
		}
	}
#endif
}

/*
========================
idParallelJobList_Threads::RunJobsInternal
========================
*/
int idParallelJobList_Threads::RunJobsInternal( unsigned int threadNum, threadJobListState_t &state, bool singleJob ) {
	if ( state.version != version.GetValue() ) {
		// trying to run an old version of this list that is already done
		return RUN_DONE;
	}

	assert( threadNum < (unsigned int)MAX_JOB_THREADS );

	if ( started.GetValue() == 0 && started.Increment() == 1 ) {
		deferredThreadStats.startTime = Sys_Microseconds();	// first time any thread is running jobs from this list
	}

	int result = RUN_OK;

	do {

		// run through all signals and syncs before the last job that has been or is being executed
		// this loop is really an optimization to minimize the time spent in the fetchLock section below
		for ( ; state.lastJobIndex < currentJob.GetValue() && state.lastJobIndex < jobList.Num(); state.lastJobIndex++ ) {
			if ( jobList[state.lastJobIndex].data == &JOB_SIGNAL ) {
				state.signalIndex++;
				assert( state.signalIndex < signalJobCount.Num() );
			} else if ( jobList[state.lastJobIndex].data == &JOB_SYNCHRONIZE ) {
				assert( state.signalIndex > 0 );
				if ( signalJobCount[state.signalIndex - 1].GetValue() > 0 ) {
					// stalled on a synchronization point
					return ( result | RUN_STALLED );
				}
			}
		}

		// try to lock to fetch a new job
		if ( fetchLock.Increment() == 1 ) {

			// grab a new job
			state.nextJobIndex = currentJob.Increment() - 1;

			// run through any remaining signals and syncs (this should rarely iterate more than once)
			for ( ; state.lastJobIndex <= state.nextJobIndex && state.lastJobIndex < jobList.Num(); state.lastJobIndex++ ) {
				if ( jobList[state.lastJobIndex].data == &JOB_SIGNAL ) {
					state.signalIndex++;
					assert( state.signalIndex < signalJobCount.Num() );
				} else if ( jobList[state.lastJobIndex].data == &JOB_SYNCHRONIZE ) {
					assert( state.signalIndex > 0 );
					if ( signalJobCount[state.signalIndex - 1].GetValue() > 0 ) {
						// return this job to the list
						currentJob.Decrement();
						// release the fetch lock
						fetchLock.Decrement();
						// stalled on a synchronization point
						return ( result | RUN_STALLED );
					}
				}
			}
			// release the fetch lock
			fetchLock.Decrement();
		} else {
			// release the fetch lock
			fetchLock.Decrement();
			// another thread is fetching right now so consider stalled
			return ( result | RUN_STALLED );
		}

		// if at the end of the job list we're done, other threads may still be running the last jobs
		if ( state.nextJobIndex >= jobList.Num() ) {
			return ( result | RUN_DONE );
		}

		// execute the next job
		{
			const job_t &job = jobList[state.nextJobIndex];

			uint64_t jobStart = Sys_Microseconds();

			job.function( job.data );

			uint64_t jobTime = Sys_Microseconds() - jobStart;
			deferredThreadStats.threadExecTime[threadNum] += jobTime;
			if ( jobTime > deferredThreadStats.threadLongestJobTime[threadNum] ) {
				deferredThreadStats.threadLongestJobTime[threadNum] = jobTime;
				deferredThreadStats.threadLongestJob[threadNum] = job.function;
			}
		}

		result |= RUN_PROGRESS;

		// decrease the job count for the current signal
		if ( signalJobCount[state.signalIndex].Decrement() == 0 ) {
			// if this was the very last job of the job list
			if ( state.signalIndex == signalJobCount.Num() - 1 ) {
				deferredThreadStats.endTime = Sys_Microseconds();
				// let the lists run that wait for this one
				doneGuards[currentDoneGuard].SetValue( 0 );
				return ( result | RUN_DONE );
			}
		}

	} while( ! singleJob );

	return result;
}

/*
========================
idParallelJobList_Threads::RunJobs
========================
*/
int idParallelJobList_Threads::RunJobs( unsigned int threadNum, threadJobListState_t &state, bool singleJob ) {
	// Wait() doesn't return before this is 0 again, so until then the list can't change
	numThreadsExecuting.Increment();

	uint64_t start = Sys_Microseconds();

	int result = RunJobsInternal( threadNum, state, singleJob );

	if ( ( result & RUN_PROGRESS ) != 0 || state.version == version.GetValue() ) {
		deferredThreadStats.threadTotalTime[threadNum] += Sys_Microseconds() - start;
	}

	numThreadsExecuting.Decrement();

	return result;
}

/*
========================
idParallelJobList_Threads::WaitForOtherJobList
========================
*/
bool idParallelJobList_Threads::WaitForOtherJobList() const {
	const idSysInterlockedInteger *guard = waitForGuard.Get();
	return ( guard != NULL && guard->GetValue() > 0 );
}

/*
================================================================================================

idParallelJobList

================================================================================================
*/

/*
========================
idParallelJobList::idParallelJobList
========================
*/
idParallelJobList::idParallelJobList( jobListId_t id, jobListPriority_t priority, unsigned int maxJobs, unsigned int maxSyncs, const idVec4 *color ) {
	this->jobListThreads = new idParallelJobList_Threads( id, priority, maxJobs, maxSyncs );
	this->color = color;
}

/*
========================
idParallelJobList::~idParallelJobList
========================
*/
idParallelJobList::~idParallelJobList() {
	delete jobListThreads;
}

/*
========================
idParallelJobList::AddJob
========================
*/
void idParallelJobList::AddJob( jobRun_t function, void *data ) {
	assert( IsRegisteredJob( function ) );
	jobListThreads->AddJob( function, data );
}

/*
========================
idParallelJobList::InsertSyncPoint
========================
*/
void idParallelJobList::InsertSyncPoint( jobSyncType_t syncType ) {
	jobListThreads->InsertSyncPoint( syncType );
}

/*
========================
idParallelJobList::Wait
========================
*/
void idParallelJobList::Wait() {
	jobListThreads->Wait();
}

/*
========================
idParallelJobList::TryWait
========================
*/
bool idParallelJobList::TryWait() {
	return jobListThreads->TryWait();
}

/*
========================
idParallelJobList::Submit
========================
*/
void idParallelJobList::Submit( idParallelJobList *waitForJobList, int parallelism ) {
	assert( waitForJobList != this );
	jobListThreads->Submit( ( waitForJobList != NULL ) ? waitForJobList->jobListThreads : NULL, parallelism );
}

/*
========================
idParallelJobList::IsSubmitted
========================
*/
bool idParallelJobList::IsSubmitted() const {
	return jobListThreads->IsSubmitted();
}

/*
========================
idParallelJobList::GetNumExecutedJobs
========================
*/
unsigned int idParallelJobList::GetNumExecutedJobs() const {
	return jobListThreads->GetStats().numExecutedJobs;
}

/*
========================
idParallelJobList::GetNumSyncs
========================
*/
unsigned int idParallelJobList::GetNumSyncs() const {
	return jobListThreads->GetStats().numExecutedSyncs;
}

/*
========================
idParallelJobList::GetSubmitTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetSubmitTimeMicroSec() const {
	return jobListThreads->GetStats().submitTime;
}

/*
========================
idParallelJobList::GetStartTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetStartTimeMicroSec() const {
	return jobListThreads->GetStats().startTime;
}

/*
========================
idParallelJobList::GetFinishTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetFinishTimeMicroSec() const {
	return jobListThreads->GetStats().endTime;
}

/*
========================
idParallelJobList::GetWaitTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetWaitTimeMicroSec() const {
	return jobListThreads->GetStats().waitTime;
}

/*
========================
idParallelJobList::GetTotalProcessingTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetTotalProcessingTimeMicroSec() const {
	uint64_t total = 0;
	for ( int unit = 0; unit < MAX_JOB_THREADS; unit++ ) {
		total += GetUnitProcessingTimeMicroSec( unit );
	}
	return total;
}

/*
========================
idParallelJobList::GetTotalWastedTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetTotalWastedTimeMicroSec() const {
	uint64_t total = 0;
	for ( int unit = 0; unit < MAX_JOB_THREADS; unit++ ) {
		total += GetUnitWastedTimeMicroSec( unit );
	}
	return total;
}

/*
========================
idParallelJobList::GetUnitProcessingTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetUnitProcessingTimeMicroSec( int unit ) const {
	if ( unit < 0 || unit >= MAX_JOB_THREADS ) {
		return 0;
	}
	return jobListThreads->GetStats().threadExecTime[unit];
}

/*
========================
idParallelJobList::GetUnitWastedTimeMicroSec
========================
*/
uint64_t idParallelJobList::GetUnitWastedTimeMicroSec( int unit ) const {
	if ( unit < 0 || unit >= MAX_JOB_THREADS ) {
		return 0;
	}
	const threadStats_t &stats = jobListThreads->GetStats();
	return stats.threadTotalTime[unit] - stats.threadExecTime[unit];
}

/*
========================
idParallelJobList::GetId
========================
*/
jobListId_t idParallelJobList::GetId() const {
	return jobListThreads->GetId();
}

/*
================================================================================================

idJobThread

================================================================================================
*/

struct threadJobList_t {
	idParallelJobList_Threads *	jobList;
	int							version;
};

class idJobThread : public idSysThread {
public:
								idJobThread();

	void						Start( unsigned int threadNum );

	void						AddJobList( idParallelJobList_Threads *jobList );

private:
	threadJobList_t				jobLists[MAX_JOBLISTS];	// cyclic buffer with job lists
	idSysInterlockedInteger		firstJobList;			// index of the first job list in the buffer
	idSysInterlockedInteger		lastJobList;			// index after the last job list in the buffer
	idSysMutex					addJobMutex;

	unsigned int				threadNum;

	virtual int					Run();
};

/*
========================
idJobThread::idJobThread
========================
*/
idJobThread::idJobThread() :
		threadNum( 0 ) {
}

/*
========================
idJobThread::Start
========================
*/
void idJobThread::Start( unsigned int threadNum ) {
	this->threadNum = threadNum;
	firstJobList.SetValue( 0 );
	lastJobList.SetValue( 0 );

	char name[16];
	idStr::snPrintf( name, sizeof( name ), "JLProc_%d", threadNum );
	StartWorkerThread( name, JOB_THREAD_STACK_SIZE );
}

/*
========================
idJobThread::AddJobList
========================
*/
void idJobThread::AddJobList( idParallelJobList_Threads *jobList ) {
	// must lock because multiple threads may try to add new job lists at the same time
	idScopedCriticalSection lock( addJobMutex );

	// the unsigned indices still work after they wrapped around
	const unsigned int last = lastJobList.GetValue();

	// wait until there is space available because in rare cases multiple versions of the same job lists may still be queued
	while ( last - (unsigned int)firstJobList.GetValue() >= MAX_JOBLISTS ) {
		Sys_Yield();
	}
	jobLists[last & ( MAX_JOBLISTS - 1 )].jobList = jobList;
	jobLists[last & ( MAX_JOBLISTS - 1 )].version = jobList->GetVersion();
	lastJobList.Increment();
}

/*
========================
idJobThread::Run
========================
*/
int idJobThread::Run() {
	threadJobListState_t threadJobListState[MAX_JOBLISTS];
	int numJobLists = 0;
	int lastStalledJobList = -1;

	while ( !IsTerminating() ) {

		// fetch any new job lists and add them to the local list
		if ( numJobLists < MAX_JOBLISTS && firstJobList.GetValue() != lastJobList.GetValue() ) {
			const threadJobList_t &newJobList = jobLists[(unsigned int)firstJobList.GetValue() & ( MAX_JOBLISTS - 1 )];
			threadJobListState[numJobLists] = threadJobListState_t( newJobList.jobList, newJobList.version );
			numJobLists++;
			firstJobList.Increment();
		}
		if ( numJobLists == 0 ) {
			break;
		}

		int currentJobList = -1;
		jobListPriority_t priority = JOBLIST_PRIORITY_NONE;
		if ( lastStalledJobList < 0 ) {
			// find the job list with the highest priority
			for ( int i = 0; i < numJobLists; i++ ) {
				if ( threadJobListState[i].jobList->GetPriority() > priority && !threadJobListState[i].jobList->WaitForOtherJobList() ) {
					priority = threadJobListState[i].jobList->GetPriority();
					currentJobList = i;
				}
			}
			if ( currentJobList < 0 ) {
				// all lists wait for lists that other threads are still working on
				Sys_Yield();
				continue;
			}
		} else {
			// try to hide the stall with a job from a list that has equal or higher priority
			currentJobList = lastStalledJobList;
			priority = threadJobListState[lastStalledJobList].jobList->GetPriority();
			for ( int i = 0; i < numJobLists; i++ ) {
				if ( i != lastStalledJobList && threadJobListState[i].jobList->GetPriority() >= priority && !threadJobListState[i].jobList->WaitForOtherJobList() ) {
					priority = threadJobListState[i].jobList->GetPriority();
					currentJobList = i;
				}
			}
		}

		// if the priority is high then try to run through the whole list to reduce the overhead
		// otherwise run a single job and re-evaluate priorities for the next job
		bool singleJob = ( priority == JOBLIST_PRIORITY_HIGH ) ? false : jobs_prioritize.GetBool();

		// try running one or more jobs from the current job list
		int result = threadJobListState[currentJobList].jobList->RunJobs( threadNum, threadJobListState[currentJobList], singleJob );

		if ( ( result & idParallelJobList_Threads::RUN_DONE ) != 0 ) {
			// done with this job list so remove it from the local list
			for ( int i = currentJobList; i < numJobLists - 1; i++ ) {
				threadJobListState[i] = threadJobListState[i + 1];
			}
			numJobLists--;
			lastStalledJobList = -1;
		} else if ( ( result & idParallelJobList_Threads::RUN_STALLED ) != 0 ) {
			// yield when stalled on the same job list again without making any progress
			if ( currentJobList == lastStalledJobList ) {
				if ( ( result & idParallelJobList_Threads::RUN_PROGRESS ) == 0 ) {
					Sys_Yield();
				}
			}
			lastStalledJobList = currentJobList;
		} else {
			lastStalledJobList = -1;
		}
	}
	return 0;
}

/*
================================================================================================

idParallelJobManagerLocal

================================================================================================
*/

class idParallelJobManagerLocal : public idParallelJobManager {
public:
								idParallelJobManagerLocal() : initialized( false ), numLogicalCpuCores( 1 ) {}

	virtual void				Init();
	virtual void				Shutdown();

	virtual idParallelJobList *	AllocJobList( jobListId_t id, jobListPriority_t priority, unsigned int maxJobs, unsigned int maxSyncs, const idVec4 *color );
	virtual void				FreeJobList( idParallelJobList *jobList );

	virtual int					GetNumJobLists() const;
	virtual int					GetNumFreeJobLists() const;
	virtual idParallelJobList *	GetJobList( int index );

	virtual int					GetNumProcessingUnits();
	virtual int					GetLogicalCpuCores() const;

	virtual void				WaitForAllJobLists();

	void						Submit( idParallelJobList_Threads *jobList, int parallelism );

private:
	bool						initialized;
	int							numLogicalCpuCores;
	idJobThread					threads[MAX_JOB_THREADS];
	idStaticList< idParallelJobList *, MAX_JOBLISTS >	jobLists;
};

static idParallelJobManagerLocal	parallelJobManagerLocal;
idParallelJobManager *				parallelJobManager = &parallelJobManagerLocal;

/*
========================
SubmitJobList
========================
*/
static void SubmitJobList( idParallelJobList_Threads *jobList, int parallelism ) {
	parallelJobManagerLocal.Submit( jobList, parallelism );
}

/*
========================
idParallelJobManagerLocal::Init
========================
*/
void idParallelJobManagerLocal::Init() {
	if ( initialized ) {
		return;
	}
	numLogicalCpuCores = Sys_GetLogicalCpuCores();

	// threads without work only wait, so it doesn't matter that most computers have fewer cores
	for ( int i = 0; i < MAX_JOB_THREADS; i++ ) {
		threads[i].Start( i );
	}
	initialized = true;

	common->Printf( "using %d of %d logical CPU cores for jobs\n", GetNumProcessingUnits(), numLogicalCpuCores );
}

/*
========================
idParallelJobManagerLocal::Shutdown
========================
*/
void idParallelJobManagerLocal::Shutdown() {
	if ( !initialized ) {
		return;
	}
	WaitForAllJobLists();
	for ( int i = 0; i < MAX_JOB_THREADS; i++ ) {
		threads[i].StopThread();
	}
	initialized = false;
}

/*
========================
idParallelJobManagerLocal::AllocJobList
========================
*/
idParallelJobList *idParallelJobManagerLocal::AllocJobList( jobListId_t id, jobListPriority_t priority, unsigned int maxJobs, unsigned int maxSyncs, const idVec4 *color ) {
	if ( jobLists.Num() >= MAX_JOBLISTS ) {
		assert( 0 );	// increase MAX_JOBLISTS
		return NULL;
	}
	idParallelJobList *jobList = new idParallelJobList( id, priority, maxJobs, maxSyncs, color );
	jobLists.Append( jobList );
	return jobList;
}

/*
========================
idParallelJobManagerLocal::FreeJobList
========================
*/
void idParallelJobManagerLocal::FreeJobList( idParallelJobList *jobList ) {
	if ( jobList == NULL ) {
		return;
	}
	int index = jobLists.FindIndex( jobList );
	if ( index < 0 ) {
		assert( 0 );
		return;
	}
	jobList->Wait();
	// Wait for all job threads to finish, because they may still have an old version of this list queued.
	// Lists can use more than GetNumProcessingUnits() threads, so this has to be all of them.
	for ( int i = 0; i < MAX_JOB_THREADS; i++ ) {
		threads[i].WaitForThread();
	}
	jobLists.RemoveIndex( index );
	delete jobList;
}

/*
========================
idParallelJobManagerLocal::GetNumJobLists
========================
*/
int idParallelJobManagerLocal::GetNumJobLists() const {
	return jobLists.Num();
}

/*
========================
idParallelJobManagerLocal::GetNumFreeJobLists
========================
*/
int idParallelJobManagerLocal::GetNumFreeJobLists() const {
	return MAX_JOBLISTS - jobLists.Num();
}

/*
========================
idParallelJobManagerLocal::GetJobList
========================
*/
idParallelJobList *idParallelJobManagerLocal::GetJobList( int index ) {
	return jobLists[index];
}

/*
========================
idParallelJobManagerLocal::GetNumProcessingUnits
========================
*/
int idParallelJobManagerLocal::GetNumProcessingUnits() {
	int numThreads = jobs_numThreads.GetInteger();
	if ( numThreads < 0 ) {
		// leave a core for the thread that submits the jobs
		numThreads = Min( numLogicalCpuCores - 1, MAX_AUTO_JOB_THREADS );
	}
	return Min( numThreads, MAX_JOB_THREADS );
}

/*
========================
idParallelJobManagerLocal::GetLogicalCpuCores
========================
*/
int idParallelJobManagerLocal::GetLogicalCpuCores() const {
	return numLogicalCpuCores;
}

/*
========================
idParallelJobManagerLocal::WaitForAllJobLists
========================
*/
void idParallelJobManagerLocal::WaitForAllJobLists() {
	// wait for all job lists to complete
	for ( int i = 0; i < jobLists.Num(); i++ ) {
		jobLists[i]->Wait();
	}
}

/*
========================
idParallelJobManagerLocal::Submit
========================
*/
void idParallelJobManagerLocal::Submit( idParallelJobList_Threads *jobList, int parallelism ) {
	// determine the number of threads to use
	int numThreads;
	if ( !initialized ) {
		numThreads = 0;
	} else if ( parallelism == JOBLIST_PARALLELISM_DEFAULT ) {
		numThreads = GetNumProcessingUnits();
	} else if ( parallelism == JOBLIST_PARALLELISM_MAX_CORES ) {
		numThreads = numLogicalCpuCores;
	} else if ( parallelism == JOBLIST_PARALLELISM_MAX_THREADS ) {
		numThreads = MAX_JOB_THREADS;
	} else {
		numThreads = parallelism;
	}
	numThreads = Min( numThreads, MAX_JOB_THREADS );

	if ( numThreads <= 0 ) {
		// run all the jobs right here
		while ( jobList->WaitForOtherJobList() ) {
			Sys_Yield();
		}
		threadJobListState_t state( jobList, jobList->GetVersion() );
		jobList->RunJobs( 0, state, false );
		return;
	}

	for ( int i = 0; i < numThreads; i++ ) {
		threads[i].AddJobList( jobList );
		threads[i].SignalWork();
	}
}
