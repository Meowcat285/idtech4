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
#include "framework/Common.h"
#include "idlib/containers/HashIndex.h"

#include "tools/editor/MeshTools.h"

static const float		MIN_LENGTH				= 0.01f;
static const float		MIN_SINE				= 0.05f;	// lines with a smaller angle count as straight
static const float		MAX_JOIN_COSINE			= 0.5f;		// between two faces that become one
static const float		CORNER_ROUNDNESS		= 0.72f;	// how far a rounded corner of a box is from the old one, for the middle of its points

/*
================
idMeshTools::idMeshTools
================
*/
idMeshTools::idMeshTools( idMapMesh &toolMesh ) : mesh( toolMesh ) {
	hasGap = false;
	isUncut = false;
	numWrong = CountWrong();
}

/*
================
idMeshTools::Fail
================
*/
bool idMeshTools::Fail( const char *text ) {
	error = text;
	return false;
}

/*
================
idMeshTools::CheckNew

For tools that must not leave a gap
================
*/
bool idMeshTools::CheckNew( void ) {
	if ( hasGap ) {
		return Fail( "Some of the new faces would have no area." );
	}
	if ( CountWrong() > numWrong ) {
		return Fail( "This would leave a face with a hole or without an area, or an edge with more than two faces." );
	}
	return true;
}

/*
================
idMeshTools::Finish
================
*/
bool idMeshTools::Finish( void ) {
	mesh.Clean();
	if ( CountWrong() > numWrong ) {
		return Fail( "This would leave a face with a hole or without an area, or an edge with more than two faces." );
	}
	return true;
}

/*
================
idMeshTools::CountWrong
================
*/
int idMeshTools::CountWrong( void ) {
	int count = 0;

	FindEdges();
	for ( int i = 0; i < edges.Num(); i++ ) {
		count += ( edges[i].numFaces > 2 || ( edges[i].numFaces == 2 && !edges[i].isOpposite ) );
	}
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idList<int> &	verts = mesh.GetFace( i ).verts;
		bool				isWrong;
		idPlane				plane;

		isWrong = !mesh.GetFacePlane( i, plane );
		for ( int j = 0; j < verts.Num() && !isWrong; j++ ) {
			isWrong = ( verts.FindIndex( verts[j] ) != j );
		}
		count += isWrong;
	}
	return count;
}

/*
================
idMeshTools::FindEdges
================
*/
void idMeshTools::FindEdges( void ) {
	edges.SetGranularity( 256 );
	edges.SetNum( 0, false );
	edgeHash.Clear();
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idList<int> &verts = mesh.GetFace( i ).verts;

		for ( int j = 0; j < verts.Num(); j++ ) {
			const int	v1 = verts[j];
			const int	v2 = verts[ ( j + 1 ) % verts.Num() ];
			int			index = FindEdge( v1, v2 );

			if ( index == -1 ) {
				meshToolEdge_t edge;
				memset( &edge, 0, sizeof( edge ) );
				edge.verts[0] = v1;
				edge.verts[1] = v2;
				index = edges.Append( edge );
				edgeHash.Add( Min( v1, v2 ) * 1031 + Max( v1, v2 ), index );
			}
			meshToolEdge_t &edge = edges[ index ];
			if ( edge.numFaces < 2 ) {
				edge.faces[ edge.numFaces ] = i;
				edge.corners[ edge.numFaces ] = j;
			}
			if ( edge.numFaces == 1 ) {
				edge.isOpposite = ( edge.verts[0] == v2 );
			}
			edge.numFaces++;
		}
	}
}

/*
================
idMeshTools::FindEdge
================
*/
int idMeshTools::FindEdge( int v1, int v2 ) const {
	for ( int i = edgeHash.First( Min( v1, v2 ) * 1031 + Max( v1, v2 ) ); i != -1; i = edgeHash.Next( i ) ) {
		if ( ( edges[i].verts[0] == v1 && edges[i].verts[1] == v2 ) || ( edges[i].verts[0] == v2 && edges[i].verts[1] == v1 ) ) {
			return i;
		}
	}
	return -1;
}

/*
================
idMeshTools::SelectEdges

Returns false if there are none
================
*/
bool idMeshTools::SelectEdges( const idList<int> &list ) {
	bool found = false;

	FindEdges();
	for ( int i = 0; i + 1 < list.Num(); i += 2 ) {
		const int edge = FindEdge( list[i], list[ i + 1 ] );
		if ( edge != -1 ) {
			edges[ edge ].selected = true;
			found = true;
		}
	}
	return found;
}

/*
================
idMeshTools::FaceNormal

Relative to the mesh, with a length of 1. It's zero if the face has no area
================
*/
idVec3 idMeshTools::FaceNormal( int faceNum ) const {
	idPlane plane;

	if ( mesh.GetFace( faceNum ).verts.Num() < 3 || !mesh.GetFacePlane( faceNum, plane ) ) {
		return vec3_origin;
	}
	return plane.Normal() * mesh.GetAxis().Transpose();
}

/*
================
idMeshTools::AddNewFaces
================
*/
void idMeshTools::AddNewFaces( const idList<int> &verts, int material ) {
	idList<int> used;

	for ( int i = 0; i < verts.Num(); i++ ) {
		if ( verts[i] != verts[ ( i + 1 ) % verts.Num() ] ) {
			used.Append( verts[i] );
		}
	}
	const int	num = mesh.AddFace( used, material );
	int			numTriangles = 0;
	for ( int i = 0; i < num; i++ ) {
		const mapMeshFace_t &face = mesh.GetFace( mesh.GetNumFaces() - num + i );
		newFaces.Append( face.number );
		numTriangles += face.verts.Num() - 2;
	}
	hasGap |= ( used.Num() >= 3 && numTriangles != used.Num() - 2 );
}

/*
================
idMeshTools::AddNewEdge
================
*/
void idMeshTools::AddNewEdge( int v1, int v2 ) {
	if ( v1 != v2 ) {
		newEdges.Append( mesh.GetVertexNumber( v1 ) );
		newEdges.Append( mesh.GetVertexNumber( v2 ) );
	}
}

/*
================
idMeshTools::TexCoordAt

Continues the texture of an unwrapped face to any point in its plane
================
*/
idVec2 idMeshTools::TexCoordAt( const mapMeshFace_t &face, int corner, const idVec3 &position ) const {
	const int		num = face.verts.Num();
	const int		next = ( corner + 1 ) % num;
	const idVec3 &	start = mesh.GetLocalVertex( face.verts[ corner ] );
	const idVec3	u = mesh.GetLocalVertex( face.verts[ next ] ) - start;
	const idVec3	p = position - start;
	float			bestArea = 0.0f;
	int				best = next;

	for ( int i = 0; i < num; i++ ) {
		const float area = u.Cross( mesh.GetLocalVertex( face.verts[i] ) - start ).LengthSqr();
		if ( area > bestArea ) {
			bestArea = area;
			best = i;
		}
	}
	if ( bestArea < 1e-6f ) {
		return face.st[ corner ];
	}
	const idVec3	v = mesh.GetLocalVertex( face.verts[ best ] ) - start;
	const float		uu = u * u, uv = u * v, vv = v * v;
	const float		det = uu * vv - uv * uv;
	const float		x = ( ( p * u ) * vv - ( p * v ) * uv ) / det;
	const float		y = ( ( p * v ) * uu - ( p * u ) * uv ) / det;

	return face.st[ corner ] + ( face.st[ next ] - face.st[ corner ] ) * x + ( face.st[ best ] - face.st[ corner ] ) * y;
}

/*
================
idMeshTools::InsertCorner
================
*/
void idMeshTools::InsertCorner( mapMeshFace_t &face, int index, int vert, const idVec2 &st, dword color ) {
	face.verts.Insert( vert, index );
	if ( face.st.Num() ) {
		face.st.Insert( st, index );
	}
	if ( face.colors.Num() ) {
		face.colors.Insert( color, index );
	}
}

/*
===============================================================================

	Extrude

===============================================================================
*/

