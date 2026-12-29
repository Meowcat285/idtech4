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
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>

#include <algorithm>

#include "tools/launcher/ProjectFile.h"
#include "tools/launcher/Projects.h"

static const char *		PROJECT_FILES			= "*.idproject";
static const char *		PROJECT_EXTENSION		= ".idproject";
static const qint64		MAX_PROJECT_FILE_SIZE	= 1024 * 1024;

/*
================
ReadProjectFile
================
*/
static bool ReadProjectFile( const QString &path, idProjectFile &project, QString &error ) {
	QFile file( path );

	if ( !file.open( QIODevice::ReadOnly ) ) {
		error = QString( "Couldn't read %1: %2" ).arg( QDir::toNativeSeparators( path ), file.errorString() );
		return false;
	}
	if ( file.size() > MAX_PROJECT_FILE_SIZE ) {
		error = QString( "%1 is not a project file" ).arg( QDir::toNativeSeparators( path ) );
		return false;
	}
	const QByteArray text = file.readAll();
	if ( !project.Parse( text.constData(), text.size(), QFileInfo( path ).fileName().toUtf8() ) ) {
		error = QString::fromUtf8( project.GetError() );
		return false;
	}
	return true;
}

/*
================
LoadProjectInfo
================
*/
projectInfo_t LoadProjectInfo( const QString &path ) {
	projectInfo_t	info;
	idProjectFile	project;
	const QFileInfo	file( path );

	info.file = QDir::cleanPath( file.absoluteFilePath() );
	info.name = file.completeBaseName();

	if ( file.isDir() ) {
		const QStringList files = QDir( path ).entryList( { PROJECT_FILES }, QDir::Files );
		if ( files.size() != 1 ) {
			info.error = files.isEmpty() ? "There is no project in this folder" : "There is more than one project file in this folder";
			return info;
		}
		return LoadProjectInfo( QDir( path ).filePath( files[ 0 ] ) );
	}
	if ( !file.exists() ) {
		info.error = "The project isn't there anymore. It was moved, renamed or deleted";
		return info;
	}
	if ( !ReadProjectFile( info.file, project, info.error ) ) {
		return info;
	}
	info.name = QString::fromUtf8( project.GetString( "name" ) );
	info.description = QString::fromUtf8( project.GetString( "description" ) );
	info.folder = QString::fromUtf8( project.GetFolder() );
	info.startMap = QString::fromUtf8( project.GetString( "startMap" ) );
	info.gameLibrary = QString::fromUtf8( project.GetString( "gameLibrary" ) );
	return info;
}

/*
================
MakeExportedProject

The engine needs to know the save folder before it can work it out from the name, see Sys_GetGameFolder
================
*/
bool MakeExportedProject( const QString &file, bool shipping, QByteArray &text, QString &error ) {
	idProjectFile project;

	if ( !ReadProjectFile( file, project, error ) ) {
		return false;
	}
	const QByteArray folder = project.GetFolder();
	project.SetString( "folder", folder );
	if ( shipping ) {
		// tells the engine to hide what the project lists in "shippingHidden"
		project.SetString( "shipping", "1" );
	} else {
		project.Delete( "shipping" );
	}
	text = project.Write();
	return true;
}

/*
================
FindEnginePath

Looks in the folders above the program, like the engine does, so that builds work
inside the source tree
================
*/
QString FindEnginePath() {
	QDir dir( QCoreApplication::applicationDirPath() );

	do {
		if ( dir.exists( "base/default.cfg" ) && dir.exists( "templates" ) ) {
			return dir.absolutePath();
		}
	} while ( dir.cdUp() );
	return QString();
}

/*
================
FindTemplates
================
*/
QList<projectInfo_t> FindTemplates() {
	QList<projectInfo_t>	templates;
	const QString			path = FindEnginePath();

	if ( path.isEmpty() ) {
		return templates;
	}
	const QFileInfoList folders = QDir( path + "/templates" ).entryInfoList( QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name );
	for ( const QFileInfo &folder : folders ) {
		const projectInfo_t info = LoadProjectInfo( folder.absoluteFilePath() );
		if ( info.error.isEmpty() ) {
			templates.append( info );
		}
	}
	return templates;
}

