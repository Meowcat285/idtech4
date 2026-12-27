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
#include "framework/FileSystem.h"

#include "sound/snd_local.h"

FIELD_TABLE( idSoundShader )
	FIELD_LIST(		"sample",			FIELD_FILE,		"sound file, one of them is picked at random", "wav;ogg" )
	FIELD_LIST(		"leadin",			FIELD_FILE,		"sound file that plays once before a looping sound", "wav;ogg" )
	FIELD(			"description",		FIELD_STRING,	"",		"note for editors" )
	FIELD(			"volume",			FIELD_FLOAT,	"1",	"volume in decibels" )
	FIELD(			"leadinVolume",		FIELD_FLOAT,	"0",	"volume of the leadin in decibels, 0 for the normal one" )
	FIELD(			"minDistance",		FIELD_FLOAT,	"1",	"distance in meters up to which it has its full volume" )
	FIELD(			"maxDistance",		FIELD_FLOAT,	"10",	"distance in meters from which it can't be heard" )
	FIELD(			"shakes",			FIELD_FLOAT,	"0",	"how strongly its loudness shakes the screen" )
	FIELD_RANGE(	"soundClass",		FIELD_INT,		"0",	"group of sounds that can be faded together", 0.0f, SOUND_MAX_CLASSES - 1 )
	FIELD(			"minSamples",		FIELD_INT,		"0",	"number of samples to keep if s_maxSoundsPerShader is lower" )
	FIELD_OPTIONS(	"altSound",			FIELD_DECL,		"",		"sound of a light when it is broken", "sound" )
	FIELD(			"looping",			FIELD_BOOL,		"0",	"repeat until it is stopped" )
	FIELD(			"playonce",			FIELD_BOOL,		"0",	"never repeat, also on speakers that loop" )
	FIELD(			"no_dups",			FIELD_BOOL,		"0",	"don't pick the same sample twice in a row" )
	FIELD(			"no_flicker",		FIELD_BOOL,		"0",	"doesn't change lights that follow the sound" )
	FIELD(			"no_occlusion",		FIELD_BOOL,		"0",	"goes straight through walls" )
	FIELD(			"global",			FIELD_BOOL,		"0",	"same volume everywhere" )
	FIELD(			"omnidirectional",	FIELD_BOOL,		"0",	"same volume from all speakers" )
	FIELD(			"unclamped",		FIELD_BOOL,		"0",	"don't limit the volume" )
	FIELD(			"private",			FIELD_BOOL,		"0",	"only the player who makes it hears it" )
	FIELD(			"antiPrivate",		FIELD_BOOL,		"0",	"everyone but the player who makes it hears it" )
	FIELD(			"mask_left",		FIELD_BOOL,		"0",	"play from the left speaker, without any mask it plays from all" )
	FIELD(			"mask_right",		FIELD_BOOL,		"0",	"play from the right speaker" )
	FIELD(			"mask_center",		FIELD_BOOL,		"0",	"play from the center speaker" )
	FIELD(			"mask_backleft",	FIELD_BOOL,		"0",	"play from the back left speaker" )
	FIELD(			"mask_backright",	FIELD_BOOL,		"0",	"play from the back right speaker" )
	FIELD(			"mask_lfe",			FIELD_BOOL,		"0",	"play from the subwoofer" )
END_FIELD_TABLE

DECL_DECLARATION( idSoundShader );

/*
===============
idSoundShader::Init
===============
*/
void idSoundShader::Init( void ) {
	desc = "<no description>";
	onDemand = false;
	numEntries = 0;
	numLeadins = 0;
	leadinVolume = 0;
	altSound = NULL;
}

/*
===============
idSoundShader::idSoundShader
===============
*/
idSoundShader::idSoundShader( void ) {
	Init();
}

/*
===============
idSoundShader::~idSoundShader
===============
*/
idSoundShader::~idSoundShader( void ) {
}

/*
=================
idSoundShader::Size
=================
*/
size_t idSoundShader::Size( void ) const {
	return sizeof( idSoundShader );
}

/*
===============
idSoundShader::idSoundShader::FreeData
===============
*/
void idSoundShader::FreeData() {
	numEntries = 0;
	numLeadins = 0;
}

/*
===================
idSoundShader::SetDefaultText
===================
*/
bool idSoundShader::SetDefaultText( void ) {
	idStr wavname;

	wavname = GetName();
	wavname.DefaultFileExtension( ".wav" );		// if the name has .ogg in it, that will stay

	// if there exists a wav file with the same name
	if ( 1 ) { //fileSystem->ReadFile( wavname, NULL ) != -1 ) {
		char generated[2048];
		idStr::snPrintf( generated, sizeof( generated ),
						"sound %s // IMPLICITLY GENERATED\n"
						"{\n"
						"sample \"%s\"\n"
						"}\n", GetName(), wavname.c_str() );
		SetText( generated );
		return true;
	} else {
		return false;
	}
}

