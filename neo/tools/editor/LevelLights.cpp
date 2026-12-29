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
#include "renderer/tr_local.h"

#include "tools/editor/LevelEngine_local.h"

static const float		HANDLE_PIXELS			= 8.0f;		// how far the mouse can be away from a handle
static const float		HANDLE_DISTANCE			= 15.0f;	// at least this far from the middle, where the handle for moving is
static const float		AIM_LENGTH				= 120.0f;	// of the arrow in the direction of the light, in pixels
static const float		INNER_POSITION			= 0.6f;		// so the handles for both angles aren't at the same place
static const float		MAX_DISTANCE			= 65536.0f;
static const float		AIM_STEP				= 5.0f;		// in degrees, with the grid
static const float		AIM_SNAP				= 2.0f;		// to the axes of the world
static const int		NUM_CIRCLE_LINES		= 48;

// what a handle changes
typedef enum {
	LIGHTPART_AIM,
	LIGHTPART_RADIUS,
	LIGHTPART_OUTER_ANGLE,
	LIGHTPART_INNER_ANGLE,
	LIGHTPART_LENGTH,						// the size along X, and the ones for Y and Z follow
	LIGHTPART_WIDTH,
	LIGHTPART_HEIGHT
} lightPart_t;

/*
===============================================================================

	Lights show how far they shine when they are selected, and have handles for
	that. A handle is a number like the axes for moving. It has MOVE_LIGHT, the
	part and the side that it's on: X, -X, Y, -Y, Z or -Z.

===============================================================================
*/

/*
================
HandleNumber
================
*/
static int HandleNumber( lightPart_t part, int side ) {
	return MOVE_LIGHT | ( part << 11 ) | ( side << 16 );
}

/*
================
HandlePart
================
*/
static lightPart_t HandlePart( int handle ) {
	return (lightPart_t)( ( handle >> 11 ) & 31 );
}

/*
================
HandleSide
================
*/
static idVec3 HandleSide( const idMat3 &axis, int handle ) {
	const int side = ( handle >> 16 ) & 7;

	return ( side & 1 ) ? -axis[ side >> 1 ] : axis[ side >> 1 ];
}

/*
================
CanAim
================
*/
static bool CanAim( const renderLight_t &light ) {
	return light.type == LIGHT_SPOT || light.type == LIGHT_DIRECTIONAL || light.type == LIGHT_RECT || light.type == LIGHT_CAPSULE;
}

/*
================
AddArc

A part of an ellipse
================
*/
static void AddArc( idList<idVec3> &list, const idVec3 &center, const idVec3 &x, const idVec3 &y, float startDegrees, float endDegrees ) {
	const int	num = Max( 1, idMath::Ftoi( ( endDegrees - startDegrees ) / 360.0f * NUM_CIRCLE_LINES + 0.5f ) );
	idVec3		last;

	for ( int i = 0; i <= num; i++ ) {
		const float		angle = DEG2RAD( startDegrees + ( endDegrees - startDegrees ) * i / num );
		const idVec3	point = center + x * idMath::Cos( angle ) + y * idMath::Sin( angle );
		if ( i ) {
			list.Append( last );
			list.Append( point );
		}
		last = point;
	}
}

/*
================
AddLine
================
*/
static void AddLine( idList<idVec3> &list, const idVec3 &start, const idVec3 &end ) {
	list.Append( start );
	list.Append( end );
}

/*
================
AddRounded

A rectangle that has the distance radius from another one with half the size x and y
================
*/
static void AddRounded( idList<idVec3> &list, const idVec3 &center, const idVec3 &x, const idVec3 &y, const idVec3 &dirX, const idVec3 &dirY, float radius ) {
	for ( int i = 0; i < 4; i++ ) {
		const float		signX = ( i == 0 || i == 3 ) ? 1.0f : -1.0f;
		const float		signY = ( i < 2 ) ? 1.0f : -1.0f;
		const idVec3	corner = center + x * signX + y * signY;

		AddArc( list, corner, dirX * radius, dirY * radius, i * 90.0f, i * 90.0f + 90.0f );
		if ( i & 1 ) {
			AddLine( list, corner + dirX * ( signX * radius ), corner - y * ( 2.0f * signY ) + dirX * ( signX * radius ) );
		} else {
			AddLine( list, corner + dirY * ( signY * radius ), corner - x * ( 2.0f * signX ) + dirY * ( signY * radius ) );
		}
	}
}

