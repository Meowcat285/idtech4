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


#include <algorithm>
#include <vector>

#include "sys/platform.h"
#include "framework/Common.h"
#include "idlib/geometry/Winding.h"
#include "renderer/tr_local.h"

#include "tools/editor/LevelEngine_local.h"

static const float		CORNER_PIXELS			= 9.0f;		// how far the mouse can be away
static const float		EDGE_PIXELS				= 7.0f;
static const float		HANDLE_PIXELS			= 7.0f;
static const float		HANDLE_LENGTH			= 80.0f;
static const float		HANDLE_PLANE_START		= 0.25f;	// the squares that move along two axes
static const float		HANDLE_PLANE_END		= 0.45f;
static const float		NEAR_DEPTH				= 1.0f;
static const float		FLAT_VIEW_DEPTH			= 65536.0f;
static const float		MAX_MOVE				= 65536.0f;
static const float		LINE_OFFSET				= 0.004f;	// how much closer a line is than the surface below it

static const unsigned int	COLOR_MESH			= 0xb4b8c0;
static const unsigned int	COLOR_PREFAB		= 0x8a94a4;
static const unsigned int	COLOR_SWITCHABLE	= 0xb878d8;	// prefabs that scripts can disable
static const unsigned int	COLOR_OUTSIDE		= 0x4c5058;	// can't be selected
static const unsigned int	COLOR_VOLUME		= 0xc87832;
static const unsigned int	COLOR_SELECTED		= 0xffb428;
static const unsigned int	COLOR_HOVER			= 0x5ac8ff;
static const unsigned int	COLOR_CORNER		= 0x7890b0;
static const unsigned int	COLOR_LIGHT			= 0xc8b464;	// how far a light shines
static const unsigned int	COLOR_TARGET		= 0x4a7a54;
static const unsigned int	COLOR_TARGET_SELECTED = 0x78dc8c;

static const int			boxLines[12][2]		= { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };

/*
================
ToColor
================
*/
static idVec4 ToColor( unsigned int color, float alpha = 1.0f ) {
	return idVec4( ( ( color >> 16 ) & 255 ) / 255.0f, ( ( color >> 8 ) & 255 ) / 255.0f, ( color & 255 ) / 255.0f, alpha );
}

/*
================
FromColor
================
*/
static unsigned int FromColor( const idVec3 &color ) {
	unsigned int result = 0;

	for ( int i = 0; i < 3; i++ ) {
		result = ( result << 8 ) | idMath::ClampInt( 0, 255, idMath::Ftoi( color[i] * 255.0f ) );
	}
	return result;
}

/*
================
MakeElement
================
*/
static levelElement_t MakeElement( selectMode_t kind, idLevelObject *object, int a = -1, int b = -1 ) {
	levelElement_t element;

	element.kind = kind;
	element.object = object;
	element.a = a;
	element.b = b;
	return element;
}

/*
================
FindElement
================
*/
static int FindElement( const idList<levelElement_t> &list, const levelElement_t &element ) {
	for ( int i = 0; i < list.Num(); i++ ) {
		if ( list[i].object == element.object && list[i].kind == element.kind && list[i].a == element.a && list[i].b == element.b ) {
			return i;
		}
	}
	return -1;
}

/*
===============================================================================

	Views

===============================================================================
*/

/*
================
idEngineLevelLocal::ViewAxis
================
*/
void idEngineLevelLocal::ViewAxis( const levelView_t &view, idVec3 &forward, idVec3 &right, idVec3 &up ) {
	switch ( view.type ) {
		case LEVELVIEW_TOP:
			forward.Set( 0, 0, -1 );
			right.Set( 1, 0, 0 );
			up.Set( 0, 1, 0 );
			break;
		case LEVELVIEW_FRONT:
			forward.Set( 0, 1, 0 );
			right.Set( 1, 0, 0 );
			up.Set( 0, 0, 1 );
			break;
		case LEVELVIEW_SIDE:
			forward.Set( -1, 0, 0 );
			right.Set( 0, 1, 0 );
			up.Set( 0, 0, 1 );
			break;
		default: {
			const idMat3 axis = idAngles( view.pitch, view.yaw, 0.0f ).ToMat3();
			forward = axis[0];
			right = -axis[1];
			up = axis[2];
			break;
		}
	}
}

/*
================
FocalLength

Of the 3D view, in pixels
================
*/
static float FocalLength( const levelView_t &view ) {
	return view.width * 0.5f / idMath::Tan( DEG2RAD( view.fov ) * 0.5f );
}

/*
================
idEngineLevelLocal::MouseRay
================
*/
void idEngineLevelLocal::MouseRay( const levelView_t &view, float x, float y, idVec3 &start, idVec3 &dir ) {
	const idVec3	origin( view.origin[0], view.origin[1], view.origin[2] );
	idVec3			forward, right, up;

	ViewAxis( view, forward, right, up );
	x -= view.width * 0.5f;
	y = view.height * 0.5f - y;
	if ( view.type == LEVELVIEW_3D ) {
		start = origin;
		dir = forward * FocalLength( view ) + right * x + up * y;
		dir.Normalize();
	} else {
		start = origin + ( right * x + up * y ) / view.scale;
		// from outside of the level
		start += forward * ( -FLAT_VIEW_DEPTH - start * forward );
		dir = forward;
	}
}

/*
================
idEngineLevelLocal::ToView
================
*/
bool idEngineLevelLocal::ToView( const levelView_t &view, const idVec3 &position, idVec2 &result, float &depth ) {
	const idVec3	offset = position - idVec3( view.origin[0], view.origin[1], view.origin[2] );
	idVec3			forward, right, up;
	float			scale = view.scale;

	ViewAxis( view, forward, right, up );
	depth = offset * forward;
	if ( view.type == LEVELVIEW_3D ) {
		if ( depth < NEAR_DEPTH * 0.99f ) {
			return false;
		}
		scale = FocalLength( view ) / depth;
	}
	result.x = view.width * 0.5f + ( offset * right ) * scale;
	result.y = view.height * 0.5f - ( offset * up ) * scale;
	return true;
}

/*
================
idEngineLevelLocal::LineToView

Returns false if the line is behind the camera or beside the view
================
*/
bool idEngineLevelLocal::LineToView( const levelView_t &view, const idVec3 &start, const idVec3 &end, idVec2 &a, idVec2 &b, float &depthA, float &depthB ) {
	const idVec3	origin( view.origin[0], view.origin[1], view.origin[2] );
	idVec3			forward, right, up, p1 = start, p2 = end;

	if ( view.type == LEVELVIEW_3D ) {
		ViewAxis( view, forward, right, up );
		const float d1 = ( start - origin ) * forward - NEAR_DEPTH;
		const float d2 = ( end - origin ) * forward - NEAR_DEPTH;
		if ( d1 < 0.0f && d2 < 0.0f ) {
			return false;
		}
		if ( d1 < 0.0f ) {
			p1 = start + ( end - start ) * ( d1 / ( d1 - d2 ) );
		} else if ( d2 < 0.0f ) {
			p2 = start + ( end - start ) * ( d1 / ( d1 - d2 ) );
		}
	}
	if ( !ToView( view, p1, a, depthA ) || !ToView( view, p2, b, depthB ) ) {
		return false;
	}
	return Max( a.x, b.x ) >= -16.0f && Min( a.x, b.x ) <= view.width + 16.0f && Max( a.y, b.y ) >= -16.0f && Min( a.y, b.y ) <= view.height + 16.0f;
}

/*
================
idEngineLevelLocal::LineDistance

How far a line is away from the mouse, and its closest point
================
*/
float idEngineLevelLocal::LineDistance( const levelView_t &view, float x, float y, const idVec3 &start, const idVec3 &end, idVec3 &closest, float &depth ) {
	const idVec2	mouse( x, y );
	idVec3			rayStart, rayDir, forward, right, up;
	idVec2			a, b;
	float			depthA, depthB;

	if ( !LineToView( view, start, end, a, b, depthA, depthB ) ) {
		return idMath::INFINITY;
	}
	const idVec2	line = b - a;
	const float		length = line * line;
	float			f = length > 0.0001f ? idMath::ClampFloat( 0.0f, 1.0f, ( ( mouse - a ) * line ) / length ) : 0.0f;
	const idVec2	onLine = a + line * f;

	// in the picture, what is farther away is shorter
	if ( view.type == LEVELVIEW_3D ) {
		depth = 1.0f / ( ( 1.0f - f ) / depthA + f / depthB );
	} else {
		depth = depthA + ( depthB - depthA ) * f;
	}
	MouseRay( view, onLine.x, onLine.y, rayStart, rayDir );
	ViewAxis( view, forward, right, up );
	const idVec3 origin( view.origin[0], view.origin[1], view.origin[2] );
	closest = rayStart + rayDir * ( ( depth - ( rayStart - origin ) * forward ) / ( rayDir * forward ) );
	return ( mouse - onLine ).Length();
}

/*
================
idEngineLevelLocal::UnitsPerPixel
================
*/
float idEngineLevelLocal::UnitsPerPixel( const levelView_t &view, const idVec3 &position ) {
	idVec2	result;
	float	depth;

	if ( view.type != LEVELVIEW_3D ) {
		return 1.0f / view.scale;
	}
	ToView( view, position, result, depth );
	return Max( depth, NEAR_DEPTH ) / FocalLength( view );
}

/*
================
idEngineLevelLocal::GetViewPosition
================
*/
bool idEngineLevelLocal::GetViewPosition( const levelView_t &view, const float position[3], float &x, float &y ) const {
	idVec2	result;
	float	depth;

	if ( !ToView( view, idVec3( position[0], position[1], position[2] ), result, depth ) ) {
		return false;
	}
	x = result.x;
	y = result.y;
	return true;
}

/*
===============================================================================

	What is under the mouse

===============================================================================
*/

/*
================
idEngineLevelLocal::IsBox

An entity that is only a point
================
*/
bool idEngineLevelLocal::IsBox( const levelItem_t &item ) {
	return item.object->entity && !item.renderEntity.hModel && item.object->block->NumBlocks() == 0;
}

/*
================
idEngineLevelLocal::IsWire

A mesh or volume that isn't drawn, so that only its edges can be seen
================
*/
bool idEngineLevelLocal::IsWire( const levelItem_t &item ) {
	return item.object->mesh && !item.object->IsVisible();
}

/*
================
idEngineLevelLocal::GetItemLines

Two points for each line
================
*/
void idEngineLevelLocal::GetItemLines( const levelItem_t &item, idList<idVec3> &list ) {
	list.SetNum( 0, false );
	if ( item.object->mesh ) {
		const idList<levelMeshEdge_t> &edges = item.object->GetEdges();
		for ( int i = 0; i < edges.Num(); i++ ) {
			list.Append( item.object->mesh->GetVertex( edges[i].v1 ) * item.axis + item.origin );
			list.Append( item.object->mesh->GetVertex( edges[i].v2 ) * item.axis + item.origin );
		}
	} else if ( item.object->block->NumBlocks() == 0 ) {
		idVec3 corners[8];
		item.bounds.ToPoints( corners );
		for ( int i = 0; i < 12; i++ ) {
			list.Append( corners[ boxLines[i][0] ] * item.axis + item.origin );
			list.Append( corners[ boxLines[i][1] ] * item.axis + item.origin );
		}
	}
}

