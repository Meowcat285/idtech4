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

#ifndef __PROJECTRUNNER_H__
#define __PROJECTRUNNER_H__

#include <QtCore/QMap>
#include <QtCore/QPair>
#include <QtCore/QProcess>
#include <QtCore/QStringList>

#include <functional>

/*
===============================================================================

	Opens projects in the editor and plays them in the game. The launcher and the
	editor both use this.

	A program keeps running when the one that started it is closed.

===============================================================================
*/

typedef enum {
	PROGRAM_GAME,
	PROGRAM_EDITOR
} projectProgram_t;

static const char * const	SETTINGS_ORGANIZATION	= "meowTech4";	// where the launcher and the editor keep their settings

class idProjectRunner {
public:
							// returns an empty text if it can't be found
	static QString			FindProgram( projectProgram_t program );
							// Folder with the engine's own game library, which comes with the game. Empty if there is none
	static QString			FindGameLibrary();
							// an empty path goes back to finding the game automatically
	static void				SetGame( const QString &path );

							// the launcher and the editor call this when they start, it takes over what they saved before the engine had a name
	static void				ImportOldSettings();

							// returns false and the reason if the program couldn't be started
	bool					Run( projectProgram_t program, const QString &projectFile, const QStringList &arguments, QString &error );
	bool					IsRunning( projectProgram_t program, const QString &projectFile ) const { return processes.contains( { program, projectFile } ); }

							// called when a program has ended, the error is empty if it ended normally
	std::function<void( const QString &projectFile, const QString &error )>	onFinished;

private:
	typedef QPair<int, QString> processKey_t;	// projectProgram_t and project file

	QMap<processKey_t, QProcess *>	processes;

	void					Finished( const processKey_t &key, const QString &logFile, bool ok );
};

#endif /* !__PROJECTRUNNER_H__ */
