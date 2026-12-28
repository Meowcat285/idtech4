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
#include "idlib/MapFile.h"
#include "framework/async/NetworkSystem.h"
#include "renderer/ModelManager.h"

#include "game/gamesys/SysCvar.h"
#include "game/physics/Clip.h"
#include "game/Entity.h"
#include "game/WorldSpawn.h"
#include "game/Game_local.h"

#include "game/LevelPrefabs.h"

const int MAX_PREFAB_STATES_PER_MSG		= 512;

/*
================
idLevelPrefabs::Clear
================
*/
void idLevelPrefabs::Clear( void ) {
	for ( int i = 0; i < models.Num(); i++ ) {
		if ( models[i]->modelDefHandle != -1 && gameRenderWorld ) {
			gameRenderWorld->FreeEntityDef( models[i]->modelDefHandle );
		}
		delete models[i]->clipModel;
	}
	models.DeleteContents( true );
	entities.DeleteContents( true );
	prefabs.Clear();
	changed = false;
}

/*
================
idLevelPrefabs::Init
================
*/
void idLevelPrefabs::Init( const idMapFile *mapFile ) {
	Clear();

	for ( int i = 0; i < mapFile->GetNumPrefabs(); i++ ) {
		const mapPrefab_t &mapPrefab = mapFile->GetPrefab( i );

		levelPrefab_t &prefab = prefabs.Alloc();
		prefab.name = mapPrefab.name;
		prefab.parent = mapPrefab.parent;
		prefab.enabled = mapPrefab.enabled;
		prefab.touched = false;
		prefab.switchable = mapPrefab.switchable;
	}

	entities.SetNum( mapFile->GetNumEntities() );
	for ( int i = 0; i < entities.Num(); i++ ) {
		const idMapEntity *mapEnt = mapFile->GetEntity( i );

		const int prefab = mapFile->GetSwitchablePrefab( mapEnt->prefab );

		entities[i] = NULL;
		if ( prefab != -1 ) {
			prefabEntity_t *prefabEntity = new prefabEntity_t;
			prefabEntity->prefab = prefab;
			prefabEntity->args = mapEnt->epairs;
			prefabEntity->spawned = false;
			prefabEntity->removed = gameLocal.InhibitEntitySpawn( prefabEntity->args );
			entities[i] = prefabEntity;

			// it can appear at any time, so everything for it is loaded with the level
			if ( !prefabEntity->removed ) {
				gameLocal.CacheDictionaryMedia( &prefabEntity->args );
			}
		}
	}

	for ( int i = 0; i < mapFile->GetNumModels(); i++ ) {
		const idMapEntity *mapEnt = mapFile->GetModel( i );
		const char *collision = mapEnt->epairs.GetString( "clipmodel", mapEnt->epairs.GetString( "model" ) );

		placedModel_t *model = new placedModel_t;
		models.Append( model );
		gameEdit->ParseSpawnArgsToRenderEntity( &mapEnt->epairs, &model->renderEntity );
		model->renderEntity.entityNum = ENTITYNUM_WORLD;
		model->prefab = mapFile->GetSwitchablePrefab( mapEnt->prefab );
		model->merged = mapFile->IsMerged( mapEnt ) && model->renderEntity.hModel && model->renderEntity.hModel->IsDynamicModel() == DM_STATIC
							&& !model->renderEntity.hModel->IsDefaultModel();
		model->modelDefHandle = -1;
		model->clipModel = NULL;
		model->linked = false;

		if ( mapEnt->epairs.GetBool( "solid", "1" ) ) {
			if ( idClipModel::CheckModel( collision ) ) {
				model->clipModel = new idClipModel( collision );
			} else {
				gameLocal.Warning( "the placed model '%s' has no collision", collision );
			}
		}
	}
}

/*
================
idLevelPrefabs::IsPresent
================
*/
bool idLevelPrefabs::IsPresent( int prefab ) const {
	for ( ; prefab != -1; prefab = prefabs[ prefab ].parent ) {
		if ( !prefabs[ prefab ].enabled ) {
			return false;
		}
	}
	return true;
}

/*
================
idLevelPrefabs::IsTouched
================
*/
bool idLevelPrefabs::IsTouched( int prefab ) const {
	for ( ; prefab != -1; prefab = prefabs[ prefab ].parent ) {
		if ( prefabs[ prefab ].touched ) {
			return true;
		}
	}
	return false;
}