/*
================
idMeshTools::ExtrudeFaces
================
*/
bool idMeshTools::ExtrudeFaces( const idList<int> &faces, const idVec3 &offset ) {
	idList<bool>	moves, isBorder;
	idList<int>		groups;				// faces that are connected by edges move together
	idList<int>		copies;				// the old corner, the group and the new corner
	idHashIndex		copyHash;
	idList<int>		sides;				// two corners, the material and the group for each new face
	idList<int>		softVerts;
	const int		numVerts = mesh.GetNumVertices();

	moves.SetNum( mesh.GetNumFaces() );
	for ( int i = 0; i < moves.Num(); i++ ) {
		moves[i] = false;
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		moves[ faces[i] ] = true;
	}
	isBorder.SetNum( numVerts );
	for ( int i = 0; i < numVerts; i++ ) {
		isBorder[i] = false;
	}
	const auto findCopy = [&copies, &copyHash]( int vert, int group ) {
		for ( int i = copyHash.First( vert ); i != -1; i = copyHash.Next( i ) ) {
			if ( copies[ i * 3 ] == vert && copies[ i * 3 + 1 ] == group ) {
				return copies[ i * 3 + 2 ];
			}
		}
		return -1;
	};

	FindEdges();
	groups.SetNum( mesh.GetNumFaces() );
	for ( int i = 0; i < groups.Num(); i++ ) {
		groups[i] = i;
	}
	for ( bool changed = true; changed; ) {
		changed = false;
		for ( int i = 0; i < edges.Num(); i++ ) {
			if ( edges[i].numFaces != 2 || !moves[ edges[i].faces[0] ] || !moves[ edges[i].faces[1] ] ) {
				continue;
			}
			int &group0 = groups[ edges[i].faces[0] ];
			int &group1 = groups[ edges[i].faces[1] ];
			if ( group0 != group1 ) {
				group0 = group1 = Min( group0, group1 );
				changed = true;
			}
		}
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		const meshToolEdge_t &	edge = edges[i];
		int						numMoving = 0, face = 0;

		for ( int j = 0; j < Min( edge.numFaces, 2 ); j++ ) {
			if ( moves[ edge.faces[j] ] ) {
				numMoving++;
				face = j;
			}
		}
		if ( numMoving == 1 ) {
			const idList<int> &verts = mesh.GetFace( edge.faces[ face ] ).verts;
			isBorder[ edge.verts[0] ] = isBorder[ edge.verts[1] ] = true;
			sides.Append( verts[ edge.corners[ face ] ] );
			sides.Append( verts[ ( edge.corners[ face ] + 1 ) % verts.Num() ] );
			sides.Append( mesh.GetFace( edge.faces[ face ] ).material );
			sides.Append( groups[ edge.faces[ face ] ] );
		} else if ( numMoving == 2 && mesh.IsEdgeSoft( edge.verts[0], edge.verts[1] ) ) {
			softVerts.Append( edge.verts[0] );
			softVerts.Append( edge.verts[1] );
			softVerts.Append( groups[ edge.faces[0] ] );
		}
	}

	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		if ( !moves[i] ) {
			continue;
		}
		mapMeshFace_t &face = mesh.EditFace( i );
		for ( int j = 0; j < face.verts.Num(); j++ ) {
			const int vert = face.verts[j];
			if ( vert >= numVerts ) {
				continue;
			}
			int copy = findCopy( vert, groups[i] );
			if ( copy == -1 ) {
				const idVec3 position = mesh.GetLocalVertex( vert ) + offset;
				if ( isBorder[ vert ] ) {
					copy = mesh.AddVertex( position );
				} else {
					mesh.SetLocalVertex( vert, position );
					copy = vert;
				}
				copyHash.Add( vert, copies.Num() / 3 );
				copies.Append( vert );
				copies.Append( groups[i] );
				copies.Append( copy );
			}
			face.verts[j] = copy;
		}
	}
	for ( int i = 0; i < softVerts.Num(); i += 3 ) {
		mesh.SetEdgeSoft( softVerts[i], softVerts[ i + 1 ], false );
		mesh.SetEdgeSoft( findCopy( softVerts[i], softVerts[ i + 2 ] ), findCopy( softVerts[ i + 1 ], softVerts[ i + 2 ] ), true );
	}
	for ( int i = 0; i < sides.Num(); i += 4 ) {
		idList<int> verts;
		verts.Append( sides[i] );
		verts.Append( sides[ i + 1 ] );
		verts.Append( findCopy( sides[ i + 1 ], sides[ i + 3 ] ) );
		verts.Append( findCopy( sides[i], sides[ i + 3 ] ) );
		mesh.SetEdgeSoft( sides[i], sides[ i + 1 ], false );
		AddNewFaces( verts, sides[ i + 2 ] );
	}
	return CheckNew();
}

/*
================
idMeshTools::ExtrudeEdges
================
*/
bool idMeshTools::ExtrudeEdges( const idList<int> &list, const idVec3 &offset ) {
	idList<int> copies;

	FindEdges();
	copies.SetNum( mesh.GetNumVertices() );
	for ( int i = 0; i < copies.Num(); i++ ) {
		copies[i] = -1;
	}
	for ( int i = 0; i + 1 < list.Num(); i += 2 ) {
		const int index = FindEdge( list[i], list[ i + 1 ] );
		if ( index == -1 || edges[ index ].numFaces != 1 ) {
			return Fail( "Only faces, and edges at the border of an open mesh, can be extruded." );
		}
		for ( int j = 0; j < 2; j++ ) {
			const int vert = list[ i + j ];
			if ( copies[ vert ] == -1 ) {
				copies[ vert ] = mesh.AddVertex( mesh.GetLocalVertex( vert ) + offset );
			}
			newEdges.Append( copies[ vert ] );
		}
	}
	for ( int i = 0; i + 1 < list.Num(); i += 2 ) {
		const meshToolEdge_t &	edge = edges[ FindEdge( list[i], list[ i + 1 ] ) ];
		idList<int>				verts;

		verts.Append( edge.verts[1] );
		verts.Append( edge.verts[0] );
		verts.Append( copies[ edge.verts[0] ] );
		verts.Append( copies[ edge.verts[1] ] );
		AddNewFaces( verts, mesh.GetFace( edge.faces[0] ).material );
	}
	return CheckNew();
}

/*
===============================================================================

	Bevel

===============================================================================
*/

/*
================
idMeshTools::AddArc

The corners from one side of a beveled edge to the other, at one of its ends. Two edges that meet there share them.
Dir goes along the edge
================
*/
void idMeshTools::AddArc( int start, int end, int vert, const idVec3 &dir, int numSteps, idList<int> &arc ) {
	arc.SetNum( 0, false );
	for ( int i = 0; i < arcs.Num() && start != end; i++ ) {
		const int num = arcs[i].Num();
		if ( arcs[i][0] == start && arcs[i][ num - 1 ] == end ) {
			arc = arcs[i];
			return;
		}
		if ( arcs[i][0] == end && arcs[i][ num - 1 ] == start ) {
			for ( int j = num - 1; j >= 0; j-- ) {
				arc.Append( arcs[i][j] );
			}
			return;
		}
	}
	arc.Append( start );
	if ( start != end && numSteps > 1 ) {
		const idVec3	a = mesh.GetLocalVertex( start );
		const idVec3	b = mesh.GetLocalVertex( end );
		const idVec3	old = mesh.GetLocalVertex( vert );
		// a part of a circle that touches both faces, as a rational curve with its middle point on the old edge
		const idVec3	control = old + dir * Min( ( a - old ) * dir, ( b - old ) * dir );
		idVec3			sideA = a - old;
		idVec3			sideB = b - old;
		sideA -= dir * ( sideA * dir );
		sideB -= dir * ( sideB * dir );
		sideA.Normalize();
		sideB.Normalize();
		const float		weight = idMath::Sqrt( Max( 0.0f, ( 1.0f - sideA * sideB ) * 0.5f ) );
		for ( int i = 1; i < numSteps; i++ ) {
			const float	t = (float)i / numSteps;
			const float	wa = ( 1.0f - t ) * ( 1.0f - t );
			const float	wc = 2.0f * weight * t * ( 1.0f - t );
			const float	wb = t * t;
			arc.Append( mesh.AddVertex( ( a * wa + control * wc + b * wb ) * ( 1.0f / ( wa + wc + wb ) ) ) );
		}
	} else {
		for ( int i = 1; i < numSteps; i++ ) {
			arc.Append( start );
		}
	}
	arc.Append( end );
	arcs.Append( arc );
}

