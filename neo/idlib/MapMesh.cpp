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
#include "idlib/DeclBlock.h"
#include "idlib/bv/Bounds.h"
#include "idlib/containers/HashIndex.h"
#include "idlib/hashing/CRC32.h"

#include "idlib/MapFile.h"

/*
===============================================================================

	idMapMesh

	Everything here is made with basic arithmetic and square roots, which have the
	same result on every platform. Compiled levels have to match everywhere.

===============================================================================
*/

const double	MESH_AREA_EPSILON		= 1e-4;		// of the cross product of two edges
const float		MESH_PLANE_EPSILON		= 0.01f;
const float		MESH_VERTEX_EPSILON		= 0.01f;
const float		MESH_TEXTURE_SCALE		= 1.0f / 128.0f;	// repeats per unit

static const char *collisionNames[] = { "auto", "mesh", "hull", "none" };

typedef struct meshEdge_s {
	int						verts[2];		// the lower one is first
	int						forward;		// faces that use it in this direction
	int						backward;
	int						corners[4];		// at the first and second vertex, for the first two faces
} meshEdge_t;

/*
================
FindEdge
================
*/
static meshEdge_t &FindEdge( idList<meshEdge_t> &edges, idHashIndex &hash, int v1, int v2 ) {
	const int low = Min( v1, v2 );
	const int high = Max( v1, v2 );
	const int key = low * 1031 + high;

	for ( int i = hash.First( key ); i != -1; i = hash.Next( i ) ) {
		if ( edges[i].verts[0] == low && edges[i].verts[1] == high ) {
			return edges[i];
		}
	}

	meshEdge_t edge;
	memset( &edge, 0, sizeof( edge ) );
	edge.verts[0] = low;
	edge.verts[1] = high;
	hash.Add( key, edges.Append( edge ) );
	return edges[ edges.Num() - 1 ];
}

/*
================
AddFaceEdges

firstCorner is the number of corners of the faces before this one
================
*/
static void AddFaceEdges( idList<meshEdge_t> &edges, idHashIndex &hash, const mapMeshFace_t &face, int firstCorner ) {
	for ( int i = 0; i < face.verts.Num(); i++ ) {
		const int next = ( i + 1 ) % face.verts.Num();
		meshEdge_t &edge = FindEdge( edges, hash, face.verts[i], face.verts[next] );
		const bool forward = ( edge.verts[0] == face.verts[i] );
		const int numFaces = edge.forward + edge.backward;

		if ( numFaces < 2 ) {
			edge.corners[ numFaces * 2 + 0 ] = firstCorner + ( forward ? i : next );
			edge.corners[ numFaces * 2 + 1 ] = firstCorner + ( forward ? next : i );
		}
		if ( forward ) {
			edge.forward++;
		} else {
			edge.backward++;
		}
	}
}

/*
================
AddPlane

Leaves out planes that are already there
================
*/
static void AddPlane( idList<idPlane> &planes, const idPlane &plane ) {
	for ( int i = 0; i < planes.Num(); i++ ) {
		if ( planes[i].Compare( plane, 0.0001f, MESH_PLANE_EPSILON ) ) {
			return;
		}
	}
	planes.Append( plane );
}

/*
================
idMapMesh::idMapMesh
================
*/
idMapMesh::idMapMesh( void ) {
	type = TYPE_MESH;
	origin.Zero();
	axis.Identity();
	collision = MESH_COLLISION_AUTO;
}

/*
================
ReadInt

Moves the text to what follows the number
================
*/
static bool ReadInt( const char *&text, int &number ) {
	char *end;

	number = (int)strtol( text, &end, 10 );
	if ( end == text || ( *end != ' ' && *end != '\t' && *end != '\0' ) ) {
		return false;
	}
	while( *end == ' ' || *end == '\t' ) {
		end++;
	}
	text = end;
	return true;
}

/*
================
FindNumber
================
*/
static int FindNumber( const idHashIndex &hash, const idList<int> &numbers, int number ) {
	for ( int i = hash.First( number ); i != -1; i = hash.Next( i ) ) {
		if ( numbers[i] == number ) {
			return i;
		}
	}
	return -1;
}

