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
#include "idlib/geometry/RoomMap.h"
#include "idlib/LangDict.h"
#include "idlib/Lib.h"
#include "idlib/MapFile.h"

// how far a doorway may end in front of a room
const float DOORWAY_REACH	= 16.0f;

/*
================
idRoomMap::idVolume::Init
================
*/
bool idRoomMap::idVolume::Init( const idMapEntity &mapEnt, int primitiveNum ) {
	const idMapPrimitive *primitive = mapEnt.GetPrimitive( primitiveNum );
	idVec3 origin;
	idMat3 axis;

	planes.Clear();
	faces.Clear();
	bounds.Clear();

	if ( primitive->GetType() != idMapPrimitive::TYPE_BRUSH ) {
		return false;
	}

	mapEnt.epairs.GetVector( "origin", "0 0 0", origin );
	mapEnt.epairs.GetMatrix( "rotation", "1 0 0 0 1 0 0 0 1", axis );

	const idMapBrush *brush = static_cast<const idMapBrush *>( primitive );
	for ( int i = 0; i < brush->GetNumSides(); i++ ) {
		idPlane plane = brush->GetSide( i )->GetPlane();
		plane.SetNormal( plane.Normal() * axis );
		planes.Append( plane.Translate( origin ) );
	}

	for ( int i = 0; i < planes.Num(); i++ ) {
		idWinding face( planes[i] );
		for ( int j = 0; j < planes.Num() && face.GetNumPoints(); j++ ) {
			if ( j != i ) {
				face.ClipInPlace( -planes[j], 0.0f );
			}
		}
		if ( face.GetNumPoints() >= 3 ) {
			for ( int j = 0; j < face.GetNumPoints(); j++ ) {
				bounds.AddPoint( face[j].ToVec3() );
			}
			faces.Append( face );
		}
	}
	return faces.Num() >= 4;
}

/*
================
idRoomMap::idVolume::ContainsPoint
================
*/
bool idRoomMap::idVolume::ContainsPoint( const idVec3 &point, float epsilon ) const {
	for ( int i = 0; i < planes.Num(); i++ ) {
		if ( planes[i].Distance( point ) > epsilon ) {
			return false;
		}
	}
	return true;
}

/*
================
idRoomMap::idVolume::ContainsBounds
================
*/
bool idRoomMap::idVolume::ContainsBounds( const idBounds &b ) const {
	for ( int i = 0; i < planes.Num(); i++ ) {
		if ( b.PlaneSide( planes[i], 0.0f ) != PLANESIDE_BACK ) {
			return false;
		}
	}
	return true;
}

/*
================
idRoomMap::idVolume::IntersectsBounds

can be wrong next to edges, where it finds a little too much
================
*/
bool idRoomMap::idVolume::IntersectsBounds( const idBounds &b ) const {
	if ( !bounds.IntersectsBounds( b ) ) {
		return false;
	}
	for ( int i = 0; i < planes.Num(); i++ ) {
		if ( b.PlaneSide( planes[i], 0.0f ) == PLANESIDE_FRONT ) {
			return false;
		}
	}
	return true;
}

/*
================
idRoomMap::idRoomMap
================
*/
idRoomMap::idRoomMap( void ) {
	Clear();
}

/*
================
idRoomMap::Clear
================
*/
void idRoomMap::Clear( void ) {
	rooms.Clear();
	doorways.Clear();
	exits.Clear();
	exits.SetNum( 1 );
}

