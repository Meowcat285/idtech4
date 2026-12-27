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

/*
===============================================================================

	Trace model vs. polygonal model collision detection.

===============================================================================
*/

#include "sys/platform.h"

#include "cm/CollisionModel_local.h"
#include "cm/CollisionModel_jolt.h"

/*
===============================================================================

	Collision queries. Jolt answers them, see CollisionModel_jolt.cpp

===============================================================================
*/

/*
================
idCollisionModelManagerLocal::Translation
================
*/
void idCollisionModelManagerLocal::Translation( trace_t *results, const idVec3 &start, const idVec3 &end,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask,
								cmHandle_t model, const idVec3 &modelOrigin, const idMat3 &modelAxis ) {
	joltTarget_t target;

	if ( !SetupTarget( model, modelOrigin, modelAxis, target ) ) {
		memset( results, 0, sizeof( *results ) );
		return;
	}
	Jolt_Translation( results, start, end, trm, trmAxis, contentMask, target );
}

/*
================
idCollisionModelManagerLocal::Rotation
================
*/
void idCollisionModelManagerLocal::Rotation( trace_t *results, const idVec3 &start, const idRotation &rotation,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask,
								cmHandle_t model, const idVec3 &modelOrigin, const idMat3 &modelAxis ) {
	joltTarget_t target;

	if ( !SetupTarget( model, modelOrigin, modelAxis, target ) ) {
		memset( results, 0, sizeof( *results ) );
		return;
	}
	Jolt_Rotation( results, start, rotation, trm, trmAxis, contentMask, target );
}

/*
================
idCollisionModelManagerLocal::Contents
================
*/
int idCollisionModelManagerLocal::Contents( const idVec3 &start,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask,
								cmHandle_t model, const idVec3 &modelOrigin, const idMat3 &modelAxis ) {
	trace_t results;
	joltTarget_t target;

	if ( !SetupTarget( model, modelOrigin, modelAxis, target ) ) {
		return 0;
	}
	return Jolt_Contents( &results, start, trm, trmAxis, contentMask, target );
}

/*
================
idCollisionModelManagerLocal::Contacts
================
*/
int idCollisionModelManagerLocal::Contacts( contactInfo_t *contacts, const int maxContacts, const idVec3 &start, const idVec6 &dir, const float depth,
								const idTraceModel *trm, const idMat3 &trmAxis, int contentMask,
								cmHandle_t model, const idVec3 &modelOrigin, const idMat3 &modelAxis ) {
	joltTarget_t target;

	if ( !SetupTarget( model, modelOrigin, modelAxis, target ) ) {
		return 0;
	}
	return Jolt_Contacts( contacts, maxContacts, start, dir.SubVec3( 0 ), depth, trm, trmAxis, contentMask, target );
}
