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


#include <random>

#include "sys/platform.h"
#include "framework/Common.h"
#include "framework/DeclManager.h"
#include "framework/Game.h"
#include "renderer/tr_local.h"

#include "tools/editor/LevelEngine_local.h"

static const float		SIDE_PIXELS				= 8.0f;		// how far the mouse can be away from a handle
static const float		SIDE_DISTANCE			= 15.0f;	// at least this far from the handle in the middle, so outside of something small
static const float		DEFAULT_SIZE			= 64.0f;
static const float		MAX_DISTANCE			= 65536.0f;
static const char *		DEFAULT_MATERIAL		= "textures/dev/gray";

/*
===============================================================================

	The create tool, sizes that are changed with the mouse, and everything else
	that adds or removes blocks.

===============================================================================
*/

/*
================
idEngineLevelLocal::NewId
================
*/
idStr idEngineLevelLocal::NewId( void ) {
	static std::random_device random;

	// it starts with a letter, because the lexer would read other words as numbers
	return va( "%08x%08x", (unsigned int)random() | 0xa0000000, (unsigned int)random() );
}

/*
================
SnapToGrid
================
*/
static float SnapToGrid( float value, float grid ) {
	return grid > 0.0f ? idMath::Rint( value / grid ) * grid : SnapWhole( value );
}

/*
================
idEngineLevelLocal::UseLineEnds
================
*/
void idEngineLevelLocal::UseLineEnds( idStr &text, const idStr &file ) {
	if ( file.Find( "\r\n" ) != -1 ) {
		text.Replace( "\r\n", "\n" );
		text.Replace( "\n", "\r\n" );
	}
}

/*
===============================================================================

	Boxes

===============================================================================
*/

/*
================
idEngineLevelLocal::MoveAxes

The axes that sides are moved along
================
*/
int idEngineLevelLocal::MoveAxes( int axes ) {
	return ( axes | ( axes >> 3 ) | ( axes >> 6 ) ) & 7;
}

/*
================
idEngineLevelLocal::DragSides
================
*/
idBounds idEngineLevelLocal::DragSides( const idBounds &box, int axes, const idVec3 &distance, float grid ) {
	idBounds result = box;

	for ( int i = 0; i < 3; i++ ) {
		// it can't be turned inside out
		const float minSize = Min( Max( grid, 1.0f ), box[1][i] - box[0][i] );
		if ( axes & ( RESIZE_MIN_X << i ) ) {
			result[0][i] = Min( SnapToGrid( box[0][i] + distance[i], grid ), box[1][i] - minSize );
		} else if ( axes & ( RESIZE_MAX_X << i ) ) {
			result[1][i] = Max( SnapToGrid( box[1][i] + distance[i], grid ), box[0][i] + minSize );
		}
	}
	return result;
}

/*
================
idEngineLevelLocal::GetResizeBox

The size of a single mesh or volume can be changed, also if it's the only one of an entity. It has to be aligned to
the axes of the world
================
*/
bool idEngineLevelLocal::GetResizeBox( idBounds &box, idLevelObject **found ) const {
	const idList<idLevelObject *> &	objects = files[ instances[ openInstance ].file ]->objects;
	idLevelObject *					object;

	if ( resized ) {
		box = resizedBounds;
		return true;
	}
	if ( creating || moving || clip != CLIP_NONE || IsOverriding() || GetTransform() == TRANSFORM_ROTATE || selection.Num() != 1 || selection[0].kind < SELECT_MESHES ) {
		return false;
	}
	object = selection[0].object;
	if ( !object->mesh ) {
		idLevelObject *part = NULL;
		for ( int i = 0; i < objects.Num(); i++ ) {
			if ( objects[i]->parent == object ) {
				if ( part ) {
					return false;
				}
				part = objects[i];
			}
		}
		object = part;
	}
	const levelItem_t *item = object ? FindItem( object ) : NULL;
	if ( !item || !item->axis.Compare( mat3_identity, 0.0001f ) || !object->mesh->GetAxis().Compare( mat3_identity, 0.0001f ) ) {
		return false;
	}
	box = object->GetMeshBounds().Translate( item->origin );
	for ( int i = 0; i < 3; i++ ) {
		if ( box[1][i] - box[0][i] < 0.01f ) {
			return false;
		}
	}
	if ( found ) {
		*found = object;
	}
	return true;
}

/*
================
idEngineLevelLocal::GetSideHandles

In a flat view there is one at each side and each corner, and in the 3D view one on each side that can be seen
================
*/
void idEngineLevelLocal::GetSideHandles( const levelView_t &view, const idBounds &box, idList<int> &axes, idList<idVec3> &positions ) {
	const idVec3	eye( view.origin[0], view.origin[1], view.origin[2] );
	const idVec3	center = box.GetCenter();

	axes.SetNum( 0, false );
	positions.SetNum( 0, false );
	if ( view.type == LEVELVIEW_3D ) {
		const bool isInside = box.ContainsPoint( eye );
		for ( int i = 0; i < 6; i++ ) {
			const int		axis = i >> 1;
			const int		side = i & 1;
			const float		distance = side ? eye[ axis ] - box[1][ axis ] : box[0][ axis ] - eye[ axis ];
			if ( !isInside && distance <= 0.0f ) {
				continue;
			}
			idVec3 position = center;
			position[ axis ] = box[ side ][ axis ];
			axes.Append( ( side ? RESIZE_MAX_X : RESIZE_MIN_X ) << axis );
			positions.Append( position );
		}
		return;
	}

	const int	a = view.type == LEVELVIEW_SIDE ? 1 : 0;
	const int	b = view.type == LEVELVIEW_TOP ? 1 : 2;
	for ( int i = -1; i <= 1; i++ ) {
		for ( int j = -1; j <= 1; j++ ) {
			if ( i == 0 && j == 0 ) {
				continue;
			}
			idVec3	position = center;
			int		sides = 0;
			if ( i ) {
				position[a] += i * Max( ( box[1][a] - box[0][a] ) * 0.5f, SIDE_DISTANCE / view.scale );
				sides |= ( i > 0 ? RESIZE_MAX_X : RESIZE_MIN_X ) << a;
			}
			if ( j ) {
				position[b] += j * Max( ( box[1][b] - box[0][b] ) * 0.5f, SIDE_DISTANCE / view.scale );
				sides |= ( j > 0 ? RESIZE_MAX_X : RESIZE_MIN_X ) << b;
			}
			axes.Append( sides );
			positions.Append( position );
		}
	}
}

/*
================
idEngineLevelLocal::FindSideHandle
================
*/
int idEngineLevelLocal::FindSideHandle( const levelView_t &view, const idBounds &box, float x, float y ) {
	idList<int>		axes;
	idList<idVec3>	positions;
	float			best = SIDE_PIXELS;
	int				found = 0;

	GetSideHandles( view, box, axes, positions );
	for ( int i = 0; i < axes.Num(); i++ ) {
		idVec2	position;
		float	depth;
		if ( !ToView( view, positions[i], position, depth ) ) {
			continue;
		}
		const float distance = ( position - idVec2( x, y ) ).Length();
		if ( distance <= best ) {
			best = distance;
			found = axes[i];
		}
	}
	return found;
}