/*
================
ProjectFolderName
================
*/
QString ProjectFolderName( const QString &name ) {
	// Windows doesn't allow these, and names of devices, on any drive
	static const QRegularExpression	forbidden( "[<>:\"/\\\\|?*\\x00-\\x1f\\x7f]" );
	static const QRegularExpression	devices( "^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\\..*)?$", QRegularExpression::CaseInsensitiveOption );
	QString							folder = name;

	folder = folder.replace( forbidden, " " ).simplified();
	// Unix hides files that start with a dot, and Windows removes dots at the end
	while ( folder.startsWith( '.' ) || folder.startsWith( ' ' ) ) {
		folder.remove( 0, 1 );
	}
	while ( folder.endsWith( '.' ) || folder.endsWith( ' ' ) ) {
		folder.chop( 1 );
	}
	if ( devices.match( folder ).hasMatch() ) {
		folder.prepend( '_' );
	}
	return folder;
}

/*
================
SetProjectName

The name of the save folder is made from the name, which only works if there is a Latin
letter or a digit in it
================
*/
static bool SetProjectName( idProjectFile &project, const QString &name, QString &error ) {
	project.SetString( "name", name.toUtf8() );
	project.Delete( "folder" );
	if ( project.Validate() ) {
		return true;
	}
	const QString id = QUuid::createUuid().toString( QUuid::Id128 ).left( 8 );
	project.SetString( "folder", ( "project_" + id ).toUtf8() );
	if ( project.Validate() ) {
		return true;
	}
	error = QString::fromUtf8( project.GetError() );
	return false;
}

/*
================
CheckProjectName
================
*/
QString CheckProjectName( const QString &name ) {
	const QString folder = ProjectFolderName( name );

	if ( name.trimmed().isEmpty() ) {
		return "Enter a name for the project";
	}
	if ( name.contains( '"' ) ) {
		return "The name can't contain quotes";
	}
	if ( folder.isEmpty() ) {
		return "The name needs at least one letter or digit";
	}
	if ( folder.size() > 64 ) {
		return "The name is too long";
	}
	return QString();
}

/*
================
RenameProject

Only touches the lines that change, so that comments in the file stay
================
*/
bool RenameProject( const QString &path, const QString &projectName, QString &error ) {
	const QString	name = projectName.simplified();
	idProjectFile	project;

	error = CheckProjectName( name );
	if ( !error.isEmpty() || !ReadProjectFile( path, project, error ) ) {
		return false;
	}
	const QByteArray	folder = project.GetFolder();
	const bool			hasFolder = project.GetString( "folder" )[ 0 ] != '\0';

	QFile oldFile( path );
	if ( !oldFile.open( QIODevice::ReadOnly ) ) {
		error = QString( "Couldn't read the project file: %1" ).arg( oldFile.errorString() );
		return false;
	}
	QByteArray text = oldFile.readAll();
	oldFile.close();

	static const QRegularExpression line( "^([ \\t]*)\"name\"([ \\t]*)\"[^\"\\r\\n]*\"", QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption );
	QString		changed = QString::fromUtf8( text );
	const QRegularExpressionMatch match = line.match( changed );
	if ( match.hasMatch() ) {
		QString newLine = match.captured( 1 ) + "\"name\"" + match.captured( 2 ) + "\"" + name + "\"";
		if ( !hasFolder ) {
			newLine += ( changed.contains( "\r\n" ) ? "\r\n" : "\n" ) + match.captured( 1 ) + "\"folder\"" + match.captured( 2 ) + "\"" + folder + "\"";
		}
		changed.replace( match.capturedStart(), match.capturedLength(), newLine );
		text = changed.toUtf8();
	}
	if ( !project.Parse( text.constData(), text.size(), "" ) || name != QString::fromUtf8( project.GetString( "name" ) ) || folder != project.GetFolder() ) {
		// the file is written in an unusual way
		if ( !ReadProjectFile( path, project, error ) ) {
			return false;
		}
		project.SetString( "name", name.toUtf8() );
		project.SetString( "folder", folder );
		if ( !project.Validate() ) {
			error = QString::fromUtf8( project.GetError() );
			return false;
		}
		text = project.Write();
	}
	QSaveFile file( path );
	if ( !file.open( QIODevice::WriteOnly ) || file.write( text ) != text.size() || !file.commit() ) {
		error = QString( "Couldn't write the project file: %1" ).arg( file.errorString() );
		return false;
	}
	return true;
}

