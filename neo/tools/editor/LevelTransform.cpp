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

#include <math.h>

#include "sys/platform.h"
#include "framework/Game.h"

#include "tools/editor/LevelEngine_local.h"

/*
===============================================================================

	Turning, scaling and mirroring what is selected.

	All of them are a matrix and an offset: a point p of the world goes to
	p * matrix + offset. ToLocal gives the same for what is in a rotated space, like
	a prefab, an entity or a mesh.

===============================================================================
*/

static const int	CIRCLE_SEGMENTS		= 48;
static const float	CIRCLE_PIXELS		= 8.0f;		// around the mouse
static const float	ANGLE_STEP			= 15.0f;
static const float	SCALE_PIXELS		= 100.0f;	// makes it twice as large
static const float	MIN_SCALE_SIZE		= 0.125f;

/*
================
idEngineLevelLocal::ToLocal
================
*/
levelAffine_t idEngineLevelLocal::ToLocal( const levelAffine_t &affine, const idVec3 &origin, const idMat3 &axis ) {
	const idMat3	inverse = axis.Transpose();
	levelAffine_t	local;

	local.matrix = axis * affine.matrix * inverse;
	local.offset = ( origin * affine.matrix + affine.offset - origin ) * inverse;
	return local;
}

/*
================
idEngineLevelLocal::ToObject

For something in the open file, in the space that its block uses
================
*/
levelAffine_t idEngineLevelLocal::ToObject( const levelAffine_t &affine, const idLevelObject &object ) const {
	const levelInstance_t &	instance = instances[ openInstance ];
	levelAffine_t			local = ToLocal( affine, instance.origin, instance.axis );

	if ( object.parent ) {
		const levelItem_t *item = FindItem( &object );
		if ( item ) {
			local = ToLocal( local, item->fileOrigin, item->fileAxis );
		}
	}
	return local;
}

/*
================
idEngineLevelLocal::GetTransform

Whole objects are only scaled with the handles of their box
================
*/
levelTransform_t idEngineLevelLocal::GetTransform() const {
	return creating || ( transform == TRANSFORM_SCALE && mode >= SELECT_MESHES ) ? TRANSFORM_MOVE : transform;
}

/*
================
idEngineLevelLocal::SetTransform
================
*/
void idEngineLevelLocal::SetTransform( levelTransform_t newTransform ) {
	CancelMove();
	transform = newTransform;
}

/*
================
idEngineLevelLocal::GetPivot

A single entity or prefab turns around its origin, everything else around its middle
================
*/
idVec3 idEngineLevelLocal::GetPivot( void ) const {
	if ( moving && turning ) {
		return moveOrigin;
	}
	if ( GetTransform() == TRANSFORM_ROTATE && selection.Num() == 1 && selection[0].kind == SELECT_OBJECTS && !selection[0].object->mesh ) {
		const idLevelObject &object = *selection[0].object;
		if ( object.type != LEVELOBJECT_PREFAB ) {
			const levelItem_t *item = FindItem( &object );
			if ( item ) {
				return item->origin;
			}
		}
		return object.origin * instances[ openInstance ].axis + instances[ openInstance ].origin;
	}
	return GetElementBounds( selection ).GetCenter();
}

/*
================
idEngineLevelLocal::GetCircle

Lines for the handle that turns the selection around an axis
================
*/
void idEngineLevelLocal::GetCircle( const idVec3 &origin, float radius, int axis, idList<idVec3> &list ) {
	list.SetNum( 0, false );
	for ( int i = 0; i < CIRCLE_SEGMENTS; i++ ) {
		for ( int j = 0; j < 2; j++ ) {
			const float	angle = idMath::TWO_PI * ( i + j ) / CIRCLE_SEGMENTS;
			idVec3		point = origin;

			point[ ( axis + 1 ) % 3 ] += idMath::Cos( angle ) * radius;
			point[ ( axis + 2 ) % 3 ] += idMath::Sin( angle ) * radius;
			list.Append( point );
		}
	}
}

/*
================
idEngineLevelLocal::GetViewAxes

The axes that a view has handles for: turning uses those it looks along, everything else those it shows
================
*/
int idEngineLevelLocal::GetViewAxes( const levelView_t &view, bool turn ) {
	const int depth = view.type == LEVELVIEW_TOP ? MOVE_Z : view.type == LEVELVIEW_FRONT ? MOVE_Y : view.type == LEVELVIEW_SIDE ? MOVE_X : 0;

	return depth == 0 ? 7 : turn ? depth : 7 & ~depth;
}

