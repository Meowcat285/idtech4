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

#include "sys/sys_sdl.h"

#include "sys/platform.h"
#include "framework/FileSystem.h"
#include "framework/Licensee.h"
#include "framework/Project.h"
#include "framework/KeyInput.h"

#include "sys/sys_local.h"

const char * sysLanguageNames[] = {
	"english", "spanish", "italian", "german", "french", "russian",
	"polish", "korean", "japanese", "chinese", NULL
};

idCVar sys_lang( "sys_lang", "english", CVAR_SYSTEM | CVAR_ARCHIVE,  "", sysLanguageNames, idCmdSystem::ArgCompletion_String<sysLanguageNames> );

idSysLocal			sysLocal;
idSys *				sys = &sysLocal;

/*
===============================================================================

	The game that this program was exported for

	The log is opened before idLib and the file system exist, so this can't use them, and only reads as much of
	the project file as it needs. The launcher always writes "folder" into the project file of an export.

===============================================================================
*/

typedef struct {
	char		name[ 256 ];
	char		folder[ 128 ];
} exportedGame_t;

/*
================
FindProjectFile

Stops at the second one, because a folder with several isn't an export
================
*/
static SDL_EnumerationResult SDLCALL FindProjectFile( void *userdata, const char *dirname, const char *fname ) {
	char *			path = (char *)userdata;
	const size_t	length = SDL_strlen( fname );
	const size_t	extension = sizeof( PROJECT_FILE_EXTENSION ) - 1;

	if ( length <= extension || SDL_strcasecmp( fname + length - extension, PROJECT_FILE_EXTENSION ) ) {
		return SDL_ENUM_CONTINUE;
	}
	if ( path[ 0 ] ) {
		path[ 0 ] = '\0';
		return SDL_ENUM_SUCCESS;
	}
	SDL_snprintf( path, MAX_OSPATH, "%s%s", dirname, fname );
	return SDL_ENUM_CONTINUE;
}

/*
================
ReadQuoted

Copies the next quoted text and returns what comes after it, or NULL if there is none
================
*/
static const char *ReadQuoted( const char *text, char *out, size_t size ) {
	const char *start = SDL_strchr( text, '"' );
	const char *end = start ? SDL_strchr( start + 1, '"' ) : NULL;

	if ( !end ) {
		return NULL;
	}
	// without cutting a UTF-8 character in half
	const size_t length = end - start - 1;
	SDL_utf8strlcpy( out, start + 1, SDL_min( length + 1, size ) );
	return end + 1;
}

/*
================
LoadExportedGame
================
*/
static exportedGame_t LoadExportedGame( void ) {
	exportedGame_t	game = {};
	char			path[ MAX_OSPATH ] = {};
	char			key[ 64 ], value[ 256 ];
	// on macOS, this is the folder Resources in the app
	const char *	folder = SDL_GetBasePath();

	if ( !folder || !SDL_EnumerateDirectory( folder, FindProjectFile, path ) || !path[ 0 ] ) {
		return game;
	}
	char *text = (char *)SDL_LoadFile( path, NULL );	// ends with a 0
	const char *s = text ? SDL_strchr( text, '{' ) : NULL;
	while ( s && ( s = ReadQuoted( s, key, sizeof( key ) ) ) != NULL && ( s = ReadQuoted( s, value, sizeof( value ) ) ) != NULL ) {
		if ( !SDL_strcasecmp( key, "name" ) ) {
			SDL_strlcpy( game.name, value, sizeof( game.name ) );
		} else if ( !SDL_strcasecmp( key, "folder" ) ) {
			SDL_strlcpy( game.folder, value, sizeof( game.folder ) );
		}
	}
	SDL_free( text );

	// idProject would change any other characters, and then the log wouldn't be where the savegames are
	const size_t valid = strspn( game.folder, "abcdefghijklmnopqrstuvwxyz0123456789_-" );
	if ( !game.name[ 0 ] || !game.folder[ 0 ] || game.folder[ valid ] ) {
		return exportedGame_t();
	}
	return game;
}

static const exportedGame_t &GetExportedGame( void ) {
	static const exportedGame_t game = LoadExportedGame();
	return game;
}

bool Sys_IsExportedGame( void ) {
	return GetExportedGame().folder[ 0 ] != '\0';
}

