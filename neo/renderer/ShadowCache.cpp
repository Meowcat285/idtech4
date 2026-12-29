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
#include "framework/StatSystem.h"
#include "renderer/tr_local.h"

#include "renderer/ShadowCache.h"

static idStatGroup stat_shadowCache( "shadowCache", "how many lights use shadow maps that were kept from earlier pictures, and how full their image is" );

static idCVar r_shadowCache( "r_shadowCache", "1", CVAR_RENDERER | CVAR_BOOL | CVAR_ARCHIVE, "keep the shadow maps of lights and models that don't move" );
static idCVar r_shadowCacheSize( "r_shadowCacheSize", "4096", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "width and height of the image with the shadow maps that are kept", 1024, 16384 );
static idCVar r_shadowMapImageSize( "r_shadowMapImageSize", "1024", CVAR_RENDERER | CVAR_INTEGER | CVAR_ARCHIVE, "largest width and height of one shadow map. A light that shines in all directions has six", 128, 4096 );

static const int MAX_DRAWN_LIGHTS = 4;		// in one frame. The others use normal shadow maps until it's their turn
static const int RETRY_TIME = 1000;			// for what isn't urgent, in milliseconds

idShadowCache shadowCache;

/*
================
idSettling::Move
================
*/
void idSettling::Move( int time ) {
	if ( IsSettled( time ) ) {
		numMoves++;
	}
	lastMove = time;
}

/*
================
FloorSize

idMath::FloorPowerOfTwo halves those that already are one
================
*/
static int FloorSize( int size ) {
	return idMath::IsPowerOfTwo( size ) ? size : idMath::FloorPowerOfTwo( size );
}

/*
================
R_ShadowMapSize
================
*/
int R_ShadowMapSize( const viewLight_t *vLight, const viewDef_t *viewDef, int largest, float &distance ) {
	const idVec3 &viewOrigin = viewDef->renderView.vieworg;
	idBounds bounds;
	bounds.Clear();
	for ( int i = 0; i < vLight->frustumTris->numVerts; i++ ) {
		bounds.AddPoint( vLight->frustumTris->verts[i].xyz );
	}

	// to the space that the light can reach
	idVec3 nearest;
	for ( int i = 0; i < 3; i++ ) {
		nearest[i] = idMath::ClampFloat( bounds[0][i], bounds[1][i], viewOrigin[i] );
	}
	distance = ( viewOrigin - nearest ).Length();

	int size = Min( FloorSize( r_shadowMapImageSize.GetInteger() ), largest );
	if ( vLight->parms.type != LIGHT_DIRECTIONAL ) {
		const float radius = ( bounds[1] - bounds[0] ).Length() * 0.5f;
		for ( float limit = Max( radius, 1.0f ); distance > limit && size > MIN_SHADOW_SIZE * 2; limit *= 2.0f ) {
			size /= 2;
		}
	}
	return size;
}

/*
===============================================================================

	The image

	It is divided like a quadtree: each square can become four that are half as large.

===============================================================================
*/

/*
================
TileLevel
================
*/
static int TileLevel( int size ) {
	int level = 0;
	while ( ( MIN_SHADOW_SIZE << level ) < size ) {
		level++;
	}
	return level;
}

/*
================
idShadowCache::AllocTile
================
*/
bool idShadowCache::AllocTile( int size, tile_t &tile ) {
	const int level = TileLevel( size );
	int from = level;
	while ( from < NUM_LEVELS && freeTiles[from].Num() == 0 ) {
		from++;
	}
	if ( from >= NUM_LEVELS ) {
		return false;
	}

	tile = freeTiles[from][freeTiles[from].Num() - 1];
	freeTiles[from].SetNum( freeTiles[from].Num() - 1, false );
	while ( from > level ) {
		from--;
		for ( int i = 1; i < 4; i++ ) {
			tile_t other;
			other.x = tile.x + ( ( i & 1 ) ? MIN_SHADOW_SIZE << from : 0 );
			other.y = tile.y + ( ( i & 2 ) ? MIN_SHADOW_SIZE << from : 0 );
			freeTiles[from].Append( other );
		}
	}
	return true;
}