/*
================
idEngineLevelLocal::TraceItem

Only what is drawn, from its front. With special, also faces that aren't drawn in the game
================
*/
bool idEngineLevelLocal::TraceItem( const levelItem_t &item, const idVec3 &start, const idVec3 &dir, bool special, float &distance, int &face ) const {
	const idMat3	toLocal = item.axis.Transpose();
	const idVec3	localStart = ( start - item.origin ) * toLocal;
	const idVec3	localDir = dir * toLocal;
	float			boxDistance;

	face = -1;
	if ( item.isPreview ) {
		return false;
	}
	if ( item.object->mesh ) {
		if ( ( !special && !item.object->IsVisible() ) || !item.object->GetMeshBounds().Expand( 1.0f ).LineIntersection( localStart, localStart + localDir * ( FLAT_VIEW_DEPTH * 2.0f ) ) ) {
			return false;
		}
		const idMapMesh &mesh = *item.object->mesh;
		const idList<levelTriangle_t> &triangles = item.object->GetTriangles();

		distance = idMath::INFINITY;
		for ( int i = 0; i < triangles.Num(); i++ ) {
			const levelTriangle_t &triangle = triangles[i];

			if ( !special && !item.object->IsFaceVisible( triangle.face ) ) {
				continue;
			}
			const idVec3 a = mesh.GetVertex( triangle.verts[0] );
			const idVec3 ab = mesh.GetVertex( triangle.verts[1] ) - a;
			const idVec3 ac = mesh.GetVertex( triangle.verts[2] ) - a;
			const idVec3 p = localDir.Cross( ac );
			const float det = ab * p;
			if ( det <= 1e-6f ) {
				continue;		// seen from behind
			}
			const idVec3 toStart = localStart - a;
			const float u = toStart * p;
			const idVec3 q = toStart.Cross( ab );
			const float v = localDir * q;
			const float d = ( ac * q ) / det;
			if ( u < 0.0f || v < 0.0f || u + v > det || d <= 0.0f || d >= distance ) {
				continue;
			}
			distance = d;
			face = triangle.face;
		}
		return face != -1;
	}

	if ( item.object->block->NumBlocks() || !item.bounds.RayIntersection( localStart, localDir, boxDistance ) || boxDistance <= 0.0f ) {
		return false;
	}
	distance = boxDistance;
	if ( item.entityHandle != -1 && item.renderEntity.hModel ) {
		modelTrace_t	trace;
		const float		length = FLAT_VIEW_DEPTH * 2.0f;

		if ( !world->ModelTrace( trace, item.entityHandle, start, start + dir * length, 0.0f ) ) {
			return false;
		}
		distance = trace.fraction * length;
	}
	return true;
}

/*
================
idEngineLevelLocal::IsHidden

If something is in front of this position in the 3D view
================
*/
bool idEngineLevelLocal::IsHidden( const levelView_t &view, const idVec3 &position ) const {
	const idVec3	start( view.origin[0], view.origin[1], view.origin[2] );
	idVec3			dir = position - start;
	const float		length = dir.Normalize();
	float			distance;
	int				face;

	if ( view.type != LEVELVIEW_3D ) {
		return false;
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( TraceItem( *items[i], start, dir, false, distance, face ) && distance < length - Max( 0.5f, length * 0.002f ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::FindItem

Where an object of the open file is
================
*/
const levelItem_t *idEngineLevelLocal::FindItem( const idLevelObject *object ) const {
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->object == object && items[i]->instance == openInstance ) {
			return items[i];
		}
	}
	return NULL;
}

/*
================
idEngineLevelLocal::SelectableObject

What a click on this item is for, or NULL if it can't be selected
================
*/
idLevelObject *idEngineLevelLocal::SelectableObject( const levelItem_t &item ) const {
	const levelInstance_t &instance = instances[ item.instance ];

	if ( item.isPreview || item.locked ) {
		return NULL;
	}
	if ( mode == SELECT_OBJECTS ) {
		return !instance.isOpen ? instance.selectable : item.object->parent ? item.object->parent : item.object;
	}
	if ( !instance.isOpen || !item.object->mesh || ( mode != SELECT_MESHES && item.object->type != LEVELOBJECT_MESH ) ) {
		return NULL;
	}
	return item.object;
}

/*
================
AddHit

Keeps the list in order, and only the best hit of each element
================
*/
static void AddHit( idList<levelHit_t> &hits, const levelElement_t &element, float distance, float depth, bool byDistance ) {
	levelHit_t	hit;
	int			i;

	hit.element = element;
	hit.distance = distance;
	hit.depth = depth;
	const auto isBefore = [byDistance]( const levelHit_t &a, const levelHit_t &b ) {
		if ( byDistance && idMath::Fabs( a.distance - b.distance ) > 0.5f ) {
			return a.distance < b.distance;
		}
		return a.depth < b.depth;
	};
	for ( i = 0; i < hits.Num(); i++ ) {
		if ( hits[i].element.object == element.object && hits[i].element.a == element.a && hits[i].element.b == element.b ) {
			if ( !isBefore( hit, hits[i] ) ) {
				return;
			}
			hits.RemoveIndex( i );
			break;
		}
	}
	for ( i = 0; i < hits.Num() && !isBefore( hit, hits[i] ); i++ ) {
	}
	hits.Insert( hit, i );
}

/*
================
idEngineLevelLocal::Pick

Finds everything under the mouse, the first one is what a click selects
================
*/
void idEngineLevelLocal::Pick( const levelView_t &view, float x, float y, idList<levelHit_t> &hits, bool &inPrefab ) const {
	const bool		isFlat = ( view.type != LEVELVIEW_3D );
	const idVec3	origin( view.origin[0], view.origin[1], view.origin[2] );
	idVec3			start, dir, forward, right, up, closest;
	float			nearest = idMath::INFINITY;
	bool			nearestInPrefab = false;
	bool			nearestBlocks = false;
	idList<idVec3>	list;

	MouseRay( view, x, y, start, dir );
	ViewAxis( view, forward, right, up );
	hits.SetNum( 0, false );
	inPrefab = false;

	// what is drawn. In a flat view, everything whole has only its lines
	for ( int i = 0; i < items.Num() && ( !isFlat || mode == SELECT_FACES ); i++ ) {
		float	distance;
		int		face;

		// what is behind something that is locked can be selected
		if ( items[i]->locked || !TraceItem( *items[i], start, dir, view.showSpecial, distance, face ) ) {
			continue;
		}
		idLevelObject *	object = SelectableObject( *items[i] );
		const float		depth = ( start + dir * distance - origin ) * forward;
		if ( depth < nearest ) {
			nearest = depth;
			nearestInPrefab = ( instances[ items[i]->instance ].selectable != NULL );
			nearestBlocks = ( object == NULL );
		}
		if ( object && mode >= SELECT_FACES ) {
			AddHit( hits, MakeElement( mode, object, mode == SELECT_FACES ? face : -1 ), 0.0f, depth, false );
		}
	}
	if ( nearestBlocks && mode >= SELECT_FACES && !isFlat ) {
		hits.SetNum( 0, false );
		inPrefab = nearestInPrefab;
	}

	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &	item = *items[i];
		idLevelObject *		object = SelectableObject( item );
		float				depth;

		if ( mode == SELECT_CORNERS && object ) {
			for ( int j = 0; j < object->mesh->GetNumVertices(); j++ ) {
				const idVec3 position = object->mesh->GetVertex( j ) * item.axis + item.origin;
				idVec2 result;
				if ( ToView( view, position, result, depth ) ) {
					const float distance = ( result - idVec2( x, y ) ).Length();
					if ( distance <= CORNER_PIXELS && !IsHidden( view, position ) ) {
						AddHit( hits, MakeElement( mode, object, j ), distance, depth, true );
					}
				}
			}
		} else if ( mode == SELECT_EDGES && object ) {
			const idList<levelMeshEdge_t> &edges = object->GetEdges();
			for ( int j = 0; j < edges.Num(); j++ ) {
				const float distance = LineDistance( view, x, y, object->mesh->GetVertex( edges[j].v1 ) * item.axis + item.origin,
															object->mesh->GetVertex( edges[j].v2 ) * item.axis + item.origin, closest, depth );
				if ( distance <= EDGE_PIXELS && !IsHidden( view, closest ) ) {
					AddHit( hits, MakeElement( mode, object, edges[j].v1, edges[j].v2 ), distance, depth, true );
				}
			}
		} else if ( mode >= SELECT_MESHES && !item.locked && ( object || isFlat ) && ( isFlat || IsWire( item ) ) ) {
			GetItemLines( item, list );
			for ( int j = 0; j < list.Num(); j += 2 ) {
				const float distance = LineDistance( view, x, y, list[j], list[ j + 1 ], closest, depth );
				if ( distance > EDGE_PIXELS || ( !isFlat && depth > nearest + 1.0f ) ) {
					continue;
				}
				if ( object ) {
					AddHit( hits, MakeElement( mode, object ), isFlat ? distance : 0.0f, depth, isFlat );
				} else {
					nearestInPrefab |= ( instances[ item.instance ].selectable != NULL );
				}
			}
		}
	}
	if ( hits.Num() == 0 && nearestInPrefab ) {
		inPrefab = true;
	}
}

/*
================
idEngineLevelLocal::AddStacked

The corners and edges that are exactly behind these ones in a flat view, so that a wall can be moved from the top
================
*/
void idEngineLevelLocal::AddStacked( const levelView_t &view, idList<levelElement_t> &elements ) const {
	const int num = elements.Num();

	for ( int i = 0; i < num && view.type != LEVELVIEW_3D; i++ ) {
		const levelElement_t	element = elements[i];
		const levelItem_t *		item = FindItem( element.object );
		idVec2					a, b;
		float					depth;

		if ( element.kind > SELECT_EDGES || !item ) {
			continue;
		}
		const auto position = [&]( int vertex ) {
			idVec2 result;
			ToView( view, element.object->mesh->GetVertex( vertex ) * item->axis + item->origin, result, depth );
			return result;
		};
		a = position( element.a );
		if ( element.kind == SELECT_CORNERS ) {
			for ( int j = 0; j < element.object->mesh->GetNumVertices(); j++ ) {
				const levelElement_t other = MakeElement( SELECT_CORNERS, element.object, j );
				if ( position( j ).Compare( a, 0.1f ) && FindElement( elements, other ) == -1 ) {
					elements.Append( other );
				}
			}
			continue;
		}
		b = position( element.b );
		const idList<levelMeshEdge_t> &edges = element.object->GetEdges();
		for ( int j = 0; j < edges.Num(); j++ ) {
			const levelElement_t	other = MakeElement( SELECT_EDGES, element.object, edges[j].v1, edges[j].v2 );
			const idVec2			c = position( edges[j].v1 );
			const idVec2			d = position( edges[j].v2 );
			if ( ( ( c.Compare( a, 0.1f ) && d.Compare( b, 0.1f ) ) || ( c.Compare( b, 0.1f ) && d.Compare( a, 0.1f ) ) ) && FindElement( elements, other ) == -1 ) {
				elements.Append( other );
			}
		}
	}
}

/*
===============================================================================

	Selection

===============================================================================
*/

/*
================
idEngineLevelLocal::ChangeSelection
================
*/
void idEngineLevelLocal::ChangeSelection( const idList<levelElement_t> &elements, selectChange_t change ) {
	CancelMove();
	ClearInside();
	if ( change == CHANGE_SELECT ) {
		selection = elements;
		return;
	}
	for ( int i = 0; i < elements.Num(); i++ ) {
		const int index = FindElement( selection, elements[i] );
		if ( change == CHANGE_ADD && index == -1 ) {
			selection.Append( elements[i] );
		} else if ( change == CHANGE_REMOVE && index != -1 ) {
			selection.RemoveIndex( index );
		}
	}
}

/*
================
idEngineLevelLocal::CheckElements

Removes what isn't in the open file anymore, or is hidden or locked
================
*/
void idEngineLevelLocal::CheckElements( idList<levelElement_t> &list ) const {
	const idList<idLevelObject *> &objects = files[ instances[ openInstance ].file ]->objects;

	for ( int i = list.Num() - 1; i >= 0; i-- ) {
		const levelElement_t &	element = list[i];
		const idMapMesh *		mesh = element.object->mesh;
		bool					valid = ( objects.FindIndex( element.object ) != -1 );

		if ( element.kind == SELECT_CORNERS || element.kind == SELECT_EDGES ) {
			valid = valid && mesh && element.a < mesh->GetNumVertices() && element.b < mesh->GetNumVertices();
		} else if ( element.kind == SELECT_FACES ) {
			valid = valid && mesh && element.a < mesh->GetNumFaces();
		}
		if ( !valid || IsBlocked( openInstance, *element.object ) ) {
			list.RemoveIndex( i );
		}
	}
}

/*
================
idEngineLevelLocal::GetAllElements

Everything that can be selected now
================
*/
void idEngineLevelLocal::GetAllElements( idList<levelElement_t> &elements ) const {
	const idList<idLevelObject *> &objects = files[ instances[ openInstance ].file ]->objects;

	elements.SetGranularity( 256 );
	for ( int i = 0; i < objects.Num(); i++ ) {
		idLevelObject *object = objects[i];

		if ( IsBlocked( openInstance, *object ) ) {
			continue;
		}
		if ( mode == SELECT_OBJECTS ) {
			if ( !object->parent ) {
				elements.Append( MakeElement( mode, object ) );
			}
		} else if ( mode == SELECT_MESHES ) {
			if ( object->mesh ) {
				elements.Append( MakeElement( mode, object ) );
			}
		} else if ( object->type == LEVELOBJECT_MESH ) {
			const int num = mode == SELECT_CORNERS ? object->mesh->GetNumVertices() : mode == SELECT_EDGES ? object->GetEdges().Num() : object->mesh->GetNumFaces();
			for ( int j = 0; j < num; j++ ) {
				elements.Append( mode == SELECT_EDGES ? MakeElement( mode, object, object->GetEdges()[j].v1, object->GetEdges()[j].v2 ) : MakeElement( mode, object, j ) );
			}
		}
	}
}

/*
================
idEngineLevelLocal::GetElementPoints

In the world
================
*/
void idEngineLevelLocal::GetElementPoints( const levelElement_t &element, idList<idVec3> &list ) const {
	list.SetNum( 0, false );
	if ( element.kind < SELECT_MESHES ) {
		const levelItem_t *item = FindItem( element.object );
		if ( !item ) {
			return;
		}
		const idMapMesh &mesh = *element.object->mesh;
		if ( element.kind == SELECT_FACES ) {
			const mapMeshFace_t &face = mesh.GetFace( element.a );
			for ( int i = 0; i < face.verts.Num(); i++ ) {
				list.Append( mesh.GetVertex( face.verts[i] ) * item->axis + item->origin );
			}
			return;
		}
		list.Append( mesh.GetVertex( element.a ) * item->axis + item->origin );
		if ( element.kind == SELECT_EDGES ) {
			list.Append( mesh.GetVertex( element.b ) * item->axis + item->origin );
		}
		return;
	}

	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &		item = *items[i];
		const levelInstance_t &	instance = instances[ item.instance ];

		if ( instance.isOpen ? ( item.object != element.object && item.object->parent != element.object ) : instance.selectable != element.object ) {
			continue;
		}
		if ( !instance.isOpen && !instance.selectable ) {
			continue;
		}
		if ( item.object->mesh ) {
			for ( int j = 0; j < item.object->mesh->GetNumVertices(); j++ ) {
				list.Append( item.object->mesh->GetVertex( j ) * item.axis + item.origin );
			}
		} else if ( item.object->block->NumBlocks() == 0 ) {
			idVec3 corners[8];
			item.bounds.ToPoints( corners );
			for ( int j = 0; j < 8; j++ ) {
				list.Append( corners[j] * item.axis + item.origin );
			}
		}
	}
	if ( list.Num() == 0 && element.object->type == LEVELOBJECT_PREFAB ) {
		// an empty one, or its file is missing
		const levelInstance_t &instance = instances[ openInstance ];
		list.Append( ( element.object->origin + element.object->drag ) * instance.axis + instance.origin );
	}
}

