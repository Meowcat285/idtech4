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
#include "idlib/math/Plane.h"

#include "idlib/geometry/BoundsTree.h"

/*
============
SurfaceArea

Of half of the sides, which is enough to compare
============
*/
static ID_INLINE float SurfaceArea( const idBounds &bounds ) {
	const idVec3 size = bounds[1] - bounds[0];
	return size[0] * size[1] + size[1] * size[2] + size[2] * size[0];
}

/*
============
idBoundsTree::idBoundsTree
============
*/
idBoundsTree::idBoundsTree( void ) {
	nodes.SetGranularity( 256 );
	Clear();
}

/*
============
idBoundsTree::Clear
============
*/
void idBoundsTree::Clear( void ) {
	nodes.Clear();
	root = -1;
	firstFree = -1;
	numLeafs = 0;
}

/*
============
idBoundsTree::AllocNode
============
*/
int idBoundsTree::AllocNode( void ) {
	int nodeNum = firstFree;

	if ( nodeNum != -1 ) {
		firstFree = nodes[nodeNum].parent;
	} else {
		nodeNum = nodes.Num();
		nodes.Alloc();
	}
	nodes[nodeNum].parent = -1;
	nodes[nodeNum].children[0] = -1;
	nodes[nodeNum].children[1] = -1;
	nodes[nodeNum].height = 0;
	nodes[nodeNum].value = -1;
	return nodeNum;
}

/*
============
idBoundsTree::FreeNode
============
*/
void idBoundsTree::FreeNode( int nodeNum ) {
	nodes[nodeNum].height = -1;
	nodes[nodeNum].parent = firstFree;
	firstFree = nodeNum;
}

/*
============
idBoundsTree::ReplaceChild
============
*/
void idBoundsTree::ReplaceChild( int parent, int oldChild, int newChild ) {
	if ( parent == -1 ) {
		root = newChild;
	} else {
		nodes[parent].children[ nodes[parent].children[1] == oldChild ] = newChild;
	}
	if ( newChild != -1 ) {
		nodes[newChild].parent = parent;
	}
}

/*
============
idBoundsTree::UpdateNode
============
*/
void idBoundsTree::UpdateNode( int nodeNum ) {
	node_t &node = nodes[nodeNum];
	const node_t &a = nodes[node.children[0]];
	const node_t &b = nodes[node.children[1]];

	node.bounds = a.bounds + b.bounds;
	node.height = 1 + Max( a.height, b.height );
}

/*
============
idBoundsTree::Balance

If one child is higher by more than one level, it takes the place of the node, and the node gets the
lower one of its children. Returns the node that is at this place afterwards.
============
*/
int idBoundsTree::Balance( int nodeNum ) {
	const int heights[2] = { nodes[nodes[nodeNum].children[0]].height, nodes[nodes[nodeNum].children[1]].height };

	if ( abs( heights[0] - heights[1] ) <= 1 ) {
		return nodeNum;
	}

	const int highSide = heights[1] > heights[0];
	const int high = nodes[nodeNum].children[highSide];
	const int lowSide = nodes[nodes[high].children[1]].height < nodes[nodes[high].children[0]].height;
	const int moved = nodes[high].children[lowSide];

	ReplaceChild( nodes[nodeNum].parent, nodeNum, high );
	nodes[high].children[lowSide] = nodeNum;
	nodes[nodeNum].parent = high;
	nodes[nodeNum].children[highSide] = moved;
	nodes[moved].parent = nodeNum;

	UpdateNode( nodeNum );
	UpdateNode( high );
	return high;
}

/*
============
idBoundsTree::UpdateUpwards
============
*/
void idBoundsTree::UpdateUpwards( int nodeNum ) {
	while ( nodeNum != -1 ) {
		UpdateNode( nodeNum );
		nodeNum = nodes[ Balance( nodeNum ) ].parent;
	}
}

