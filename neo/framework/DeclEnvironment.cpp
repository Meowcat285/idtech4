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
	FIELD_RANGE(	"exposure",			FIELD_FLOAT,	"0",		"each step of 1 doubles the light, and -1 halves it", -8.0f, 8.0f )
	FIELD_OPTIONS(	"toneMapping",		FIELD_CHOICE,	"neutral",	"what happens to light that is brighter than the screen: none cuts it off, neutral only changes bright colors, filmic has more contrast", "none;neutral;filmic" )
	FIELD_RANGE(	"bloomStrength",	FIELD_FLOAT,	"0.4",		"how much bright places glow, 0 turns it off", 0.0f, 2.0f )
	FIELD_RANGE(	"bloomThreshold",	FIELD_FLOAT,	"1",		"only what is brighter than this glows. 1 is as bright as the screen can be", 0.0f, 10.0f )
	FIELD_RANGE(	"bloomSpread",		FIELD_FLOAT,	"0.6",		"how far the glow reaches", 0.0f, 1.0f )
	FIELD(			"tint",				FIELD_COLOR,	"1 1 1",	"the picture is multiplied by this color" )
	FIELD_RANGE(	"saturation",		FIELD_FLOAT,	"1",		"0 is black and white", 0.0f, 2.0f )
	FIELD_RANGE(	"contrast",			FIELD_FLOAT,	"1",		"above 1, dark places get darker and bright ones brighter", 0.5f, 2.0f )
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

static const char *toneMappingNames[] = { "none", "neutral", "filmic", NULL };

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
	settings.exposure = 0.0f;
	settings.toneMapping = TONEMAP_NEUTRAL;
	settings.bloomStrength = 0.4f;
	settings.bloomThreshold = 1.0f;
	settings.bloomSpread = 0.6f;
	settings.tint.Set( 1.0f, 1.0f, 1.0f );
	settings.saturation = 1.0f;
	settings.contrast = 1.0f;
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
	if ( blockType[0] || !fields.AddTable( "idDeclEnvironment" ) ) {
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

	SetDefaults( settings );
	settings.exposure = idMath::ClampFloat( -16.0f, 16.0f, block.GetFloat( "exposure", settings.exposure ) );
	const char *toneMapping = block.GetString( "toneMapping", toneMappingNames[settings.toneMapping] );
	for ( int i = 0; toneMappingNames[i] != NULL; i++ ) {
		if ( !idStr::Icmp( toneMapping, toneMappingNames[i] ) ) {
			settings.toneMapping = (toneMapping_t)i;
		}
	}
	settings.bloomStrength = Max( block.GetFloat( "bloomStrength", settings.bloomStrength ), 0.0f );
	settings.bloomThreshold = Max( block.GetFloat( "bloomThreshold", settings.bloomThreshold ), 0.0f );
	settings.bloomSpread = idMath::ClampFloat( 0.0f, 1.0f, block.GetFloat( "bloomSpread", settings.bloomSpread ) );
	block.GetFloats( "tint", settings.tint.ToFloatPtr(), 3 );
	settings.saturation = Max( block.GetFloat( "saturation", settings.saturation ), 0.0f );
	settings.contrast = Max( block.GetFloat( "contrast", settings.contrast ), 0.0f );
	return true;
}