/*
================
idMeshTools::Bevel

Each selected edge becomes a row of faces. The faces beside it get smaller: their corners slide along an edge that isn't
selected, or into the face if both edges there are. What is then still open around the old corner gets a face too
================
*/
bool idMeshTools::Bevel( const idList<int> &list, float width, int numSteps ) {
	const int			numFaces = mesh.GetNumFaces();
	const int			numVerts = mesh.GetNumVertices();
	idList<int>			slideVerts;			// for both ends of each edge, or -1
	idList<float>		slides;
	idList<int>			numSelected;		// edges at a corner
	idList<int>			numCorners;			// of faces at a corner
	idList<int>			materials;
	idList<int>			firstCorners;
	idList<int>			cornerVerts;		// of the faces, or -1 if none of the edges there is selected
	idList<int>			openEdges;			// The corner and the two ends of what is still open around it
	idList<int>			arc, arc2;
	idList<int>			softVerts;

	if ( !SelectEdges( list ) ) {
		return Fail( "Select edges to bevel." );
	}
	numSelected.SetNum( numVerts );
	numCorners.SetNum( numVerts );
	materials.SetNum( numVerts );
	for ( int i = 0; i < numVerts; i++ ) {
		numSelected[i] = numCorners[i] = materials[i] = 0;
	}
	slideVerts.SetNum( edges.Num() * 2 );
	slides.SetNum( edges.Num() * 2 );
	for ( int i = 0; i < edges.Num(); i++ ) {
		slideVerts[ i * 2 ] = slideVerts[ i * 2 + 1 ] = -1;
		slides[ i * 2 ] = slides[ i * 2 + 1 ] = 0.0f;
		if ( edges[i].selected ) {
			if ( edges[i].numFaces != 2 || !edges[i].isOpposite ) {
				return Fail( "Only edges between two faces can be beveled." );
			}
			numSelected[ edges[i].verts[0] ]++;
			numSelected[ edges[i].verts[1] ]++;
		}
	}

	// the edge before and after a corner of a face, and the directions to their other ends
	const auto getCorner = [this]( const idList<int> &verts, int corner, int &before, int &after, idVec3 &toBefore, idVec3 &toAfter ) {
		const int	vert = verts[ corner ];
		const int	last = verts[ ( corner + verts.Num() - 1 ) % verts.Num() ];
		const int	next = verts[ ( corner + 1 ) % verts.Num() ];

		before = FindEdge( last, vert );
		after = FindEdge( vert, next );
		toBefore = mesh.GetLocalVertex( last ) - mesh.GetLocalVertex( vert );
		toAfter = mesh.GetLocalVertex( next ) - mesh.GetLocalVertex( vert );
		toBefore.Normalize();
		toAfter.Normalize();
	};
	const auto endOf = [this]( int edge, int vert ) {
		return edge * 2 + ( edges[ edge ].verts[1] == vert );
	};
	int			before, after;
	idVec3		toBefore, toAfter;

	for ( int i = 0; i < numFaces; i++ ) {
		const idList<int> &verts = mesh.GetFace( i ).verts;
		for ( int j = 0; j < verts.Num(); j++ ) {
			numCorners[ verts[j] ]++;
			materials[ verts[j] ] = mesh.GetFace( i ).material;
			getCorner( verts, j, before, after, toBefore, toAfter );
			if ( edges[ before ].selected != edges[ after ].selected ) {
				const int	end = endOf( edges[ before ].selected ? after : before, verts[j] );
				const float	sine = toBefore.Cross( toAfter ).Length();
				if ( sine >= MIN_SINE ) {
					slides[ end ] = Max( slides[ end ], width / sine );
				}
			}
		}
	}
	for ( int i = 0; i < edges.Num() * 2; i++ ) {
		const int vert = edges[ i / 2 ].verts[ i & 1 ];
		if ( slides[i] > 0.0f ) {
			idVec3 dir = mesh.GetLocalVertex( edges[ i / 2 ].verts[ !( i & 1 ) ] ) - mesh.GetLocalVertex( vert );
			dir.Normalize();
			slideVerts[i] = mesh.AddVertex( mesh.GetLocalVertex( vert ) + dir * slides[i] );
		} else {
			slideVerts[i] = vert;
		}
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( !edges[i].selected && ( numSelected[ edges[i].verts[0] ] || numSelected[ edges[i].verts[1] ] ) && mesh.IsEdgeSoft( edges[i].verts[0], edges[i].verts[1] ) ) {
			softVerts.Append( slideVerts[ i * 2 ] );
			softVerts.Append( slideVerts[ i * 2 + 1 ] );
		}
	}

	for ( int i = 0; i < numFaces; i++ ) {
		const idList<int> &	verts = mesh.GetFace( i ).verts;
		const idVec3		normal = FaceNormal( i );

		firstCorners.Append( cornerVerts.Num() );
		for ( int j = 0; j < verts.Num(); j++ ) {
			const idVec3 position = mesh.GetLocalVertex( verts[j] );

			getCorner( verts, j, before, after, toBefore, toAfter );
			if ( edges[ before ].selected && edges[ after ].selected ) {
				const float sine = toAfter.Cross( toBefore ) * normal;
				if ( idMath::Fabs( sine ) >= MIN_SINE ) {
					cornerVerts.Append( mesh.AddVertex( position + ( toBefore + toAfter ) * ( width / sine ) ) );
				} else {
					cornerVerts.Append( mesh.AddVertex( position + normal.Cross( toAfter ) * width ) );
				}
			} else if ( edges[ before ].selected || edges[ after ].selected ) {
				cornerVerts.Append( slideVerts[ endOf( edges[ before ].selected ? after : before, verts[j] ) ] );
			} else {
				cornerVerts.Append( -1 );
			}
		}
	}

	const auto addOpenEdge = [&openEdges]( int vert, int from, int to ) {
		if ( from == to ) {
			return;
		}
		for ( int i = 0; i < openEdges.Num(); i += 3 ) {
			if ( openEdges[i] == vert && openEdges[ i + 1 ] == to && openEdges[ i + 2 ] == from ) {
				// closed from both sides
				for ( int j = 2; j >= 0; j-- ) {
					openEdges.RemoveIndex( i + j );
				}
				return;
			}
		}
		openEdges.Append( vert );
		openEdges.Append( from );
		openEdges.Append( to );
	};

	// the new faces in place of the edges
	for ( int i = 0; i < edges.Num(); i++ ) {
		const meshToolEdge_t &	edge = edges[i];
		if ( !edge.selected ) {
			continue;
		}
		const int	num0 = mesh.GetFace( edge.faces[0] ).verts.Num();
		const int	num1 = mesh.GetFace( edge.faces[1] ).verts.Num();
		const int *	corners0 = &cornerVerts[ firstCorners[ edge.faces[0] ] ];
		const int *	corners1 = &cornerVerts[ firstCorners[ edge.faces[1] ] ];
		idVec3		dir = mesh.GetLocalVertex( edge.verts[1] ) - mesh.GetLocalVertex( edge.verts[0] );

		dir.Normalize();
		AddArc( corners0[ edge.corners[0] ], corners1[ ( edge.corners[1] + 1 ) % num1 ], edge.verts[0], dir, numSteps, arc );
		AddArc( corners0[ ( edge.corners[0] + 1 ) % num0 ], corners1[ edge.corners[1] ], edge.verts[1], -dir, numSteps, arc2 );
		for ( int j = 0; j <= numSteps; j++ ) {
			AddNewEdge( arc[j], arc2[j] );
			if ( numSteps > 1 && arc[j] != arc2[j] ) {
				mesh.SetEdgeSoft( arc[j], arc2[j], true );
			}
			if ( j == numSteps ) {
				break;
			}
			idList<int> verts;
			verts.Append( arc2[j] );
			verts.Append( arc[j] );
			verts.Append( arc[ j + 1 ] );
			verts.Append( arc2[ j + 1 ] );
			AddNewFaces( verts, mesh.GetFace( edge.faces[0] ).material );
			addOpenEdge( edge.verts[0], arc[ j + 1 ], arc[j] );
			addOpenEdge( edge.verts[1], arc2[j], arc2[ j + 1 ] );
		}
	}

	// the faces that were there
	for ( int i = 0; i < numFaces; i++ ) {
		const mapMeshFace_t	old = mesh.GetFace( i );
		mapMeshFace_t		face = old;
		idList<int>			starts, ends;

		face.verts.SetNum( 0, false );
		face.st.SetNum( 0, false );
		face.colors.SetNum( 0, false );
		for ( int j = 0; j < old.verts.Num(); j++ ) {
			const int vert = old.verts[j];

			arc.SetNum( 0, false );
			if ( cornerVerts[ firstCorners[i] + j ] != -1 ) {
				arc.Append( cornerVerts[ firstCorners[i] + j ] );
			} else if ( numSelected[ vert ] == 0 ) {
				arc.Append( vert );
			} else {
				getCorner( old.verts, j, before, after, toBefore, toAfter );
				const int first = slideVerts[ endOf( before, vert ) ];
				const int last = slideVerts[ endOf( after, vert ) ];
				if ( first != vert && last != vert && numSelected[ vert ] == 1 && numCorners[ vert ] == 3 ) {
					// the end of the edge is in this face
					AddArc( first, last, vert, vec3_origin, numSteps, arc );
				} else {
					arc.Append( first );
					if ( last != first ) {
						arc.Append( last );
					}
				}
				for ( int k = 0; k + 1 < arc.Num(); k++ ) {
					addOpenEdge( vert, arc[ k + 1 ], arc[k] );
				}
			}
			starts.Append( arc[0] );
			ends.Append( arc[ arc.Num() - 1 ] );
			for ( int k = 0; k < arc.Num(); k++ ) {
				face.verts.Append( arc[k] );
				if ( old.st.Num() ) {
					face.st.Append( arc[k] == vert ? old.st[j] : TexCoordAt( old, j, mesh.GetLocalVertex( arc[k] ) ) );
				}
				if ( old.colors.Num() ) {
					face.colors.Append( old.colors[j] );
				}
			}
		}
		for ( int j = 0; j < old.verts.Num(); j++ ) {
			const int		next = ( j + 1 ) % old.verts.Num();
			const idVec3	oldEdge = mesh.GetLocalVertex( old.verts[ next ] ) - mesh.GetLocalVertex( old.verts[j] );
			const idVec3	newEdge = mesh.GetLocalVertex( starts[ next ] ) - mesh.GetLocalVertex( ends[j] );
			if ( newEdge * oldEdge <= MIN_LENGTH * oldEdge.Length() ) {
				return Fail( "The bevel is too wide for the faces around it." );
			}
		}
		mesh.EditFace( i ) = face;
	}

	// what is still open around the old corners
	while( openEdges.Num() ) {
		const int	vert = openEdges[0];
		const int	start = openEdges[1];
		int			end = openEdges[2];
		idList<int>	verts;

		verts.Append( start );
		for ( int j = 2; j >= 0; j-- ) {
			openEdges.RemoveIndex( j );
		}
		while( end != start ) {
			int next;
			for ( next = 0; next < openEdges.Num() && ( openEdges[ next ] != vert || openEdges[ next + 1 ] != end ); next += 3 ) {
			}
			if ( next == openEdges.Num() ) {
				break;		// it's at the border of the mesh
			}
			verts.Append( end );
			end = openEdges[ next + 2 ];
			for ( int j = 2; j >= 0; j-- ) {
				openEdges.RemoveIndex( next + j );
			}
		}
		if ( end != start ) {
			continue;
		}
		for ( int i = 0; i < verts.Num() && numSteps > 1; i++ ) {
			mesh.SetEdgeSoft( verts[i], verts[ ( i + 1 ) % verts.Num() ], true );
		}
		if ( numSteps == 1 || numSelected[ vert ] < 3 ) {
			AddNewFaces( verts, materials[ vert ] );
			continue;
		}
		idVec3 middle = vec3_origin;
		for ( int i = 0; i < verts.Num(); i++ ) {
			middle += mesh.GetLocalVertex( verts[i] );
		}
		middle *= 1.0f / verts.Num();
		const idVec3 position = mesh.GetLocalVertex( vert );
		const int middleVert = mesh.AddVertex( position + ( middle - position ) * CORNER_ROUNDNESS );
		for ( int i = 0; i < verts.Num(); i++ ) {
			idList<int> triangle;
			triangle.Append( verts[i] );
			triangle.Append( verts[ ( i + 1 ) % verts.Num() ] );
			triangle.Append( middleVert );
			AddNewFaces( triangle, materials[ vert ] );
			mesh.SetEdgeSoft( verts[i], middleVert, true );
		}
	}
	for ( int i = 0; i < softVerts.Num(); i += 2 ) {
		mesh.SetEdgeSoft( softVerts[i], softVerts[ i + 1 ], true );
	}
	return CheckNew() && Finish();
}