/*
================
idEngineLevelLocal::GetElementBounds
================
*/
idBounds idEngineLevelLocal::GetElementBounds( const idList<levelElement_t> &list ) const {
	idList<idVec3>	points;
	idBounds		bounds;

	bounds.Clear();
	for ( int i = 0; i < list.Num(); i++ ) {
		GetElementPoints( list[i], points );
		for ( int j = 0; j < points.Num(); j++ ) {
			bounds.AddPoint( points[j] );
		}
	}
	for ( int i = 0; i < items.Num() && insideObject && &list == &selection; i++ ) {
		if ( IsInside( *items[i] ) ) {
			GetItemLines( *items[i], points );
			for ( int j = 0; j < points.Num(); j++ ) {
				bounds.AddPoint( points[j] );
			}
		}
	}
	return bounds;
}

/*
================
idEngineLevelLocal::GetActiveMeshes

Those with something that is selected or under the mouse
================
*/
void idEngineLevelLocal::GetActiveMeshes( idList<idLevelObject *> &list ) const {
	idLevelObject *last = NULL;

	for ( int i = 0; i < selection.Num() + hover.Num(); i++ ) {
		idLevelObject *object = i < selection.Num() ? selection[i].object : hover[ i - selection.Num() ].object;
		if ( object != last && object->type == LEVELOBJECT_MESH ) {
			list.AddUnique( object );
		}
		last = object;
	}
}

/*
================
idEngineLevelLocal::Select
================
*/
bool idEngineLevelLocal::Select( const levelView_t &view, float x, float y, selectChange_t change, bool next ) {
	idList<levelHit_t>		hits;
	idList<levelElement_t>	elements;
	bool					inPrefab;
	int						index = 0;

	Pick( view, x, y, hits, inPrefab );
	if ( hits.Num() == 0 && inPrefab ) {
		return false;
	}
	for ( int i = 0; i < hits.Num() && next; i++ ) {
		if ( FindElement( selection, hits[i].element ) != -1 ) {
			index = ( i + 1 ) % hits.Num();
			break;
		}
	}
	if ( hits.Num() ) {
		elements.Append( hits[ index ].element );
		AddStacked( view, elements );
	}
	ChangeSelection( elements, change );
	return true;
}

/*
================
idEngineLevelLocal::SelectRect

Selects what is completely inside
================
*/
void idEngineLevelLocal::SelectRect( const levelView_t &view, float x1, float y1, float x2, float y2, selectChange_t change ) {
	const float				minX = Min( x1, x2 ), maxX = Max( x1, x2 ), minY = Min( y1, y2 ), maxY = Max( y1, y2 );
	idList<levelElement_t>	all, elements;
	idList<idVec3>			list;

	GetAllElements( all );
	for ( int i = 0; i < all.Num(); i++ ) {
		idVec3	center = vec3_origin;
		bool	inside;

		GetElementPoints( all[i], list );
		inside = ( list.Num() > 0 );
		for ( int j = 0; j < list.Num() && inside; j++ ) {
			idVec2	position;
			float	depth;
			inside = ToView( view, list[j], position, depth ) && position.x >= minX && position.x <= maxX && position.y >= minY && position.y <= maxY;
			center += list[j];
		}
		if ( inside && all[i].kind < SELECT_MESHES && IsHidden( view, center / (float)list.Num() ) ) {
			continue;
		}
		if ( inside ) {
			elements.Append( all[i] );
		}
	}
	ChangeSelection( elements, change );
}

/*
================
NextLoopEdge

The edge that goes straight on after this one. At a corner with four edges it's the one on the other side, and along
the border of an open mesh the next one of the border
================
*/
static int NextLoopEdge( const idMapMesh &mesh, const idList<levelMeshEdge_t> &edges, const levelMeshEdge_t &edge, int vertex ) {
	const auto countFaces = [&mesh]( const levelMeshEdge_t &e, const levelMeshEdge_t *other ) {
		int count = 0;
		for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
			const idList<int> &verts = mesh.GetFace( i ).verts;
			bool hasEdge = false, hasOther = ( other == NULL );
			for ( int j = 0; j < verts.Num(); j++ ) {
				const int a = Min( verts[j], verts[ ( j + 1 ) % verts.Num() ] );
				const int b = Max( verts[j], verts[ ( j + 1 ) % verts.Num() ] );
				hasEdge |= ( a == e.v1 && b == e.v2 );
				hasOther |= ( other && a == other->v1 && b == other->v2 );
			}
			count += ( hasEdge && hasOther );
		}
		return count;
	};
	const bool	isBorder = ( countFaces( edge, NULL ) == 1 );
	int			numEdges = 0, found = -1, numFound = 0;

	for ( int i = 0; i < edges.Num(); i++ ) {
		if ( edges[i].v1 != vertex && edges[i].v2 != vertex ) {
			continue;
		}
		numEdges++;
		if ( edges[i].v1 == edge.v1 && edges[i].v2 == edge.v2 ) {
			continue;
		}
		if ( isBorder ? countFaces( edges[i], NULL ) == 1 : countFaces( edges[i], &edge ) == 0 ) {
			found = i;
			numFound++;
		}
	}
	return numFound == 1 && ( isBorder || numEdges == 4 ) ? found : -1;
}

/*
================
idEngineLevelLocal::SelectLoop
================
*/
void idEngineLevelLocal::SelectLoop() {
	const int num = selection.Num();

	for ( int i = 0; i < num; i++ ) {
		const levelElement_t start = selection[i];
		if ( start.kind != SELECT_EDGES ) {
			continue;
		}
		const idList<levelMeshEdge_t> &edges = start.object->GetEdges();
		for ( int side = 0; side < 2; side++ ) {
			levelMeshEdge_t	edge = { start.a, start.b };
			int				vertex = side ? start.a : start.b;

			for ( int j = 0; j < edges.Num(); j++ ) {
				const int next = NextLoopEdge( *start.object->mesh, edges, edge, vertex );
				if ( next == -1 ) {
					break;
				}
				edge = edges[ next ];
				vertex = ( edge.v1 == vertex ) ? edge.v2 : edge.v1;
				const levelElement_t element = MakeElement( SELECT_EDGES, start.object, edge.v1, edge.v2 );
				if ( FindElement( selection, element ) != -1 ) {
					break;
				}
				selection.Append( element );
			}
		}
	}
}

/*
================
idEngineLevelLocal::SelectAll
================
*/
void idEngineLevelLocal::SelectAll() {
	idList<levelElement_t> elements;

	GetAllElements( elements );
	ChangeSelection( elements, CHANGE_SELECT );
}

/*
================
idEngineLevelLocal::SelectNone
================
*/
void idEngineLevelLocal::SelectNone() {
	ChangeSelection( idList<levelElement_t>(), CHANGE_SELECT );
}

