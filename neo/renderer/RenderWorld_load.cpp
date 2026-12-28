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
#include "framework/Session.h"
#include "renderer/ModelManager.h"
#include "renderer/RenderWorld_local.h"

#include "renderer/tr_local.h"

/*
================
idRenderWorldLocal::FreeWorld
================
*/
void idRenderWorldLocal::FreeWorld() {
	// this will free all the lightDefs and entityDefs
	FreeDefs();

	// free all the inline idRenderModels
	for ( int i = 0 ; i < localModels.Num() ; i++ ) {
		renderModelManager->RemoveModel( localModels[i] );
		delete localModels[i];
	}
	localModels.Clear();

	interactionAllocator.Shutdown();

	SetEnvironment( NULL, 0 );

	mapName = "<FREED>";
}

/*
================
idRenderWorldLocal::TouchWorldModels
================
*/
void idRenderWorldLocal::TouchWorldModels( void ) {
	int i;

	for ( i = 0 ; i < localModels.Num() ; i++ ) {
		renderModelManager->CheckModel( localModels[i]->Name() );
	}
}

/*
=================
idRenderWorldLocal::FreeDefs

dump all the interactions
=================
*/
void idRenderWorldLocal::FreeDefs() {
	int		i;

	generateAllInteractionsCalled = false;

	if ( interactionTable ) {
		R_StaticFree( interactionTable );
		interactionTable = NULL;
	}

	// free all lightDefs
	for ( i = 0 ; i < lightDefs.Num() ; i++ ) {
		idRenderLightLocal	*light;

		light = lightDefs[i];
		if ( light && light->world == this ) {
			FreeLightDef( i );
			lightDefs[i] = NULL;
		}
	}

	for ( i = 0; i < probeDefs.Num(); i++ ) {
		if ( probeDefs[i] != NULL ) {
			FreeProbeDef( i );
		}
	}

	// free all entityDefs
	for ( i = 0 ; i < entityDefs.Num() ; i++ ) {
		idRenderEntityLocal	*mod;

		mod = entityDefs[i];
		if ( mod && mod->world == this ) {
			FreeEntityDef( i );
			entityDefs[i] = NULL;
		}
	}
}

/*
=================
idRenderWorldLocal::InitFromMap

A NULL or empty name will make a world without a map model, which
is still useful for displaying a bare model
=================
*/
bool idRenderWorldLocal::InitFromMap( const char *name ) {
	idStr		levelName;
	idMapFile	mapFile;

	// if this is an empty world, initialize manually
	if ( !name || !name[0] ) {
		FreeWorld();
		mapName.Clear();
		soundVolumes.Clear();
		return true;
	}

	// DG: this must be set to false somewhere as a default, here feels safe
	//     (it will be properly set in idRenderSystemLocal::EndLevelLoad())
	tr.allowNoSpecular = false;

	levelName = name;
	levelName.SetFileExtension( "level" );
	if ( !mapFile.Parse( levelName ) ) {
		common->Printf( "idRenderWorldLocal::InitFromMap: can't load %s\n", levelName.c_str() );
		FreeWorld();
		soundVolumes.Clear();
		return false;
	}
	soundVolumes.Init( mapFile );

	// if we are reloading the same map, check if anything changed
	// and try to skip all the work
	const unsigned int geometry = GeometryChecksum( mapFile );
	if ( name == mapName ) {
		if ( geometry == mapGeometry ) {
			common->Printf( "idRenderWorldLocal::InitFromMap: retaining existing map\n" );
			FreeDefs();
			TouchWorldModels();
			AddWorldModelEntities();
			return true;
		}
		common->Printf( "idRenderWorldLocal::InitFromMap: the level has changed, reloading.\n" );
	}

	FreeWorld();

	mapName = name;
	mapGeometry = geometry;

	// if we are writing a demo, archive the load command
	if ( session->writeDemo ) {
		WriteLoadMap();
	}

	BuildFromLevel( mapFile );
	AddWorldModelEntities();

	return true;
}

/*
=====================
idRenderWorldLocal::AddWorldModelEntities

The parts of the world are ordinary entities, so each of them is culled and lit by itself
=====================
*/
void idRenderWorldLocal::AddWorldModelEntities() {
	for ( int i = 0 ; i < localModels.Num() ; i++ ) {
		renderEntity_t entity;

		if ( !localModels[i]->IsStaticWorldModel() ) {
			continue;
		}
		memset( &entity, 0, sizeof( entity ) );
		entity.hModel = localModels[i];
		entity.axis = mat3_identity;
		entity.bounds = localModels[i]->Bounds();

		// in case an explicit shader is used on the world, we don't
		// want it to have a 0 alpha or color
		entity.shaderParms[SHADERPARM_RED] =
		entity.shaderParms[SHADERPARM_GREEN] =
		entity.shaderParms[SHADERPARM_BLUE] =
		entity.shaderParms[SHADERPARM_ALPHA] = 1.0f;

		AddEntityDef( &entity );
	}
}
