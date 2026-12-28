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

#ifndef __SHADOWCACHE_H__
#define __SHADOWCACHE_H__

/*
	Keeps the shadow maps of lights and models that don't move, so that they aren't drawn again for each view.

	The cached shadow maps of all lights share one image. They only have what has settled, which means that it
	didn't move for some time. If something else is in the light, a copy of the shadow map gets that on top.
	The idea of settled models and of drawing the others on a copy is from the shadow cache in s&box.

	This is the front end's part, which decides what is where in the image. Shadow_NVRHI.cpp draws it.
*/

const int NUM_CUBE_SIDES = 6;
const int MIN_SHADOW_SIZE = 64;

// Knows if something has stopped moving. What moves again and again has to wait longer
class idSettling {
public:
							idSettling() : lastMove( 0 ), numMoves( -1 ) {}

	void					Move( int time );
	bool					IsSettled( int time ) const { return time - lastMove >= ( numMoves > MAX_MOVES ? LONG_WAIT : WAIT ); }

private:
	static const int		WAIT = 2000;
	static const int		LONG_WAIT = 30000;
	static const int		MAX_MOVES = 2;

	int						lastMove;
	int						numMoves;				// after it had settled. The first one is when it's created
};

typedef enum {
	SHADOWCACHE_NONE,			// the light needs normal shadow maps
	SHADOWCACHE_USE,
	SHADOWCACHE_DRAW			// first draws viewLight_t::cachedShadows
} shadowCacheState_t;

// what a view knows about a light's cached shadow maps
typedef struct {
	shadowCacheState_t		state;
	int						slot;
	int						drawing;				// for idShadowCache::Finish
	int						size;					// of each shadow map
	int						x[NUM_CUBE_SIDES];
	int						y[NUM_CUBE_SIDES];
} viewShadowCache_t;

class idRenderLightLocal;
struct viewDef_s;
struct viewLight_s;

class idShadowCache {
public:
							idShadowCache();

							// Fills in viewLight_t::shadowCache for all lights of the view. A subview's commands run
							// before those of the view that it is in, so it can't change anything
	void					PrepareView( viewDef_s *viewDef, bool isSubview );

							// when the light is moved or removed
	void					FreeLight( idRenderLightLocal *light );
							// one of the cached models has moved or is gone
	void					ModelChanged( const idRenderLightLocal *light );
							// a model has settled, but the shadow maps don't have it yet
	void					ModelSettled( const idRenderLightLocal *light );
							// if images, materials or the graphics system were loaded again
	void					Clear();

							// width and height of the image, 1 if there is none
	int						ImageSize() const;
							// the back end has drawn all of the light's shadow maps
	void					Finish( int slot, int drawing );

							// for r_showShadowCache
	void					ShowStats();

private:
	struct tile_t {
		int					x;
		int					y;
	};

	struct slot_t {
		idRenderLightLocal *light;					// NULL if the slot is free
		int					numMaps;
		int					size;					// 0 = has no place in the image
		tile_t				tiles[NUM_CUBE_SIDES];
		int					wantedSize;				// from the distance to the viewer
		int					wantedTime;
		int					targetSize;				// so that all of them fit
		float				distance;
		int					drawing;				// 0 = has to be drawn
		int					drawTime;
		int					drawFrame;
		bool				isFinished;
		bool				isIncomplete;			// see ModelSettled
		int					growTime;				// no larger size before then
		int					lastUse;
		int					viewCount;
	};

	static const int		NUM_LEVELS = 10;		// sizes from MIN_SHADOW_SIZE on, each is twice as large

	idList<slot_t>			slots;
	idList<tile_t>			freeTiles[NUM_LEVELS];
	int						imageSize;
	int						lastDrawing;
	int						time;
	int						frameCount;
	int						numDrawn;				// in this frame
	int						shortageTime;			// when something didn't get the size that it should have

	// for ShowStats, in this frame
	int						numUsed;
	int						numNormal;

	void					Reset( int size );
	bool					AllocTile( int size, tile_t &tile );
	void					FreeTile( tile_t tile, int size );
	void					FreeTiles( slot_t &slot );
	void					FreeSlot( slot_t &slot );
	bool					FreeUnusedSlot();
	int						AddSlot( idRenderLightLocal *light );
	void					FitSizes();
	bool					FindPlace( slot_t &slot );
	bool					UpdateSlot( slot_t &slot );
	void					SetView( struct viewLight_s *vLight, int slotNum, shadowCacheState_t state ) const;
};

extern idShadowCache		shadowCache;

						// Width and height of a light's shadow maps, which are smaller if it is far away from the viewer.
						// Also returns that distance
int						R_ShadowMapSize( const viewLight_s *vLight, const viewDef_s *viewDef, int largest, float &distance );

#endif /* !__SHADOWCACHE_H__ */
