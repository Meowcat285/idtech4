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
#include "idlib/math/Math.h"

#include "framework/Common.h"
#include "framework/DeclTable.h"

static const char *tableTypeNames[NUM_TABLE_TYPES] = { "linear", "spline", "step" };

FIELD_TABLE( idDeclTable )
	FIELD_OPTIONS(	"type",		FIELD_CHOICE,	"linear",	"what is between the points: linear has straight lines, spline is a smooth curve, and step keeps the value of a point up to the next one", "linear;spline;step" )
	FIELD(			"xMin",		FIELD_FLOAT,	"0",		"lowest input. The first and the last point are the range if xMax isn't higher than this" )
	FIELD(			"xMax",		FIELD_FLOAT,	"0",		"highest input" )
	FIELD(			"yMin",		FIELD_FLOAT,	"0",		"lowest value. There is no limit if yMax isn't higher than this" )
	FIELD(			"yMax",		FIELD_FLOAT,	"0",		"highest value" )
	FIELD(			"clamp",	FIELD_BOOL,		"0",		"inputs outside of the range have the value at its end, otherwise the table repeats" )
	FIELD_LIST(		"point",	FIELD_NUMBERS,	"an input and the value there", "" )
END_FIELD_TABLE

DECL_DECLARATION( idDeclTable );

/*
===============================================================================

	idTableCurve

===============================================================================
*/

/*
=================
idTableCurve::Clear
=================
*/
void idTableCurve::Clear( void ) {
	type = TABLE_LINEAR;
	xMin = xMax = 0.0f;
	yMin = yMax = 0.0f;
	clamp = false;
	points.Clear();
}