/*
================
idRoomMap::Init
================
*/
void idRoomMap::Init( const idMapFile &mapFile ) {
	Clear();

	for ( int i = 1; i < mapFile.GetNumEntities(); i++ ) {
		const idMapEntity *mapEnt = mapFile.GetEntity( i );
		const char *name = mapEnt->epairs.GetString( "name" );

		if ( mapEnt->HasGeometry() ) {
			continue;
		}

		idList<idVolume> volumes;
		for ( int j = 0; j < mapEnt->GetNumPrimitives(); j++ ) {
			idVolume volume;
			if ( volume.Init( *mapEnt, j ) ) {
				volumes.Append( volume );
			} else {
				idLib::common->Warning( "'%s' has something other than a closed brush, which is ignored", name );
			}
		}
		if ( volumes.Num() == 0 ) {
			idLib::common->Warning( "'%s' has no brushes", name );
			continue;
		}

		if ( idStr::Icmp( mapEnt->epairs.GetString( "classname" ), "room" ) == 0 ) {
			room_t room;
			room.name = name;
			room.location = mapEnt->epairs.GetString( "location" );
			room.volumes = volumes;
			room.open = mapEnt->epairs.GetBool( "open" );
			room.roomNum = -1;
			room.size = 0.0f;
			for ( int j = 0; j < volumes.Num(); j++ ) {
				room.size += volumes[j].bounds.GetVolume();
			}

			int index = 0;
			while ( index < rooms.Num() && rooms[index].size <= room.size ) {
				index++;
			}
			rooms.Insert( room, index );
		} else {
			if ( volumes.Num() > 1 ) {
				idLib::common->Warning( "doorway '%s' has several brushes, only the first is used", name );
			}
			doorway_t &doorway = doorways.Alloc();
			doorway.name = name;
			doorway.volume = volumes[0];
			doorway.defaultBits = DOORWAY_BLOCK_NONE;
			if ( mapEnt->epairs.GetBool( "closed" ) ) {
				doorway.defaultBits = DOORWAY_BLOCK_ALL;
			} else if ( mapEnt->epairs.GetBool( "window" ) ) {
				doorway.defaultBits = DOORWAY_BLOCK_SOUND;
			}
		}
	}

	// until here the numbers in doorways are those of the list, with -1 for outside of rooms
	for ( int i = 0; i < doorways.Num(); i++ ) {
		if ( !InitDoorway( doorways[i] ) ) {
			idLib::common->Warning( "doorway '%s' doesn't lead from one room to another", doorways[i].name.c_str() );
			doorways.RemoveIndex( i );
			i--;
		}
	}

	// rooms with doorways get a number
	for ( int i = 0; i < doorways.Num(); i++ ) {
		doorway_t &doorway = doorways[i];
		for ( int side = 0; side < 2; side++ ) {
			int &roomNum = doorway.rooms[side];
			if ( roomNum >= 0 ) {
				room_t &room = rooms[roomNum];
				if ( room.roomNum < 0 ) {
					room.roomNum = exits.Num();
					exits.SetNum( exits.Num() + 1 );
				}
				roomNum = room.roomNum;
			} else {
				roomNum = 0;
			}
			exits[roomNum].Append( i * 2 + side );
		}
	}

	ResetDoorways();
}

/*
================
idRoomMap::InitDoorway

Finds out which way the doorway leads. That is usually through its thinnest side.
================
*/
bool idRoomMap::InitDoorway( doorway_t &doorway ) const {
	const idVolume &volume = doorway.volume;
	const idVec3 center = volume.bounds.GetCenter();
	idList<bool> tried;

	tried.AssureSize( volume.planes.Num(), false );

	for ( int i = 0; i < volume.planes.Num(); i++ ) {
		float bestMins = 0.0f, bestMaxs = 0.0f;
		int best = -1;

		for ( int j = 0; j < volume.planes.Num(); j++ ) {
			if ( tried[j] ) {
				continue;
			}
			float mins = idMath::INFINITY, maxs = -idMath::INFINITY;
			for ( int k = 0; k < volume.faces.Num(); k++ ) {
				for ( int l = 0; l < volume.faces[k].GetNumPoints(); l++ ) {
					const float d = ( volume.faces[k][l].ToVec3() - center ) * volume.planes[j].Normal();
					mins = Min( mins, d );
					maxs = Max( maxs, d );
				}
			}
			if ( best < 0 || maxs - mins < bestMaxs - bestMins - 0.01f ) {
				best = j;
				bestMins = mins;
				bestMaxs = maxs;
			}
		}
		tried[best] = true;

		const idVec3 &normal = volume.planes[best].Normal();
		for ( int side = 0; side < 2; side++ ) {
			doorway.rooms[side] = -1;
			for ( float d = 1.0f; d <= DOORWAY_REACH && doorway.rooms[side] < 0; d += 1.0f ) {
				doorway.rooms[side] = RoomIndex( center + normal * ( side ? bestMins - d : bestMaxs + d ), true );
			}
		}
		if ( doorway.rooms[0] == doorway.rooms[1] ) {
			continue;
		}

		doorway.plane.SetNormal( normal );
		doorway.plane.FitThroughPoint( center );
		idWinding winding( doorway.plane );
		for ( int j = 0; j < volume.planes.Num() && winding.GetNumPoints(); j++ ) {
			winding.ClipInPlace( -volume.planes[j], 0.0f );
		}
		if ( winding.GetNumPoints() < 3 ) {
			continue;
		}
		doorway.windings[0] = winding;
		winding.ReverseSelf();
		doorway.windings[1] = winding;
		return true;
	}
	return false;
}