/*
================
idEngineLevelLocal::FindTurnHandle
================
*/
int idEngineLevelLocal::FindTurnHandle( const levelView_t &view, float x, float y ) const {
	const bool		turn = ( GetTransform() == TRANSFORM_ROTATE );
	const int		viewAxes = GetViewAxes( view, turn );
	idList<idVec3>	list;
	idVec3			origin, closest;
	idVec2			position;
	float			size, depth;
	float			best = CIRCLE_PIXELS;
	int				found = 0;

	if ( !GetHandles( view, origin, size ) ) {
		return 0;
	}
	if ( !turn && ToView( view, origin, position, depth ) && ( position - idVec2( x, y ) ).Length() <= CIRCLE_PIXELS ) {
		return MOVE_SCALE | viewAxes;
	}
	for ( int i = 0; i < 3; i++ ) {
		if ( !( viewAxes & ( 1 << i ) ) ) {
			continue;
		}
		if ( turn ) {
			GetCircle( origin, size, i, list );
		} else {
			list.SetNum( 0, false );
			list.Append( origin );
			list.Append( origin );
			list[1][i] += size;
		}
		for ( int j = 0; j < list.Num(); j += 2 ) {
			const float distance = LineDistance( view, x, y, list[j], list[ j + 1 ], closest, depth );
			if ( distance < best ) {
				best = distance;
				found = ( turn ? MOVE_ROTATE : MOVE_SCALE ) | ( 1 << i );
			}
		}
	}
	return found;
}