/*
===================
DefaultDefinition
===================
*/
const char *idSoundShader::DefaultDefinition() const {
	return
		"{\n"
	"\t"	"sample _default.wav\n"
		"}";
}

/*
===============
idSoundShader::GetBlockFields
===============
*/
bool idSoundShader::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	return !blockType[0] && fields.AddTable( "idSoundShader" );
}

/*
===============
idSoundShader::FindSample

  voices are in a folder for each language
===============
*/
idSoundSample *idSoundShader::FindSample( const char *name ) const {
	idStr fileName = name;

	fileName.BackSlashesToSlashes();
	idStr lang = cvarSystem->GetCVarString( "sys_lang" );
	if ( lang.Icmp( "english" ) != 0 && fileName.Find( "sound/vo/", false ) >= 0 ) {
		idStr work = fileName;
		work.ToLower();
		work.StripLeading( "sound/vo/" );
		work = va( "sound/vo/%s/%s", lang.c_str(), work.c_str() );
		if ( fileSystem->ReadFile( work, NULL, NULL ) > 0 ) {
			fileName = work;
		} else {
			// also try to find it with the .ogg extension
			work.SetFileExtension( ".ogg" );
			if ( fileSystem->ReadFile( work, NULL, NULL ) > 0 ) {
				fileName = work;
			}
		}
	}
	return soundSystemLocal.soundCache->FindSound( fileName, onDemand );
}

/*
===============
idSoundShader::Parse

  this is called by the declManager
===============
*/
bool idSoundShader::Parse( const char *text, const int textLength ) {
	static const struct {
		const char *	key;
		int				flag;
	} flags[] = {
		{ "no_dups",			SSF_NO_DUPS },
		{ "no_flicker",			SSF_NO_FLICKER },
		{ "looping",			SSF_LOOPING },
		{ "no_occlusion",		SSF_NO_OCCLUSION },
		{ "private",			SSF_PRIVATE_SOUND },
		{ "antiPrivate",		SSF_ANTI_PRIVATE_SOUND },
		{ "playonce",			SSF_PLAY_ONCE },
		{ "global",				SSF_GLOBAL },
		{ "unclamped",			SSF_UNCLAMPED },
		{ "omnidirectional",	SSF_OMNIDIRECTIONAL }
	};
	static const struct {
		const char *	key;
		int				speaker;
	} speakers[] = {
		{ "mask_center",		SPEAKER_CENTER },
		{ "mask_left",			SPEAKER_LEFT },
		{ "mask_right",			SPEAKER_RIGHT },
		{ "mask_backright",		SPEAKER_BACKRIGHT },
		{ "mask_backleft",		SPEAKER_BACKLEFT },
		{ "mask_lfe",			SPEAKER_LFE }
	};
	idDeclBlock	block;
	int			i;

	speakerMask = 0;
	altSound = NULL;

	for( i = 0; i < SOUND_MAX_LIST_WAVS; i++ ) {
		leadins[i] = NULL;
		entries[i] = NULL;
	}
	numEntries = 0;
	numLeadins = 0;

	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}

	int	maxSamples = idSoundSystemLocal::s_maxSoundsPerShader.GetInteger();
	if ( com_makingBuild.GetBool() || maxSamples <= 0 || maxSamples > SOUND_MAX_LIST_WAVS ) {
		maxSamples = SOUND_MAX_LIST_WAVS;
	}
	if ( block.HasKey( "minSamples" ) ) {
		maxSamples = idMath::ClampInt( block.GetInt( "minSamples" ), SOUND_MAX_LIST_WAVS, maxSamples );
	}

	desc = block.GetString( "description" );
	parms.minDistance = block.GetFloat( "minDistance", 1.0f );
	parms.maxDistance = block.GetFloat( "maxDistance", 10.0f );
	parms.volume = block.GetFloat( "volume", 1.0f );
	parms.shakes = block.GetFloat( "shakes" );
	// allows light breaking leadin sounds to be much louder than the broken loop
	leadinVolume = block.GetFloat( "leadinVolume" );

	parms.soundClass = block.GetInt( "soundClass" );
	if ( parms.soundClass < 0 || parms.soundClass >= SOUND_MAX_CLASSES ) {
		common->Warning( "sound '%s': soundClass has to be from 0 to %d", GetName(), SOUND_MAX_CLASSES - 1 );
		MakeDefault();
		return false;
	}

	parms.soundShaderFlags = 0;
	for( i = 0; i < (int)( sizeof( flags ) / sizeof( flags[0] ) ); i++ ) {
		if ( block.GetBool( flags[i].key ) ) {
			parms.soundShaderFlags |= flags[i].flag;
		}
	}
	for( i = 0; i < (int)( sizeof( speakers ) / sizeof( speakers[0] ) ); i++ ) {
		if ( block.GetBool( speakers[i].key ) ) {
			speakerMask |= 1 << speakers[i].speaker;
		}
	}

	if ( block.HasKey( "altSound" ) ) {
		altSound = declManager->FindSound( block.GetString( "altSound" ) );
	}

	if ( soundSystemLocal.soundCache ) {
		for( i = block.FindValue( "leadin" ); i != -1 && numLeadins < maxSamples; i = block.FindValue( "leadin", i ) ) {
			leadins[ numLeadins++ ] = FindSample( block.GetValue( i ).value );
		}
		for( i = block.FindValue( "sample" ); i != -1 && numEntries < maxSamples; i = block.FindValue( "sample", i ) ) {
			entries[ numEntries++ ] = FindSample( block.GetValue( i ).value );
		}
	}

	if ( parms.shakes > 0.0f ) {
		CheckShakesAndOgg();
	}

	return true;
}

