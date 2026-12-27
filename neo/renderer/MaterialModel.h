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

#ifndef __MATERIALMODEL_H__
#define __MATERIALMODEL_H__

#include "idlib/Fields.h"

/*
===============================================================================

	Material models

	A model decides how a surface looks: which settings its materials have, what
	color and roughness they give each pixel, and how that reflects light. Each
	one is a shader in shaders/materials of the project or the engine, and the
	settings are the fields of its struct. See docs/Materials.md.

===============================================================================
*/

typedef enum {
	MMV_FLOAT,				// one to four of them
	MMV_INT,
	MMV_BOOL,
	MMV_CHOICE,				// an integer that materials have a name for, which is one of the options of the field
	MMV_IMAGE				// a name or an image program
} materialModelValueType_t;

typedef enum {
	MMI_COLOR,
	MMI_DATA,
	MMI_NORMAL
} materialModelImage_t;

typedef struct materialModelValue_s {
	materialModelValueType_t	type;
	int							count;			// numbers
	float						defaults[4];
	bool						isColor;		// materials have it as the screen shows it, shaders get a linear one
	materialModelImage_t		imageType;
	idStr						defaultImage;
} materialModelValue_t;

class idMaterialModel {
public:
	idStr						name;
	int							index;			// in the order in which they were used first
	bool						isValid;		// false if the file is missing or has an error. Materials still remember its name
	bool						isLit;
	idFieldList					fields;			// for lists and editors, in the same order as the values
	idList<materialModelValue_t>	values;

								idMaterialModel( void );
};

						// finds it or reads it, which never returns NULL
const idMaterialModel *	R_FindMaterialModel( const char *name );
						// Reads the files of models that changed, and parses their materials again. NULL for all models.
						// Only between frames
void					R_ReloadMaterialModels( const idStrList *names );
void					R_ListMaterialModels_f( const idCmdArgs &args );

#endif /* !__MATERIALMODEL_H__ */
