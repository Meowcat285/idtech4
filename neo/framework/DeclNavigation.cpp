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

#include "framework/DeclNavigation.h"

FIELD_TABLE( idDeclNavigation )
	FIELD(			"mins",				FIELD_VECTOR,	"-16 -16 0",	"lowest corner of the largest character that uses the mesh, relative to its feet" )
	FIELD(			"maxs",				FIELD_VECTOR,	"16 16 72",		"highest corner of the largest character that uses the mesh, relative to its feet" )
	FIELD(			"maxStepHeight",	FIELD_FLOAT,	"18",			"how high a step can be" )
	FIELD_RANGE(	"minFloorCos",		FIELD_FLOAT,	"0.7",			"cosine of the steepest slope, 0.7 is about 45 degrees", 0.0f, 1.0f )
	FIELD(			"ledgeDistance",	FIELD_FLOAT,	"8",			"how close the middle of a character gets to a drop" )
	FIELD(			"cellSize",			FIELD_FLOAT,	"2",			"how exact the mesh is, smaller values take longer to build" )
	FIELD(			"tileSize",			FIELD_FLOAT,	"512",			"length of the square tiles that the mesh is made of" )
END_FIELD_TABLE

DECL_DECLARATION( idDeclNavigation );

/*
================
idDeclNavigation::idDeclNavigation
================
*/
idDeclNavigation::idDeclNavigation( void ) {
	SetDefaults();
}

/*
================
idDeclNavigation::SetDefaults
================
*/
void idDeclNavigation::SetDefaults( void ) {
	settings.bounds = idBounds( idVec3( -16.0f, -16.0f, 0.0f ), idVec3( 16.0f, 16.0f, 72.0f ) );
	settings.maxStepHeight = 18.0f;
	settings.minFloorCos = 0.7f;
	settings.ledgeDistance = 8.0f;
	settings.cellSize = 2.0f;
	settings.tileSize = 512.0f;
}

/*
================
idDeclNavigation::Size
================
*/
size_t idDeclNavigation::Size( void ) const {
	return sizeof( idDeclNavigation );
}

/*
================
idDeclNavigation::DefaultDefinition
================
*/
const char *idDeclNavigation::DefaultDefinition( void ) const {
	return "{ }";
}

/*
================
idDeclNavigation::GetBlockFields
================
*/
bool idDeclNavigation::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	return !blockType[0] && fields.AddTable( "idDeclNavigation" );
}

/*
================
idDeclNavigation::FreeData
================
*/
void idDeclNavigation::FreeData( void ) {
	SetDefaults();
}

/*
================
idDeclNavigation::Parse
================
*/
bool idDeclNavigation::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	SetDefaults();
	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}

	block.GetFloats( "mins", settings.bounds[0].ToFloatPtr(), 3 );
	block.GetFloats( "maxs", settings.bounds[1].ToFloatPtr(), 3 );
	settings.maxStepHeight = block.GetFloat( "maxStepHeight", settings.maxStepHeight );
	settings.minFloorCos = block.GetFloat( "minFloorCos", settings.minFloorCos );
	settings.ledgeDistance = block.GetFloat( "ledgeDistance", settings.ledgeDistance );
	settings.cellSize = block.GetFloat( "cellSize", settings.cellSize );
	settings.tileSize = block.GetFloat( "tileSize", settings.tileSize );

	if ( settings.bounds.IsCleared() || settings.bounds[1].x <= 0.0f || settings.bounds[1].z <= 0.0f ) {
		common->Warning( "navigation '%s' in %s has no valid size", GetName(), GetFileName() );
		MakeDefault();
		return false;
	}
	if ( settings.cellSize < 0.5f ) {
		common->Warning( "the cellSize of navigation '%s' in %s has to be 0.5 or more", GetName(), GetFileName() );
		settings.cellSize = 0.5f;
	}
	// a tile has 16 to 1024 cells on each side
	settings.tileSize = idMath::ClampFloat( settings.cellSize * 16.0f, settings.cellSize * 1024.0f, settings.tileSize );

	return true;
}
