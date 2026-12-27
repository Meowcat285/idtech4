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

#ifndef __CONSOLEPANEL_H__
#define __CONSOLEPANEL_H__

#include <QtCore/QList>
#include <QtCore/QMutex>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtWidgets/QWidget>

#include "tools/editor/EditorEngine.h"

class QAction;
class QCompleter;
class QLineEdit;
class QPlainTextEdit;
class QStandardItemModel;
class QTabBar;
class QToolButton;
class QTreeView;
class idCommandSearch;

/*
===============================================================================

	Everything that the engine prints, and a line for its commands.

	idConsoleLog collects the text. It exists before the window does, and other
	threads can print to it.

===============================================================================
*/

class idConsoleLog : public idEditorHost {
public:
	virtual void			Print( const char *text ) override;
							// returns what was added since the last call
	QByteArray				Take();

private:
	QMutex					mutex;
	QByteArray				buffer;
};

class idConsolePanel : public QWidget {
public:
	typedef enum {
		LEVEL_NORMAL,
		LEVEL_WARNING,
		LEVEL_ERROR,
		NUM_LEVELS
	} level_t;

	explicit				idConsolePanel( idConsoleLog &consoleLog );

							// shows new text right away
	void					Flush();
	int						NumLines( level_t level ) const { return count[ level ]; }
	void					Clear();
							// shows all lines or only warnings or errors
	void					SetFilter( level_t level );
							// the engine can't run them anymore
	void					DisableCommands();

	// for the self test
	QPlainTextEdit *		text;
	QLineEdit *				input;
	QToolButton *			clearButton;
	QToolButton *			settingsButton;
	QToolButton *			searchButton;
	QAction *				wrapLines;
	QAction *				autoScroll;			// new text scrolls to the end, if the end was visible
	QTreeView *				matches;			// opens above the input
	idCommandSearch *		search;

protected:
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;

private:
	typedef struct line_s {
		QString				text;
		level_t				level;
	} line_t;

	idConsoleLog &			log;
	QTimer					timer;
	QTabBar *				tabs;
	QByteArray				partial;			// a line that hasn't ended
	QList<line_t>			lines;
	int						count[NUM_LEVELS];
	QStringList				history;
	int						historyIndex;
	QCompleter *			completer;			// only for showing the matches
	QStandardItemModel *	matchModel;

	void					AddLine( const QByteArray &line );
	void					ShowLine( const line_t &line );
	void					ShowAll();
	void					UpdateTabs();
	void					Execute();
							// fills the list of matches with what the line can become
	void					FindMatches( const QString &line );
	void					ShowMatches();
	void					Complete();
	void					SelectMatch( int step );
};

#endif /* !__CONSOLEPANEL_H__ */
