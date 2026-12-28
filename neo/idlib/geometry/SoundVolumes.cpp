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
#include "idlib/geometry/SoundVolumes.h"
#include "idlib/Lib.h"
#include "idlib/MapFile.h"

// how far an opening may end in front of a sound volume
const float OPENING_REACH	= 16.0f;

/*
================
idSoundVolumeMap::idSoundVolumeMap
================
*/
idSoundVolumeMap::idSoundVolumeMap( void ) {
	Clear();
}

/*
================
idSoundVolumeMap::Clear
================
*/
void idSoundVolumeMap::Clear( void ) {
	volumes.Clear();
	openings.Clear();
	exits.Clear();
	exits.SetNum( 1 );
}

/*
================
idSoundVolumeMap::Init
================
*/
void idSoundVolumeMap::Init( const idMapFile &mapFile ) {
	Clear();

	for ( int i = 1; i < mapFile.GetNumEntities(); i++ ) {
		const idMapEntity *mapEnt = mapFile.GetEntity( i );
		const char *className = mapEnt->epairs.GetString( "classname" );
		const bool isVolume = ( idStr::Icmp( className, "sound_volume" ) == 0 );

		if ( !isVolume && idStr::Icmp( className, "sound_opening" ) != 0 ) {
			continue;
		}

		idVolumeShape shape;
		if ( !shape.Init( *mapEnt ) ) {
			continue;
		}

		if ( isVolume ) {
			soundVolume_t volume;
			volume.reverb = mapEnt->epairs.GetString( "reverb" );
			volume.shape = shape;
			volume.reverbOnly = mapEnt->epairs.GetBool( "reverb_only" );
			volume.spaceNum = -1;

			int index = 0;
			while ( index < volumes.Num() && volumes[index].shape.Size() <= shape.Size() ) {
				index++;
			}
			volumes.Insert( volume, index );
		} else {
			if ( shape.Num() > 1 ) {
				idLib::common->Warning( "sound_opening '%s' has several volumes, only the first is used", mapEnt->epairs.GetString( "name" ) );
			}
			soundOpening_t &opening = openings.Alloc();
			opening.name = mapEnt->epairs.GetString( "name" );
			opening.shape = shape[0];
			opening.startsClosed = mapEnt->epairs.GetBool( "closed" );
		}
	}

	// until here the numbers in openings are those of the list, with -1 for outside of volumes
	for ( int i = 0; i < openings.Num(); i++ ) {
		if ( !InitOpening( openings[i] ) ) {
			idLib::common->Warning( "sound_opening '%s' doesn't lead from one sound volume to another", openings[i].name.c_str() );
			openings.RemoveIndex( i );
			i--;
		}
	}

	// volumes with openings get a number
	for ( int i = 0; i < openings.Num(); i++ ) {
		soundOpening_t &opening = openings[i];
		for ( int side = 0; side < 2; side++ ) {
			int &spaceNum = opening.spaces[side];
			if ( spaceNum >= 0 ) {
				soundVolume_t &volume = volumes[spaceNum];
				if ( volume.spaceNum < 0 ) {
					volume.spaceNum = exits.Num();
					exits.SetNum( exits.Num() + 1 );
				}
				spaceNum = volume.spaceNum;
			} else {
				spaceNum = 0;
			}
			exits[spaceNum].Append( i * 2 + side );
		}
	}

	ResetOpenings();
}

/*
================
idSoundVolumeMap::InitOpening

Finds out which way the opening leads. That is usually through its thinnest side.
================
*/
bool idSoundVolumeMap::InitOpening( soundOpening_t &opening ) const {
	const idConvexVolume &volume = opening.shape;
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
			opening.spaces[side] = -1;
			for ( float d = 1.0f; d <= OPENING_REACH && opening.spaces[side] < 0; d += 1.0f ) {
				opening.spaces[side] = VolumeIndex( center + normal * ( side ? bestMins - d : bestMaxs + d ) );
			}
		}
		if ( opening.spaces[0] == opening.spaces[1] ) {
			continue;
		}

		opening.plane.SetNormal( normal );
		opening.plane.FitThroughPoint( center );
		idWinding winding( opening.plane );
		for ( int j = 0; j < volume.planes.Num() && winding.GetNumPoints(); j++ ) {
			winding.ClipInPlace( -volume.planes[j], 0.0f );
		}
		if ( winding.GetNumPoints() < 3 ) {
			continue;
		}
		opening.windings[0] = winding;
		winding.ReverseSelf();
		opening.windings[1] = winding;
		return true;
	}
	return false;
}