/*
================
idEngineLevelLocal::SetSelectMode
================
*/
void idEngineLevelLocal::SetSelectMode( selectMode_t newMode ) {
	const idList<levelElement_t>	old = selection;
	const selectMode_t				oldMode = mode;
	idList<idLevelObject *>			objects;
	idList<bool>					marked;

	if ( newMode == mode ) {
		return;
	}
	CancelMove();
	ClearInside();
	mode = newMode;
	selection.SetNum( 0, false );
	hover.SetNum( 0, false );

	if ( mode >= SELECT_MESHES ) {
		const idList<idLevelObject *> &all = files[ instances[ openInstance ].file ]->objects;

		for ( int i = 0; i < old.Num(); i++ ) {
			idLevelObject *object = old[i].object;
			if ( mode == SELECT_OBJECTS ) {
				objects.AddUnique( object->parent ? object->parent : object );
			} else if ( object->mesh ) {
				objects.AddUnique( object );
			}
			for ( int j = 0; j < all.Num() && mode == SELECT_MESHES && object->type == LEVELOBJECT_ENTITY; j++ ) {
				if ( all[j]->parent == object ) {
					objects.AddUnique( all[j] );
				}
			}
		}
		for ( int i = 0; i < objects.Num(); i++ ) {
			selection.Append( MakeElement( mode, objects[i] ) );
		}
		CheckElements( selection );
		return;
	}
	if ( oldMode >= SELECT_MESHES ) {
		return;
	}

	// the parts whose corners were all selected
	for ( int i = 0; i < old.Num(); i++ ) {
		objects.AddUnique( old[i].object );
	}
	for ( int i = 0; i < objects.Num(); i++ ) {
		idLevelObject *		object = objects[i];
		const idMapMesh &	mesh = *object->mesh;

		marked.AssureSize( mesh.GetNumVertices() );
		for ( int j = 0; j < mesh.GetNumVertices(); j++ ) {
			marked[j] = false;
		}
		for ( int j = 0; j < old.Num(); j++ ) {
			if ( old[j].object != object ) {
				continue;
			}
			if ( old[j].kind == SELECT_FACES ) {
				const idList<int> &verts = mesh.GetFace( old[j].a ).verts;
				for ( int k = 0; k < verts.Num(); k++ ) {
					marked[ verts[k] ] = true;
				}
			} else {
				marked[ old[j].a ] = true;
				if ( old[j].kind == SELECT_EDGES ) {
					marked[ old[j].b ] = true;
				}
			}
		}
		if ( mode == SELECT_CORNERS ) {
			for ( int j = 0; j < mesh.GetNumVertices(); j++ ) {
				if ( marked[j] ) {
					selection.Append( MakeElement( mode, object, j ) );
				}
			}
		} else if ( mode == SELECT_EDGES ) {
			const idList<levelMeshEdge_t> &edges = object->GetEdges();
			for ( int j = 0; j < edges.Num(); j++ ) {
				if ( marked[ edges[j].v1 ] && marked[ edges[j].v2 ] ) {
					selection.Append( MakeElement( mode, object, edges[j].v1, edges[j].v2 ) );
				}
			}
		} else {
			for ( int j = 0; j < mesh.GetNumFaces(); j++ ) {
				const idList<int> &verts = mesh.GetFace( j ).verts;
				bool all = true;
				for ( int k = 0; k < verts.Num(); k++ ) {
					all &= marked[ verts[k] ];
				}
				if ( all ) {
					selection.Append( MakeElement( mode, object, j ) );
				}
			}
		}
	}
}

/*
================
idEngineLevelLocal::GetSelection
================
*/
void idEngineLevelLocal::GetSelection( levelSelection_t &info ) {
	const idBounds bounds = hasCreateBox ? createBox : GetElementBounds( selection );

	info.num = insideObject ? 1 : selection.Num();
	for ( int i = 0; i < 3; i++ ) {
		info.mins[i] = bounds.IsCleared() ? 0.0f : bounds[0][i];
		info.maxs[i] = bounds.IsCleared() ? 0.0f : bounds[1][i];
	}
	infoName = "";
	if ( info.num == 1 ) {
		const levelElement_t	element = insideObject ? MakeElement( SELECT_OBJECTS, insideObject ) : selection[0];
		const idLevelObject &	object = *element.object;

		if ( element.kind == SELECT_FACES ) {
			infoName = object.mesh->GetMaterial( object.mesh->GetFace( element.a ).material );
		} else if ( element.kind >= SELECT_MESHES ) {
			infoName = object.block->GetType();
			if ( object.block->GetName()[0] ) {
				infoName += va( " %s", object.block->GetName() );
			}
			if ( object.type == LEVELOBJECT_ENTITY ) {
				infoName += va( " (%s)", object.block->GetString( "classname" ) );
			} else if ( object.type == LEVELOBJECT_PREFAB ) {
				infoName += va( " (%s)", object.source.c_str() );
			}
		}
	}
	info.name = infoName;
}

/*
================
idEngineLevelLocal::SetHover
================
*/
bool idEngineLevelLocal::SetHover( const levelView_t &view, float x, float y ) {
	idList<levelHit_t>		hits;
	idList<levelElement_t>	elements;
	bool					inPrefab;
	levelElement_t			face;

	if ( painting ) {
		if ( FindFace( view, x, y, face ) ) {
			elements.Append( face );
		}
	} else {
		Pick( view, x, y, hits, inPrefab );
	}
	if ( hits.Num() ) {
		elements.Append( hits[0].element );
		AddStacked( view, elements );
	}
	bool same = ( elements.Num() == hover.Num() );
	for ( int i = 0; i < elements.Num() && same; i++ ) {
		same = ( FindElement( hover, elements[i] ) != -1 );
	}
	hover = elements;
	return !same;
}

/*
================
idEngineLevelLocal::ClearHover
================
*/
bool idEngineLevelLocal::ClearHover() {
	const bool changed = ( hover.Num() > 0 );

	hover.SetNum( 0, false );
	return changed;
}

/*
================
idEngineLevelLocal::EnterPrefab
================
*/
bool idEngineLevelLocal::EnterPrefab( const levelView_t &view, float x, float y ) {
	const selectMode_t	oldMode = mode;
	idList<levelHit_t>	hits;
	bool				inPrefab;

	CancelMove();
	mode = SELECT_OBJECTS;
	Pick( view, x, y, hits, inPrefab );
	mode = oldMode;
	if ( hits.Num() == 0 || hits[0].element.object->type != LEVELOBJECT_PREFAB ) {
		return false;
	}
	openPrefabs.Append( hits[0].element.object );
	StartOverriding( true );
	ClearInside();
	selection.SetNum( 0, false );
	Update();
	return true;
}

/*
================
idEngineLevelLocal::LeavePrefabs
================
*/
void idEngineLevelLocal::LeavePrefabs( int index ) {
	if ( index < 0 || index >= openPrefabs.Num() ) {
		return;
	}
	CancelMove();
	ClearInside();
	idLevelObject *left = openPrefabs[ index ];
	openPrefabs.SetNum( index, false );
	selection.SetNum( 0, false );
	StartOverriding( index != 0 );
	if ( mode == SELECT_OBJECTS ) {
		selection.Append( MakeElement( mode, left ) );
	}
	Update();
}

/*
================
idEngineLevelLocal::GetBounds
================
*/
void idEngineLevelLocal::GetBounds( float mins[3], float maxs[3] ) {
	idBounds bounds = GetElementBounds( selection );

	if ( bounds.IsCleared() ) {
		idList<idVec3> list;
		for ( int i = 0; i < items.Num(); i++ ) {
			GetItemLines( *items[i], list );
			for ( int j = 0; j < list.Num(); j++ ) {
				bounds.AddPoint( list[j] );
			}
		}
	}
	if ( bounds.IsCleared() ) {
		bounds = idBounds( vec3_origin ).Expand( 128.0f );
	}
	for ( int i = 0; i < 3; i++ ) {
		mins[i] = bounds[0][i];
		maxs[i] = bounds[1][i];
	}
}

/*
================
idEngineLevelLocal::GetStart

At the player's eyes, or outside if there is no place where the player starts
================
*/
void idEngineLevelLocal::GetStart( levelView_t &view ) {
	idBounds	bounds;
	idVec3		origin;

	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->object->entity && idStr::Icmp( items[i]->object->entity->epairs.GetString( "classname" ), "info_player_start" ) == 0 ) {
			origin = items[i]->origin + idVec3( 0.0f, 0.0f, 68.0f );
			view.pitch = 0.0f;
			view.yaw = items[i]->axis[0].ToYaw();
			origin.ToFloatPtr();
			for ( int j = 0; j < 3; j++ ) {
				view.origin[j] = origin[j];
			}
			return;
		}
	}
	GetBounds( bounds[0].ToFloatPtr(), bounds[1].ToFloatPtr() );
	view.pitch = 35.0f;
	view.yaw = 45.0f;
	origin = bounds.GetCenter() - idAngles( view.pitch, view.yaw, 0.0f ).ToForward() * ( bounds.GetRadius( bounds.GetCenter() ) * 1.6f );
	for ( int j = 0; j < 3; j++ ) {
		view.origin[j] = origin[j];
	}
}

/*
===============================================================================

	Moving

===============================================================================
*/

/*
================
idEngineLevelLocal::GetHandles
================
*/
bool idEngineLevelLocal::GetHandles( const levelView_t &view, idVec3 &origin, float &size ) const {
	const idBounds	bounds = !creating ? GetElementBounds( insideObject || !CanOverride() ? idList<levelElement_t>() : selection ) : hasCreateBox ? createBox : bounds_zero;
	idVec2			position;
	float			depth;

	if ( creating ? !hasCreateBox : bounds.IsCleared() ) {
		return false;
	}
	origin = creating ? bounds.GetCenter() : GetPivot();
	size = HANDLE_LENGTH * UnitsPerPixel( view, origin );
	return ToView( view, origin, position, depth );
}

/*
================
idEngineLevelLocal::FindMove
================
*/
int idEngineLevelLocal::FindMove( const levelView_t &view, float x, float y ) {
	idList<levelHit_t>	hits;
	idVec3				origin, start, dir, closest;
	idVec2				position;
	float				size, depth;
	bool				inPrefab;
	idBounds			box;
	int					axes = 0;

	if ( clip != CLIP_NONE ) {
		return FindClip( view, x, y );
	}
	if ( creating && !hasCreateBox ) {
		return NeedsBox() ? MOVE_CREATE : 0;
	}
	if ( creating ? NeedsBox() : GetResizeBox( box ) ) {
		axes = FindSideHandle( view, creating ? createBox : box, x, y );
		if ( axes ) {
			return axes;
		}
	}
	axes = FindLightHandle( view, x, y );
	if ( axes ) {
		return axes;
	}
	if ( GetTransform() != TRANSFORM_MOVE ) {
		return FindTurnHandle( view, x, y );
	}
	if ( !GetHandles( view, origin, size ) ) {
		return 0;
	}
	if ( view.type != LEVELVIEW_3D ) {
		const int viewAxes = view.type == LEVELVIEW_TOP ? MOVE_X | MOVE_Y : view.type == LEVELVIEW_FRONT ? MOVE_X | MOVE_Z : MOVE_Y | MOVE_Z;

		ToView( view, origin, position, depth );
		if ( ( position - idVec2( x, y ) ).Length() <= HANDLE_PIXELS ) {
			return viewAxes;
		}
		if ( creating ) {
			return MOVE_CREATE;
		}
		// flat faces fill the view, so they are only moved with the handle
		if ( mode == SELECT_FACES ) {
			return 0;
		}
		Pick( view, x, y, hits, inPrefab );
		for ( int i = 0; i < hits.Num(); i++ ) {
			if ( FindElement( selection, hits[i].element ) != -1 ) {
				return viewAxes;
			}
		}
		return 0;
	}

	MouseRay( view, x, y, start, dir );
	for ( int i = 0; i < 3; i++ ) {
		const int a = ( i + 1 ) % 3;
		const int b = ( i + 2 ) % 3;
		if ( idMath::Fabs( dir[i] ) < 0.05f ) {
			continue;
		}
		const float distance = ( origin[i] - start[i] ) / dir[i];
		const idVec3 point = start + dir * distance - origin;
		if ( distance > 0.0f && point[a] >= size * HANDLE_PLANE_START && point[a] <= size * HANDLE_PLANE_END && point[b] >= size * HANDLE_PLANE_START && point[b] <= size * HANDLE_PLANE_END ) {
			return ( 1 << a ) | ( 1 << b );
		}
	}
	float best = HANDLE_PIXELS;
	for ( int i = 0; i < 3; i++ ) {
		idVec3 end = origin;
		end[i] += size;
		const float distance = LineDistance( view, x, y, origin, end, closest, depth );
		if ( distance <= best ) {
			best = distance;
			axes = 1 << i;
		}
	}
	return axes || !creating ? axes : MOVE_CREATE;
}

