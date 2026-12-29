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
#include <QtCore/QDirIterator>
#include <QtCore/QEventLoop>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QPushButton>

#include <cstdio>

#include "tools/launcher/ExportDialog.h"
#include "tools/launcher/LauncherWindow.h"
#include "tools/launcher/NewProjectDialog.h"
#include "tools/launcher/ProjectFile.h"
#include "tools/style/EditorStyle.h"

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
	Check( "the new project has content", QFileInfo::exists( location + "/Space Game/content/maps/start.cm" ) && QFileInfo::exists( location + "/Space Game/content/maps/start/main.prefab" ) );
	Check( "nothing else is left in the location", QDir( location ).entryList( QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot ).size() == 1 );
	Check( "an existing folder isn't overwritten", CreateProject( templates[ 0 ], "Space Game", location, error ).isEmpty() && !error.isEmpty() );

	Check( "a name with quotes isn't used", !RenameProject( file, "The \"Game\"", error ) && !error.isEmpty() && LoadProjectInfo( file ).name == "Space Game" );
	WriteFile( file, "project 1 {\n\t// my comment\n\t\"name\"\t\"Space Game\"\n\t\"startMap\"\t\"start\"\n}\n" );
	const bool renamed = RenameProject( file, "Star Game: Zero", error );
	projectInfo_t newInfo = LoadProjectInfo( file );
	QFile renamedFile( file );
	Check( "rename a game, but not its save folder", renamed && newInfo.name == "Star Game: Zero" && newInfo.folder == "space_game" && newInfo.startMap == "start" );
	Check( "a comment in the project file stays", renamedFile.open( QIODevice::ReadOnly ) && renamedFile.readAll().contains( "\t// my comment\n" ) );
	renamedFile.close();
	WriteFile( file, "project 1 { \"startMap\" \"start\" \"name\" \"Space Game\" }" );
	newInfo = RenameProject( file, "Other", error ) ? LoadProjectInfo( file ) : projectInfo_t();
	Check( "rename a game in a project file on one line", newInfo.name == "Other" && newInfo.folder == "space_game" && newInfo.startMap == "start" );
	Check( "rename it back", RenameProject( file, "Space Game", error ) && LoadProjectInfo( file ).name == "Space Game" );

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
	Check( "a missing project can't be opened", !window.openButton->isEnabled() && !window.playButton->isEnabled() );
	window.RemoveProject();
	Check( "remove a project from the list", window.projects.rowCount() == 1 );
}

/*
================
StartsWithProject

Runs an exported game until it says in its log which project it loaded and that noclip is hidden, if it should be.
That happens before it needs Vulkan, which build machines may not have
================
*/
static bool StartsWithProject( const exportJob_t &job, const QString &name, bool hidden ) {
	QString program = job.target + "/" + job.program;
	QString log;
	QProcess game;

#if defined( Q_OS_WIN )
	log = QStandardPaths::writableLocation( QStandardPaths::DocumentsLocation ) + "/My Games/space_game/log.txt";
#elif defined( Q_OS_MACOS )
	program += "/Contents/MacOS/" + QFileInfo( program ).completeBaseName();
#endif
	if ( log.isEmpty() ) {
		log = QFileInfo( job.target ).path() + "/game.log";
		game.setProcessChannelMode( QProcess::MergedChannels );
		game.setStandardOutputFile( log );
	}
	QFile::remove( log );
	game.setStandardInputFile( QProcess::nullDevice() );
	game.start( program, { "+noclip", "+quit" } );
	game.waitForStarted();

	bool	found = false;
	QString	text;
	for ( int i = 0; i < 300 && !found; i++ ) {
		const bool ended = game.state() == QProcess::NotRunning;
		QFile file( log );
		if ( file.open( QIODevice::ReadOnly ) ) {
			text = QString::fromUtf8( file.readAll() );
			// only the end of the path, because the system can have another name for the temporary folder
			const int start = text.indexOf( QString( "Project '%1' from " ).arg( name ) );
			found = start >= 0 && text.mid( start ).section( '\n', 0, 0 ).contains( "/exports/" + QFileInfo( job.target ).fileName() + "/" );
			// this line comes right before the first one of the declaration manager
			found = found && text.indexOf( "Initializing Decls", start ) >= 0 && text.contains( "'noclip' is hidden" ) == hidden;
			// a folder of its own for its savegames, configs and log
			found = found && text.contains( QRegularExpression( "Logging console output to .*/space_game/log\\.txt" ) );
		}
		if ( ended ) {
			break;
		}
		Wait( 100 );
	}
	game.kill();
	game.waitForFinished();
	if ( !found ) {
		printf( "%s\n%s\n", qPrintable( game.errorString() ), qPrintable( text ) );
	}
	return found;
}

/*
================
HasShaderCompiler

The game can't draw without it
================
*/
static bool HasShaderCompiler( const QString &folder ) {
	QDirIterator	it( folder, { "*slang-compiler.*" }, QDir::Files, QDirIterator::Subdirectories );
	const QDir		licenses( folder + "/licenses" );

	return it.hasNext() && licenses.exists( "slang.txt" ) && licenses.exists( "nvrhi.txt" );
}

