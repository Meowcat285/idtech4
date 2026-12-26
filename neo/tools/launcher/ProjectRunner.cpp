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

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>

#include "tools/launcher/ProjectRunner.h"

#if defined( Q_OS_WIN )
static const char *		PROGRAM_FILE	= "dhewm3.exe";
#elif defined( Q_OS_MACOS )
static const char *		PROGRAM_FILE	= "dhewm3.app/Contents/MacOS/dhewm3";
#else
static const char *		PROGRAM_FILE	= "dhewm3";
#endif

/*
================
idProjectRunner::FindProgram
================
*/
QString idProjectRunner::FindProgram() const {
	const QString chosen = QSettings().value( "engine" ).toString();
	if ( !chosen.isEmpty() ) {
		return QFileInfo( chosen ).isFile() ? chosen : QString();
	}

	QDir dir( QCoreApplication::applicationDirPath() );
#ifdef Q_OS_MACOS
	// out of launcher.app/Contents/MacOS
	dir.cd( "../../.." );
#endif
	// a program for the editor build is in build/editor-release, and the game next to it in build/release
	QString sibling = dir.dirName();
	sibling.remove( "editor-" );

	const QStringList folders = { ".", "../" + sibling, "../release", "../debug" };
	for ( const QString &folder : folders ) {
		const QFileInfo program( dir.filePath( folder + "/" + PROGRAM_FILE ) );
		if ( program.isFile() ) {
			return QDir::cleanPath( program.absoluteFilePath() );
		}
	}
	return QString();
}

/*
================
idProjectRunner::SetProgram
================
*/
void idProjectRunner::SetProgram( const QString &path ) {
	QString program = path;

	// on macOS the file dialog returns the app
	if ( program.endsWith( ".app" ) ) {
		program += "/Contents/MacOS/" + QFileInfo( program ).completeBaseName();
	}
	if ( program.isEmpty() ) {
		QSettings().remove( "engine" );
	} else {
		QSettings().setValue( "engine", program );
	}
}

/*
================
idProjectRunner::Run
================
*/
bool idProjectRunner::Run( const QString &projectFile, QString &error ) {
	const QString program = FindProgram();
	if ( program.isEmpty() ) {
		error = "Couldn't find the engine. Build it, or choose the program in the Settings menu.";
		return false;
	}
	if ( IsRunning( projectFile ) ) {
		error = "The project is already open.";
		return false;
	}

	// The output goes to a file instead of a pipe, because a pipe would break when the launcher is closed
	const QString logs = QStandardPaths::writableLocation( QStandardPaths::AppLocalDataLocation ) + "/logs";
	const QByteArray id = QCryptographicHash::hash( projectFile.toUtf8(), QCryptographicHash::Md5 ).toHex();
	const QString logFile = logs + "/" + id + ".log";
	QDir().mkpath( logs );

	// Has no parent and isn't deleted while it runs, because that would end the program
	QProcess *process = new QProcess;
	process->setProcessChannelMode( QProcess::MergedChannels );
	process->setStandardInputFile( QProcess::nullDevice() );
	process->setStandardOutputFile( logFile );
	process->setWorkingDirectory( QFileInfo( projectFile ).path() );
	process->start( program, { "+set", "fs_project", projectFile, "+set", "com_allowConsole", "1" } );
	if ( !process->waitForStarted() ) {
		error = QString( "Couldn't start %1: %2" ).arg( QDir::toNativeSeparators( program ), process->errorString() );
		delete process;
		return false;
	}

	processes.insert( projectFile, process );
	QObject::connect( process, &QProcess::finished, process, [this, projectFile, logFile]( int exitCode, QProcess::ExitStatus status ) {
		Finished( projectFile, logFile, status == QProcess::NormalExit && exitCode == 0 );
	} );
	return true;
}

/*
================
idProjectRunner::Finished
================
*/
void idProjectRunner::Finished( const QString &projectFile, const QString &logFile, bool ok ) {
	QString error;

	processes.take( projectFile )->deleteLater();

	// on Windows the engine shows its errors in a window of its own
	if ( !ok ) {
		QStringList	lines;
		QFile		log( logFile );
		if ( log.open( QIODevice::ReadOnly ) ) {
			// the end is enough, and the log of a long game can be big
			log.seek( qMax( (qint64)0, log.size() - 16384 ) );
			lines = QString::fromUtf8( log.readAll() ).split( '\n', Qt::SkipEmptyParts );
		}
		// the last of each, the first one often has the cause: "ERROR: ...", "Sys_Error: Error during initialization"
		QString cause, fatal;
		for ( const QString &line : lines ) {
			if ( line.startsWith( "ERROR: " ) ) {
				cause = line.mid( 7 ).trimmed();
			} else if ( line.startsWith( "Sys_Error: " ) ) {
				fatal = line.mid( 11 ).trimmed();
			}
		}
		if ( !fatal.isEmpty() ) {
			error = ( cause.isEmpty() || cause == fatal ) ? fatal : fatal + "\n" + cause;
		}
		if ( error.isEmpty() ) {
			error = QString( "The engine stopped unexpectedly. Its output is in %1" ).arg( QDir::toNativeSeparators( logFile ) );
		}
	}
	if ( onFinished ) {
		onFinished( projectFile, error );
	}
}