/*
================
idShadowCache::FreeTile

If all four squares of a larger one are free, that one is free again
================
*/
void idShadowCache::FreeTile( tile_t tile, int size ) {
	for ( int level = TileLevel( size ); level < NUM_LEVELS; level++, size *= 2 ) {
		idList<tile_t> &tiles = freeTiles[level];
		tile_t parent;
		parent.x = tile.x & ~( size * 2 - 1 );
		parent.y = tile.y & ~( size * 2 - 1 );

		int numOthers = 0;
		for ( int i = 0; i < tiles.Num(); i++ ) {
			if ( ( tiles[i].x & ~( size * 2 - 1 ) ) == parent.x && ( tiles[i].y & ~( size * 2 - 1 ) ) == parent.y ) {
				numOthers++;
			}
		}
		if ( numOthers < 3 || size >= imageSize ) {
			tiles.Append( tile );
			return;
		}
		for ( int i = tiles.Num() - 1; i >= 0; i-- ) {
			if ( ( tiles[i].x & ~( size * 2 - 1 ) ) == parent.x && ( tiles[i].y & ~( size * 2 - 1 ) ) == parent.y ) {
				tiles.RemoveIndex( i );
			}
		}
		tile = parent;
	}
}

/*
================
idShadowCache::Reset
================
*/
void idShadowCache::Reset( int size ) {
	for ( int i = 0; i < slots.Num(); i++ ) {
		if ( slots[i].light != NULL ) {
			slots[i].light->shadowSlot = -1;
		}
	}
	slots.Clear();
	for ( int i = 0; i < NUM_LEVELS; i++ ) {
		freeTiles[i].Clear();
	}
	imageSize = size;
	if ( size >= MIN_SHADOW_SIZE ) {
		tile_t all = { 0, 0 };
		freeTiles[TileLevel( size )].Append( all );
	}
}

/*
===============================================================================

	The lights

===============================================================================
*/

/*
================
idShadowCache::idShadowCache
================
*/
idShadowCache::idShadowCache() {
	imageSize = 1;
	lastDrawing = 0;
	time = 0;
	frameCount = -1;
	numDrawn = 0;
	shortageTime = -RETRY_TIME;
	numUsed = 0;
	numNormal = 0;
}

/*
================
idShadowCache::ImageSize
================
*/
int idShadowCache::ImageSize() const {
	return r_shadows.GetBool() && r_shadowCache.GetBool() ? FloorSize( r_shadowCacheSize.GetInteger() ) : 1;
}

/*
================
idShadowCache::Clear
================
*/
void idShadowCache::Clear() {
	if ( slots.Num() > 0 ) {
		Reset( imageSize );
	}
}

/*
================
idShadowCache::FreeTiles
================
*/
void idShadowCache::FreeTiles( slot_t &slot ) {
	if ( slot.size > 0 ) {
		for ( int i = 0; i < slot.numMaps; i++ ) {
			FreeTile( slot.tiles[i], slot.size );
		}
	}
	slot.size = 0;
	slot.drawing = 0;
}

/*
================
idShadowCache::FreeSlot
================
*/
void idShadowCache::FreeSlot( slot_t &slot ) {
	FreeTiles( slot );
	slot.light->shadowSlot = -1;
	slot.light = NULL;
}

/*
================
idShadowCache::FreeLight
================
*/
void idShadowCache::FreeLight( idRenderLightLocal *light ) {
	if ( light->shadowSlot != -1 ) {
		FreeSlot( slots[light->shadowSlot] );
	}
}

/*
================
idShadowCache::ModelChanged
================
*/
void idShadowCache::ModelChanged( const idRenderLightLocal *light ) {
	if ( light->shadowSlot != -1 ) {
		slots[light->shadowSlot].drawing = 0;
	}
}

/*
================
idShadowCache::ModelSettled
================
*/
void idShadowCache::ModelSettled( const idRenderLightLocal *light ) {
	if ( light->shadowSlot != -1 ) {
		slots[light->shadowSlot].isIncomplete = true;
	}
}

/*
================
idShadowCache::Finish
================
*/
void idShadowCache::Finish( int slot, int drawing ) {
	// it can have changed in the meantime
	if ( slot < slots.Num() && slots[slot].drawing == drawing ) {
		slots[slot].isFinished = true;
	}
}

/*
================
idShadowCache::AddSlot
================
*/
int idShadowCache::AddSlot( idRenderLightLocal *light ) {
	int num = 0;
	while ( num < slots.Num() && slots[num].light != NULL ) {
		num++;
	}
	if ( num == slots.Num() ) {
		slots.SetNum( num + 1 );
	}
	slot_t &slot = slots[num];
	memset( &slot, 0, sizeof( slot ) );
	slot.light = light;
	slot.numMaps = light->parms.type == LIGHT_SPOT ? 1 : NUM_CUBE_SIDES;
	slot.growTime = time;
	light->shadowSlot = num;
	return num;
}

