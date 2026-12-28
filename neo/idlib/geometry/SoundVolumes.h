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

#ifndef __SOUNDVOLUMES_H__
#define __SOUNDVOLUMES_H__

#include "idlib/geometry/VolumeShape.h"
#include "idlib/Str.h"

/*
===============================================================================

	The sound volumes of a level and the openings between them.

	Both are optional. A "sound_volume" entity with openings is a space that
	is closed off from the others: sound only gets out through the openings.
	Space 0 is everything that isn't in one. Without openings, a volume just
	changes the reverb. Where volumes overlap, the smallest one counts.

	A "sound_opening" entity has a volume in the opening between two spaces.

===============================================================================
*/

class idMapFile;

typedef struct {
	int						spaces[2];		// spaces[0] is the one that was asked for, spaces[1] the one behind the opening
	const idWinding *		winding;		// counter clockwise seen from spaces[0]
	bool					closed;			// muffles what goes through
} soundExit_t;

// virtual, because the game gets it from the engine
class idSoundVolumeMap {
public:
							idSoundVolumeMap( void );
	virtual					~idSoundVolumeMap( void ) {}

	void					Clear( void );
	void					Init( const idMapFile &mapFile );
							// puts all openings into the state that the level gives them
	void					ResetOpenings( void );
	void					SetOpeningClosed( int opening, bool closed );

							// a distance also finds a space next to the point, for things that are partly inside of a wall
	virtual int				PointInSpace( const idVec3 &point, float distance ) const;
							// the reverb of the smallest volume, empty if there is none
	virtual const char *	ReverbName( const idVec3 &point ) const;

	virtual int				NumExits( int space ) const;
	virtual soundExit_t		GetExit( int space, int exitNum ) const;

							// openings are numbered from 1, 0 is none
	virtual int				NumOpenings( void ) const;
	virtual int				FindOpening( const idBounds &bounds ) const;
	virtual int				FindOpening( const char *name ) const;
	virtual bool			IsOpeningClosed( int opening ) const;

							// the faces of the volumes that make up a space, for drawing them
	void					GetFaces( int space, idList<idWinding> &faces ) const;

private:
	typedef struct {
		idStr				reverb;
		idVolumeShape		shape;
		bool				reverbOnly;		// never closed off
		int					spaceNum;		// -1 if it only has a reverb
	} soundVolume_t;

	typedef struct {
		idStr				name;
		idConvexVolume		shape;
		idPlane				plane;			// the front is on the side of spaces[0]
		idWinding			windings[2];	// seen from each side
		int					spaces[2];
		bool				startsClosed;
		bool				closed;
	} soundOpening_t;

	idList<soundVolume_t>	volumes;		// from small to large
	idList<soundOpening_t>	openings;
	idList< idList<int> >	exits;			// for each space, an opening and a side in the lowest bit

	int						VolumeIndex( const idVec3 &point ) const;
	int						FindSpace( const idVec3 &point ) const;
	bool					InitOpening( soundOpening_t &opening ) const;
};

#endif /* !__SOUNDVOLUMES_H__ */
