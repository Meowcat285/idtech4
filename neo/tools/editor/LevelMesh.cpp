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

	The engine's side of an open level: what changes the corners, edges and faces
	of its meshes. The tools themselves are in idMeshTools.

===============================================================================
*/

/*
================
idEngineLevelLocal::GetSelectedParts

The selected corners, edges or faces of the mesh that the element with the number first is in, as idMeshTools needs them.
Returns false if this mesh had an earlier element too
================
*/
bool idEngineLevelLocal::GetSelectedParts( int first, idLevelObject *&object, idList<int> &parts, idList<int> *elements ) const {
	object = selection[ first ].object;
	parts.SetNum( 0, false );
	if ( object->type != LEVELOBJECT_MESH || !object->mesh ) {
		return false;
	}
	for ( int i = 0; i < first; i++ ) {
		if ( selection[i].object == object ) {
			return false;
		}
	}
	for ( int i = first; i < selection.Num(); i++ ) {
		if ( selection[i].object != object ) {
			continue;
		}
		parts.Append( selection[i].a );
		if ( selection[i].kind == SELECT_EDGES ) {
			parts.Append( selection[i].b );
		}
		if ( elements ) {
			elements->Append( i );
		}
	}
	return true;
}

/*
================
idEngineLevelLocal::AddNewElement

Selects a part of a mesh when its new text is there
================
*/
void idEngineLevelLocal::AddNewElement( const idMapMesh &mesh, selectMode_t kind, int a, int b ) {
	levelNewElement_t &element = newElements.Alloc();

	element.id = mesh.id;
	element.kind = kind;
	element.a = a;
	element.b = b;
}

/*
================
FindVertexNumber
================
*/
static int FindVertexNumber( const idMapMesh &mesh, int number ) {
	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		if ( mesh.GetVertexNumber( i ) == number ) {
			return i;
		}
	}
	return -1;
}

