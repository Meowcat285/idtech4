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

#include "framework/DeclEnvironment.h"

FIELD_TABLE( idDeclEnvironment )
	FIELD_OPTIONS(	"inherit",			FIELD_DECL,		"",			"environment that this one gets all settings from that it doesn't have itself", "environment" )
END_FIELD_TABLE

// headings in editors
static const struct {
	const char *	field;
	const char *	group;
} environmentGroups[] = {
	{ "exposure",		"Brightness" },
	{ "toneMapping",	"Brightness" },
	{ "bloomStrength",	"Bloom" },
	{ "bloomThreshold",	"Bloom" },
	{ "bloomSpread",	"Bloom" },
	{ "tint",			"Color" },
	{ "saturation",		"Color" },
	{ "contrast",		"Color" }
};

DECL_DECLARATION( idDeclEnvironment );

/*
=================
Lerp
=================
*/
static float Lerp( float from, float to, float fraction ) {
	return from + ( to - from ) * fraction;
}

/*
=================
environment_t::Lerp
=================
*/
void environment_t::Lerp( const environment_s &from, const environment_s &to, float fraction ) {
	exposure = ::Lerp( from.exposure, to.exposure, fraction );
	toneMapping = fraction < 0.5f ? from.toneMapping : to.toneMapping;
	bloomStrength = ::Lerp( from.bloomStrength, to.bloomStrength, fraction );
	bloomThreshold = ::Lerp( from.bloomThreshold, to.bloomThreshold, fraction );
	bloomSpread = ::Lerp( from.bloomSpread, to.bloomSpread, fraction );
	tint = from.tint + ( to.tint - from.tint ) * fraction;
	saturation = ::Lerp( from.saturation, to.saturation, fraction );
	contrast = ::Lerp( from.contrast, to.contrast, fraction );
}

/*
=================
idDeclEnvironment::idDeclEnvironment
=================
*/
idDeclEnvironment::idDeclEnvironment( void ) {
	FreeData();
}

/*
=================
idDeclEnvironment::SetDefaults
=================
*/
void idDeclEnvironment::SetDefaults( environment_t &settings ) {
	idDeclBlock().SetMembers( "environment_t", &settings );
}

/*
=================
idDeclEnvironment::Size
=================
*/
size_t idDeclEnvironment::Size( void ) const {
	return sizeof( idDeclEnvironment );
}

/*
=================
idDeclEnvironment::DefaultDefinition
=================
*/
const char *idDeclEnvironment::DefaultDefinition( void ) const {
	return "{ }";
}

/*
=================
idDeclEnvironment::FreeData
=================
*/
void idDeclEnvironment::FreeData( void ) {
	SetDefaults( settings );
	inheritedChecksum = 0;
}

/*
=================
idDeclEnvironment::GetBlockFields
=================
*/
bool idDeclEnvironment::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	if ( blockType[0] || !fields.AddTable( "idDeclEnvironment" ) || !fields.AddTable( "environment_t" ) ) {
		return false;
	}
	for ( int i = 0; i < (int)( sizeof( environmentGroups ) / sizeof( environmentGroups[0] ) ); i++ ) {
		const int index = fields.Find( environmentGroups[i].field );
		if ( index != -1 ) {
			fields[index].group = environmentGroups[i].group;
		}
	}
	SetInheritedDefaults( fields );
	return true;
}

/*
=================
idDeclEnvironment::IsOutdated
=================
*/
bool idDeclEnvironment::IsOutdated( void ) const {
	return HasInheritedChanged( inheritedChecksum );
}

/*
=================
idDeclEnvironment::Parse
=================
*/
bool idDeclEnvironment::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}
	inheritedChecksum = AddInherited( block, true );

	block.SetMembers( "environment_t", &settings, GetFileName() );
	settings.exposure = idMath::ClampFloat( -16.0f, 16.0f, settings.exposure );
	settings.bloomStrength = Max( settings.bloomStrength, 0.0f );
	settings.bloomThreshold = Max( settings.bloomThreshold, 0.0f );
	settings.bloomSpread = idMath::ClampFloat( 0.0f, 1.0f, settings.bloomSpread );
	settings.saturation = Max( settings.saturation, 0.0f );
	settings.contrast = Max( settings.contrast, 0.0f );
	return true;
}