/*
================
idEngineLevelLocal::TraceSurface

The place where something new goes, the axis that its surface faces most and the direction on it. Without a surface
that's the ground
================
*/
bool idEngineLevelLocal::TraceSurface( const levelView_t &view, float x, float y, idVec3 &point, int &axis, float &side ) const {
	idVec3	start, dir, normal( 0.0f, 0.0f, 1.0f );
	float	nearest = MAX_DISTANCE;
	bool	found = false;

	MouseRay( view, x, y, start, dir );
	if ( view.type != LEVELVIEW_3D ) {
		axis = view.type == LEVELVIEW_TOP ? 2 : view.type == LEVELVIEW_FRONT ? 1 : 0;
		side = 1.0f;
		point = start;
		point[ axis ] = lastBox[0][ axis ];
		return true;
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		float	distance;
		int		face;
		idPlane	plane;

		if ( !TraceItem( *items[i], start, dir, false, distance, face ) || distance >= nearest ) {
			continue;
		}
		nearest = distance;
		found = true;
		if ( face != -1 && items[i]->object->mesh->GetFacePlane( face, plane ) ) {
			normal = plane.Normal() * items[i]->axis;
		} else {
			normal.Set( 0.0f, 0.0f, 1.0f );
		}
	}
	if ( !found ) {
		if ( idMath::Fabs( dir.z ) < 0.001f || -start.z / dir.z <= 0.0f || -start.z / dir.z > MAX_DISTANCE ) {
			return false;
		}
		nearest = -start.z / dir.z;
		normal.z = dir.z > 0.0f ? -1.0f : 1.0f;
	}
	point = start + dir * nearest;
	axis = 0;
	for ( int i = 1; i < 3; i++ ) {
		if ( idMath::Fabs( normal[i] ) > idMath::Fabs( normal[ axis ] ) + 0.001f ) {
			axis = i;
		}
	}
	side = normal[ axis ] < 0.0f ? -1.0f : 1.0f;
	return true;
}

/*
================
idEngineLevelLocal::BeginBoxMove
================
*/
bool idEngineLevelLocal::BeginBoxMove( const levelView_t &view, float x, float y, int axes ) {
	int		axis;
	float	side;

	moveAxes = axes;
	hadCreateBox = hasCreateBox;
	moveBounds = createBox;
	if ( axes & MOVE_CREATE ) {
		if ( !NeedsBox() || !TraceSurface( view, x, y, moveStart, axis, side ) ) {
			return false;
		}
		moveAxes = MOVE_CREATE | ( 7 & ~( 1 << axis ) );
		moveOrigin = moveStart;
		// as deep as the last one
		resizedBounds = lastBox;
		if ( view.type == LEVELVIEW_3D ) {
			const float depth = lastBox[1][ axis ] - lastBox[0][ axis ];
			moveStart[ axis ] = SnapWhole( moveStart[ axis ] );
			resizedBounds[0][ axis ] = moveStart[ axis ] - ( side < 0.0f ? depth : 0.0f );
			resizedBounds[1][ axis ] = resizedBounds[0][ axis ] + depth;
		}
		return true;
	}
	if ( !creating ) {
		if ( !GetResizeBox( moveBounds, &resized ) ) {
			return false;
		}
		StartResize();
	}
	moveOrigin = moveBounds.GetCenter();
	for ( int i = 0; i < 3; i++ ) {
		if ( axes & ( RESIZE_MIN_X << i ) ) {
			moveOrigin[i] = moveBounds[0][i];
		} else if ( axes & ( RESIZE_MAX_X << i ) ) {
			moveOrigin[i] = moveBounds[1][i];
		}
	}
	if ( !GetMovePoint( view, x, y, moveStart ) ) {
		moveStart = moveOrigin;
	}
	return true;
}

/*
================
idEngineLevelLocal::DragBoxMove
================
*/
void idEngineLevelLocal::DragBoxMove( const idVec3 &point, float grid ) {
	const int	axes = MoveAxes( moveAxes );
	idVec3		distance = point - moveStart;
	idBounds	box = moveBounds;

	for ( int i = 0; i < 3; i++ ) {
		if ( !( axes & ( 1 << i ) ) || idMath::Fabs( distance[i] ) < 0.001f ) {
			distance[i] = 0.0f;
		}
	}
	if ( moveAxes & MOVE_CREATE ) {
		box = resizedBounds;
		for ( int i = 0; i < 3; i++ ) {
			if ( axes & ( 1 << i ) ) {
				const float a = SnapToGrid( moveStart[i], grid );
				const float b = SnapToGrid( point[i], grid );
				box[0][i] = Min( a, b );
				box[1][i] = a == b ? a + Max( grid, 1.0f ) : Max( a, b );
			}
		}
	} else if ( moveAxes & RESIZE_SIDES ) {
		box = DragSides( moveBounds, moveAxes, distance, grid );
	} else {
		for ( int i = 0; i < 3; i++ ) {
			if ( distance[i] != 0.0f ) {
				distance[i] = SnapToGrid( moveBounds[0][i] + distance[i], grid ) - moveBounds[0][i];
			}
		}
		box = moveBounds.Translate( distance );
	}
	if ( !creating ) {
		SetResize( box );
	} else if ( !hasCreateBox || box != createBox ) {
		SetCreateBox( box[0].ToFloatPtr(), box[1].ToFloatPtr() );
	}
}

/*
===============================================================================

	Another size for what is selected

===============================================================================
*/

/*
================
idEngineLevelLocal::BuildShape

The size also gets into the text of the shape. Returns false after an error
================
*/
bool idEngineLevelLocal::BuildShape( const char *shape, const idVec3 &origin, const idMat3 &axis, const idVec3 &size, const char *material, idDeclBlock &mesh ) {
	idDeclBlock	block;
	idStr		text;

	if ( !block.ParseDecl( shape, idStr::Length( shape ), "shape", 1 ) ) {
		error = "The shape has an error, see the console.";
		return false;
	}
	MapFile_AppendFloats( text, SnapWhole( size ).ToFloatPtr(), 3 );
	block.SetValue( "size", text );
	if ( !gameEdit->BuildMeshShape( block, SnapWhole( origin ), axis, SnapWhole( size ), material[0] ? material : DEFAULT_MATERIAL, mesh ) ) {
		error = va( "The script of %s couldn't make this shape, see the console.", block.GetName() );
		return false;
	}
	return true;
}

/*
================
ShapeName

Of a mesh that was made from a shape which is still there, otherwise empty
================
*/
static idStr ShapeName( const idMapMesh &mesh ) {
	idDeclBlock	block;
	idFieldList	fields;

	if ( !mesh.GetShape()[0] || !block.ParseDecl( mesh.GetShape(), idStr::Length( mesh.GetShape() ), "shape", 1 ) || !gameEdit->GetMeshShapeFields( block.GetName(), fields ) ) {
		return "";
	}
	return block.GetName();
}