/*
================
idEngineLevelLocal::FindPart

Turns the numbers of a corner, an edge or a face into indices. Returns false if the mesh doesn't have it
================
*/
bool idEngineLevelLocal::FindPart( idLevelObject &object, selectMode_t kind, int &a, int &b ) {
	if ( !object.mesh ) {
		return false;
	}
	if ( kind == SELECT_FACES ) {
		for ( int i = 0; i < object.mesh->GetNumFaces(); i++ ) {
			if ( object.mesh->GetFace( i ).number == a ) {
				a = i;
				return true;
			}
		}
		return false;
	}
	a = FindVertexNumber( *object.mesh, a );
	if ( kind == SELECT_CORNERS ) {
		return a != -1;
	}
	b = FindVertexNumber( *object.mesh, b );
	if ( a > b ) {
		idSwap( a, b );
	}
	const idList<levelMeshEdge_t> &edges = object.GetEdges();
	for ( int i = 0; i < edges.Num() && a != -1; i++ ) {
		if ( edges[i].v1 == a && edges[i].v2 == b ) {
			return true;
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::SelectNewElements
================
*/
void idEngineLevelLocal::SelectNewElements( void ) {
	const idList<idLevelObject *> &objects = files[ instances[ openInstance ].file ]->objects;

	if ( newElements.Num() == 0 ) {
		return;
	}
	ClearInside();
	mode = newElements[0].kind;
	selection.SetNum( 0, false );
	hover.SetNum( 0, false );
	for ( int i = 0; i < newElements.Num(); i++ ) {
		levelElement_t element;

		element.kind = mode;
		element.a = newElements[i].a;
		element.b = newElements[i].b;
		for ( int j = 0; j < objects.Num(); j++ ) {
			if ( objects[j]->type == LEVELOBJECT_MESH && newElements[i].id == objects[j]->block->GetString( "id" ) ) {
				element.object = objects[j];
				if ( FindPart( *objects[j], mode, element.a, element.b ) ) {
					selection.Append( element );
				}
				break;
			}
		}
	}
	newElements.Clear();
}

/*
================
idEngineLevelLocal::SelectionToNumbers

While the text is replaced, selected parts of meshes are remembered by the numbers that they have in the file
================
*/
void idEngineLevelLocal::SelectionToNumbers( void ) {
	for ( int i = 0; i < selection.Num(); i++ ) {
		levelElement_t &	element = selection[i];
		const idMapMesh *	mesh = element.object->mesh;

		if ( element.kind == SELECT_FACES ) {
			element.a = mesh->GetFace( element.a ).number;
		} else if ( element.kind < SELECT_FACES ) {
			element.a = mesh->GetVertexNumber( element.a );
			element.b = element.kind == SELECT_EDGES ? mesh->GetVertexNumber( element.b ) : -1;
		}
	}
}

/*
================
idEngineLevelLocal::SelectionFromNumbers
================
*/
void idEngineLevelLocal::SelectionFromNumbers( void ) {
	for ( int i = selection.Num() - 1; i >= 0; i-- ) {
		if ( selection[i].kind < SELECT_MESHES && !FindPart( *selection[i].object, selection[i].kind, selection[i].a, selection[i].b ) ) {
			selection.RemoveIndex( i );
		}
	}
}

/*
===============================================================================

	Extruding

===============================================================================
*/

/*
================
idEngineLevelLocal::GetExtrudeNormal

The direction that the selected faces look in, in the world. Returns false if they look in opposite ones
================
*/
bool idEngineLevelLocal::GetExtrudeNormal( idVec3 &normal ) const {
	normal.Zero();
	for ( int i = 0; i < selection.Num(); i++ ) {
		const levelItem_t *	item = FindItem( selection[i].object );
		idPlane				plane;

		if ( item && selection[i].object->mesh->GetFacePlane( selection[i].a, plane ) ) {
			normal += plane.Normal() * item->axis;
		}
	}
	if ( normal.Length() < 0.01f ) {
		return false;
	}
	normal.Normalize();
	for ( int i = 0; i < 3; i++ ) {
		if ( idMath::Fabs( normal[i] ) > 0.9999f ) {
			// exactly along an axis
			const float side = normal[i] > 0.0f ? 1.0f : -1.0f;
			normal.Zero();
			normal[i] = side;
		}
	}
	return true;
}

/*
================
idEngineLevelLocal::FindExtrude
================
*/
int idEngineLevelLocal::FindExtrude( const levelView_t &view, float x, float y ) {
	idList<levelHit_t>	hits;
	idVec3				normal;
	bool				inPrefab;

	if ( creating || clip != CLIP_NONE || IsOverriding() || ( mode != SELECT_FACES && mode != SELECT_EDGES ) || selection.Num() == 0 ) {
		return 0;
	}
	const int axes = FindMove( view, x, y );
	if ( axes & ( MOVE_ROTATE | MOVE_SCALE ) ) {
		return 0;
	}
	if ( axes ) {
		return axes | MOVE_EXTRUDE;
	}
	if ( view.type != LEVELVIEW_3D || mode != SELECT_FACES || !GetExtrudeNormal( normal ) ) {
		return 0;
	}
	Pick( view, x, y, hits, inPrefab );
	if ( hits.Num() == 0 ) {
		return 0;
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].object == hits[0].element.object && selection[i].a == hits[0].element.a ) {
			return MOVE_EXTRUDE | MOVE_NORMAL;
		}
	}
	return 0;
}

/*
================
idEngineLevelLocal::BeginExtrude
================
*/
bool idEngineLevelLocal::BeginExtrude( const levelView_t &view, float x, float y, int axes ) {
	if ( mode != SELECT_FACES && mode != SELECT_EDGES ) {
		return false;
	}
	StartMove();
	error = "";
	draggedMeshes.Clear();
	moveAxes = axes;
	if ( ( axes & MOVE_NORMAL ) && !GetExtrudeNormal( moveNormal ) ) {
		return false;
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		levelExtrudedMesh_t	extruded;

		if ( GetSelectedParts( i, extruded.object, extruded.parts, &extruded.elements ) ) {
			extruded.mesh = new idMapMesh( *extruded.object->mesh );
			extrudedMeshes.Append( extruded );
		}
	}
	if ( !GetMovePoint( view, x, y, moveStart ) ) {
		moveStart = moveOrigin;
	}
	return extrudedMeshes.Num() != 0;
}

/*
================
idEngineLevelLocal::SetExtrude

It starts again from the old mesh each time, and goes back to that one if the distance is 0
================
*/
void idEngineLevelLocal::SetExtrude( const idVec3 &distance ) {
	moveText = "";
	for ( int i = 0; i < extrudedMeshes.Num(); i++ ) {
		const levelExtrudedMesh_t &	extruded = extrudedMeshes[i];
		idLevelObject &				object = *extruded.object;
		idMapMesh *					mesh = new idMapMesh( *extruded.mesh );
		idList<int>					parts = extruded.parts;

		if ( distance != vec3_origin ) {
			const idVec3	offset = ToEntity( object, distance ) * mesh->GetAxis().Transpose();
			idMeshTools		tools( *mesh );
			const bool		done = ( mode == SELECT_FACES ? tools.ExtrudeFaces( extruded.parts, offset ) : tools.ExtrudeEdges( extruded.parts, offset ) );

			if ( !done ) {
				delete mesh;
				mesh = new idMapMesh( *extruded.mesh );
				moveText = tools.GetError();
			} else if ( mode == SELECT_EDGES ) {
				parts = tools.newEdges;
			}
			for ( int j = extruded.mesh->GetNumVertices(); j < mesh->GetNumVertices(); j++ ) {
				mesh->SetLocalVertex( j, SnapWhole( mesh->GetLocalVertex( j ) ) );
			}
		}
		for ( int j = 0; j < extruded.elements.Num() && mode == SELECT_EDGES; j++ ) {
			levelElement_t &element = selection[ extruded.elements[j] ];
			element.a = Min( parts[ j * 2 ], parts[ j * 2 + 1 ] );
			element.b = Max( parts[ j * 2 ], parts[ j * 2 + 1 ] );
		}
		delete object.mesh;
		object.mesh = mesh;
		object.ClearMeshInfo();
		UpdateModel( &object );
	}
	PlaceInstances();
	UpdateItems();
}

/*
================
idEngineLevelLocal::EndExtrude
================
*/
void idEngineLevelLocal::EndExtrude( void ) {
	for ( int i = 0; i < extrudedMeshes.Num(); i++ ) {
		delete extrudedMeshes[i].mesh;
	}
	if ( extrudedMeshes.Num() ) {
		moveText = "";
	}
	extrudedMeshes.Clear();
}

/*
================
idEngineLevelLocal::MakeExtrudeEdits
================
*/
void idEngineLevelLocal::MakeExtrudeEdits( idList<levelTextEdit_t> &edits ) {
	const levelFile_t &	file = *files[ instances[ openInstance ].file ];
	idHashIndex			hash;
	idStrList			ids;

	error = moveText;
	if ( moveText.Length() ) {
		return;		// it isn't possible for these edges or faces
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	newElements.Clear();
	for ( int i = 0; i < extrudedMeshes.Num(); i++ ) {
		const levelExtrudedMesh_t &	extruded = extrudedMeshes[i];
		idMapMesh &					mesh = *extruded.object->mesh;

		mesh.SetShape( "" );
		AddMeshEdit( edits, file, *extruded.object, mesh );
		for ( int j = 0; j < extruded.elements.Num(); j++ ) {
			const levelElement_t &element = selection[ extruded.elements[j] ];
			if ( mode == SELECT_FACES ) {
				AddNewElement( mesh, mode, mesh.GetFace( element.a ).number );
			} else {
				AddNewElement( mesh, mode, mesh.GetVertexNumber( element.a ), mesh.GetVertexNumber( element.b ) );
			}
		}
	}
}

/*
===============================================================================

	Tools

===============================================================================
*/

/*
================
idEngineLevelLocal::DeleteParts

A mesh without any faces left is deleted too
================
*/
bool idEngineLevelLocal::DeleteParts( idList<levelTextEdit_t> &edits ) {
	const levelFile_t &	file = *files[ instances[ openInstance ].file ];
	idLevelObject *		object;
	idList<int>			parts;
	bool				found = false;

	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( !GetSelectedParts( i, object, parts ) ) {
			continue;
		}
		idMapMesh	mesh( *object->mesh );
		idMeshTools	tools( mesh );
		if ( !( mode == SELECT_CORNERS ? tools.DeleteVerts( parts ) : mode == SELECT_EDGES ? tools.DeleteEdges( parts ) : tools.DeleteFaces( parts ) ) ) {
			error = tools.GetError();
			return false;
		}
		if ( mesh.GetNumFaces() == 0 ) {
			AddRemoveEdit( edits, file.text, object->block->GetStart(), object->block->GetEnd() );
		} else {
			mesh.SetShape( "" );
			AddMeshEdit( edits, file, *object, mesh );
		}
		found = true;
	}
	if ( !found ) {
		error = "Nothing is selected.";
	}
	return found;
}

/*
================
idEngineLevelLocal::UseMeshTool
================
*/
bool idEngineLevelLocal::UseMeshTool( levelMeshTool_t tool, const levelMeshToolSettings_t &settings, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idList<idLevelObject *>	objects;
	idList<int>				parts;
	bool					isPossible = true;

	CancelMove();
	newElements.Clear();
	error = "";
	AddIdEdits( edits, file.text, *file.block, hash, ids );

	if ( mode >= SELECT_MESHES ) {
		for ( int i = 0; i < file.objects.Num() && tool == MESHTOOL_SMOOTH; i++ ) {
			idLevelObject *object = file.objects[i];
			for ( int j = 0; j < selection.Num() && object->type == LEVELOBJECT_MESH; j++ ) {
				if ( selection[j].object == object || selection[j].object == object->parent ) {
					objects.AddUnique( object );
				}
			}
		}
		for ( int i = 0; i < objects.Num(); i++ ) {
			idMapMesh	mesh( *objects[i]->mesh );
			idMeshTools	tools( mesh );
			tools.SmoothFaces( parts, settings.smoothAngle );
			mesh.SetShape( "" );
			AddMeshEdit( edits, file, *objects[i], mesh );
		}
		if ( objects.Num() == 0 ) {
			error = "Select meshes first, or corners, edges or faces of them.";
			return false;
		}
		return VisitEdits( edits, instances[ openInstance ].file, visitor );
	}

	for ( int i = 0; i < selection.Num(); i++ ) {
		idLevelObject *	object;
		selectMode_t	kind = mode;

		if ( !GetSelectedParts( i, object, parts ) ) {
			continue;
		}
		idMapMesh			mesh( *object->mesh );
		idMeshTools			tools( mesh );
		const idList<int>	none;

		switch ( tool ) {
			case MESHTOOL_BEVEL:
				isPossible = ( mode == SELECT_EDGES && tools.Bevel( parts, settings.bevelWidth, settings.bevelSteps ) );
				break;
			case MESHTOOL_BRIDGE:
				isPossible = ( mode == SELECT_EDGES ? tools.BridgeEdges( parts ) : mode == SELECT_FACES && tools.BridgeFaces( parts ) );
				kind = SELECT_FACES;
				break;
			case MESHTOOL_FILL:
				isPossible = ( mode == SELECT_EDGES && tools.Fill( parts ) );
				kind = SELECT_FACES;
				break;
			case MESHTOOL_CONNECT:
				isPossible = ( mode == SELECT_EDGES ? tools.ConnectEdges( parts ) : mode == SELECT_CORNERS && tools.ConnectVerts( parts ) );
				if ( mode == SELECT_EDGES && tools.newEdges.Num() == 0 ) {
					kind = SELECT_CORNERS;
				}
				break;
			case MESHTOOL_MERGE:
				isPossible = ( mode == SELECT_EDGES ? tools.Merge( none, parts ) : mode == SELECT_CORNERS && tools.Merge( parts, none ) );
				kind = SELECT_CORNERS;
				break;
			case MESHTOOL_DISSOLVE:
				isPossible = ( mode == SELECT_CORNERS ? tools.DissolveVerts( parts ) : mode == SELECT_EDGES ? tools.DissolveEdges( parts ) : tools.DissolveFaces( parts ) );
				break;
			case MESHTOOL_SMOOTH:
				isPossible = ( mode == SELECT_EDGES ? tools.SmoothEdges( parts ) : mode == SELECT_FACES && tools.SmoothFaces( parts, settings.smoothAngle ) );
				break;
			default:
				isPossible = false;
				break;
		}
		if ( !isPossible ) {
			error = tools.GetError();
			break;
		}
		mesh.SetShape( "" );
		AddMeshEdit( edits, file, *object, mesh );
		if ( kind == SELECT_FACES ) {
			for ( int j = 0; j < tools.newFaces.Num(); j++ ) {
				AddNewElement( mesh, kind, tools.newFaces[j] );
			}
		} else if ( kind == SELECT_EDGES ) {
			for ( int j = 0; j < tools.newEdges.Num(); j += 2 ) {
				AddNewElement( mesh, kind, tools.newEdges[j], tools.newEdges[ j + 1 ] );
			}
		} else {
			for ( int j = 0; j < tools.newVerts.Num(); j++ ) {
				AddNewElement( mesh, kind, tools.newVerts[j] );
			}
		}
	}
	if ( selection.Num() == 0 || ( !isPossible && error.Length() == 0 ) ) {
		static const char *needed[NUM_MESHTOOLS] = {
			"Select edges to bevel.",
			"Select two faces, or two rows of edges at openings, to connect them.",
			"Select an edge of an opening to close it.",
			"Select edges, or corners of a face, to connect them.",
			"Select corners or edges to merge them.",
			"Select corners, edges or faces to dissolve them.",
			"Select edges or faces to make their edges soft."
		};
		error = needed[ tool ];
		isPossible = false;
	}
	if ( !isPossible ) {
		newElements.Clear();
		return false;
	}
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}
