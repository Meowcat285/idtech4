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
#include "framework/DeclFX.h"
#include "framework/DeclSkin.h"

#include "gamesys/Event.h"
#include "script/ScriptSystem.h"
#include "Entity.h"
#include "Fx.h"
#include "Game_local.h"

#include "anim/Anim.h"

const idFrameCommand *idFrameCommand::first = NULL;

static const char *frameArgNames[] = {
	"", "<name>", "[name]", "<number>", "<joint>", "[joint]", "<joint> <name>", "<sound>", "<skin>", "<fx>", "<damage>", "<event>"
};

/*
================
idFrameCommand::idFrameCommand
================
*/
idFrameCommand::idFrameCommand( const char *name, const idEventDef &event, frameArg_t arg, const char *description ) {
	Init( name, arg, description );
	this->event = &event;
}

/*
================
idFrameCommand::idFrameCommand
================
*/
idFrameCommand::idFrameCommand( const char *name, frameCommandFunction_t function, frameArg_t arg, const char *description ) {
	Init( name, arg, description );
	this->function = function;
}

/*
================
idFrameCommand::idFrameCommand
================
*/
idFrameCommand::idFrameCommand( const char *name, int soundChannel, int soundFlags, const char *description ) {
	Init( name, FRAMEARG_SOUND, description );
	this->soundChannel = soundChannel;
	this->soundFlags = soundFlags;
}

/*
================
idFrameCommand::Init
================
*/
void idFrameCommand::Init( const char *name, frameArg_t arg, const char *description ) {
	this->name			= name;
	this->arg			= arg;
	this->description	= description;
	event				= NULL;
	function			= NULL;
	soundChannel		= SND_CHANNEL_ANY;
	soundFlags			= 0;
	next				= first;
	first				= this;
}

/*
================
idFrameCommand::Find
================
*/
const idFrameCommand *idFrameCommand::Find( const char *name ) {
	const idFrameCommand *command;

	for( command = first; command; command = command->next ) {
		if ( idStr::Cmp( command->name, name ) == 0 ) {
			return command;
		}
	}
	return NULL;
}

/*
================
idFrameCommand::Parse
================
*/
const char *idFrameCommand::Parse( idLexer &src, const idDeclModelDef *modelDef, frameCommand_t &command ) {
	idToken token;

	command.string = "";
	command.args.Clear();
	command.index = 0;
	command.soundShader = NULL;
	command.skin = NULL;

	if ( !src.ReadTokenOnLine( &token ) ) {
		return "Unexpected end of line";
	}
	command.command = Find( token );
	if ( command.command ) {
		return command.command->ParseArg( src, modelDef, command );
	}

	command.string = token;
	ParseScriptArgs( src, command );
	return gameLocal.scriptSystem.CheckFrameCommand( command.string, command.args );
}

/*
================
idFrameCommand::ParseScriptArgs
================
*/
void idFrameCommand::ParseScriptArgs( idLexer &src, frameCommand_t &command ) {
	idToken	token;
	idStr	sign;

	while( src.ReadTokenOnLine( &token ) ) {
		if ( token == "-" && token.type == TT_PUNCTUATION ) {
			// a negative number is two tokens
			sign = token;
			continue;
		}
		command.args.Append( sign + token );
		sign = "";
	}
}

