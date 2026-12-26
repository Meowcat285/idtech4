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
#include <QtCore/QProcess>
#include <QtCore/QString>

#include <functional>

/*
===============================================================================

	Opens projects in another program. For now that's the engine itself, which
	runs the game. Once there is an editor, FindProgram and the arguments in Run
	are what has to change.

	A program keeps running when the launcher is closed.

===============================================================================
*/

class idProjectRunner {
public:
							// the program that opens projects, empty if it can't be found
	QString					FindProgram() const;
							// an empty path goes back to finding it automatically
	void					SetProgram( const QString &path );

							// returns false and the reason if the program couldn't be started
	bool					Run( const QString &projectFile, QString &error );
	bool					IsRunning( const QString &projectFile ) const { return processes.contains( projectFile ); }

							// called when a program has ended, the error is empty if it ended normally
	std::function<void( const QString &projectFile, const QString &error )>	onFinished;

private:
	QMap<QString, QProcess *>	processes;

	void					Finished( const QString &projectFile, const QString &logFile, bool ok );
};

#endif /* !__PROJECTRUNNER_H__ */