/*
===============================================================================

	Bridge and fill

===============================================================================
*/

/*
================
idMeshTools::Bridge

Both sides go in the direction that the new faces need. If they are closed, the new faces go to the closest corners
================
*/
bool idMeshTools::Bridge( const idList<int> &side1, const idList<int> &side2, bool closed, int material ) {
	const int	num = side1.Num();
	int			offset = num - 1;

	if ( side2.Num() != num ) {
		return Fail( "Both sides need the same number of edges." );
	}
	if ( closed ) {
		float best = idMath::INFINITY;
		for ( int i = 0; i < num; i++ ) {
			float distance = 0.0f;
			for ( int j = 0; j < num; j++ ) {
				distance += ( mesh.GetLocalVertex( side1[j] ) - mesh.GetLocalVertex( side2[ ( i - j + num ) % num ] ) ).LengthSqr();
			}
			if ( distance < best ) {
				best = distance;
				offset = i;
			}
		}
	}
	for ( int i = 0; i < ( closed ? num : num - 1 ); i++ ) {
		idList<int> verts;
		verts.Append( side1[i] );
		verts.Append( side1[ ( i + 1 ) % num ] );
		verts.Append( side2[ ( offset - i - 1 + num ) % num ] );
		verts.Append( side2[ ( offset - i + num ) % num ] );
		AddNewFaces( verts, material );
	}
	return Finish();
}

/*
================
idMeshTools::BridgeFaces
================
*/
bool idMeshTools::BridgeFaces( const idList<int> &faces ) {
	if ( faces.Num() != 2 ) {
		return Fail( "Select two faces of the same mesh to connect them." );
	}
	const idList<int>	side1 = mesh.GetFace( faces[0] ).verts;
	const idList<int>	side2 = mesh.GetFace( faces[1] ).verts;

	for ( int i = 0; i < side1.Num(); i++ ) {
		if ( side2.FindIndex( side1[i] ) != -1 ) {
			return Fail( "These faces touch each other." );
		}
	}
	mesh.EditFace( faces[0] ).verts.Clear();
	mesh.EditFace( faces[1] ).verts.Clear();
	return Bridge( side1, side2, true, mesh.GetFace( faces[0] ).material );
}

/*
================
idMeshTools::FindRows

The selected open edges in the order and direction that faces on the other side of them need
================
*/
bool idMeshTools::FindRows( idList< idList<int> > &rows, idList<bool> &closed ) const {
	idList<int>		left;

	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].selected ) {
			if ( edges[i].numFaces != 1 ) {
				return false;
			}
			left.Append( i );
		}
	}
	while( left.Num() ) {
		idList<int>	row;

		row.Append( edges[ left[0] ].verts[1] );
		row.Append( edges[ left[0] ].verts[0] );
		left.RemoveIndex( 0 );
		for ( int i = 0; i < left.Num(); i++ ) {
			const meshToolEdge_t &edge = edges[ left[i] ];
			if ( row[0] == row[ row.Num() - 1 ] ) {
				break;
			}
			if ( edge.verts[1] == row[ row.Num() - 1 ] ) {
				row.Append( edge.verts[0] );
			} else if ( edge.verts[0] == row[0] ) {
				row.Insert( edge.verts[1], 0 );
			} else {
				continue;
			}
			left.RemoveIndex( i );
			i = -1;
		}
		const bool isClosed = ( row[0] == row[ row.Num() - 1 ] );
		if ( isClosed ) {
			row.RemoveIndex( row.Num() - 1 );
		}
		rows.Append( row );
		closed.Append( isClosed );
	}
	return true;
}

/*
================
idMeshTools::BridgeEdges
================
*/
bool idMeshTools::BridgeEdges( const idList<int> &list ) {
	idList< idList<int> >	rows;
	idList<bool>			closed;
	int						material = 0;

	SelectEdges( list );
	if ( !FindRows( rows, closed ) ) {
		return Fail( "Only edges with one face can be connected." );
	}
	if ( rows.Num() != 2 || closed[0] != closed[1] ) {
		return Fail( "Select two rows of edges, or two openings, of the same mesh to connect them." );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].selected ) {
			material = mesh.GetFace( edges[i].faces[0] ).material;
			break;
		}
	}
	return Bridge( rows[0], rows[1], closed[0], material );
}

/*
================
idMeshTools::Fill
================
*/
bool idMeshTools::Fill( const idList<int> &list ) {
	bool found = false;

	SelectEdges( list );
	for ( int i = 0; i < edges.Num(); i++ ) {
		idList<int> verts;

		if ( !edges[i].selected || edges[i].numFaces != 1 ) {
			continue;
		}
		const int material = mesh.GetFace( edges[i].faces[0] ).material;
		// goes along the border, and marks it as done
		verts.Append( edges[i].verts[1] );
		edges[i].numFaces = 0;
		for ( int current = edges[i].verts[0]; current != verts[0]; ) {
			int next;
			for ( next = 0; next < edges.Num() && ( edges[ next ].numFaces != 1 || edges[ next ].verts[1] != current ); next++ ) {
			}
			if ( next == edges.Num() ) {
				return Fail( "The border here isn't closed." );
			}
			edges[ next ].numFaces = 0;
			verts.Append( current );
			current = edges[ next ].verts[0];
		}
		const int numBefore = newFaces.Num();
		AddNewFaces( verts, material );
		if ( newFaces.Num() == numBefore ) {
			return Fail( "This opening has no area." );
		}
		found = true;
	}
	return found ? Finish() : Fail( "Select an edge of an opening to close it." );
}

/*
===============================================================================

	Merge, connect and dissolve

===============================================================================
*/

/*
================
idMeshTools::Merge
================
*/
bool idMeshTools::Merge( const idList<int> &verts, const idList<int> &list ) {
	idList<int>	groups;
	idList<int>	softVerts;
	bool		found = false;

	groups.SetNum( mesh.GetNumVertices() );
	for ( int i = 0; i < groups.Num(); i++ ) {
		groups[i] = i;
	}
	const auto join = [&groups, &found]( int v1, int v2 ) {
		const int from = groups[ v2 ];
		const int to = groups[ v1 ];
		found |= ( from != to );
		for ( int i = 0; i < groups.Num() && from != to; i++ ) {
			if ( groups[i] == from ) {
				groups[i] = to;
			}
		}
	};
	for ( int i = 1; i < verts.Num(); i++ ) {
		join( verts[0], verts[i] );
	}
	for ( int i = 0; i + 1 < list.Num(); i += 2 ) {
		join( list[i], list[ i + 1 ] );
	}
	if ( !found ) {
		return Fail( "Select at least two corners of the same mesh to merge them." );
	}

	FindEdges();
	for ( int i = 0; i < edges.Num(); i++ ) {
		const int v1 = groups[ edges[i].verts[0] ];
		const int v2 = groups[ edges[i].verts[1] ];
		if ( v1 != v2 && ( v1 != edges[i].verts[0] || v2 != edges[i].verts[1] ) && mesh.IsEdgeSoft( edges[i].verts[0], edges[i].verts[1] ) ) {
			softVerts.Append( v1 );
			softVerts.Append( v2 );
		}
	}
	for ( int i = 0; i < groups.Num(); i++ ) {
		idVec3	middle = vec3_origin;
		int		num = 0;

		for ( int j = 0; j < groups.Num() && groups[i] == i; j++ ) {
			if ( groups[j] == i ) {
				middle += mesh.GetLocalVertex( j );
				num++;
			}
		}
		if ( num > 1 ) {
			mesh.SetLocalVertex( i, middle * ( 1.0f / num ) );
			newVerts.Append( mesh.GetVertexNumber( i ) );
		}
	}
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		mapMeshFace_t &face = mesh.EditFace( i );
		for ( int j = 0; j < face.verts.Num(); j++ ) {
			face.verts[j] = groups[ face.verts[j] ];
		}
	}
	for ( int i = 0; i < softVerts.Num(); i += 2 ) {
		mesh.SetEdgeSoft( softVerts[i], softVerts[ i + 1 ], true );
	}
	return Finish();
}

