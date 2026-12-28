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

#ifndef __GAME_WORLDSPAWN_H__
#define __GAME_WORLDSPAWN_H__

#include "Entity.h"

/*
===============================================================================

  World entity.

===============================================================================
*/

// the rules of a multiplayer game. They run on the server, and the script class of the world can replace them
extern const idEventDef EV_World_AllowPlayer;
extern const idEventDef EV_World_PlayerJoined;
extern const idEventDef EV_World_PlayerLeft;
extern const idEventDef EV_World_PlayerKilled;
extern const idEventDef EV_World_CanDamagePlayer;
extern const idEventDef EV_World_SelectSpawnPoint;

SAVE_MEMBERS
class idWorldspawn : public idEntity {
public:
	CLASS_PROTOTYPE( idWorldspawn );

					idWorldspawn();
					~idWorldspawn();

	void			Spawn( void );

	void			Restore( idRestoreGame *savefile );

					// 0 if there is no limit
	float			SendDistance( void ) const { return sendDistance; }
	float			WakeDistance( void ) const { return wakeDistance; }

					// for every place without an environment_volume, NULL for the engine's defaults
	const idDeclEnvironment *	Environment( void ) const { return environment; }

private:
	KEY( "sendDistance", "0" )
	float			sendDistance;	// in multiplayer, players don't get what is farther away than this. 0 = no limit
	KEY( "wakeDistance", "0" )
	float			wakeDistance;	// AI and other expensive entities rest while no player is this close. 0 = no limit
	NOT_SAVED
	const idDeclEnvironment *	environment;

	void			ReadSettings( void );

	void			Event_Remove( void );
	void			Event_AllowPlayer( const char *address, const char *password );
	void			Event_PlayerJoined( idEntity *player );
	void			Event_PlayerLeft( idEntity *player );
	void			Event_PlayerKilled( idEntity *player, idEntity *attacker );
	void			Event_CanDamagePlayer( idEntity *player, idEntity *attacker );
	void			Event_SelectSpawnPoint( idEntity *player );
};

#endif /* !__GAME_WORLDSPAWN_H__ */
