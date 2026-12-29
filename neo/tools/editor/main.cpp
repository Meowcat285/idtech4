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

#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMessageBox>

#include <clocale>
#include <cstdio>
#include <cstring>

#include "tools/editor/EditorEngine.h"
#include "tools/editor/EditorTest.h"
#include "tools/editor/EditorWindow.h"
#include "tools/editor/EngineWindow.h"
#include "tools/launcher/ProjectRunner.h"
#include "tools/style/EditorStyle.h"

// Only the engine's own base/ has this. Builds of the editor from before it opened projects left a
// base/ with a few test files beside the program, which isn't enough to run anything
static const char *ENGINE_FILE = "base/script/Constants.as";

/*
================
FindEngineFolder

The folder with base/ in it: next to the program, in the macOS app, or above the build folder
================
*/
static QString FindEngineFolder() {
	QDir dir( QCoreApplication::applicationDirPath() );

	if ( dir.exists( QString( "../Resources/" ) + ENGINE_FILE ) ) {
		return QDir::cleanPath( dir.absoluteFilePath( "../Resources" ) );
	}
	do {
		if ( dir.exists( ENGINE_FILE ) ) {
			return dir.absolutePath();
		}
	} while ( dir.cdUp() );
	return QString();
}

/*
================
FindProjectFile

Finds the file if it's the folder of a project. Returns an empty text if it isn't one
================
*/
static QString FindProjectFile( const QString &path ) {
	const QFileInfo info( path );

	if ( info.isDir() ) {
		const QStringList files = QDir( path ).entryList( { "*.idproject" }, QDir::Files, QDir::Name );
		return files.isEmpty() ? QString() : QDir( info.canonicalFilePath() ).filePath( files.first() );
	}
	return info.isFile() && info.suffix() == "idproject" ? info.canonicalFilePath() : QString();
}

/*
================
main
================
*/
int main( int argc, char **argv ) {
	// show the engine's output right away, also when it goes to a file or a build log
	setvbuf( stdout, NULL, _IONBF, 0 );

	for ( int i = 1; i < argc; i++ ) {
		if ( !strcmp( argv[ i ], "--viewport" ) ) {
			// it needs a surface format before there is an application
			return ViewportTest( argc, argv );
		}
	}

	idEngineWindow::PrepareApplication();
	QApplication app( argc, argv );
	app.setOrganizationName( SETTINGS_ORGANIZATION );
	app.setApplicationName( "editor" );
	app.setApplicationDisplayName( "meowTech4 Editor" );
	idEditorStyle::Apply( app );

	// Qt sets the user's locale on Unix, but the engine's parsers need a point in decimal numbers
	setlocale( LC_NUMERIC, "C" );

	QCommandLineParser parser;
	QCommandLineOption selfTestOption( "selftest", "Check the editor with a copy of samples/relay, save pictures to <directory> and quit.", "directory" );
	QCommandLineOption viewportOption( "viewport", "Show the test of the engine's rendered view instead." );
	parser.addHelpOption();
	parser.addOption( selfTestOption );
	parser.addOption( viewportOption );
	parser.addPositionalArgument( "project", "The project file, or its folder.", "[project]" );
	parser.process( app );

	const bool			selfTest = parser.isSet( selfTestOption );
	const QString		engine = FindEngineFolder();
	const QString		gameLibrary = idProjectRunner::FindGameLibrary();
	const QTemporaryDir	temp;
	QString				project;

	const auto fail = [selfTest]( const QString &error ) {
		fprintf( stderr, "%s\n", qPrintable( error ) );
		if ( !selfTest ) {
			QMessageBox::critical( NULL, "Editor", error );
		}
		return 1;
	};
	if ( engine.isEmpty() ) {
		return fail( "Couldn't find the engine's base folder." );
	}
	if ( gameLibrary.isEmpty() ) {
		return fail( "Couldn't find the game library. Build it with ./build.py, or \"build\" on Windows." );
	}

	if ( selfTest ) {
		// away from the real settings
		QSettings::setDefaultFormat( QSettings::IniFormat );
		QSettings::setPath( QSettings::IniFormat, QSettings::UserScope, temp.path() );
		project = CreateTestProject( engine, QDir( temp.path() ).canonicalPath() + "/project" );
	} else {
		idProjectRunner::ImportOldSettings();
	}
	if ( selfTest ) {
		// has one already
	} else if ( !parser.positionalArguments().isEmpty() ) {
		project = parser.positionalArguments().first();
	} else {
		project = QFileDialog::getOpenFileName( NULL, "Open Project", engine, "Projects (*.idproject)" );
		if ( project.isEmpty() ) {
			return 0;
		}
	}
	const QString file = FindProjectFile( project );
	if ( file.isEmpty() ) {
		return fail( QString( "%1 isn't a project. It has to be a folder with an .idproject file in it, or that file." ).arg( QDir::toNativeSeparators( project ) ) );
	}

	const QString		save = selfTest ? temp.path() + "/save" : QStandardPaths::writableLocation( QStandardPaths::AppDataLocation );
	const QByteArray	paths[] = { file.toUtf8(), engine.toUtf8(), gameLibrary.toUtf8(), save.toUtf8() };
	const editorPaths_t	enginePaths = { paths[ 0 ], paths[ 1 ], paths[ 2 ], paths[ 3 ] };
	idConsoleLog		log;
	int					result = 0;

	if ( !editorEngine->Init( &log, enginePaths ) ) {
		return fail( QString( "The project can't be opened.\n\n%1" ).arg( QString::fromUtf8( editorEngine->GetError() ) ) );
	}
	{
		idEditorWindow window( file, QFileInfo( file ).path() + "/content", engine + "/base", log );
		window.show();
		if ( selfTest ) {
			result = TestEditor( window, QFileInfo( file ).path() + "/content", QDir( parser.value( selfTestOption ) ) ) ? 0 : 1;
		} else {
			result = app.exec();
		}
	}
	editorEngine->Shutdown();
	return result;
}
