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
#include <string.h>

#include "sys/platform.h"
#include "framework/Common.h"
#include "idlib/geometry/Winding.h"

#include "tools/editor/LevelEngine_local.h"

/*
===============================================================================

	The clip tool.

	A line is dragged in a flat view, and the plane that it makes with the direction
	of the view cuts the selection. Whole meshes and volumes lose one side or become
	two, and faces are only divided.

===============================================================================
*/

static const float	CLIP_HANDLE_PIXELS	= 9.0f;
static const double	CLIP_EPSILON		= 0.01;		// what is closer to the plane is on it

/*
================
idEngineLevelLocal::SetClip
================
*/
void idEngineLevelLocal::SetClip( levelClip_t newClip ) {
	CancelMove();
	clip = newClip;
	if ( clip == CLIP_NONE ) {
		hasClipLine = false;
	}
}

/*
================
idEngineLevelLocal::GetClip
================
*/
levelClip_t idEngineLevelLocal::GetClip() const {
	return clip != CLIP_NONE && mode == SELECT_FACES ? CLIP_BOTH : clip;
}

/*
================
idEngineLevelLocal::HasClipLine
================
*/
bool idEngineLevelLocal::HasClipLine() const {
	return hasClipLine;
}

/*
================
idEngineLevelLocal::ClearClipLine
================
*/
void idEngineLevelLocal::ClearClipLine() {
	CancelMove();
	hasClipLine = false;
}

/*
================
idEngineLevelLocal::FindClip

One of the ends of the line, or a new one
================
*/
int idEngineLevelLocal::FindClip( const levelView_t &view, float x, float y ) const {
	if ( view.type == LEVELVIEW_3D ) {
		return 0;
	}
	for ( int i = 0; i < 2 && hasClipLine; i++ ) {
		idVec2	position;
		float	depth;
		if ( ToView( view, clipPoints[i], position, depth ) && ( position - idVec2( x, y ) ).Length() <= CLIP_HANDLE_PIXELS && clipViewType == view.type ) {
			return MOVE_CLIP | ( 1 << i );
		}
	}
	return MOVE_CLIP;
}

/*
================
idEngineLevelLocal::GetClipPoint
================
*/
idVec3 idEngineLevelLocal::GetClipPoint( const levelView_t &view, float x, float y, float grid ) const {
	const idBounds	bounds = GetElementBounds( selection );
	const int		depth = view.type == LEVELVIEW_TOP ? 2 : view.type == LEVELVIEW_FRONT ? 1 : 0;
	idVec3			start, dir;

	MouseRay( view, x, y, start, dir );
	for ( int i = 0; i < 3; i++ ) {
		if ( i == depth ) {
			start[i] = bounds.IsCleared() ? 0.0f : bounds.GetCenter()[i];
		} else {
			start[i] = grid > 0.0f ? idMath::Rint( start[i] / grid ) * grid : SnapWhole( start[i] );
		}
	}
	return start;
}

/*
================
idEngineLevelLocal::BeginClip
================
*/
void idEngineLevelLocal::BeginClip( const levelView_t &view, float x, float y, int axes ) {
	for ( int i = 0; i < 2; i++ ) {
		oldClipPoints[i] = clipPoints[i];
	}
	hadClipLine = hasClipLine;
	oldClipViewType = clipViewType;
	clipViewType = view.type;
	moving = true;
	moveAxes = axes;
	clipStart.Set( x, y );
}

/*
================
idEngineLevelLocal::DragClip
================
*/
void idEngineLevelLocal::DragClip( const levelView_t &view, float x, float y, float grid ) {
	if ( moveAxes & 1 ) {
		clipPoints[0] = GetClipPoint( view, x, y, grid );
	} else {
		if ( !( moveAxes & 2 ) ) {
			clipPoints[0] = GetClipPoint( view, clipStart.x, clipStart.y, grid );
		}
		clipPoints[1] = GetClipPoint( view, x, y, grid );
	}
	hasClipLine = ( clipPoints[0] != clipPoints[1] );
}

/*
================
idEngineLevelLocal::CancelClip
================
*/
void idEngineLevelLocal::CancelClip( void ) {
	for ( int i = 0; i < 2; i++ ) {
		clipPoints[i] = oldClipPoints[i];
	}
	hasClipLine = hadClipLine;
	clipViewType = oldClipViewType;
	moving = false;
}

