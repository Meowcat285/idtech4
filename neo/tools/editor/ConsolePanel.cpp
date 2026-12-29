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

#include <QtCore/QSettings>
#include <QtGui/QAction>
#include <QtGui/QFontDatabase>
#include <QtGui/QKeyEvent>
#include <QtGui/QStandardItemModel>
#include <QtWidgets/QCompleter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/CommandSearch.h"
#include "tools/editor/ConsolePanel.h"
#include "tools/editor/EngineWindow.h"
#include "tools/style/EditorStyle.h"

static const int MAX_CONSOLE_LINES	= 10000;

/*
================
idConsoleLog::Print
================
*/
void idConsoleLog::Print( const char *text ) {
	const QMutexLocker locker( &mutex );
	buffer += text;
}

/*
================
idConsoleLog::Take
================
*/
QByteArray idConsoleLog::Take() {
	const QMutexLocker locker( &mutex );
	QByteArray result;

	result.swap( buffer );
	return result;
}

/*
================
idConsolePanel::idConsolePanel
================
*/
idConsolePanel::idConsolePanel( idConsoleLog &consoleLog ) : log( consoleLog ), historyIndex( 0 ) {
	for ( int &c : count ) {
		c = 0;
	}

	tabs = new QTabBar;
	tabs->setDrawBase( false );
	tabs->setExpanding( false );
	tabs->setUsesScrollButtons( false );
	for ( int i = 0; i < NUM_LEVELS; i++ ) {
		tabs->addTab( QString() );
	}

	text = new QPlainTextEdit;
	text->setReadOnly( true );
	text->setMaximumBlockCount( MAX_CONSOLE_LINES );
	text->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
	text->setAccessibleName( "Console" );
	input = new QLineEdit;
	input->setPlaceholderText( "Command, Tab completes it" );
	input->setAccessibleName( "Command" );
	input->installEventFilter( this );

	QHBoxLayout *line = new QHBoxLayout;
	const auto button = [line]( editorIcon_t icon, const QString &tip ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		line->addWidget( b );
		return b;
	};
	clearButton = button( ICON_CLOSE, "Clear Console" );
	settingsButton = button( ICON_SETTINGS, "Console Settings" );
	searchButton = button( ICON_SEARCH, "Search Console" );
	line->addWidget( input, 1 );

	QMenu *settingsMenu = new QMenu( settingsButton );
	const auto setting = [settingsMenu]( const QString &name, const QString &key ) {
		QAction *action = settingsMenu->addAction( name );
		action->setCheckable( true );
		action->setChecked( QSettings().value( key, true ).toBool() );
		QObject::connect( action, &QAction::toggled, action, [key]( bool checked ) { QSettings().setValue( key, checked ); } );
		return action;
	};
	wrapLines = setting( "Wrap Lines", "console/wrapLines" );
	autoScroll = setting( "Auto Scroll", "console/autoScroll" );
	// with setMenu the button would draw an arrow over its icon
	connect( settingsButton, &QToolButton::clicked, this, [this, settingsMenu]() {
		settingsMenu->popup( settingsButton->mapToGlobal( QPoint( 0, -settingsMenu->sizeHint().height() ) ) );
	} );
	const auto updateWrap = [this]() { text->setLineWrapMode( wrapLines->isChecked() ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap ); };
	updateWrap();
	connect( wrapLines, &QAction::toggled, this, updateWrap );

	matchModel = new QStandardItemModel( 0, 3, this );
	matches = new QTreeView;
	matches->setHeaderHidden( true );
	matches->setRootIsDecorated( false );
	matches->setUniformRowHeights( true );
	matches->setEditTriggers( QAbstractItemView::NoEditTriggers );
	matches->setSelectionBehavior( QAbstractItemView::SelectRows );
	matches->setAccessibleName( "Matches" );
	// the input doesn't know the completer, so that Tab and Enter work like in the console of the game
	completer = new QCompleter( matchModel, this );
	completer->setCompletionMode( QCompleter::UnfilteredPopupCompletion );
	completer->setMaxVisibleItems( 12 );
	completer->setPopup( matches );
	completer->setWidget( input );
	// after setPopup, so it gets the keys before the completer does
	matches->installEventFilter( this );

	search = new idCommandSearch( this );
	search->onUse = [this]( const QString &name ) {
		input->setText( name + ' ' );
		// the dock can be a window of its own
		input->activateWindow();
		input->setFocus();
	};

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addWidget( tabs );
	layout->addWidget( text, 1 );
	layout->addLayout( line );

	connect( tabs, &QTabBar::currentChanged, this, [this]() { ShowAll(); } );
	connect( clearButton, &QToolButton::clicked, this, [this]() { Clear(); } );
	connect( input, &QLineEdit::returnPressed, this, [this]() { Execute(); } );
	connect( input, &QLineEdit::textEdited, this, [this]() {
		if ( matches->isVisible() ) {
			FindMatches( input->text() );
			ShowMatches();
		}
	} );
	connect( completer, qOverload<const QString &>( &QCompleter::activated ), this, [this]( const QString &match ) { input->setText( match ); } );
	connect( searchButton, &QToolButton::clicked, this, [this]() { search->Open(); } );
	connect( &timer, &QTimer::timeout, this, [this]() { Flush(); } );
	timer.start( 100 );
	UpdateTabs();
}