/*
================
idEngineLevelLocal::GetTurnLines

All handles for turning or scaling, with a color for each line
================
*/
void idEngineLevelLocal::GetTurnLines( const levelView_t &view, idList<idVec3> &list, idList<unsigned int> &colors ) const {
	static const unsigned int	axisColors[3] = { 0xff4848, 0x50d850, 0x5088ff };
	const bool					turn = ( GetTransform() == TRANSFORM_ROTATE );
	const int					viewAxes = GetViewAxes( view, turn );
	idList<idVec3>				part;
	idVec3						origin, forward, right, up;
	float						size;

	list.SetNum( 0, false );
	colors.SetNum( 0, false );
	if ( clip != CLIP_NONE || GetTransform() == TRANSFORM_MOVE || !GetHandles( view, origin, size ) ) {
		return;
	}
	ViewAxis( view, forward, right, up );
	for ( int i = 0; i < 3; i++ ) {
		if ( !( viewAxes & ( 1 << i ) ) ) {
			continue;
		}
		if ( turn ) {
			GetCircle( origin, size, i, part );
		} else {
			idVec3 end = origin;
			end[i] += size;
			part.SetNum( 0, false );
			part.Append( origin );
			part.Append( end );
			// a square at the end
			for ( int j = 0; j < 4; j++ ) {
				static const float signs[5][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
				part.Append( end + ( right * signs[j][0] + up * signs[j][1] ) * size * 0.06f );
				part.Append( end + ( right * signs[ j + 1 ][0] + up * signs[ j + 1 ][1] ) * size * 0.06f );
			}
		}
		list.Append( part );
		while( colors.Num() < list.Num() / 2 ) {
			colors.Append( moving && turning && ( moveAxes & ( 1 << i ) ) ? 0xffffff : axisColors[i] );
		}
	}
}

/*
================
idEngineLevelLocal::GetTurnValue

The angle or the distance from the pivot that is under the mouse
================
*/
bool idEngineLevelLocal::GetTurnValue( const levelView_t &view, float x, float y, float &value ) const {
	const int	axes = moveAxes & 7;
	idVec3		start, dir, point;
	int			axis = 0;

	if ( ( moveAxes & MOVE_SCALE ) && ( axes & ( axes - 1 ) ) ) {
		value = x;		// all axes together
		return true;
	}
	while( !( axes & ( 1 << axis ) ) ) {
		axis++;
	}
	MouseRay( view, x, y, start, dir );
	if ( moveAxes & MOVE_SCALE ) {
		if ( !GetMovePoint( view, x, y, point ) ) {
			return false;
		}
		value = point[ axis ] - moveOrigin[ axis ];
		return true;
	}
	if ( idMath::Fabs( dir[ axis ] ) < 0.02f ) {
		return false;		// the circle is seen from its side
	}
	const float distance = ( moveOrigin[ axis ] - start[ axis ] ) / dir[ axis ];
	if ( distance < 0.0f && view.type == LEVELVIEW_3D ) {
		return false;
	}
	point = start + dir * distance - moveOrigin;
	value = RAD2DEG( atan2f( point[ ( axis + 2 ) % 3 ], point[ ( axis + 1 ) % 3 ] ) );
	return true;
}

/*
================
idEngineLevelLocal::BeginTurn
================
*/
bool idEngineLevelLocal::BeginTurn( const levelView_t &view, float x, float y, int axes ) {
	const idVec3 pivot = GetPivot();

	StartMove();
	turning = true;
	turnAffine.matrix.Identity();
	turnAffine.offset.Zero();
	moveBounds = GetElementBounds( selection );
	moveOrigin = pivot;
	moveAxes = axes;
	moveText = "";
	return GetTurnValue( view, x, y, turnStart );
}

/*
================
idEngineLevelLocal::DragTurn
================
*/
void idEngineLevelLocal::DragTurn( const levelView_t &view, float x, float y, float grid ) {
	levelAffine_t	affine;
	float			value;

	if ( !GetTurnValue( view, x, y, value ) ) {
		return;
	}
	affine.matrix.Identity();
	moveText = "";
	if ( moveAxes & MOVE_ROTATE ) {
		const int	axis = moveAxes & MOVE_X ? 0 : moveAxes & MOVE_Y ? 1 : 2;
		float		angle = idMath::AngleNormalize180( value - turnStart );
		if ( grid > 0.0f ) {
			angle = idMath::Rint( angle / ANGLE_STEP ) * ANGLE_STEP;
		}
		affine.matrix = TurnMatrix( axis, angle );
		if ( angle != 0.0f ) {
			moveText = va( "turned by %g degrees", idMath::Rint( angle * 100.0f ) / 100.0f );
		}
	} else {
		const int	axes = moveAxes & 7;
		const bool	uniform = ( axes & ( axes - 1 ) ) != 0;
		int			largest = -1;

		for ( int i = 0; i < 3; i++ ) {
			if ( ( axes & ( 1 << i ) ) && ( largest == -1 || moveBounds[1][i] - moveBounds[0][i] > moveBounds[1][ largest ] - moveBounds[0][ largest ] ) ) {
				largest = i;
			}
		}
		const float size = moveBounds[1][ largest ] - moveBounds[0][ largest ];
		if ( size < MIN_SCALE_SIZE ) {
			return;		// it's flat in this direction
		}
		float scale = uniform ? idMath::Pow( 2.0f, ( value - turnStart ) / SCALE_PIXELS ) : value / turnStart;
		float newSize = size * scale;
		if ( grid > 0.0f ) {
			newSize = idMath::Rint( newSize / grid ) * grid;
			// one that doesn't fit the grid only changes when the mouse has moved
			if ( idMath::Fabs( size * scale - size ) < grid * 0.5f ) {
				newSize = size;
			}
		}
		newSize = Max( newSize, Max( MIN_SCALE_SIZE, Min( grid, size ) ) );
		scale = newSize / size;
		for ( int i = 0; i < 3; i++ ) {
			if ( axes & ( 1 << i ) ) {
				affine.matrix[i][i] = scale;
			}
		}
		if ( scale != 1.0f ) {
			moveText = va( "scaled to %g%%", idMath::Rint( scale * 1000.0f ) / 10.0f );
		}
	}
	affine.offset = moveOrigin - moveOrigin * affine.matrix;
	SetTurn( affine );
}

/*
================
idEngineLevelLocal::TurnMatrix

Exact for 90 degrees. Uses doubles, because the last digit of a float sine isn't the same on every platform
================
*/
idMat3 idEngineLevelLocal::TurnMatrix( int axis, float degrees ) {
	const double	angle = DEG2RAD( (double)degrees );
	const int		a = ( axis + 1 ) % 3;
	const int		b = ( axis + 2 ) % 3;
	double			s = sin( angle );
	double			c = cos( angle );
	idMat3			matrix;

	if ( fabs( s ) < 1e-7 || fabs( c ) < 1e-7 ) {
		s = rint( s );
		c = rint( c );
	}
	matrix.Identity();
	matrix[a][a] = (float)c;
	matrix[a][b] = (float)s;
	matrix[b][a] = (float)-s;
	matrix[b][b] = (float)c;
	return matrix;
}

/*
================
idEngineLevelLocal::IsTurned
================
*/
bool idEngineLevelLocal::IsTurned( void ) const {
	return turning && turnAffine.matrix != mat3_identity;
}

/*
================
idEngineLevelLocal::SetTurn

Shows the selection as it will be
================
*/
void idEngineLevelLocal::SetTurn( const levelAffine_t &affine ) {
	if ( affine.matrix == turnAffine.matrix ) {
		return;		// the pivot stays the same
	}
	turnAffine = affine;
	const levelInstance_t &	instance = instances[ openInstance ];
	const levelAffine_t		inFile = ToLocal( affine, instance.origin, instance.axis );
	const bool				isTurned = IsTurned();

	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].kind >= SELECT_MESHES ) {
			selection[i].object->turn = isTurned ? inFile.matrix : mat3_identity;
			selection[i].object->drag = isTurned ? inFile.offset : vec3_origin;
		}
	}
	for ( int i = 0; i < draggedMeshes.Num(); i++ ) {
		const levelDraggedMesh_t &	dragged = draggedMeshes[i];
		idMapMesh &					mesh = *dragged.object->mesh;
		const levelAffine_t			local = ToLocal( ToObject( affine, *dragged.object ), mesh.GetOrigin(), mesh.GetAxis() );

		for ( int j = 0; j < dragged.verts.Num(); j++ ) {
			mesh.SetLocalVertex( dragged.verts[j], isTurned ? SnapWhole( dragged.positions[j] * local.matrix + local.offset ) : dragged.positions[j] );
		}
		dragged.object->ClearMeshInfo();
		UpdateModel( dragged.object );
	}
	PlaceInstances();
	UpdateItems();
}