/*
================
idMeshTools::IsInsideFace

If the line between two corners of a face only goes through the inside of it
================
*/
bool idMeshTools::IsInsideFace( int faceNum, int corner1, int corner2 ) const {
	const idList<int> &	verts = mesh.GetFace( faceNum ).verts;
	const idVec3		normal = FaceNormal( faceNum );
	const int			num = verts.Num();
	idList<idVec2>		points;
	int					u = 0, v = 1;

	if ( corner1 == corner2 || ( corner1 + 1 ) % num == corner2 || ( corner2 + 1 ) % num == corner1 || verts[ corner1 ] == verts[ corner2 ] ) {
		return false;
	}
	if ( idMath::Fabs( normal.x ) > idMath::Fabs( normal.y ) && idMath::Fabs( normal.x ) > idMath::Fabs( normal.z ) ) {
		u = 1, v = 2;
	} else if ( idMath::Fabs( normal.y ) > idMath::Fabs( normal.z ) ) {
		u = 2, v = 0;
	}
	for ( int i = 0; i < num; i++ ) {
		points.Append( idVec2( mesh.GetLocalVertex( verts[i] )[u], mesh.GetLocalVertex( verts[i] )[v] ) );
	}

	const auto side = []( const idVec2 &a, const idVec2 &b, const idVec2 &p ) {
		return (double)( b.x - a.x ) * ( p.y - a.y ) - (double)( b.y - a.y ) * ( p.x - a.x );
	};
	const idVec2 &	a = points[ corner1 ];
	const idVec2 &	b = points[ corner2 ];
	const idVec2	middle = ( a + b ) * 0.5f;
	const float		length = ( b - a ).Length();
	bool			isInside = false;

	if ( length < MIN_LENGTH ) {
		return false;
	}
	for ( int i = 0; i < num; i++ ) {
		const int		next = ( i + 1 ) % num;
		const idVec2 &	p = points[i];
		const idVec2 &	q = points[ next ];

		if ( i != corner1 && i != corner2 ) {
			// another corner is on the line
			const float along = ( ( p - a ) * ( b - a ) ) / length;
			if ( along > -MIN_LENGTH && along < length + MIN_LENGTH && idMath::Fabs( side( a, b, p ) ) < MIN_LENGTH * length ) {
				return false;
			}
			if ( next != corner1 && next != corner2 && ( side( a, b, p ) > 0.0 ) != ( side( a, b, q ) > 0.0 ) && ( side( p, q, a ) > 0.0 ) != ( side( p, q, b ) > 0.0 ) ) {
				return false;
			}
		}
		if ( ( p.y > middle.y ) != ( q.y > middle.y ) && middle.x < ( q.x - p.x ) * ( middle.y - p.y ) / ( q.y - p.y ) + p.x ) {
			isInside = !isInside;
		}
	}
	return isInside;
}

/*
================
idMeshTools::CutFace

Returns the index of the new face, which has everything from the lower corner to the higher one
================
*/
int idMeshTools::CutFace( int faceNum, int corner1, int corner2 ) {
	const int		low = Min( corner1, corner2 );
	const int		high = Max( corner1, corner2 );
	const int		copy = mesh.CopyFace( faceNum );
	mapMeshFace_t &	first = mesh.EditFace( faceNum );
	mapMeshFace_t &	second = mesh.EditFace( copy );

	AddNewEdge( first.verts[ low ], first.verts[ high ] );
	for ( int i = first.verts.Num() - 1; i >= 0; i-- ) {
		mapMeshFace_t *face = ( i > low && i < high ) ? &first : ( i < low || i > high ) ? &second : NULL;
		if ( !face ) {
			continue;
		}
		face->verts.RemoveIndex( i );
		if ( face->st.Num() ) {
			face->st.RemoveIndex( i );
		}
		if ( face->colors.Num() ) {
			face->colors.RemoveIndex( i );
		}
	}
	return copy;
}

/*
================
idMeshTools::SplitEdge

Puts a corner into an edge
================
*/
int idMeshTools::SplitEdge( int v1, int v2, double fraction ) {
	idVec3 position;

	for ( int i = 0; i < 3; i++ ) {
		const double start = mesh.GetLocalVertex( v1 )[i];
		position[i] = SnapWhole( (float)( start + ( mesh.GetLocalVertex( v2 )[i] - start ) * fraction ) );
	}
	const int vert = mesh.AddVertex( position );

	if ( mesh.IsEdgeSoft( v1, v2 ) ) {
		mesh.SetEdgeSoft( v1, v2, false );
		mesh.SetEdgeSoft( v1, vert, true );
		mesh.SetEdgeSoft( vert, v2, true );
	}
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		for ( int j = 0; j < mesh.GetFace( i ).verts.Num(); j++ ) {
			const idList<int> &	verts = mesh.GetFace( i ).verts;
			const int			next = ( j + 1 ) % verts.Num();

			if ( ( verts[j] == v1 && verts[ next ] == v2 ) || ( verts[j] == v2 && verts[ next ] == v1 ) ) {
				mapMeshFace_t &	face = mesh.EditFace( i );
				const float		along = (float)( face.verts[j] == v1 ? fraction : 1.0 - fraction );
				const idVec2	st = face.st.Num() ? face.st[j] + ( face.st[ next ] - face.st[j] ) * along : vec2_origin;
				InsertCorner( face, j + 1, vert, st, face.colors.Num() ? face.colors[j] : 0 );
				j++;
			}
		}
	}
	newVerts.Append( mesh.GetVertexNumber( vert ) );
	return vert;
}

/*
================
idMeshTools::ConnectVerts
================
*/
bool idMeshTools::ConnectVerts( const idList<int> &verts ) {
	idList<bool>	isSelected;
	bool			found = false;

	isSelected.SetNum( mesh.GetNumVertices() );
	for ( int i = 0; i < isSelected.Num(); i++ ) {
		isSelected[i] = false;
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		isSelected[ verts[i] ] = true;
		newVerts.Append( mesh.GetVertexNumber( verts[i] ) );
	}
	// the new ones are at the end, and can be cut again
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		for ( int j = 0; j < mesh.GetFace( i ).verts.Num(); j++ ) {
			for ( int k = j + 1; k < mesh.GetFace( i ).verts.Num(); k++ ) {
				const idList<int> &faceVerts = mesh.GetFace( i ).verts;
				if ( isSelected[ faceVerts[j] ] && isSelected[ faceVerts[k] ] && IsInsideFace( i, j, k ) ) {
					CutFace( i, j, k );
					found = true;
					j = -1;
					break;
				}
			}
		}
	}
	return found ? Finish() : Fail( "Select two corners of a face that can be connected through the inside of it." );
}