/*
================
idMapMesh::FromBlock
================
*/
idMapMesh *idMapMesh::FromBlock( const idDeclBlock &block, const char *fileName ) {
	idMapMesh *	mesh = new idMapMesh();
	idHashIndex	vertHash, faceHash;
	idList<int>	faceNumbers;
	const char *problem = NULL;
	int			line = block.GetLine();

	// the vertices and materials first, because the other lines refer to them
	for ( int i = 0; i < block.NumValues() && !problem; i++ ) {
		const declValue_t &value = block.GetValue( i );
		const char *text = value.value;
		int number;

		line = value.line;
		if ( !value.key.Icmp( "vertex" ) ) {
			idVec3 v;

			if ( !ReadInt( text, number ) || !( text = MapFile_ParseFloats( text, v.ToFloatPtr(), 3 ) ) || text[0] ) {
				problem = "a vertex needs its number and three coordinates";
			} else if ( FindNumber( vertHash, mesh->vertNumbers, number ) != -1 ) {
				problem = "there already is a vertex with this number";
			} else {
				vertHash.Add( number, mesh->vertNumbers.Append( number ) );
				mesh->verts.Append( v );
			}
		} else if ( !value.key.Icmp( "material" ) ) {
			if ( !ReadInt( text, number ) || !text[0] ) {
				problem = "a material needs its number and its name";
			} else if ( mesh->materialNumbers.FindIndex( number ) != -1 ) {
				problem = "there already is a material with this number";
			} else {
				mesh->materialNumbers.Append( number );
				mesh->materials.Append( text );
			}
		} else if ( !value.key.Icmp( "id" ) ) {
			mesh->id = value.value;
		} else if ( !value.key.Icmp( "origin" ) ) {
			if ( !MapFile_ParseFloats( text, mesh->origin.ToFloatPtr(), 3 ) ) {
				problem = "an origin has three numbers";
			}
		} else if ( !value.key.Icmp( "rotation" ) ) {
			if ( !MapFile_ParseFloats( text, mesh->axis.ToFloatPtr(), 9 ) ) {
				problem = "a rotation has nine numbers";
			}
		} else if ( !value.key.Icmp( "collision" ) ) {
			for ( number = 0; number < 4 && value.value.Icmp( collisionNames[number] ) != 0; number++ ) {
			}
			if ( number == 4 ) {
				problem = "the collision of a mesh can be auto, mesh, hull or none";
			} else {
				mesh->collision = (mapMeshCollision_t)number;
			}
		} else if ( value.key.Icmp( "face" ) != 0 && value.key.Icmp( "uv" ) != 0 && value.key.Icmp( "color" ) != 0 && value.key.Icmp( "soft" ) != 0 ) {
			mesh->epairs.Set( value.key, value.value );
		}
	}

	for ( int i = 0; i < block.NumValues() && !problem; i++ ) {
		const declValue_t &value = block.GetValue( i );
		const char *text = value.value;
		int number, material;

		if ( value.key.Icmp( "face" ) != 0 ) {
			continue;
		}
		line = value.line;
		if ( !ReadInt( text, number ) || !ReadInt( text, material ) ) {
			problem = "a face needs its number and the one of its material";
			break;
		}
		material = mesh->materialNumbers.FindIndex( material );
		if ( material == -1 ) {
			problem = "there is no material with this number";
			break;
		}
		if ( FindNumber( faceHash, faceNumbers, number ) != -1 ) {
			problem = "there already is a face with this number";
			break;
		}

		mapMeshFace_t &face = mesh->faces.Alloc();
		faceHash.Add( number, faceNumbers.Append( number ) );
		face.number = number;
		face.material = material;
		face.unwrapped = ( idStr::Icmpn( text, "uv ", 3 ) == 0 );
		face.texVec[0].Zero();
		face.texVec[1].Zero();
		if ( face.unwrapped ) {
			text += 3;
		} else {
			text = MapFile_ParseFloats( text, face.texVec[0].ToFloatPtr(), 4 );
			if ( text ) {
				text = MapFile_ParseFloats( text, face.texVec[1].ToFloatPtr(), 4 );
			}
			if ( !text ) {
				problem = "a face needs two texture axes with four numbers each, or the word uv";
				break;
			}
		}
		face.verts.SetGranularity( 4 );
		while( text[0] && !problem ) {
			if ( !ReadInt( text, number ) || ( number = FindNumber( vertHash, mesh->vertNumbers, number ) ) == -1 ) {
				problem = "there is no vertex with this number";
			} else {
				face.verts.Append( number );
			}
		}
		if ( !problem && face.verts.Num() < 3 ) {
			problem = "a face needs at least three vertices";
		}
	}

	for ( int i = 0; i < block.NumValues() && !problem; i++ ) {
		const declValue_t &value = block.GetValue( i );
		const char *text = value.value;
		int number;

		line = value.line;
		if ( !value.key.Icmp( "uv" ) ) {
			if ( !ReadInt( text, number ) || ( number = FindNumber( faceHash, faceNumbers, number ) ) == -1 || !mesh->faces[number].unwrapped ) {
				problem = "there is no unwrapped face with this number";
				break;
			}
			mapMeshFace_t &face = mesh->faces[number];
			face.st.SetNum( face.verts.Num() );
			for ( int j = 0; j < face.verts.Num() && text; j++ ) {
				text = MapFile_ParseFloats( text, face.st[j].ToFloatPtr(), 2 );
			}
			if ( !text || text[0] ) {
				problem = "it needs two texture coordinates for each corner of the face";
			}
		} else if ( !value.key.Icmp( "color" ) ) {
			if ( !ReadInt( text, number ) || ( number = FindNumber( faceHash, faceNumbers, number ) ) == -1 ) {
				problem = "there is no face with this number";
				break;
			}
			mapMeshFace_t &face = mesh->faces[number];
			face.colors.SetNum( face.verts.Num() );
			for ( int j = 0; j < face.verts.Num() && !problem; j++ ) {
				char *end;

				face.colors[j] = (dword)strtoul( text, &end, 16 );
				if ( end - text != 8 ) {
					problem = "it needs a color like ff8000ff for each corner of the face";
				}
				for ( text = end; *text == ' '; text++ ) {
				}
			}
		} else if ( !value.key.Icmp( "soft" ) ) {
			softEdge_t edge;

			for ( int j = 0; j < 2 && !problem; j++ ) {
				if ( !ReadInt( text, number ) || ( edge.verts[j] = FindNumber( vertHash, mesh->vertNumbers, number ) ) == -1 ) {
					problem = "a soft edge needs the numbers of two vertices";
				}
			}
			mesh->softEdges.Append( edge );
		}
	}

	for ( int i = 0; i < mesh->faces.Num() && !problem; i++ ) {
		if ( mesh->faces[i].unwrapped && mesh->faces[i].st.Num() == 0 ) {
			line = block.GetLine();
			problem = va( "face %d is unwrapped, but has no line uv", mesh->faces[i].number );
		}
	}
	if ( !problem && mesh->faces.Num() == 0 ) {
		line = block.GetLine();
		problem = "a mesh needs at least one face";
	}
	if ( problem ) {
		MapFile_BlockWarning( fileName, line, problem );
		delete mesh;
		return NULL;
	}

	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		if ( !idStr::Icmp( block.GetBlock( i ).GetType(), "shape" ) ) {
			block.GetBlock( i ).Write( mesh->shape );
		} else {
			MapFile_BlockWarning( fileName, block.GetBlock( i ).GetLine(), va( "a mesh can't have a block '%s'", block.GetBlock( i ).GetType() ) );
		}
	}
	mesh->Check( fileName, block.GetLine() );
	return mesh;
}

/*
================
idMapMesh::ToBlock
================
*/
void idMapMesh::ToBlock( idDeclBlock &block ) const {
	idStr text;

	block.AddValue( "id", id );
	MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
	block.AddValue( "origin", text );
	if ( axis != mat3_identity ) {
		block.AddValue( "rotation", MapFile_RotationToString( axis ) );
	}
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		block.AddValue( epairs.GetKeyVal( i )->GetKey(), epairs.GetKeyVal( i )->GetValue() );
	}
	if ( collision != MESH_COLLISION_AUTO ) {
		block.AddValue( "collision", collisionNames[ collision ] );
	}
	for ( int i = 0; i < materials.Num(); i++ ) {
		block.AddValue( "material", va( "%d %s", materialNumbers[i], materials[i].c_str() ) );
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		text = va( "%d", vertNumbers[i] );
		MapFile_AppendFloats( text, verts[i].ToFloatPtr(), 3 );
		block.AddValue( "vertex", text );
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		const mapMeshFace_t &face = faces[i];

		text = va( "%d %d", face.number, materialNumbers[ face.material ] );
		if ( face.unwrapped ) {
			text += " uv";
		} else {
			MapFile_AppendFloats( text, face.texVec[0].ToFloatPtr(), 4 );
			MapFile_AppendFloats( text, face.texVec[1].ToFloatPtr(), 4 );
		}
		for ( int j = 0; j < face.verts.Num(); j++ ) {
			text += va( " %d", vertNumbers[ face.verts[j] ] );
		}
		block.AddValue( "face", text );
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		const mapMeshFace_t &face = faces[i];

		if ( face.unwrapped ) {
			text = va( "%d", face.number );
			for ( int j = 0; j < face.st.Num(); j++ ) {
				MapFile_AppendFloats( text, face.st[j].ToFloatPtr(), 2 );
			}
			block.AddValue( "uv", text );
		}
		if ( face.colors.Num() ) {
			text = va( "%d", face.number );
			for ( int j = 0; j < face.colors.Num(); j++ ) {
				text += va( " %08x", (unsigned int)face.colors[j] );
			}
			block.AddValue( "color", text );
		}
	}
	for ( int i = 0; i < softEdges.Num(); i++ ) {
		block.AddValue( "soft", va( "%d %d", vertNumbers[ softEdges[i].verts[0] ], vertNumbers[ softEdges[i].verts[1] ] ) );
	}
	if ( shape.Length() ) {
		block.AddBlock( "shape", "" ).ParseDecl( shape, shape.Length(), "shape", 1 );
	}
}