/*
================
idSoundVolumeMap::ResetOpenings
================
*/
void idSoundVolumeMap::ResetOpenings( void ) {
	for ( int i = 0; i < openings.Num(); i++ ) {
		openings[i].closed = openings[i].startsClosed;
	}
}

/*
================
idSoundVolumeMap::SetOpeningClosed
================
*/
void idSoundVolumeMap::SetOpeningClosed( int opening, bool closed ) {
	if ( opening >= 1 && opening <= openings.Num() ) {
		openings[opening - 1].closed = closed;
	}
}

/*
================
idSoundVolumeMap::VolumeIndex

returns an index into the list of volumes, or -1
================
*/
int idSoundVolumeMap::VolumeIndex( const idVec3 &point ) const {
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( !volumes[i].reverbOnly && volumes[i].shape.ContainsPoint( point ) ) {
			return i;
		}
	}
	return -1;
}

/*
================
idSoundVolumeMap::FindSpace

returns the number of a space, or -1 if the point is in none
================
*/
int idSoundVolumeMap::FindSpace( const idVec3 &point ) const {
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( volumes[i].spaceNum < 0 ) {
			continue;
		}
		if ( volumes[i].shape.ContainsPoint( point ) ) {
			return volumes[i].spaceNum;
		}
	}
	// between two volumes the closer one counts
	for ( int i = 0; i < openings.Num(); i++ ) {
		if ( openings[i].shape.ContainsPoint( point, 0.0f ) ) {
			return openings[i].spaces[openings[i].plane.Distance( point ) >= 0.0f ? 0 : 1];
		}
	}
	return -1;
}

/*
================
idSoundVolumeMap::PointInSpace
================
*/
int idSoundVolumeMap::PointInSpace( const idVec3 &point, float distance ) const {
	const int space = FindSpace( point );
	if ( space >= 0 ) {
		return space;
	}
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( volumes[i].spaceNum < 0 ) {
			continue;
		}
		if ( volumes[i].shape.ContainsPoint( point, distance ) ) {
			return volumes[i].spaceNum;
		}
	}
	return 0;
}

/*
================
idSoundVolumeMap::ReverbName
================
*/
const char *idSoundVolumeMap::ReverbName( const idVec3 &point ) const {
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( volumes[i].reverb.Length() && volumes[i].shape.ContainsPoint( point ) ) {
			return volumes[i].reverb;
		}
	}
	// in the opening between two volumes the closer one counts
	const int space = FindSpace( point );
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( space > 0 && volumes[i].spaceNum == space ) {
			return volumes[i].reverb;
		}
	}
	return "";
}

/*
================
idSoundVolumeMap::NumExits
================
*/
int idSoundVolumeMap::NumExits( int space ) const {
	return exits[space].Num();
}

/*
================
idSoundVolumeMap::GetExit
================
*/
soundExit_t idSoundVolumeMap::GetExit( int space, int exitNum ) const {
	const int index = exits[space][exitNum];
	const int side = index & 1;
	const soundOpening_t &opening = openings[index >> 1];
	soundExit_t exit;

	exit.spaces[0] = opening.spaces[side];
	exit.spaces[1] = opening.spaces[!side];
	exit.winding = &opening.windings[side];
	exit.closed = opening.closed;
	return exit;
}

/*
================
idSoundVolumeMap::NumOpenings
================
*/
int idSoundVolumeMap::NumOpenings( void ) const {
	return openings.Num();
}

/*
================
idSoundVolumeMap::FindOpening
================
*/
int idSoundVolumeMap::FindOpening( const idBounds &bounds ) const {
	for ( int i = 0; i < openings.Num(); i++ ) {
		if ( openings[i].shape.IntersectsBounds( bounds ) ) {
			return i + 1;
		}
	}
	return 0;
}

/*
================
idSoundVolumeMap::FindOpening
================
*/
int idSoundVolumeMap::FindOpening( const char *name ) const {
	for ( int i = 0; i < openings.Num(); i++ ) {
		if ( openings[i].name.Icmp( name ) == 0 ) {
			return i + 1;
		}
	}
	return 0;
}

/*
================
idSoundVolumeMap::IsOpeningClosed
================
*/
bool idSoundVolumeMap::IsOpeningClosed( int opening ) const {
	if ( opening < 1 || opening > openings.Num() ) {
		return false;
	}
	return openings[opening - 1].closed;
}

/*
================
idSoundVolumeMap::GetFaces
================
*/
void idSoundVolumeMap::GetFaces( int space, idList<idWinding> &faces ) const {
	for ( int i = 0; i < volumes.Num(); i++ ) {
		if ( volumes[i].spaceNum == space ) {
			for ( int j = 0; j < volumes[i].shape.Num(); j++ ) {
				faces.Append( volumes[i].shape[j].faces );
			}
		}
	}
}
