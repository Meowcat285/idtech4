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

#include <algorithm>

#include <QtCore/QCoreApplication>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/CommandSearch.h"
#include "tools/style/EditorStyle.h"

/*
================
IsKind
================
*/
static bool IsKind( const commandInfo_t &command, int kind ) {
	switch( kind ) {
		case KIND_COMMANDS:
			return !command.isCVar;
		case KIND_CVARS:
			return command.isCVar;
		case KIND_BOOL:
			return command.isCVar && command.type == EDITFIELD_BOOL;
		case KIND_FLOAT:
			return command.isCVar && command.type == EDITFIELD_FLOAT;
		case KIND_INTEGER:
			return command.isCVar && command.type == EDITFIELD_INT;
		case KIND_STRING:
			return command.isCVar && command.type == EDITFIELD_STRING;
		default:
			return true;
	}
}

/*
================
TypeName
================
*/
static QString TypeName( const commandInfo_t &command ) {
	if ( !command.isCVar ) {
		return "Command";
	}
	return command.type == EDITFIELD_BOOL ? "Bool" : command.type == EDITFIELD_FLOAT ? "Float" : command.type == EDITFIELD_INT ? "Integer" : "String";
}

/*
================
ListCommands
================
*/
QList<commandInfo_t> ListCommands() {
	class idCollector : public idCommandVisitor {
	public:
		QList<commandInfo_t> commands;

		virtual void Command( const editorCommand_t &command ) override {
			commandInfo_t info;
			info.name			= QString::fromUtf8( command.name );
			info.description	= QString::fromUtf8( command.description ).simplified();
			info.isCVar			= command.isCVar;
			info.type			= command.type;
			info.isReadOnly		= command.isReadOnly;
			info.value			= QString::fromUtf8( command.value );
			info.defaultValue	= QString::fromUtf8( command.defaultValue );
			info.options		= QString::fromUtf8( command.options );
			info.valueMin		= command.valueMin;
			info.valueMax		= command.valueMax;
			commands.append( info );
		}
	} collector;

	editorEngine->ListCommands( collector );
	std::sort( collector.commands.begin(), collector.commands.end(), []( const commandInfo_t &a, const commandInfo_t &b ) {
		return a.name.compare( b.name, Qt::CaseInsensitive ) < 0;
	} );
	return collector.commands;
}

/*
================
idCommandSearch::idCommandSearch
================
*/
idCommandSearch::idCommandSearch( QWidget *parent ) : QDialog( parent ) {
	setWindowTitle( "Search Commands and CVars" );
	resize( 880, 520 );

	search = CreateSearchField( "Search names and descriptions" );
	search->setAccessibleName( "Search" );
	search->installEventFilter( this );
	kind = new QComboBox;
	kind->setAccessibleName( "Type" );
	kind->addItems( { "All", "Commands", "All CVars", "Bool CVars", "Float CVars", "Integer CVars", "String CVars" } );
	QHBoxLayout *bar = new QHBoxLayout;
	bar->addWidget( search, 1 );
	bar->addWidget( kind );

	list = new QTreeWidget;
	list->setHeaderLabels( { "Name", "Type", "Value", "Description" } );
	list->setRootIsDecorated( false );
	list->setUniformRowHeights( true );
	list->setAccessibleName( "Commands and cvars" );
	list->header()->setStretchLastSection( true );
	list->setColumnWidth( 0, 240 );
	list->setColumnWidth( 1, 80 );
	list->setColumnWidth( 2, 120 );

	details = new QLabel;
	details->setTextFormat( Qt::PlainText );
	details->setWordWrap( true );
	details->setTextInteractionFlags( Qt::TextSelectableByMouse );
	details->setAlignment( Qt::AlignTop | Qt::AlignLeft );
	// the list shouldn't move with every selection
	details->setMinimumHeight( details->fontMetrics().lineSpacing() * 4 );

	QDialogButtonBox *buttons = new QDialogButtonBox( QDialogButtonBox::Close );
	useButton = buttons->addButton( "Use in Console", QDialogButtonBox::AcceptRole );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addLayout( bar );
	layout->addWidget( list, 1 );
	layout->addWidget( details );
	layout->addWidget( buttons );
	// Enter in the search uses the command. The dialog has to have the buttons before this
	buttons->button( QDialogButtonBox::Close )->setAutoDefault( false );
	useButton->setDefault( true );

	connect( search, &QLineEdit::textChanged, this, [this]() { ShowFound( QString() ); } );
	connect( kind, &QComboBox::currentIndexChanged, this, [this]() { ShowFound( QString() ); } );
	connect( list, &QTreeWidget::currentItemChanged, this, [this]() { ShowDetails(); } );
	connect( list, &QTreeWidget::itemDoubleClicked, this, [this]() { Use(); } );
	connect( buttons, &QDialogButtonBox::accepted, this, [this]() { Use(); } );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
}