/*
================
idEngineLevelLocal::GetClipNormal

To the left of the line, in the world
================
*/
idVec3 idEngineLevelLocal::GetClipNormal( void ) const {
	levelView_t	view;
	idVec3		forward, right, up, normal;

	memset( &view, 0, sizeof( view ) );
	view.type = (levelViewType_t)clipViewType;
	ViewAxis( view, forward, right, up );
	normal = ( clipPoints[1] - clipPoints[0] ).Cross( forward );
	normal.Normalize();
	return normal;
}

/*
================
idEngineLevelLocal::GetClipLines

The line, where the plane goes through the selection, and arrows to the sides that stay
================
*/
void idEngineLevelLocal::GetClipLines( const levelView_t &view, idList<idVec3> &list ) const {
	list.SetNum( 0, false );
	if ( !hasClipLine ) {
		return;
	}
	const idVec3	normal = GetClipNormal();
	const idVec3	dir = clipPoints[1] - clipPoints[0];
	const idVec3	middle = ( clipPoints[0] + clipPoints[1] ) * 0.5f;
	const float		size = 40.0f * UnitsPerPixel( view, middle );
	idBounds		bounds = GetElementBounds( selection );

	list.Append( clipPoints[0] );
	list.Append( clipPoints[1] );
	for ( int i = -1; i <= 1; i += 2 ) {
		if ( ( i == 1 && GetClip() == CLIP_RIGHT ) || ( i == -1 && GetClip() == CLIP_LEFT ) || mode == SELECT_FACES ) {
			continue;
		}
		idVec3 side = dir;
		side.Normalize();
		const idVec3 end = middle + normal * ( size * i );
		list.Append( middle );
		list.Append( end );
		for ( int j = -1; j <= 1; j += 2 ) {
			list.Append( end );
			list.Append( end - normal * ( size * 0.25f * i ) + side * ( size * 0.15f * j ) );
		}
	}
	if ( bounds.IsCleared() ) {
		return;
	}
	idWinding winding( normal, normal * clipPoints[0] );
	bool isInside = true;
	bounds.ExpandSelf( 1.0f );
	for ( int i = 0; i < 6 && isInside; i++ ) {
		idPlane plane( 0.0f, 0.0f, 0.0f, 0.0f );
		plane[ i % 3 ] = i < 3 ? 1.0f : -1.0f;
		plane[3] = i < 3 ? -bounds[0][ i % 3 ] : bounds[1][ i % 3 ];
		isInside = winding.ClipInPlace( plane );
	}
	for ( int i = 0; i < winding.GetNumPoints() && isInside; i++ ) {
		list.Append( winding[i].ToVec3() );
		list.Append( winding[ ( i + 1 ) % winding.GetNumPoints() ].ToVec3() );
	}
}

/*
================
idEngineLevelLocal::ClipVolume

Returns the text of the block with only what is on one side, which is 1 or -1 for the plane. Sides that aren't needed
anymore are removed. Returns false if the plane doesn't go through the volume
================
*/
bool idEngineLevelLocal::ClipVolume( const idStr &text, const idList<levelTextEdit_t> &oldEdits, const idLevelObject &object, const double plane[4], int side, idStr &result ) const {
	const idDeclBlock &		block = *object.block;
	const idMapMesh &		mesh = *object.mesh;
	idList<levelTextEdit_t>	edits;
	bool					front = false, back = false;
	bool					added = false;
	int						last = -1;
	float					newSide[4];
	idStr					newText;

	const auto distance = [&mesh, plane, side]( int vert ) {
		const idVec3 v = mesh.GetVertex( vert );
		return ( plane[0] * v.x + plane[1] * v.y + plane[2] * v.z + plane[3] ) * side;
	};
	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		front |= ( distance( i ) > CLIP_EPSILON );
		back |= ( distance( i ) < -CLIP_EPSILON );
	}
	if ( !front || !back ) {
		return false;
	}
	// it may not have an id yet
	for ( int i = 0; i < oldEdits.Num(); i++ ) {
		if ( oldEdits[i].start >= block.GetStart() && oldEdits[i].end <= block.GetEnd() ) {
			edits.Append( oldEdits[i] );
		}
	}
	// the sides of a volume look outward
	for ( int i = 0; i < 4; i++ ) {
		newSide[i] = SnapWhole( (float)( plane[i] * -side ) );
	}
	MapFile_AppendFloats( newText, newSide, 4 );
	for ( int i = block.FindValue( "side" ); i != -1; i = block.FindValue( "side", i ) ) {
		const declValue_t &	value = block.GetValue( i );
		float				old[4];
		bool				isNeeded = false;
		levelTextEdit_t		edit;

		if ( !MapFile_ParseFloats( value.value, old, 4 ) ) {
			continue;
		}
		last = i;
		for ( int j = 0; j < mesh.GetNumVertices() && !isNeeded; j++ ) {
			isNeeded = ( idMath::Fabs( mesh.GetVertex( j ) * idVec3( old[0], old[1], old[2] ) + old[3] ) < 0.05f && distance( j ) > CLIP_EPSILON );
		}
		if ( isNeeded ) {
			continue;
		}
		if ( added ) {
			AddRemoveEdit( edits, text, value.start, value.end );
			continue;
		}
		edit.start = value.valueStart;
		edit.end = value.end;
		edit.text = newText;
		edits.Append( edit );
		added = true;
	}
	if ( !added && last != -1 ) {
		levelTextEdit_t	edit;
		idStr			indent;

		LineIndent( text, block.GetValue( last ).start, indent );
		edit.start = edit.end = block.GetValue( last ).end;
		edit.text = "\n" + indent + "side\t" + newText;
		UseLineEnds( edit.text, text );
		edits.Append( edit );
	}
	result = ApplyEdits( text, edits, block.GetStart(), block.GetEnd() );
	return true;
}

