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
#include "idlib/LangDict.h"
#include "idlib/math/Simd.h"
#include "idlib/MapFile.h"
#include "framework/Common.h"
#include "framework/CmdSystem.h"
#include "framework/CVarSystem.h"
#include "framework/DeclManager.h"
#include "framework/FileSystem.h"
#include "framework/UsercmdGen.h"
#include "renderer/RenderSystem.h"
#include "sys/sys_public.h"
#include "sys/sys_sdl.h"

#include "tools/compilers/compiler_public.h"

/*
===============================================================================

	Compiles maps on the command line, without the game.

	Keeping the compiler apart from the game with an idCommon of its own, and
	printing little by default, are ideas from the dmap tool of RBDOOM-3-BFG.

===============================================================================
*/

/*
===============================================================================

	idCommonMapCompiler

	Prints to the terminal. The other functions are only needed while a game runs.

===============================================================================
*/

#define MAX_PRINT_MSG_SIZE	4096

class idCommonMapCompiler : public idCommon {
public:
								idCommonMapCompiler( void );

	virtual void				Init( int argc, char **argv ) {}
	virtual void				Shutdown( void ) {}
	virtual void				Quit( void );
	virtual bool				IsInitialized( void ) const { return true; }
	virtual void				Frame( void ) {}
	virtual void				GUIFrame( bool execCmd, bool network ) {}
	virtual void				Async( void ) {}
	virtual void				StartupVariable( const char *match, bool once ) {}
	virtual void				InitTool( const toolFlag_t tool, const idDict *dict ) {}
	virtual void				ActivateTool( bool active ) {}
	virtual void				WriteConfigToFile( const char *filename ) {}
	virtual void				WriteFlaggedCVarsToFile( const char *filename, int flags, const char *setCmd ) {}
	virtual void				SetRefreshOnPrint( bool set ) {}
	virtual void				Printf( const char *fmt, ... ) id_attribute((format(printf,2,3)));
	virtual void				VPrintf( const char *fmt, va_list arg );
	virtual void				DPrintf( const char *fmt, ... ) id_attribute((format(printf,2,3)));
	virtual void				Warning( const char *fmt, ... ) id_attribute((format(printf,2,3)));
	virtual void				DWarning( const char *fmt, ...) id_attribute((format(printf,2,3)));
	virtual void				PrintWarnings( void ) {}		// they are printed right away
	virtual void				ClearWarnings( const char *reason ) {}
	virtual void				Error( const char *fmt, ... ) id_attribute((format(printf,2,3)));
	virtual void				FatalError( const char *fmt, ... ) id_attribute((format(printf,2,3)));
	virtual const idLangDict *	GetLanguageDict( void ) { return &languageDict; }
	virtual const char *		KeysFromBinding( const char *bind ) { return ""; }
	virtual const char *		BindingFromKey( const char *key ) { return ""; }
	virtual int					ButtonState( int key ) { return 0; }
	virtual int					KeyState( int key ) { return 0; }
	virtual bool				SetCallback( CallbackType cbt, FunctionPointer cb, void *userArg ) { return false; }
	virtual int					GetEngineHz( void ) const { return USERCMD_HZ; }
	virtual void				ShowDebugStat( const char *section, const char *name, const char *fmt, ... ) id_attribute((format(printf,4,5))) {}
	virtual void				BeginProfileScope( const char *name, profileWait_t wait ) {}
	virtual void				EndProfileScope( void ) {}

	void						SetQuiet( bool set ) { quiet = set; }

private:
	bool						quiet;				// only print errors
	idLangDict					languageDict;		// empty
};

static idCommonMapCompiler	commonMapCompiler;

/*
================
Exit

Everything is already written to disk, so there is nothing left to clean up
================
*/
static void Exit( int code ) {
	fflush( stdout );
	fflush( stderr );
	_Exit( code );
}

/*
================
idCommonMapCompiler::idCommonMapCompiler
================
*/
idCommonMapCompiler::idCommonMapCompiler( void ) {
	quiet = false;
}

/*
================
idCommonMapCompiler::Quit
================
*/
void idCommonMapCompiler::Quit( void ) {
	Exit( 1 );
}

