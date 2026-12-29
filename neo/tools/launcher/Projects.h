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

#ifndef __PROJECTS_H__
#define __PROJECTS_H__

#include <QtCore/QAbstractListModel>
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QStringList>

/*
===============================================================================

	Projects on disk. Everything in here works without a window.

===============================================================================
*/

typedef struct projectInfo_s {
	QString					file;				// full path of the project file
	QString					name;
	QString					description;		// only templates have one
	QString					folder;				// name of the save folder
	QString					startMap;
	QString					gameLibrary;		// empty for projects without C++ code
	QString					error;				// why it can't be opened, empty if it can
	QDateTime				lastOpened;			// not valid if it was never opened
} projectInfo_t;

							// path is a project file or the folder it is in
projectInfo_t				LoadProjectInfo( const QString &path );

							// the text of the project file for an exported game
bool						MakeExportedProject( const QString &file, bool shipping, QByteArray &text, QString &error );

							// the folder that contains base/ and templates/, empty if there is none
QString						FindEnginePath();
							// templates that new projects can be made from
QList<projectInfo_t>		FindTemplates();

							// the folder that a project with this name gets, empty if none can be made from it
QString						ProjectFolderName( const QString &name );
							// why a project can't have this name, empty if it can
QString						CheckProjectName( const QString &name );
							// Changes the name of the game. The files and the save folder keep theirs, so savegames still work
bool						RenameProject( const QString &file, const QString &name, QString &error );
							// why a project can't be created like this, empty if it can
QString						CheckNewProject( const QString &name, const QString &location );
							// returns the project file, or an empty string and the reason
QString						CreateProject( const projectInfo_t &source, const QString &name, const QString &location, QString &error );

/*
===============================================================================

	The projects that the launcher knows, the last one that was opened first.
	Every change is written to the settings right away.

===============================================================================
*/

class idProjectList : public QAbstractListModel {
public:
	enum {
		ROLE_FILE			= Qt::UserRole,
		ROLE_ERROR,
		ROLE_LASTOPENED,
		ROLE_SEARCH								// what the search field looks at
	};

							idProjectList();

	virtual int				rowCount( const QModelIndex &parent = QModelIndex() ) const override;
	virtual QVariant		data( const QModelIndex &index, int role ) const override;

							// reads all project files again
	void					Refresh();
							// returns its row, which is an old one if the project is already in the list
	int						Add( const projectInfo_t &project );
	void					Remove( int row );
							// moves the project to the top
	void					SetOpened( const QString &file );
	int						Find( const QString &file ) const;
	const projectInfo_t &	Get( int row ) const { return projects[ row ]; }

private:
	QList<projectInfo_t>	projects;

	void					Save() const;
};

#endif /* !__PROJECTS_H__ */