/*
================
NextNumber

For something new. Numbers of what was deleted can be missing in between
================
*/
static int NextNumber( const idList<int> &numbers ) {
	int highest = 0;

	for ( int i = 0; i < numbers.Num(); i++ ) {
		highest = Max( highest, numbers[i] );
	}
	return highest + 1;
}

/*
================
idMapMesh::FindMaterial
================
*/
int idMapMesh::FindMaterial( const char *name ) {
	for ( int i = 0; i < materials.Num(); i++ ) {
		if ( materials[i].Icmp( name ) == 0 ) {
			return i;
		}
	}
	materialNumbers.Append( NextNumber( materialNumbers ) );
	return materials.Append( name );
}

/*
================
idMapMesh::RemoveUnusedMaterials
================
*/
void idMapMesh::RemoveUnusedMaterials( void ) {
	for ( int i = materials.Num() - 1; i >= 0; i-- ) {
		bool isUsed = false;
		for ( int j = 0; j < faces.Num() && !isUsed; j++ ) {
			isUsed = ( faces[j].material == i );
		}
		if ( isUsed ) {
			continue;
		}
		materials.RemoveIndex( i );
		materialNumbers.RemoveIndex( i );
		for ( int j = 0; j < faces.Num(); j++ ) {
			if ( faces[j].material > i ) {
				faces[j].material--;
			}
		}
	}
}

/*
================
idMapMesh::FindVertex
================
*/
int idMapMesh::FindVertex( const idVec3 &v ) {
	idVec3 snapped = v;

	for ( int i = 0; i < 3; i++ ) {
		const float rounded = idMath::Rint( v[i] );
		if ( idMath::Fabs( v[i] - rounded ) < 0.001f ) {
			snapped[i] = rounded;
		}
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		if ( verts[i].Compare( snapped, MESH_VERTEX_EPSILON ) ) {
			return i;
		}
	}
	vertNumbers.Append( NextNumber( vertNumbers ) );
	return verts.Append( snapped );
}

/*
================
idMapMesh::FindOrigin

Puts the origin into the lowest corner of a new mesh
================
*/
void idMapMesh::FindOrigin( void ) {
	idBounds bounds;

	bounds.Clear();
	for ( int i = 0; i < verts.Num(); i++ ) {
		bounds.AddPoint( verts[i] );
	}
	if ( bounds.IsCleared() ) {
		return;
	}
	for ( int i = 0; i < 3; i++ ) {
		origin[i] = idMath::Floor( bounds[0][i] );
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		verts[i] -= origin;
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		for ( int j = 0; j < 2 && !faces[i].unwrapped; j++ ) {
			idVec4 &v = faces[i].texVec[j];

			v[3] += v.ToVec3() * origin;
			v[3] -= idMath::Floor( v[3] );
		}
	}
}

typedef struct brushPoint_s {
	double					v[3];
} brushPoint_t;

/*
================
BrushSidePoints

The corners of a side, counter-clockwise from the front. idWinding starts with something as large as the
world, and what is left of it after cutting is off by more than a hundredth of a unit
================
*/
static void BrushSidePoints( const idList<idPlane> &planes, int side, idList<brushPoint_t> &points ) {
	const double SIZE = 262144.0;
	const double SIDE_EPSILON = 0.0005;
	const idVec3 &n = planes[side].Normal();
	idList<brushPoint_t> cut;
	double normal[3], u[3], v[3];
	int axis = 0;

	points.Clear();

	double length = sqrt( (double)n[0] * n[0] + (double)n[1] * n[1] + (double)n[2] * n[2] );
	if ( length == 0.0 ) {
		return;
	}
	for ( int i = 0; i < 3; i++ ) {
		normal[i] = n[i] / length;
		if ( idMath::Fabs( n[i] ) < idMath::Fabs( n[axis] ) ) {
			axis = i;
		}
	}
	const double dist = planes[side].Dist() / length;

	// two directions on the plane
	length = sqrt( 1.0 - normal[axis] * normal[axis] );
	for ( int i = 0; i < 3; i++ ) {
		u[i] = ( ( i == axis ? 1.0 : 0.0 ) - normal[i] * normal[axis] ) / length;
	}
	for ( int i = 0; i < 3; i++ ) {
		v[i] = normal[( i + 1 ) % 3] * u[( i + 2 ) % 3] - normal[( i + 2 ) % 3] * u[( i + 1 ) % 3];
	}
	for ( int i = 0; i < 4; i++ ) {
		const double x = ( i == 1 || i == 2 ) ? SIZE : -SIZE;
		const double y = ( i >= 2 ) ? SIZE : -SIZE;
		brushPoint_t &point = points.Alloc();

		for ( int j = 0; j < 3; j++ ) {
			point.v[j] = normal[j] * dist + u[j] * x + v[j] * y;
		}
	}

	for ( int i = 0; i < planes.Num() && points.Num(); i++ ) {
		if ( i == side ) {
			continue;
		}
		if ( planes[i].Compare( planes[side], 0.00001f, 0.01f ) ) {
			// the same side twice, only the first one counts
			if ( i < side ) {
				points.Clear();
			}
			continue;
		}
		cut.SetNum( 0, false );
		for ( int j = 0; j < points.Num(); j++ ) {
			const brushPoint_t &a = points[j];
			const brushPoint_t &b = points[( j + 1 ) % points.Num()];
			double distA = -planes[i].Dist();
			double distB = -planes[i].Dist();

			for ( int k = 0; k < 3; k++ ) {
				distA += planes[i][k] * a.v[k];
				distB += planes[i][k] * b.v[k];
			}
			if ( distA <= SIDE_EPSILON ) {
				cut.Append( a );
			}
			if ( ( distA < -SIDE_EPSILON && distB > SIDE_EPSILON ) || ( distA > SIDE_EPSILON && distB < -SIDE_EPSILON ) ) {
				brushPoint_t &point = cut.Alloc();
				for ( int k = 0; k < 3; k++ ) {
					point.v[k] = a.v[k] + ( b.v[k] - a.v[k] ) * ( distA / ( distA - distB ) );
				}
			}
		}
		points = cut;
	}
}