/*
================
CheckNewProject
================
*/
QString CheckNewProject( const QString &name, const QString &location ) {
	const QString folder = ProjectFolderName( name );
	const QString error = CheckProjectName( name );

	if ( !error.isEmpty() ) {
		return error;
	}
	if ( location.trimmed().isEmpty() || !QDir::isAbsolutePath( location ) ) {
		return "Choose a folder to create the project in";
	}
	if ( QFileInfo( location ).exists() && !QFileInfo( location ).isDir() ) {
		return "The location isn't a folder";
	}
	const QString path = QDir( location ).filePath( folder );
	if ( QFileInfo::exists( path ) ) {
		return "There is already a folder with this name";
	}
	// the engine uses the old functions of Windows, which only know the characters of the system's language
	if ( QString::fromLocal8Bit( path.toLocal8Bit() ) != path ) {
		return "The engine can't open this path, because it contains characters from another language than the one of your system";
	}
	return QString();
}

/*
================
CopyFolder
================
*/
static bool CopyFolder( const QString &from, const QString &to, QString &error ) {
	const QDir		source( from );
	const QDir		target( to );
	QDirIterator	it( from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories );

	while ( it.hasNext() ) {
		const QString	path = it.next();
		const QString	copy = target.filePath( source.relativeFilePath( path ) );
		QFile			file( path );

		if ( !QDir().mkpath( QFileInfo( copy ).path() ) || !file.copy( copy ) ) {
			error = QString( "Couldn't write %1: %2" ).arg( QDir::toNativeSeparators( copy ), file.errorString() );
			return false;
		}
		// an installed engine can be read-only, and the copy gets the same permissions
		QFile::setPermissions( copy, QFile::permissions( copy ) | QFileDevice::ReadOwner | QFileDevice::WriteOwner );
	}
	return true;
}

/*
================
CreateProject

Works in a temporary folder, so that there is never half a project if something fails
================
*/
QString CreateProject( const projectInfo_t &source, const QString &projectName, const QString &location, QString &error ) {
	const QString	name = projectName.simplified();
	const QString	folder = ProjectFolderName( name );
	const QString	target = QDir( location ).filePath( folder );
	idProjectFile	project;

	error = CheckNewProject( name, location );
	if ( !error.isEmpty() ) {
		return QString();
	}
	if ( !QDir().mkpath( location ) ) {
		error = QString( "Couldn't create the folder %1" ).arg( QDir::toNativeSeparators( location ) );
		return QString();
	}

	QTemporaryDir temp( QDir( location ).filePath( ".new-project-XXXXXX" ) );
	if ( !temp.isValid() ) {
		error = QString( "Couldn't write to %1: %2" ).arg( QDir::toNativeSeparators( location ), temp.errorString() );
		return QString();
	}
	const QString work = temp.filePath( "project" );
	if ( !CopyFolder( QFileInfo( source.file ).path(), work, error ) ) {
		return QString();
	}

	// the project file gets the new name
	const QString oldFile = QDir( work ).filePath( QFileInfo( source.file ).fileName() );
	if ( !ReadProjectFile( oldFile, project, error ) || !SetProjectName( project, name, error ) ) {
		return QString();
	}
	project.Delete( "description" );
	QFile::remove( oldFile );

	QSaveFile file( QDir( work ).filePath( folder + PROJECT_EXTENSION ) );
	if ( !file.open( QIODevice::WriteOnly ) || file.write( project.Write() ) < 0 || !file.commit() ) {
		error = QString( "Couldn't write the project file: %1" ).arg( file.errorString() );
		return QString();
	}

	if ( !QDir().rename( work, target ) ) {
		error = QString( "Couldn't create the folder %1" ).arg( QDir::toNativeSeparators( target ) );
		return QString();
	}
	return QDir( target ).filePath( folder + PROJECT_EXTENSION );
}

/*
===============================================================================

	idProjectList

===============================================================================
*/