/*
================
TakeSettings

What a shape doesn't decide
================
*/
static void TakeSettings( idMapMesh &mesh, const idMapMesh &from ) {
	mesh.id = from.id;
	mesh.epairs = from.epairs;
	mesh.SetCollision( from.GetCollision() );
}

/*
================
idEngineLevelLocal::StartResize
================
*/
void idEngineLevelLocal::StartResize( void ) {
	resizedBounds = moveBounds;
	resizedMesh = NULL;
	createFailed = false;
	draggedMeshes.Clear();
	if ( resized->type == LEVELOBJECT_MESH && ShapeName( *resized->mesh ).Length() ) {
		resizedMesh = resized->mesh;
		return;
	}
	levelDraggedMesh_t &dragged = draggedMeshes.Alloc();
	dragged.object = resized;
	for ( int i = 0; i < resized->mesh->GetNumVertices(); i++ ) {
		dragged.verts.Append( i );
		dragged.positions.Append( resized->mesh->GetLocalVertex( i ) );
	}
}

/*
================
idEngineLevelLocal::SetResize
================
*/
void idEngineLevelLocal::SetResize( const idBounds &box ) {
	const levelItem_t *	item = FindItem( resized );

	if ( box == resizedBounds || !item ) {
		return;
	}
	if ( resizedMesh ) {
		idDeclBlock block;
		// a script with an error isn't started again for each move of the mouse
		if ( createFailed || !BuildShape( resizedMesh->GetShape(), box[0] - item->origin, mat3_identity, ( box[1] - box[0] ), resizedMesh->GetMaterial( 0 ), block ) ) {
			createFailed = true;
			return;
		}
		idMapMesh *mesh = idMapMesh::FromBlock( block, "shape" );
		if ( !mesh ) {
			createFailed = true;
			return;
		}
		TakeSettings( *mesh, *resizedMesh );
		if ( resized->mesh != resizedMesh ) {
			delete resized->mesh;
		}
		resized->mesh = mesh;
	} else {
		const levelDraggedMesh_t &	dragged = draggedMeshes[0];
		const idVec3				offset = resized->mesh->GetOrigin() + item->origin;

		for ( int i = 0; i < dragged.verts.Num(); i++ ) {
			idVec3 position = dragged.positions[i] + offset;
			for ( int j = 0; j < 3; j++ ) {
				position[j] = box[0][j] + ( position[j] - moveBounds[0][j] ) * ( box[1][j] - box[0][j] ) / ( moveBounds[1][j] - moveBounds[0][j] );
			}
			resized->mesh->SetLocalVertex( dragged.verts[i], box == moveBounds ? dragged.positions[i] : SnapWhole( position - offset ) );
		}
	}
	resizedBounds = box;
	resized->ClearMeshInfo();
	UpdateModel( resized );
	UpdateItems();
}

/*
================
idEngineLevelLocal::EndResize

Everything is like before, until the text changes
================
*/
void idEngineLevelLocal::EndResize( void ) {
	if ( resizedMesh ) {
		if ( resized->mesh != resizedMesh ) {
			delete resized->mesh;
			resized->mesh = resizedMesh;
			resized->ClearMeshInfo();
			UpdateModel( resized );
			UpdateItems();
		}
		resizedMesh = NULL;
	} else {
		SetResize( moveBounds );
	}
	resized = NULL;
}

/*
================
idEngineLevelLocal::MakeResizeEdits
================
*/
void idEngineLevelLocal::MakeResizeEdits( idList<levelTextEdit_t> &edits ) {
	const levelItem_t *	item = FindItem( resized );
	const levelFile_t &	file = *files[ instances[ openInstance ].file ];
	const idDeclBlock &	block = *resized->block;

	MakeMoveEdits( edits );
	if ( resizedMesh ) {
		AddMeshEdit( edits, file, *resized, *resized->mesh );
		return;
	}
	if ( resized->type != LEVELOBJECT_VOLUME ) {
		return;
	}
	for ( int i = block.FindValue( "side" ); i != -1; i = block.FindValue( "side", i ) ) {
		const declValue_t &	value = block.GetValue( i );
		float				plane[4];
		double				moved[4];
		levelTextEdit_t		edit;

		if ( !MapFile_ParseFloats( value.value, plane, 4 ) ) {
			continue;
		}
		// a point p on the side goes to p * s + t
		moved[3] = plane[3];
		for ( int j = 0; j < 3; j++ ) {
			const double s = (double)( resizedBounds[1][j] - resizedBounds[0][j] ) / ( moveBounds[1][j] - moveBounds[0][j] );
			const double t = ( resizedBounds[0][j] - item->origin[j] ) - ( moveBounds[0][j] - item->origin[j] ) * s;
			moved[j] = plane[j] / s;
			moved[3] -= moved[j] * t;
		}
		const double length = sqrt( moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2] );
		for ( int j = 0; j < 4; j++ ) {
			const float number = (float)( moved[j] / length );
			plane[j] = ( j == 3 || idMath::Fabs( number - idMath::Rint( number ) ) < 0.000001f ) ? SnapWhole( number ) : number;
		}
		edit.start = value.valueStart;
		edit.end = value.end;
		MapFile_AppendFloats( edit.text, plane, 4 );
		if ( edit.text != value.value ) {
			edits.Append( edit );
		}
	}
}

/*
===============================================================================

	The create tool

===============================================================================
*/

/*
================
idEngineLevelLocal::ToFile

From the world into the open file
================
*/
idVec3 idEngineLevelLocal::ToFile( const idVec3 &position ) const {
	const levelInstance_t &instance = instances[ openInstance ];

	return SnapWhole( ( position - instance.origin ) * instance.axis.Transpose() );
}

/*
================
idEngineLevelLocal::AddNames

Of all entities and prefabs in a file
================
*/
void idEngineLevelLocal::AddNames( const idDeclBlock &file, idStrList &names ) {
	for ( int i = 0; i < file.NumBlocks(); i++ ) {
		const idDeclBlock &block = file.GetBlock( i );
		if ( block.GetName()[0] && ( !idStr::Icmp( block.GetType(), "entity" ) || !idStr::Icmp( block.GetType(), "prefab" ) ) ) {
			names.Append( block.GetName() );
		}
	}
}

/*
================
idEngineLevelLocal::UniqueName

Counts up the number at the end. The list has all names that are in use
================
*/
idStr idEngineLevelLocal::UniqueName( const char *name, const idStrList &names ) {
	idStr	base = name;
	idStr	result = name;
	int		number = 1;

	const auto isUsed = [&names]( const idStr &text ) {
		for ( int i = 0; i < names.Num(); i++ ) {
			if ( names[i].Icmp( text ) == 0 ) {
				return true;
			}
		}
		return false;
	};
	int digits = base.Length();
	while ( digits > 0 && base[ digits - 1 ] >= '0' && base[ digits - 1 ] <= '9' ) {
		digits--;
	}
	if ( digits > 1 && digits < base.Length() && base.Length() - digits < 7 && base[ digits - 1 ] == '_' ) {
		number = atoi( base.c_str() + digits );
		base.CapLength( digits - 1 );
	}
	while ( isUsed( result ) ) {
		result = va( "%s_%d", base.c_str(), ++number );
	}
	return result;
}