/*
================
IsAxis
================
*/
static bool IsAxis( const idVec3 &dir ) {
	return Max( idMath::Fabs( dir.x ), Max( idMath::Fabs( dir.y ), idMath::Fabs( dir.z ) ) ) > 0.9999f;
}

/*
================
ClosestOnLine

The point of a line that is closest to the mouse
================
*/
static bool ClosestOnLine( const idVec3 &origin, const idVec3 &axis, const idVec3 &start, const idVec3 &dir, idVec3 &point ) {
	const float a = dir * axis;
	const float det = 1.0f - a * a;

	if ( det < 0.0001f ) {
		return false;
	}
	const idVec3 offset = start - origin;
	const float distance = ( offset * axis - a * ( offset * dir ) ) / det;
	point = origin + axis * distance;
	return idMath::Fabs( distance ) < MAX_MOVE;
}

/*
================
idEngineLevelLocal::GetMovePoint

What the mouse is at on the axis or the plane that the selection is moved along
================
*/
bool idEngineLevelLocal::GetMovePoint( const levelView_t &view, float x, float y, idVec3 &point ) const {
	const int	axes = MoveAxes( moveAxes );
	idVec3		start, dir;

	MouseRay( view, x, y, start, dir );
	if ( view.type != LEVELVIEW_3D ) {
		point = start;
		return true;
	}
	if ( moveAxes & MOVE_NORMAL ) {
		return ClosestOnLine( moveOrigin, moveNormal, start, dir, point );
	}
	for ( int i = 0; i < 3; i++ ) {
		if ( axes == ( 7 & ~( 1 << i ) ) ) {
			if ( idMath::Fabs( dir[i] ) < 0.0001f ) {
				return false;
			}
			const float distance = ( moveOrigin[i] - start[i] ) / dir[i];
			point = start + dir * distance;
			return distance > 0.0f && distance < MAX_MOVE;
		}
		if ( axes == ( 1 << i ) ) {
			idVec3 axis = vec3_origin;
			axis[i] = 1.0f;
			return ClosestOnLine( moveOrigin, axis, start, dir, point );
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::StartMove
================
*/
void idEngineLevelLocal::StartMove( void ) {
	const idBounds bounds = GetElementBounds( selection );

	moving = true;
	turning = false;
	moveDistance.Zero();
	moveOrigin = bounds.GetCenter();
	moveReference = bounds[0];
	if ( selection.Num() && selection[0].kind == SELECT_OBJECTS && !selection[0].object->mesh ) {
		// their origin is what has to be on the grid
		const idLevelObject *	object = selection[0].object;
		const levelInstance_t &	instance = instances[ openInstance ];
		const idVec3			origin = object->type == LEVELOBJECT_PREFAB ? object->origin : object->entity->epairs.GetVector( "origin" );
		moveReference = origin * instance.axis + instance.origin;
		if ( IsOverriding() ) {
			idDict args;
			GetOwnKeys( openInstance, *object, args, -1 );
			moveReference = args.GetVector( "origin" ) * instance.axis + instance.origin;
		}
	}

	draggedMeshes.Clear();
	for ( int i = 0; i < selection.Num(); i++ ) {
		const levelElement_t &	element = selection[i];
		int						index;

		if ( element.kind >= SELECT_MESHES ) {
			continue;
		}
		for ( index = draggedMeshes.Num() - 1; index >= 0 && draggedMeshes[ index ].object != element.object; index-- ) {
		}
		levelDraggedMesh_t &dragged = index >= 0 ? draggedMeshes[ index ] : draggedMeshes.Alloc();
		dragged.object = element.object;
		if ( element.kind == SELECT_FACES ) {
			const idList<int> &verts = element.object->mesh->GetFace( element.a ).verts;
			for ( int j = 0; j < verts.Num(); j++ ) {
				dragged.verts.AddUnique( verts[j] );
			}
		} else {
			dragged.verts.AddUnique( element.a );
			if ( element.kind == SELECT_EDGES ) {
				dragged.verts.AddUnique( element.b );
			}
		}
	}
	for ( int i = 0; i < draggedMeshes.Num(); i++ ) {
		levelDraggedMesh_t &dragged = draggedMeshes[i];
		for ( int j = 0; j < dragged.verts.Num(); j++ ) {
			dragged.positions.Append( dragged.object->mesh->GetLocalVertex( dragged.verts[j] ) );
		}
	}
}

/*
================
idEngineLevelLocal::ToEntity

Turns a distance in the world to the axes of the file, or of the entity that a mesh is in
================
*/
idVec3 idEngineLevelLocal::ToEntity( const idLevelObject &object, const idVec3 &distance ) const {
	idVec3 result = distance * instances[ openInstance ].axis.Transpose();

	if ( object.parent ) {
		const levelItem_t *item = FindItem( &object );
		if ( item ) {
			result = result * item->fileAxis.Transpose();
		}
	}
	return result;
}

/*
================
idEngineLevelLocal::SetMoveDistance
================
*/
void idEngineLevelLocal::SetMoveDistance( const idVec3 &distance ) {
	if ( distance == moveDistance ) {
		return;
	}
	moveDistance = distance;
	if ( extrudedMeshes.Num() ) {
		SetExtrude( distance );
		return;
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].kind >= SELECT_MESHES ) {
			selection[i].object->drag = distance * instances[ openInstance ].axis.Transpose();
		}
	}
	for ( int i = 0; i < draggedMeshes.Num(); i++ ) {
		const levelDraggedMesh_t &	dragged = draggedMeshes[i];
		idMapMesh &					mesh = *dragged.object->mesh;
		const idVec3				offset = ToEntity( *dragged.object, distance ) * mesh.GetAxis().Transpose();

		for ( int j = 0; j < dragged.verts.Num(); j++ ) {
			mesh.SetLocalVertex( dragged.verts[j], distance == vec3_origin ? dragged.positions[j] : SnapWhole( dragged.positions[j] + offset ) );
		}
		dragged.object->ClearMeshInfo();
		UpdateModel( dragged.object );
	}
	PlaceInstances();
	UpdateItems();
}

/*
================
idEngineLevelLocal::BeginMove
================
*/
void idEngineLevelLocal::BeginMove( const levelView_t &view, float x, float y, int axes ) {
	CancelMove();
	if ( axes == 0 ) {
		return;
	}
	if ( axes & MOVE_CLIP ) {
		BeginClip( view, x, y, axes );
		return;
	}
	if ( creating || ( axes & RESIZE_SIDES ) ) {
		moving = BeginBoxMove( view, x, y, axes );
		return;
	}
	if ( selection.Num() == 0 || !CanOverride() ) {
		return;
	}
	if ( axes & MOVE_LIGHT ) {
		moving = BeginLightMove( view, x, y, axes );
		return;
	}
	if ( axes & MOVE_EXTRUDE ) {
		moving = BeginExtrude( view, x, y, axes );
		return;
	}
	if ( axes & ( MOVE_ROTATE | MOVE_SCALE ) ) {
		moving = BeginTurn( view, x, y, axes );
		return;
	}
	StartMove();
	moveAxes = axes;
	if ( !GetMovePoint( view, x, y, moveStart ) ) {
		moveStart = moveOrigin;
	}
}

/*
================
idEngineLevelLocal::DragMove
================
*/
void idEngineLevelLocal::DragMove( const levelView_t &view, float x, float y, float grid ) {
	idVec3 point;

	if ( moving && ( moveAxes & MOVE_CLIP ) ) {
		DragClip( view, x, y, grid );
		return;
	}
	if ( moving && movingLight ) {
		DragLightMove( view, x, y, grid );
		return;
	}
	if ( moving && turning ) {
		DragTurn( view, x, y, grid );
		return;
	}
	if ( !moving || !GetMovePoint( view, x, y, point ) ) {
		return;
	}
	if ( creating || resized ) {
		DragBoxMove( point, grid );
		return;
	}
	idVec3 distance = point - moveStart;
	if ( moveAxes & MOVE_NORMAL ) {
		float length = distance * moveNormal;
		if ( grid > 0.0f ) {
			// along an axis of the world, the faces end up on the grid
			const float position = IsAxis( moveNormal ) ? moveOrigin * moveNormal : 0.0f;
			length = idMath::Rint( ( position + length ) / grid ) * grid - position;
		}
		SetMoveDistance( moveNormal * length );
		return;
	}
	for ( int i = 0; i < 3; i++ ) {
		if ( !( moveAxes & ( 1 << i ) ) || idMath::Fabs( distance[i] ) < 0.001f ) {
			distance[i] = 0.0f;
		} else if ( grid > 0.0f ) {
			distance[i] = idMath::Rint( ( moveReference[i] + distance[i] ) / grid ) * grid - moveReference[i];
		}
	}
	SetMoveDistance( distance );
}

/*
================
idEngineLevelLocal::CancelMove
================
*/
void idEngineLevelLocal::CancelMove() {
	if ( moving && ( moveAxes & MOVE_CLIP ) ) {
		CancelClip();
	} else if ( creating && moving ) {
		moving = false;
		SetCreateBox( hadCreateBox ? moveBounds[0].ToFloatPtr() : NULL, moveBounds[1].ToFloatPtr() );
	} else if ( moving ) {
		if ( movingLight ) {
			EndLightMove();
		} else if ( turning ) {
			EndTurn();
		} else if ( resized ) {
			EndResize();
		} else {
			SetMoveDistance( vec3_origin );
		}
		EndExtrude();
		moving = false;
		draggedMeshes.Clear();
	}
}

/*
================
idEngineLevelLocal::EndMove
================
*/
bool idEngineLevelLocal::EndMove( idLevelEditVisitor &visitor ) {
	idList<levelTextEdit_t>	edits;

	if ( moving && ( ( moveAxes & MOVE_CLIP ) || creating ) ) {
		moving = false;		// only the box or the line has changed
		return false;
	}
	if ( moving && movingLight ) {
		const int file = IsOverriding() ? 0 : instances[ openInstance ].file;
		if ( lightKeys.GetNumKeyVals() ) {
			MakeLightEdits( edits );
		}
		CancelMove();
		return VisitEdits( edits, file, visitor );
	}
	if ( !moving || ( turning ? !IsTurned() : resized ? resizedBounds == moveBounds : moveDistance == vec3_origin ) ) {
		CancelMove();
		return false;
	}
	if ( extrudedMeshes.Num() ) {
		MakeExtrudeEdits( edits );
	} else if ( resized ) {
		MakeResizeEdits( edits );
	} else if ( IsOverriding() ) {
		MakeOverrideEdits( edits );
		CancelMove();
		return VisitEdits( edits, 0, visitor );
	} else {
		MakeMoveEdits( edits );
	}
	CancelMove();
	return VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::Move
================
*/
bool idEngineLevelLocal::Move( const float distance[3], idLevelEditVisitor &visitor ) {
	CancelMove();
	if ( selection.Num() == 0 || !CanOverride() ) {
		return false;
	}
	StartMove();
	SetMoveDistance( idVec3( distance[0], distance[1], distance[2] ) );
	return EndMove( visitor );
}

/*
===============================================================================

	Text

===============================================================================
*/

/*
================
idEngineLevelLocal::VisitEdits
================
*/
bool idEngineLevelLocal::VisitEdits( idList<levelTextEdit_t> &edits, int file, idLevelEditVisitor &visitor ) const {
	std::vector<int> order;

	for ( int i = 0; i < edits.Num(); i++ ) {
		order.push_back( i );
	}
	std::stable_sort( order.begin(), order.end(), [&edits]( int a, int b ) { return edits[a].start < edits[b].start; } );
	for ( const int i : order ) {
		levelEdit_t edit;
		edit.file = file;
		edit.start = edits[i].start;
		edit.oldLength = edits[i].end - edits[i].start;
		edit.newText = edits[i].text;
		edit.newLength = edits[i].text.Length();
		visitor.Edit( edit );
	}
	return edits.Num() > 0;
}

/*
================
idEngineLevelLocal::AddValueEdit

A new key comes after the id
================
*/
void idEngineLevelLocal::AddValueEdit( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block, const char *key, const char *value ) const {
	const int			index = block.FindValue( key );
	levelTextEdit_t		edit;

	if ( index != -1 ) {
		edit.start = block.GetValue( index ).valueStart;
		edit.end = block.GetValue( index ).end;
		idDeclBlock::AppendWord( edit.text, value, true );
		edits.Append( edit );
		return;
	}

	// indented like the first key, or one step more than the block
	const int			id = block.FindValue( "id" );
	const int			like = block.NumValues() ? block.GetValue( 0 ).start : block.GetStart();
	int					lineStart = like;
	int					indentEnd;
	idStr				newLine = text.Find( "\r\n" ) != -1 ? "\r\n" : "\n";

	while ( lineStart > 0 && text[ lineStart - 1 ] != '\n' ) {
		lineStart--;
	}
	for ( indentEnd = lineStart; indentEnd < like && ( text[ indentEnd ] == ' ' || text[ indentEnd ] == '\t' ); indentEnd++ ) {
	}
	newLine.Append( text.c_str() + lineStart, indentEnd - lineStart );
	if ( lineStart <= block.GetStart() ) {
		newLine += "\t";
	}
	edit.text = newLine;
	idDeclBlock::AppendWord( edit.text, key, false );
	edit.text += "\t";
	idDeclBlock::AppendWord( edit.text, value, true );

	// after what is left of the line, if that's only a comment
	const int			start = ( id != -1 ) ? block.GetValue( id ).end : block.GetBodyStart();
	edit.start = start;
	while ( edit.start < text.Length() && ( text[ edit.start ] == ' ' || text[ edit.start ] == '\t' ) ) {
		edit.start++;
	}
	if ( text[ edit.start ] == '/' && text[ edit.start + 1 ] == '/' ) {
		while ( edit.start < text.Length() && text[ edit.start ] != '\n' && text[ edit.start ] != '\r' ) {
			edit.start++;
		}
	} else if ( text[ edit.start ] != '\n' && text[ edit.start ] != '\r' ) {
		// a value goes on until the end of the line, so what is behind it needs a line of its own
		if ( text[ edit.start ] != '}' ) {
			edit.text += newLine;
		}
	}
	edit.end = edit.start;
	edits.Append( edit );
}

/*
================
idEngineLevelLocal::AddIdEdits

Whoever changes a file gives an id to everything in it that has none, or the same one as something else
================
*/
void idEngineLevelLocal::AddIdEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block, idHashIndex &hash, idStrList &ids ) const {
	const auto isUsed = [&hash, &ids]( const idStr &id ) {
		for ( int i = hash.First( hash.GenerateKey( id, false ) ); i != -1; i = hash.Next( i ) ) {
			if ( ids[i].Icmp( id ) == 0 ) {
				return true;
			}
		}
		return false;
	};
	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );

		if ( !idStr::Icmp( child.GetType(), "settings" ) || !idStr::Icmp( child.GetType(), "override" ) || !idStr::Icmp( child.GetType(), "shape" ) ) {
			continue;
		}
		const idStr	oldId = child.GetString( "id" );
		idStr		id = oldId;
		while ( id.Length() == 0 || isUsed( id ) ) {
			id = NewId();
		}
		hash.Add( hash.GenerateKey( id, false ), ids.Append( id ) );
		if ( id != oldId ) {
			AddValueEdit( edits, text, child, "id", id );
		}
		AddIdEdits( edits, text, child, hash, ids );
	}
}

