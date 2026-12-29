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


#ifndef __MESHTOOLS_H__
#define __MESHTOOLS_H__

#include "idlib/MapFile.h"

/*
===============================================================================

	What the map editor's tools do with the corners, edges and faces of one mesh.

	Corners and faces are given as indices, and an edge as the indices of its two
	corners in a list. A tool returns false and has an error if it can't be used here,
	and the mesh can be half changed then. So tools get a copy of the mesh.

	The result is given in numbers of corners and faces, because the indices change
	when the mesh is cleaned at the end. Only extruding has no such end, because it
	runs again and again while the mouse is dragged.

===============================================================================
*/

// Turning and turning back leaves a tiny difference, which shouldn't get into the file
ID_INLINE float SnapWhole( float value ) {
	const float rounded = idMath::Rint( value );
	return idMath::Fabs( value - rounded ) < 0.001f ? rounded : value;
}

ID_INLINE idVec3 SnapWhole( const idVec3 &v ) {
	return idVec3( SnapWhole( v.x ), SnapWhole( v.y ), SnapWhole( v.z ) );
}

typedef struct meshToolEdge_s {
	int						verts[2];			// in the direction of the first face
	int						numFaces;
	int						faces[2];
	int						corners[2];			// of the faces, where the edge begins for them
	bool					isOpposite;			// the second face has the other direction, like it should
	bool					selected;
} meshToolEdge_t;

class idMeshTools {
public:
	explicit				idMeshTools( idMapMesh &toolMesh );

	const char *			GetError( void ) const { return error; }

							// Moves faces or open edges, and puts new faces between them and where they were. All indices
							// stay the same, and for edges newEdges has the indices of those that moved in the same order
	bool					ExtrudeFaces( const idList<int> &faces, const idVec3 &offset );
	bool					ExtrudeEdges( const idList<int> &edges, const idVec3 &offset );

							// cuts off edges, or makes them round with more than one step
	bool					Bevel( const idList<int> &edges, float width, int numSteps );
							// connects two faces with a tunnel, or two rows of open edges with faces
	bool					BridgeFaces( const idList<int> &faces );
	bool					BridgeEdges( const idList<int> &edges );
							// closes the openings that these edges are at
	bool					Fill( const idList<int> &edges );

							// Corners that are connected through selected edges become one in the middle. All of them do if
							// there are no edges
	bool					Merge( const idList<int> &verts, const idList<int> &edges );
							// cuts faces between two of their corners, or between the middles of edges
	bool					ConnectVerts( const idList<int> &verts );
	bool					ConnectEdges( const idList<int> &edges );
							// removes these, but not the faces around them
	bool					DissolveVerts( const idList<int> &verts );
	bool					DissolveEdges( const idList<int> &edges );
	bool					DissolveFaces( const idList<int> &faces );
							// Also deletes the faces that corners or edges belong to. The mesh can be empty then
	bool					DeleteVerts( const idList<int> &verts );
	bool					DeleteEdges( const idList<int> &edges );
	bool					DeleteFaces( const idList<int> &faces );

							// Cuts these faces along a plane, or all of them if there are none. The plane is relative to the mesh.
							// KeepSide then removes what is behind it, and closes the opening
	bool					CutPlane( const double plane[4], const idList<int> &faces );
	bool					KeepSide( const double plane[4] );
							// if CutPlane failed only because there was nothing to cut
	bool					IsUncut( void ) const { return isUncut; }

							// makes edges soft, or hard if they are soft already
	bool					SmoothEdges( const idList<int> &edges );
							// the edges between these faces, or all of the mesh if there are none
	bool					SmoothFaces( const idList<int> &faces, float angle );

	idList<int>				newVerts;
	idList<int>				newEdges;			// two for each edge
	idList<int>				newFaces;

private:
	idMapMesh &				mesh;
	idStr					error;
	idList<meshToolEdge_t>	edges;
	idHashIndex				edgeHash;
	idList< idList<int> >	arcs;				// of the bevel tool, which belong to more than one edge
	int						numWrong;			// faces without an area, and edges with too many faces, before the change
	bool					isUncut;
	bool					hasGap;				// a new face had no area, so it's missing

	bool					Fail( const char *text );
	bool					Finish( void );
	bool					CheckNew( void );
	int						CountWrong( void );
	void					FindEdges( void );
	int						FindEdge( int v1, int v2 ) const;
	bool					SelectEdges( const idList<int> &list );
	idVec3					FaceNormal( int faceNum ) const;
	void					AddNewFaces( const idList<int> &verts, int material );
	void					AddNewEdge( int v1, int v2 );

	idVec2					TexCoordAt( const mapMeshFace_t &face, int corner, const idVec3 &position ) const;
	static void				InsertCorner( mapMeshFace_t &face, int index, int vert, const idVec2 &st, dword color );
	bool					IsInsideFace( int faceNum, int corner1, int corner2 ) const;
	int						CutFace( int faceNum, int corner1, int corner2 );
							// returns the new corner, which is in the middle if there is no other fraction
	int						SplitEdge( int v1, int v2, double fraction = 0.5 );
	int						PlaneSide( const double plane[4], int vert ) const;
	double					PlaneDistance( const double plane[4], int vert ) const;
	bool					FillLoops( const idList< idList<int> > &loops, const idList<int> &materials, const idVec3 &normal );
	bool					JoinFaces( int v1, int v2 );
	void					RemoveStraightVerts( const idList<int> &verts );
	void					AddArc( int start, int end, int vert, const idVec3 &dir, int numSteps, idList<int> &arc );
	bool					Bridge( const idList<int> &side1, const idList<int> &side2, bool closed, int material );
	bool					FindRows( idList< idList<int> > &rows, idList<bool> &closed ) const;
};

#endif /* !__MESHTOOLS_H__ */