/*
============
idBoundsTree::Add
============
*/
int idBoundsTree::Add( const idBounds &bounds, int value ) {
	const int leaf = AllocNode();

	nodes[leaf].bounds = bounds;
	nodes[leaf].value = value;
	numLeafs++;

	if ( root == -1 ) {
		root = leaf;
		return leaf;
	}

	// go down to where the bounds of the nodes grow the least
	int sibling = root;
	while ( nodes[sibling].height > 0 ) {
		const node_t &node = nodes[sibling];
		const float combined = SurfaceArea( node.bounds + bounds );
		const float growth = combined - SurfaceArea( node.bounds );
		float costs[2];

		for ( int i = 0; i < 2; i++ ) {
			const node_t &child = nodes[node.children[i]];
			costs[i] = growth + SurfaceArea( child.bounds + bounds );
			if ( child.height > 0 ) {
				costs[i] -= SurfaceArea( child.bounds );
			}
		}
		if ( combined < costs[0] && combined < costs[1] ) {
			break;
		}
		sibling = node.children[ costs[1] < costs[0] ];
	}

	const int parent = AllocNode();
	ReplaceChild( nodes[sibling].parent, sibling, parent );
	nodes[parent].children[0] = sibling;
	nodes[parent].children[1] = leaf;
	nodes[sibling].parent = parent;
	nodes[leaf].parent = parent;

	UpdateUpwards( parent );
	return leaf;
}

/*
============
idBoundsTree::Remove
============
*/
void idBoundsTree::Remove( int handle ) {
	const int parent = nodes[handle].parent;

	numLeafs--;
	FreeNode( handle );

	if ( parent == -1 ) {
		root = -1;
		return;
	}

	const int sibling = nodes[parent].children[ nodes[parent].children[0] == handle ];
	const int grandParent = nodes[parent].parent;

	ReplaceChild( grandParent, parent, sibling );
	FreeNode( parent );
	UpdateUpwards( grandParent );
}

/*
============
idBoundsTree::FindInBounds
============
*/
void idBoundsTree::FindInBounds( const idBounds &bounds, idList<int> &values ) const {
	int stack[128];		// the tree is balanced, so this is enough for any number of nodes
	int num = 0;

	if ( root != -1 ) {
		stack[num++] = root;
	}
	while ( num > 0 ) {
		const node_t &node = nodes[stack[--num]];

		if ( !node.bounds.IntersectsBounds( bounds ) ) {
			continue;
		}
		if ( node.height == 0 ) {
			values.Append( node.value );
		} else {
			stack[num++] = node.children[1];
			stack[num++] = node.children[0];
		}
	}
}

/*
============
idBoundsTree::FindInPlanes_r

Planes whose bit isn't set have the whole node on their inner side
============
*/
void idBoundsTree::FindInPlanes_r( int nodeNum, const idPlane *planes, int numPlanes, int planeBits, idList<int> &values ) const {
	const node_t &node = nodes[nodeNum];

	for ( int i = 0; i < numPlanes; i++ ) {
		if ( planeBits & ( 1 << i ) ) {
			const int side = node.bounds.PlaneSide( planes[i] );
			if ( side == PLANESIDE_FRONT ) {
				return;
			}
			if ( side == PLANESIDE_BACK ) {
				planeBits &= ~( 1 << i );
			}
		}
	}
	if ( node.height == 0 ) {
		values.Append( node.value );
		return;
	}
	FindInPlanes_r( node.children[0], planes, numPlanes, planeBits, values );
	FindInPlanes_r( node.children[1], planes, numPlanes, planeBits, values );
}

/*
============
idBoundsTree::FindInPlanes
============
*/
void idBoundsTree::FindInPlanes( const idPlane *planes, int numPlanes, idList<int> &values ) const {
	assert( numPlanes < 31 );
	if ( root != -1 ) {
		FindInPlanes_r( root, planes, numPlanes, ( 1 << numPlanes ) - 1, values );
	}
}

/*
============
idBoundsTree::Check_r

Returns the number of leafs, or -1 if something is wrong
============
*/
int idBoundsTree::Check_r( int nodeNum, int parent ) const {
	const node_t &node = nodes[nodeNum];

	if ( node.parent != parent || node.height < 0 ) {
		return -1;
	}
	if ( node.height == 0 ) {
		return 1;
	}

	const node_t &a = nodes[node.children[0]];
	const node_t &b = nodes[node.children[1]];
	const int numA = Check_r( node.children[0], nodeNum );
	const int numB = Check_r( node.children[1], nodeNum );

	if ( numA == -1 || numB == -1 || node.height != 1 + Max( a.height, b.height ) || node.bounds != a.bounds + b.bounds ) {
		return -1;
	}
	return numA + numB;
}

/*
============
idBoundsTree::Check
============
*/
bool idBoundsTree::Check( void ) const {
	return ( root == -1 ? 0 : Check_r( root, -1 ) ) == numLeafs;
}