/*
================
idEngineLevelLocal::MakeMoveEdits

Only the lines with a position that is different now
================
*/
void idEngineLevelLocal::MakeMoveEdits( idList<levelTextEdit_t> &edits ) const {
	const levelFile_t &	file = *files[ instances[ openInstance ].file ];
	idHashIndex			hash;
	idStrList			ids;
	idStr				text;

	AddIdEdits( edits, file.text, *file.block, hash, ids );

	for ( int i = 0; i < draggedMeshes.Num(); i++ ) {
		const levelDraggedMesh_t &	dragged = draggedMeshes[i];
		const idDeclBlock &			block = *dragged.object->block;
		int							vertex = 0;

		for ( int j = block.FindValue( "vertex" ); j != -1; j = block.FindValue( "vertex", j ), vertex++ ) {
			const declValue_t &	value = block.GetValue( j );
			const int			index = dragged.verts.FindIndex( vertex );
			levelTextEdit_t		edit;

			if ( index == -1 || dragged.object->mesh->GetLocalVertex( vertex ) == dragged.positions[ index ] ) {
				continue;
			}
			edit.start = value.valueStart;
			edit.end = value.end;
			edit.text = va( "%d", atoi( value.value ) );
			MapFile_AppendFloats( edit.text, dragged.object->mesh->GetLocalVertex( vertex ).ToFloatPtr(), 3 );
			edits.Append( edit );
		}
		// it isn't what the shape makes anymore
		for ( int j = 0; j < block.NumBlocks(); j++ ) {
			AddRemoveEdit( edits, file.text, block.GetBlock( j ).GetStart(), block.GetBlock( j ).GetEnd() );
		}
	}

	for ( int i = 0; i < selection.Num(); i++ ) {
		const idLevelObject &	object = *selection[i].object;
		const idDeclBlock &		block = *object.block;

		if ( selection[i].kind < SELECT_MESHES || resized ) {
			continue;
		}
		if ( turning ) {
			AddTurnEdits( edits, file, object );
			continue;
		}
		const idVec3 distance = ToEntity( object, moveDistance );
		text = "";
		if ( object.type == LEVELOBJECT_MESH ) {
			const idVec3 origin = SnapWhole( object.mesh->GetOrigin() + distance );
			MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
			AddValueEdit( edits, file.text, block, "origin", text );
		} else if ( object.type == LEVELOBJECT_VOLUME ) {
			for ( int j = block.FindValue( "side" ); j != -1; j = block.FindValue( "side", j ) ) {
				const declValue_t &	value = block.GetValue( j );
				float				plane[4];
				levelTextEdit_t		edit;

				if ( !MapFile_ParseFloats( value.value, plane, 4 ) ) {
					continue;
				}
				const float moved = SnapWhole( plane[3] - ( plane[0] * distance.x + plane[1] * distance.y + plane[2] * distance.z ) );
				if ( moved != plane[3] ) {
					plane[3] = moved;
					edit.start = value.valueStart;
					edit.end = value.end;
					MapFile_AppendFloats( edit.text, plane, 4 );
					edits.Append( edit );
				}
			}
		} else {
			const idDict &	oldKeys = object.entity->epairs;
			const idVec3	oldOrigin = oldKeys.GetVector( "origin" );
			const idVec3	origin = SnapWhole( oldOrigin + distance );
			idMapEntity		moved;

			// some other keys have positions too, like the points of a curve
			moved.epairs = oldKeys;
			if ( object.type != LEVELOBJECT_PREFAB ) {
				moved.Translate( origin - oldOrigin );
			}
			MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
			moved.epairs.Set( "origin", text );
			for ( int j = 0; j < moved.epairs.GetNumKeyVals(); j++ ) {
				const idKeyValue *	kv = moved.epairs.GetKeyVal( j );
				const idKeyValue *	old = oldKeys.FindKey( kv->GetKey() );
				if ( !old || old->GetValue() != kv->GetValue() ) {
					AddValueEdit( edits, file.text, block, kv->GetKey(), kv->GetValue() );
				}
			}
		}
	}
}

/*
===============================================================================

	Lines over the picture

===============================================================================
*/

/*
================
idEngineLevelLocal::DrawOnTop

Lines that aren't hidden by anything come first in the renderer. The others are drawn over them, so this adds one of
those too, closer than the lines of meshes and the grid
================
*/
void idEngineLevelLocal::DrawOnTop( const levelView_t &view, const idVec4 &color, const idVec3 &start, const idVec3 &end ) {
	const idVec3 eye( view.origin[0], view.origin[1], view.origin[2] );

	world->DebugLine( color, start, end );
	world->DebugLine( color, start + ( eye - start ) * LINE_OFFSET * 2.0f, end + ( eye - end ) * LINE_OFFSET * 2.0f, 0, true );
}

/*
================
idEngineLevelLocal::DrawCorner
================
*/
void idEngineLevelLocal::DrawCorner( const levelView_t &view, const idVec3 &position, const idVec4 &color ) {
	idVec3	forward, right, up;
	idVec2	result;
	float	depth;

	if ( !ToView( view, position, result, depth ) ) {
		return;
	}
	ViewAxis( view, forward, right, up );
	const float size = UnitsPerPixel( view, position );
	// a small filled square
	for ( int i = -3; i <= 3; i++ ) {
		DrawOnTop( view, color, position + ( up * i - right * 3.0f ) * size, position + ( up * i + right * 3.0f ) * size );
	}
}

