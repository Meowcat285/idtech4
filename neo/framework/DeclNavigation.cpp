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

DECL_DECLARATION( idDeclNavigation );

/*
================
idDeclNavigation::idDeclNavigation
================
*/
idDeclNavigation::idDeclNavigation( void ) {
	idDeclBlock().SetMembers( "navSettings_t", &settings );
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
	return !blockType[0] && fields.AddTable( "navSettings_t" );
}

/*
================
idDeclNavigation::FreeData
================
*/
void idDeclNavigation::FreeData( void ) {
	idDeclBlock().SetMembers( "navSettings_t", &settings );
}

/*
================
idDeclNavigation::Parse
================
*/
bool idDeclNavigation::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}

	block.SetMembers( "navSettings_t", &settings );

	if ( settings.mins.x > settings.maxs.x || settings.maxs.x <= 0.0f || settings.maxs.z <= 0.0f ) {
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