/*
================
idProjectList::idProjectList
================
*/
idProjectList::idProjectList() {
	QSettings settings;

	const int num = settings.beginReadArray( "projects" );
	for ( int i = 0; i < num; i++ ) {
		settings.setArrayIndex( i );
		projectInfo_t info = LoadProjectInfo( settings.value( "file" ).toString() );
		info.lastOpened = settings.value( "lastOpened" ).toDateTime();
		projects.append( info );
	}
	settings.endArray();
}

/*
================
idProjectList::Save
================
*/
void idProjectList::Save() const {
	QSettings settings;

	settings.remove( "projects" );
	settings.beginWriteArray( "projects", projects.size() );
	for ( int i = 0; i < projects.size(); i++ ) {
		settings.setArrayIndex( i );
		settings.setValue( "file", projects[ i ].file );
		if ( projects[ i ].lastOpened.isValid() ) {
			settings.setValue( "lastOpened", projects[ i ].lastOpened );
		}
	}
	settings.endArray();
}

/*
================
idProjectList::rowCount
================
*/
int idProjectList::rowCount( const QModelIndex &parent ) const {
	return parent.isValid() ? 0 : projects.size();
}

/*
================
idProjectList::data
================
*/
QVariant idProjectList::data( const QModelIndex &index, int role ) const {
	if ( !index.isValid() || index.row() >= projects.size() ) {
		return QVariant();
	}
	const projectInfo_t &project = projects[ index.row() ];
	const QString folder = QDir::toNativeSeparators( QFileInfo( project.file ).path() );

	switch ( role ) {
		case Qt::DisplayRole:
			return project.name;
		case Qt::ToolTipRole:
			return project.error.isEmpty() ? QDir::toNativeSeparators( project.file ) : project.error;
		case Qt::AccessibleDescriptionRole:
			return project.error.isEmpty() ? folder : project.error;
		case ROLE_FILE:
			return project.file;
		case ROLE_ERROR:
			return project.error;
		case ROLE_LASTOPENED:
			return project.lastOpened;
		case ROLE_SEARCH:
			return QString( project.name + "\n" + folder );
	}
	return QVariant();
}

/*
================
idProjectList::Refresh
================
*/
void idProjectList::Refresh() {
	for ( projectInfo_t &project : projects ) {
		const QDateTime	lastOpened = project.lastOpened;
		const QString	oldName = project.name;

		project = LoadProjectInfo( project.file );
		project.lastOpened = lastOpened;
		if ( !project.error.isEmpty() ) {
			project.name = oldName;
		}
	}
	if ( !projects.isEmpty() ) {
		Q_EMIT dataChanged( index( 0 ), index( projects.size() - 1 ) );
	}
}

/*
================
idProjectList::Find
================
*/
int idProjectList::Find( const QString &file ) const {
	const QFileInfo info( file );

	for ( int i = 0; i < projects.size(); i++ ) {
		// the second one knows about links, and case on Windows and macOS, but only for files that exist
		if ( projects[ i ].file == file || ( info.exists() && QFileInfo( projects[ i ].file ) == info ) ) {
			return i;
		}
	}
	return -1;
}

/*
================
idProjectList::Add
================
*/
int idProjectList::Add( const projectInfo_t &project ) {
	const int row = Find( project.file );
	if ( row >= 0 ) {
		return row;
	}
	beginInsertRows( QModelIndex(), 0, 0 );
	projects.prepend( project );
	endInsertRows();
	Save();
	return 0;
}

/*
================
idProjectList::Remove
================
*/
void idProjectList::Remove( int row ) {
	beginRemoveRows( QModelIndex(), row, row );
	projects.removeAt( row );
	endRemoveRows();
	Save();
}

/*
================
idProjectList::SetOpened
================
*/
void idProjectList::SetOpened( const QString &file ) {
	const int row = Find( file );
	if ( row < 0 ) {
		return;
	}
	projects[ row ].lastOpened = QDateTime::currentDateTime();
	if ( row > 0 ) {
		beginMoveRows( QModelIndex(), row, row, QModelIndex(), 0 );
		projects.move( row, 0 );
		endMoveRows();
	}
	Q_EMIT dataChanged( index( 0 ), index( 0 ) );
	Save();
}