const char *Sys_GetGameName( void ) {
	return Sys_IsExportedGame() ? GetExportedGame().name : ENGINE_NAME;
}

const char *Sys_GetGameFolder( void ) {
	return Sys_IsExportedGame() ? GetExportedGame().folder : ENGINE_NAME;
}

void idSysLocal::DebugPrintf( const char *fmt, ... ) {
	va_list argptr;

	va_start( argptr, fmt );
	Sys_DebugVPrintf( fmt, argptr );
	va_end( argptr );
}

void idSysLocal::DebugVPrintf( const char *fmt, va_list arg ) {
	Sys_DebugVPrintf( fmt, arg );
}

unsigned int idSysLocal::GetMilliseconds( void ) {
	return Sys_Milliseconds();
}

int idSysLocal::GetProcessorId( void ) {
	return Sys_GetProcessorId();
}

void idSysLocal::FPU_SetFTZ( bool enable ) {
	Sys_FPU_SetFTZ( enable );
}

void idSysLocal::FPU_SetDAZ( bool enable ) {
	Sys_FPU_SetDAZ( enable );
}

bool idSysLocal::LockMemory( void *ptr, int bytes ) {
	return Sys_LockMemory( ptr, bytes );
}

bool idSysLocal::UnlockMemory( void *ptr, int bytes ) {
	return Sys_UnlockMemory( ptr, bytes );
}

uintptr_t idSysLocal::DLL_Load( const char *dllName ) {
	return Sys_DLL_Load( dllName );
}

void *idSysLocal::DLL_GetProcAddress( uintptr_t dllHandle, const char *procName ) {
	return Sys_DLL_GetProcAddress( dllHandle, procName );
}

void idSysLocal::DLL_Unload( uintptr_t dllHandle ) {
	Sys_DLL_Unload( dllHandle );
}

void idSysLocal::DLL_GetFileName( const char *baseName, char *dllName, int maxLength ) {
	idStr::snPrintf( dllName, maxLength, "%s" BUILD_LIBRARY_SUFFIX, baseName );
}

sysEvent_t idSysLocal::GenerateMouseButtonEvent( int button, bool down ) {
	sysEvent_t ev;
	ev.evType = SE_KEY;
	ev.evValue = K_MOUSE1 + button - 1;
	ev.evValue2 = down;
	ev.evPtrLength = 0;
	ev.evPtr = NULL;
	return ev;
}

sysEvent_t idSysLocal::GenerateMouseMoveEvent( int deltax, int deltay ) {
	sysEvent_t ev;
	ev.evType = SE_MOUSE;
	ev.evValue = deltax;
	ev.evValue2 = deltay;
	ev.evPtrLength = 0;
	ev.evPtr = NULL;
	return ev;
}

/*
=================
Sys_TimeStampToStr
=================
*/
const char *Sys_TimeStampToStr( ID_TIME_T timeStamp ) {
	static char timeString[MAX_STRING_CHARS];
	timeString[0] = '\0';

	tm*	time = localtime( &timeStamp );
	idStr out;

	idStr lang = cvarSystem->GetCVarString( "sys_lang" );
	if ( lang.Icmp( "english" ) == 0 ) {
		// english gets "month/day/year  hour:min" + "am" or "pm"
		out = va( "%02d", time->tm_mon + 1 );
		out += "/";
		out += va( "%02d", time->tm_mday );
		out += "/";
		out += va( "%d", time->tm_year + 1900 );
		out += "\t";
		if ( time->tm_hour > 12 ) {
			out += va( "%02d", time->tm_hour - 12 );
		} else if ( time->tm_hour == 0 ) {
				out += "12";
		} else {
			out += va( "%02d", time->tm_hour );
		}
		out += ":";
		out +=va( "%02d", time->tm_min );
		if ( time->tm_hour >= 12 ) {
			out += "pm";
		} else {
			out += "am";
		}
	} else {
		// europeans get "day/month/year  24hour:min"
		out = va( "%02d", time->tm_mday );
		out += "/";
		out += va( "%02d", time->tm_mon + 1 );
		out += "/";
		out += va( "%d", time->tm_year + 1900 );
		out += "\t";
		out += va( "%02d", time->tm_hour );
		out += ":";
		out += va( "%02d", time->tm_min );
	}
	idStr::Copynz( timeString, out, sizeof( timeString ) );

	return timeString;
}
