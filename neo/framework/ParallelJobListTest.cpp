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
#include "idlib/CmdArgs.h"
#include "idlib/Heap.h"
#include "idlib/Str.h"
#include "framework/Common.h"
#include "framework/Thread.h"

#include "framework/ParallelJobList.h"

/*
===============================================================================

	Test of the parallel job lists

===============================================================================
*/

static const int NUM_TEST_JOBS		= 1000;
static const int NUM_TEST_PHASES	= 4;

struct testJob_t {
	int							phase;
	int							numRuns;		// not atomic on purpose, only one thread may run the job
	bool						failed;
	idSysInterlockedInteger *	phaseCount;		// jobs that are done for each phase
};

/*
================
TestJob_Phase

Checks that all jobs of the phases before this one are done
================
*/
static void TestJob_Phase( void *data ) {
	testJob_t *job = static_cast<testJob_t *>( data );

	for ( int i = 0; i < job->phase; i++ ) {
		if ( job->phaseCount[i].GetValue() != NUM_TEST_JOBS ) {
			job->failed = true;
		}
	}
	job->numRuns++;
	job->phaseCount[job->phase].Increment();
}
REGISTER_PARALLEL_JOB( TestJob_Phase, "TestJob_Phase" );

/*
================
TestJob_Memory

Allocates memory in the ways that jobs are allowed to
================
*/
static void TestJob_Memory( void *data ) {
	testJob_t *job = static_cast<testJob_t *>( data );
	const int id = job->phase;
	byte *blocks[16];

	for ( int i = 0; i < 16; i++ ) {
		int size = 1 + ( ( id * 31 + i * 977 ) % 5000 );
		blocks[i] = (byte *)( ( i & 1 ) ? Mem_Alloc16( size ) : Mem_Alloc( size ) );
		memset( blocks[i], ( id + i ) & 255, size );
	}
	for ( int i = 0; i < 16; i++ ) {
		int size = 1 + ( ( id * 31 + i * 977 ) % 5000 );
		if ( blocks[i][0] != ( ( id + i ) & 255 ) || blocks[i][size - 1] != ( ( id + i ) & 255 ) ) {
			job->failed = true;
		}
		if ( i & 1 ) {
			Mem_Free16( blocks[i] );
		} else {
			Mem_Free( blocks[i] );
		}
	}

	idStr text = "a string that is too long for the buffer in idStr: ";
	text += va( "%d %s", id, va( "%d", id + 1 ) );
	int first = 0, second = 0;
	if ( sscanf( text.c_str() + text.Find( ':' ) + 1, "%d %d", &first, &second ) != 2 || first != id || second != id + 1 ) {
		job->failed = true;
	}
	job->numRuns++;
}
REGISTER_PARALLEL_JOB( TestJob_Memory, "TestJob_Memory" );

/*
================
TestJob_Work

Only keeps the CPU busy
================
*/
static void TestJob_Work( void *data ) {
	testJob_t *job = static_cast<testJob_t *>( data );
	unsigned int value = job->phase;

	for ( int i = 0; i < 100000; i++ ) {
		value = value * 1664525u + 1013904223u;
	}
	job->numRuns = value | 1;
}
REGISTER_PARALLEL_JOB( TestJob_Work, "TestJob_Work" );

/*
================
TestJobs_Check
================
*/
static bool TestJobs_Check( const testJob_t *jobs, int numJobs ) {
	for ( int i = 0; i < numJobs; i++ ) {
		if ( jobs[i].numRuns != 1 || jobs[i].failed ) {
			return false;
		}
	}
	return true;
}