/*
================
idLevelPrefabs::Spawn

A client uses the spawn id of the server, which is 0 for a new one
================
*/
void idLevelPrefabs::Spawn( prefabEntity_t *prefabEntity, int spawnId ) {
	idDict		args = prefabEntity->args;
	idEntity *	ent = NULL;

	if ( spawnId ) {
		args.SetInt( "spawn_entnum", spawnId & ( MAX_GENTITIES - 1 ) );
	}
	gameLocal.SpawnEntityDef( args, &ent );
	if ( spawnId && ent ) {
		gameLocal.spawnIds[ ent->entityNumber ] = spawnId >> GENTITYNUM_BITS;
	}
	prefabEntity->entity = ent;
	prefabEntity->spawned = true;
}

/*
================
idLevelPrefabs::Remove
================
*/
void idLevelPrefabs::Remove( prefabEntity_t *prefabEntity ) {
	idEntity *ent = prefabEntity->entity.GetEntity();

	if ( ent ) {
		ent->ProcessEvent( &EV_Remove );
	} else {
		prefabEntity->removed = true;
	}
	prefabEntity->entity = NULL;
	prefabEntity->spawned = false;
}

/*
================
idLevelPrefabs::SpawnEntity
================
*/
bool idLevelPrefabs::SpawnEntity( int mapEntityNum ) {
	prefabEntity_t *prefabEntity = entities[ mapEntityNum ];

	if ( !prefabEntity ) {
		return false;
	}
	if ( !prefabEntity->removed && IsPresent( prefabEntity->prefab ) ) {
		Spawn( prefabEntity, 0 );
	}
	return true;
}

/*
================
idLevelPrefabs::UpdateModels
================
*/
void idLevelPrefabs::UpdateModels( void ) {
	for ( int i = 0; i < models.Num(); i++ ) {
		placedModel_t *model = models[i];
		const bool present = IsPresent( model->prefab );

		if ( present == model->linked ) {
			continue;
		}
		model->linked = present;
		if ( present ) {
			if ( !model->merged ) {
				model->modelDefHandle = gameRenderWorld->AddEntityDef( &model->renderEntity );
			}
			if ( model->clipModel ) {
				model->clipModel->Link( gameLocal.clip, gameLocal.world, 0, model->renderEntity.origin, model->renderEntity.axis );
			}
		} else {
			if ( model->modelDefHandle != -1 ) {
				gameRenderWorld->FreeEntityDef( model->modelDefHandle );
				model->modelDefHandle = -1;
			}
			if ( model->clipModel ) {
				model->clipModel->Unlink();
			}
		}
	}
}

/*
================
MatchesName

* in the filter stands for any text
================
*/
static bool MatchesName( const char *filter, const char *name ) {
	for ( ; *filter && *filter != '*'; filter++, name++ ) {
		if ( idStr::ToLower( *filter ) != idStr::ToLower( *name ) ) {
			return false;
		}
	}
	if ( !*filter ) {
		return !*name;
	}
	for ( ; ; name++ ) {
		if ( MatchesName( filter + 1, name ) ) {
			return true;
		}
		if ( !*name ) {
			return false;
		}
	}
}

/*
================
idLevelPrefabs::SetEnabled
================
*/
void idLevelPrefabs::SetEnabled( const char *name, bool enabled ) {
	bool found = false;

	if ( gameLocal.isClient ) {
		// the server decides
		return;
	}
	for ( int i = 0; i < prefabs.Num(); i++ ) {
		levelPrefab_t &prefab = prefabs[i];

		if ( !MatchesName( name, prefab.name ) ) {
			continue;
		}
		found = true;
		if ( prefab.enabled == enabled ) {
			continue;
		}
		if ( !prefab.switchable ) {
			gameLocal.Warning( "the prefab '%s' can't be disabled, because it is placed without the key 'enabled'", prefab.name.c_str() );
			continue;
		}
		prefab.enabled = enabled;
		prefab.touched = true;
		changed = true;
	}
	if ( !found ) {
		gameLocal.Warning( "there is no prefab '%s' in the level", name );
	}
}

/*
================
idLevelPrefabs::IsEnabled
================
*/
bool idLevelPrefabs::IsEnabled( const char *name ) const {
	for ( int i = 0; i < prefabs.Num(); i++ ) {
		if ( prefabs[i].name.Icmp( name ) == 0 ) {
			return IsPresent( i );
		}
	}
	gameLocal.Warning( "there is no prefab '%s' in the level", name );
	return false;
}

/*
================
idLevelPrefabs::FindTargets

Entities outside of the prefab could still have the old ones as their targets
================
*/
void idLevelPrefabs::FindTargets( const idStrList &names ) const {
	for ( idEntity *ent = gameLocal.spawnedEntities.Next(); ent != NULL; ent = ent->spawnNode.Next() ) {
		const idKeyValue *kv = ent->spawnArgs.MatchPrefix( "target", NULL );
		while( kv ) {
			if ( names.FindIndex( kv->GetValue() ) != -1 ) {
				ent->FindTargets();
				break;
			}
			kv = ent->spawnArgs.MatchPrefix( "target", kv );
		}
	}
}