/*
================
idConsolePanel::SetFilter
================
*/
void idConsolePanel::SetFilter( level_t level ) {
	tabs->setCurrentIndex( level );
}

/*
================
idConsolePanel::DisableCommands
================
*/
void idConsolePanel::DisableCommands() {
	matches->hide();
	search->hide();
	input->setEnabled( false );
	searchButton->setEnabled( false );
}

/*
================
idConsolePanel::Clear
================
*/
void idConsolePanel::Clear() {
	lines.clear();
	for ( int &c : count ) {
		c = 0;
	}
	text->clear();
	UpdateTabs();
}

/*
================
idConsolePanel::UpdateTabs
================
*/
void idConsolePanel::UpdateTabs() {
	const auto name = []( const QString &label, int number ) { return number > 0 ? QString( "%1 (%2)" ).arg( label ).arg( number ) : label; };

	tabs->setTabText( LEVEL_NORMAL, "All" );
	tabs->setTabText( LEVEL_WARNING, name( "Warnings", count[ LEVEL_WARNING ] ) );
	tabs->setTabText( LEVEL_ERROR, name( "Errors", count[ LEVEL_ERROR ] ) );
}

/*
================
idConsolePanel::Flush
================
*/
void idConsolePanel::Flush() {
	const QByteArray added = log.Take();
	if ( added.isEmpty() ) {
		return;
	}

	// stays at the end only if it's already there
	QScrollBar *	bar = text->verticalScrollBar();
	const int		position = bar->value();
	const bool		atEnd = autoScroll->isChecked() && position >= bar->maximum();

	partial += added;
	int start = 0;
	for ( int end = partial.indexOf( '\n' ); end >= 0; end = partial.indexOf( '\n', start ) ) {
		AddLine( partial.mid( start, end - start ) );
		start = end + 1;
	}
	partial.remove( 0, start );
	UpdateTabs();
	bar->setValue( atEnd ? bar->maximum() : position );
}

/*
================
idConsolePanel::AddLine
================
*/
void idConsolePanel::AddLine( const QByteArray &source ) {
	QByteArray	plain;
	char		color = 0;
	line_t		line;

	for ( int i = 0; i < source.size(); i++ ) {
		// the same rule as idStr::IsColor
		if ( source[ i ] == '^' && i + 1 < source.size() && source[ i + 1 ] != ' ' ) {
			color = color ? color : source[ i + 1 ];
			i++;
		} else if ( source[ i ] != '\r' ) {
			plain += source[ i ];
		}
	}
	line.text = QString::fromUtf8( plain );
	// the first color counts: in a warning, the message itself can be red
	line.level = ( color == '1' ) ? LEVEL_ERROR : ( color == '3' ) ? LEVEL_WARNING : LEVEL_NORMAL;

	count[ line.level ]++;
	lines.append( line );
	if ( lines.size() > MAX_CONSOLE_LINES ) {
		count[ lines.first().level ]--;
		lines.removeFirst();
	}
	ShowLine( line );
}

/*
================
idConsolePanel::ShowLine
================
*/
void idConsolePanel::ShowLine( const line_t &line ) {
	const int filter = tabs->currentIndex();

	if ( filter != LEVEL_NORMAL && filter != line.level ) {
		return;
	}
	QTextCharFormat format;
	if ( line.level != LEVEL_NORMAL ) {
		format.setForeground( idEditorStyle::Color( line.level == LEVEL_ERROR ? COLOR_ERROR : COLOR_WARNING ) );
	}
	text->appendPlainText( QString() );
	QTextCursor cursor( text->document() );
	cursor.movePosition( QTextCursor::End );
	cursor.insertText( line.text, format );
}

/*
================
idConsolePanel::ShowAll
================
*/
void idConsolePanel::ShowAll() {
	text->clear();
	for ( const line_t &line : lines ) {
		ShowLine( line );
	}
	text->verticalScrollBar()->setValue( text->verticalScrollBar()->maximum() );
}

/*
================
idConsolePanel::Execute
================
*/
void idConsolePanel::Execute() {
	const QString command = input->text().trimmed();
	if ( command.isEmpty() ) {
		return;
	}
	history.removeAll( command );
	history.append( command );
	historyIndex = history.size();
	input->clear();

	// its output is rarely a warning
	SetFilter( LEVEL_NORMAL );
	log.Print( ( "] " + command + "\n" ).toUtf8() );
	editorEngine->ExecuteCommand( command.toUtf8() );
	idEngineWindow::DrawAllSoon();
	Flush();
	if ( autoScroll->isChecked() ) {
		text->verticalScrollBar()->setValue( text->verticalScrollBar()->maximum() );
	}
	if ( search->isVisible() && !editorEngine->HasFailed() ) {
		search->Refresh();
	}
}

