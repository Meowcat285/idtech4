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

#ifndef __COMMANDSEARCH_H__
#define __COMMANDSEARCH_H__

#include <functional>

#include <QtCore/QList>
#include <QtCore/QString>
#include <QtWidgets/QDialog>

#include "tools/editor/EditorEngine.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

/*
===============================================================================

	Searches the names and descriptions of all console commands and cvars.

===============================================================================
*/

typedef struct commandInfo_s {
	QString					name;
	QString					description;
	bool					isCVar;				// the rest is only for cvars
	editorFieldType_t		type;
	bool					isReadOnly;
	QString					value;
	QString					defaultValue;
	QString					options;			// separated by semicolons
	float					valueMin;			// there is no range if both are the same
	float					valueMax;
} commandInfo_t;

// the entries of the box beside the search
typedef enum {
	KIND_ALL,
	KIND_COMMANDS,
	KIND_CVARS,
	KIND_BOOL,
	KIND_FLOAT,
	KIND_INTEGER,
	KIND_STRING
} commandKind_t;

// all commands and cvars, sorted by name
QList<commandInfo_t>		ListCommands();

class idCommandSearch : public QDialog {
public:
	explicit				idCommandSearch( QWidget *parent );

							// shows it, ready for typing
	void					Open();
							// gets the commands and their values again
	void					Refresh();
							// the user wants to have this one in the console
	std::function<void( const QString &name )>	onUse;

	// for the self test
	QLineEdit *				search;
	QComboBox *				kind;
	QTreeWidget *			list;
	QLabel *				details;
	QPushButton *			useButton;

protected:
	virtual bool			event( QEvent *event ) override;
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;

private:
	QList<commandInfo_t>	commands;
	QList<commandInfo_t>	found;				// the rows of the list

							// selects the command with this name, or the first one
	void					ShowFound( const QString &selected );
	void					ShowDetails();
	void					Use();
};

#endif /* !__COMMANDSEARCH_H__ */