/*
================
idLevelPrefabs::RunFrame
================
*/
void idLevelPrefabs::RunFrame( void ) {
	idStrList names;

	if ( !changed ) {
		return;
	}
	changed = false;

	// remove first, so something else with the same name can take the place of an entity
	for ( int i = 0; i < entities.Num(); i++ ) {
		if ( entities[i] && entities[i]->spawned && !IsPresent( entities[i]->prefab ) ) {
			Remove( entities[i] );
		}
	}
	UpdateModels();

	// like at the start of a level, entities that refer to each other wait until all are there
	gameLocal.gamestate = GAMESTATE_STARTUP;
	for ( int i = 0; i < entities.Num(); i++ ) {
		if ( entities[i] && !entities[i]->spawned && !entities[i]->removed && IsPresent( entities[i]->prefab ) ) {
			Spawn( entities[i], 0 );
			names.Append( entities[i]->args.GetString( "name" ) );
		}
	}
	gameLocal.gamestate = GAMESTATE_ACTIVE;
	gameLocal.scriptSystem.SetEntityFields();
	FindTargets( names );

	if ( gameLocal.isServer ) {
		ServerSendState( -1 );
	}
}

/*
================
idLevelPrefabs::Save

With names, so the game can still be loaded after a change to the level
================
*/
void idLevelPrefabs::Save( idSaveGame *savefile ) const {
	int num = 0;

	savefile->WriteInt( prefabs.Num() );
	for ( int i = 0; i < prefabs.Num(); i++ ) {
		savefile->WriteString( prefabs[i].name );
		savefile->WriteBool( prefabs[i].enabled );
		savefile->WriteBool( prefabs[i].touched );
	}
	savefile->WriteBool( changed );

	for ( int i = 0; i < entities.Num(); i++ ) {
		num += ( entities[i] != NULL );
	}
	savefile->WriteInt( num );
	for ( int i = 0; i < entities.Num(); i++ ) {
		if ( entities[i] ) {
			savefile->WriteString( entities[i]->args.GetString( "name" ) );
			savefile->WriteBool( entities[i]->spawned );
			savefile->WriteBool( entities[i]->removed );
			entities[i]->entity.Save( savefile );
		}
	}
}

/*
================
idLevelPrefabs::Restore
================
*/
void idLevelPrefabs::Restore( idRestoreGame *savefile ) {
	idHashIndex	hash;
	idStr		name;
	int			num, index;

	for ( int i = 0; i < prefabs.Num(); i++ ) {
		hash.Add( hash.GenerateKey( prefabs[i].name, false ), i );
	}
	savefile->ReadInt( num );
	for ( int i = 0; i < num; i++ ) {
		levelPrefab_t state;

		savefile->ReadString( name );
		savefile->ReadBool( state.enabled );
		savefile->ReadBool( state.touched );
		for ( index = hash.First( hash.GenerateKey( name, false ) ); index != -1; index = hash.Next( index ) ) {
			if ( prefabs[ index ].name.Icmp( name ) == 0 && prefabs[ index ].switchable ) {
				prefabs[ index ].enabled = state.enabled;
				prefabs[ index ].touched = state.touched;
				break;
			}
		}
	}
	savefile->ReadBool( changed );

	hash.Clear();
	for ( int i = 0; i < entities.Num(); i++ ) {
		if ( entities[i] ) {
			hash.Add( hash.GenerateKey( entities[i]->args.GetString( "name" ), false ), i );
			// what was added to the level after the game was saved stays away
			entities[i]->removed = true;
		}
	}
	savefile->ReadInt( num );
	for ( int i = 0; i < num; i++ ) {
		prefabEntity_t state;

		savefile->ReadString( name );
		savefile->ReadBool( state.spawned );
		savefile->ReadBool( state.removed );
		state.entity.Restore( savefile );
		for ( index = hash.First( hash.GenerateKey( name, false ) ); index != -1; index = hash.Next( index ) ) {
			if ( name.Icmp( entities[ index ]->args.GetString( "name" ) ) == 0 ) {
				entities[ index ]->spawned = state.spawned;
				entities[ index ]->removed = state.removed;
				entities[ index ]->entity = state.entity;
				break;
			}
		}
	}
}

