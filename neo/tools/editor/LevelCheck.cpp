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

#include "tools/editor/LevelEngine_local.h"

/*
===============================================================================

	The engine's side of an open level: finding problems in it.

	A prefab is only checked in one of its copies. What is wrong is kept as the
	numbers that corners and faces have in the file, so it's still found after other
	parts of the mesh have changed.

===============================================================================
*/

static const float	SAME_PLACE		= 0.01f;	// the picture has no gap at this distance
static const float	NEARLY_MEETS	= 0.25f;	// closer than the finest grid, so it can't be on purpose
static const float	TWISTED			= 0.05f;	// how far a corner is from the plane of its face

typedef struct checkEdge_s {
	int						verts[2];			// in the direction of the first face
	int						numFaces;
	bool					sameWay;			// two faces have it in the same direction, so one of them is turned around
} checkEdge_t;

// an edge that belongs to only one face, in the world
typedef struct openEdge_s {
	int						item;
	int						verts[2];
	idVec3					points[2];
} openEdge_t;

/*
================
FindMeshEdges
================
*/
static void FindMeshEdges( const idMapMesh &mesh, idList<checkEdge_t> &edges ) {
	idHashIndex hash;

	edges.SetNum( 0, false );
	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const idList<int> &verts = mesh.GetFace( i ).verts;

		for ( int j = 0; j < verts.Num(); j++ ) {
			const int	v1 = verts[j];
			const int	v2 = verts[ ( j + 1 ) % verts.Num() ];
			const int	key = Min( v1, v2 ) * 1031 + Max( v1, v2 );
			int			index;

			for ( index = hash.First( key ); index != -1; index = hash.Next( index ) ) {
				if ( Min( edges[ index ].verts[0], edges[ index ].verts[1] ) == Min( v1, v2 ) && Max( edges[ index ].verts[0], edges[ index ].verts[1] ) == Max( v1, v2 ) ) {
					break;
				}
			}
			if ( index == -1 ) {
				checkEdge_t edge;
				edge.verts[0] = v1;
				edge.verts[1] = v2;
				edge.numFaces = 0;
				edge.sameWay = false;
				index = edges.Append( edge );
				hash.Add( key, index );
			} else if ( edges[ index ].numFaces == 1 ) {
				edges[ index ].sameWay = ( edges[ index ].verts[0] == v1 );
			}
			edges[ index ].numFaces++;
		}
	}
}

/*
================
idEngineLevelLocal::AddProblem

The parts are indices, two for each edge. Without any it's about the whole object
================
*/
void idEngineLevelLocal::AddProblem( levelProblemKind_t kind, const levelItem_t *item, selectMode_t parts, const idList<int> &list, const char *text ) {
	levelFoundProblem_t &problem = problems.Alloc();

	problem.kind = kind;
	problem.text = text;
	problem.path = "";
	problem.name = "";
	problem.mode = parts;
	problem.parts.Clear();
	if ( !item ) {
		return;
	}

	const idLevelObject &object = *item->object;
	problem.path = ObjectPath( item->instance, object );
	problem.name = object.block->GetName();
	if ( !problem.name.Length() ) {
		// its shape or material, like in the tree
		const char *info = object.mesh && object.mesh->GetNumMaterials() ? object.mesh->GetMaterial( 0 ) : "";
		for ( int i = 0; i < object.block->NumBlocks(); i++ ) {
			if ( idStr::Icmp( object.block->GetBlock( i ).GetType(), "shape" ) == 0 ) {
				info = object.block->GetBlock( i ).GetName();
			}
		}
		problem.name = va( "%s (%s)", object.block->GetType(), info );
	}
	if ( object.parent && object.parent->block->GetName()[0] ) {
		problem.name = va( "%s in %s", problem.name.c_str(), object.parent->block->GetName() );
	}
	for ( int i = item->instance; instances[i].prefab; i = instances[i].parent ) {
		const char *name = instances[i].prefab->block->GetName();
		problem.name = idStr( name[0] ? name : "prefab" ) + "/" + problem.name;
	}
	for ( int i = 0; i < list.Num(); i++ ) {
		problem.parts.Append( parts == SELECT_FACES ? object.mesh->GetFace( list[i] ).number : object.mesh->GetVertexNumber( list[i] ) );
	}
}

