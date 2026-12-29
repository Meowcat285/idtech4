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

#include <sys/param.h>
#include <sys/ucontext.h>
#include <unistd.h>
#include <fenv.h>
#include <mach/thread_status.h>
#include <mach-o/dyld.h> // _NSGetExecutablePath
#include <AppKit/AppKit.h>
#include "sys/platform.h"

#include <sys/types.h>
#include <sys/sysctl.h>

#include "idlib/Str.h"
#include "framework/Common.h"
#include "framework/Licensee.h"

#include "sys/posix/posix_public.h"

// usually the following would be from SDL_main.h,
// so this file needs no SDL headers
extern "C" int SDL_main( int argc, char *argv[] );

static char base_path[MAXPATHLEN];
static char exe_path[MAXPATHLEN];
static char save_path[MAXPATHLEN];
static char log_path[MAXPATHLEN];


const char* Posix_GetExePath() {
	return exe_path;
}

const char* Posix_GetSavePath() {
	return save_path;
}

const char* Posix_GetLogPath() {
	return log_path;
}

bool Sys_GetPath(sysPath_t type, idStr &path) {
	switch(type) {
	case PATH_BASE:
		path = base_path;
		return true;

	case PATH_CONFIG:
	case PATH_SAVE:
		path = save_path;
		return true;

	case PATH_EXE:
		path = exe_path;
		return true;
	}

	return false;
}

/*
===============
Sys_Shutdown
===============
*/
void Sys_Shutdown( void ) {
	Posix_Shutdown();
}

/*
================
Sys_GetSystemRam
returns in megabytes
================
*/
int Sys_GetSystemRam( void ) {
	// from https://discussions.apple.com/thread/1775836?answerId=8396559022#8396559022
	// should work (at least) from the Mac OSX 10.2.8 SDK on
	int mib[2];
	uint64_t memsize;
	size_t len;
	mib[0] = CTL_HW;
	mib[1] = HW_MEMSIZE; /* uint64_t: physical ram size */
	len = sizeof(memsize);
	if(sysctl(mib, 2, &memsize, &len, NULL, 0) == 0) {
		return (int)(memsize / (1024*1024));
	}
	else
		return 1024;
}

/*
===============
SetPaths
===============
*/
static void SetPaths( const char *exePath ) {
	char *snap;

	strncpy( exe_path, exePath, sizeof( exe_path )-1 );
	exe_path[sizeof( exe_path )-1] = '\0';
	// same for save_path for Posix_GetSavePath()
	const char *home = [NSHomeDirectory() cStringUsingEncoding:NSUTF8StringEncoding];
	D3_snprintfC99( log_path, sizeof( log_path ), "%s/Library/Application Support/%s", home, Sys_GetGameFolder() );
	// an exported game has a folder of its own there, the projects of the engine share one
	D3_snprintfC99( save_path, sizeof( save_path ), "%s/Library/Application Support%s", home, Sys_IsExportedGame() ? "" : "/" ENGINE_NAME );
	// and preinitializing basepath is easy enough so do that as well
	strncpy( base_path, exe_path, sizeof( base_path )-1 );
	base_path[sizeof( base_path )-1] = '\0';
	snap = strrchr( base_path, '/' );
	if ( snap ) {
		*snap = '\0';
	}
}

/*
===============
Posix_InitPaths

For programs that aren't in an app
===============
*/
void Posix_InitPaths( const char *argv0 ) {
	NSAutoreleasePool	*pool = [[NSAutoreleasePool alloc] init];
	char				path[MAXPATHLEN];
	char				realPath[MAXPATHLEN];
	uint32_t			size = sizeof( path );

	if ( _NSGetExecutablePath( path, &size ) != 0 ) {
		D3_snprintfC99( path, sizeof( path ), "%s", argv0 ? argv0 : "" );
	}
	SetPaths( realpath( path, realPath ) ? realPath : path );

	[pool release];
}

/*
===============
main
===============
*/
int SDL_main( int argc, char *argv[] ) {
	NSAutoreleasePool *pool;

	pool = [[NSAutoreleasePool alloc] init];

	if (![[NSFileManager defaultManager] changeCurrentDirectoryPath:[[NSBundle mainBundle] resourcePath]])
		Sys_Error("Could not access application resources");

	// DG: set exe_path so Posix_InitSignalHandlers() can call Posix_GetExePath()
	SetPaths( [ [ [ NSBundle mainBundle ] bundlePath ] cStringUsingEncoding:NSUTF8StringEncoding ] );

	Posix_InitSignalHandlers(); // DG: added signal handlers for POSIX platforms

	if (argc > 1)
		common->Init(argc - 1, &argv[1]);
	else
		common->Init(0, NULL);

	[NSApp activateIgnoringOtherApps:YES];

	while (1) {
		common->Frame();

		// We should think about doing this less frequently than every frame
		[pool release];
		pool = [[NSAutoreleasePool alloc] init];
	}

	[pool release];
}
