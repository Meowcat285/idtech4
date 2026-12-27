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

#ifndef __DECLNAVIGATION_H__
#define __DECLNAVIGATION_H__

#include "idlib/bv/Bounds.h"
#include "framework/DeclManager.h"

/*
===============================================================================

	idDeclNavigation

	The size of characters that share a navigation mesh, and how it is made.
	Each level gets a mesh for every one of these decls that its characters use.

===============================================================================
*/

typedef struct navSettings_s {
	idBounds				bounds;			// of the largest character
	float					maxStepHeight;
	float					minFloorCos;	// of the steepest slope
	float					ledgeDistance;	// how close the middle of a character may get to a drop
	float					cellSize;		// details that are smaller than this can get lost
	float					tileSize;		// the mesh consists of squares with this size, no area is larger
} navSettings_t;

class idDeclNavigation : public idDecl {
public:
	DECL_PROTOTYPE( "navigation", "navigation", "how large characters are and how high they can climb" )

							idDeclNavigation( void );

	virtual size_t			Size( void ) const;
	virtual const char *	DefaultDefinition( void ) const;
	virtual bool			Parse( const char *text, const int textLength );
	virtual bool			GetBlockFields( const char *blockType, idFieldList &fields ) const;
	virtual void			FreeData( void );

	const navSettings_t &	GetSettings( void ) const { return settings; }

private:
	navSettings_t			settings;

	void					SetDefaults( void );
};

#endif /* !__DECLNAVIGATION_H__ */