/*
================
idMapMesh::FromBrush
================
*/
idMapMesh *idMapMesh::FromBrush( const idMapBrush &brush ) {
	idMapMesh *mesh = new idMapMesh();
	idList<idPlane> planes;
	idList<brushPoint_t> points;

	mesh->id = brush.id;
	mesh->epairs = brush.epairs;

	for ( int i = 0; i < brush.GetNumSides(); i++ ) {
		idPlane plane = brush.GetSide( i )->GetPlane();
		plane.FixDegeneracies( 0.01f );
		planes.Append( plane );
	}
	for ( int i = 0; i < planes.Num(); i++ ) {
		BrushSidePoints( planes, i, points );

		mapMeshFace_t face;
		face.number = mesh->faces.Num() + 1;
		face.unwrapped = false;
		brush.GetSide( i )->GetTextureVectors( face.texVec );

		for ( int j = 0; j < points.Num(); j++ ) {
			const int vert = mesh->FindVertex( idVec3( (float)points[j].v[0], (float)points[j].v[1], (float)points[j].v[2] ) );
			if ( face.verts.FindIndex( vert ) == -1 ) {
				face.verts.Append( vert );
			}
		}

		if ( face.verts.Num() >= 3 ) {
			face.material = mesh->FindMaterial( brush.GetSide( i )->GetMaterial() );
			mesh->faces.Append( face );
		}
	}
	mesh->FindOrigin();
	return mesh;
}

/*
================
idMapMesh::FromPatch
================
*/
idMapMesh *idMapMesh::FromPatch( const idMapPatch &patch ) {
	idMapMesh *mesh = new idMapMesh();
	idSurface_Patch surface( patch );
	idList<meshEdge_t> edges;
	idHashIndex edgeHash;

	mesh->id = patch.id;
	mesh->epairs = patch.epairs;
	mesh->FindMaterial( patch.GetMaterial() );

	if ( patch.GetExplicitlySubdivided() ) {
		surface.SubdivideExplicit( patch.GetHorzSubdivisions(), patch.GetVertSubdivisions(), true );
	} else {
		surface.Subdivide( DEFAULT_CURVE_MAX_ERROR, DEFAULT_CURVE_MAX_ERROR, DEFAULT_CURVE_MAX_LENGTH, true );
	}

	const int width = surface.GetWidth();
	for ( int j = 0; j < surface.GetHeight() - 1; j++ ) {
		for ( int i = 0; i < width - 1; i++ ) {
			const int corners[4] = { j * width + i, j * width + i + 1, ( j + 1 ) * width + i + 1, ( j + 1 ) * width + i };
			mapMeshFace_t quad;

			quad.number = 0;
			quad.material = 0;
			quad.unwrapped = true;
			quad.texVec[0].Zero();
			quad.texVec[1].Zero();
			for ( int k = 0; k < 4; k++ ) {
				const int vert = mesh->FindVertex( surface[ corners[k] ].xyz );
				if ( quad.verts.FindIndex( vert ) == -1 ) {
					quad.verts.Append( vert );
					quad.st.Append( surface[ corners[k] ].st );
				}
			}
			if ( quad.verts.Num() < 3 ) {
				continue;
			}

			bool flat = true;
			if ( quad.verts.Num() == 4 ) {
				const idVec3 &v = mesh->verts[ quad.verts[0] ];
				idVec3 normal = ( mesh->verts[ quad.verts[1] ] - v ).Cross( mesh->verts[ quad.verts[2] ] - v );
				normal.Normalize();
				flat = ( idMath::Fabs( normal * ( mesh->verts[ quad.verts[3] ] - v ) ) < MESH_PLANE_EPSILON );
			}
			if ( flat ) {
				quad.number = mesh->faces.Num() + 1;
				mesh->faces.Append( quad );
				continue;
			}
			for ( int k = 0; k < 2; k++ ) {
				mapMeshFace_t triangle = quad;

				triangle.number = mesh->faces.Num() + 1;
				triangle.verts.RemoveIndex( k ? 1 : 3 );
				triangle.st.RemoveIndex( k ? 1 : 3 );
				mesh->faces.Append( triangle );
			}
		}
	}

	// a patch is smooth everywhere
	for ( int i = 0; i < mesh->faces.Num(); i++ ) {
		AddFaceEdges( edges, edgeHash, mesh->faces[i], 0 );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].forward + edges[i].backward == 2 ) {
			softEdge_t &edge = mesh->softEdges.Alloc();
			edge.verts[0] = edges[i].verts[0];
			edge.verts[1] = edges[i].verts[1];
		}
	}
	mesh->FindOrigin();
	return mesh;
}

/*
================
idMapMesh::Rotate
================
*/
void idMapMesh::Rotate( const idMat3 &rotation ) {
	if ( rotation == mat3_identity ) {
		return;
	}
	origin *= rotation;
	axis *= rotation;
	cornerNormals.Clear();
}

/*
================
idMapMesh::GetFaceNormal

The length is twice the area of the face
================
*/
idVec3 idMapMesh::GetFaceNormal( int faceNum ) const {
	const mapMeshFace_t &face = faces[ faceNum ];
	double normal[3] = { 0.0, 0.0, 0.0 };

	const idVec3 &first = verts[ face.verts[0] ];
	for ( int i = 1; i < face.verts.Num() - 1; i++ ) {
		const idVec3 &v1 = verts[ face.verts[i] ];
		const idVec3 &v2 = verts[ face.verts[i + 1] ];
		double a[3], b[3];

		for ( int j = 0; j < 3; j++ ) {
			a[j] = (double)v1[j] - first[j];
			b[j] = (double)v2[j] - first[j];
		}
		normal[0] += a[1] * b[2] - a[2] * b[1];
		normal[1] += a[2] * b[0] - a[0] * b[2];
		normal[2] += a[0] * b[1] - a[1] * b[0];
	}
	return idVec3( (float)normal[0], (float)normal[1], (float)normal[2] ) * axis;
}

/*
================
NormalizeExact

idVec3::Normalize() uses an approximation that isn't the same everywhere
================
*/
static bool NormalizeExact( idVec3 &v ) {
	const double length = sqrt( (double)v.x * v.x + (double)v.y * v.y + (double)v.z * v.z );

	if ( length < MESH_AREA_EPSILON ) {
		return false;
	}
	v.Set( (float)( v.x / length ), (float)( v.y / length ), (float)( v.z / length ) );
	return true;
}

/*
================
idMapMesh::GetFacePlane
================
*/
bool idMapMesh::GetFacePlane( int faceNum, idPlane &plane ) const {
	const mapMeshFace_t &face = faces[ faceNum ];
	idVec3 normal = GetFaceNormal( faceNum );
	double dist = 0.0;

	if ( !NormalizeExact( normal ) ) {
		return false;
	}
	for ( int i = 0; i < face.verts.Num(); i++ ) {
		const idVec3 v = GetVertex( face.verts[i] );
		dist += (double)normal.x * v.x + (double)normal.y * v.y + (double)normal.z * v.z;
	}
	plane.SetNormal( normal );
	plane.SetDist( (float)( dist / face.verts.Num() ) );
	return true;
}