/*
================
idCommonMapCompiler::VPrintf
================
*/
void idCommonMapCompiler::VPrintf( const char *fmt, va_list arg ) {
	char msg[MAX_PRINT_MSG_SIZE];

	if ( quiet ) {
		return;
	}
	idStr::vsnPrintf( msg, sizeof( msg ), fmt, arg );
	msg[sizeof( msg ) - 1] = '\0';
	idStr::RemoveColors( msg );
	fputs( msg, stdout );
}

/*
================
idCommonMapCompiler::Printf
================
*/
void idCommonMapCompiler::Printf( const char *fmt, ... ) {
	va_list argptr;

	va_start( argptr, fmt );
	VPrintf( fmt, argptr );
	va_end( argptr );
}

/*
================
idCommonMapCompiler::DPrintf
================
*/
void idCommonMapCompiler::DPrintf( const char *fmt, ... ) {
	va_list argptr;

	if ( !cvarSystem->IsInitialized() || !com_developer.GetBool() ) {
		return;
	}
	va_start( argptr, fmt );
	VPrintf( fmt, argptr );
	va_end( argptr );
}

/*
================
idCommonMapCompiler::Warning
================
*/
void idCommonMapCompiler::Warning( const char *fmt, ... ) {
	va_list	argptr;
	char	msg[MAX_PRINT_MSG_SIZE];

	va_start( argptr, fmt );
	idStr::vsnPrintf( msg, sizeof( msg ), fmt, argptr );
	va_end( argptr );
	msg[sizeof( msg ) - 1] = '\0';

	Printf( "WARNING: %s\n", msg );
}

/*
================
idCommonMapCompiler::DWarning
================
*/
void idCommonMapCompiler::DWarning( const char *fmt, ... ) {
	va_list	argptr;
	char	msg[MAX_PRINT_MSG_SIZE];

	if ( !cvarSystem->IsInitialized() || !com_developer.GetBool() ) {
		return;
	}
	va_start( argptr, fmt );
	idStr::vsnPrintf( msg, sizeof( msg ), fmt, argptr );
	va_end( argptr );
	msg[sizeof( msg ) - 1] = '\0';

	Printf( "WARNING: %s\n", msg );
}

/*
================
idCommonMapCompiler::Error

main() catches it
================
*/
void idCommonMapCompiler::Error( const char *fmt, ... ) {
	va_list	argptr;
	char	msg[MAX_STRING_CHARS];

	va_start( argptr, fmt );
	idStr::vsnPrintf( msg, sizeof( msg ), fmt, argptr );
	va_end( argptr );
	msg[sizeof( msg ) - 1] = '\0';

	throw idException( msg );
}

/*
================
idCommonMapCompiler::FatalError
================
*/
void idCommonMapCompiler::FatalError( const char *fmt, ... ) {
	va_list	argptr;
	char	msg[MAX_PRINT_MSG_SIZE];

	va_start( argptr, fmt );
	idStr::vsnPrintf( msg, sizeof( msg ), fmt, argptr );
	va_end( argptr );
	msg[sizeof( msg ) - 1] = '\0';

	fflush( stdout );
	fprintf( stderr, "ERROR: %s\n", msg );
	Exit( 1 );
}

/*
===============================================================================

	Command line

===============================================================================
*/

typedef struct compilerArgs_s {
	bool					verbose;
	levelCompileOptions_t	options;
	idStr					import;				// an old .map file to turn into a level
	idStr					project;
	idStrList				maps;
	idStrList				cvars;				// name, value, name, value...
} compilerArgs_t;

static const char *usage =
	"Makes the files for collision and AI navigation of levels, so that they load faster and\n"
	"AI finds its way. Only the files that aren't up to date are made again.\n"
	"\n"
	"usage: mapcompiler [options] <project> <map> [<map> ...]\n"
	"       mapcompiler -import <file.map> <project> <map>\n"
	"\n"
	"  <project>          the folder of a project, or its .idproject file\n"
	"  <map>              name of a map in the project's content/maps folder\n"
	"\n"
	"  -v                 print more about each step\n"
	"  -force             also make the files again that are up to date\n"
	"  -noNav             don't create the files for AI navigation\n"
	"  -noCM              don't create the file for collision\n"
	"  -import <file.map> make a new level from a .map file of another editor, without compiling it\n"
	"  +set <name> <value>  set a console variable, for example fs_basepath\n"
	"\n"
	"The exit code is 0 if all maps were compiled, and 1 if anything failed.\n";

