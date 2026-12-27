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

#ifndef __LEVELBUILD_H__
#define __LEVELBUILD_H__

/*
===============================================================================

	Finds out if the compiled files still fit a level.

	The .proc file starts with checksums of everything in the level that it was
	made from. The engine only uses it if the brushes and patches are still the
	same, and otherwise makes a simpler version of the level while loading it. The
	map compiler only makes the file again if one of the checksums differs.

===============================================================================
*/

class idMapFile;
class idMapEntity;
class idLexer;
class idFile;

typedef struct levelChecksums_s {
	unsigned int			geometry;		// brushes and patches, and what matters about their materials
	unsigned int			lights;			// all keys of all lights
	unsigned int			entities;		// where entities are, which decides what is inside of the level
	idStr					options;		// for the compiler
} levelChecksums_t;

							// options stays empty
void						LevelBuild_GetChecksums( const idMapFile &mapFile, levelChecksums_t &checksums );
unsigned int				LevelBuild_GetLightChecksum( const idMapEntity &light );

							// the id and the checksums at the start of a .proc file
void						LevelBuild_WriteProcHeader( idFile *file, const levelChecksums_t &checksums );
							// prints a warning and returns false if the file has another version
bool						LevelBuild_ParseProcHeader( idLexer &src, levelChecksums_t &checksums );

#endif /* !__LEVELBUILD_H__ */
