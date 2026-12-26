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
#include <QtCore/QEventLoop>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QPushButton>

#include <cstdio>

#include "tools/launcher/LauncherWindow.h"
#include "tools/launcher/NewProjectDialog.h"
#include "tools/launcher/ProjectFile.h"

/*
===============================================================================

	Self test, so that build machines can check the launcher

===============================================================================
*/

static bool testPassed = true;

/*
================
Check
================
*/
static void Check( const char *what, bool ok ) {
	printf( "selftest: %s: %s\n", ok ? "PASS" : "FAIL", what );
	testPassed &= ok;
}

/*
================
Wait
================
*/
static void Wait( int msec ) {
	QEventLoop loop;
	QTimer::singleShot( msec, &loop, &QEventLoop::quit );
	loop.exec();
}

/*
================
WriteFile
================
*/
static void WriteFile( const QString &path, const QByteArray &text ) {
	QFile file( path );
	if ( !file.open( QIODevice::WriteOnly ) || file.write( text ) != text.size() ) {
		Check( "write a test file", false );
	}
}

/*
================
TestProjects
================
*/
static void TestProjects( const QString &location ) {
	QString error;

	Check( "folder name without forbidden characters", ProjectFolderName( " My: Game/2?. " ) == "My Game 2" );
	Check( "folder name that is a device on Windows", ProjectFolderName( "Con" ) == "_Con" );
	Check( "folder name can't leave the location", ProjectFolderName( ".." ).isEmpty() );

	const QList<projectInfo_t> templates = FindTemplates();
	Check( "templates are found", !templates.isEmpty() );
	if ( templates.isEmpty() ) {
		return;
	}

	const QString file = CreateProject( templates[ 0 ], "Space Game", location, error );
	const projectInfo_t info = LoadProjectInfo( file );
	Check( "create a project", error.isEmpty() && file == QDir( location ).filePath( "Space Game/Space Game.idproject" ) );
	Check( "the new project has its name and nothing from the template", info.error.isEmpty() && info.name == "Space Game" && info.description.isEmpty() );
	Check( "the new project has content", QFileInfo::exists( location + "/Space Game/content/maps/start.proc" ) );
	Check( "nothing else is left in the location", QDir( location ).entryList( QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot ).size() == 1 );
	Check( "an existing folder isn't overwritten", CreateProject( templates[ 0 ], "Space Game", location, error ).isEmpty() && !error.isEmpty() );

	// no Latin letters, so the engine can't make a save folder from the name
	idProjectFile project;
	const QString japanese = QString::fromUtf8( "\xe6\x97\xa5\xe6\x9c\xac" );
	if ( CheckNewProject( japanese, location ).isEmpty() ) {
		const projectInfo_t other = LoadProjectInfo( CreateProject( templates[ 0 ], japanese, location, error ) );
		Check( "a name without Latin letters", other.error.isEmpty() && other.name == japanese );
	}

	QDir( location ).mkdir( "broken" );
	WriteFile( location + "/broken/broken.idproject", "project 1 {\n" );
	Check( "a broken project has an error", !LoadProjectInfo( location + "/broken" ).error.isEmpty() );
	Check( "a missing project has an error", !LoadProjectInfo( location + "/missing/missing.idproject" ).error.isEmpty() );
}

/*
================
TestWindow
================
*/
static void TestWindow( const QString &location, const QDir &pictures ) {
	QString file;

	{
		idLauncherWindow window;
		window.show();
		Wait( 300 );
		window.grab().save( pictures.filePath( "empty.png" ) );

		idNewProjectDialog dialog( FindTemplates(), &window );
		dialog.locationEdit->setText( location );
		Check( "a project needs a name", !dialog.createButton->isEnabled() );
		dialog.nameEdit->setText( "Window Game" );
		dialog.show();
		Wait( 300 );
		dialog.grab().save( pictures.filePath( "new.png" ) );
		// Enter in the name field has to create the project, not cancel
		QKeyEvent enter( QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier );
		QCoreApplication::sendEvent( dialog.nameEdit, &enter );
		file = dialog.GetProjectFile();
		Check( "the dialog creates a project", dialog.result() == QDialog::Accepted && !file.isEmpty() );

		Check( "add a project by its folder", window.AddProjectFile( location + "/Space Game" ) );
		Check( "add the new project", window.AddProjectFile( file ) );
		window.AddProjectFile( file );
		Check( "a project is only listed once", window.projects.rowCount() == 2 );

		window.search->setText( "space" );
		Check( "search", window.list->model()->rowCount() == 1 && window.list->currentIndex().data() == "Space Game" );
		window.search->clear();
	}

	idLauncherWindow window;
	Check( "the list is kept", window.projects.rowCount() == 2 );
	window.projects.SetOpened( QDir( location ).filePath( "Space Game/Space Game.idproject" ) );
	Check( "the last opened project is first", window.projects.Get( 0 ).name == "Space Game" );

	QFile::rename( file, file + ".moved" );
	window.projects.Refresh();
	Check( "a missing project keeps its name", !window.projects.Get( 1 ).error.isEmpty() && window.projects.Get( 1 ).name == "Window Game" );
	window.show();
	Wait( 300 );
	window.grab().save( pictures.filePath( "list.png" ) );
	Check( "a missing project can't be opened", !window.openButton->isEnabled() );
	window.RemoveProject();
	Check( "remove a project from the list", window.projects.rowCount() == 1 );
}

/*
================
SelfTest

Doesn't start the engine, because build machines may not have usable OpenGL
================
*/
static bool SelfTest( const QString &directory ) {
	const QTemporaryDir	temp;
	const QString		location = QDir( temp.path() ).canonicalPath() + "/projects";

	// away from the real settings
	QSettings::setDefaultFormat( QSettings::IniFormat );
	QSettings::setPath( QSettings::IniFormat, QSettings::UserScope, temp.path() );
	QDir().mkpath( directory );

	TestProjects( location );
	TestWindow( location, QDir( directory ) );
	return testPassed;
}

/*
================
main
================
*/
int main( int argc, char **argv ) {
	// show the results of the self test right away, also when they go to a build log
	setvbuf( stdout, NULL, _IONBF, 0 );

	QApplication app( argc, argv );
	app.setOrganizationName( "idtech4" );
	app.setApplicationName( "launcher" );
	app.setApplicationDisplayName( "Project Launcher" );

	QCommandLineParser parser;
	QCommandLineOption selfTestOption( "selftest", "Check the launcher, save pictures to <directory> and quit.", "directory" );
	parser.addHelpOption();
	parser.addOption( selfTestOption );
	parser.process( app );

	idProjectFile::InitLib();
	int result;
	if ( parser.isSet( selfTestOption ) ) {
		result = SelfTest( parser.value( selfTestOption ) ) ? 0 : 1;
	} else {
		idLauncherWindow window;
		window.show();
		result = app.exec();
	}
	idProjectFile::ShutdownLib();
	return result;
}