/*
================
idRoomMap::ResetDoorways
================
*/
void idRoomMap::ResetDoorways( void ) {
	for ( int i = 0; i < doorways.Num(); i++ ) {
		doorways[i].blockingBits = doorways[i].defaultBits;
	}
}

/*
================
idRoomMap::SetDoorwayState
================
*/
void idRoomMap::SetDoorwayState( int doorway, int blockingBits ) {
	if ( doorway >= 1 && doorway <= doorways.Num() ) {
		doorways[doorway - 1].blockingBits = blockingBits;
	}
}

/*
================
idRoomMap::RoomIndex

returns an index into the list of rooms, or -1
================
*/
int idRoomMap::RoomIndex( const idVec3 &point, bool skipOpen ) const {
	for ( int i = 0; i < rooms.Num(); i++ ) {
		if ( skipOpen && rooms[i].open ) {
			continue;
		}
		for ( int j = 0; j < rooms[i].volumes.Num(); j++ ) {
			if ( rooms[i].volumes[j].ContainsPoint( point, 0.0f ) ) {
				return i;
			}
		}
	}
	return -1;
}

/*
================
idRoomMap::FindRoom

returns the number of a room, or -1 if the point is in none
================
*/
int idRoomMap::FindRoom( const idVec3 &point ) const {
	for ( int i = 0; i < rooms.Num(); i++ ) {
		if ( rooms[i].roomNum < 0 ) {
			continue;
		}
		for ( int j = 0; j < rooms[i].volumes.Num(); j++ ) {
			if ( rooms[i].volumes[j].ContainsPoint( point, 0.0f ) ) {
				return rooms[i].roomNum;
			}
		}
	}
	// between two rooms the closer one counts
	for ( int i = 0; i < doorways.Num(); i++ ) {
		if ( doorways[i].volume.ContainsPoint( point, 0.0f ) ) {
			return doorways[i].rooms[doorways[i].plane.Distance( point ) >= 0.0f ? 0 : 1];
		}
	}
	return -1;
}

/*
================
idRoomMap::NumRooms
================
*/
int idRoomMap::NumRooms( void ) const {
	return exits.Num();
}

/*
================
idRoomMap::PointInRoom
================
*/
int idRoomMap::PointInRoom( const idVec3 &point ) const {
	return Max( FindRoom( point ), 0 );
}

/*
================
idRoomMap::PointNearRoom
================
*/
int idRoomMap::PointNearRoom( const idVec3 &point, float distance ) const {
	const int room = FindRoom( point );
	if ( room >= 0 ) {
		return room;
	}
	for ( int i = 0; i < rooms.Num(); i++ ) {
		if ( rooms[i].roomNum < 0 ) {
			continue;
		}
		for ( int j = 0; j < rooms[i].volumes.Num(); j++ ) {
			if ( rooms[i].volumes[j].ContainsPoint( point, distance ) ) {
				return rooms[i].roomNum;
			}
		}
	}
	return 0;
}