/*
================
UsageError
================
*/
static bool UsageError( const char *problem, const char *name ) {
	fprintf( stderr, "ERROR: %s%s\nmapcompiler --help shows how to use it.\n", problem, name );
	return false;
}

/*
================
ParseArguments
================
*/
static bool ParseArguments( int argc, char **argv, compilerArgs_t &args ) {
	args.verbose = false;
	args.options.collision = true;
	args.options.navigation = true;
	args.options.force = false;

	for ( int i = 1; i < argc; i++ ) {
		const char *arg = argv[i];

		if ( !idStr::Icmp( arg, "+set" ) ) {
			if ( i + 2 >= argc ) {
				return UsageError( "+set needs a name and a value", "" );
			}
			args.cvars.Append( argv[++i] );
			args.cvars.Append( argv[++i] );
			continue;
		}
		if ( arg[0] == '-' ) {
			if ( !idStr::Icmp( arg, "-import" ) ) {
				if ( ++i >= argc ) {
					return UsageError( "a file is missing after ", arg );
				}
				args.import = argv[i];
			} else if ( !idStr::Icmp( arg, "-v" ) ) {
				args.verbose = true;
			} else if ( !idStr::Icmp( arg, "-force" ) ) {
				args.options.force = true;
			} else if ( !idStr::Icmp( arg, "-noNav" ) ) {
				args.options.navigation = false;
			} else if ( !idStr::Icmp( arg, "-noCM" ) ) {
				args.options.collision = false;
			} else {
				return UsageError( "unknown option ", arg );
			}
			continue;
		}
		if ( args.project.Length() == 0 ) {
			args.project = arg;
		} else {
			args.maps.Append( arg );
		}
	}

	if ( args.project.Length() == 0 ) {
		return UsageError( "the project is missing", "" );
	}
	if ( args.maps.Num() == 0 ) {
		return UsageError( "the name of a map is missing", "" );
	}
	if ( args.import.Length() && args.maps.Num() != 1 ) {
		return UsageError( "-import makes a single level", "" );
	}
	return true;
}

/*
================
InitSystems

The parts of idCommonLocal::Init() and InitGame() that the compilers need
================
*/
static void InitSystems( const compilerArgs_t &args ) {
	SDL_Init( 0 );
	Sys_InitThreads();

	common = &commonMapCompiler;
	idLib::sys			= sys;
	idLib::common		= common;
	idLib::cvarSystem	= cvarSystem;
	idLib::fileSystem	= fileSystem;
	idLib::Init();

	// the start of the engine isn't interesting, except for its errors
	commonMapCompiler.SetQuiet( !args.verbose );

	cmdSystem->Init();
	cvarSystem->Init();
	idCVar::RegisterStaticVars();

	cvarSystem->SetCVarString( "fs_project", args.project );
	cvarSystem->SetCVarBool( "s_noSound", true );
#ifdef _WIN32
	cvarSystem->SetCVarBool( "win_outputEditString", false );	// there is no console window
#endif
	for ( int i = 0; i < args.cvars.Num(); i += 2 ) {
		cvarSystem->SetCVarString( args.cvars[i], args.cvars[i + 1] );
	}

	idSIMD::InitProcessor( "doom", false );

	fileSystem->Init();
	declManager->Init();
	MapCompiler_Init();
	renderSystem->Init();

	commonMapCompiler.SetQuiet( false );
}

