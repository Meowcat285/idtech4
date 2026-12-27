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

#ifndef __COMPILER_PUBLIC_H__
#define __COMPILER_PUBLIC_H__

#include "idlib/CmdArgs.h"

/*
===============================================================================

	Compilers for map, model, video etc. processing.

===============================================================================
*/

typedef struct levelCompileOptions_s {
	bool					collision;
	bool					navigation;
	bool					force;				// also make files again that are up to date
} levelCompileOptions_t;

// Makes the files for collision and AI navigation of a level. The game doesn't have this, only the
// editor and mapcompiler, the program for the command line.
// Returns false if one of them couldn't be made
bool CompileLevel( const char *name, const levelCompileOptions_t &options );
void CompileLevel_f( const idCmdArgs &args );

// bump map generation
void RenderBump_f( const idCmdArgs &args );
void RenderBumpFlat_f( const idCmdArgs &args );

// adds the commands above, and loads the entity definitions with the navigation settings, which
// otherwise the game library does. Call it after the decl manager is initialized
void MapCompiler_Init( void );

// video file encoding
void RoQFileEncode_f( const idCmdArgs &args );

#endif	/* !__COMPILER_PUBLIC_H__ */