/*
================
idEngineLevelLocal::GetWorldLight
================
*/
renderLight_t idEngineLevelLocal::GetWorldLight( const levelItem_t &item ) const {
	const levelInstance_t &	instance = instances[ item.instance ];
	renderLight_t			light = item.renderLight;

	light.origin = item.origin;
	light.axis = item.renderLight.axis * instance.axis;
	if ( light.type == LIGHT_POINT ) {
		light.axis.Identity();		// it's the same in all directions
	}
	return light;
}

/*
================
idEngineLevelLocal::GetLightLines

How far the selected lights shine
================
*/
void idEngineLevelLocal::GetLightLines( const levelView_t &view, idList<idVec3> &list ) const {
	idVec3 forward, right, up;

	list.SetNum( 0, false );
	ViewAxis( view, forward, right, up );
	for ( int i = 0; i < selection.Num(); i++ ) {
		const levelItem_t *item = selection[i].kind == SELECT_OBJECTS ? FindItem( selection[i].object ) : NULL;
		if ( !item || !item->hasLight ) {
			continue;
		}
		const renderLight_t	light = GetWorldLight( *item );
		const idVec3 &		origin = light.origin;
		const idMat3 &		axis = light.axis;
		const float			radius = light.radius;

		if ( light.type == LIGHT_POINT ) {
			for ( int j = 0; j < 3; j++ ) {
				// the others are only lines from the side
				if ( view.type == LEVELVIEW_3D || idMath::Fabs( forward[j] ) > 0.5f ) {
					AddArc( list, origin, axis[ ( j + 1 ) % 3 ] * radius, axis[ ( j + 2 ) % 3 ] * radius, 0.0f, 360.0f );
				}
			}
		} else if ( light.type == LIGHT_SPOT ) {
			for ( int j = 0; j < 2; j++ ) {
				const float		degrees = j ? light.innerAngle : light.outerAngle;
				const float		angle = DEG2RAD( degrees );
				const idVec3	middle = axis[0] * ( radius * idMath::Cos( angle ) );
				const float		width = radius * idMath::Sin( angle );

				AddArc( list, origin + middle, axis[1] * width, axis[2] * width, 0.0f, 360.0f );
				for ( int k = 0; k < 4 && j == 0; k++ ) {
					AddLine( list, origin, origin + middle + axis[ 1 + ( k >> 1 ) ] * ( k & 1 ? -width : width ) );
				}
				for ( int k = 1; k < 3 && j == 0; k++ ) {
					AddArc( list, origin, axis[0] * radius, axis[k] * radius, -degrees, degrees );
				}
			}
		} else if ( light.type == LIGHT_RECT ) {
			const idVec3 y = axis[1] * ( light.size.y * 0.5f );
			const idVec3 z = axis[2] * ( light.size.z * 0.5f );

			for ( int j = 0; j < 4; j++ ) {
				const float a = ( j == 0 || j == 3 ) ? 1.0f : -1.0f;
				const float b = ( j < 2 ) ? 1.0f : -1.0f;
				AddLine( list, origin + y * a + z * b, j & 1 ? origin + y * a - z * b : origin - y * a + z * b );
			}
			AddRounded( list, origin, y, z, axis[1], axis[2], radius );
			for ( int j = 1; j < 3; j++ ) {
				const idVec3 side = j == 1 ? y : z;
				AddArc( list, origin + side, axis[0] * radius, axis[j] * radius, 0.0f, 90.0f );
				AddArc( list, origin - side, axis[0] * radius, axis[j] * -radius, 0.0f, 90.0f );
				AddLine( list, origin + side + axis[0] * radius, origin - side + axis[0] * radius );
			}
		} else if ( light.type == LIGHT_CAPSULE ) {
			const idVec3 x = axis[0] * ( light.size.x * 0.5f );

			for ( int j = 1; j < 3; j++ ) {
				AddRounded( list, origin, x, vec3_origin, axis[0], axis[j], light.sourceRadius );
				AddRounded( list, origin, x, vec3_origin, axis[0], axis[j], radius );
			}
			AddArc( list, origin - x, axis[1] * radius, axis[2] * radius, 0.0f, 360.0f );
			AddArc( list, origin + x, axis[1] * radius, axis[2] * radius, 0.0f, 360.0f );
		} else if ( light.type == LIGHT_VOLUME ) {
			for ( int j = 0; j < 3; j++ ) {
				const int a = ( j + 1 ) % 3;
				const int b = ( j + 2 ) % 3;
				for ( int k = 0; k < 4; k++ ) {
					const idVec3 corner = origin + axis[a] * ( light.size[a] * ( k & 1 ? 0.5f : -0.5f ) ) + axis[b] * ( light.size[b] * ( k & 2 ? 0.5f : -0.5f ) );
					AddLine( list, corner - axis[j] * ( light.size[j] * 0.5f ), corner + axis[j] * ( light.size[j] * 0.5f ) );
				}
			}
		}
	}
}