/*
================
idMeshTools::ConnectEdges
================
*/
bool idMeshTools::ConnectEdges( const idList<int> &list ) {
	const int		numFaces = mesh.GetNumFaces();
	idList<int>		middles;

	if ( !SelectEdges( list ) ) {
		return Fail( "Select edges to connect their middles." );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].selected ) {
			middles.Append( SplitEdge( edges[i].verts[0], edges[i].verts[1] ) );
		}
	}
	for ( int i = 0; i < numFaces; i++ ) {
		const mapMeshFace_t	old = mesh.GetFace( i );
		idList<int>			corners;

		for ( int j = 0; j < old.verts.Num(); j++ ) {
			if ( middles.FindIndex( old.verts[j] ) != -1 ) {
				corners.Append( j );
			}
		}
		if ( corners.Num() == 2 && IsInsideFace( i, corners[0], corners[1] ) ) {
			CutFace( i, corners[0], corners[1] );
		}
		if ( corners.Num() < 3 || !mesh.IsFaceConvex( i ) ) {
			continue;
		}
		// one part for each corner between them
		idVec3 position = vec3_origin;
		for ( int j = 0; j < corners.Num(); j++ ) {
			position += mesh.GetLocalVertex( old.verts[ corners[j] ] );
		}
		position *= 1.0f / corners.Num();
		const int		center = mesh.AddVertex( position );
		const idVec2	centerST = old.st.Num() ? TexCoordAt( old, 0, position ) : vec2_origin;
		for ( int j = 0; j < corners.Num(); j++ ) {
			const int		end = corners[ ( j + 1 ) % corners.Num() ];
			mapMeshFace_t &	part = mesh.EditFace( j == 0 ? i : mesh.CopyFace( i ) );

			part.verts.SetNum( 0, false );
			part.st.SetNum( 0, false );
			part.colors.SetNum( 0, false );
			for ( int k = corners[j]; ; k = ( k + 1 ) % old.verts.Num() ) {
				part.verts.Append( old.verts[k] );
				if ( old.st.Num() ) {
					part.st.Append( old.st[k] );
				}
				if ( old.colors.Num() ) {
					part.colors.Append( old.colors[k] );
				}
				if ( k == end ) {
					break;
				}
			}
			InsertCorner( part, part.verts.Num(), center, centerST, old.colors.Num() ? old.colors[0] : 0 );
			AddNewEdge( old.verts[ corners[j] ], center );
		}
	}
	return Finish();
}

/*
================
idMeshTools::JoinFaces

Makes one face of the two at an edge. They can also be the same already, and then the edge goes away when the mesh is cleaned
================
*/
bool idMeshTools::JoinFaces( int v1, int v2 ) {
	int faces[2] = { -1, -1 };
	int corners[2] = { 0, 0 };

	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idList<int> &verts = mesh.GetFace( i ).verts;
		for ( int j = 0; j < verts.Num(); j++ ) {
			const int next = verts[ ( j + 1 ) % verts.Num() ];
			for ( int k = 0; k < 2; k++ ) {
				if ( verts[j] == ( k ? v2 : v1 ) && next == ( k ? v1 : v2 ) ) {
					faces[k] = i;
					corners[k] = j;
				}
			}
		}
	}
	if ( faces[0] == -1 && faces[1] == -1 ) {
		return true;		// it's gone already
	}
	if ( faces[0] == -1 || faces[1] == -1 ) {
		return Fail( "Edges at the border of a mesh can't be dissolved." );
	}
	if ( faces[0] == faces[1] ) {
		return true;
	}
	if ( FaceNormal( faces[0] ) * FaceNormal( faces[1] ) < MAX_JOIN_COSINE ) {
		return Fail( "The angle between these faces is too large for making one of them." );
	}

	const mapMeshFace_t	first = mesh.GetFace( faces[0] );
	const mapMeshFace_t	second = mesh.GetFace( faces[1] );
	mapMeshFace_t &		face = mesh.EditFace( faces[0] );
	const int			num = second.verts.Num();

	if ( second.colors.Num() && !first.colors.Num() ) {
		for ( int i = 0; i < face.verts.Num(); i++ ) {
			face.colors.Append( 0xffffffff );
		}
	}
	for ( int i = 0; i < num - 2; i++ ) {
		const int		corner = ( corners[1] + 2 + i ) % num;
		const idVec2	st = first.st.Num() ? TexCoordAt( first, corners[0], mesh.GetLocalVertex( second.verts[ corner ] ) ) : vec2_origin;
		InsertCorner( face, corners[0] + 1 + i, second.verts[ corner ], st, second.colors.Num() ? second.colors[ corner ] : 0xffffffff );
	}
	mesh.EditFace( faces[1] ).verts.Clear();
	mesh.EditFace( faces[1] ).st.Clear();
	mesh.EditFace( faces[1] ).colors.Clear();

	// Edges that both have next to this one are now in the face twice
	for ( int i = 0; i < face.verts.Num() && face.verts.Num() > 2; i++ ) {
		const int count = face.verts.Num();
		const int next = ( i + 1 ) % count;
		if ( face.verts[ ( i + count - 1 ) % count ] != face.verts[ next ] ) {
			continue;
		}
		for ( int j = 0; j < 2; j++ ) {
			const int corner = j ? Min( i, next ) : Max( i, next );
			face.verts.RemoveIndex( corner );
			if ( face.st.Num() ) {
				face.st.RemoveIndex( corner );
			}
			if ( face.colors.Num() ) {
				face.colors.RemoveIndex( corner );
			}
		}
		i = -1;
	}
	return true;
}

/*
================
idMeshTools::RemoveStraightVerts

Those that are now only in the middle of a straight edge
================
*/
void idMeshTools::RemoveStraightVerts( const idList<int> &verts ) {
	for ( int i = 0; i < verts.Num(); i++ ) {
		idList<int>	faces, corners;
		bool		isStraight = true;

		for ( int j = 0; j < mesh.GetNumFaces(); j++ ) {
			const idList<int> &	faceVerts = mesh.GetFace( j ).verts;
			const int			num = faceVerts.Num();
			for ( int k = 0; k < num; k++ ) {
				if ( faceVerts[k] != verts[i] ) {
					continue;
				}
				idVec3 before = mesh.GetLocalVertex( verts[i] ) - mesh.GetLocalVertex( faceVerts[ ( k + num - 1 ) % num ] );
				idVec3 after = mesh.GetLocalVertex( faceVerts[ ( k + 1 ) % num ] ) - mesh.GetLocalVertex( verts[i] );
				before.Normalize();
				after.Normalize();
				isStraight &= ( num > 3 && before * after > 0.99999f );
				faces.Append( j );
				corners.Append( k );
			}
		}
		if ( !isStraight || faces.Num() > 2 || ( faces.Num() == 2 && faces[0] == faces[1] ) ) {
			continue;
		}
		for ( int j = 0; j < faces.Num(); j++ ) {
			mapMeshFace_t &face = mesh.EditFace( faces[j] );
			face.verts.RemoveIndex( corners[j] );
			if ( face.st.Num() ) {
				face.st.RemoveIndex( corners[j] );
			}
			if ( face.colors.Num() ) {
				face.colors.RemoveIndex( corners[j] );
			}
		}
	}
}

/*
================
idMeshTools::DissolveVerts
================
*/
bool idMeshTools::DissolveVerts( const idList<int> &verts ) {
	for ( int i = 0; i < verts.Num(); i++ ) {
		const int	vert = verts[i];
		int			numFaces = 0;

		FindEdges();
		for ( int j = 0; j < mesh.GetNumFaces(); j++ ) {
			numFaces += ( mesh.GetFace( j ).verts.FindIndex( vert ) != -1 );
		}
		for ( int j = 0; j < edges.Num() && numFaces > 2; j++ ) {
			if ( ( edges[j].verts[0] == vert || edges[j].verts[1] == vert ) && edges[j].numFaces == 2 && !JoinFaces( edges[j].verts[0], edges[j].verts[1] ) ) {
				return false;
			}
		}
		for ( int j = 0; j < mesh.GetNumFaces(); j++ ) {
			mapMeshFace_t &	face = mesh.EditFace( j );
			for ( int corner = face.verts.FindIndex( vert ); corner != -1; corner = face.verts.FindIndex( vert ) ) {
				face.verts.RemoveIndex( corner );
				if ( face.st.Num() ) {
					face.st.RemoveIndex( corner );
				}
				if ( face.colors.Num() ) {
					face.colors.RemoveIndex( corner );
				}
			}
		}
	}
	return Finish();
}

/*
================
idMeshTools::DissolveEdges
================
*/
bool idMeshTools::DissolveEdges( const idList<int> &list ) {
	idList<int> verts;

	for ( int i = 0; i + 1 < list.Num(); i += 2 ) {
		if ( !JoinFaces( list[i], list[ i + 1 ] ) ) {
			return false;
		}
		verts.AddUnique( list[i] );
		verts.AddUnique( list[ i + 1 ] );
	}
	RemoveStraightVerts( verts );
	return Finish();
}

/*
================
idMeshTools::DissolveFaces
================
*/
bool idMeshTools::DissolveFaces( const idList<int> &faces ) {
	idList<int>	list, numbers;

	FindEdges();
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].numFaces == 2 && faces.FindIndex( edges[i].faces[0] ) != -1 && faces.FindIndex( edges[i].faces[1] ) != -1 ) {
			list.Append( edges[i].verts[0] );
			list.Append( edges[i].verts[1] );
		}
	}
	if ( !list.Num() ) {
		return Fail( "Select faces beside each other to make one of them." );
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		numbers.Append( mesh.GetFace( faces[i] ).number );
	}
	if ( !DissolveEdges( list ) ) {
		return false;
	}
	newFaces = numbers;		// most of them are gone
	return true;
}

/*
===============================================================================

	Delete and smooth

===============================================================================
*/

/*
================
idMeshTools::DeleteVerts
================
*/
bool idMeshTools::DeleteVerts( const idList<int> &verts ) {
	idList<int> faces;

	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		for ( int j = 0; j < verts.Num(); j++ ) {
			if ( mesh.GetFace( i ).verts.FindIndex( verts[j] ) != -1 ) {
				faces.Append( i );
				break;
			}
		}
	}
	return DeleteFaces( faces );
}