/*
================
MeshOrVolume

What a brush or patch is in a level. Those that something can be seen of are meshes, the others are volumes.
Returns NULL for a brush that only separates areas, which nothing needs anymore
================
*/
static idMapPrimitive *MeshOrVolume( const idMapPrimitive *primitive ) {
	if ( primitive->GetType() == idMapPrimitive::TYPE_PATCH ) {
		return idMapMesh::FromPatch( *static_cast<const idMapPatch *>( primitive ) );
	}

	const idMapBrush *brush = static_cast<const idMapBrush *>( primitive );
	const char *material = NULL;

	for ( int i = 0; i < brush->GetNumSides(); i++ ) {
		const char *name = brush->GetSide( i )->GetMaterial();
		const idMaterial *side = declManager->FindMaterial( name );

		if ( side->GetContentFlags() & CONTENTS_AREAPORTAL ) {
			return NULL;
		}
		if ( side->IsDrawn() || side->SurfaceCastsShadow() ) {
			return idMapMesh::FromBrush( *brush );
		}
		// a volume has the same material on all sides
		if ( !material && ( side->GetContentFlags() & CONTENTS_REMOVE_UTIL ) ) {
			material = name;
		}
	}
	if ( !material ) {
		return NULL;
	}

	idMapBrush *volume = new idMapBrush();
	volume->id = brush->id;
	volume->epairs = brush->epairs;
	for ( int i = 0; i < brush->GetNumSides(); i++ ) {
		volume->AddSide( new idMapBrushSide( *brush->GetSide( i ) ) );
	}
	volume->SetVolume( material );
	return volume;
}

/*
================
ConvertLight

Doom 3 has one kind of light, whose keys decide what it is. Its brightness has no unit,
so the new one is about as bright halfway to the end of the light
================
*/
static void ConvertLight( idDict &epairs ) {
	idVec3	origin, vector;
	idMat3	rotation;
	idStr	texture = epairs.GetString( "texture" );
	idVec3	radius;

	texture.ToLower();
	if ( !epairs.GetVector( "light_origin", "", origin ) ) {
		epairs.GetVector( "origin", "0 0 0", origin );
	}
	if ( !epairs.GetMatrix( "light_rotation", "", rotation ) && !epairs.GetMatrix( "rotation", "", rotation ) ) {
		rotation = idAngles( 0.0f, epairs.GetFloat( "angle" ), 0.0f ).ToMat3();
	}
	if ( !epairs.GetVector( "light_radius", "300 300 300", radius ) && epairs.FindKey( "light" ) ) {
		radius.x = radius.y = radius.z = epairs.GetFloat( "light" );
	}

	if ( epairs.GetVector( "light_target", "", vector ) ) {
		idVec3 right, up;
		epairs.GetVector( "light_right", "0 0 0", right );
		epairs.GetVector( "light_up", "0 0 0", up );

		const float distance = Max( vector.Length(), 1.0f );
		const float angle = idMath::ClampFloat( 1.0f, 85.0f, RAD2DEG( idMath::ATan( Max( right.Length(), up.Length() ), distance ) ) );
		epairs.Set( "classname", "light_spot" );
		epairs.Set( "outer_angle", va( "%g", angle ) );
		epairs.Set( "inner_angle", va( "%g", angle * 0.7f ) );
		epairs.Set( "radius", va( "%g", distance ) );
		// four times as bright as a point light with the same lumens
		epairs.Set( "brightness", va( "%g", idMath::Rint( 157.0f * Square( distance * 0.0254f ) * 0.25f ) ) );
		vector /= distance;
		rotation = vector.ToMat3() * rotation;
	} else if ( epairs.GetBool( "parallel" ) ) {
		epairs.GetVector( "light_center", "0 0 1", vector );
		vector = -vector;
		vector.Normalize();
		epairs.Set( "classname", "light_directional" );
		epairs.Delete( "texture" );
		rotation = vector.ToMat3() * rotation;
	} else if ( texture.Find( "fog" ) >= 0 || texture.Find( "ambient" ) >= 0 ) {
		epairs.Set( "classname", "light_volume" );
		epairs.SetVector( "size", radius * 2.0f );
	} else {
		const float largest = Max( radius.x, Max( radius.y, radius.z ) );
		epairs.GetVector( "light_center", "0 0 0", vector );
		origin += vector * rotation;
		epairs.Set( "classname", "light_point" );
		epairs.Set( "radius", va( "%g", largest ) );
		epairs.Set( "brightness", va( "%g", idMath::Rint( 157.0f * Square( largest * 0.0254f ) ) ) );
		// these images only make the edges darker
		epairs.Delete( "texture" );
	}

	static const char *oldKeys[] = { "light", "light_origin", "light_rotation", "light_radius", "light_center", "light_target", "light_right", "light_up", "light_start", "light_end", "parallel", "angle" };
	for ( const char *key : oldKeys ) {
		epairs.Delete( key );
	}
	epairs.SetVector( "origin", origin );
	if ( rotation == mat3_identity ) {
		epairs.Delete( "rotation" );
	} else {
		epairs.Set( "rotation", rotation.ToString( 6 ) );
	}
}