/*
===============
idSoundShader::CheckShakesAndOgg
===============
*/
bool idSoundShader::CheckShakesAndOgg( void ) const {
	int i;
	bool ret = false;

	for ( i = 0; i < numLeadins; i++ ) {
		if ( leadins[ i ]->objectInfo.wFormatTag == WAVE_FORMAT_TAG_OGG ) {
			common->Warning( "sound shader '%s' has shakes and uses OGG file '%s'",
								GetName(), leadins[ i ]->name.c_str() );
			ret = true;
		}
	}
	for ( i = 0; i < numEntries; i++ ) {
		if ( entries[ i ]->objectInfo.wFormatTag == WAVE_FORMAT_TAG_OGG ) {
			common->Warning( "sound shader '%s' has shakes and uses OGG file '%s'",
								GetName(), entries[ i ]->name.c_str() );
			ret = true;
		}
	}
	return ret;
}

/*
===============
idSoundShader::List
===============
*/
void idSoundShader::List() const {
	idStrList	shaders;

	common->Printf( "%4i: %s\n", Index(), GetName() );
	if ( idStr::Icmp( GetDescription(), "<no description>" ) != 0 ) {
		common->Printf( "      description: %s\n", GetDescription() );
	}
	for( int k = 0; k < numLeadins ; k++ ) {
		const idSoundSample *objectp = leadins[k];
		if ( objectp ) {
			common->Printf( "      %5dms %4dKb %s (LEADIN)\n", soundSystemLocal.SamplesToMilliseconds(objectp->LengthIn44kHzSamples()), (objectp->objectMemSize/1024)
				,objectp->name.c_str() );
		}
	}
	for( int k = 0; k < numEntries; k++ ) {
		const idSoundSample *objectp = entries[k];
		if ( objectp ) {
			common->Printf( "      %5dms %4dKb %s\n", soundSystemLocal.SamplesToMilliseconds(objectp->LengthIn44kHzSamples()), (objectp->objectMemSize/1024)
				,objectp->name.c_str() );
		}
	}
}

/*
===============
idSoundShader::GetAltSound
===============
*/
const idSoundShader *idSoundShader::GetAltSound( void ) const {
	return altSound;
}

/*
===============
idSoundShader::GetMinDistance
===============
*/
float idSoundShader::GetMinDistance() const {
	return parms.minDistance;
}

/*
===============
idSoundShader::GetMaxDistance
===============
*/
float idSoundShader::GetMaxDistance() const {
	return parms.maxDistance;
}

/*
===============
idSoundShader::GetDescription
===============
*/
const char *idSoundShader::GetDescription() const {
	return desc;
}

/*
===============
idSoundShader::HasDefaultSound
===============
*/
bool idSoundShader::HasDefaultSound() const {
	for ( int i = 0; i < numEntries; i++ ) {
		if ( entries[i] && entries[i]->defaultSound ) {
			return true;
		}
	}
	return false;
}

/*
===============
idSoundShader::GetParms
===============
*/
const soundShaderParms_t *idSoundShader::GetParms() const {
	return &parms;
}

/*
===============
idSoundShader::GetNumSounds
===============
*/
int idSoundShader::GetNumSounds() const {
	return numLeadins + numEntries;
}

/*
===============
idSoundShader::GetSound
===============
*/
const char *idSoundShader::GetSound( int index ) const {
	if ( index >= 0 ) {
		if ( index < numLeadins ) {
			return leadins[index]->name.c_str();
		}
		index -= numLeadins;
		if ( index < numEntries ) {
			return entries[index]->name.c_str();
		}
	}
	return "";
}
