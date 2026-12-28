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

#ifndef __FRAMECOMMAND_H__
#define __FRAMECOMMAND_H__

/*
===============================================================================

	Frame commands

	What an animation does when it gets to a frame, like in this model decl:

		anim walk {
			file	models/guard.glb:walk
			frame	5 footstep

	Each command is a static object, like a cvar. It has everything about the
	command, and can be next to the code that it belongs to:

		static idFrameCommand FrameCommand_Footstep( "footstep", EV_Footstep, FRAMEARG_NONE, "plays the sound of a step" );

	Commands that belong to scripts are functions of entity classes that have
	[frameCommand] in front, see ScriptFields.h.

===============================================================================
*/

class idAnim;
class idEntity;
class idLexer;
class idEventDef;
class idSoundShader;
class idDeclSkin;
class idDeclModelDef;
class idFrameCommand;

// what follows the name of the command
typedef enum {
	FRAMEARG_NONE,
	FRAMEARG_STRING,
	FRAMEARG_OPTIONAL_STRING,
	FRAMEARG_INT,
	FRAMEARG_JOINT,
	FRAMEARG_OPTIONAL_JOINT,
	FRAMEARG_JOINT_AND_STRING,
	FRAMEARG_SOUND,							// a sound decl, or a key of the entity that starts with snd_
	FRAMEARG_SKIN,							// or "none"
	FRAMEARG_FX,
	FRAMEARG_DAMAGE,
	FRAMEARG_EVENT							// name of an event without arguments
} frameArg_t;

typedef struct frameCommand_s {
	const idFrameCommand *	command;		// NULL if it is one of a script
	idStr					string;			// name of the command if it is one of a script
	idStrList				args;			// only for scripts
	int						index;			// the number, or the joint
	const idSoundShader *	soundShader;	// NULL if string is a key of the entity
	const idDeclSkin *		skin;
} frameCommand_t;

// frame is only for messages, and is the one in the decl
typedef void ( *frameCommandFunction_t )( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame );

class idFrameCommand {
public:
							// the event gets what follows the command
							idFrameCommand( const char *name, const idEventDef &event, frameArg_t arg, const char *description );
							idFrameCommand( const char *name, frameCommandFunction_t function, frameArg_t arg, const char *description );
							// plays a sound
							idFrameCommand( const char *name, int soundChannel, int soundFlags, const char *description );

	const char *			GetName( void ) const { return name; }

							// reads the command and what follows it, returns NULL or an error
	static const char *		Parse( idLexer &src, const idDeclModelDef *modelDef, frameCommand_t &command );
	static void				Run( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame );

	static const idFrameCommand *Find( const char *name );
	static void				StartSound( idEntity *ent, const frameCommand_t &command, const idAnim *anim, int frame, int channel, int flags );

	static void				ListFrameCommands_f( const idCmdArgs &args );

private:
	const char *			name;
	const char *			description;
	frameArg_t				arg;
	const idEventDef *		event;
	frameCommandFunction_t	function;
	int						soundChannel;
	int						soundFlags;
	const idFrameCommand *	next;

	static const idFrameCommand *first;

	void					Init( const char *name, frameArg_t arg, const char *description );
	const char *			ParseArg( idLexer &src, const idDeclModelDef *modelDef, frameCommand_t &command ) const;
	static void				ParseScriptArgs( idLexer &src, frameCommand_t &command );
};

#endif /* !__FRAMECOMMAND_H__ */
