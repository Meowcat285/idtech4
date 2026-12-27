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

#ifndef __COLLISIONMODEL_JOLT_H__
#define __COLLISIONMODEL_JOLT_H__

/*
===============================================================================

	Trace model vs. polygonal model collision detection with Jolt.

	A model is either a collision model or, if "model" is NULL, another trace model.

===============================================================================
*/

typedef struct joltTarget_s {
	const struct joltModel_s *	model;
	const idTraceModel *		trm;			// only used without a model
	const idMaterial *			material;		// of the trace model
	idVec3						origin;
	idMat3						axis;
} joltTarget_t;

// Builds the geometry for Jolt. The model has to stay in memory as long as the geometry is used
struct joltModel_s *	Jolt_BuildModel( const cm_model_t *model, int checkCount );
void					Jolt_FreeModel( struct joltModel_s *model );

void					Jolt_Translation( trace_t *results, const idVec3 &start, const idVec3 &end,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target );
void					Jolt_Rotation( trace_t *results, const idVec3 &start, const idRotation &rotation,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target );
int						Jolt_Contents( trace_t *results, const idVec3 &start,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target );
int						Jolt_Contacts( contactInfo_t *contacts, const int maxContacts, const idVec3 &start, const idVec3 &dir, const float depth,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask, const joltTarget_t &target );

#endif /* !__COLLISIONMODEL_JOLT_H__ */