/*
================
Flatten

Turns a face into 2D, where it stays counter-clockwise
================
*/
static void Flatten( const idList<idVec3> &verts, const mapMeshFace_t &face, const idVec3 &normal, idList<idVec2> &points ) {
	const float x = idMath::Fabs( normal.x );
	const float y = idMath::Fabs( normal.y );
	const float z = idMath::Fabs( normal.z );
	int u, v, w;

	if ( z >= x && z >= y ) {
		u = 0, v = 1, w = 2;
	} else if ( x >= y ) {
		u = 1, v = 2, w = 0;
	} else {
		u = 2, v = 0, w = 1;
	}
	if ( normal[w] < 0.0f ) {
		idSwap( u, v );
	}
	points.SetNum( face.verts.Num() );
	for ( int i = 0; i < face.verts.Num(); i++ ) {
		points[i].Set( verts[ face.verts[i] ][u], verts[ face.verts[i] ][v] );
	}
}

/*
================
Cross2D

Positive if c is to the left of the line from a to b
================
*/
static double Cross2D( const idVec2 &a, const idVec2 &b, const idVec2 &c ) {
	return ( (double)b.x - a.x ) * ( (double)c.y - a.y ) - ( (double)b.y - a.y ) * ( (double)c.x - a.x );
}

/*
================
idMapMesh::IsFaceConvex

Also false if it isn't flat
================
*/
bool idMapMesh::IsFaceConvex( int faceNum ) const {
	const mapMeshFace_t &face = faces[ faceNum ];
	const int num = face.verts.Num();
	idList<idVec2> points;
	idPlane plane;
	int numTurns = 0;

	if ( !GetFacePlane( faceNum, plane ) ) {
		return false;
	}
	for ( int i = 0; i < num; i++ ) {
		if ( idMath::Fabs( plane.Distance( GetVertex( face.verts[i] ) ) ) > 0.1f ) {
			return false;
		}
	}
	if ( num == 3 ) {
		return true;
	}
	Flatten( verts, face, GetFaceNormal( faceNum ) * axis.Transpose(), points );
	for ( int i = 0; i < num; i++ ) {
		const idVec2 &a = points[i];
		const idVec2 &b = points[( i + 1 ) % num];

		if ( Cross2D( a, b, points[( i + 2 ) % num] ) < -MESH_AREA_EPSILON ) {
			return false;
		}
		// something like a star goes around more than once
		numTurns += ( ( b.x - a.x ) > 0.0f ) != ( ( points[( i + 2 ) % num].x - b.x ) > 0.0f );
	}
	return numTurns <= 2;
}

/*
================
idMapMesh::TriangulateFace

Cuts off one corner after the other. It always takes the one with the shortest cut, which avoids long and thin
triangles
================
*/
void idMapMesh::TriangulateFace( int faceNum, idList<int> &corners ) const {
	const mapMeshFace_t &face = faces[ faceNum ];
	idList<idVec2> points;
	idList<int> left;

	Flatten( verts, face, GetFaceNormal( faceNum ) * axis.Transpose(), points );
	for ( int i = 0; i < points.Num(); i++ ) {
		left.Append( i );
	}

	while( left.Num() >= 3 ) {
		const int num = left.Num();
		int best = -1;

		// first those that no other corner touches, then those that have none inside
		for ( int pass = 0; pass < 2 && best == -1; pass++ ) {
			double bestLength = 0.0;

			for ( int i = 0; i < num; i++ ) {
				const idVec2 &a = points[ left[( i + num - 1 ) % num] ];
				const idVec2 &b = points[ left[i] ];
				const idVec2 &c = points[ left[( i + 1 ) % num] ];
				const double epsilon = pass ? MESH_AREA_EPSILON : -MESH_AREA_EPSILON;
				bool blocked = false;

				if ( Cross2D( a, b, c ) <= MESH_AREA_EPSILON ) {
					continue;
				}
				for ( int j = 0; j < num && !blocked; j++ ) {
					const idVec2 &p = points[ left[j] ];

					// corners can be in the same place where a cut leads to an opening
					if ( p == a || p == b || p == c ) {
						continue;
					}
					blocked = ( Cross2D( a, b, p ) > epsilon && Cross2D( b, c, p ) > epsilon && Cross2D( c, a, p ) > epsilon );
				}
				if ( blocked ) {
					continue;
				}
				const double x = (double)c.x - a.x;
				const double y = (double)c.y - a.y;
				const double length = x * x + y * y;
				if ( best == -1 || length < bestLength ) {
					best = i;
					bestLength = length;
				}
			}
		}
		if ( best == -1 ) {
			// what is left has no area, or crosses itself
			break;
		}
		corners.Append( left[( best + num - 1 ) % num] );
		corners.Append( left[best] );
		corners.Append( left[( best + 1 ) % num] );
		left.RemoveIndex( best );
	}
}

/*
================
idMapMesh::AlignFace

Puts the texture onto a face along the two axes of the world that fit best, so that it goes on in the faces next to it
================
*/
void idMapMesh::AlignFace( mapMeshFace_t &face ) const {
	const idVec3 normal = GetFaceNormal( &face - faces.Ptr() );
	const float x = idMath::Fabs( normal.x );
	const float y = idMath::Fabs( normal.y );
	const float z = idMath::Fabs( normal.z );
	const bool isFloor = ( z >= x && z >= y );

	face.unwrapped = false;
	face.texVec[0].Zero();
	face.texVec[1].Zero();
	face.texVec[0][ ( isFloor || y >= x ) ? 0 : 1 ] = MESH_TEXTURE_SCALE;
	face.texVec[1][ isFloor ? 1 : 2 ] = -MESH_TEXTURE_SCALE;
	for ( int i = 0; i < 2; i++ ) {
		const float offset = face.texVec[i].ToVec3() * origin;
		face.texVec[i].ToVec3() *= axis.Transpose();
		face.texVec[i][3] = offset - idMath::Floor( offset );
	}
}

/*
================
idMapMesh::AddFace
================
*/
void idMapMesh::AddFace( const idVec3 *points, int numPoints, const char *material ) {
	idList<int> faceVerts;

	for ( int i = 0; i < numPoints; i++ ) {
		const int vert = FindVertex( points[i] );
		if ( !faceVerts.Num() || ( faceVerts[ faceVerts.Num() - 1 ] != vert && ( i < numPoints - 1 || faceVerts[0] != vert ) ) ) {
			faceVerts.Append( vert );
		}
	}
	const int numAdded = AddFace( faceVerts, 0 );
	for ( int i = 0; i < numAdded; i++ ) {
		faces[ faces.Num() - 1 - i ].material = FindMaterial( material );
	}
}