/*
================
idEngineLevelLocal::MakeNewBlock

Adds what fills the box
================
*/
bool idEngineLevelLocal::MakeNewBlock( const levelCreate_t &create, levelEntityKind_t kind, const idBounds &box, idDeclBlock &parent ) {
	const idMat3	axis = instances[ openInstance ].axis.Transpose();
	idDeclBlock *	into = &parent;
	idVec3			origin = ToFile( box[0] );
	idStr			material = create.material;
	idDeclBlock		shape;
	idStr			text;

	if ( create.kind == CREATE_ENTITY ) {
		const idDict *	dict = gameEdit->FindEntityDefDict( create.name, false );
		const idVec3	entityOrigin = ToFile( box.GetCenter() );
		idStrList		names;

		AddNames( *files[ instances[ openInstance ].file ]->block, names );
		into = &parent.AddBlock( "entity", UniqueName( va( "%s_1", create.name ), names ) );
		into->AddValue( "id", NewId() );
		into->AddValue( "classname", create.name );
		MapFile_AppendFloats( text, entityOrigin.ToFloatPtr(), 3 );
		into->AddValue( "origin", text );
		origin -= entityOrigin;
		if ( dict && dict->GetString( "editor_volume" )[0] ) {
			material = dict->GetString( "editor_volume" );
		}
	}
	if ( kind == ENTITY_MESH ) {
		idDeclBlock &mesh = into->AddBlock( "mesh", "" );
		if ( !BuildShape( create.shape, origin, axis, ( box[1] - box[0] ), material, mesh ) ) {
			return false;
		}
		mesh.SetValue( "id", NewId() );
		return true;
	}

	if ( !BuildShape( create.shape, origin, axis, ( box[1] - box[0] ), material, shape ) ) {
		return false;
	}
	idMapMesh *		mesh = idMapMesh::FromBlock( shape, "shape" );
	idMapBrush *	brush = mesh ? mesh->GetSolid() : NULL;
	delete mesh;
	if ( !brush ) {
		error = "A volume has to be convex, so this shape can't be one.";
		return false;
	}
	brush->id = NewId();
	brush->ToBlock( into->AddBlock( "volume", "" ) );
	delete brush;
	return true;
}

/*
================
idEngineLevelLocal::UpdatePreview
================
*/
bool idEngineLevelLocal::UpdatePreview( void ) {
	if ( !hasCreateBox ) {
		if ( createFile.objects.Num() ) {
			ClearFile( createFile );
			UpdateItems();
		}
		return true;
	}
	if ( createFailed ) {
		return false;
	}

	const levelCreate_t	create = { createKind, createName, createShape, createMaterial };
	idDeclBlock			parent;
	idStr				text;

	parent.SetType( "prefab" );
	parent.SetName( "create" );
	idDeclBlock *block = new idDeclBlock;
	if ( MakeNewBlock( create, createEntityKind, createBox, parent ) ) {
		parent.Write( text );
	}
	if ( !text.Length() || !block->ParseDecl( text, text.Length(), createFile.name, 1 ) ) {
		// the last one that worked stays
		createFailed = true;
		delete block;
		return false;
	}
	ClearFile( createFile );
	createFile.text = text;
	createFile.block = block;
	ParseObjects( *block, createFile, NULL, createFile.objects );
	UpdateItems();
	return true;
}

/*
================
idEngineLevelLocal::SetCreate
================
*/
bool idEngineLevelLocal::SetCreate( const levelCreate_t *create ) {
	CancelMove();
	if ( !create ) {
		creating = false;
		hasCreateBox = false;
		return UpdatePreview();
	}
	if ( !creating ) {
		const idBounds bounds = GetElementBounds( selection );
		// next to what was selected
		for ( int i = 0; i < 3 && !bounds.IsCleared(); i++ ) {
			if ( bounds[1][i] - bounds[0][i] >= 1.0f ) {
				lastBox[0][i] = bounds[0][i];
				lastBox[1][i] = bounds[1][i];
			}
		}
	}
	creating = true;
	createFailed = false;
	createKind = create->kind;
	createName = create->name;
	createShape = create->shape;
	createMaterial = create->material;
	createEntityKind = createKind == CREATE_MESH ? ENTITY_MESH : createKind == CREATE_VOLUME ? ENTITY_VOLUME : ENTITY_POINT;
	if ( createKind == CREATE_ENTITY && !levelEngine->GetEntityKind( createName, createEntityKind ) ) {
		error = va( "There is no entityDef %s.", createName.c_str() );
		creating = false;
	}
	if ( !NeedsBox() ) {
		hasCreateBox = false;
	}
	try {
		return UpdatePreview() && creating;
	}
	catch( idException &e ) {
		error = e.error;
	}
	return false;
}

/*
================
idEngineLevelLocal::GetCreateBox
================
*/
bool idEngineLevelLocal::GetCreateBox( float mins[3], float maxs[3] ) const {
	for ( int i = 0; i < 3 && hasCreateBox; i++ ) {
		mins[i] = createBox[0][i];
		maxs[i] = createBox[1][i];
	}
	return hasCreateBox;
}

/*
================
idEngineLevelLocal::SetCreateBox
================
*/
void idEngineLevelLocal::SetCreateBox( const float *mins, const float *maxs ) {
	hasCreateBox = ( mins != NULL && NeedsBox() );
	if ( hasCreateBox ) {
		createBox = idBounds( idVec3( mins[0], mins[1], mins[2] ), idVec3( maxs[0], maxs[1], maxs[2] ) );
		lastBox = createBox;
	}
	try {
		UpdatePreview();
	}
	catch( idException &e ) {
		error = e.error;
	}
}

/*
================
idEngineLevelLocal::AddBlocksEdit

Adds blocks to the end of another one
================
*/
void idEngineLevelLocal::AddBlocksEdit( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &into, const idStr &blocks ) {
	const int			brace = into.GetEnd() - 1;
	levelTextEdit_t		edit;

	edit.start = brace;
	while ( edit.start > 0 && ( text[ edit.start - 1 ] == ' ' || text[ edit.start - 1 ] == '\t' ) ) {
		edit.start--;
	}
	edit.text = blocks;
	if ( edit.start == 0 || text[ edit.start - 1 ] != '\n' ) {
		// the brace is in the same line as something else
		edit.start = brace;
		edit.text = "\n" + blocks;
	}
	edit.end = edit.start;
	UseLineEnds( edit.text, text );
	edits.Append( edit );
}

