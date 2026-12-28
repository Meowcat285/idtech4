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

#ifndef __GAME_LEVELPREFABS_H__
#define __GAME_LEVELPREFABS_H__

/*
===============================================================================

	idLevelPrefabs

	Keeps track of what is in the prefabs that a game can enable and disable,
	and of the models that are placed without an entity. Those are the prefabs
	that are placed with "enabled" or "load script". Everything else is collapsed
	into the level, or into the switchable prefab around it.

	A thing is there while its prefab and all of those around it are enabled.
	When a prefab is disabled, its entities are removed. They spawn again from
	the start when it's enabled, except for those that the game had removed
	itself, like an item that was picked up.

===============================================================================
*/

class idMapFile;
class idClipModel;

class idLevelPrefabs {
public:
							idLevelPrefabs( void ) { changed = false; }
							~idLevelPrefabs( void ) { Clear(); }

							// doesn't add anything to the level yet
	void					Init( const idMapFile *mapFile );
	void					Clear( void );

							// spawns an entity of the map file, unless its prefab isn't enabled
							// returns false if the entity isn't in a prefab that can be disabled
	bool					SpawnEntity( int mapEntityNum );
							// adds the models of enabled prefabs and removes the others, needs the world entity
	void					UpdateModels( void );

							// name can have wildcards, like "*/night_lights"
							// changes what is there at the start of the next frame
	void					SetEnabled( const char *name, bool enabled );
							// also returns false if a prefab around it isn't enabled
	bool					IsEnabled( const char *name ) const;
	void					RunFrame( void );

	void					Save( idSaveGame *savefile ) const;
	void					Restore( idRestoreGame *savefile );

							// sends what changed since the start of the level, clientNum -1 sends it to all clients
	void					ServerSendState( int clientNum ) const;
	void					ClientReadState( const idBitMsg &msg );

	void					List( const char *filter ) const;

private:
	enum {
		MESSAGE_PREFABS,
		MESSAGE_ENTITIES
	};

	typedef struct levelPrefab_s {
		idStr				name;
		int					parent;
		bool				enabled;
		bool				touched;		// the game enabled or disabled it
		bool				switchable;		// otherwise it is always enabled
	} levelPrefab_t;

	typedef struct prefabEntity_s {
		int					prefab;
		idDict				args;
		bool				spawned;		// it was there the last time that the prefabs changed
		bool				removed;		// the game removed it, so it stays away
		idEntityPtr<idEntity> entity;
	} prefabEntity_t;

	typedef struct placedModel_s {
		int					prefab;			// -1 = always there
		renderEntity_t		renderEntity;
		qhandle_t			modelDefHandle;
		idClipModel *		clipModel;		// NULL if nothing collides with it
		bool				linked;
		bool				merged;			// drawn as a part of the world
	} placedModel_t;

	idList<levelPrefab_t>	prefabs;		// same indexes as in the map file
	idList<prefabEntity_t *> entities;		// same indexes as in the map file, NULL if it's always there
	idList<placedModel_t *>	models;
	bool					changed;

	bool					IsPresent( int prefab ) const;
	bool					IsTouched( int prefab ) const;
	void					Spawn( prefabEntity_t *prefabEntity, int spawnId );
	void					Remove( prefabEntity_t *prefabEntity );
	void					FindTargets( const idStrList &names ) const;
};

#endif /* !__GAME_LEVELPREFABS_H__ */