/*
================
idCommandSearch::Open
================
*/
void idCommandSearch::Open() {
	Refresh();
	show();
	raise();
	activateWindow();
	search->setFocus();
	search->selectAll();
}

/*
================
idCommandSearch::Refresh
================
*/
void idCommandSearch::Refresh() {
	const int row = list->indexOfTopLevelItem( list->currentItem() );
	const QString selected = row >= 0 ? found[ row ].name : QString();

	commands = ListCommands();
	ShowFound( selected );
}

/*
================
idCommandSearch::ShowFound
================
*/
void idCommandSearch::ShowFound( const QString &selected ) {
	const QStringList		words = search->text().split( ' ', Qt::SkipEmptyParts );
	QList<commandInfo_t>	inDescription;
	QTreeWidgetItem *		current = NULL;

	found.clear();
	for ( const commandInfo_t &command : commands ) {
		if ( !IsKind( command, kind->currentIndex() ) ) {
			continue;
		}
		bool inName = true;
		bool matches = true;
		for ( const QString &word : words ) {
			if ( !command.name.contains( word, Qt::CaseInsensitive ) ) {
				inName = false;
				matches &= command.description.contains( word, Qt::CaseInsensitive );
			}
		}
		if ( matches ) {
			( inName ? found : inDescription ).append( command );
		}
	}
	// a name is usually what was meant
	found += inDescription;

	QList<QTreeWidgetItem *> items;
	for ( const commandInfo_t &command : found ) {
		QTreeWidgetItem *item = new QTreeWidgetItem( { command.name, TypeName( command ), command.value, command.description } );
		if ( command.isCVar && command.value != command.defaultValue ) {
			item->setForeground( 2, idEditorStyle::Color( COLOR_ACCENT_BRIGHT ) );
		}
		if ( command.name == selected ) {
			current = item;
		}
		items.append( item );
	}
	const QSignalBlocker blocker( list );
	list->clear();
	list->addTopLevelItems( items );
	list->setCurrentItem( current ? current : list->topLevelItem( 0 ) );
	ShowDetails();
}

/*
================
idCommandSearch::ShowDetails
================
*/
void idCommandSearch::ShowDetails() {
	const int row = list->indexOfTopLevelItem( list->currentItem() );

	useButton->setEnabled( row >= 0 );
	if ( row < 0 ) {
		details->setText( commands.isEmpty() ? QString() : QString( "Nothing found" ) );
		return;
	}
	const commandInfo_t &command = found[ row ];
	QStringList facts;
	if ( command.isCVar ) {
		facts.append( QString( "Default: %1" ).arg( command.defaultValue.isEmpty() ? QString( "empty" ) : command.defaultValue ) );
		if ( command.valueMin < command.valueMax ) {
			facts.append( QString( "Range: %1 to %2" ).arg( command.valueMin ).arg( command.valueMax ) );
		}
		if ( !command.options.isEmpty() ) {
			facts.append( "Values: " + command.options.split( ';' ).join( ", " ) );
		}
		if ( command.isReadOnly ) {
			facts.append( "Can't be changed in the console" );
		}
	}
	QStringList lines = { command.description, facts.join( "    " ) };
	lines.removeAll( QString() );
	details->setText( lines.join( '\n' ) );
}

/*
================
idCommandSearch::Use
================
*/
void idCommandSearch::Use() {
	const int row = list->indexOfTopLevelItem( list->currentItem() );

	if ( row >= 0 ) {
		const QString name = found[ row ].name;
		accept();
		onUse( name );
	}
}

/*
================
idCommandSearch::event

Scripts and the game can change values while the dialog is open
================
*/
bool idCommandSearch::event( QEvent *event ) {
	if ( event->type() == QEvent::WindowActivate && isVisible() && !editorEngine->HasFailed() ) {
		Refresh();
	}
	return QDialog::event( event );
}

/*
================
idCommandSearch::eventFilter

These keys move through the list without leaving the search
================
*/
bool idCommandSearch::eventFilter( QObject *object, QEvent *event ) {
	if ( object == search && event->type() == QEvent::KeyPress ) {
		const int key = static_cast<QKeyEvent *>( event )->key();
		if ( key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown ) {
			QCoreApplication::sendEvent( list, event );
			return true;
		}
	}
	return QDialog::eventFilter( object, event );
}