/*
================
AimSide

Which axis of the light the arrow is on. A light that shines away from a flat view has it at its side, to turn it
================
*/
static int AimSide( const renderLight_t &light, const idVec3 &forward, bool isFlat ) {
	return isFlat && idMath::Fabs( light.axis[0] * forward ) > 0.98f ? 2 : 0;
}

/*
================
idEngineLevelLocal::GetLightHandles

Returns false if there isn't a single light that can be changed. The first position is where the arrow of the first
handle starts, if that one is for the direction
================
*/
bool idEngineLevelLocal::GetLightHandles( const levelView_t &view, idList<int> &handles, idList<idVec3> &positions ) const {
	const bool	isFlat = ( view.type != LEVELVIEW_3D );
	idVec3		forward, right, up;

	handles.SetNum( 0, false );
	positions.SetNum( 0, false );
	if ( creating || ( moving && !movingLight ) || insideObject || selection.Num() != 1 || selection[0].kind != SELECT_OBJECTS || !CanOverride() ) {
		return false;
	}
	const levelItem_t *item = FindItem( selection[0].object );
	if ( !item || !item->hasLight ) {
		return false;
	}
	const renderLight_t	light = GetWorldLight( *item );
	const float			pixel = UnitsPerPixel( view, light.origin );

	ViewAxis( view, forward, right, up );
	const auto add = [&handles, &positions, &light]( lightPart_t part, int side, const idVec3 &offset ) {
		handles.Append( HandleNumber( part, side ) );
		positions.Append( light.origin + offset );
	};
	// one that goes away from a flat view can't be dragged there
	const auto addDistance = [&]( lightPart_t part, int side, float distance ) {
		const idVec3 dir = HandleSide( light.axis, HandleNumber( part, side ) );
		if ( !isFlat || idMath::Fabs( dir * forward ) < 0.98f ) {
			add( part, side, dir * Max( distance, HANDLE_DISTANCE * pixel ) );
		}
	};

	if ( CanAim( light ) ) {
		const int		side = AimSide( light, forward, isFlat );
		const idVec3	dir = HandleSide( light.axis, HandleNumber( LIGHTPART_AIM, side ) );
		// as long on the screen from everywhere
		const float		length = isFlat ? idMath::Sqrt( Max( 0.0f, 1.0f - Square( dir * forward ) ) ) : 1.0f;
		add( LIGHTPART_AIM, side, dir * ( AIM_LENGTH * pixel / Max( length, 0.05f ) ) );
	}
	switch ( light.type ) {
		case LIGHT_POINT:
			for ( int i = 0; i < 6; i++ ) {
				addDistance( LIGHTPART_RADIUS, i, light.radius );
			}
			break;
		case LIGHT_SPOT:
			addDistance( LIGHTPART_RADIUS, 0, light.radius );
			for ( int i = 2; i < 6; i++ ) {
				const idVec3 dir = HandleSide( light.axis, HandleNumber( LIGHTPART_OUTER_ANGLE, i ) );
				// the angle can't be seen from its side
				if ( isFlat && idMath::Fabs( light.axis[0].Cross( dir ) * forward ) < 0.2f ) {
					continue;
				}
				for ( int j = 0; j < 2; j++ ) {
					const float angle = DEG2RAD( j ? light.innerAngle : light.outerAngle );
					add( j ? LIGHTPART_INNER_ANGLE : LIGHTPART_OUTER_ANGLE, i,
						( light.axis[0] * idMath::Cos( angle ) + dir * idMath::Sin( angle ) ) * ( Max( light.radius, HANDLE_DISTANCE * 2.0f * pixel ) * ( j ? INNER_POSITION : 1.0f ) ) );
				}
			}
			break;
		case LIGHT_RECT:
			addDistance( LIGHTPART_RADIUS, 0, light.radius );
			for ( int i = 2; i < 6; i++ ) {
				addDistance( i < 4 ? LIGHTPART_WIDTH : LIGHTPART_HEIGHT, i, light.size[ i >> 1 ] * 0.5f );
			}
			break;
		case LIGHT_CAPSULE:
			for ( int i = 0; i < 6; i++ ) {
				addDistance( i < 2 ? LIGHTPART_LENGTH : LIGHTPART_RADIUS, i, i < 2 ? light.size.x * 0.5f : light.radius );
			}
			break;
		case LIGHT_VOLUME:
			for ( int i = 0; i < 6; i++ ) {
				addDistance( (lightPart_t)( LIGHTPART_LENGTH + ( i >> 1 ) ), i, light.size[ i >> 1 ] * 0.5f );
			}
			break;
		default:
			break;
	}
	return true;
}