/*
================
idMapMesh::AddFace
================
*/
int idMapMesh::AddFace( const idList<int> &faceVerts, int material ) {
	const int	index = faces.Num();
	int			number = 0;
	idPlane		plane;

	if ( faceVerts.Num() < 3 ) {
		return 0;
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		number = Max( number, faces[i].number );
	}
	ClearNormals();
	mapMeshFace_t &face = faces.Alloc();
	face.number = number + 1;
	face.material = material;
	face.unwrapped = false;
	face.verts = faceVerts;
	face.st.Clear();
	face.colors.Clear();
	if ( !GetFacePlane( index, plane ) ) {
		faces.SetNum( index, false );
		return 0;
	}

	bool flat = true;
	for ( int i = 0; i < face.verts.Num(); i++ ) {
		flat = flat && ( idMath::Fabs( plane.Distance( GetVertex( face.verts[i] ) ) ) < MESH_PLANE_EPSILON );
	}
	if ( flat ) {
		AlignFace( face );
		return 1;
	}

	idList<int> corners;
	TriangulateFace( index, corners );
	const mapMeshFace_t whole = face;
	faces.SetNum( index, false );
	for ( int i = 0; i + 2 < corners.Num(); i += 3 ) {
		mapMeshFace_t &triangle = faces.Alloc();
		triangle = whole;
		triangle.number = number + 1 + i / 3;
		triangle.verts.SetNum( 3 );
		for ( int j = 0; j < 3; j++ ) {
			triangle.verts[j] = whole.verts[ corners[i + j] ];
		}
		AlignFace( triangle );
	}
	return faces.Num() - index;
}

/*
================
idMapMesh::AddVertex
================
*/
int idMapMesh::AddVertex( const idVec3 &v ) {
	vertNumbers.Append( NextNumber( vertNumbers ) );
	return verts.Append( v );
}

/*
================
idMapMesh::CopyFace
================
*/
int idMapMesh::CopyFace( int faceNum ) {
	mapMeshFace_t copy = faces[ faceNum ];

	copy.number = 0;
	for ( int i = 0; i < faces.Num(); i++ ) {
		copy.number = Max( copy.number, faces[i].number );
	}
	copy.number++;
	ClearNormals();
	return faces.Append( copy );
}

/*
================
idMapMesh::EditFace
================
*/
mapMeshFace_t &idMapMesh::EditFace( int faceNum ) {
	ClearNormals();
	return faces[ faceNum ];
}