/*
================
TestJobs_Run

Runs one round of all tests, returns the name of the first one that failed or NULL
================
*/
static const char *TestJobs_Run( testJob_t *jobs, int parallelism, jobListPriority_t priority ) {
	const int numJobs = NUM_TEST_JOBS * NUM_TEST_PHASES;
	idSysInterlockedInteger phaseCount[NUM_TEST_PHASES];
	const char *failed = NULL;

	// the phases are separated by sync points
	for ( int i = 0; i < numJobs; i++ ) {
		jobs[i].phase = i / NUM_TEST_JOBS;
		jobs[i].numRuns = 0;
		jobs[i].failed = false;
		jobs[i].phaseCount = phaseCount;
	}
	idParallelJobList *jobList = parallelJobManager->AllocJobList( JOBLIST_UTILITY, priority, numJobs, NUM_TEST_PHASES, NULL );
	if ( !jobList ) {
		return "allocating a list";
	}
	for ( int i = 0; i < numJobs; i++ ) {
		if ( i > 0 && i % NUM_TEST_JOBS == 0 ) {
			jobList->InsertSyncPoint( SYNC_SIGNAL );
			jobList->InsertSyncPoint( SYNC_SYNCHRONIZE );
		}
		jobList->AddJob( TestJob_Phase, &jobs[i] );
	}
	jobList->Submit( NULL, parallelism );
	jobList->Wait();
	if ( !TestJobs_Check( jobs, numJobs ) || jobList->GetNumExecutedJobs() != (unsigned int)numJobs ) {
		failed = "sync points";
	}

	// every phase is a list that waits for the one before it
	idParallelJobList *phaseLists[NUM_TEST_PHASES];
	for ( int phase = 0; phase < NUM_TEST_PHASES; phase++ ) {
		phaseLists[phase] = parallelJobManager->AllocJobList( JOBLIST_UTILITY, priority, NUM_TEST_JOBS, 0, NULL );
		phaseCount[phase].SetValue( 0 );
		for ( int i = 0; i < NUM_TEST_JOBS; i++ ) {
			testJob_t &job = jobs[phase * NUM_TEST_JOBS + i];
			job.numRuns = 0;
			job.failed = false;
			phaseLists[phase]->AddJob( TestJob_Phase, &job );
		}
	}
	for ( int phase = 0; phase < NUM_TEST_PHASES; phase++ ) {
		phaseLists[phase]->Submit( phase > 0 ? phaseLists[phase - 1] : NULL, parallelism );
	}
	for ( int phase = 0; phase < NUM_TEST_PHASES; phase++ ) {
		phaseLists[phase]->Wait();
		parallelJobManager->FreeJobList( phaseLists[phase] );
	}
	if ( !failed && !TestJobs_Check( jobs, numJobs ) ) {
		failed = "lists that wait for each other";
	}

	// uses the first list again
	for ( int i = 0; i < numJobs; i++ ) {
		jobs[i].phase = i;
		jobs[i].numRuns = 0;
		jobs[i].failed = false;
		jobList->AddJob( TestJob_Memory, &jobs[i] );
	}
	jobList->Submit( NULL, parallelism );
	while ( !jobList->TryWait() ) {
		// let this thread use the memory functions too
		Mem_Free( Mem_Alloc( 100 ) );
	}
	parallelJobManager->FreeJobList( jobList );
	if ( !failed && !TestJobs_Check( jobs, numJobs ) ) {
		failed = "allocating memory in jobs";
	}

	return failed;
}

/*
================
TestJobs_f
================
*/
void TestJobs_f( const idCmdArgs &args ) {
	static const int parallelism[] = { 0, 1, 2, 3, JOBLIST_PARALLELISM_DEFAULT, JOBLIST_PARALLELISM_MAX_CORES, JOBLIST_PARALLELISM_MAX_THREADS };
	const int numRounds = ( args.Argc() > 1 ) ? Max( 1, atoi( args.Argv( 1 ) ) ) : 20;

	testJob_t *jobs = new testJob_t[NUM_TEST_JOBS * NUM_TEST_PHASES];

	for ( int round = 0; round < numRounds; round++ ) {
		for ( unsigned int i = 0; i < sizeof( parallelism ) / sizeof( parallelism[0] ); i++ ) {
			for ( int priority = JOBLIST_PRIORITY_LOW; priority <= JOBLIST_PRIORITY_HIGH; priority++ ) {
				const char *failed = TestJobs_Run( jobs, parallelism[i], (jobListPriority_t)priority );
				if ( failed ) {
					common->Printf( "testJobs FAILED: %s (parallelism %d, priority %d, round %d)\n", failed, parallelism[i], priority, round );
					delete[] jobs;
					return;
				}
			}
		}
	}

	const int numCores = parallelJobManager->GetLogicalCpuCores();
	uint64_t singleTime = 0;
	idParallelJobList *jobList = parallelJobManager->AllocJobList( JOBLIST_UTILITY, JOBLIST_PRIORITY_HIGH, NUM_TEST_JOBS, 0, NULL );
	for ( int numThreads = 1; ; numThreads = Min( numThreads * 2, numCores ) ) {
		for ( int i = 0; i < NUM_TEST_JOBS; i++ ) {
			jobs[i].phase = i;
			jobList->AddJob( TestJob_Work, &jobs[i] );
		}
		jobList->Submit( NULL, numThreads );
		jobList->Wait();

		uint64_t time = Max( jobList->GetFinishTimeMicroSec() - jobList->GetSubmitTimeMicroSec(), (uint64_t)1 );
		if ( numThreads == 1 ) {
			singleTime = time;
		}
		common->Printf( "%2d threads: %7.2f ms, %5.2f times as fast\n", numThreads, time * 0.001, (double)singleTime / time );
		if ( numThreads >= numCores ) {
			break;
		}
	}
	parallelJobManager->FreeJobList( jobList );
	delete[] jobs;

	common->Printf( "testJobs passed\n" );
}
