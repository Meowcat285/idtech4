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
#include "idlib/MapFile.h"
#include "cm/CollisionModel.h"
#include "framework/CmdSystem.h"
#include "framework/Common.h"
#include "navigation/NavMesh.h"
#include "sys/sys_public.h"

#include "tools/compilers/compiler_public.h"

/*
================
CompileLevel
================
*/
bool CompileLevel( const char *name, const levelCompileOptions_t &options ) {
	idMapFile	mapFile;
	idStr		levelName = name;
	bool		succeeded = true;

	levelName.BackSlashesToSlashes();
	levelName.StripFileExtension();
	if ( levelName.Icmpn( "maps/", 5 ) != 0 ) {
		levelName = "maps/" + levelName;
	}

	common->Printf( "---- %s ----\n", levelName.c_str() );

	if ( !mapFile.Parse( levelName ) ) {
		common->Warning( "couldn't load %s.level", levelName.c_str() );
		return false;
	}

	if ( options.collision ) {
		const int start = Sys_Milliseconds();

		collisionModelManager->CompileMap( &mapFile, options.force );
		common->Printf( "%.1f seconds for collision\n", ( Sys_Milliseconds() - start ) * 0.001f );
	}
	if ( options.navigation ) {
		const int start = Sys_Milliseconds();

		succeeded = navMeshManager->CompileLevel( &mapFile, options.force );
		common->Printf( "%.1f seconds for navigation\n", ( Sys_Milliseconds() - start ) * 0.001f );
	}
	return succeeded;
}

/*
================
CompileLevel_f
================
*/
void CompileLevel_f( const idCmdArgs &args ) {
	levelCompileOptions_t options = { true, true, false };

	if ( args.Argc() < 2 ) {
		common->Printf( "usage: compileLevel <level> [force]\n" );
		return;
	}
	options.force = ( idStr::Icmp( args.Argv( 2 ), "force" ) == 0 );

	common->ClearWarnings( "compiling a level" );
	// show each line right away, so that it doesn't look like it is hung
	common->SetRefreshOnPrint( true );
	CompileLevel( args.Argv( 1 ), options );
	common->SetRefreshOnPrint( false );
	common->PrintWarnings();
}