/*
================
ImportMap
================
*/
static bool ImportMap( const char *file, const char *map ) {
	idMapFile	mapFile;
	idStr		name = map;

	name.BackSlashesToSlashes();
	name.StripFileExtension();
	if ( name.Icmpn( "maps/", 5 ) != 0 ) {
		name = "maps/" + name;
	}
	if ( fileSystem->ReadFile( name + ".level", NULL, NULL ) >= 0 ) {
		common->Warning( "%s.level already exists", name.c_str() );
		return false;
	}
	if ( !mapFile.Import( file ) ) {
		common->Warning( "couldn't read %s", file );
		return false;
	}

	int numMeshes = 0;
	int numVolumes = 0;
	int numRemoved = 0;
	for ( int i = 0; i < mapFile.GetNumEntities(); i++ ) {
		idMapEntity *mapEnt = mapFile.GetEntity( i );

		if ( !idStr::Icmp( mapEnt->epairs.GetString( "classname" ), "light" ) ) {
			ConvertLight( mapEnt->epairs );
		}
		for ( int j = mapEnt->GetNumPrimitives() - 1; j >= 0; j-- ) {
			idMapPrimitive *primitive = MeshOrVolume( mapEnt->GetPrimitive( j ) );

			if ( primitive && primitive->GetType() == idMapPrimitive::TYPE_MESH && static_cast<idMapMesh *>( primitive )->GetNumFaces() == 0 ) {
				delete primitive;
				primitive = NULL;
			}
			if ( !primitive ) {
				mapEnt->RemovePrimitive( j );
				numRemoved++;
				continue;
			}
			if ( primitive->GetType() == idMapPrimitive::TYPE_MESH ) {
				numMeshes++;
			} else {
				numVolumes++;
			}
			mapEnt->ReplacePrimitive( j, primitive );
		}
	}
	common->Printf( "%d meshes, %d volumes, %d brushes without any use left out\n", numMeshes, numVolumes, numRemoved );
	return mapFile.WriteNew( name );
}

/*
================
main
================
*/
int main( int argc, char **argv ) {
	compilerArgs_t	args;
	idStrList		failed;

	for ( int i = 1; i < argc; i++ ) {
		if ( !idStr::Icmp( argv[i], "--help" ) || !idStr::Icmp( argv[i], "-help" ) || !idStr::Icmp( argv[i], "-h" ) ) {
			fputs( usage, stdout );
			Exit( 0 );
		}
	}
	if ( argc < 2 ) {
		fputs( usage, stderr );
		Exit( 1 );
	}
	if ( !ParseArguments( argc, argv, args ) ) {
		Exit( 1 );
	}

	Sys_InitTool( argv[0] );

	try {
		InitSystems( args );

		if ( args.import.Length() ) {
			if ( !ImportMap( args.import, args.maps[0] ) ) {
				fflush( stdout );
				fprintf( stderr, "ERROR: %s wasn't imported, see above\n", args.import.c_str() );
				Exit( 1 );
			}
			Exit( 0 );
		}

		for ( int i = 0; i < args.maps.Num(); i++ ) {
			if ( !CompileLevel( args.maps[i], args.options ) ) {
				failed.Append( args.maps[i] );
			}
			fflush( stdout );
		}
	}
	catch( idException &e ) {
		// the compilers stop in the middle of their work, so they can't go on with the next map
		fflush( stdout );
		fprintf( stderr, "ERROR: %s\n", e.error );
		Exit( 1 );
	}

	if ( failed.Num() ) {
		fflush( stdout );
		for ( int i = 0; i < failed.Num(); i++ ) {
			fprintf( stderr, "ERROR: %s wasn't compiled completely, see above\n", failed[i].c_str() );
		}
		Exit( 1 );
	}
	Exit( 0 );
	return 0;
}