/*
================
idFrameCommand::ParseArg
================
*/
const char *idFrameCommand::ParseArg( idLexer &src, const idDeclModelDef *modelDef, frameCommand_t &command ) const {
	idToken				token;
	const jointInfo_t *	joint;
	const idEventDef *	ev;

	if ( arg == FRAMEARG_NONE ) {
		return NULL;
	}
	if ( !src.ReadTokenOnLine( &token ) ) {
		return ( arg == FRAMEARG_OPTIONAL_STRING || arg == FRAMEARG_OPTIONAL_JOINT ) ? NULL : "Unexpected end of line";
	}
	command.string = token;

	switch( arg ) {
		case FRAMEARG_INT:
			command.index = atoi( token );
			break;

		case FRAMEARG_OPTIONAL_JOINT:
		case FRAMEARG_JOINT:
		case FRAMEARG_JOINT_AND_STRING:
			joint = modelDef->FindJoint( token );
			if ( !joint ) {
				return va( "Joint '%s' not found", token.c_str() );
			}
			command.index = joint->num;
			if ( arg == FRAMEARG_JOINT_AND_STRING ) {
				if ( !src.ReadTokenOnLine( &token ) ) {
					return "Unexpected end of line";
				}
				command.string = token;
			}
			break;

		case FRAMEARG_SOUND:
			if ( token.Cmpn( "snd_", 4 ) != 0 ) {
				command.soundShader = declManager->FindSound( token );
				if ( command.soundShader->GetState() == DS_DEFAULTED ) {
					gameLocal.Warning( "Sound '%s' not found", token.c_str() );
				}
			}
			break;

		case FRAMEARG_SKIN:
			if ( token != "none" ) {
				command.skin = declManager->FindSkin( token );
				if ( !command.skin ) {
					return va( "Skin '%s' not found", token.c_str() );
				}
			}
			break;

		case FRAMEARG_FX:
			if ( !declManager->FindType( idDeclFX::DeclType(), token ) ) {
				return va( "fx '%s' not found", token.c_str() );
			}
			break;

		case FRAMEARG_DAMAGE:
			if ( !gameLocal.FindDamage( token, false ) ) {
				return va( "Unknown damage '%s'", token.c_str() );
			}
			break;

		case FRAMEARG_EVENT:
			ev = idEventDef::FindEvent( token );
			if ( !ev ) {
				return va( "Event '%s' not found", token.c_str() );
			}
			if ( ev->GetNumArgs() != 0 ) {
				return va( "Event '%s' has arguments", token.c_str() );
			}
			break;

		default:
			break;
	}
	return NULL;
}

/*
================
idFrameCommand::Run
================
*/
void idFrameCommand::Run( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	const idFrameCommand *self = command.command;

	if ( !self ) {
		gameLocal.scriptSystem.StartFrameCommand( ent, command.string, command.args );
	} else if ( self->function ) {
		self->function( ent, command, anim, frame );
	} else if ( !self->event ) {
		StartSound( ent, command, anim, frame, self->soundChannel, self->soundFlags );
	} else if ( self->arg == FRAMEARG_NONE ) {
		ent->ProcessEvent( self->event );
	} else if ( self->arg == FRAMEARG_INT ) {
		ent->ProcessEvent( self->event, command.index );
	} else if ( self->arg == FRAMEARG_JOINT_AND_STRING ) {
		ent->ProcessEvent( self->event, anim->ModelDef()->GetJointName( command.index ), command.string.c_str() );
	} else {
		ent->ProcessEvent( self->event, command.string.c_str() );
	}
}

/*
================
idFrameCommand::StartSound
================
*/
void idFrameCommand::StartSound( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame, int channel, int flags ) {
	if ( command.soundShader ) {
		ent->StartSoundShader( command.soundShader, channel, flags, false, NULL );
	} else if ( !ent->StartSound( command.string, channel, flags, false, NULL ) ) {
		gameLocal.Warning( "Framecommand '%s' on entity '%s', anim '%s', frame %d: Could not find sound '%s'",
			command.command->name, ent->name.c_str(), anim->FullName(), frame, command.string.c_str() );
	}
}

/*
================
idFrameCommand::ListFrameCommands_f
================
*/
void idFrameCommand::ListFrameCommands_f( const idCmdArgs &args ) {
	int						i;
	idStrList				lines;
	const idFrameCommand *	command;

	for( command = first; command; command = command->next ) {
		lines.Append( va( "%-40s %s", va( "%s %s", command->name, frameArgNames[ command->arg ] ), command->description ) );
	}
	gameLocal.scriptSystem.GetFrameCommands( lines );
	lines.Sort();
	for( i = 0; i < lines.Num(); i++ ) {
		gameLocal.Printf( "%s\n", lines[ i ].c_str() );
	}
	gameLocal.Printf( "%d frame commands\n", lines.Num() );
}

static idCommand command_listFrameCommands( "listFrameCommands", idFrameCommand::ListFrameCommands_f, 0, "lists what the frames of an animation can do" );

/*
===============================================================================

	Commands for all entities. Those for actors and AI are in Actor.cpp and
	AI_events.cpp

===============================================================================
*/

static void FrameCommand_Call( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	gameLocal.CallFrameCommand( ent, command.string );
}

static void FrameCommand_ObjectCall( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	gameLocal.CallObjectFrameCommand( ent, command.string );
}