/*
================
idEngineLevelLocal::FinishCreate
================
*/
bool idEngineLevelLocal::FinishCreate( idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idStr					text;

	if ( moving ) {
		moving = false;
	}
	if ( !creating || !hasCreateBox || createFailed || !createFile.block ) {
		if ( !createFailed ) {
			error = "Drag a box first.";
		}
		return false;
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	newIds.Clear();
	for ( int i = 0; i < createFile.block->NumBlocks(); i++ ) {
		createFile.block->GetBlock( i ).Write( text, 1 );
		newIds.Append( createFile.block->GetBlock( i ).GetString( "id" ) );
	}
	AddBlocksEdit( edits, file.text, *file.block, text );
	SetCreateBox( NULL, NULL );
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::Place
================
*/
bool idEngineLevelLocal::Place( const levelCreate_t &create, const levelView_t &view, float x, float y, float grid, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idBounds				bounds = bounds_zero;
	levelEntityKind_t		kind = create.kind == CREATE_MESH ? ENTITY_MESH : create.kind == CREATE_VOLUME ? ENTITY_VOLUME : ENTITY_POINT;
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids, names;
	idDeclBlock				parent;
	idStr					model, text, base;
	idVec3					point;
	float					side;
	int						axis;

	CancelMove();
	try {
		if ( create.kind == CREATE_ENTITY ) {
			if ( !levelEngine->GetEntityKind( create.name, kind ) ) {
				error = va( "There is no entityDef %s.", create.name );
				return false;
			}
			const idDict *dict = gameEdit->FindEntityDefDict( create.name, false );
			model = dict->GetString( "model" );
			dict->GetVector( "editor_mins", "0 0 0", bounds[0] );
			dict->GetVector( "editor_maxs", "0 0 0", bounds[1] );
		} else if ( create.kind == CREATE_MODEL ) {
			model = create.name;
		} else if ( create.kind == CREATE_PREFAB ) {
			for ( int i = openInstance; i != -1; i = instances[i].parent ) {
				if ( files[ instances[i].file ]->name.Icmp( create.name ) == 0 ) {
					error = "A prefab can't contain itself.";
					return false;
				}
			}
		}
		if ( !TraceSurface( view, x, y, point, axis, side ) ) {
			error = "There is nothing to put it on.";
			return false;
		}

		if ( kind != ENTITY_POINT ) {
			// it can be made larger afterwards
			bounds = idBounds( idVec3( -0.5f, -0.5f, -0.5f ) * DEFAULT_SIZE, idVec3( 0.5f, 0.5f, 0.5f ) * DEFAULT_SIZE );
		} else if ( model.Length() && idStr::Icmp( model, create.name ) != 0 ) {
			idDict			args;
			renderEntity_t	renderEntity;

			// it can be a file or a model decl
			args.Set( "model", model );
			memset( &renderEntity, 0, sizeof( renderEntity ) );
			gameEdit->ParseSpawnArgsToRenderEntity( &args, &renderEntity );
			if ( renderEntity.hModel && !renderEntity.hModel->Bounds( NULL ).IsCleared() ) {
				bounds = renderEntity.hModel->Bounds( NULL );
			}
		}
		for ( int i = 0; i < 3; i++ ) {
			if ( i == axis ) {
				// it touches the surface with its side
				point[i] = SnapWhole( point[i] - ( side > 0.0f ? bounds[0][i] : bounds[1][i] ) );
			} else {
				point[i] = SnapToGrid( point[i], grid );
			}
		}

		if ( kind != ENTITY_POINT ) {
			lastBox = bounds.Translate( point );
			if ( !MakeNewBlock( create, kind, lastBox, parent ) ) {
				return false;
			}
		} else {
			static const char *types[] = { "mesh", "volume", "entity", "model", "prefab" };

			AddNames( *file.block, names );
			base = create.name;
			base.StripPath();
			base.StripFileExtension();
			if ( create.kind == CREATE_ENTITY ) {
				base = va( "%s_1", create.name );
			} else if ( create.kind == CREATE_PREFAB ) {
				base = PrefabName( base );
			}
			idDeclBlock &block = parent.AddBlock( types[ create.kind ], create.kind == CREATE_MODEL ? "" : UniqueName( base, names ).c_str() );
			block.AddValue( "id", NewId() );
			if ( create.kind == CREATE_ENTITY ) {
				block.AddValue( "classname", create.name );
			} else if ( create.kind == CREATE_MODEL ) {
				block.AddValue( "model", create.name );
			} else {
				idStr source = create.name;
				if ( source.CheckExtension( ".prefab" ) ) {
					source.StripFileExtension();
				}
				block.AddValue( "source", source );
			}
			point = ToFile( point );
			MapFile_AppendFloats( text, point.ToFloatPtr(), 3 );
			block.AddValue( "origin", text );
		}
	}
	catch( idException &e ) {
		error = e.error;
		return false;
	}

	text = "";
	newIds.Clear();
	for ( int i = 0; i < parent.NumBlocks(); i++ ) {
		parent.GetBlock( i ).Write( text, 1 );
		newIds.Append( parent.GetBlock( i ).GetString( "id" ) );
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	AddBlocksEdit( edits, file.text, *file.block, text );
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::SelectNew
================
*/
void idEngineLevelLocal::SelectNew( void ) {
	const idList<idLevelObject *> &	objects = files[ instances[ openInstance ].file ]->objects;
	idList<idLevelObject *>			found;

	for ( int i = 0; i < objects.Num(); i++ ) {
		const char *id = objects[i]->block->GetString( "id" );
		if ( id[0] && newIds.FindIndex( id ) != -1 ) {
			found.Append( objects[i] );
		}
	}
	newIds.Clear();
	if ( found.Num() == 0 ) {
		return;
	}
	ClearInside();
	// parts of an entity can only be selected as meshes, and everything else as an object
	mode = found[0]->parent || ( mode == SELECT_MESHES && found[0]->mesh ) ? SELECT_MESHES : SELECT_OBJECTS;
	selection.SetNum( 0, false );
	hover.SetNum( 0, false );
	for ( int i = 0; i < found.Num(); i++ ) {
		if ( mode == SELECT_OBJECTS ? !found[i]->parent : found[i]->mesh != NULL ) {
			levelElement_t &element = selection.Alloc();
			element.kind = mode;
			element.object = found[i];
			element.a = element.b = -1;
		}
	}
}

/*
===============================================================================

	Blocks of the file

===============================================================================
*/

/*
================
idEngineLevelLocal::RemoveEditsInside

For a part of the text that is replaced as a whole
================
*/
void idEngineLevelLocal::RemoveEditsInside( idList<levelTextEdit_t> &edits, int start, int end ) {
	for ( int i = edits.Num() - 1; i >= 0; i-- ) {
		if ( edits[i].start >= start && edits[i].end <= end ) {
			edits.RemoveIndex( i );
		}
	}
}

/*
================
idEngineLevelLocal::LineIndent

What is before a position in its line, if that's only spaces and tabs
================
*/
bool idEngineLevelLocal::LineIndent( const idStr &text, int position, idStr &indent ) {
	int start = position;

	while ( start > 0 && ( text[ start - 1 ] == ' ' || text[ start - 1 ] == '\t' ) ) {
		start--;
	}
	indent = "";
	indent.Append( text.c_str() + start, position - start );
	return start == 0 || text[ start - 1 ] == '\n';
}

/*
================
idEngineLevelLocal::AddRemoveEdit

With its lines, if there is nothing else in them
================
*/
void idEngineLevelLocal::AddRemoveEdit( idList<levelTextEdit_t> &edits, const idStr &text, int start, int end ) {
	levelTextEdit_t	edit;
	idStr			indent;

	edit.start = start;
	edit.end = end;
	while ( end < text.Length() && ( text[ end ] == ' ' || text[ end ] == '\t' || text[ end ] == '\r' ) ) {
		end++;
	}
	if ( LineIndent( text, start, indent ) && end < text.Length() && text[ end ] == '\n' ) {
		edit.start -= indent.Length();
		edit.end = end + 1;
	}
	RemoveEditsInside( edits, edit.start, edit.end );
	edits.Append( edit );
}

/*
================
idEngineLevelLocal::AddMeshEdit

Replaces the block of a mesh. Returns false if it's the same
================
*/
bool idEngineLevelLocal::AddMeshEdit( idList<levelTextEdit_t> &edits, const levelFile_t &file, const idLevelObject &object, idMapMesh &mesh ) const {
	const idDeclBlock &	old = *object.block;
	idDeclBlock			block, oldBlock;
	levelTextEdit_t		edit;
	idStr				indent, oldText;

	oldBlock.SetType( "mesh" );
	object.mesh->ToBlock( oldBlock );
	oldBlock.Write( oldText );
	if ( mesh.id.Length() == 0 ) {
		mesh.id = NewId();
	}
	block.SetType( "mesh" );
	mesh.ToBlock( block );
	block.Write( edit.text );
	if ( edit.text == oldText && object.mesh != &mesh ) {
		return false;
	}
	LineIndent( file.text, old.GetStart(), indent );
	edit.text.StripTrailing( "\n" );
	edit.text.Replace( "\n", "\n" + indent );
	UseLineEnds( edit.text, file.text );
	edit.start = old.GetStart();
	edit.end = old.GetEnd();
	RemoveEditsInside( edits, edit.start, edit.end );
	edits.Append( edit );
	return true;
}

/*
================
idEngineLevelLocal::Delete
================
*/
bool idEngineLevelLocal::Delete( idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	bool					found = false;

	CancelMove();
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	if ( mode < SELECT_MESHES ) {
		return DeleteParts( edits ) && VisitEdits( edits, instances[ openInstance ].file, visitor );
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].kind >= SELECT_MESHES ) {
			AddRemoveEdit( edits, file.text, selection[i].object->block->GetStart(), selection[i].object->block->GetEnd() );
			found = true;
		}
	}
	return found && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::AddWordEdit

Replaces the name of a block
================
*/
void idEngineLevelLocal::AddWordEdit( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block, const char *name ) {
	levelTextEdit_t edit;

	edit.start = block.GetStart();
	while ( edit.start < block.GetBodyStart() && !isspace( (unsigned char)text[ edit.start ] ) && text[ edit.start ] != '"' ) {
		edit.start++;
	}
	while ( edit.start < block.GetBodyStart() && isspace( (unsigned char)text[ edit.start ] ) ) {
		edit.start++;
	}
	edit.end = edit.start;
	if ( text[ edit.start ] == '"' ) {
		edit.end = Min( text.Find( '"', edit.start + 1 ) + 1, block.GetBodyStart() );
	} else {
		while ( edit.end < block.GetBodyStart() && !isspace( (unsigned char)text[ edit.end ] ) && text[ edit.end ] != '{' ) {
			edit.end++;
		}
	}
	idDeclBlock::AppendWord( edit.text, name, false );
	edits.Append( edit );
}

/*
================
idEngineLevelLocal::RenameInFile

The new name for what something in a file calls an entity or prefab of the open file. Names of what is in a prefab
have the prefab's name before their own. Returns false if it isn't one of those with a new name
================
*/
bool idEngineLevelLocal::RenameInFile( int fileNum, const idStr &name, const idStrList &oldNames, const idStrList &newNames, idStr &result ) {
	int position = 0;

	while ( fileNum != -1 && fileNum != instances[ openInstance ].file ) {
		const int slash = name.Find( '/', position );
		if ( slash == -1 ) {
			return false;
		}
		const idLevelObject *prefab = FindNamed( fileNum, name.Mid( position, slash - position ) );
		fileNum = prefab && prefab->type == LEVELOBJECT_PREFAB ? FindFile( prefab->source ) : -1;
		position = slash + 1;
	}
	for ( int i = 0; i < oldNames.Num() && fileNum != -1; i++ ) {
		const int length = oldNames[i].Length();
		if ( idStr::Icmpn( name.c_str() + position, oldNames[i], length ) == 0 && ( name.Length() == position + length || name[ position + length ] == '/' ) ) {
			result = name.Left( position ) + newNames[i] + ( name.c_str() + position + length );
			return true;
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::AddReferenceEdits

Blocks of a file that have the name of an entity or prefab of the open file get its new name
================
*/
void idEngineLevelLocal::AddReferenceEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &blocks, int fileNum, const idStrList &oldNames, const idStrList &newNames ) {
	idStr name;

	const auto addKeys = [&]( const idDeclBlock &block, const char *classname ) {
		const idStrList &keys = GetEntityKeys( classname );
		for ( int i = 0; i < block.NumValues(); i++ ) {
			const declValue_t &	value = block.GetValue( i );
			levelTextEdit_t		edit;
			if ( IsEntityKey( keys, value.key ) && RenameInFile( fileNum, value.value, oldNames, newNames, name ) ) {
				edit.start = value.valueStart;
				edit.end = value.end;
				idDeclBlock::AppendWord( edit.text, name, true );
				edits.Append( edit );
			}
		}
	};

	for ( int i = 0; i < blocks.NumBlocks() && oldNames.Num(); i++ ) {
		const idDeclBlock &block = blocks.GetBlock( i );
		if ( idStr::Icmp( block.GetType(), "entity" ) == 0 ) {
			addKeys( block, block.GetString( "classname" ) );
		} else if ( idStr::Icmp( block.GetType(), "prefab" ) == 0 && block.NumBlocks() ) {
			const int source = FindFile( PrefabFile( block ) );
			for ( int j = 0; j < block.NumBlocks() && source != -1; j++ ) {
				const idDeclBlock &		override = block.GetBlock( j );
				const idLevelObject *	object = FindNamed( source, override.GetName() );
				if ( object && object->type == LEVELOBJECT_ENTITY ) {
					addKeys( override, object->block->GetString( "classname" ) );
				}
				if ( RenameInFile( source, override.GetName(), oldNames, newNames, name ) ) {
					AddWordEdit( edits, text, override, name );
				}
			}
		}
	}
}

/*
================
idEngineLevelLocal::VisitRenames

Changes everything in the other files that has one of these names of the open file
================
*/
void idEngineLevelLocal::VisitRenames( const idStrList &oldNames, const idStrList &newNames, idLevelEditVisitor &visitor ) {
	// reading a source can add files
	for ( int i = 0; i < files.Num(); i++ ) {
		idList<levelTextEdit_t>	edits;
		idHashIndex				hash;
		idStrList				ids;

		if ( i == instances[ openInstance ].file || !files[i]->block ) {
			continue;
		}
		AddReferenceEdits( edits, files[i]->text, *files[i]->block, i, oldNames, newNames );
		if ( edits.Num() ) {
			AddIdEdits( edits, files[i]->text, *files[i]->block, hash, ids );
			VisitEdits( edits, i, visitor );
		}
	}
}

/*
================
idEngineLevelLocal::AddNameEdits

Copies get names that aren't in use yet. Those that had each other as a target still do
================
*/
void idEngineLevelLocal::AddNameEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &copies ) {
	idStrList names, oldNames, newNames;

	AddNames( *files[ instances[ openInstance ].file ]->block, names );
	for ( int i = 0; i < copies.NumBlocks(); i++ ) {
		const idDeclBlock &block = copies.GetBlock( i );
		if ( !block.GetName()[0] || ( idStr::Icmp( block.GetType(), "entity" ) != 0 && idStr::Icmp( block.GetType(), "prefab" ) != 0 ) ) {
			continue;
		}
		const idStr name = UniqueName( block.GetName(), names );
		names.Append( name );
		if ( name != block.GetName() ) {
			oldNames.Append( block.GetName() );
			newNames.Append( name );
			AddWordEdit( edits, text, block, name );
		}
	}
	AddReferenceEdits( edits, text, copies, instances[ openInstance ].file, oldNames, newNames );
}

/*
================
idEngineLevelLocal::RenewBlocks

Gives copies of blocks their own ids and names, and returns the text of each one. They are selected after the next
change
================
*/
bool idEngineLevelLocal::RenewBlocks( const idStr &blocks, idStrList &results ) {
	static const char *			types[] = { "mesh", "volume", "entity", "model", "prefab" };
	const levelFile_t &			file = *files[ instances[ openInstance ].file ];
	idStr						text = "prefab copy {\n" + blocks + "\n}\n";
	idList<levelTextEdit_t>		edits, unused;
	idHashIndex					hash;
	idStrList					ids;
	idStr						result;

	text.Replace( "\r\n", "\n" );
	results.Clear();
	newIds.Clear();
	for ( int pass = 0; pass < 2; pass++ ) {
		idDeclBlock copies;

		if ( !copies.ParseDecl( text, text.Length(), "copy", 1 ) || copies.NumBlocks() == 0 || copies.NumValues() ) {
			return false;
		}
		for ( int i = 0; i < copies.NumBlocks(); i++ ) {
			const idDeclBlock &	block = copies.GetBlock( i );
			int					type;
			for ( type = 0; type < 5 && idStr::Icmp( block.GetType(), types[ type ] ) != 0; type++ ) {
			}
			if ( type == 5 ) {
				return false;
			}
			if ( pass == 1 ) {
				result = "";
				result.Append( text.c_str() + block.GetStart(), block.GetEnd() - block.GetStart() );
				results.Append( result );
				newIds.Append( block.GetString( "id" ) );
			}
		}
		if ( pass == 1 ) {
			break;
		}
		AddIdEdits( unused, file.text, *file.block, hash, ids );
		AddIdEdits( edits, text, copies, hash, ids );
		AddNameEdits( edits, text, copies );
		result = ApplyEdits( text, edits, 0, text.Length() );
		text = result;
	}
	return true;
}

/*
================
idEngineLevelLocal::Duplicate

The copies are at the same place, and in the text right after the originals
================
*/
bool idEngineLevelLocal::Duplicate( idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids, results;
	idStr					text;

	CancelMove();
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].kind >= SELECT_MESHES ) {
			text += selection[i].object->text + "\n";
		}
	}
	if ( !text.Length() || !RenewBlocks( text, results ) || results.Num() != selection.Num() ) {
		return false;
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < selection.Num(); i++ ) {
		const idDeclBlock &	block = *selection[i].object->block;
		levelTextEdit_t		edit;
		idStr				indent;

		LineIndent( file.text, block.GetStart(), indent );
		edit.start = edit.end = block.GetEnd();
		edit.text = "\n" + indent + results[i];
		UseLineEnds( edit.text, file.text );
		edits.Append( edit );
	}
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::Copy

Parts of an entity are left out, because their positions only make sense in there
================
*/
const char *idEngineLevelLocal::Copy() {
	copiedText = "";
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].kind >= SELECT_MESHES && !selection[i].object->parent ) {
			copiedText += "\t" + selection[i].object->text + "\n";
		}
	}
	return copiedText;
}

