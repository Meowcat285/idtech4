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
#include <QtCore/QScopedPointer>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>

#include "tools/launcher/ProjectRunner.h"

/*
================
ProgramFile
================
*/
static QString ProgramFile( projectProgram_t program ) {
	const QString name = ( program == PROGRAM_EDITOR ) ? "editor" : "meowTech4";
#if defined( Q_OS_WIN )
	return name + ".exe";
#elif defined( Q_OS_MACOS )
	return name + ".app/Contents/MacOS/" + name;
#else
	return name;
#endif
}

/*
================
LauncherSettings

The editor uses the launcher's settings too
================
*/
static QSettings *LauncherSettings() {
	return new QSettings( QSettings::defaultFormat(), QSettings::UserScope, SETTINGS_ORGANIZATION, "launcher" );
}

/*
================
idProjectRunner::ImportOldSettings
================
*/
void idProjectRunner::ImportOldSettings() {
	for ( const char *program : { "launcher", "editor" } ) {
		QSettings	settings( SETTINGS_ORGANIZATION, program );
		QSettings	old( "idtech4", program );

		// on macOS they would contain the settings of the whole system too
		settings.setFallbacksEnabled( false );
		old.setFallbacksEnabled( false );
		if ( !settings.allKeys().isEmpty() ) {
			continue;
		}
		for ( const QString &key : old.allKeys() ) {
			// a build from before the engine was renamed can still be there, but doesn't fit this version
			if ( key != "engine" || QFileInfo( old.value( key ).toString() ).completeBaseName() != "dhewm3" ) {
				settings.setValue( key, old.value( key ) );
			}
		}
	}
}

/*
================
idProjectRunner::FindProgram
================
*/
QString idProjectRunner::FindProgram( projectProgram_t program ) {
	QStringList folders = { "." };

	QDir dir( QCoreApplication::applicationDirPath() );
#ifdef Q_OS_MACOS
	// out of launcher.app/Contents/MacOS
	dir.cd( "../../.." );
#endif
	if ( program == PROGRAM_GAME ) {
		const QScopedPointer<QSettings> settings( LauncherSettings() );
		const QString chosen = settings->value( "engine" ).toString();
		if ( !chosen.isEmpty() ) {
			return QFileInfo( chosen ).isFile() ? chosen : QString();
		}
		// a program for the editor build is in build/editor-release, and the game next to it in build/release
		QString sibling = dir.dirName();
		sibling.remove( "editor-" );
		folders += { "../" + sibling, "../release", "../debug" };
	}

	for ( const QString &folder : folders ) {
		const QFileInfo file( dir.filePath( folder + "/" + ProgramFile( program ) ) );
		if ( file.isFile() ) {
			return QDir::cleanPath( file.absoluteFilePath() );
		}
	}
	return QString();
}

/*
================
idProjectRunner::FindGameLibrary
================
*/
QString idProjectRunner::FindGameLibrary() {
#if defined( Q_OS_WIN )
	const QString name = "game.dll";
#elif defined( Q_OS_MACOS )
	const QString name = "game.dylib";
#else
	const QString name = "game.so";
#endif
	const QString game = FindProgram( PROGRAM_GAME );
	if ( game.isEmpty() ) {
		return QString();
	}
	QStringList folders = { "." };
#ifdef Q_OS_MACOS
	// next to the app or in it
	folders += { "../../..", "../Frameworks" };
#endif
	const QDir dir = QFileInfo( game ).dir();
	for ( const QString &folder : folders ) {
		if ( dir.exists( folder + "/" + name ) ) {
			return QDir::cleanPath( dir.absoluteFilePath( folder ) );
		}
	}
	return QString();
}

/*
================
idProjectRunner::SetGame
================
*/
void idProjectRunner::SetGame( const QString &path ) {
	const QScopedPointer<QSettings> settings( LauncherSettings() );
	QString program = path;

	// on macOS the file dialog returns the app
	if ( program.endsWith( ".app" ) ) {
		program += "/Contents/MacOS/" + QFileInfo( program ).completeBaseName();
	}
	if ( program.isEmpty() ) {
		settings->remove( "engine" );
	} else {
		settings->setValue( "engine", program );
	}
}

/*
================
idProjectRunner::Run
================
*/
bool idProjectRunner::Run( projectProgram_t programType, const QString &projectFile, const QStringList &arguments, QString &error ) {
	const processKey_t	key( programType, projectFile );
	const QString		program = FindProgram( programType );
	if ( program.isEmpty() ) {
		error = ( programType == PROGRAM_EDITOR ) ? "Couldn't find the editor. Build it with ./build.py launcher, or \"build launcher\" on Windows."
				: "Couldn't find the engine. Build it, or choose the program in the launcher's Settings menu.";
		return false;
	}
	if ( processes.contains( key ) ) {
		error = "The project is already open.";
		return false;
	}

	// The output goes to a file instead of a pipe, because a pipe would break when the launcher is closed
	const QString logs = QStandardPaths::writableLocation( QStandardPaths::AppLocalDataLocation ) + "/logs";
	const QByteArray id = QCryptographicHash::hash( projectFile.toUtf8(), QCryptographicHash::Md5 ).toHex();
	const QString logFile = logs + "/" + id + ( programType == PROGRAM_EDITOR ? "-editor.log" : ".log" );
	QDir().mkpath( logs );

	// Has no parent and isn't deleted while it runs, because that would end the program
	QProcess *process = new QProcess;
	process->setProcessChannelMode( QProcess::MergedChannels );
	process->setStandardInputFile( QProcess::nullDevice() );
	process->setStandardOutputFile( logFile );
	process->setWorkingDirectory( QFileInfo( projectFile ).path() );
	process->start( program, ( programType == PROGRAM_EDITOR ? QStringList( projectFile ) : QStringList( { "+set", "fs_project", projectFile } ) ) + arguments );
	if ( !process->waitForStarted() ) {
		error = QString( "Couldn't start %1: %2" ).arg( QDir::toNativeSeparators( program ), process->errorString() );
		delete process;
		return false;
	}

	processes.insert( key, process );
	QObject::connect( process, &QProcess::finished, process, [this, key, logFile]( int exitCode, QProcess::ExitStatus status ) {
		// the editor shows its errors itself, unless it crashes
		Finished( key, logFile, status == QProcess::NormalExit && ( exitCode == 0 || key.first == PROGRAM_EDITOR ) );
	} );
	return true;
}

/*
================
idProjectRunner::Finished
================
*/
void idProjectRunner::Finished( const processKey_t &key, const QString &logFile, bool ok ) {
	QString error;

	processes.take( key )->deleteLater();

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
			error = QString( "The program stopped unexpectedly. Its output is in %1" ).arg( QDir::toNativeSeparators( logFile ) );
		}
	}
	if ( onFinished ) {
		onFinished( key.second, error );
	}
}