/*
================
idConsolePanel::FindMatches
================
*/
void idConsolePanel::FindMatches( const QString &line ) {
	class idCollector : public idArgumentVisitor {
	public:
		QStringList lines;

		virtual void Argument( const char *line ) override { lines.append( QString::fromUtf8( line ) ); }
	} collector;

	matchModel->setRowCount( 0 );
	if ( line.contains( ' ' ) ) {
		editorEngine->ListArguments( line.toUtf8(), collector );
		collector.lines.removeDuplicates();
		for ( const QString &match : collector.lines ) {
			if ( match.startsWith( line, Qt::CaseInsensitive ) ) {
				matchModel->appendRow( new QStandardItem( match ) );
			}
		}
	} else if ( !line.isEmpty() ) {
		for ( const commandInfo_t &command : ListCommands() ) {
			if ( command.name.startsWith( line, Qt::CaseInsensitive ) ) {
				matchModel->appendRow( { new QStandardItem( command.name ), new QStandardItem( command.value ), new QStandardItem( command.description ) } );
			}
		}
	}
}

/*
================
idConsolePanel::ShowMatches
================
*/
void idConsolePanel::ShowMatches() {
	if ( matchModel->rowCount() == 0 ) {
		matches->hide();
		return;
	}
	completer->complete();
	matches->clearSelection();
	matches->resizeColumnToContents( 0 );
	matches->setColumnWidth( 1, 120 );
	matches->scrollToTop();
}

/*
================
idConsolePanel::Complete

Adds what all matches have in common, and shows them if there are several
================
*/
void idConsolePanel::Complete() {
	QString line = input->text();

	// the engine puts one space between the command and its argument
	while ( line.startsWith( ' ' ) ) {
		line.remove( 0, 1 );
	}
	const int space = line.indexOf( ' ' );
	while ( space >= 0 && line.mid( space + 1, 1 ) == " " ) {
		line.remove( space + 1, 1 );
	}

	FindMatches( line );
	if ( matchModel->rowCount() == 1 && space < 0 ) {
		// goes on with the arguments
		line = matchModel->item( 0 )->text() + ' ';
		FindMatches( line );
	}
	if ( matchModel->rowCount() > 0 ) {
		QString common = matchModel->item( 0 )->text();
		for ( int i = 1; i < matchModel->rowCount(); i++ ) {
			const QString match = matchModel->item( i )->text();
			int same = 0;
			while ( same < common.size() && same < match.size() && common[ same ].toCaseFolded() == match[ same ].toCaseFolded() ) {
				same++;
			}
			common.truncate( same );
		}
		line = common;
	}
	input->setText( line );
	if ( matchModel->rowCount() > 1 ) {
		ShowMatches();
	}
}

/*
================
idConsolePanel::SelectMatch
================
*/
void idConsolePanel::SelectMatch( int step ) {
	// the current one isn't enough: Qt also makes the first row current when a list gets the focus
	const QModelIndexList	selected = matches->selectionModel()->selectedRows();
	const int	num = matchModel->rowCount();
	const int	row = selected.isEmpty() ? -1 : selected.first().row();
	const int	next = ( row < 0 && step < 0 ) ? num - 1 : ( row + step + num ) % num;

	matches->setCurrentIndex( matches->model()->index( next, 0 ) );
	input->setText( matchModel->item( next )->text() );
}

/*
================
idConsolePanel::eventFilter

The arrow keys go through the commands that were used before, or through the matches if they're shown.
Tab completes the command. In an empty line it goes to the next control, like everywhere else
================
*/
bool idConsolePanel::eventFilter( QObject *object, QEvent *event ) {
	if ( object == input && event->type() == QEvent::KeyPress ) {
		const int key = static_cast<QKeyEvent *>( event )->key();
		if ( key == Qt::Key_Up || key == Qt::Key_Down ) {
			historyIndex = qBound( 0, historyIndex + ( key == Qt::Key_Up ? -1 : 1 ), (int)history.size() );
			input->setText( historyIndex < history.size() ? history[ historyIndex ] : QString() );
			return true;
		}
		if ( key == Qt::Key_Tab && !input->text().trimmed().isEmpty() ) {
			Complete();
			return true;
		}
	} else if ( object == matches && event->type() == QEvent::KeyPress ) {
		switch( static_cast<QKeyEvent *>( event )->key() ) {
			case Qt::Key_Tab:
			case Qt::Key_Down:
				SelectMatch( 1 );
				return true;
			case Qt::Key_Backtab:
			case Qt::Key_Up:
				SelectMatch( -1 );
				return true;
			case Qt::Key_Return:
			case Qt::Key_Enter:
				matches->hide();
				Execute();
				return true;
			default:
				// the completer passes it on to the input
				break;
		}
	}
	return QWidget::eventFilter( object, event );
}
