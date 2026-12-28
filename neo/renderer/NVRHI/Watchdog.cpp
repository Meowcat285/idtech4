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

#include "Watchdog.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <thread>

static const int							WARN_SECONDS = 3;

// Never destroyed, because WatchdogThread still runs while the program ends. macOS throws an exception for a lock on
// a destroyed one
static std::mutex &							watchMutex = *new std::mutex;
static const char *							stepName = NULL;
static int									stepMaxSeconds = 0;
static std::chrono::steady_clock::time_point	stepStart;
static bool									stepWarned = false;
static std::string							systemReport;
static std::map<std::string, double>		stepTimes;

/*
================
SetStep
================
*/
static void SetStep( const char *name, int maxSeconds ) {
	stepName = name;
	stepMaxSeconds = maxSeconds;
	stepStart = std::chrono::steady_clock::now();
	stepWarned = false;
}

/*
================
WatchdogThread
================
*/
static void WatchdogThread() {
	while ( true ) {
		std::this_thread::sleep_for( std::chrono::milliseconds( 250 ) );
		std::lock_guard<std::mutex> lock( watchMutex );
		if ( stepName == NULL ) {
			continue;
		}
		const double seconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - stepStart ).count();
		if ( seconds > stepMaxSeconds ) {
			fprintf( stderr, "\nSTUCK: \"%s\" didn't return for %d seconds, so the program ends here.\n\n%s\n", stepName, stepMaxSeconds, systemReport.c_str() );
			fflush( stderr );
			fflush( stdout );
			// nothing can be cleaned up while the main thread is inside of the driver
			std::_Exit( 3 );
		}
		if ( seconds > WARN_SECONDS && !stepWarned ) {
			stepWarned = true;
			fprintf( stderr, "\"%s\" is taking longer than %d seconds\n", stepName, WARN_SECONDS );
		}
	}
}

/*
================
Watchdog_Start
================
*/
void Watchdog_Start() {
	std::thread( WatchdogThread ).detach();
}

/*
================
Watchdog_SetReport
================
*/
void Watchdog_SetReport( const std::string &report ) {
	std::lock_guard<std::mutex> lock( watchMutex );
	systemReport = report;
}

/*
================
Watchdog_TakeTime
================
*/
double Watchdog_TakeTime( const std::string &name ) {
	std::lock_guard<std::mutex> lock( watchMutex );
	const double milliseconds = stepTimes[name];
	stepTimes[name] = 0.0;
	return milliseconds;
}

/*
================
idWatchedStep::idWatchedStep
================
*/
idWatchedStep::idWatchedStep( const char *name, int maxSeconds ) {
	std::lock_guard<std::mutex> lock( watchMutex );
	oldName = stepName;
	oldMaxSeconds = stepMaxSeconds;
	SetStep( name, maxSeconds );
	start = stepStart;
}

/*
================
idWatchedStep::~idWatchedStep
================
*/
idWatchedStep::~idWatchedStep() {
	std::lock_guard<std::mutex> lock( watchMutex );
	stepTimes[stepName] += std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count();
	SetStep( oldName, oldMaxSeconds );
}