/*
================
idEngineLevelLocal::GetAimLines

The arrow to the first handle, if that's the one for the direction
================
*/
void idEngineLevelLocal::GetAimLines( const levelView_t &view, const idList<int> &handles, const idList<idVec3> &positions, idList<idVec3> &list ) const {
	idVec3 forward, right, up;

	list.SetNum( 0, false );
	if ( handles.Num() == 0 || HandlePart( handles[0] ) != LIGHTPART_AIM ) {
		return;
	}
	const idVec3	origin = GetWorldLight( *FindItem( selection[0].object ) ).origin;
	const float		size = UnitsPerPixel( view, positions[0] ) * 8.0f;
	idVec3			dir = positions[0] - origin;
	idVec3			side;

	ViewAxis( view, forward, right, up );
	AddLine( list, origin, positions[0] );
	dir.Normalize();
	side = dir.Cross( forward );
	if ( side.Normalize() < 0.01f ) {
		return;
	}
	for ( int i = -1; i <= 1; i += 2 ) {
		AddLine( list, positions[0] + dir * size * 1.5f, positions[0] - dir * size + side * ( size * i ) );
	}
}

/*
================
idEngineLevelLocal::FindLightHandle
================
*/
int idEngineLevelLocal::FindLightHandle( const levelView_t &view, float x, float y ) const {
	idList<int>		handles;
	idList<idVec3>	positions;
	float			best = HANDLE_PIXELS;
	int				found = 0;

	GetLightHandles( view, handles, positions );
	for ( int i = 0; i < handles.Num(); i++ ) {
		idVec2	position;
		float	depth;
		if ( !ToView( view, positions[i], position, depth ) ) {
			continue;
		}
		const float distance = ( position - idVec2( x, y ) ).Length();
		if ( distance < best ) {
			best = distance;
			found = handles[i];
		}
	}
	return found;
}

/*
================
idEngineLevelLocal::GetLightPoint

What the mouse is at: a distance from the light, or an angle in degrees
================
*/
bool idEngineLevelLocal::GetLightPoint( const levelView_t &view, float x, float y, float &value ) const {
	const lightPart_t	part = HandlePart( moveAxes );
	const idVec3		side = HandleSide( startLight.axis, moveAxes );
	idVec3				start, dir, forward, right, up;

	MouseRay( view, x, y, start, dir );
	const idVec3 offset = start - startLight.origin;

	if ( part == LIGHTPART_AIM ) {
		// only for the flat views
		ViewAxis( view, forward, right, up );
		value = RAD2DEG( idMath::ATan( offset * up, offset * right ) );
		return true;
	}
	if ( part == LIGHTPART_OUTER_ANGLE || part == LIGHTPART_INNER_ANGLE ) {
		const idVec3	normal = startLight.axis[0].Cross( side );
		const float		det = dir * normal;
		if ( idMath::Fabs( det ) < 0.02f ) {
			return false;
		}
		const float distance = -( offset * normal ) / det;
		if ( view.type == LEVELVIEW_3D && distance <= 0.0f ) {
			return false;
		}
		const idVec3 point = offset + dir * distance;
		value = RAD2DEG( idMath::ATan( point * side, point * startLight.axis[0] ) );
		return true;
	}
	// the closest point to the ray
	const float	a = dir * side;
	const float	det = 1.0f - a * a;
	if ( det < 0.0001f ) {
		return false;
	}
	value = ( offset * side - a * ( offset * dir ) ) / det;
	return idMath::Fabs( value ) < MAX_DISTANCE;
}