/*
=================
idTableCurve::TypeForName
=================
*/
int idTableCurve::TypeForName( const char *name ) {
	for( int i = 0; i < NUM_TABLE_TYPES; i++ ) {
		if ( idStr::Icmp( name, tableTypeNames[i] ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
=================
idTableCurve::AddPoint
=================
*/
void idTableCurve::AddPoint( float x, float y ) {
	point_t	point;
	int		i;

	point.x = x;
	point.y = y;
	point.slope = 0.0f;
	for( i = points.Num(); i > 0 && points[i - 1].x > x; i-- ) {
	}
	points.Insert( point, i );
}

/*
=================
idTableCurve::FindSegment

The line that starts at a point and goes to the one before or after it. Returns false if there is none
=================
*/
bool idTableCurve::FindSegment( int from, int step, float &width, float &slope ) const {
	const int	last = points.Num() - 1;
	int			to = from + step;

	if ( to < 0 || to > last ) {
		// goes on at the other end, if the curve repeats without a jump
		if ( clamp || last < 2 || xMin != points[0].x || xMax != points[last].x || points[0].y != points[last].y ) {
			return false;
		}
		from = ( step < 0 ) ? last : 0;
		to = from + step;
	}
	width = idMath::Fabs( points[to].x - points[from].x );
	if ( width <= 0.0f ) {
		return false;
	}
	slope = ( points[to].y - points[from].y ) / ( points[to].x - points[from].x );
	return true;
}

/*
=================
idTableCurve::Finish

The slopes are from M. Steffen, "A simple method for monotonic interpolation in one dimension", 1990
=================
*/
void idTableCurve::Finish( void ) {
	float width[2], slope[2];

	if ( !points.Num() ) {
		return;
	}
	if ( xMax <= xMin ) {
		xMin = points[0].x;
		xMax = points[points.Num() - 1].x;
	}

	for( int i = 0; i < points.Num(); i++ ) {
		const bool before = FindSegment( i, -1, width[0], slope[0] );
		const bool after = FindSegment( i, 1, width[1], slope[1] );

		if ( before && after ) {
			if ( slope[0] * slope[1] <= 0.0f ) {
				points[i].slope = 0.0f;
				continue;
			}
			const float middle = ( slope[0] * width[1] + slope[1] * width[0] ) / ( width[0] + width[1] );
			const float limit = 2.0f * Min( idMath::Fabs( slope[0] ), idMath::Fabs( slope[1] ) );
			points[i].slope = idMath::ClampFloat( -limit, limit, middle );
		} else if ( before || after ) {
			// at an end, a parabola through this point and the next two
			const int	side = after ? 1 : 0;
			const int	step = after ? 1 : -1;
			float		nextWidth, nextSlope;

			points[i].slope = slope[side];
			if ( FindSegment( i + step, step, nextWidth, nextSlope ) ) {
				const float part = width[side] / ( width[side] + nextWidth );
				const float end = slope[side] * ( 1.0f + part ) - nextSlope * part;
				const float limit = 2.0f * idMath::Fabs( slope[side] );
				points[i].slope = ( end * slope[side] <= 0.0f ) ? 0.0f : idMath::ClampFloat( -limit, limit, end );
			}
		} else {
			points[i].slope = 0.0f;
		}
	}
}

/*
=================
idTableCurve::Evaluate
=================
*/
float idTableCurve::Evaluate( float x ) const {
	float value;

	if ( !points.Num() ) {
		return 1.0f;
	}

	// the first point after x
	int low = 0;
	int high = points.Num();
	while( low < high ) {
		const int middle = ( low + high ) >> 1;
		if ( points[middle].x <= x ) {
			low = middle + 1;
		} else {
			high = middle;
		}
	}

	if ( low == 0 ) {
		value = points[0].y;
	} else if ( low == points.Num() || type == TABLE_STEP ) {
		value = points[low - 1].y;
	} else {
		const point_t &	from = points[low - 1];
		const point_t &	to = points[low];
		const float		width = to.x - from.x;
		const float		frac = ( x - from.x ) / width;

		if ( type == TABLE_SPLINE ) {
			const float back = 1.0f - frac;
			value = back * back * ( ( 1.0f + 2.0f * frac ) * from.y + frac * width * from.slope ) +
					frac * frac * ( ( 1.0f + 2.0f * back ) * to.y - back * width * to.slope );
		} else {
			value = from.y * ( 1.0f - frac ) + to.y * frac;
		}
	}
	return ( yMax > yMin ) ? idMath::ClampFloat( yMin, yMax, value ) : value;
}

/*
=================
idTableCurve::Lookup
=================
*/
float idTableCurve::Lookup( float x ) const {
	const float range = xMax - xMin;

	if ( clamp || range <= 0.0f ) {
		return Evaluate( idMath::ClampFloat( xMin, Max( xMin, xMax ), x ) );
	}
	if ( x < xMin || x >= xMax ) {
		x -= range * idMath::Floor( ( x - xMin ) / range );
	}
	return Evaluate( x );
}

/*
===============================================================================

	idDeclTable

===============================================================================
*/

/*
=================
idDeclTable::TableLookup
=================
*/
float idDeclTable::TableLookup( float index ) const {
	return curve.Lookup( index );
}

/*
=================
idDeclTable::Size
=================
*/
size_t idDeclTable::Size( void ) const {
	return sizeof( idDeclTable ) + curve.Allocated();
}

/*
=================
idDeclTable::FreeData
=================
*/
void idDeclTable::FreeData( void ) {
	curve.Clear();
}

/*
=================
idDeclTable::DefaultDefinition
=================
*/
const char *idDeclTable::DefaultDefinition( void ) const {
	return "{ point 0 1 }";
}

/*
=================
idDeclTable::GetBlockFields
=================
*/
bool idDeclTable::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	return !blockType[0] && fields.AddTable( "idDeclTable" );
}

/*
=================
idDeclTable::Parse
=================
*/
bool idDeclTable::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}

	curve.Clear();

	const char *typeName = block.GetString( "type", tableTypeNames[TABLE_LINEAR] );
	const int type = idTableCurve::TypeForName( typeName );
	if ( type == -1 ) {
		common->Warning( "table '%s' has the unknown type '%s'", GetName(), typeName );
	} else {
		curve.type = (tableType_t)type;
	}
	curve.xMin = block.GetFloat( "xMin" );
	curve.xMax = block.GetFloat( "xMax" );
	curve.yMin = block.GetFloat( "yMin" );
	curve.yMax = block.GetFloat( "yMax" );
	curve.clamp = block.GetBool( "clamp" );

	for( int i = block.FindValue( "point" ); i != -1; i = block.FindValue( "point", i ) ) {
		float		point[2];
		const char *number = block.GetValue( i ).value;
		int			j;

		for( j = 0; j < 2; j++ ) {
			char *end;
			point[j] = strtod( number, &end );
			if ( end == number ) {
				break;
			}
			for( number = end; *number == ' ' || *number == ','; number++ ) {
			}
		}
		if ( j < 2 || *number ) {
			common->Warning( "table '%s' has the point '%s', which isn't two numbers", GetName(), block.GetValue( i ).value.c_str() );
			MakeDefault();
			return false;
		}
		curve.AddPoint( point[0], point[1] );
	}

	if ( !curve.NumPoints() ) {
		common->Warning( "table '%s' has no points", GetName() );
		MakeDefault();
		return false;
	}
	curve.Finish();

	return true;
}