/*
================
idEngineLevelLocal::CheckMesh
================
*/
void idEngineLevelLocal::CheckMesh( const levelItem_t &item ) {
	const idMapMesh &		mesh = *item.object->mesh;
	idList<checkEdge_t>		edges;
	idList<int>				flat, twisted, open, turned, shared, noMaterial;
	idStr					missing;
	float					mostTwisted = 0.0f;

	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		const mapMeshFace_t &	face = mesh.GetFace( i );
		const char *			material = mesh.GetMaterial( face.material );
		idPlane					plane;
		float					distance = 0.0f;

		if ( !HasMaterial( material ) ) {
			missing = material;
			noMaterial.Append( i );
		}
		if ( !mesh.GetFacePlane( i, plane ) ) {
			flat.Append( i );
			continue;
		}
		for ( int j = 0; j < face.verts.Num(); j++ ) {
			distance = Max( distance, idMath::Fabs( plane.Distance( mesh.GetVertex( face.verts[j] ) ) ) );
		}
		if ( distance > TWISTED ) {
			twisted.Append( i );
			mostTwisted = Max( mostTwisted, distance );
		}
	}

	FindMeshEdges( mesh, edges );
	for ( int i = 0; i < edges.Num(); i++ ) {
		idList<int> *list = edges[i].numFaces > 2 ? &shared : edges[i].numFaces == 1 ? &open : edges[i].sameWay ? &turned : NULL;
		if ( list ) {
			list->Append( edges[i].verts[0] );
			list->Append( edges[i].verts[1] );
		}
	}

	if ( flat.Num() ) {
		AddProblem( PROBLEM_NO_AREA, &item, SELECT_FACES, flat, flat.Num() == 1 ? "A face has no area" : va( "%d faces have no area", flat.Num() ) );
	}
	if ( turned.Num() ) {
		AddProblem( PROBLEM_TURNED, &item, SELECT_EDGES, turned, turned.Num() == 2 ? "Two faces at an edge look to opposite sides" : va( "Faces at %d edges look to opposite sides", turned.Num() / 2 ) );
	}
	if ( shared.Num() ) {
		AddProblem( PROBLEM_SHARED, &item, SELECT_EDGES, shared, shared.Num() == 2 ? "More than two faces share an edge" : va( "More than two faces share an edge, at %d edges", shared.Num() / 2 ) );
	}
	if ( twisted.Num() ) {
		AddProblem( PROBLEM_TWISTED, &item, SELECT_FACES, twisted, twisted.Num() == 1 ? va( "A face isn't flat, by %.2f units", mostTwisted )
						: va( "%d faces aren't flat, by up to %.2f units", twisted.Num(), mostTwisted ) );
	}
	if ( noMaterial.Num() ) {
		AddProblem( PROBLEM_MATERIAL, &item, SELECT_FACES, noMaterial, va( "The project has no material with the name %s", missing.c_str() ) );
	}
	// clips and the like can be open, and nobody sees it
	if ( open.Num() && item.object->IsVisible() ) {
		AddProblem( PROBLEM_OPEN, &item, SELECT_EDGES, open, open.Num() == 2 ? "One open edge" : va( "%d open edges", open.Num() / 2 ) );
	}
}

/*
================
idEngineLevelLocal::CheckGaps

Only looks at open edges. Behind the others there is always another face, so no gap can be seen
================
*/
void idEngineLevelLocal::CheckGaps( const idList<int> &checkedIn ) {
	idList<checkEdge_t>	edges;
	idList<openEdge_t>	open;
	idList<int>			firstEdges;				// for each item, and one more
	idList<idBounds>	boxes;

	open.SetGranularity( 1024 );
	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &	item = *items[i];
		idBounds			box;

		firstEdges.Append( open.Num() );
		box.Clear();
		if ( item.object->type == LEVELOBJECT_MESH && !item.isPreview && item.object->IsVisible() ) {
			FindMeshEdges( *item.object->mesh, edges );
			for ( int j = 0; j < edges.Num(); j++ ) {
				if ( edges[j].numFaces != 1 ) {
					continue;
				}
				openEdge_t &edge = open.Alloc();
				edge.item = i;
				for ( int k = 0; k < 2; k++ ) {
					edge.verts[k] = edges[j].verts[k];
					edge.points[k] = item.object->mesh->GetVertex( edge.verts[k] ) * item.axis + item.origin;
					box.AddPoint( edge.points[k] );
				}
			}
		}
		boxes.Append( box );
	}
	firstEdges.Append( open.Num() );

	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &	item = *items[i];
		idList<int>			missing, touching;
		float				farthest = 0.0f;

		// in the other copies of a prefab, only what is around them can be different
		const bool			isChecked = ( checkedIn[ instances[ item.instance ].file ] == item.instance );

		for ( int e = firstEdges[i]; e < firstEdges[ i + 1 ]; e++ ) {
			// every corner of an opening is the first one of an edge, except where faces are turned around
			const idVec3 &	corner = open[e].points[0];
			const int		vert = open[e].verts[0];
			bool			meets = false;		// a corner of another mesh
			bool			touches = false;
			float			closest = NEARLY_MEETS;
			bool			isNear = false;

			for ( int j = 0; j < items.Num(); j++ ) {
				if ( firstEdges[j] == firstEdges[ j + 1 ] || !boxes[j].Expand( NEARLY_MEETS ).ContainsPoint( corner ) ) {
					continue;
				}
				for ( int k = firstEdges[j]; k < firstEdges[ j + 1 ]; k++ ) {
					const openEdge_t &	edge = open[k];
					const idVec3		dir = edge.points[1] - edge.points[0];
					const float			length = dir * dir;

					if ( i == j && ( edge.verts[0] == vert || edge.verts[1] == vert ) ) {
						continue;
					}
					if ( ( edge.points[0] - corner ).LengthFast() < SAME_PLACE || ( edge.points[1] - corner ).LengthFast() < SAME_PLACE ) {
						meets = true;
						continue;
					}
					if ( !isChecked && items[j]->instance == item.instance ) {
						continue;
					}
					const float fraction = length > 0.0f ? idMath::ClampFloat( 0.0f, 1.0f, ( ( corner - edge.points[0] ) * dir ) / length ) : 0.0f;
					const float distance = ( edge.points[0] + dir * fraction - corner ).Length();
					if ( distance < SAME_PLACE ) {
						touches = true;
					} else if ( i != j && distance < closest ) {
						closest = distance;
						isNear = true;
					}
				}
			}
			if ( touches ) {
				touching.AddUnique( vert );
			} else if ( isNear && !meets ) {
				missing.AddUnique( vert );
				farthest = Max( farthest, closest );
			}
		}
		if ( missing.Num() ) {
			AddProblem( PROBLEM_GAP, &item, SELECT_CORNERS, missing, missing.Num() == 1 ? va( "A corner misses another mesh by %.3f units", farthest )
							: va( "%d corners miss other meshes by up to %.3f units", missing.Num(), farthest ) );
		}
		if ( touching.Num() ) {
			AddProblem( PROBLEM_TOUCH, &item, SELECT_CORNERS, touching, touching.Num() == 1 ? "A corner touches the middle of an open edge, where tiny gaps can show"
							: va( "%d corners touch the middle of an open edge, where tiny gaps can show", touching.Num() ) );
		}
	}
}

