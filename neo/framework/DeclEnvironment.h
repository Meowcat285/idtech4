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

#ifndef __DECLENVIRONMENT_H__
#define __DECLENVIRONMENT_H__

#include "idlib/math/Vector.h"
#include "framework/DeclManager.h"

/*
===============================================================================

	idDeclEnvironment

	How the finished picture of a level looks, see docs/Environments.md

===============================================================================
*/

// the same as in tonemap.slang
KEY_ENUM
typedef enum {
	TONEMAP_NONE,
	TONEMAP_NEUTRAL,
	TONEMAP_FILMIC
} toneMapping_t;

typedef struct environment_s {
	KEY_RANGE( "exposure", "0", -8.0f, 8.0f )
	float					exposure;			// each step of 1 doubles the light, and -1 halves it
	KEY( "toneMapping", "neutral" )
	toneMapping_t			toneMapping;		// what happens to light that is brighter than the screen: none cuts it off, neutral only changes bright colors, filmic has more contrast
	KEY_RANGE( "bloomStrength", "0.4", 0.0f, 2.0f )
	float					bloomStrength;		// how much bright places glow, 0 turns it off
	KEY_RANGE( "bloomThreshold", "1", 0.0f, 10.0f )
	float					bloomThreshold;		// only what is brighter than this glows. 1 is as bright as the screen can be
	KEY_RANGE( "bloomSpread", "0.6", 0.0f, 1.0f )
	float					bloomSpread;		// how far the glow reaches
	KEY_OPTIONS( "tint", FIELD_COLOR, "1 1 1", "" )
	idVec3					tint;				// the picture is multiplied by this color
	KEY_RANGE( "saturation", "1", 0.0f, 2.0f )
	float					saturation;			// 0 is black and white
	KEY_RANGE( "contrast", "1", 0.5f, 2.0f )
	float					contrast;			// above 1, dark places get darker and bright ones brighter

							// something between two others. The tone mapping changes halfway
	void					Lerp( const environment_s &from, const environment_s &to, float fraction );
} environment_t;

class idDeclEnvironment : public idDecl {
public:
	DECL_PROTOTYPE( "environment", "environments", "how the picture of a level looks: brightness, glow and colors" )

							idDeclEnvironment( void );

	virtual size_t			Size( void ) const;
	virtual const char *	DefaultDefinition( void ) const;
	virtual bool			Parse( const char *text, const int textLength );
	virtual void			FreeData( void );
	virtual bool			GetBlockFields( const char *blockType, idFieldList &fields ) const;
	virtual bool			IsOutdated( void ) const;

							// for levels without an environment
	static void				SetDefaults( environment_t &settings );

	environment_t			settings;

private:
	int						inheritedChecksum;	// of the environments that this one gets settings from, 0 if there are none
};

#endif /* !__DECLENVIRONMENT_H__ */
