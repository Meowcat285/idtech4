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

#include <QtCore/QTimer>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/LevelCheckPanel.h"
#include "tools/editor/LevelEditor.h"

static const int CHECK_DELAY = 400;		// milliseconds without a change

/*
================
idCheckPanel::idCheckPanel
================
*/
idCheckPanel::idCheckPanel( idLevelEditor &levelEditor ) : editor( levelEditor ) {
	summary = new QLabel;
	summary->setTextFormat( Qt::PlainText );
	summary->setContentsMargins( 6, 3, 6, 3 );

	list = new QTreeWidget;
	list->setColumnCount( 2 );
	list->setHeaderLabels( { "Problem", "Where" } );
	list->setRootIsDecorated( false );
	list->setUniformRowHeights( true );
	list->setAllColumnsShowFocus( true );
	list->header()->setStretchLastSection( true );
	list->header()->resizeSection( 0, 460 );
	connect( list, &QTreeWidget::itemClicked, this, [this]( QTreeWidgetItem *item ) { Show( list->indexOfTopLevelItem( item ) ); } );
	connect( list, &QTreeWidget::itemActivated, this, [this]( QTreeWidgetItem *item ) { Show( list->indexOfTopLevelItem( item ) ); } );

	timer = new QTimer( this );
	timer->setSingleShot( true );
	connect( timer, &QTimer::timeout, this, [this]() { Check(); } );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 0 );
	layout->addWidget( summary );
	layout->addWidget( list, 1 );
	setMinimumHeight( 90 );
}

/*
================
idCheckPanel::LevelChanged
================
*/
void idCheckPanel::LevelChanged() {
	if ( isVisible() ) {
		timer->start( CHECK_DELAY );
	}
}

/*
================
idCheckPanel::showEvent
================
*/
void idCheckPanel::showEvent( QShowEvent *event ) {
	QWidget::showEvent( event );
	timer->start( 0 );
}

/*
================
idCheckPanel::Check
================
*/
void idCheckPanel::Check() {
	levelProblem_t	problem;
	const QString	current = list->currentItem() ? list->currentItem()->text( 0 ) + list->currentItem()->text( 1 ) : QString();
	int				numOpen = 0;

	timer->stop();
	const int num = editor.level->FindProblems();
	list->clear();
	for ( int i = 0; editor.level->GetProblem( i, problem ); i++ ) {
		QTreeWidgetItem *item = new QTreeWidgetItem( list, { QString::fromUtf8( problem.text ), QString::fromUtf8( problem.name ) } );
		numOpen += ( problem.kind == PROBLEM_OPEN );
		if ( !current.isEmpty() && item->text( 0 ) + item->text( 1 ) == current ) {
			list->setCurrentItem( item );
		}
	}
	const int numOthers = num - numOpen;
	QString text = numOthers == 0 ? QString( "No problems found" ) : numOthers == 1 ? QString( "1 problem" ) : QString( "%1 problems" ).arg( numOthers );
	if ( numOpen ) {
		text += QString( ", and %1 with open edges, which can be on purpose" ).arg( numOpen == 1 ? QString( "1 mesh" ) : QString( "%1 meshes" ).arg( numOpen ) );
	}
	summary->setText( text );
}

/*
================
idCheckPanel::NumProblems
================
*/
int idCheckPanel::NumProblems() const {
	return list->topLevelItemCount();
}

/*
================
idCheckPanel::Show
================
*/
void idCheckPanel::Show( int index ) {
	if ( index >= 0 ) {
		editor.ShowProblem( index );
	}
}