/*
================
idEngineLevelLocal::BeginLightMove
================
*/
bool idEngineLevelLocal::BeginLightMove( const levelView_t &view, float x, float y, int handle ) {
	idList<int>		handles;
	idList<idVec3>	positions;

	if ( !GetLightHandles( view, handles, positions ) || handles.FindIndex( handle ) == -1 ) {
		return false;
	}
	const levelItem_t &item = *FindItem( selection[0].object );
	oldLight = item.renderLight;
	startLight = GetWorldLight( item );
	moveAxes = handle;
	moveDistance.Zero();
	moveText = "";
	lightKeys.Clear();
	movingLight = GetLightPoint( view, x, y, lightStart );
	return movingLight;
}

/*
================
idEngineLevelLocal::AimLight

The light keeps how it's turned around its direction
================
*/
bool idEngineLevelLocal::AimLight( const levelView_t &view, float x, float y, float grid, idMat3 &axis ) const {
	const idMat3 &	old = startLight.axis;
	idVec3			start, dir, forward, right, up;

	ViewAxis( view, forward, right, up );
	if ( view.type != LEVELVIEW_3D ) {
		const idVec3	side = HandleSide( old, moveAxes );
		const float		oldAngle = RAD2DEG( idMath::ATan( side * up, side * right ) );
		float			angle;

		GetLightPoint( view, x, y, angle );
		angle = oldAngle + idMath::AngleNormalize180( angle - lightStart );
		if ( grid > 0.0f ) {
			angle = idMath::Rint( angle / AIM_STEP ) * AIM_STEP;
		}
		// everything turns around the direction of the view
		const float s = idMath::Sin( DEG2RAD( angle - oldAngle ) );
		const float c = idMath::Cos( DEG2RAD( angle - oldAngle ) );
		for ( int i = 0; i < 3; i++ ) {
			const float a = old[i] * right;
			const float b = old[i] * up;
			axis[i] = forward * ( old[i] * forward ) + right * ( a * c - b * s ) + up * ( a * s + b * c );
		}
		return true;
	}

	// at what is under the mouse
	float nearest = MAX_DISTANCE;
	MouseRay( view, x, y, start, dir );
	for ( int i = 0; i < items.Num(); i++ ) {
		float	distance;
		int		face;
		if ( items[i]->object != selection[0].object && TraceItem( *items[i], start, dir, false, distance, face ) ) {
			nearest = Min( nearest, distance );
		}
	}
	idVec3 aim = start + dir * nearest - startLight.origin;
	if ( aim.Normalize() < 1.0f ) {
		return false;
	}
	for ( int i = 0; i < 3 && grid > 0.0f; i++ ) {
		if ( idMath::Fabs( aim[i] ) > idMath::Cos( DEG2RAD( AIM_SNAP ) ) ) {
			const float sign = aim[i] < 0.0f ? -1.0f : 1.0f;
			aim.Zero();
			aim[i] = sign;
		}
	}

	idAngles angles = old.ToAngles();
	if ( idMath::Fabs( old[0].z ) > 0.999f ) {
		// it has no yaw of its own there, but its upper side has one
		const idVec3 top = old[0].z < 0.0f ? old[2] : -old[2];
		angles.yaw = RAD2DEG( idMath::ATan( top.y, top.x ) );
		angles.roll = 0.0f;
	}
	const idAngles aimed = aim.ToAngles();
	angles.pitch = aimed.pitch;
	if ( idMath::Fabs( aim.z ) < 0.9999f ) {
		angles.yaw = aimed.yaw;
	}
	axis = angles.ToMat3();
	return true;
}