/*
================
idEngineLevelLocal::Clip
================
*/
bool idEngineLevelLocal::Clip( idLevelEditVisitor &visitor ) {
	const levelInstance_t &	instance = instances[ openInstance ];
	const levelFile_t &		file = *files[ instance.file ];
	const levelClip_t		keep = GetClip();
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idList<idLevelObject *>	objects;
	idList<int>				parts;
	idList<int>				copied;				// the edits that a second block comes after
	idStr					copies;
	bool					found = false;

	CancelMove();
	error = "";
	if ( !hasClipLine ) {
		error = "Drag a line in one of the 2D views first.";
		return false;
	}
	if ( mode == SELECT_CORNERS || mode == SELECT_EDGES ) {
		error = "Select whole meshes to clip them, or faces to cut only those.";
		return false;
	}

	// three points on the plane
	const idVec3	line = clipPoints[1] - clipPoints[0];
	const idVec3	points[3] = { clipPoints[0], clipPoints[1], clipPoints[0] + line.Cross( GetClipNormal() ) };

	const auto getPlane = [this, &instance, &points]( const idLevelObject &object, bool inMesh, double plane[4] ) {
		const levelItem_t *	item = object.parent ? FindItem( &object ) : NULL;
		idVec3				local[3];
		double				a[3], b[3];

		for ( int i = 0; i < 3; i++ ) {
			local[i] = ( points[i] - instance.origin ) * instance.axis.Transpose();
			if ( item ) {
				local[i] = ( local[i] - item->fileOrigin ) * item->fileAxis.Transpose();
			}
			if ( inMesh ) {
				local[i] = ( local[i] - object.mesh->GetOrigin() ) * object.mesh->GetAxis().Transpose();
			}
		}
		for ( int i = 0; i < 3; i++ ) {
			a[i] = (double)local[2][i] - local[0][i];
			b[i] = (double)local[1][i] - local[0][i];
		}
		for ( int i = 0; i < 3; i++ ) {
			plane[i] = a[ ( i + 1 ) % 3 ] * b[ ( i + 2 ) % 3 ] - a[ ( i + 2 ) % 3 ] * b[ ( i + 1 ) % 3 ];
		}
		const double length = sqrt( plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2] );
		plane[3] = 0.0;
		for ( int i = 0; i < 3; i++ ) {
			plane[i] /= length;
			plane[3] -= plane[i] * local[0][i];
		}
	};

	AddIdEdits( edits, file.text, *file.block, hash, ids );
	if ( mode == SELECT_FACES ) {
		newElements.Clear();
		for ( int i = 0; i < selection.Num(); i++ ) {
			idLevelObject *	object;
			double			plane[4];

			if ( !GetSelectedParts( i, object, parts ) ) {
				continue;
			}
			idMapMesh	mesh( *object->mesh );
			idMeshTools	tools( mesh );
			idList<int>	numbers;

			for ( int j = 0; j < parts.Num(); j++ ) {
				numbers.Append( mesh.GetFace( parts[j] ).number );
			}
			const int numFaces = mesh.GetNumFaces();
			getPlane( *object, true, plane );
			if ( !tools.CutPlane( plane, parts ) ) {
				// others can be crossed by the line
				error = tools.GetError();
				continue;
			}
			mesh.SetShape( "" );
			AddMeshEdit( edits, file, *object, mesh );
			for ( int j = numFaces; j < mesh.GetNumFaces(); j++ ) {
				numbers.Append( mesh.GetFace( j ).number );
			}
			for ( int j = 0; j < numbers.Num(); j++ ) {
				AddNewElement( mesh, SELECT_FACES, numbers[j] );
			}
			found = true;
		}
		if ( !found ) {
			newElements.Clear();
			if ( error.Length() == 0 ) {
				error = "Select faces to cut them.";
			}
			return false;
		}
		error = "";
		hasClipLine = false;
		return VisitEdits( edits, instance.file, visitor );
	}

	for ( int i = 0; i < file.objects.Num(); i++ ) {
		idLevelObject *object = file.objects[i];
		for ( int j = 0; j < selection.Num() && object->mesh; j++ ) {
			if ( selection[j].object == object || selection[j].object == object->parent ) {
				objects.AddUnique( object );
			}
		}
	}
	idStrList kept;
	for ( int i = 0; i < objects.Num(); i++ ) {
		const idLevelObject &	object = *objects[i];
		double					plane[4];
		idStr					texts[2];

		if ( object.type == LEVELOBJECT_VOLUME ) {
			levelTextEdit_t edit;

			getPlane( object, false, plane );
			if ( !ClipVolume( file.text, edits, object, plane, keep == CLIP_RIGHT ? -1 : 1, edit.text ) ) {
				continue;
			}
			if ( keep == CLIP_BOTH ) {
				ClipVolume( file.text, edits, object, plane, -1, texts[1] );
			}
			edit.start = object.block->GetStart();
			edit.end = object.block->GetEnd();
			RemoveEditsInside( edits, edit.start, edit.end );
			edits.Append( edit );
		} else {
			idMapMesh	mesh( *object.mesh );
			idMeshTools	tools( mesh );
			bool		front = false, back = false;

			getPlane( object, true, plane );
			for ( int j = 0; j < mesh.GetNumVertices(); j++ ) {
				const idVec3 &	v = mesh.GetLocalVertex( j );
				const double	distance = plane[0] * v.x + plane[1] * v.y + plane[2] * v.z + plane[3];
				front |= ( distance > CLIP_EPSILON );
				back |= ( distance < -CLIP_EPSILON );
			}
			if ( !front || !back ) {
				continue;
			}
			// a mesh that already has edges all along the plane isn't cut, but still loses a side
			if ( !tools.CutPlane( plane, parts ) && !tools.IsUncut() ) {
				error = tools.GetError();
				return false;
			}
			mesh.SetShape( "" );
			for ( int j = 0; j < 2; j++ ) {
				const bool isRight = ( j == 1 || keep == CLIP_RIGHT );
				idMapMesh	half( mesh );
				idMeshTools	halfTools( half );
				double		halfPlane[4];

				if ( j == 1 && keep != CLIP_BOTH ) {
					break;
				}
				for ( int k = 0; k < 4; k++ ) {
					halfPlane[k] = isRight ? -plane[k] : plane[k];
				}
				if ( !halfTools.KeepSide( halfPlane ) ) {
					error = halfTools.GetError();
					return false;
				}
				if ( j == 0 ) {
					AddMeshEdit( edits, file, object, half );
				} else {
					idList<levelTextEdit_t> unused;
					AddMeshEdit( unused, file, object, half );
					texts[1] = unused[0].text;
				}
			}
		}
		found = true;
		if ( keep == CLIP_BOTH ) {
			copied.Append( edits.Num() - 1 );
			copies += texts[1] + "\n";
			if ( !object.parent || mode == SELECT_MESHES ) {
				kept.Append( object.block->GetString( "id" ) );
			} else {
				kept.Append( "" );
			}
		}
	}
	if ( !found ) {
		error = objects.Num() ? "The line doesn't cross what is selected." : "Only meshes and volumes can be clipped.";
		return false;
	}
	if ( keep == CLIP_BOTH ) {
		idStrList results;

		if ( !RenewBlocks( copies, results ) || results.Num() != copied.Num() ) {
			error = "This couldn't be divided.";
			newIds.Clear();
			return false;
		}
		const idStrList renewed = newIds;
		newIds.Clear();
		for ( int i = 0; i < copied.Num(); i++ ) {
			levelTextEdit_t &	edit = edits[ copied[i] ];
			idStr				indent;

			LineIndent( file.text, edit.start, indent );
			results[i] = "\n" + indent + results[i];
			UseLineEnds( results[i], file.text );
			edit.text += results[i];
			// the parts of an entity aren't selected with it
			if ( kept[i].Length() ) {
				newIds.Append( kept[i] );
				newIds.Append( renewed[i] );
			}
		}
	}
	hasClipLine = false;
	return VisitEdits( edits, instance.file, visitor );
}
