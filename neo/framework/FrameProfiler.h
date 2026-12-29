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

#ifndef __FRAMEPROFILER_H__
#define __FRAMEPROFILER_H__

#include "idlib/Str.h"
#include "framework/Common.h"
#include "sys/sys_imgui.h"

/*
===============================================================================

	Shows how long the parts of a frame take on the CPU and on the graphics card, with
	"stat unit", "stat unitGraph", "stat cpu" and "stat gpu".

	Parts of the CPU's work are marked with idProfileScope, see Common.h. Only the main thread is measured.
	The renderer marks its passes with RB_BeginPass. Nothing is measured while none of them is shown.

===============================================================================
*/

class idFrameProfiler {
public:
					idFrameProfiler( void );

					// Starts a frame, and ends the one before. Outside of all scopes
	void			BeginFrame( void );

					// doesn't change during a frame
	bool			IsEnabled( void ) const { return enabled; }
					// the number of the current frame, for AddGpuTime
	int				GetFrame( void ) const { return frame; }

					// Time spent waiting isn't part of the scopes around it
	void			BeginScope( const char *name, profileWait_t wait );
	void			EndScope( void );
					// for something inside of the current scope that was measured in another way
	void			AddTime( const char *name, profileWait_t wait, double msec );

					// The graphics card finishes frames later. Several times for the same pass are added up
	void			AddGpuTime( int gpuFrame, const char *pass, double msec );

					// adds the window to the current ImGui frame, below the debug overlay or to the left of it
	void			DrawImGui( float overlayLeft, float overlayBottom );

private:
	static const int MAX_ROWS = 64;
	static const int MAX_DEPTH = 16;
	static const int HISTORY = 240;			// frames

	struct row_t {
		idStr		name;
		int			parent;					// -1 for none
		profileWait_t wait;
		float		msec[HISTORY];
		float		average;				// these two are what is shown
		float		highest;
	};
	struct table_t {
		row_t		rows[MAX_ROWS];
		int			numRows;
	};

	bool			enabled;
	int				frame;
	int				numFrames;				// in the history, without the current one. -1 in the first one, which isn't counted
	double			frameStart;
	double			lastUpdate;

	table_t			cpu;
	table_t			waits;
	table_t			gpu;
	float			frameMsec[HISTORY];
	float			waitMsec[HISTORY];
	float			gpuMsec[HISTORY];		// -1 if unknown

	struct scope_t {
		int			row;					// -1 if there were too many
		profileWait_t wait;
		double		start;
		double		waited;					// inside of it
	};
	scope_t			scopes[MAX_DEPTH];		// that are open
	int				depth;					// can be higher than MAX_DEPTH

	float			averageFrame;
	float			highestFrame;
	float			averageWait[NUM_PROFILE_WAITS];
	float			averageGpu;				// -1 if unknown
	float			highestGpu;

	float			fullHeight;				// of the window, if its text has the normal size
	float			lastScale;				// of the text, in the last frame

	void			Clear( void );
	int				FindRow( table_t &table, const char *name, int parent, profileWait_t wait );
	void			AddWait( int row, double msec );
	void			Update( void );
	void			UpdateRows( table_t &table, int numAveraged, const float *known );
	const char *	GetLimit( void ) const;
	void			ShowRowsWithoutImGui( const char *section, const table_t &table ) const;
	void			ShowWithoutImGui( void ) const;
	void			DrawGraph( void ) const;
	void			DrawRow( const char *name, int indent, float average, float highest ) const;
	void			DrawRows( const table_t &table, int parent, int indent, bool withChildren ) const;
#ifndef IMGUI_DISABLE
	void			DrawTable( const char *name, const ImVec4 &color, float average, float highest, const table_t *table, bool withChildren ) const;
#endif
};

extern idFrameProfiler	frameProfiler;

#endif /* !__FRAMEPROFILER_H__ */