/*
================
idEngineLevelLocal::DragLightMove
================
*/
void idEngineLevelLocal::DragLightMove( const levelView_t &view, float x, float y, float grid ) {
	const lightPart_t	part = HandlePart( moveAxes );
	levelItem_t *		item = NULL;
	float				value = 0.0f;
	idStr				text;

	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->object == selection[0].object && items[i]->instance == openInstance ) {
			item = items[i];
		}
	}
	if ( !item ) {
		return;
	}
	renderLight_t &light = item->renderLight;

	const auto snap = [grid]( float number, float step, float minimum, float maximum ) {
		number = ( grid > 0.0f ) ? idMath::Rint( number / step ) * step : idMath::Rint( number * 100.0f ) * 0.01f;
		return idMath::ClampFloat( minimum, maximum, number );
	};
	const auto setKey = [this, &text]( const char *key, const float *numbers, int num, const char *name, const char *unit ) {
		text = "";
		MapFile_AppendFloats( text, numbers, num );
		lightKeys.Set( key, text );
		moveText = va( "%s %s%s", name, text.c_str(), unit );
	};

	if ( part == LIGHTPART_AIM ) {
		idMat3 axis;
		if ( !AimLight( view, x, y, grid, axis ) ) {
			return;
		}
		light.axis = axis * instances[ openInstance ].axis.Transpose();
		for ( int i = 0; i < 9; i++ ) {
			float &number = light.axis[ i / 3 ][ i % 3 ];
			// turning leaves tiny differences
			if ( idMath::Fabs( number - idMath::Rint( number ) ) < 0.000001f ) {
				number = idMath::Rint( number );
			}
		}
		MapFile_AppendFloats( text, light.axis.ToFloatPtr(), 9 );
		lightKeys.Set( "rotation", text );
		const idAngles angles = axis.ToAngles();
		moveText = va( "pitch %d, yaw %d", idMath::Ftoi( idMath::Rint( idMath::AngleNormalize180( angles.pitch ) ) ), idMath::Ftoi( idMath::Rint( idMath::AngleNormalize360( angles.yaw ) ) ) );
	} else if ( !GetLightPoint( view, x, y, value ) ) {
		return;
	} else if ( part == LIGHTPART_RADIUS ) {
		light.radius = snap( oldLight.radius + value - lightStart, grid, Max( grid, 1.0f ), MAX_DISTANCE );
		setKey( "radius", &light.radius, 1, "radius", "" );
	} else if ( part == LIGHTPART_OUTER_ANGLE ) {
		light.outerAngle = snap( oldLight.outerAngle + value - lightStart, 1.0f, 1.0f, 85.0f );
		light.innerAngle = Min( oldLight.innerAngle, light.outerAngle );
		setKey( "outer_angle", &light.outerAngle, 1, "outer angle", " degrees" );
	} else if ( part == LIGHTPART_INNER_ANGLE ) {
		light.innerAngle = snap( oldLight.innerAngle + value - lightStart, 1.0f, 0.0f, light.outerAngle );
		setKey( "inner_angle", &light.innerAngle, 1, "inner angle", " degrees" );
	} else {
		// both sides, so the middle stays where it is
		static const char * const	keys[3] = { "length", "width", "height" };
		const int					axis = part - LIGHTPART_LENGTH;

		light.size[ axis ] = snap( oldLight.size[ axis ] + ( value - lightStart ) * 2.0f, grid, light.type == LIGHT_CAPSULE ? 0.0f : Max( grid, 1.0f ), MAX_DISTANCE );
		if ( light.type == LIGHT_VOLUME ) {
			setKey( "size", light.size.ToFloatPtr(), 3, "size", "" );
		} else {
			setKey( keys[ axis ], &light.size[ axis ], 1, keys[ axis ], "" );
		}
	}
	if ( !memcmp( &light, &oldLight, sizeof( light ) ) ) {
		lightKeys.Clear();		// it's back where it was
	}
	PlaceItem( *item );
}

/*
================
idEngineLevelLocal::EndLightMove

The light is like before, until the text changes
================
*/
void idEngineLevelLocal::EndLightMove( void ) {
	movingLight = false;
	moveText = "";
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->object == selection[0].object && items[i]->instance == openInstance ) {
			items[i]->renderLight = oldLight;
			PlaceItem( *items[i] );
		}
	}
}

/*
================
idEngineLevelLocal::MakeLightEdits
================
*/
void idEngineLevelLocal::MakeLightEdits( idList<levelTextEdit_t> &edits ) const {
	const idLevelObject &	object = *selection[0].object;
	const levelFile_t &		file = *files[ IsOverriding() ? 0 : instances[ openInstance ].file ];
	idHashIndex				hash;
	idStrList				ids;

	AddIdEdits( edits, file.text, *file.block, hash, ids );
	if ( IsOverriding() ) {
		const idDeclBlock *	prefab = NULL;
		idStr				blocks;
		AddOverrideEdits( edits, object, lightKeys, prefab, blocks );
		if ( blocks.Length() ) {
			AddBlocksEdit( edits, file.text, *prefab, blocks );
		}
		return;
	}
	for ( int i = 0; i < lightKeys.GetNumKeyVals(); i++ ) {
		AddValueEdit( edits, file.text, *object.block, lightKeys.GetKeyVal( i )->GetKey(), lightKeys.GetKeyVal( i )->GetValue() );
	}
}
