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

#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>

#include "tools/launcher/Export.h"
#include "tools/launcher/ProjectFile.h"
#include "tools/launcher/Projects.h"

#if defined( Q_OS_WIN )
static const char *		PROGRAM_SUFFIX		= ".exe";
static const char *		LIBRARY_SUFFIX		= ".dll";
#elif defined( Q_OS_MACOS )
static const char *		PROGRAM_SUFFIX		= ".app";
static const char *		LIBRARY_SUFFIX		= ".dylib";
#else
static const char *		PROGRAM_SUFFIX		= "";
static const char *		LIBRARY_SUFFIX		= ".so";
#endif

#if defined( Q_OS_WIN )
static const char *		COMPILER_FILE		= "mapcompiler.exe";
#else
static const char *		COMPILER_FILE		= "mapcompiler";
#endif
static const char *		README_FILE			= "README.txt";
static const char *		LICENSE_FILE		= "COPYING.txt";

/*
================
RunTool

Returns false if the tool isn't there or fails
================
*/
static bool RunTool( const QString &program, const QStringList &arguments, QString &output ) {
	QProcess process;

	process.setProcessChannelMode( QProcess::MergedChannels );
	process.start( program, arguments, QIODevice::ReadOnly );
	if ( !process.waitForStarted() || !process.waitForFinished( 120000 ) ) {
		output = process.errorString();
		return false;
	}
	output = QString::fromUtf8( process.readAll() ).trimmed();
	return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

/*
================
ExportFolder
================
*/
QString ExportFolder( const QString &projectName, const QString &location, exportType_t type ) {
	return QDir( location ).filePath( ProjectFolderName( projectName ) + ( type == EXPORT_TEST ? " (Test)" : "" ) );
}

/*
================
IsOldExport
================
*/
bool IsOldExport( const QString &folder ) {
	const QDir dir( folder );

	if ( !dir.exists( README_FILE ) || !dir.exists( LICENSE_FILE ) || !dir.exists( "licenses" ) ) {
		return false;
	}
#ifdef Q_OS_MACOS
	const QStringList apps = dir.entryList( { "*.app" }, QDir::Dirs );
	return apps.size() == 1 && dir.exists( apps[ 0 ] + "/Contents/Resources/base/default.cfg" );
#else
	return dir.exists( "base/default.cfg" ) && dir.exists( "content" );
#endif
}

/*
================
AddFolder

Adds everything except files that only matter to tools and to the system
================
*/
static void AddFolder( exportJob_t &job, const QString &from, const QString &to ) {
	const QDir		source( from );
	QDirIterator	it( from, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories );

	while ( it.hasNext() ) {
		const QString path = it.next();
		const QString name = source.relativeFilePath( path );

		if ( name.startsWith( '.' ) || name.contains( "/." ) || name.endsWith( '~' ) || name.endsWith( ".bak", Qt::CaseInsensitive )
				|| it.fileName().compare( "Thumbs.db", Qt::CaseInsensitive ) == 0 || it.fileName().compare( "desktop.ini", Qt::CaseInsensitive ) == 0 ) {
			continue;
		}
		job.files.append( { path, to + "/" + name } );
	}
}

/*
================
FindLevels
================
*/
static bool FindLevels( exportJob_t &job, const QString &startMap, QString &error ) {
	const QDir		maps( job.content + "/maps" );
	QDirIterator	it( maps.path(), { "*.level" }, QDir::Files, QDirIterator::Subdirectories );

	if ( !startMap.isEmpty() && !maps.exists( startMap + ".level" ) ) {
		error = QString( "The start map %1 doesn't exist." ).arg( startMap );
		return false;
	}
	while ( it.hasNext() ) {
		QString name = maps.relativeFilePath( it.next() );
		name.chop( 6 );
		job.levels.append( name );
	}
	job.levels.sort();
	if ( !job.levels.isEmpty() && job.compiler.isEmpty() ) {
		job.warnings.append( "Couldn't find mapcompiler next to the engine, so the levels weren't built. They work, but take longer to load if they changed after they were built the last time." );
	}
	return true;
}

/*
================
BuildLevels

Players shouldn't have to wait for something that can be done before. Only does what isn't up to date
================
*/
static bool BuildLevels( const exportJob_t &job, const std::atomic<bool> &cancel, QString &error ) {
	QProcess process;

	if ( job.levels.isEmpty() || job.compiler.isEmpty() ) {
		return true;
	}
	process.setProcessChannelMode( QProcess::MergedChannels );
	process.start( job.compiler, QStringList( QFileInfo( job.content ).path() ) + job.levels, QIODevice::ReadOnly );
	if ( !process.waitForStarted() ) {
		error = QString( "Couldn't start %1: %2" ).arg( QDir::toNativeSeparators( job.compiler ), process.errorString() );
		return false;
	}
	while ( !process.waitForFinished( 100 ) && process.state() != QProcess::NotRunning ) {
		if ( cancel ) {
			process.kill();
			process.waitForFinished();
			return false;
		}
	}
	if ( process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 ) {
		const QStringList	lines = QString::fromUtf8( process.readAll() ).split( '\n' ).filter( QRegularExpression( "^(WARNING|ERROR): " ) );
		error = "Couldn't build the levels.\n\n" + lines.mid( qMax( 0, lines.size() - 10 ) ).join( '\n' ).trimmed();
		return false;
	}
	return true;
}

/*
================
FindEngineSource

Describes where the source of the engine is, which has to be offered with every copy of it
================
*/
static QString FindEngineSource( const QString &enginePath, QStringList &warnings ) {
	const QString	url = ENGINE_SOURCE_URL;
	QString			commit, changes, branches;

	if ( !RunTool( "git", { "-C", enginePath, "rev-parse", "HEAD" }, commit ) ) {
		if ( QFileInfo::exists( enginePath + "/.git" ) ) {
			warnings.append( "Couldn't ask Git which commit the engine was built from, so README.txt in the export doesn't say it." );
		}
		return url;
	}
	if ( RunTool( "git", { "-C", enginePath, "status", "--porcelain", "--untracked-files=no", "--", "neo", "base" }, changes ) && !changes.isEmpty() ) {
		warnings.append( "The engine has changes that aren't committed. If you give the game to others, the GPL requires you to offer them exactly the source it was built from." );
	} else if ( RunTool( "git", { "-C", enginePath, "branch", "--remotes", "--contains", commit }, branches ) && branches.isEmpty() ) {
		warnings.append( "The commit of the engine isn't pushed yet. If you give the game to others, the GPL requires you to offer them exactly the source it was built from." );
	}
	return url + "/tree/" + commit;
}

#ifdef Q_OS_MACOS
/*
================
FindOtherLibraries

Returns the libraries that a library needs and that aren't a part of macOS
================
*/
static QStringList FindOtherLibraries( const QString &library ) {
	QString		output;
	QStringList	others;

	if ( !RunTool( "/usr/bin/otool", { "-L", library }, output ) ) {
		return others;
	}
	for ( const QString &line : output.split( '\n' ) ) {
		// "\t/usr/lib/libz.1.dylib (compatibility version 1.0.0, current version 1.2.12)"
		const QString path = line.section( " (", 0, 0 ).trimmed();
		if ( line.startsWith( '\t' ) && !path.startsWith( "/usr/lib/" ) && !path.startsWith( "/System/" )
				&& QFileInfo( path ).fileName() != QFileInfo( library ).fileName() ) {
			others.append( path );
		}
	}
	return others;
}
#endif

/*
================
AddRendererLibraries

The game compiles shaders that players change, so it needs the compiler. On macOS, that and the Vulkan
driver are already in the app.
libraries is the folder where the engine has them
================
*/
static void AddRendererLibraries( exportJob_t &job, const QDir &libraries, const QString &target ) {
	const QString missing = "The engine was built without %1, so the game can't draw anything.";

#ifdef Q_OS_MACOS
	const QString	driver = "libvulkan_kosmickrisp.dylib";

	if ( !libraries.exists( "libslang-compiler.dylib" ) ) {
		job.warnings.append( missing.arg( "the Slang compiler" ) );
	} else if ( !libraries.exists( driver ) ) {
		job.warnings.append( missing.arg( "a Vulkan driver" ) );
	} else {
		const QStringList others = FindOtherLibraries( libraries.filePath( driver ) );
		if ( !others.isEmpty() ) {
			job.warnings.append( QString( "The Vulkan driver in the app only works on this computer, because it needs %1. "
				"To give the game to others, install the Vulkan SDK from https://vulkan.lunarg.com and build the engine again." ).arg( others.join( ", " ) ) );
		}
	}
	// the signature of the app needs signed libraries
	for ( const QString &library : libraries.entryList( { "*.dylib" }, QDir::Files ) ) {
		job.binaries.append( target + library );
	}
#else
#ifdef Q_OS_WIN
	const QStringList names = { "slang-compiler.dll", "slang-glslang.dll", "dxcompiler.dll", "dxil.dll" };
#else
	const QStringList names = { "libslang-compiler.so", "libslang-glslang-*.so" };
#endif

	if ( !libraries.exists( names[ 0 ] ) ) {
		job.warnings.append( missing.arg( "the Slang compiler" ) );
	}
	for ( const QString &library : libraries.entryList( names, QDir::Files ) ) {
		job.files.append( { libraries.filePath( library ), target + library } );
	}
#endif
}

/*
================
AddLicenses
================
*/
static void AddLicenses( exportJob_t &job, const QString &enginePath, const QString &programPath ) {
	job.files.append( { enginePath + "/COPYING.txt", LICENSE_FILE } );

	// the additional terms and the licenses of the code that is a part of the engine
	QFile readme( enginePath + ( QFileInfo::exists( enginePath + "/README.md" ) ? "/README.md" : "/README.txt" ) );
	if ( readme.open( QIODevice::ReadOnly ) ) {
		const QByteArray	text = readme.readAll();
		const int			start = text.indexOf( "\n# LICENSE" ) >= 0 ? text.indexOf( "\n# LICENSE" ) : text.indexOf( "\n# License" );
		job.texts.append( { "licenses/engine.txt", text.mid( start + 1 ) } );
	}

	// the engine as a download has them in a folder, in a build they are where CMake put the source of the libraries
	AddFolder( job, enginePath + "/licenses", "licenses" );
	for ( const char *library : { "sdl3", "openal", "gamenetworkingsockets", "protobuf", "sodium", "jolt", "recast", "nvrhi", "slang", "dxc" } ) {
		QByteArray text;
		// the filters ignore case, because one library calls it License.txt
		const QDir folder( QString( "%1/_deps/%2-src" ).arg( programPath, library ) );
		for ( const QString &name : folder.entryList( { "LICENSE", "LICENSE.txt", "LICENSE-LLVM.txt", "LICENCE-MIT.txt", "LICENSE-MS.txt", "COPYING" }, QDir::Files, QDir::Name ) ) {
			QFile file( folder.filePath( name ) );
			if ( file.open( QIODevice::ReadOnly ) ) {
				text += file.readAll();
			}
		}
		if ( !text.isEmpty() ) {
			job.texts.append( { QString( "licenses/%1.txt" ).arg( library ), text } );
		}
	}
}

/*
================
MakeReadme
================
*/
static QByteArray MakeReadme( const QString &name, const QString &source, exportType_t type ) {
	QString text = name + "\n\n";

#if defined( Q_OS_WIN )
	text += "Needs the Microsoft Visual C++ Redistributable:\nhttps://aka.ms/vs/17/release/vc_redist.x64.exe\n\n";
#elif defined( Q_OS_MACOS )
	text += "If macOS blocks the game because it isn't notarized by Apple, run this in a Terminal, in this folder:\nxattr -dr com.apple.quarantine .\n\n";
#else
	text += "Needs OpenAL Soft and OpenSSL 3, on Debian and Ubuntu:\nsudo apt install libopenal1 libssl3\n\n";
#endif
	if ( type == EXPORT_TEST ) {
#if defined( Q_OS_WIN )
		const char *log = "Documents\\My Games\\dhewm3\\dhewm3log.txt";
#elif defined( Q_OS_MACOS )
		const char *log = "~/Library/Application Support/dhewm3/dhewm3log.txt";
#else
		const char *log = "~/.local/share/dhewm3/dhewm3log.txt";
#endif
		text += QString( "This is a test version. Shift + Escape opens the console.\nThe log is in %1\n\n" ).arg( log );
	}
	text += QString( "The game runs on an engine that is free software under the GNU General Public License, see COPYING.txt and\n"
						"the folder licenses. The source code of the engine:\n%1\n" ).arg( source );
	return text.toUtf8();
}

/*
================
PrepareExport
================
*/
bool PrepareExport( const QString &projectFile, const QString &engineProgram, const QString &location, exportType_t type, exportJob_t &job, QString &error ) {
	const projectInfo_t	info = LoadProjectInfo( projectFile );
	const QString		projectPath = QFileInfo( projectFile ).path();
	const QString		content = projectPath + "/content";
	const QString		enginePath = FindEnginePath();

	job = exportJob_t();
	job.type = type;
	job.engineProgram = engineProgram;
	job.projectFile = projectFile;

	if ( !info.error.isEmpty() ) {
		error = info.error;
		return false;
	}
	if ( engineProgram.isEmpty() || enginePath.isEmpty() ) {
		error = "Couldn't find the engine. Build it, or choose the program in the Settings menu.";
		return false;
	}
	if ( location.trimmed().isEmpty() || !QDir::isAbsolutePath( location ) ) {
		error = "Choose a folder for the export.";
		return false;
	}
	// it would be a part of the next export
	const QString absolute = QDir::cleanPath( location ) + "/";
	if ( absolute.startsWith( QDir::cleanPath( projectPath ) + "/", Qt::CaseInsensitive ) ) {
		error = "Choose a folder outside of the project.";
		return false;
	}
	job.target = ExportFolder( info.name, location, type );
	if ( QFileInfo::exists( job.target ) && !IsOldExport( job.target ) ) {
		error = QString( "%1 already exists, and it isn't an export." ).arg( QDir::toNativeSeparators( job.target ) );
		return false;
	}
	const QString	name = ProjectFolderName( info.name );
	QString			root;								// where the project and base/ go
	QString			libraries;							// where the game library goes
#ifdef Q_OS_MACOS
	// engineProgram is dhewm3.app/Contents/MacOS/dhewm3
	const QString app = QDir::cleanPath( QFileInfo( engineProgram ).path() + "/../.." );
	const QString programPath = QFileInfo( app ).path();
	const QString contents = name + PROGRAM_SUFFIX + "/Contents/";
	if ( !app.endsWith( PROGRAM_SUFFIX ) ) {
		error = "The engine has to be an app.";
		return false;
	}
	AddFolder( job, app, name + PROGRAM_SUFFIX );
	for ( int i = job.files.size() - 1; i >= 0; i-- ) {
		if ( job.files[ i ].second.startsWith( contents + "_CodeSignature/" ) ) {
			job.files.removeAt( i );
		} else if ( QFileInfo( job.files[ i ].first ) == QFileInfo( engineProgram ) ) {
			job.files[ i ].second = contents + "MacOS/" + name;
		}
	}
	job.program = name + PROGRAM_SUFFIX;
	job.bundleName = info.name;
	// only letters, digits, - and . are allowed
	job.bundleIdentifier = "org.idtech4.game." + QString( info.folder ).replace( '_', '-' );
	root = contents + "Resources/";
	libraries = contents + "Frameworks/";
	AddRendererLibraries( job, app + "/Contents/Frameworks", libraries );
#else
	const QString programPath = QFileInfo( engineProgram ).path();
	job.program = name + PROGRAM_SUFFIX;
	job.files.append( { engineProgram, job.program } );
	job.binaries.append( job.program );
	AddRendererLibraries( job, programPath, QString() );
#endif

	// projects with C++ code have a library of their own
	const QString library = ( info.gameLibrary.isEmpty() ? QString( "game" ) : info.gameLibrary ) + LIBRARY_SUFFIX;
	const QString libraryFile = ( info.gameLibrary.isEmpty() ? programPath : projectPath + "/binaries" ) + "/" + library;
	if ( !info.gameLibrary.isEmpty() ) {
		libraries = root + "binaries/";
	}
	if ( !QFileInfo::exists( libraryFile ) ) {
		error = QString( "The game library %1 is missing." ).arg( QDir::toNativeSeparators( libraryFile ) );
		return false;
	}
	job.files.append( { libraryFile, libraries + library } );
	job.binaries.append( libraries + library );

#ifdef Q_OS_WIN
	if ( type == EXPORT_TEST ) {
		// the names have to stay, because the programs refer to them
		for ( const QString &binary : { engineProgram, libraryFile } ) {
			const QString symbols = QFileInfo( binary ).path() + "/" + QFileInfo( binary ).completeBaseName() + ".pdb";
			if ( QFileInfo::exists( symbols ) ) {
				job.files.append( { symbols, QFileInfo( symbols ).fileName() } );
			}
		}
	}
#endif

	job.content = content;
	job.contentTarget = root + "content";
	job.compiler = programPath + "/" + COMPILER_FILE;
#ifdef Q_OS_MACOS
	if ( !QFileInfo( job.compiler ).isFile() ) {
		// next to the app
		job.compiler = QDir::cleanPath( programPath + "/../../../" + COMPILER_FILE );
	}
#endif
	if ( !QFileInfo( job.compiler ).isFile() ) {
		job.compiler.clear();
	}
	if ( !FindLevels( job, info.startMap, error ) ) {
		return false;
	}
	AddFolder( job, enginePath + "/base", root + "base" );
	AddFolder( job, content, job.contentTarget );
	if ( type == EXPORT_SHIPPING ) {
		// tells the engine to hide what the project lists in "shippingHidden"
		QByteArray text;
		if ( !MakeShippingProject( projectFile, text, error ) ) {
			return false;
		}
		job.texts.append( { root + QFileInfo( projectFile ).fileName(), text } );
	} else {
		job.files.append( { projectFile, root + QFileInfo( projectFile ).fileName() } );
	}

	AddLicenses( job, enginePath, programPath );
	job.texts.append( { README_FILE, MakeReadme( info.name, FindEngineSource( enginePath, job.warnings ), type ) } );
	return true;
}

#ifdef Q_OS_MACOS
/*
================
FinishApp

Gives the app the name of the game. That breaks the signature it was built with, and Apple silicon
only runs signed code, so it gets a new one
================
*/
static bool FinishApp( const exportJob_t &job, const QString &folder, QString &error ) {
	const QString	app = folder + "/" + job.program;
	const QString	plist = app + "/Contents/Info.plist";
	const QString	program = QFileInfo( job.program ).completeBaseName();
	QString			output;

	const QList<QStringList> changes = {
		{ "-replace", "CFBundleExecutable", "-string", program, plist },
		{ "-replace", "CFBundleName", "-string", job.bundleName, plist },
		{ "-replace", "CFBundleIdentifier", "-string", job.bundleIdentifier, plist },
	};
	for ( const QStringList &change : changes ) {
		if ( !RunTool( "/usr/bin/plutil", change, output ) ) {
			error = QString( "Couldn't change the app's Info.plist: %1" ).arg( output );
			return false;
		}
	}
	// the library first, because the signature of the app includes it
	QStringList signables = job.binaries;
	signables.append( job.program );
	for ( const QString &file : signables ) {
		if ( !RunTool( "/usr/bin/codesign", { "--force", "--sign", "-", folder + "/" + file }, output ) ) {
			error = QString( "Couldn't sign %1: %2" ).arg( file, output );
			return false;
		}
	}
	return true;
}
#endif

/*
================
CompileShaders

Lets the engine compile the shaders of the project, so that the game starts faster. Without them it does that when
it runs for the first time
================
*/
static void CompileShaders( exportJob_t &job, const QString &folder, const QString &work ) {
	QProcess			process;
	QProcessEnvironment	environment = QProcessEnvironment::systemEnvironment();

	// as a server, it needs neither a window nor a graphics card
	environment.insert( "SDL_VIDEODRIVER", "dummy" );
	process.setProcessEnvironment( environment );
	process.setStandardInputFile( QProcess::nullDevice() );
	process.setStandardOutputFile( QProcess::nullDevice() );
	process.setStandardErrorFile( QProcess::nullDevice() );
	process.start( job.engineProgram, { "+set", "fs_project", job.projectFile, "+set", "fs_savepath", folder,
					"+set", "fs_configpath", folder, "+set", "net_serverDedicated", "1", "+compileShaders", "+quit" } );
	QString result;
	if ( process.waitForStarted() && process.waitForFinished( 120000 ) ) {
		// the name of the folder in between is the project's
		QDirIterator it( folder, { "result.txt" }, QDir::Files, QDirIterator::Subdirectories );
		QFile file( it.hasNext() ? it.next() : QString() );
		if ( !file.fileName().isEmpty() && file.open( QIODevice::ReadOnly ) ) {
			result = QString::fromUtf8( file.readAll() ).trimmed();
		}
		if ( result == "ok" ) {
			const QDir shaders = QFileInfo( file.fileName() ).dir();
			QDirIterator compiled( shaders.path(), { "*.bin" }, QDir::Files, QDirIterator::Subdirectories );
			while ( compiled.hasNext() ) {
				const QString from = compiled.next();
				const QString to = work + "/" + job.contentTarget + "/shadercache/" + shaders.relativeFilePath( from );
				// the project can already have older ones
				QFile::remove( to );
				if ( !QDir().mkpath( QFileInfo( to ).path() ) || !QFile::copy( from, to ) ) {
					result = "They couldn't be copied.";
				}
			}
		}
	} else {
		result = process.errorString();
		process.kill();
		process.waitForFinished();
	}
	if ( result != "ok" ) {
		job.warnings.append( QString( "The shaders couldn't be compiled, so the game does that when it starts for the first time. %1" ).arg( result ) );
	}
}

/*
================
RunExport
================
*/
bool RunExport( exportJob_t &job, std::atomic<int> &filesDone, std::atomic<bool> &cancel, QString &error ) {
	const QString location = QFileInfo( job.target ).path();

	error.clear();
	if ( !BuildLevels( job, cancel, error ) ) {
		return false;
	}
	// with what was built for the first time
	exportJob_t maps;
	AddFolder( maps, job.content + "/maps", job.contentTarget + "/maps" );
	QList<QPair<QString, QString>> files = job.files;
	for ( const QPair<QString, QString> &entry : maps.files ) {
		if ( !files.contains( entry ) ) {
			files.append( entry );
		}
	}

	if ( !QDir().mkpath( location ) ) {
		error = QString( "Couldn't create the folder %1" ).arg( QDir::toNativeSeparators( location ) );
		return false;
	}
	// on the same drive, so that the result can be moved to its place
	QTemporaryDir temp( location + "/.export-XXXXXX" );
	if ( !temp.isValid() ) {
		error = QString( "Couldn't write to %1: %2" ).arg( QDir::toNativeSeparators( location ), temp.errorString() );
		return false;
	}
	const QString work = temp.filePath( "new" );

	for ( const QPair<QString, QString> &entry : files ) {
		const QString	to = work + "/" + entry.second;
		QFile			file( entry.first );

		if ( cancel ) {
			return false;
		}
		if ( !QDir().mkpath( QFileInfo( to ).path() ) || !file.copy( to ) ) {
			error = QString( "Couldn't copy %1: %2" ).arg( QDir::toNativeSeparators( entry.first ), file.errorString() );
			return false;
		}
		QFile::setPermissions( to, QFile::permissions( to ) | QFileDevice::ReadOwner | QFileDevice::WriteOwner );
		filesDone++;
	}
	for ( const QPair<QString, QByteArray> &entry : job.texts ) {
		const QString	to = work + "/" + entry.first;
		QFile			file( to );
		if ( !QDir().mkpath( QFileInfo( to ).path() ) || !file.open( QIODevice::WriteOnly ) || file.write( entry.second ) != entry.second.size() || !file.flush() ) {
			error = QString( "Couldn't write %1: %2" ).arg( entry.first, file.errorString() );
			return false;
		}
	}

	if ( cancel ) {
		return false;
	}
	// before the app is signed, because its signature includes all files
	CompileShaders( job, temp.filePath( "shaders" ), work );

#if defined( Q_OS_MACOS )
	if ( !FinishApp( job, work, error ) ) {
		return false;
	}
#elif !defined( Q_OS_WIN )
	// debug information is most of the size. The game works with it too, so it doesn't matter if this fails
	if ( job.type == EXPORT_SHIPPING ) {
		for ( const QString &binary : job.binaries ) {
			QString output;
			RunTool( "strip", { "--strip-unneeded", work + "/" + binary }, output );
		}
	}
#endif

	if ( cancel ) {
		return false;
	}
	// the old export is deleted together with the temporary folder
	const QString old = temp.filePath( "old" );
	const bool replace = QFileInfo::exists( job.target );
	if ( replace && ( !IsOldExport( job.target ) || !QDir().rename( job.target, old ) ) ) {
		error = QString( "Couldn't replace %1. Is the game still running?" ).arg( QDir::toNativeSeparators( job.target ) );
		return false;
	}
	if ( !QDir().rename( work, job.target ) ) {
		if ( replace ) {
			QDir().rename( old, job.target );
		}
		error = QString( "Couldn't create the folder %1" ).arg( QDir::toNativeSeparators( job.target ) );
		return false;
	}
	return true;
}