/*
================
idRoomMap::BoundsInRooms
================
*/
int idRoomMap::BoundsInRooms( const idBounds &bounds, int *roomNums, int maxRooms ) const {
	int numRooms = 0;

	if ( bounds.IsCleared() || maxRooms <= 0 ) {
		return 0;
	}
	if ( exits.Num() == 1 ) {
		roomNums[0] = 0;
		return 1;
	}

	// something that only touches the other side of a wall or a floor isn't there
	const idVec3 center = bounds.GetCenter();
	idBounds b;
	for ( int i = 0; i < 3; i++ ) {
		b[0][i] = Min( bounds[0][i] + 1.0f, center[i] );
		b[1][i] = Max( bounds[1][i] - 1.0f, center[i] );
	}

	if ( FindRoom( center ) < 0 ) {
		roomNums[numRooms++] = 0;
	}

	bool inside = false;
	for ( int i = 0; i < rooms.Num() && !inside && numRooms < maxRooms; i++ ) {
		if ( rooms[i].roomNum < 0 ) {
			continue;
		}
		bool touches = false;
		for ( int j = 0; j < rooms[i].volumes.Num() && !inside; j++ ) {
			if ( rooms[i].volumes[j].IntersectsBounds( b ) ) {
				touches = true;
				inside = rooms[i].volumes[j].ContainsBounds( b );
			}
		}
		if ( touches ) {
			roomNums[numRooms++] = rooms[i].roomNum;
		}
	}

	// a door is seen from both sides, also if it's in the middle of a thick wall
	for ( int i = 0; i < doorways.Num(); i++ ) {
		if ( !doorways[i].volume.IntersectsBounds( b ) ) {
			continue;
		}
		for ( int side = 0; side < 2; side++ ) {
			int j;
			for ( j = 0; j < numRooms; j++ ) {
				if ( roomNums[j] == doorways[i].rooms[side] ) {
					break;
				}
			}
			if ( j == numRooms && numRooms < maxRooms ) {
				roomNums[numRooms++] = doorways[i].rooms[side];
			}
		}
	}

	return numRooms;
}

/*
================
idRoomMap::LocationName
================
*/
const char *idRoomMap::LocationName( const idVec3 &point ) const {
	const int index = RoomIndex( point, false );

	if ( index >= 0 ) {
		return rooms[index].location;
	}
	const int room = FindRoom( point );
	for ( int i = 0; i < rooms.Num(); i++ ) {
		if ( room > 0 && rooms[i].roomNum == room ) {
			return rooms[i].location;
		}
	}
	return "";
}

/*
================
idRoomMap::NumExits
================
*/
int idRoomMap::NumExits( int room ) const {
	return exits[room].Num();
}

/*
================
idRoomMap::GetExit
================
*/
roomExit_t idRoomMap::GetExit( int room, int exitNum ) const {
	const int index = exits[room][exitNum];
	const int side = index & 1;
	const doorway_t &doorway = doorways[index >> 1];
	roomExit_t exit;

	exit.rooms[0] = doorway.rooms[side];
	exit.rooms[1] = doorway.rooms[!side];
	exit.winding = &doorway.windings[side];
	exit.blockingBits = doorway.blockingBits;
	exit.doorway = ( index >> 1 ) + 1;
	return exit;
}

/*
================
idRoomMap::NumDoorways
================
*/
int idRoomMap::NumDoorways( void ) const {
	return doorways.Num();
}

/*
================
idRoomMap::FindDoorway
================
*/
int idRoomMap::FindDoorway( const idBounds &bounds ) const {
	for ( int i = 0; i < doorways.Num(); i++ ) {
		if ( doorways[i].volume.IntersectsBounds( bounds ) ) {
			return i + 1;
		}
	}
	return 0;
}

/*
================
idRoomMap::FindDoorway
================
*/
int idRoomMap::FindDoorway( const char *name ) const {
	for ( int i = 0; i < doorways.Num(); i++ ) {
		if ( doorways[i].name.Icmp( name ) == 0 ) {
			return i + 1;
		}
	}
	return 0;
}

/*
================
idRoomMap::GetDoorwayState
================
*/
int idRoomMap::GetDoorwayState( int doorway ) const {
	if ( doorway < 1 || doorway > doorways.Num() ) {
		return DOORWAY_BLOCK_NONE;
	}
	return doorways[doorway - 1].blockingBits;
}

/*
================
idRoomMap::GetDoorwayBounds
================
*/
const idBounds &idRoomMap::GetDoorwayBounds( int doorway ) const {
	return doorways[doorway - 1].volume.bounds;
}

/*
================
idRoomMap::GetFaces
================
*/
void idRoomMap::GetFaces( int room, idList<idWinding> &faces ) const {
	for ( int i = 0; i < rooms.Num(); i++ ) {
		if ( rooms[i].roomNum == room ) {
			for ( int j = 0; j < rooms[i].volumes.Num(); j++ ) {
				faces.Append( rooms[i].volumes[j].faces );
			}
		}
	}
}