/*
================
idEngineLevelLocal::Paste
================
*/
bool idEngineLevelLocal::Paste( const char *text, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids, results;
	idStr					added;

	CancelMove();
	if ( !RenewBlocks( text, results ) ) {
		error = "There is nothing from a level in the clipboard.";
		return false;
	}
	for ( int i = 0; i < results.Num(); i++ ) {
		added += "\t" + results[i] + "\n";
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	AddBlocksEdit( edits, file.text, *file.block, added );
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::Flip

A shape that has it as a setting stays a shape
================
*/
bool idEngineLevelLocal::Flip( idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	bool					found = false;

	CancelMove();
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < file.objects.Num(); i++ ) {
		idLevelObject &	object = *file.objects[i];
		idDeclBlock		shape, block;
		idFieldList		fields;
		bool			isSelected = false;

		for ( int j = 0; j < selection.Num() && !isSelected; j++ ) {
			isSelected = ( selection[j].object == &object || selection[j].object == object.parent );
		}
		if ( !isSelected || object.type != LEVELOBJECT_MESH ) {
			continue;
		}
		idMapMesh *	mesh = NULL;
		const char *text = object.mesh->GetShape();
		if ( ShapeName( *object.mesh ).Length() && shape.ParseDecl( text, idStr::Length( text ), "shape", 1 ) ) {
			gameEdit->GetMeshShapeFields( shape.GetName(), fields );
			float	size[3];
			idStr	changed;
			if ( fields.Find( "inside" ) != -1 && shape.GetFloats( "size", size, 3 ) == 3 ) {
				shape.SetValue( "inside", shape.GetBool( "inside" ) ? "0" : "1" );
				shape.Write( changed );
				if ( BuildShape( changed, object.mesh->GetOrigin(), object.mesh->GetAxis(), idVec3( size[0], size[1], size[2] ), object.mesh->GetMaterial( 0 ), block ) ) {
					mesh = idMapMesh::FromBlock( block, "shape" );
				}
			}
		}
		if ( mesh ) {
			TakeSettings( *mesh, *object.mesh );
		} else {
			mesh = new idMapMesh( *object.mesh );
			mesh->FlipFaces();
			mesh->SetShape( "" );
		}
		found |= AddMeshEdit( edits, file, object, *mesh );
		delete mesh;
	}
	return found && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::Rename
================
*/
bool idEngineLevelLocal::Rename( const char *name, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids, names, oldNames, newNames;

	CancelMove();
	if ( selection.Num() != 1 || selection[0].kind != SELECT_OBJECTS || selection[0].object->mesh ) {
		return false;
	}
	const idDeclBlock &	block = *selection[0].object->block;
	const idStr			oldName = block.GetName();
	const bool			isModel = ( idStr::Icmp( block.GetType(), "model" ) == 0 );

	if ( oldName == name ) {
		return false;
	}
	if ( !name[0] && !isModel ) {
		error = "It needs a name.";
		return false;
	}
	if ( strchr( name, '/' ) || strchr( name, '"' ) ) {
		error = "A name can't have / or quotes in it.";
		return false;
	}
	if ( !idStr::Icmp( block.GetType(), "prefab" ) && PrefabName( name ).Cmp( name ) != 0 ) {
		error = "The name of a prefab can only have letters, numbers, _ and -.";
		return false;
	}
	if ( !isModel ) {
		AddNames( *file.block, names );
		for ( int i = 0; i < names.Num(); i++ ) {
			// only the letter case can change too
			if ( names[i].Icmp( name ) == 0 && names[i].Icmp( oldName ) != 0 ) {
				error = va( "There already is something with the name %s.", name );
				return false;
			}
		}
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	AddWordEdit( edits, file.text, block, name );
	if ( !oldName.Length() ) {
		edits[ edits.Num() - 1 ].text += " ";
	} else if ( !isModel ) {
		oldNames.Append( oldName );
		newNames.Append( name );
		AddReferenceEdits( edits, file.text, *file.block, instances[ openInstance ].file, oldNames, newNames );
	}
	VisitEdits( edits, instances[ openInstance ].file, visitor );
	VisitRenames( oldNames, newNames, visitor );
	return true;
}

/*
================
idEngineLevelLocal::GetSelectedBlock
================
*/
bool idEngineLevelLocal::GetSelectedBlock( levelBlock_t &block ) {
	if ( IsOverriding() || selection.Num() != 1 || selection[0].kind < SELECT_MESHES ) {
		return false;
	}
	const idDeclBlock &selected = *selection[0].object->block;
	block.type = selected.GetType();
	block.file = instances[ openInstance ].file;
	block.start = selected.GetStart();
	block.length = selected.GetEnd() - selected.GetStart();
	return true;
}

/*
================
idEngineLevelLocal::ChangeShape
================
*/
bool idEngineLevelLocal::ChangeShape( const char *text, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idDeclBlock				shape, block;
	float					size[3];

	CancelMove();
	if ( selection.Num() != 1 || selection[0].kind < SELECT_MESHES || selection[0].object->type != LEVELOBJECT_MESH ) {
		return false;
	}
	const idLevelObject &object = *selection[0].object;
	if ( !shape.ParseDecl( text, idStr::Length( text ), "shape", 1 ) || shape.GetFloats( "size", size, 3 ) != 3 || size[0] <= 0.0f || size[1] <= 0.0f || size[2] <= 0.0f ) {
		error = "The size needs three numbers above 0.";
		return false;
	}
	try {
		if ( !BuildShape( text, object.mesh->GetOrigin(), object.mesh->GetAxis(), idVec3( size[0], size[1], size[2] ), object.mesh->GetMaterial( 0 ), block ) ) {
			return false;
		}
	}
	catch( idException &e ) {
		error = e.error;
		return false;
	}
	idMapMesh *mesh = idMapMesh::FromBlock( block, "shape" );
	if ( !mesh ) {
		return false;
	}
	TakeSettings( *mesh, *object.mesh );
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	const bool changed = AddMeshEdit( edits, file, object, *mesh );
	delete mesh;
	return changed && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::RebuildShapes
================
*/
bool idEngineLevelLocal::RebuildShapes( idLevelEditVisitor &visitor ) {
	idStrList	failed;
	bool		changed = false;

	CancelMove();
	error = "All meshes are already like their shapes.";
	for ( int i = 0; i < files.Num(); i++ ) {
		const levelFile_t &		file = *files[i];
		idList<levelTextEdit_t>	edits;

		for ( int j = 0; j < file.objects.Num() && file.block; j++ ) {
			const idLevelObject &	object = *file.objects[j];
			idDeclBlock				shape, block;
			float					size[3];
			idMapMesh *				mesh = NULL;

			if ( object.type != LEVELOBJECT_MESH ) {
				continue;
			}
			const idStr	name = ShapeName( *object.mesh );
			const char *text = object.mesh->GetShape();
			if ( !name.Length() || failed.FindIndex( name ) != -1 || !shape.ParseDecl( text, idStr::Length( text ), "shape", 1 ) || shape.GetFloats( "size", size, 3 ) != 3 ) {
				continue;
			}
			try {
				if ( BuildShape( text, object.mesh->GetOrigin(), object.mesh->GetAxis(), idVec3( size[0], size[1], size[2] ), object.mesh->GetMaterial( 0 ), block ) ) {
					mesh = idMapMesh::FromBlock( block, "shape" );
				}
			}
			catch( idException &e ) {
				error = e.error;
			}
			if ( !mesh ) {
				failed.Append( name );
				continue;
			}
			TakeSettings( *mesh, *object.mesh );
			AddMeshEdit( edits, file, object, *mesh );
			delete mesh;
		}
		changed |= VisitEdits( edits, i, visitor );
	}
	return changed;
}

/*
================
idEngineLevelLocal::GetEntityName
================
*/
const char *idEngineLevelLocal::GetEntityName( const levelView_t &view, float x, float y ) {
	const levelItem_t *	best = NULL;
	idList<idVec3>		list;
	idVec3				start, dir, closest;
	float				nearest = view.type == LEVELVIEW_3D ? MAX_DISTANCE * 2.0f : SIDE_PIXELS;

	entityName = "";
	MouseRay( view, x, y, start, dir );
	for ( int i = 0; i < items.Num(); i++ ) {
		float	distance = nearest, depth;
		int		face;

		if ( view.type == LEVELVIEW_3D && !IsWire( *items[i] ) ) {
			if ( !TraceItem( *items[i], start, dir, false, distance, face ) ) {
				continue;
			}
		} else {
			GetItemLines( *items[i], list );
			for ( int j = 0; j < list.Num(); j += 2 ) {
				const float pixels = LineDistance( view, x, y, list[j], list[ j + 1 ], closest, depth );
				if ( pixels <= SIDE_PIXELS ) {
					distance = Min( distance, view.type == LEVELVIEW_3D ? ( closest - start ).Length() : pixels );
				}
			}
		}
		if ( distance < nearest ) {
			nearest = distance;
			best = items[i];
		}
	}
	if ( !best ) {
		return entityName;
	}
	// the open prefabs are left out of the name
	idStr prefix;
	for ( int i = openInstance; instances[i].prefab; i = instances[i].parent ) {
		prefix = idStr( instances[i].prefab->block->GetName() ) + "/" + prefix;
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->instance == best->instance && items[i]->object == ( best->object->parent ? best->object->parent : best->object ) && items[i]->name.Icmpn( prefix, prefix.Length() ) == 0 ) {
			entityName = items[i]->name.c_str() + Min( prefix.Length(), items[i]->name.Length() );
		}
	}
	return entityName;
}