/*
================
idEngineLevelLocal::DrawElement
================
*/
void idEngineLevelLocal::DrawElement( const levelView_t &view, const levelElement_t &element, const idVec4 &color ) {
	idVec4			fill = color;
	idList<idVec3>	list;

	fill[3] = 0.25f;
	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &		item = *items[i];
		const levelInstance_t &	instance = instances[ item.instance ];
		idLevelObject &			object = *item.object;

		if ( instance.isOpen ? ( &object != element.object && object.parent != element.object ) : ( !instance.selectable || instance.selectable != element.object ) ) {
			continue;
		}
		if ( element.kind == SELECT_EDGES ) {
			DrawOnTop( view, color, object.mesh->GetVertex( element.a ) * item.axis + item.origin, object.mesh->GetVertex( element.b ) * item.axis + item.origin );
			continue;
		}
		if ( element.kind == SELECT_FACES ) {
			const idList<int> &verts = object.mesh->GetFace( element.a ).verts;
			for ( int j = 0; j < verts.Num(); j++ ) {
				DrawOnTop( view, color, object.mesh->GetVertex( verts[j] ) * item.axis + item.origin,
										object.mesh->GetVertex( verts[ ( j + 1 ) % verts.Num() ] ) * item.axis + item.origin );
			}
		} else {
			GetItemLines( item, list );
			for ( int j = 0; j < list.Num(); j += 2 ) {
				DrawOnTop( view, color, list[j], list[ j + 1 ] );
			}
		}
		if ( !object.mesh || element.kind == SELECT_OBJECTS ) {
			continue;
		}
		const idList<levelTriangle_t> &triangles = object.GetTriangles();
		for ( int j = 0; j < triangles.Num(); j++ ) {
			if ( element.kind == SELECT_FACES ? triangles[j].face != element.a : !object.IsFaceVisible( triangles[j].face ) ) {
				continue;
			}
			idWinding winding( 3 );
			// the front is clockwise in the renderer
			for ( int k = 2; k >= 0; k-- ) {
				winding += object.mesh->GetVertex( triangles[j].verts[k] ) * item.axis + item.origin;
			}
			world->DebugPolygon( fill, winding );
		}
	}
}

/*
================
idEngineLevelLocal::DrawGrid

On the ground around the camera. It's a little closer to the camera than a floor at the same height, so that they
don't flicker
================
*/
void idEngineLevelLocal::DrawGrid( const levelView_t &view, float grid ) {
	const int	NUM_LINES = 32;		// on each side
	const float	step = Max( grid, 16.0f );
	const float	size = step * NUM_LINES;
	const float	x = idMath::Rint( view.origin[0] / step ) * step;
	const float	y = idMath::Rint( view.origin[1] / step ) * step;
	const float	z = view.origin[2] * LINE_OFFSET;

	for ( int i = -NUM_LINES; i <= NUM_LINES; i++ ) {
		for ( int axis = 0; axis < 2; axis++ ) {
			const float		position = ( axis ? y : x ) + i * step;
			const bool		strong = ( idMath::Fabs( position / ( step * 8.0f ) - idMath::Rint( position / ( step * 8.0f ) ) ) < 0.01f );
			const idVec4	color = ToColor( position == 0.0f ? 0x707880 : strong ? 0x585e66 : 0x3a3e44 );
			if ( axis ) {
				world->DebugLine( color, idVec3( x - size, position, z ), idVec3( x + size, position, z ), 0, true );
			} else {
				world->DebugLine( color, idVec3( position, y - size, z ), idVec3( position, y + size, z ), 0, true );
			}
		}
	}
}

/*
================
idEngineLevelLocal::DrawRect
================
*/
void idEngineLevelLocal::DrawRect( const levelView_t &view, const float *rect ) {
	const float	x[4] = { rect[0], rect[2], rect[2], rect[0] };
	const float	y[4] = { rect[1], rect[1], rect[3], rect[3] };
	idVec3		corners[4], start, dir, forward, right, up;

	ViewAxis( view, forward, right, up );
	for ( int i = 0; i < 4; i++ ) {
		MouseRay( view, x[i], y[i], start, dir );
		corners[i] = start + dir * ( 16.0f / ( dir * forward ) );
	}
	for ( int i = 0; i < 4; i++ ) {
		DrawOnTop( view, ToColor( COLOR_HOVER ), corners[i], corners[ ( i + 1 ) % 4 ] );
	}
}

/*
================
idEngineLevelLocal::DrawBox
================
*/
void idEngineLevelLocal::DrawBox( const levelView_t &view, const idBounds &box, const idVec4 &color ) {
	idVec3 corners[8];

	box.ToPoints( corners );
	for ( int i = 0; i < 12; i++ ) {
		DrawOnTop( view, color, corners[ boxLines[i][0] ], corners[ boxLines[i][1] ] );
	}
}

/*
================
idEngineLevelLocal::GetTargetLines

From each entity to those that it triggers or needs, with an arrow in the middle
================
*/
void idEngineLevelLocal::GetTargetLines( const levelView_t &view, bool selected, idList<idVec3> &list ) const {
	idHashIndex	hash;
	idVec3		forward, right, up;

	list.SetNum( 0, false );
	ViewAxis( view, forward, right, up );
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->name.Length() ) {
			hash.Add( hash.GenerateKey( items[i]->name, false ), i );
		}
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		const levelItem_t &item = *items[i];
		for ( int j = 0; j < item.targets.Num(); j++ ) {
			for ( int k = hash.First( hash.GenerateKey( item.targets[j], false ) ); k != -1; k = hash.Next( k ) ) {
				const levelItem_t &target = *items[k];
				if ( target.name.Icmp( item.targets[j] ) != 0 ) {
					continue;
				}
				const auto isSelected = [this]( const levelItem_t &entity ) {
					const idLevelObject *object = instances[ entity.instance ].isOpen ? entity.object : instances[ entity.instance ].selectable;
					for ( int n = 0; n < selection.Num(); n++ ) {
						if ( object && ( selection[n].object == object || selection[n].object->parent == object ) ) {
							return true;
						}
					}
					return false;
				};
				if ( ( isSelected( item ) || isSelected( target ) ) != selected ) {
					continue;
				}
				const idVec3	start = item.bounds.GetCenter() * item.axis + item.origin;
				const idVec3	end = target.bounds.GetCenter() * target.axis + target.origin;
				idVec3			dir = end - start;
				const float		length = dir.Normalize();
				const idVec3	middle = ( start + end ) * 0.5f;
				const float		size = Min( UnitsPerPixel( view, middle ) * 9.0f, length * 0.25f );
				idVec3			side = dir.Cross( forward );
				side.Normalize();
				list.Append( start );
				list.Append( end );
				for ( int n = -1; n <= 1; n += 2 ) {
					list.Append( middle + dir * size );
					list.Append( middle - dir * size + side * ( size * n ) );
				}
			}
		}
	}
}

/*
================
idEngineLevelLocal::DrawOverlay
================
*/
void idEngineLevelLocal::DrawOverlay( const levelView_t &view, bool showGrid, float grid ) {
	idList<idVec3>				list;
	idList<idLevelObject *>		active;
	idVec3						origin;
	const idVec3				eye( view.origin[0], view.origin[1], view.origin[2] );
	float						size;

	const auto drawLines = [this, &list, &eye]( const idVec4 &color ) {
		for ( int i = 0; i < list.Num(); i += 2 ) {
			world->DebugLine( color, list[i] + ( eye - list[i] ) * LINE_OFFSET, list[ i + 1 ] + ( eye - list[ i + 1 ] ) * LINE_OFFSET, 0, true );
		}
	};

	if ( showGrid ) {
		DrawGrid( view, grid );
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( IsBox( *items[i] ) || IsWire( *items[i] ) ) {
			const idVec4 color = items[i]->object->mesh ? ToColor( COLOR_VOLUME ) : idVec4( items[i]->color.x, items[i]->color.y, items[i]->color.z, 1.0f );
			GetItemLines( *items[i], list );
			if ( IsBox( *items[i] ) ) {
				// the camera starts in the box of a player's start, for example
				idBounds bounds;
				bounds.Clear();
				for ( int j = 0; j < list.Num(); j++ ) {
					bounds.AddPoint( list[j] );
				}
				if ( bounds.ContainsPoint( eye ) ) {
					continue;
				}
			}
			drawLines( color );
		}
	}

	idList<idBounds> boxes;
	GetSwitchableBoxes( boxes );
	for ( int i = 0; i < boxes.Num(); i++ ) {
		idVec3 corners[8];
		if ( boxes[i].ContainsPoint( eye ) ) {
			continue;
		}
		boxes[i].ToPoints( corners );
		list.SetNum( 0, false );
		for ( int j = 0; j < 12; j++ ) {
			list.Append( corners[ boxLines[j][0] ] );
			list.Append( corners[ boxLines[j][1] ] );
		}
		drawLines( ToColor( COLOR_SWITCHABLE ) );
	}
	for ( int i = 0; i < items.Num() && insideObject; i++ ) {
		if ( IsInside( *items[i] ) ) {
			GetItemLines( *items[i], list );
			for ( int j = 0; j < list.Num(); j += 2 ) {
				DrawOnTop( view, ToColor( COLOR_SELECTED ), list[j], list[ j + 1 ] );
			}
		}
	}

	if ( mode < SELECT_MESHES ) {
		GetActiveMeshes( active );
		for ( int i = 0; i < active.Num(); i++ ) {
			const levelItem_t *item = FindItem( active[i] );
			if ( !item ) {
				continue;
			}
			GetItemLines( *item, list );
			drawLines( ToColor( COLOR_CORNER ) );
			for ( int j = 0; j < active[i]->mesh->GetNumVertices() && mode == SELECT_CORNERS; j++ ) {
				const idVec3 position = active[i]->mesh->GetVertex( j ) * item->axis + item->origin;
				if ( !IsHidden( view, position ) ) {
					DrawCorner( view, position, ToColor( COLOR_CORNER ) );
				}
			}
		}
	}
	for ( int i = 0; i < selection.Num() + hover.Num(); i++ ) {
		// what is selected is drawn over the other
		const bool				isHover = ( i < hover.Num() );
		const levelElement_t &	element = isHover ? hover[i] : selection[ i - hover.Num() ];

		if ( isHover && ( moving || FindElement( selection, element ) != -1 ) ) {
			continue;
		}
		const idVec4 color = ToColor( isHover ? COLOR_HOVER : COLOR_SELECTED );
		if ( element.kind == SELECT_CORNERS ) {
			GetElementPoints( element, list );
			for ( int j = 0; j < list.Num(); j++ ) {
				DrawCorner( view, list[j], color );
			}
		} else {
			DrawElement( view, element, color );
		}
	}

	for ( int i = 0; i < 2; i++ ) {
		GetTargetLines( view, i == 1, list );
		if ( i == 0 ) {
			drawLines( ToColor( COLOR_TARGET ) );
			continue;
		}
		for ( int j = 0; j < list.Num(); j += 2 ) {
			DrawOnTop( view, ToColor( COLOR_TARGET_SELECTED ), list[j], list[ j + 1 ] );
		}
	}
	if ( hasCreateBox ) {
		DrawBox( view, createBox, ToColor( COLOR_SELECTED ) );
	}
	GetLightLines( view, list );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		DrawOnTop( view, ToColor( COLOR_LIGHT ), list[i], list[ i + 1 ] );
	}
	idList<int> lightHandles;
	idList<idVec3> lightPositions;
	if ( GetLightHandles( view, lightHandles, lightPositions ) ) {
		GetAimLines( view, lightHandles, lightPositions, list );
		for ( int i = 0; i < list.Num(); i += 2 ) {
			DrawOnTop( view, ToColor( COLOR_SELECTED ), list[i], list[ i + 1 ] );
		}
		for ( int i = 0; i < lightPositions.Num(); i++ ) {
			DrawCorner( view, lightPositions[i], ToColor( moving && moveAxes == lightHandles[i] ? 0xffffff : COLOR_SELECTED ) );
		}
	}
	idBounds box = createBox;
	if ( hasCreateBox || GetResizeBox( box ) ) {
		idList<int> sides;
		GetSideHandles( view, box, sides, list );
		for ( int i = 0; i < list.Num(); i++ ) {
			DrawCorner( view, list[i], ToColor( moving && moveAxes == sides[i] ? 0xffffff : COLOR_SELECTED ) );
		}
	}

	idList<unsigned int> turnColors;
	GetTurnLines( view, list, turnColors );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		DrawOnTop( view, ToColor( turnColors[ i / 2 ] ), list[i], list[ i + 1 ] );
	}
	GetClipLines( view, list );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		DrawOnTop( view, ToColor( COLOR_HOVER ), list[i], list[ i + 1 ] );
	}
	if ( clip == CLIP_NONE && GetTransform() == TRANSFORM_MOVE && GetHandles( view, origin, size ) ) {
		static const unsigned int colors[3] = { 0xff4848, 0x50d850, 0x5088ff };
		idVec3 forward, right, up;

		ViewAxis( view, forward, right, up );
		for ( int i = 0; i < 3; i++ ) {
			const int		a = ( i + 1 ) % 3;
			const int		b = ( i + 2 ) % 3;
			const idVec4	color = ToColor( moving && ( moveAxes & ( 1 << i ) ) ? 0xffffff : colors[i] );
			idVec3			axis = vec3_origin;
			idVec3			corners[4];

			axis[i] = size;
			// three lines beside each other, because a line is only a pixel wide
			idVec3 side = axis.Cross( forward );
			side.Normalize();
			side *= size / HANDLE_LENGTH;
			for ( int j = -1; j <= 1; j++ ) {
				DrawOnTop( view, color, origin + side * j, origin + axis + side * j );
			}
			for ( int j = -5; j <= 5; j++ ) {
				DrawOnTop( view, color, origin + axis * 1.15f, origin + axis + side * j );
			}
			for ( int j = 0; j < 4; j++ ) {
				corners[j] = origin;
				corners[j][a] += size * ( j == 1 || j == 2 ? HANDLE_PLANE_END : HANDLE_PLANE_START );
				corners[j][b] += size * ( j >= 2 ? HANDLE_PLANE_END : HANDLE_PLANE_START );
			}
			for ( int j = 0; j < 4; j++ ) {
				DrawOnTop( view, ToColor( moving && ( moveAxes & ~MOVE_EXTRUDE ) == ( ( 1 << a ) | ( 1 << b ) ) ? 0xffffff : colors[i] ), corners[j], corners[ ( j + 1 ) % 4 ] );
			}
		}
	}
}