/*
================
idShadowCache::FreeUnusedSlot

Makes room by removing the light that wasn't in view for the longest time
================
*/
bool idShadowCache::FreeUnusedSlot() {
	slot_t *oldest = NULL;
	for ( int i = 0; i < slots.Num(); i++ ) {
		slot_t &slot = slots[i];
		if ( slot.light != NULL && slot.size > 0 && slot.viewCount != tr.viewCount && ( oldest == NULL || slot.lastUse < oldest->lastUse ) ) {
			oldest = &slot;
		}
	}
	if ( oldest == NULL ) {
		return false;
	}
	FreeSlot( *oldest );
	return true;
}

/*
================
idShadowCache::FitSizes

Makes shadow maps smaller until those of all lights in view fit into the image. Starts with the largest ones, and
with the lights that are farthest away
================
*/
void idShadowCache::FitSizes() {
	const double imageArea = Square( (double)imageSize );
	double area = 0.0;
	for ( int i = 0; i < slots.Num(); i++ ) {
		slot_t &slot = slots[i];
		slot.targetSize = slot.light != NULL && time - slot.lastUse < RETRY_TIME ? slot.wantedSize : 0;
		area += slot.numMaps * Square( (double)slot.targetSize );
	}
	while ( area > imageArea ) {
		slot_t *worst = NULL;
		for ( int i = 0; i < slots.Num(); i++ ) {
			slot_t &slot = slots[i];
			if ( slot.targetSize > MIN_SHADOW_SIZE && ( worst == NULL || slot.targetSize > worst->targetSize
					|| ( slot.targetSize == worst->targetSize && slot.distance > worst->distance ) ) ) {
				worst = &slot;
			}
		}
		if ( worst == NULL ) {
			break;
		}
		area -= worst->numMaps * Square( (double)worst->targetSize ) * 0.75;
		worst->targetSize /= 2;
	}
}

/*
================
idShadowCache::FindPlace

Gives the light's shadow maps the size that they should have, or the next smaller one that there is room for
================
*/
bool idShadowCache::FindPlace( slot_t &slot ) {
	for ( int size = slot.targetSize; size >= MIN_SHADOW_SIZE; size /= 2 ) {
		if ( size == slot.size ) {
			return true;
		}
		while ( 1 ) {
			tile_t tiles[NUM_CUBE_SIDES];
			int num = 0;
			while ( num < slot.numMaps && AllocTile( size, tiles[num] ) ) {
				num++;
			}
			if ( num == slot.numMaps ) {
				FreeTiles( slot );
				slot.size = size;
				memcpy( slot.tiles, tiles, sizeof( slot.tiles ) );
				return true;
			}
			for ( int i = 0; i < num; i++ ) {
				FreeTile( tiles[i], size );
			}
			if ( !FreeUnusedSlot() ) {
				break;
			}
		}
		shortageTime = time;
		slot.growTime = time + RETRY_TIME;
	}
	return slot.size > 0;
}

/*
================
idShadowCache::UpdateSlot

Returns true if the shadow maps have to be drawn in this view
================
*/
bool idShadowCache::UpdateSlot( slot_t &slot ) {
	if ( numDrawn >= MAX_DRAWN_LIGHTS ) {
		return false;
	}
	bool draw = slot.drawing == 0 || ( slot.isIncomplete && time - slot.drawTime > RETRY_TIME );

	// larger ones are only made smaller if others need the room
	const bool canGrow = slot.size < slot.targetSize && time >= slot.growTime;
	const bool canShrink = slot.size > slot.targetSize && time - shortageTime < RETRY_TIME;
	if ( slot.size == 0 || canGrow || canShrink ) {
		const int oldSize = slot.size;
		if ( canShrink ) {
			FreeTiles( slot );
		}
		if ( !FindPlace( slot ) ) {
			return false;
		}
		draw |= slot.size != oldSize;
	}
	if ( !draw ) {
		return false;
	}

	slot.drawing = ++lastDrawing;
	slot.drawTime = time;
	slot.drawFrame = tr.frameCount;
	slot.isFinished = false;
	slot.isIncomplete = false;
	for ( idInteraction *inter = slot.light->firstInteraction; inter != NULL; inter = inter->lightNext ) {
		inter->ClearShadowCache();
	}
	numDrawn++;
	return true;
}