/*
================
SortProblems
================
*/
static int SortProblems( const int *a, const int *b ) {
	return *a - *b;
}

/*
================
idEngineLevelLocal::FindProblems
================
*/
int idEngineLevelLocal::FindProblems( void ) {
	idList<int>	checkedIn;						// the copy of each file that is checked
	idList<int>	order;
	bool		hasStart = false;

	problems.Clear();
	checkedIn.AssureSize( files.Num(), -1 );
	for ( int i = 0; i < instances.Num(); i++ ) {
		if ( checkedIn[ instances[i].file ] == -1 ) {
			checkedIn[ instances[i].file ] = i;
		}
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &item = *items[i];

		if ( item.isPreview ) {
			continue;
		}
		hasStart |= item.object->entity && idStr::Icmp( item.object->block->GetString( "classname" ), "info_player_start" ) == 0;
		if ( item.object->type == LEVELOBJECT_MESH && checkedIn[ instances[ item.instance ].file ] == item.instance ) {
			CheckMesh( item );
		}
	}
	CheckGaps( checkedIn );
	idStr extension;
	files[0]->name.ExtractFileExtension( extension );
	if ( !hasStart && extension.Icmp( "level" ) == 0 ) {
		AddProblem( PROBLEM_START, NULL, SELECT_OBJECTS, idList<int>(), "There is no info_player_start, so the level can't be played" );
	}

	// The worst ones first, and otherwise in the order of the level. The list can't be sorted itself, because it has strings
	for ( int i = 0; i < problems.Num(); i++ ) {
		order.Append( problems[i].kind * 0x100000 + i );
	}
	order.Sort( SortProblems );
	problemOrder.SetNum( 0, false );
	for ( int i = 0; i < order.Num(); i++ ) {
		problemOrder.Append( order[i] & 0xfffff );
	}
	return problemOrder.Num();
}

/*
================
idEngineLevelLocal::GetProblem
================
*/
bool idEngineLevelLocal::GetProblem( int index, levelProblem_t &problem ) const {
	if ( index < 0 || index >= problemOrder.Num() ) {
		return false;
	}
	const levelFoundProblem_t &found = problems[ problemOrder[ index ] ];
	problem.kind = found.kind;
	problem.path = found.path;
	problem.name = found.name;
	problem.text = found.text;
	return true;
}

/*
================
idEngineLevelLocal::SelectProblem
================
*/
bool idEngineLevelLocal::SelectProblem( int index ) {
	idLevelObject *	object;
	int				instance;

	if ( index < 0 || index >= problemOrder.Num() ) {
		return false;
	}
	const levelFoundProblem_t &found = problems[ problemOrder[ index ] ];
	if ( !found.path.Length() ) {
		error = found.text;
		return false;
	}
	if ( !FindPath( found.path, instance, object ) || !object->mesh ) {
		error = "It isn't in the level anymore.";
		return false;
	}
	if ( IsBlocked( instance, *object ) ) {
		error = "It's hidden or locked. The buttons beside it in the tree change that.";
		return false;
	}
	OpenInstance( instance );
	mode = found.mode;
	hover.SetNum( 0, false );
	const int size = ( mode == SELECT_EDGES ) ? 2 : 1;
	for ( int i = 0; i < found.parts.Num(); i += size ) {
		levelElement_t element;
		element.kind = mode;
		element.object = object;
		element.a = found.parts[i];
		element.b = size == 2 ? found.parts[ i + 1 ] : -1;
		if ( FindPart( *object, mode, element.a, element.b ) ) {
			selection.Append( element );
		}
	}
	if ( !selection.Num() ) {
		error = "It isn't in the level anymore.";
		return false;
	}
	return true;
}