/*
================
idEngineLevelLocal::EndTurn
================
*/
void idEngineLevelLocal::EndTurn( void ) {
	levelAffine_t none;

	none.matrix.Identity();
	none.offset.Zero();
	SetTurn( none );
	turning = false;
	moveText = "";
}

/*
================
idEngineLevelLocal::IsDoor

Only doors need to know how the direction that they open to was turned
================
*/
bool idEngineLevelLocal::IsDoor( const idDict &keys ) {
	const idDict *def = gameEdit->FindEntityDefDict( keys.GetString( "classname" ), false );

	return def && idStr::Icmp( def->GetString( "spawnclass" ), "idDoor" ) == 0;
}

/*
================
idEngineLevelLocal::TurnKeys

The keys of an entity or a prefab after it was turned
================
*/
void idEngineLevelLocal::TurnKeys( const idLevelObject &object, idDict &keys ) const {
	const levelAffine_t	local = ToObject( turnAffine, object );
	const idVec3		origin = SnapWhole( keys.GetVector( "origin" ) * local.matrix + local.offset );
	idMapEntity			entity;
	idStr				text;

	if ( object.type == LEVELOBJECT_PREFAB ) {
		keys.Set( "rotation", MapFile_RotationToString( object.axis * local.matrix ) );
		keys.Delete( "angle" );
	} else {
		entity.epairs = keys;
		entity.Rotate( local.matrix );
		entity.Translate( origin - entity.epairs.GetVector( "origin" ) );
		keys = entity.epairs;
		if ( !IsDoor( keys ) ) {
			keys.Delete( "prefab_rotation" );
			keys.Delete( "angle" );
		}
	}
	MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
	keys.Set( "origin", text );
}

/*
================
idEngineLevelLocal::AddSideEdits

Turns or mirrors the sides of a volume
================
*/
void idEngineLevelLocal::AddSideEdits( idList<levelTextEdit_t> &edits, const idDeclBlock &block, const levelAffine_t &local ) const {
	for ( int i = block.FindValue( "side" ); i != -1; i = block.FindValue( "side", i ) ) {
		const declValue_t &	value = block.GetValue( i );
		float				plane[4];
		levelTextEdit_t		edit;

		if ( !MapFile_ParseFloats( value.value, plane, 4 ) ) {
			continue;
		}
		idVec3 normal = idVec3( plane[0], plane[1], plane[2] ) * local.matrix;
		normal.Normalize();
		for ( int j = 0; j < 3; j++ ) {
			const float rounded = idMath::Rint( normal[j] );
			plane[j] = idMath::Fabs( normal[j] - rounded ) < 0.000001f ? rounded : normal[j];
		}
		plane[3] = SnapWhole( plane[3] - normal * local.offset );
		edit.start = value.valueStart;
		edit.end = value.end;
		MapFile_AppendFloats( edit.text, plane, 4 );
		edits.Append( edit );
	}
}