/*
================
idLevelPrefabs::ServerSendState
================
*/
void idLevelPrefabs::ServerSendState( int clientNum ) const {
	idBitMsg	msg;
	byte		msgBuf[MAX_GAME_MESSAGE_SIZE];
	idList<int>	indexes;

	for ( int type = MESSAGE_PREFABS; type <= MESSAGE_ENTITIES; type++ ) {
		indexes.Clear();
		if ( type == MESSAGE_PREFABS ) {
			for ( int i = 0; i < prefabs.Num(); i++ ) {
				if ( prefabs[i].touched ) {
					indexes.Append( i );
				}
			}
		} else {
			for ( int i = 0; i < entities.Num(); i++ ) {
				if ( entities[i] && IsTouched( entities[i]->prefab ) ) {
					indexes.Append( i );
				}
			}
		}
		for ( int first = 0; first < indexes.Num(); first += MAX_PREFAB_STATES_PER_MSG ) {
			const int num = Min( indexes.Num() - first, MAX_PREFAB_STATES_PER_MSG );

			msg.Init( msgBuf, sizeof( msgBuf ) );
			msg.BeginWriting();
			msg.WriteByte( GAME_RELIABLE_MESSAGE_PREFABS );
			msg.WriteByte( type );
			msg.WriteInt( num );
			for ( int i = first; i < first + num; i++ ) {
				msg.WriteInt( indexes[i] );
				if ( type == MESSAGE_PREFABS ) {
					msg.WriteBits( prefabs[ indexes[i] ].enabled, 1 );
				} else {
					const idEntity *ent = entities[ indexes[i] ]->entity.GetEntity();
					msg.WriteBits( ent ? gameLocal.GetSpawnId( ent ) : 0, 32 );
				}
			}
			networkSystem->ServerSendReliableMessage( clientNum, msg );
		}
	}
}

/*
================
idLevelPrefabs::ClientReadState

Changes the prefabs to the state that the server has
================
*/
void idLevelPrefabs::ClientReadState( const idBitMsg &msg ) {
	int indexes[ MAX_PREFAB_STATES_PER_MSG ];
	int spawnIds[ MAX_PREFAB_STATES_PER_MSG ];

	const int type = msg.ReadByte();
	const int num = msg.ReadInt();
	if ( num < 0 || num > MAX_PREFAB_STATES_PER_MSG ) {
		gameLocal.Error( "idLevelPrefabs::ClientReadState: bad message" );
	}

	if ( type == MESSAGE_PREFABS ) {
		for ( int i = 0; i < num; i++ ) {
			const int index = msg.ReadInt();
			const bool enabled = ( msg.ReadBits( 1 ) != 0 );
			if ( index < 0 || index >= prefabs.Num() ) {
				gameLocal.Error( "the server has other prefabs in the level" );
			}
			prefabs[ index ].enabled = enabled;
			prefabs[ index ].touched = true;
		}
		UpdateModels();
		return;
	}

	for ( int i = 0; i < num; i++ ) {
		indexes[i] = msg.ReadInt();
		spawnIds[i] = msg.ReadBits( 32 );
		if ( indexes[i] < 0 || indexes[i] >= entities.Num() || !entities[ indexes[i] ] ) {
			gameLocal.Error( "the server has other entities in the prefabs of the level" );
		}

		prefabEntity_t *prefabEntity = entities[ indexes[i] ];
		if ( prefabEntity->spawned && ( !prefabEntity->entity.GetEntity() || prefabEntity->entity.GetSpawnId() != spawnIds[i] ) ) {
			delete prefabEntity->entity.GetEntity();
			prefabEntity->entity = NULL;
			prefabEntity->spawned = false;
		}
	}

	const int latchSpawnCount = gameLocal.spawnCount;
	const gameState_t latchState = gameLocal.gamestate;
	gameLocal.gamestate = GAMESTATE_STARTUP;
	for ( int i = 0; i < num; i++ ) {
		if ( spawnIds[i] && !entities[ indexes[i] ]->spawned ) {
			// a snapshot could have been faster
			delete gameLocal.entities[ spawnIds[i] & ( MAX_GENTITIES - 1 ) ];
			Spawn( entities[ indexes[i] ], spawnIds[i] );
		}
	}
	gameLocal.gamestate = latchState;
	gameLocal.spawnCount = latchSpawnCount;
	gameLocal.scriptSystem.SetEntityFields();
}

/*
================
idLevelPrefabs::List
================
*/
void idLevelPrefabs::List( const char *filter ) const {
	int numLinked = 0;
	int numMerged = 0;

	for ( int i = 0; i < prefabs.Num(); i++ ) {
		if ( !filter[0] || MatchesName( filter, prefabs[i].name ) ) {
			gameLocal.Printf( "%s %s%s\n", IsPresent( i ) ? "enabled " : "disabled", prefabs[i].name.c_str(), prefabs[i].switchable ? "" : " (fixed)" );
		}
	}
	for ( int i = 0; i < models.Num(); i++ ) {
		numLinked += models[i]->linked;
		numMerged += models[i]->merged;
	}
	gameLocal.Printf( "%d of %d placed models are there, %d are merged into the world\n", numLinked, models.Num(), numMerged );
}