/*
================
idShadowCache::SetView
================
*/
void idShadowCache::SetView( viewLight_t *vLight, int slotNum, shadowCacheState_t state ) const {
	const slot_t &slot = slots[slotNum];
	viewShadowCache_t &view = vLight->shadowCache;
	view.state = state;
	view.slot = slotNum;
	view.drawing = slot.drawing;
	view.size = slot.size;
	for ( int i = 0; i < slot.numMaps; i++ ) {
		view.x[i] = slot.tiles[i].x;
		view.y[i] = slot.tiles[i].y;
	}
}

/*
================
idShadowCache::PrepareView
================
*/
void idShadowCache::PrepareView( viewDef_t *viewDef, bool isSubview ) {
	if ( frameCount != tr.frameCount ) {
		frameCount = tr.frameCount;
		time = Sys_Milliseconds();
		numDrawn = numUsed = numNormal = 0;
	}
	if ( imageSize != ImageSize() ) {
		if ( isSubview ) {
			return;
		}
		Reset( ImageSize() );
	}
	// an X-ray view leaves out some models, and a locked view is drawn again later
	if ( imageSize < MIN_SHADOW_SIZE || viewDef->isXraySubview || r_lockSurfaces.GetBool() ) {
		return;
	}

	idList<viewLight_t *> lights;
	for ( viewLight_t *vLight = viewDef->viewLights; vLight != NULL; vLight = vLight->next ) {
		idRenderLightLocal *light = vLight->lightDef;
		if ( light->parms.type == LIGHT_DIRECTIONAL || light->parms.type == LIGHT_VOLUME || light->parms.noShadows || !light->lightShader->LightCastsShadows()
				|| light->lightShader->IsFogLight() || light->lightShader->IsBlendLight() ) {
			continue;
		}
		if ( !light->settling.IsSettled( time ) ) {
			numNormal++;
			continue;
		}
		if ( isSubview ) {
			if ( light->shadowSlot != -1 && slots[light->shadowSlot].drawing != 0 && slots[light->shadowSlot].isFinished ) {
				SetView( vLight, light->shadowSlot, SHADOWCACHE_USE );
				numUsed++;
			} else {
				numNormal++;
			}
			continue;
		}

		float distance;
		const int size = R_ShadowMapSize( vLight, viewDef, imageSize / 4, distance );
		slot_t &slot = slots[light->shadowSlot != -1 ? light->shadowSlot : AddSlot( light )];
		if ( size >= slot.wantedSize || time - slot.wantedTime > RETRY_TIME ) {
			slot.wantedSize = size;
			slot.wantedTime = time;
		}
		slot.distance = distance;
		slot.lastUse = time;
		slot.viewCount = tr.viewCount;
		lights.Append( vLight );
	}

	FitSizes();
	for ( int i = 0; i < lights.Num(); i++ ) {
		const int slotNum = lights[i]->lightDef->shadowSlot;
		slot_t &slot = slots[slotNum];
		if ( slot.drawing != 0 && !slot.isFinished && slot.drawFrame != tr.frameCount ) {
			slot.drawing = 0;		// something was missing
		}
		if ( UpdateSlot( slot ) ) {
			SetView( lights[i], slotNum, SHADOWCACHE_DRAW );
		} else if ( slot.drawing != 0 ) {
			SetView( lights[i], slotNum, SHADOWCACHE_USE );
			numUsed++;
		} else {
			numNormal++;
		}
	}
}

/*
================
idShadowCache::ShowStats
================
*/
void idShadowCache::ShowStats() {
	if ( !stat_shadowCache.IsShown() ) {
		return;
	}
	double area = 0.0;
	for ( int i = 0; i < slots.Num(); i++ ) {
		area += slots[i].numMaps * Square( (double)slots[i].size );
	}
	common->ShowDebugStat( "Shadow cache", "lights with cached shadows", "%i", numUsed );
	common->ShowDebugStat( "Shadow cache", "lights drawn to the cache", "%i", numDrawn );
	common->ShowDebugStat( "Shadow cache", "lights without it", "%i", numNormal );
	common->ShowDebugStat( "Shadow cache", "used space", "%.0f%%", area * 100.0 / Square( (double)imageSize ) );
}