static void FrameCommand_Event( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	ent->ProcessEvent( idEventDef::FindEvent( command.string ) );
}

static void FrameCommand_SoundChatter( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	if ( ent->CanPlayChatterSounds() ) {
		idFrameCommand::StartSound( ent, command, anim, frame, SND_CHANNEL_VOICE, 0 );
	}
}

static void FrameCommand_Skin( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	ent->SetSkin( command.skin );
}

static void FrameCommand_Fx( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	idEntityFx::StartFx( command.string, NULL, NULL, ent, true );
}

static void FrameCommand_Trigger( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	idEntity *target = gameLocal.FindEntity( command.string );

	if ( target ) {
		target->Signal( SIG_TRIGGER );
		target->ProcessEvent( &EV_Activate, ent );
		target->TriggerGuis();
	} else {
		gameLocal.Warning( "Framecommand 'trigger' on entity '%s', anim '%s', frame %d: Could not find entity '%s'",
			ent->name.c_str(), anim->FullName(), frame, command.string.c_str() );
	}
}

static void FrameCommand_RecordDemo( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	cmdSystem->BufferCommandText( CMD_EXEC_NOW, command.string.Length() ? va( "recordDemo %s", command.string.c_str() ) : "stoprecording" );
}

static void FrameCommand_AviGame( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame ) {
	cmdSystem->BufferCommandText( CMD_EXEC_NOW, command.string.Length() ? va( "aviGame %s", command.string.c_str() ) : "aviGame" );
}

static idFrameCommand frameCommand_call( "call", FrameCommand_Call, FRAMEARG_STRING, "calls a function of the map's script class, or a global one" );
static idFrameCommand frameCommand_objectCall( "object_call", FrameCommand_ObjectCall, FRAMEARG_STRING, "calls a function without parameters of the entity's script class" );
static idFrameCommand frameCommand_event( "event", FrameCommand_Event, FRAMEARG_EVENT, "sends an event without arguments to the entity" );
static idFrameCommand frameCommand_sound( "sound", SND_CHANNEL_ANY, 0, "plays a sound" );
static idFrameCommand frameCommand_soundVoice( "sound_voice", SND_CHANNEL_VOICE, 0, "plays a sound on the voice channel" );
static idFrameCommand frameCommand_soundVoice2( "sound_voice2", SND_CHANNEL_VOICE2, 0, "plays a sound on the second voice channel" );
static idFrameCommand frameCommand_soundBody( "sound_body", SND_CHANNEL_BODY, 0, "plays a sound on the body channel" );
static idFrameCommand frameCommand_soundBody2( "sound_body2", SND_CHANNEL_BODY2, 0, "plays a sound on the second body channel" );
static idFrameCommand frameCommand_soundBody3( "sound_body3", SND_CHANNEL_BODY3, 0, "plays a sound on the third body channel" );
static idFrameCommand frameCommand_soundWeapon( "sound_weapon", SND_CHANNEL_WEAPON, 0, "plays a sound on the weapon channel" );
static idFrameCommand frameCommand_soundItem( "sound_item", SND_CHANNEL_ITEM, 0, "plays a sound on the item channel" );
static idFrameCommand frameCommand_soundGlobal( "sound_global", SND_CHANNEL_ANY, SSF_GLOBAL, "plays a sound that is equally loud everywhere" );
static idFrameCommand frameCommand_soundChatter( "sound_chatter", FrameCommand_SoundChatter, FRAMEARG_SOUND, "plays a sound on the voice channel, but AI only while it doesn't fight" );
static idFrameCommand frameCommand_skin( "skin", FrameCommand_Skin, FRAMEARG_SKIN, "changes the skin, or takes it off with none" );
static idFrameCommand frameCommand_fx( "fx", FrameCommand_Fx, FRAMEARG_FX, "starts an fx on the entity" );
static idFrameCommand frameCommand_trigger( "trigger", FrameCommand_Trigger, FRAMEARG_STRING, "triggers another entity" );
static idFrameCommand frameCommand_recordDemo( "recordDemo", FrameCommand_RecordDemo, FRAMEARG_OPTIONAL_STRING, "starts to record a demo with this name, or stops it without a name" );
static idFrameCommand frameCommand_aviGame( "aviGame", FrameCommand_AviGame, FRAMEARG_OPTIONAL_STRING, "starts or stops to write each frame to a file" );