/*
================
idEngineLevelLocal::AddTurnEdits

For a whole object
================
*/
void idEngineLevelLocal::AddTurnEdits( idList<levelTextEdit_t> &edits, const levelFile_t &file, const idLevelObject &object ) const {
	const idDeclBlock &	block = *object.block;
	const levelAffine_t	local = ToObject( turnAffine, object );
	idStr				text;

	if ( object.type == LEVELOBJECT_MESH ) {
		const idVec3 origin = SnapWhole( object.mesh->GetOrigin() * local.matrix + local.offset );
		MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
		AddValueEdit( edits, file.text, block, "origin", text );
		AddValueEdit( edits, file.text, block, "rotation", MapFile_RotationToString( object.mesh->GetAxis() * local.matrix ) );
	} else if ( object.type == LEVELOBJECT_VOLUME ) {
		AddSideEdits( edits, block, local );
	} else {
		const idDict &	oldKeys = object.entity->epairs;
		idDict			keys = oldKeys;

		TurnKeys( object, keys );
		for ( int i = 0; i < keys.GetNumKeyVals(); i++ ) {
			const idKeyValue *	kv = keys.GetKeyVal( i );
			const idKeyValue *	old = oldKeys.FindKey( kv->GetKey() );
			if ( !old || old->GetValue() != kv->GetValue() ) {
				AddValueEdit( edits, file.text, block, kv->GetKey(), kv->GetValue() );
			}
		}
		const int angle = block.FindValue( "angle" );
		if ( angle != -1 && !keys.FindKey( "angle" ) ) {
			AddRemoveEdit( edits, file.text, block.GetValue( angle ).start, block.GetValue( angle ).end );
		}
	}
}

/*
================
idEngineLevelLocal::Mirror

Around the middle of the selection. The textures of meshes are mirrored with them
================
*/
bool idEngineLevelLocal::Mirror( int axis, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	levelAffine_t			affine;

	CancelMove();
	if ( mode < SELECT_MESHES || selection.Num() == 0 ) {
		error = "Select whole meshes or volumes to mirror them.";
		return false;
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( !selection[i].object->mesh ) {
			error = "Only meshes and volumes can be mirrored.";
			return false;
		}
	}
	const idVec3 center = GetElementBounds( selection ).GetCenter();
	affine.matrix.Identity();
	affine.matrix[ axis ][ axis ] = -1.0f;
	affine.offset = center - center * affine.matrix;

	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < selection.Num(); i++ ) {
		const idLevelObject &	object = *selection[i].object;
		const levelAffine_t		local = ToObject( affine, object );

		if ( object.type == LEVELOBJECT_VOLUME ) {
			AddSideEdits( edits, *object.block, local );
			continue;
		}
		idMapMesh		mesh( *object.mesh );
		const idMat3	matrix = mesh.GetAxis() * local.matrix * mesh.GetAxis().Transpose();

		mesh.SetOrigin( SnapWhole( mesh.GetOrigin() * local.matrix + local.offset ) );
		for ( int j = 0; j < mesh.GetNumVertices(); j++ ) {
			mesh.SetLocalVertex( j, SnapWhole( mesh.GetLocalVertex( j ) * matrix ) );
		}
		for ( int j = 0; j < mesh.GetNumFaces(); j++ ) {
			mapMeshFace_t &face = mesh.EditFace( j );
			for ( int k = 0; k < 2 && !face.unwrapped; k++ ) {
				const idVec3 dir = face.texVec[k].ToVec3() * matrix;
				face.texVec[k].x = dir.x;
				face.texVec[k].y = dir.y;
				face.texVec[k].z = dir.z;
			}
		}
		mesh.FlipFaces();
		mesh.SetShape( "" );
		AddMeshEdit( edits, file, object, mesh );
	}
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}
