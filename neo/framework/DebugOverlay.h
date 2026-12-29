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

#ifndef __DEBUGOVERLAY_H__
#define __DEBUGOVERLAY_H__

#include "idlib/Str.h"
#include "idlib/containers/List.h"

/*
===============================================================================

	Statistics for developers, in a small window at the top right of the screen.

	They are added with common->ShowDebugStat. Whoever has a value adds it again
	in every frame. A section that isn't updated anymore disappears.

===============================================================================
*/

class idDebugOverlay {
public:
					idDebugOverlay( void );

					// Replaces the value if the section already has one with that name in this frame.
	void			AddStat( const char *section, const char *name, const char *value );

	bool			IsEmpty( void ) const { return sections.Num() == 0; }

					// Adds the windows to the current ImGui frame, more than one if they are higher than the screen.
					// Gives back where they end on the left and at the bottom, or where they would start if there are none.
	void			DrawImGui( float &left, float &bottom );

					// For builds and programs without ImGui, like the editor.
	void			DrawWithoutImGui( void ) const;

					// Called when a picture is finished. Values that are added later belong to the next one.
	void			EndFrame( void );

private:
	static const int MAX_WINDOWS = 8;

	struct stat_t {
		idStr		name;
		idStr		value;
	};
	struct section_t {
		idStr		name;
		idList<stat_t> stats;
		int			frame;				// in which the stats were added
		int			time;
	};

	idList<section_t> sections;			// in the order in which they appeared
	int				frame;
	int				lastNumSections;
	int				lastNumWindows;
	float			lastWidth[MAX_WINDOWS];
};

extern idDebugOverlay	debugOverlay;

#endif /* !__DEBUGOVERLAY_H__ */
