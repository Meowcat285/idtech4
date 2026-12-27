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

#ifndef __ROOMMAP_H__
#define __ROOMMAP_H__

#include "idlib/containers/List.h"
#include "idlib/bv/Bounds.h"
#include "idlib/geometry/Winding.h"
#include "idlib/Str.h"

/*
===============================================================================

	The rooms of a level and the doorways between them.

	Both are optional. Room 0 is everything that isn't in a room, so a level
	without rooms is one big room. The other rooms are "room" entities, whose
	brushes give the shape. A place in several rooms belongs to the smallest
	one. A room without doorways isn't closed off from what is around it, and
	only gives the place a name.

	"doorway" entities have a brush in the opening between two rooms.

===============================================================================
*/

class idMapFile;
class idMapEntity;

// what a closed doorway stops
typedef enum {
	DOORWAY_BLOCK_NONE	= 0,
	DOORWAY_BLOCK_VIEW	= 1,
	DOORWAY_BLOCK_SOUND	= 2,
	DOORWAY_BLOCK_ALL	= 3
} doorwayBlock_t;

const int DOORWAY_STATE_BITS = 2;

typedef struct {
	int						rooms[2];		// rooms[0] is the one that was asked for, rooms[1] the one behind the doorway
	const idWinding *		winding;		// counter clockwise seen from rooms[0]
	int						blockingBits;	// doorwayBlock_t
	int						doorway;		// for SetDoorwayState
} roomExit_t;

// virtual, because the game gets it from the engine
class idRoomMap {
public:
							idRoomMap( void );
	virtual					~idRoomMap( void ) {}

	void					Clear( void );
	void					Init( const idMapFile &mapFile );
							// puts all doorways into the state that the level gives them
	void					ResetDoorways( void );
	void					SetDoorwayState( int doorway, int blockingBits );

							// at least 1
	virtual int				NumRooms( void ) const;
	virtual int				PointInRoom( const idVec3 &point ) const;
							// also finds a room next to the point, for things that are partly inside of a wall
	virtual int				PointNearRoom( const idVec3 &point, float distance ) const;
							// returns the number of rooms, which is 0 only for cleared bounds
	virtual int				BoundsInRooms( const idBounds &bounds, int *roomNums, int maxRooms ) const;
							// the name for players, empty if there is none
	virtual const char *	LocationName( const idVec3 &point ) const;

	virtual int				NumExits( int room ) const;
	virtual roomExit_t		GetExit( int room, int exitNum ) const;

							// doorways are numbered from 1, 0 is none
	virtual int				NumDoorways( void ) const;
	virtual int				FindDoorway( const idBounds &bounds ) const;
	virtual int				FindDoorway( const char *name ) const;
	virtual int				GetDoorwayState( int doorway ) const;
	virtual const idBounds &GetDoorwayBounds( int doorway ) const;

							// the faces of the brushes that make up a room, for drawing them
	void					GetFaces( int room, idList<idWinding> &faces ) const;

private:
	// a convex part of a room, or a doorway
	class idVolume {
	public:
		idList<idPlane>		planes;
		idList<idWinding>	faces;
		idBounds			bounds;

		bool				Init( const idMapEntity &mapEnt, int primitiveNum );
		bool				ContainsPoint( const idVec3 &point, float epsilon ) const;
		bool				ContainsBounds( const idBounds &b ) const;
		bool				IntersectsBounds( const idBounds &b ) const;
	};

	typedef struct {
		idStr				name;
		idStr				location;
		idList<idVolume>	volumes;
		float				size;
		bool				open;			// never closed off
		int					roomNum;		// -1 if it only gives a name
	} room_t;

	typedef struct {
		idStr				name;
		idVolume			volume;
		idPlane				plane;			// the front is on the side of rooms[0]
		idWinding			windings[2];	// seen from each side
		int					rooms[2];
		int					defaultBits;
		int					blockingBits;
	} doorway_t;

	idList<room_t>			rooms;			// from small to large
	idList<doorway_t>		doorways;
	idList< idList<int> >	exits;			// for each room, a doorway and a side in the lowest bit

	int						RoomIndex( const idVec3 &point, bool skipOpen ) const;
	int						FindRoom( const idVec3 &point ) const;
	bool					InitDoorway( doorway_t &doorway ) const;
};

#endif /* !__ROOMMAP_H__ */