/*
================
idMeshTools::DeleteEdges
================
*/
bool idMeshTools::DeleteEdges( const idList<int> &list ) {
	idList<int> faces;

	SelectEdges( list );
	for ( int i = 0; i < edges.Num(); i++ ) {
		for ( int j = 0; j < Min( edges[i].numFaces, 2 ) && edges[i].selected; j++ ) {
			faces.AddUnique( edges[i].faces[j] );
		}
	}
	return DeleteFaces( faces );
}

/*
================
idMeshTools::DeleteFaces
================
*/
bool idMeshTools::DeleteFaces( const idList<int> &faces ) {
	for ( int i = 0; i < faces.Num(); i++ ) {
		mesh.EditFace( faces[i] ).verts.Clear();
	}
	return faces.Num() ? Finish() : Fail( "There is no face to delete." );
}

/*
================
idMeshTools::SmoothEdges
================
*/
bool idMeshTools::SmoothEdges( const idList<int> &list ) {
	bool allSoft = true;

	if ( !SelectEdges( list ) ) {
		return Fail( "Select edges to make them soft or hard." );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		allSoft &= ( !edges[i].selected || mesh.IsEdgeSoft( edges[i].verts[0], edges[i].verts[1] ) );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].selected ) {
			mesh.SetEdgeSoft( edges[i].verts[0], edges[i].verts[1], !allSoft );
			AddNewEdge( edges[i].verts[0], edges[i].verts[1] );
		}
	}
	return true;
}

/*
================
idMeshTools::SmoothFaces
================
*/
bool idMeshTools::SmoothFaces( const idList<int> &faces, float angle ) {
	const float minCos = idMath::Cos( DEG2RAD( angle ) ) - 0.0001f;

	FindEdges();
	for ( int i = 0; i < faces.Num(); i++ ) {
		newFaces.Append( mesh.GetFace( faces[i] ).number );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		const meshToolEdge_t &edge = edges[i];
		if ( edge.numFaces == 2 && ( !faces.Num() || ( faces.FindIndex( edge.faces[0] ) != -1 && faces.FindIndex( edge.faces[1] ) != -1 ) ) ) {
			mesh.SetEdgeSoft( edge.verts[0], edge.verts[1], FaceNormal( edge.faces[0] ) * FaceNormal( edge.faces[1] ) >= minCos );
		}
	}
	return true;
}

/*
================
idMeshTools::PlaneSide

1 in front of the plane, -1 behind it and 0 on it
================
*/
int idMeshTools::PlaneSide( const double plane[4], int vert ) const {
	const double distance = PlaneDistance( plane, vert );

	return distance > MIN_LENGTH ? 1 : distance < -MIN_LENGTH ? -1 : 0;
}

/*
================
idMeshTools::PlaneDistance
================
*/
double idMeshTools::PlaneDistance( const double plane[4], int vert ) const {
	const idVec3 &v = mesh.GetLocalVertex( vert );

	return plane[0] * v.x + plane[1] * v.y + plane[2] * v.z + plane[3];
}

/*
================
idMeshTools::CutPlane

Faces beside those that are cut get a corner more, so that nothing opens between them
================
*/
bool idMeshTools::CutPlane( const double plane[4], const idList<int> &faces ) {
	idList<int>	left = faces;
	bool		found = false;

	for ( int i = 0; i < mesh.GetNumFaces() && faces.Num() == 0; i++ ) {
		left.Append( i );
	}
	const int numFaces = left.Num();
	for ( int i = 0; i < numFaces; i++ ) {
		for ( int j = 0; j < mesh.GetFace( left[i] ).verts.Num(); j++ ) {
			const idList<int> &	verts = mesh.GetFace( left[i] ).verts;
			const int			v1 = verts[j];
			const int			v2 = verts[ ( j + 1 ) % verts.Num() ];

			if ( PlaneSide( plane, v1 ) * PlaneSide( plane, v2 ) < 0 ) {
				const double distance = PlaneDistance( plane, v1 );
				SplitEdge( v1, v2, distance / ( distance - PlaneDistance( plane, v2 ) ) );
				found = true;
			}
		}
	}

	// a concave face can fall into more than two pieces
	while( left.Num() ) {
		const int			faceNum = left[ left.Num() - 1 ];
		const idList<int> &	verts = mesh.GetFace( faceNum ).verts;
		idList<int>			corners;
		int					copy = -1;

		for ( int i = 0; i < verts.Num(); i++ ) {
			if ( PlaneSide( plane, verts[i] ) == 0 ) {
				corners.Append( i );
			}
		}
		for ( int i = 0; copy == -1 && i < corners.Num() && corners.Num() < verts.Num(); i++ ) {
			for ( int j = i + 1; j < corners.Num() && copy == -1; j++ ) {
				if ( IsInsideFace( faceNum, corners[i], corners[j] ) ) {
					copy = CutFace( faceNum, corners[i], corners[j] );
				}
			}
		}
		if ( copy != -1 ) {
			left.Append( copy );
			found = true;
		} else {
			left.SetNum( left.Num() - 1, false );
		}
	}
	isUncut = !found;
	return found ? Finish() : Fail( "The line doesn't cross what is selected." );
}

/*
================
idMeshTools::KeepSide

Removes everything behind the plane, and closes the mesh there. No face can cross the plane, so CutPlane comes first
================
*/
bool idMeshTools::KeepSide( const double plane[4] ) {
	const idVec3		normal( (float)plane[0], (float)plane[1], (float)plane[2] );
	idList<int>			open;			// two corners for each edge that was open already
	idList<int>			starts, ends;	// of the edges that the new faces need
	idList<int>			materials;
	idList< idList<int> >	loops;
	idList<int>			loopMaterials;

	FindEdges();
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].numFaces == 1 ) {
			open.Append( Min( edges[i].verts[0], edges[i].verts[1] ) );
			open.Append( Max( edges[i].verts[0], edges[i].verts[1] ) );
		}
	}
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idList<int> &	verts = mesh.GetFace( i ).verts;
		bool				front = false, back = false;

		for ( int j = 0; j < verts.Num(); j++ ) {
			const int side = PlaneSide( plane, verts[j] );
			front |= ( side > 0 );
			back |= ( side < 0 );
		}
		if ( front && back ) {
			return Fail( "A face that isn't flat can't be cut here." );
		}
		// one that is on the plane goes if what is behind it does
		if ( back || ( !front && FaceNormal( i ) * normal > 0.0f ) ) {
			mesh.EditFace( i ).verts.Clear();
		}
	}

	FindEdges();
	for ( int i = 0; i < edges.Num(); i++ ) {
		const int	low = Min( edges[i].verts[0], edges[i].verts[1] );
		const int	high = Max( edges[i].verts[0], edges[i].verts[1] );
		bool		wasOpen = ( edges[i].numFaces != 1 || PlaneSide( plane, low ) != 0 || PlaneSide( plane, high ) != 0 );

		for ( int j = 0; j < open.Num() && !wasOpen; j += 2 ) {
			wasOpen = ( open[j] == low && open[ j + 1 ] == high );
		}
		if ( !wasOpen ) {
			starts.Append( edges[i].verts[1] );
			ends.Append( edges[i].verts[0] );
			materials.Append( mesh.GetFace( edges[i].faces[0] ).material );
		}
	}

	// the new faces look away from what stays
	const idVec3 facing = normal * -1.0f;
	while( starts.Num() ) {
		idList<int>	loop;
		const int	first = starts[0];
		const int	material = materials[0];
		int			next = 0;

		while( next != -1 ) {
			const int	from = starts[ next ];
			const int	at = ends[ next ];
			double		best = 0.0;

			loop.Append( from );
			starts.RemoveIndex( next );
			ends.RemoveIndex( next );
			materials.RemoveIndex( next );
			next = -1;
			if ( at == first ) {
				break;
			}
			// where parts touch in one corner, the sharpest turn to the left stays in the same part
			for ( int i = 0; i < starts.Num(); i++ ) {
				if ( starts[i] != at ) {
					continue;
				}
				const idVec3	dir1 = mesh.GetLocalVertex( at ) - mesh.GetLocalVertex( from );
				const idVec3	dir2 = mesh.GetLocalVertex( ends[i] ) - mesh.GetLocalVertex( at );
				const double	turn = atan2( dir1.Cross( dir2 ) * facing, dir1 * dir2 );
				if ( next == -1 || turn > best ) {
					best = turn;
					next = i;
				}
			}
			if ( next == -1 ) {
				loop.Clear();		// a mesh that was open stays open here
			}
		}
		if ( loop.Num() >= 3 ) {
			loops.Append( loop );
			loopMaterials.Append( material );
		}
	}
	if ( !FillLoops( loops, loopMaterials, facing ) ) {
		return false;
	}
	return hasGap ? Fail( "Some of the new faces would have no area." ) : Finish();
}

/*
================
Cross

Positive if p is to the left of the line from a to b
================
*/
static double Cross( const idVec2 &a, const idVec2 &b, const idVec2 &p ) {
	return (double)( b.x - a.x ) * ( p.y - a.y ) - (double)( b.y - a.y ) * ( p.x - a.x );
}