/*
================
HasCompiledShaders
================
*/
static bool HasCompiledShaders( const exportJob_t &job ) {
	const QDir shaders( job.target + "/" + job.contentTarget + "/shadercache" );

	printf( "%s", job.warnings.isEmpty() ? "" : qPrintable( job.warnings.join( '\n' ) + "\n" ) );
	return shaders.exists( "engine.bin" ) && shaders.exists( "materials/pbr.bin" ) && shaders.exists( "materials/unlit.bin" );
}

/*
================
TestExport
================
*/
static void TestExport( const QString &location, const QDir &pictures ) {
	const QString		file = location + "/Space Game/Space Game.idproject";
	const QString		program = idProjectRunner::FindProgram( PROGRAM_GAME );
	const QString		exports = QFileInfo( location ).path() + "/exports";
	std::atomic<int>	filesDone( 0 );
	std::atomic<bool>	cancel( false );
	exportJob_t			job;
	QString				error;

	idExportDialog dialog( "Space Game", file, program, NULL );
	dialog.locationEdit->setText( exports );
	dialog.show();
	Wait( 300 );
	dialog.grab().save( pictures.filePath( "export.png" ) );

	// things that don't belong into an export
	WriteFile( location + "/Space Game/content/.hidden", "x" );
	WriteFile( location + "/Space Game/content/maps/start.level.bak", "x" );
	WriteFile( location + "/Space Game/content/maps/other.level", "level {\n\tversion\t1\n}\n" );
	QFile::remove( location + "/Space Game/content/maps/start.cm" );
	WriteFile( file, "project 1 {\n\t\"name\" \"Space Game\"\n\t\"startMap\" \"start\"\n\t\"shippingHidden\" \"god noc*\"\n}\n" );

	Check( "no export into the project", !PrepareExport( file, program, location + "/Space Game/export", EXPORT_SHIPPING, job, error ) );
	Check( "no export without an engine", !PrepareExport( file, QString(), exports, EXPORT_SHIPPING, job, error ) );

	bool ok = PrepareExport( file, program, exports, EXPORT_SHIPPING, job, error );
	Check( "all levels are found", ok && job.levels == QStringList( { "other", "start" } ) && !job.compiler.isEmpty() );
	ok = ok && RunExport( job, filesDone, cancel, error );
	printf( "%s", error.isEmpty() ? "" : qPrintable( error + "\n" ) );
	Check( "export for shipping", ok && IsOldExport( job.target ) );
	Check( "the levels are built for the export", ok && QFileInfo::exists( job.target + "/" + job.contentTarget + "/maps/start.cm" ) );
	Check( "the exported game has a shader compiler", ok && HasShaderCompiler( job.target ) );
	Check( "the exported game has compiled shaders", ok && HasCompiledShaders( job ) );
	Check( "the exported game finds its project and hides a command", ok && StartsWithProject( job, "Space Game", true ) );
	bool clean = true;
	for ( const QPair<QString, QString> &entry : job.files ) {
		clean &= !entry.second.endsWith( ".hidden" ) && !entry.second.endsWith( ".bak" );
	}
	Check( "only files of the game are exported", clean && !QFileInfo::exists( job.target + "/content/project.cfg" ) );
	Check( "export again", ok && PrepareExport( file, program, exports, EXPORT_SHIPPING, job, error ) && RunExport( job, filesDone, cancel, error ) );

	ok = PrepareExport( file, program, exports, EXPORT_TEST, job, error ) && RunExport( job, filesDone, cancel, error );
	Check( "export for testing", ok && job.target.endsWith( "(Test)" ) );
	Check( "the exported test version finds its project and has all commands", ok && StartsWithProject( job, "Space Game", false ) );

	cancel = true;
	PrepareExport( file, program, exports + "/canceled", EXPORT_SHIPPING, job, error );
	Check( "a canceled export leaves nothing", !RunExport( job, filesDone, cancel, error ) && error.isEmpty()
			&& QDir( exports + "/canceled" ).entryList( QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot ).isEmpty() );
	cancel = false;
	QDir().mkpath( exports + "/other/Space Game" );
	Check( "a folder that isn't an export isn't replaced", !PrepareExport( file, program, exports + "/other", EXPORT_SHIPPING, job, error ) );
	WriteFile( location + "/Space Game/content/maps/other.level", "x" );
	Check( "a level with an error stops the export", PrepareExport( file, program, exports, EXPORT_SHIPPING, job, error )
			&& !RunExport( job, filesDone, cancel, error ) && error.contains( "other" ) );
	QFile::remove( location + "/Space Game/content/maps/start.level" );
	Check( "the start map has to exist", !PrepareExport( file, program, exports, EXPORT_SHIPPING, job, error ) );
}

/*
================
SelfTest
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
	TestExport( location, QDir( directory ) );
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
	app.setOrganizationName( SETTINGS_ORGANIZATION );
	app.setApplicationName( "launcher" );
	app.setApplicationDisplayName( "meowTech4 Launcher" );
	idEditorStyle::Apply( app );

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
		idProjectRunner::ImportOldSettings();
		idLauncherWindow window;
		window.show();
		result = app.exec();
	}
	idProjectFile::ShutdownLib();
	return result;
}
