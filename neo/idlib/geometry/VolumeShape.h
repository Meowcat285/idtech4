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

#ifndef __VOLUMESHAPE_H__
#define __VOLUMESHAPE_H__

#include "idlib/containers/List.h"
#include "idlib/bv/Bounds.h"
#include "idlib/geometry/Winding.h"

/*
===============================================================================

	The shape of the volumes of an entity, for finding out what is inside.

===============================================================================
*/

class idMapEntity;

class idConvexVolume {
public:
	idList<idPlane>			planes;
	idList<idWinding>		faces;
	idBounds				bounds;

	bool					Init( const idMapEntity &mapEnt, int primitiveNum );
	bool					ContainsPoint( const idVec3 &point, float epsilon ) const;
	bool					IntersectsBounds( const idBounds &b ) const;
};

class idVolumeShape {
public:
							// false if the entity has no volumes
	bool					Init( const idMapEntity &mapEnt );

	int						Num( void ) const { return volumes.Num(); }
	const idConvexVolume &	operator[]( int index ) const { return volumes[index]; }

							// for finding the smallest of several shapes that overlap
	float					Size( void ) const { return size; }
	bool					ContainsPoint( const idVec3 &point, float epsilon = 0.0f ) const;

private:
	idList<idConvexVolume>	volumes;
	float					size;
};

#endif /* !__VOLUMESHAPE_H__ */
