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

#ifndef __WATCHDOG_H__
#define __WATCHDOG_H__

/*
	Graphics drivers can wait forever inside of a call, and the window is frozen then. A second thread
	notices that, writes down which call it is, and ends the program if it doesn't return.
*/

#include <chrono>
#include <string>

void	Watchdog_Start();
		// printed if the program gets stuck
void	Watchdog_SetReport( const std::string &report );

		// Milliseconds that the main thread spent in the steps with this name since the last call.
		// Includes the steps inside of them
double	Watchdog_TakeTime( const std::string &name );

// The main thread is inside of this step as long as the object exists. They can be nested.
class idWatchedStep {
public:
	explicit			idWatchedStep( const char *name, int maxSeconds = 15 );
						~idWatchedStep();

						idWatchedStep( const idWatchedStep & ) = delete;
	idWatchedStep &		operator=( const idWatchedStep & ) = delete;

private:
	const char *		oldName;
	int					oldMaxSeconds;
	std::chrono::steady_clock::time_point	start;
};

#endif /* !__WATCHDOG_H__ */