/*
================
idMapMesh::IsEdgeSoft
================
*/
bool idMapMesh::IsEdgeSoft( int v1, int v2 ) const {
	for ( int i = 0; i < softEdges.Num(); i++ ) {
		if ( ( softEdges[i].verts[0] == v1 && softEdges[i].verts[1] == v2 ) || ( softEdges[i].verts[0] == v2 && softEdges[i].verts[1] == v1 ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idMapMesh::SetEdgeSoft
================
*/
void idMapMesh::SetEdgeSoft( int v1, int v2, bool soft ) {
	ClearNormals();
	for ( int i = softEdges.Num() - 1; i >= 0; i-- ) {
		if ( ( softEdges[i].verts[0] == v1 && softEdges[i].verts[1] == v2 ) || ( softEdges[i].verts[0] == v2 && softEdges[i].verts[1] == v1 ) ) {
			softEdges.RemoveIndex( i );
		}
	}
	if ( soft ) {
		softEdge_t &edge = softEdges.Alloc();
		edge.verts[0] = Min( v1, v2 );
		edge.verts[1] = Max( v1, v2 );
	}
}

/*
================
idMapMesh::Clean
================
*/
void idMapMesh::Clean( void ) {
	idList<meshEdge_t>	edges;
	idHashIndex			edgeHash;
	idList<int>			newIndices;
	int					num = 0;

	ClearNormals();
	const auto removeCorner = []( mapMeshFace_t &face, int corner ) {
		face.verts.RemoveIndex( corner );
		if ( face.st.Num() ) {
			face.st.RemoveIndex( corner );
		}
		if ( face.colors.Num() ) {
			face.colors.RemoveIndex( corner );
		}
	};
	for ( int i = faces.Num() - 1; i >= 0; i-- ) {
		mapMeshFace_t &face = faces[i];

		for ( int j = 0; j < face.verts.Num() && face.verts.Num() >= 3; j++ ) {
			const int count = face.verts.Num();
			const int next = ( j + 1 ) % count;

			if ( face.verts[j] == face.verts[ next ] ) {
				removeCorner( face, j );
				j = -1;
			} else if ( face.verts[ ( j + count - 1 ) % count ] == face.verts[ next ] ) {
				// it goes to this corner and back again
				removeCorner( face, Max( j, next ) );
				removeCorner( face, Min( j, next ) );
				j = -1;
			}
		}
		if ( face.verts.Num() < 3 ) {
			faces.RemoveIndex( i );
		}
	}

	newIndices.SetNum( verts.Num() );
	for ( int i = 0; i < verts.Num(); i++ ) {
		newIndices[i] = -1;
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		for ( int j = 0; j < faces[i].verts.Num(); j++ ) {
			newIndices[ faces[i].verts[j] ] = 0;
		}
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		if ( newIndices[i] != -1 ) {
			verts[ num ] = verts[i];
			vertNumbers[ num ] = vertNumbers[i];
			newIndices[i] = num++;
		}
	}
	verts.SetNum( num, false );
	vertNumbers.SetNum( num, false );
	for ( int i = 0; i < faces.Num(); i++ ) {
		for ( int j = 0; j < faces[i].verts.Num(); j++ ) {
			faces[i].verts[j] = newIndices[ faces[i].verts[j] ];
		}
		AddFaceEdges( edges, edgeHash, faces[i], 0 );
	}
	for ( int i = softEdges.Num() - 1; i >= 0; i-- ) {
		softEdge_t &	edge = softEdges[i];
		const int		v1 = newIndices[ edge.verts[0] ];
		const int		v2 = newIndices[ edge.verts[1] ];
		bool			found = false;

		if ( v1 != -1 && v2 != -1 && v1 != v2 ) {
			const meshEdge_t &faceEdge = FindEdge( edges, edgeHash, v1, v2 );
			found = ( faceEdge.forward + faceEdge.backward > 0 );
		}
		if ( !found ) {
			softEdges.RemoveIndex( i );
			continue;
		}
		edge.verts[0] = Min( v1, v2 );
		edge.verts[1] = Max( v1, v2 );
	}
}

/*
================
idMapMesh::SmoothEdges
================
*/
void idMapMesh::SmoothEdges( float angle ) {
	const float			minCos = idMath::Cos( DEG2RAD( angle ) ) + 0.0001f;
	idList<meshEdge_t>	edges;
	idHashIndex			edgeHash;
	idList<int>			cornerFaces;
	idList<idVec3>		normals;

	softEdges.Clear();
	cornerNormals.Clear();
	firstCorners.Clear();
	for ( int i = 0; i < faces.Num(); i++ ) {
		idPlane plane;

		plane.Zero();
		GetFacePlane( i, plane );
		normals.Append( plane.Normal() );
		AddFaceEdges( edges, edgeHash, faces[i], cornerFaces.Num() );
		for ( int j = 0; j < faces[i].verts.Num(); j++ ) {
			cornerFaces.Append( i );
		}
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		const meshEdge_t &edge = edges[i];

		if ( edge.forward == 1 && edge.backward == 1 && normals[ cornerFaces[ edge.corners[0] ] ] * normals[ cornerFaces[ edge.corners[2] ] ] > minCos ) {
			softEdge_t &softEdge = softEdges.Alloc();
			softEdge.verts[0] = edge.verts[0];
			softEdge.verts[1] = edge.verts[1];
		}
	}
}

/*
================
idMapMesh::FlipFaces

The first corner stays the first one, because the triangles of a face that isn't flat can depend on it
================
*/
void idMapMesh::FlipFaces( void ) {
	cornerNormals.Clear();
	firstCorners.Clear();
	for ( int i = 0; i < faces.Num(); i++ ) {
		mapMeshFace_t &face = faces[i];

		for ( int j = 1, k = face.verts.Num() - 1; j < k; j++, k-- ) {
			idSwap( face.verts[j], face.verts[k] );
			if ( face.st.Num() ) {
				idSwap( face.st[j], face.st[k] );
			}
			if ( face.colors.Num() ) {
				idSwap( face.colors[j], face.colors[k] );
			}
		}
	}
}

/*
================
FindGroup
================
*/
static int FindGroup( idList<int> &groups, int corner ) {
	while( groups[corner] != corner ) {
		groups[corner] = groups[ groups[corner] ];
		corner = groups[corner];
	}
	return corner;
}

/*
================
idMapMesh::CalculateNormals

Corners of faces that are connected by a soft edge get the same normal. Larger faces count more.
================
*/
void idMapMesh::CalculateNormals( void ) const {
	idList<meshEdge_t> edges;
	idHashIndex edgeHash;
	idList<int> groups;
	idList<idVec3> sums;
	int numCorners = 0;

	firstCorners.SetNum( faces.Num() );
	for ( int i = 0; i < faces.Num(); i++ ) {
		firstCorners[i] = numCorners;
		if ( softEdges.Num() ) {
			AddFaceEdges( edges, edgeHash, faces[i], numCorners );
		}
		numCorners += faces[i].verts.Num();
	}

	groups.SetNum( numCorners );
	sums.SetNum( numCorners );
	for ( int i = 0; i < numCorners; i++ ) {
		groups[i] = i;
		sums[i].Zero();
	}
	for ( int i = 0; i < softEdges.Num(); i++ ) {
		const meshEdge_t &edge = FindEdge( edges, edgeHash, softEdges[i].verts[0], softEdges[i].verts[1] );

		if ( edge.forward + edge.backward >= 2 ) {
			for ( int j = 0; j < 2; j++ ) {
				groups[ FindGroup( groups, edge.corners[j] ) ] = FindGroup( groups, edge.corners[j + 2] );
			}
		}
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		const idVec3 normal = GetFaceNormal( i );
		for ( int j = 0; j < faces[i].verts.Num(); j++ ) {
			sums[ FindGroup( groups, firstCorners[i] + j ) ] += normal;
		}
	}
	cornerNormals.SetNum( numCorners );
	for ( int i = 0; i < numCorners; i++ ) {
		cornerNormals[i] = sums[ FindGroup( groups, i ) ];
		if ( !NormalizeExact( cornerNormals[i] ) ) {
			cornerNormals[i].Set( 0.0f, 0.0f, 1.0f );
		}
	}
}

/*
================
idMapMesh::GetFaceVerts
================
*/
void idMapMesh::GetFaceVerts( int faceNum, idList<idDrawVert> &drawVerts ) const {
	const mapMeshFace_t &face = faces[ faceNum ];

	if ( cornerNormals.Num() == 0 ) {
		CalculateNormals();
	}
	drawVerts.SetNum( face.verts.Num() );
	for ( int i = 0; i < face.verts.Num(); i++ ) {
		const idVec3 &v = verts[ face.verts[i] ];
		idDrawVert &drawVert = drawVerts[i];

		drawVert.Clear();
		drawVert.xyz = GetVertex( face.verts[i] );
		drawVert.normal = cornerNormals[ firstCorners[faceNum] + i ];
		if ( face.unwrapped ) {
			drawVert.st = face.st[i];
		} else {
			drawVert.st[0] = v * face.texVec[0].ToVec3() + face.texVec[0][3];
			drawVert.st[1] = v * face.texVec[1].ToVec3() + face.texVec[1][3];
		}
		if ( face.colors.Num() ) {
			for ( int j = 0; j < 4; j++ ) {
				drawVert.color[j] = (byte)( face.colors[i] >> ( 24 - j * 8 ) );
			}
		}
	}
}

/*
================
idMapMesh::IsSolid
================
*/
bool idMapMesh::IsSolid( idList<idPlane> &planes ) const {
	idList<meshEdge_t> edges;
	idHashIndex edgeHash;

	planes.Clear();
	if ( faces.Num() < 4 || verts.Num() > MAX_MESH_HULL_VERTS ) {
		return false;
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		idPlane plane;

		AddFaceEdges( edges, edgeHash, faces[i], 0 );
		if ( !GetFacePlane( i, plane ) ) {
			continue;
		}
		for ( int j = 0; j < verts.Num(); j++ ) {
			if ( plane.Distance( GetVertex( j ) ) > MESH_PLANE_EPSILON ) {
				planes.Clear();
				return false;
			}
		}
		AddPlane( planes, plane );
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].forward != 1 || edges[i].backward != 1 ) {
			planes.Clear();
			return false;
		}
	}
	return planes.Num() >= 4;
}

typedef struct hullFace_s {
	int						verts[3];
	double					normal[3];
	double					dist;
} hullFace_t;

/*
================
HullDistance
================
*/
static double HullDistance( const hullFace_t &face, const idVec3 &v ) {
	return face.normal[0] * v.x + face.normal[1] * v.y + face.normal[2] * v.z - face.dist;
}

/*
================
AddHullFace
================
*/
static bool AddHullFace( idList<hullFace_t> &hull, const idList<idVec3> &points, int a, int b, int c ) {
	hullFace_t face;
	double e1[3], e2[3];

	face.verts[0] = a;
	face.verts[1] = b;
	face.verts[2] = c;
	for ( int i = 0; i < 3; i++ ) {
		e1[i] = (double)points[b][i] - points[a][i];
		e2[i] = (double)points[c][i] - points[a][i];
	}
	for ( int i = 0; i < 3; i++ ) {
		const int j = ( i + 1 ) % 3;
		const int k = ( i + 2 ) % 3;
		face.normal[i] = e1[j] * e2[k] - e1[k] * e2[j];
	}
	const double length = sqrt( face.normal[0] * face.normal[0] + face.normal[1] * face.normal[1] + face.normal[2] * face.normal[2] );
	if ( length < MESH_AREA_EPSILON ) {
		return false;
	}
	for ( int i = 0; i < 3; i++ ) {
		face.normal[i] /= length;
	}
	face.dist = 0.0;
	face.dist = HullDistance( face, points[a] );
	hull.Append( face );
	return true;
}

/*
================
idMapMesh::GetHull

Starts with four corners, and adds the others one by one if they are outside
================
*/
bool idMapMesh::GetHull( idList<idPlane> &planes ) const {
	idList<idVec3> points;
	idList<hullFace_t> hull;
	int first[4] = { 0, -1, -1, -1 };

	planes.Clear();
	if ( verts.Num() < 4 || verts.Num() > MAX_MESH_HULL_VERTS ) {
		return false;
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		points.Append( GetVertex( i ) );
	}

	// each of the four is as far as possible from the ones before
	for ( int n = 1; n < 4; n++ ) {
		double farthest = 0.01;

		for ( int i = 0; i < points.Num(); i++ ) {
			const idVec3 delta = points[i] - points[ first[0] ];
			double distance;

			if ( n == 1 ) {
				distance = delta.Length();
			} else if ( n == 2 ) {
				idVec3 dir = points[ first[1] ] - points[ first[0] ];
				NormalizeExact( dir );
				distance = delta.Cross( dir ).Length();
			} else {
				idVec3 normal = ( points[ first[1] ] - points[ first[0] ] ).Cross( points[ first[2] ] - points[ first[0] ] );
				NormalizeExact( normal );
				distance = idMath::Fabs( delta * normal );
			}
			if ( distance > farthest ) {
				farthest = distance;
				first[n] = i;
			}
		}
		if ( first[n] == -1 ) {
			return false;
		}
	}
	if ( ( points[ first[1] ] - points[ first[0] ] ).Cross( points[ first[2] ] - points[ first[0] ] ) * ( points[ first[3] ] - points[ first[0] ] ) > 0.0f ) {
		idSwap( first[1], first[2] );
	}
	AddHullFace( hull, points, first[0], first[1], first[2] );
	AddHullFace( hull, points, first[0], first[3], first[1] );
	AddHullFace( hull, points, first[1], first[3], first[2] );
	AddHullFace( hull, points, first[2], first[3], first[0] );

	for ( int i = 0; i < points.Num(); i++ ) {
		idList<int> outline;		// pairs of corners

		for ( int j = 0; j < hull.Num(); j++ ) {
			if ( HullDistance( hull[j], points[i] ) <= 0.001 ) {
				continue;
			}
			for ( int k = 0; k < 3; k++ ) {
				const int a = hull[j].verts[k];
				const int b = hull[j].verts[( k + 1 ) % 3];
				bool inside = false;

				// edges between two removed faces disappear
				for ( int m = 0; m < outline.Num(); m += 2 ) {
					if ( outline[m] == b && outline[m + 1] == a ) {
						outline.RemoveIndex( m + 1 );
						outline.RemoveIndex( m );
						inside = true;
						break;
					}
				}
				if ( !inside ) {
					outline.Append( a );
					outline.Append( b );
				}
			}
			hull.RemoveIndex( j-- );
		}
		for ( int j = 0; j < outline.Num(); j += 2 ) {
			AddHullFace( hull, points, outline[j], outline[j + 1], i );
		}
	}
	for ( int i = 0; i < hull.Num(); i++ ) {
		idPlane plane;

		plane.SetNormal( idVec3( (float)hull[i].normal[0], (float)hull[i].normal[1], (float)hull[i].normal[2] ) );
		plane.SetDist( (float)hull[i].dist );
		AddPlane( planes, plane );
	}
	return planes.Num() >= 4;
}

/*
================
idMapMesh::GetSolid
================
*/
idMapBrush *idMapMesh::GetSolid( void ) const {
	idList<idPlane> planes;

	if ( collision == MESH_COLLISION_HULL ) {
		if ( !GetHull( planes ) ) {
			return NULL;
		}
	} else if ( collision != MESH_COLLISION_AUTO || !IsSolid( planes ) ) {
		return NULL;
	}

	idMapBrush *brush = new idMapBrush();
	for ( int i = 0; i < planes.Num(); i++ ) {
		idMapBrushSide *side = new idMapBrushSide();
		int material = faces[0].material;

		for ( int j = 0; j < faces.Num(); j++ ) {
			idPlane plane;

			if ( GetFacePlane( j, plane ) && plane.Compare( planes[i], 0.0001f, MESH_PLANE_EPSILON ) ) {
				material = faces[j].material;
				break;
			}
		}
		side->SetPlane( planes[i] );
		side->SetMaterial( materials[ material ] );
		brush->AddSide( side );
	}
	return brush;
}

/*
================
idMapMesh::Check
================
*/
void idMapMesh::Check( const char *fileName, int line ) const {
	idList<meshEdge_t> edges;
	idHashIndex edgeHash;

	for ( int i = 0; i < faces.Num(); i++ ) {
		idPlane plane;

		AddFaceEdges( edges, edgeHash, faces[i], 0 );
		if ( !GetFacePlane( i, plane ) ) {
			MapFile_BlockWarning( fileName, line, va( "face %d of the mesh has no area", faces[i].number ) );
		}
	}
	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].forward + edges[i].backward > 2 ) {
			MapFile_BlockWarning( fileName, line, va( "more than two faces of the mesh share the edge between the vertices %d and %d",
									vertNumbers[ edges[i].verts[0] ], vertNumbers[ edges[i].verts[1] ] ) );
		}
	}
}

