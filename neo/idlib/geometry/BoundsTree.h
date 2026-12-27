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

#ifndef __BOUNDSTREE_H__
#define __BOUNDSTREE_H__

#include "idlib/containers/List.h"
#include "idlib/bv/Bounds.h"

/*
===============================================================================

	Finds the things in a part of the world by their bounds.

	A binary tree in which every node has the bounds of everything below it.
	It stays balanced while things are added and removed, needs no size of
	the world up front and nothing from a level.

===============================================================================
*/

class idBoundsTree {
public:
							idBoundsTree( void );

	void					Clear( void );
	int						Num( void ) const { return numLeafs; }

							// returns a handle for Remove
	int						Add( const idBounds &bounds, int value );
	void					Remove( int handle );
	const idBounds &		GetBounds( int handle ) const { return nodes[handle].bounds; }

							// these add the values of everything that is found to the list
	void					FindInBounds( const idBounds &bounds, idList<int> &values ) const;
							// the positive sides of the planes face outward. Finds a few things
							// near the edges that are outside.
	void					FindInPlanes( const idPlane *planes, int numPlanes, idList<int> &values ) const;

							// for tests, returns false if something is wrong
	bool					Check( void ) const;

private:
	typedef struct {
		idBounds			bounds;
		int					parent;			// the next free node if this one is free
		int					children[2];	// -1 for a leaf
		int					height;			// 0 for a leaf
		int					value;
	} node_t;

	idList<node_t>			nodes;
	int						root;
	int						firstFree;
	int						numLeafs;

	int						AllocNode( void );
	void					FreeNode( int nodeNum );
	void					UpdateNode( int nodeNum );
	void					UpdateUpwards( int nodeNum );
	int						Balance( int nodeNum );
	void					ReplaceChild( int parent, int oldChild, int newChild );
	void					FindInPlanes_r( int nodeNum, const idPlane *planes, int numPlanes, int planeBits, idList<int> &values ) const;
	int						Check_r( int nodeNum, int parent ) const;
};

#endif /* !__BOUNDSTREE_H__ */