/*
================
idEngineLevelLocal::GetLines
================
*/
const levelLine_t *idEngineLevelLocal::GetLines( const levelView_t &view, int &num ) {
	idList<idVec3> list;

	lines.SetGranularity( 1024 );
	lines.SetNum( 0, false );
	const auto add = [this, &view]( const idVec3 &start, const idVec3 &end, unsigned int color, bool thick ) {
		idVec2	a, b;
		float	depthA, depthB;
		if ( LineToView( view, start, end, a, b, depthA, depthB ) ) {
			levelLine_t &line = lines.Alloc();
			line.x1 = a.x;
			line.y1 = a.y;
			line.x2 = b.x;
			line.y2 = b.y;
			line.color = color;
			line.thick = thick;
		}
	};
	// what can be selected is drawn over the other
	for ( int pass = 0; pass < 2; pass++ ) {
		for ( int i = 0; i < items.Num(); i++ ) {
			const levelInstance_t &	instance = instances[ items[i]->instance ];
			const bool				outside = !instance.isOpen && !( instance.selectable && mode == SELECT_OBJECTS );

			if ( outside != ( pass == 0 ) ) {
				continue;
			}
			unsigned int color = outside ? COLOR_OUTSIDE : instance.isOpen ? COLOR_MESH : COLOR_PREFAB;
			if ( items[i]->isPreview ) {
				color = COLOR_SELECTED;
			} else if ( !outside && items[i]->object->type == LEVELOBJECT_VOLUME ) {
				color = COLOR_VOLUME;
			} else if ( !outside && IsBox( *items[i] ) ) {
				color = FromColor( items[i]->color );
			} else if ( !outside && !instance.isOpen && instance.switchable != -1 ) {
				color = COLOR_SWITCHABLE;
			}
			GetItemLines( *items[i], list );
			for ( int j = 0; j < list.Num(); j += 2 ) {
				add( list[j], list[ j + 1 ], color, false );
			}
		}
	}
	for ( int i = 0; i < items.Num() && insideObject; i++ ) {
		if ( IsInside( *items[i] ) ) {
			GetItemLines( *items[i], list );
			for ( int j = 0; j < list.Num(); j += 2 ) {
				add( list[j], list[ j + 1 ], COLOR_SELECTED, true );
			}
		}
	}
	for ( int i = 0; i < selection.Num() + hover.Num(); i++ ) {
		const bool				isHover = ( i < hover.Num() );
		const levelElement_t &	element = isHover ? hover[i] : selection[ i - hover.Num() ];
		const unsigned int		color = isHover ? COLOR_HOVER : COLOR_SELECTED;

		if ( element.kind == SELECT_CORNERS || ( isHover && ( moving || FindElement( selection, element ) != -1 ) ) ) {
			continue;
		}
		if ( element.kind < SELECT_MESHES ) {
			GetElementPoints( element, list );
			for ( int j = 0; j < list.Num() && ( j == 0 || element.kind == SELECT_FACES ); j++ ) {
				add( list[j], list[ ( j + 1 ) % list.Num() ], color, !isHover );
			}
			continue;
		}
		for ( int j = 0; j < items.Num(); j++ ) {
			const levelInstance_t &instance = instances[ items[j]->instance ];
			if ( instance.isOpen ? ( items[j]->object != element.object && items[j]->object->parent != element.object ) : ( !instance.selectable || instance.selectable != element.object ) ) {
				continue;
			}
			GetItemLines( *items[j], list );
			for ( int k = 0; k < list.Num(); k += 2 ) {
				add( list[k], list[ k + 1 ], color, !isHover );
			}
		}
	}
	for ( int i = 0; i < 2; i++ ) {
		GetTargetLines( view, i == 1, list );
		for ( int j = 0; j < list.Num(); j += 2 ) {
			add( list[j], list[ j + 1 ], i == 1 ? COLOR_TARGET_SELECTED : COLOR_TARGET, false );
		}
	}
	GetLightLines( view, list );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		add( list[i], list[ i + 1 ], COLOR_LIGHT, false );
	}
	idList<int> lightHandles;
	idList<idVec3> lightPositions;
	GetLightHandles( view, lightHandles, lightPositions );
	GetAimLines( view, lightHandles, lightPositions, list );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		add( list[i], list[ i + 1 ], COLOR_SELECTED, true );
	}
	idList<unsigned int> turnColors;
	GetTurnLines( view, list, turnColors );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		add( list[i], list[ i + 1 ], turnColors[ i / 2 ], true );
	}
	GetClipLines( view, list );
	for ( int i = 0; i < list.Num(); i += 2 ) {
		add( list[i], list[ i + 1 ], COLOR_HOVER, true );
	}
	if ( hasCreateBox ) {
		idVec3 corners[8];
		createBox.ToPoints( corners );
		for ( int i = 0; i < 12; i++ ) {
			add( corners[ boxLines[i][0] ], corners[ boxLines[i][1] ], COLOR_SELECTED, true );
		}
	}
	num = lines.Num();
	return lines.Ptr();
}

/*
================
idEngineLevelLocal::GetFills
================
*/
const levelTriangleFill_t *idEngineLevelLocal::GetFills( const levelView_t &view, int &num ) {
	idVec3	forward, right, up;
	float	depth;

	fills.SetGranularity( 256 );
	fills.SetNum( 0, false );
	ViewAxis( view, forward, right, up );
	for ( int i = 0; i < items.Num() && view.showSpecial; i++ ) {
		const levelItem_t &	item = *items[i];
		idLevelObject &		object = *item.object;

		if ( !object.mesh ) {
			continue;
		}
		const idList<levelTriangle_t> &triangles = object.GetTriangles();
		for ( int j = 0; j < triangles.Num(); j++ ) {
			idVec3 corners[3];

			if ( object.IsFaceVisible( triangles[j].face ) ) {
				continue;
			}
			for ( int k = 0; k < 3; k++ ) {
				corners[k] = object.mesh->GetVertex( triangles[j].verts[k] ) * item.axis + item.origin;
			}
			// only from the front, so everything is there once
			if ( ( corners[1] - corners[0] ).Cross( corners[2] - corners[0] ) * forward >= 0.0f ) {
				continue;
			}
			levelTriangleFill_t &fill = fills.Alloc();
			for ( int k = 0; k < 3; k++ ) {
				idVec2 position;
				ToView( view, corners[k], position, depth );
				fill.x[k] = position.x;
				fill.y[k] = position.y;
			}
			fill.color = GetSpecialColor( object.mesh->GetMaterial( object.mesh->GetFace( triangles[j].face ).material ) );
		}
	}
	GetLayerFills( view );
	num = fills.Num();
	return fills.Ptr();
}

/*
================
idEngineLevelLocal::GetPoints

The corners, and the handle that moves the selection
================
*/
const levelPoint_t *idEngineLevelLocal::GetPoints( const levelView_t &view, int &num ) {
	idList<idVec3>	list;
	idVec3			origin;
	float			size;

	points.SetGranularity( 1024 );
	points.SetNum( 0, false );
	const auto add = [this, &view]( const idVec3 &position, unsigned int color ) {
		idVec2	result;
		float	depth;
		if ( ToView( view, position, result, depth ) && result.x > -8.0f && result.y > -8.0f && result.x < view.width + 8.0f && result.y < view.height + 8.0f ) {
			levelPoint_t &point = points.Alloc();
			point.x = result.x;
			point.y = result.y;
			point.color = color;
		}
	};
	if ( mode == SELECT_CORNERS ) {
		for ( int i = 0; i < items.Num(); i++ ) {
			const levelItem_t &item = *items[i];
			for ( int j = 0; item.instance == openInstance && item.object->type == LEVELOBJECT_MESH && j < item.object->mesh->GetNumVertices(); j++ ) {
				add( item.object->mesh->GetVertex( j ) * item.axis + item.origin, COLOR_CORNER );
			}
		}
		for ( int i = 0; i < selection.Num() + hover.Num(); i++ ) {
			const bool isHover = ( i < hover.Num() );
			GetElementPoints( isHover ? hover[i] : selection[ i - hover.Num() ], list );
			for ( int j = 0; j < list.Num(); j++ ) {
				add( list[j], isHover ? COLOR_HOVER : COLOR_SELECTED );
			}
		}
	}
	if ( clip == CLIP_NONE && GetHandles( view, origin, size ) ) {
		add( origin, 0xffffff );
	}
	for ( int i = 0; i < 2 && hasClipLine; i++ ) {
		add( clipPoints[i], COLOR_HOVER );
	}
	idList<int> lightHandles;
	GetLightHandles( view, lightHandles, list );
	for ( int i = 0; i < list.Num(); i++ ) {
		add( list[i], moving && moveAxes == lightHandles[i] ? 0xffffff : COLOR_SELECTED );
	}
	idBounds box = createBox;
	if ( hasCreateBox || GetResizeBox( box ) ) {
		idList<int> sides;
		GetSideHandles( view, box, sides, list );
		for ( int i = 0; i < list.Num(); i++ ) {
			add( list[i], COLOR_SELECTED );
		}
	}
	num = points.Num();
	return points.Ptr();
}
