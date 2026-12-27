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

#ifndef __EXPORT_H__
#define __EXPORT_H__

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <atomic>

/*
===============================================================================

	Makes a folder with a finished game, that runs on computers without the
	engine or the project. It's for the system that the launcher runs on.

	Windows and Linux:				macOS:

	My Game/						My Game/
		My Game.exe						My Game.app/Contents/
		game.dll							MacOS/My Game
		MyGame.idproject					Frameworks/game.dylib
		content/							Resources/	project file, content/, base/
		base/							README.txt, COPYING.txt, licenses/
		README.txt, COPYING.txt, licenses/

===============================================================================
*/

typedef enum {
	EXPORT_SHIPPING,			// for players
	EXPORT_TEST					// with nothing hidden, and debug information if there is any
} exportType_t;

typedef struct exportJob_s {
	QString								target;			// the folder to make
	QString								program;		// the game, relative to target. The app on macOS
	exportType_t						type;
	QList<QPair<QString, QString>>		files;			// from, to. The second one is relative to target
	QList<QPair<QString, QByteArray>>	texts;			// path relative to target, contents
	QString								content;		// of the project
	QString								contentTarget;	// relative to target
	QString								compiler;		// builds the levels, empty if there is none
	QStringList							levels;			// names in maps/, without extension
	QStringList							binaries;		// programs and libraries, relative to target
	QString								bundleName;		// only used on macOS
	QString								bundleIdentifier;
	QString								engineProgram;	// compiles the shaders
	QString								projectFile;
	QStringList							warnings;		// what the user should know, but doesn't stop the export
} exportJob_t;

							// the folder that an export goes to
QString						ExportFolder( const QString &projectName, const QString &location, exportType_t type );
							// true if there is nothing but an older export of the same project
bool						IsOldExport( const QString &folder );
							// Finds out what has to be done, without writing anything. Returns false and the reason if it's not possible
bool						PrepareExport( const QString &projectFile, const QString &engineProgram, const QString &location, exportType_t type, exportJob_t &job, QString &error );
							// Builds the levels and does it, can run in another thread. An older export is replaced when the new one is complete.
							// If it's canceled it returns false without an error. It can add warnings
bool						RunExport( exportJob_t &job, std::atomic<int> &filesDone, std::atomic<bool> &cancel, QString &error );

#endif /* !__EXPORT_H__ */