/*
================
Touches

If the lines from a to b and from p to q have something in common, except for an end that is the same place in both
================
*/
static bool Touches( const idVec2 &a, const idVec2 &b, const idVec2 &p, const idVec2 &q ) {
	const float	length = ( b - a ).Length();
	const float	otherLength = ( q - p ).Length();
	const auto	isOnLine = []( const idVec2 &start, const idVec2 &end, float size, const idVec2 &point ) {
		const float along = ( ( point - start ) * ( end - start ) ) / size;
		return point != start && point != end && along > -MIN_LENGTH && along < size + MIN_LENGTH && idMath::Fabs( Cross( start, end, point ) ) < MIN_LENGTH * size;
	};

	if ( length < MIN_LENGTH || otherLength < MIN_LENGTH ) {
		return false;
	}
	if ( isOnLine( a, b, length, p ) || isOnLine( a, b, length, q ) || isOnLine( p, q, otherLength, a ) || isOnLine( p, q, otherLength, b ) ) {
		return true;
	}
	if ( a == p || a == q || b == p || b == q ) {
		return ( a == p && b == q ) || ( a == q && b == p );
	}
	return ( Cross( a, b, p ) > 0.0 ) != ( Cross( a, b, q ) > 0.0 ) && ( Cross( p, q, a ) > 0.0 ) != ( Cross( p, q, b ) > 0.0 );
}

/*
================
IsInsideCorner

If the direction to a point starts inside of the polygon, which is on the left of its edges
================
*/
static bool IsInsideCorner( const idList<idVec2> &points, const idList<int> &loop, int corner, const idVec2 &target ) {
	const idVec2 &	at = points[ loop[ corner ] ];
	const idVec2 &	previous = points[ loop[ ( corner + loop.Num() - 1 ) % loop.Num() ] ];
	const idVec2 &	next = points[ loop[ ( corner + 1 ) % loop.Num() ] ];

	if ( Cross( previous, at, next ) > 0.0 ) {
		return Cross( at, next, target ) > 0.0 && Cross( at, target, previous ) > 0.0;
	}
	return !( Cross( at, previous, target ) >= 0.0 && Cross( at, target, next ) >= 0.0 );
}

/*
================
CountRepeats
================
*/
static int CountRepeats( const idList<int> &loop ) {
	int count = 0;

	for ( int i = 0; i < loop.Num(); i++ ) {
		count += ( loop.FindIndex( loop[i] ) != i );
	}
	return count;
}

/*
================
idMeshTools::FillLoops

A face can't have a hole, so a ring becomes more than one face
================
*/
bool idMeshTools::FillLoops( const idList< idList<int> > &loops, const idList<int> &materials, const idVec3 &normal ) {
	idList<idVec2>			points;
	idList< idList<int> >	outer, holes;
	idList<int>				outerMaterials;
	idVec3					right, up;

	normal.NormalVectors( right, up );
	if ( right.Cross( up ) * normal < 0.0f ) {
		up = -up;
	}
	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		points.Append( idVec2( mesh.GetLocalVertex( i ) * right, mesh.GetLocalVertex( i ) * up ) );
	}
	const auto area = [&points]( const idList<int> &loop ) {
		double sum = 0.0;
		for ( int i = 1; i + 1 < loop.Num(); i++ ) {
			sum += Cross( points[ loop[0] ], points[ loop[i] ], points[ loop[ i + 1 ] ] );
		}
		return sum;
	};
	const auto isInside = [&points]( const idList<int> &loop, const idVec2 &p ) {
		bool inside = false;
		for ( int i = 0; i < loop.Num(); i++ ) {
			const idVec2 &a = points[ loop[i] ];
			const idVec2 &b = points[ loop[ ( i + 1 ) % loop.Num() ] ];
			if ( ( a.y > p.y ) != ( b.y > p.y ) && p.x < (double)( b.x - a.x ) * ( p.y - a.y ) / ( b.y - a.y ) + a.x ) {
				inside = !inside;
			}
		}
		return inside;
	};

	for ( int i = 0; i < loops.Num(); i++ ) {
		if ( area( loops[i] ) > 0.0 ) {
			outer.Append( loops[i] );
			outerMaterials.Append( materials[i] );
		} else {
			holes.Append( loops[i] );
		}
	}

	for ( int i = 0; i < outer.Num(); i++ ) {
		idList< idList<int> >	inside, parts;

		for ( int j = holes.Num() - 1; j >= 0; j-- ) {
			// the one that belongs to it is the smallest around the hole
			const idVec2	point = points[ holes[j][0] ];
			bool			belongs = isInside( outer[i], point );
			for ( int k = 0; k < outer.Num() && belongs; k++ ) {
				belongs = ( k == i || !isInside( outer[k], point ) || area( outer[k] ) > area( outer[i] ) );
			}
			if ( belongs ) {
				inside.Append( holes[j] );
				holes.RemoveIndex( j );
			}
		}

		// a line to each hole makes one polygon of them, which goes there and back
		idList<int> loop = outer[i];
		while( inside.Num() ) {
			double	bestLength = 0.0;
			int		best[3] = { -1, -1, -1 };

			for ( int j = 0; j < inside.Num(); j++ ) {
				for ( int k = 0; k < inside[j].Num(); k++ ) {
					for ( int l = 0; l < loop.Num(); l++ ) {
						const idVec2 &	a = points[ loop[l] ];
						const idVec2 &	b = points[ inside[j][k] ];
						const double	length = ( b - a ).LengthSqr();
						if ( ( best[0] != -1 && length >= bestLength ) || !IsInsideCorner( points, loop, l, b ) ) {
							continue;
						}
						bool blocked = false;
						for ( int m = 0; m < loop.Num() && !blocked; m++ ) {
							blocked = Touches( a, b, points[ loop[m] ], points[ loop[ ( m + 1 ) % loop.Num() ] ] );
						}
						for ( int n = 0; n < inside.Num() && !blocked; n++ ) {
							for ( int m = 0; m < inside[n].Num() && !blocked; m++ ) {
								blocked = Touches( a, b, points[ inside[n][m] ], points[ inside[n][ ( m + 1 ) % inside[n].Num() ] ] );
							}
						}
						if ( !blocked ) {
							bestLength = length;
							best[0] = j;
							best[1] = k;
							best[2] = l;
						}
					}
				}
			}
			if ( best[0] == -1 ) {
				return Fail( "The opening here can't be closed." );
			}
			const idList<int> &	hole = inside[ best[0] ];
			idList<int>			joined;
			for ( int j = 0; j <= best[2]; j++ ) {
				joined.Append( loop[j] );
			}
			for ( int j = 0; j <= hole.Num(); j++ ) {
				joined.Append( hole[ ( best[1] + j ) % hole.Num() ] );
			}
			for ( int j = best[2]; j < loop.Num(); j++ ) {
				joined.Append( loop[j] );
			}
			loop = joined;
			inside.RemoveIndex( best[0] );
		}

		// divides it until no corner is in the same face twice
		parts.Append( loop );
		while( parts.Num() ) {
			const idList<int>	part = parts[ parts.Num() - 1 ];
			const int			repeats = CountRepeats( part );
			double				bestLength = 0.0;
			int					bestRepeats = repeats;
			idList<int>			best[2];

			parts.SetNum( parts.Num() - 1, false );
			if ( repeats == 0 ) {
				AddNewFaces( part, outerMaterials[i] );
				continue;
			}
			for ( int j = 0; j < part.Num(); j++ ) {
				for ( int k = j + 2; k < part.Num(); k++ ) {
					const idVec2 &	a = points[ part[j] ];
					const idVec2 &	b = points[ part[k] ];
					const double	length = ( b - a ).LengthSqr();
					idList<int>		halves[2];

					if ( part[j] == part[k] || ( j == 0 && k == part.Num() - 1 ) || !IsInsideCorner( points, part, j, b ) || !IsInsideCorner( points, part, k, a ) ) {
						continue;
					}
					for ( int l = 0; l < part.Num(); l++ ) {
						if ( l >= j && l <= k ) {
							halves[0].Append( part[l] );
						}
						if ( l <= j || l >= k ) {
							halves[1].Append( part[l] );
						}
					}
					const int count = CountRepeats( halves[0] ) + CountRepeats( halves[1] );
					if ( count > bestRepeats || ( count == bestRepeats && ( best[0].Num() == 0 || length >= bestLength ) ) ) {
						continue;
					}
					bool blocked = false;
					for ( int l = 0; l < part.Num() && !blocked; l++ ) {
						blocked = Touches( a, b, points[ part[l] ], points[ part[ ( l + 1 ) % part.Num() ] ] );
					}
					if ( !blocked ) {
						bestRepeats = count;
						bestLength = length;
						best[0] = halves[0];
						best[1] = halves[1];
					}
				}
			}
			if ( best[0].Num() == 0 ) {
				return Fail( "The opening here can't be closed." );
			}
			parts.Append( best[0] );
			parts.Append( best[1] );
		}
	}
	return true;
}