/*
================
idMapMesh::GetGeometryCRC
================
*/
unsigned int idMapMesh::GetGeometryCRC( void ) const {
	unsigned int crc;

	CRC32_InitChecksum( crc );
	CRC32_UpdateChecksum( crc, &collision, sizeof( collision ) );
	for ( int i = 0; i < verts.Num(); i++ ) {
		CRC32_UpdateChecksum( crc, GetVertex( i ).ToFloatPtr(), sizeof( idVec3 ) );
	}
	for ( int i = 0; i < faces.Num(); i++ ) {
		const idStr &material = materials[ faces[i].material ];

		CRC32_UpdateChecksum( crc, faces[i].verts.Ptr(), faces[i].verts.Num() * sizeof( int ) );
		CRC32_UpdateChecksum( crc, material.c_str(), material.Length() + 1 );
	}
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
================
idMapMesh::GetDrawCRC
================
*/
unsigned int idMapMesh::GetDrawCRC( void ) const {
	const unsigned int geometry = GetGeometryCRC();
	unsigned int crc;

	CRC32_InitChecksum( crc );
	CRC32_UpdateChecksum( crc, &geometry, sizeof( geometry ) );
	for ( int i = 0; i < faces.Num(); i++ ) {
		const mapMeshFace_t &face = faces[i];

		CRC32_UpdateChecksum( crc, face.texVec[0].ToFloatPtr(), sizeof( idVec4 ) );
		CRC32_UpdateChecksum( crc, face.texVec[1].ToFloatPtr(), sizeof( idVec4 ) );
		if ( face.st.Num() ) {
			CRC32_UpdateChecksum( crc, face.st.Ptr(), face.st.Num() * sizeof( idVec2 ) );
		}
		if ( face.colors.Num() ) {
			CRC32_UpdateChecksum( crc, face.colors.Ptr(), face.colors.Num() * sizeof( dword ) );
		}
	}
	if ( softEdges.Num() ) {
		CRC32_UpdateChecksum( crc, softEdges.Ptr(), softEdges.Num() * sizeof( softEdge_t ) );
	}
	CRC32_FinishChecksum( crc );

	return crc;
}
