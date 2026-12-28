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

#ifndef __DECLTABLE_H__
#define __DECLTABLE_H__

#include "idlib/containers/List.h"
#include "framework/DeclManager.h"

/*
===============================================================================

	idTableCurve

	A curve through points at any position. It has the same value at its ends for
	everything before the first and after the last point.

===============================================================================
*/

KEY_ENUM
typedef enum {
	TABLE_LINEAR,			// straight lines
	TABLE_SPLINE,			// a smooth curve, which never goes higher or lower than the points beside it
	TABLE_STEP,				// keeps the value of a point up to the next one
	NUM_TABLE_TYPES
} tableType_t;

class idTableCurve {
public:
							idTableCurve( void ) { Clear(); }

	void					Clear( void );
							// two points with the same x are a jump from the first one to the second
	void					AddPoint( float x, float y );
							// call this after everything else was set
	void					Finish( void );

							// the value for any input
	float					Lookup( float x ) const;
							// the same for an input in the range, without clamping or repeating it
	float					Evaluate( float x ) const;

	int						NumPoints( void ) const { return points.Num(); }
	size_t					Allocated( void ) const { return points.Allocated(); }

	KEY( "type", "linear" )
	tableType_t				type;	// what is between the points: linear has straight lines, spline is a smooth curve, and step keeps the value of a point up to the next one
	KEY( "xMin", "0" )
	float					xMin;	// lowest input. The first and the last point are the range if xMax isn't higher than this
	KEY( "xMax", "0" )
	float					xMax;	// highest input
	KEY( "yMin", "0" )
	float					yMin;	// lowest value. There is no limit if yMax isn't higher than this
	KEY( "yMax", "0" )
	float					yMax;	// highest value
	KEY( "clamp", "0" )
	bool					clamp;	// inputs outside of the range have the value at its end, otherwise the table repeats

private:
	typedef struct point_s {
		float				x;
		float				y;
		float				slope;			// for splines
	} point_t;

	idList<point_t>			points;			// sorted by x

	bool					FindSegment( int from, int step, float &width, float &slope ) const;
};

/*
===============================================================================

	tables are used to map a floating point input value to a floating point
	output value, with optional wrap / clamp and interpolation

===============================================================================
*/

class idDeclTable : public idDecl {
public:
	DECL_PROTOTYPE( "table", "materials/tables", "a curve that materials and scripts look up, such as a flicker" )

	virtual size_t			Size( void ) const;
	virtual const char *	DefaultDefinition( void ) const;
	virtual bool			Parse( const char *text, const int textLength );
	virtual bool			GetBlockFields( const char *blockType, idFieldList &fields ) const;
	virtual void			FreeData( void );

							// virtual, because the game library uses it too
	virtual float			TableLookup( float index ) const;

private:
	idTableCurve			curve;
};

#endif /* !__DECLTABLE_H__ */
