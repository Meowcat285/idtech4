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
#include <QtGui/QKeyEvent>
#include <QtGui/QScreen>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/ListPopup.h"
#include "tools/style/EditorStyle.h"

static const int POPUP_WIDTH	= 420;
static const int LAST_WIDTH		= 85;		// of the last column, with the scroll bar
static const int POPUP_HEIGHT	= 360;

/*
================
idListPopup::idListPopup
================
*/
idListPopup::idListPopup( const QString &hint, const QStringList &headers, const QList<int> &widths, const QList<QStringList> &rows, QWidget *parent ) : QFrame( parent, Qt::Popup ) {
	setAttribute( Qt::WA_DeleteOnClose );
	// so that another click on the button closes the list instead of opening it again
	setAttribute( Qt::WA_NoMouseReplay );
	setFrameShape( QFrame::StyledPanel );

	search = CreateSearchField( hint );
	search->installEventFilter( this );
	list = new QTreeWidget;
	list->setHeaderLabels( headers );
	list->setRootIsDecorated( false );
	list->setUniformRowHeights( true );
	list->setFocusPolicy( Qt::NoFocus );
	list->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	list->setAccessibleName( hint );

	QList<QTreeWidgetItem *> items;
	for ( const QStringList &columns : rows ) {
		QTreeWidgetItem *item = new QTreeWidgetItem( columns );
		for ( int i = 0; i < columns.size(); i++ ) {
			// it can be too long for the column
			item->setToolTip( i, columns[ i ] );
		}
		items.append( item );
	}
	list->addTopLevelItems( items );
	int width = LAST_WIDTH;
	for ( int i = 0; i < widths.size(); i++ ) {
		list->setColumnWidth( i, widths[ i ] );
		width += widths[ i ];
	}

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 4, 4, 4, 4 );
	layout->addWidget( search );
	layout->addWidget( list, 1 );
	setFocusProxy( search );
	resize( qMax( width, POPUP_WIDTH ), POPUP_HEIGHT );

	connect( search, &QLineEdit::textChanged, this, [this]() { Filter(); } );
	connect( list, &QTreeWidget::itemClicked, this, [this]() { PickCurrent(); } );
}

/*
================
idListPopup::Select
================
*/
void idListPopup::Select( const QString &name ) {
	const QList<QTreeWidgetItem *> found = list->findItems( name, Qt::MatchExactly | Qt::MatchCaseSensitive );

	if ( !found.isEmpty() ) {
		list->setCurrentItem( found.first() );
		list->scrollToItem( found.first(), QAbstractItemView::PositionAtCenter );
	}
}

/*
================
idListPopup::ShowAt
================
*/
void idListPopup::ShowAt( const QWidget *anchor ) {
	const QRect available = anchor->screen()->availableGeometry();

	resize( qMin( qMax( anchor->width(), width() ), available.width() ), POPUP_HEIGHT );
	QPoint position = anchor->mapToGlobal( QPoint( 0, anchor->height() ) );
	if ( position.y() + height() > available.bottom() ) {
		position.setY( anchor->mapToGlobal( QPoint( 0, 0 ) ).y() - height() );
	}
	position.setX( qBound( available.left(), position.x(), qMax( available.left(), available.right() - width() ) ) );
	position.setY( qMax( available.top(), position.y() ) );
	move( position );
	show();
	search->setFocus();
}

/*
================
idListPopup::Filter
================
*/
void idListPopup::Filter() {
	QTreeWidgetItem *	best = NULL;
	int					bestScore = 0;
	const QString		text = search->text().trimmed();

	for ( int i = 0; i < list->topLevelItemCount(); i++ ) {
		QTreeWidgetItem *	item = list->topLevelItem( i );
		const QString		name = item->text( 0 );
		// the second column too, so that classes can be found with the one that they inherit from, and types with what they are for
		const int			score = name.compare( text, Qt::CaseInsensitive ) == 0 ? 4 : name.startsWith( text, Qt::CaseInsensitive ) ? 3 : name.contains( text, Qt::CaseInsensitive ) ? 2 :
									item->text( 1 ).contains( text, Qt::CaseInsensitive ) ? 1 : 0;
		item->setHidden( score == 0 );
		if ( score > bestScore ) {
			best = item;
			bestScore = score;
		}
	}
	list->setCurrentItem( best );
}

/*
================
idListPopup::PickCurrent
================
*/
void idListPopup::PickCurrent() {
	const QTreeWidgetItem *item = list->currentItem();

	if ( !item || item->isHidden() ) {
		return;
	}
	QStringList columns;
	for ( int i = 0; i < list->columnCount(); i++ ) {
		columns.append( item->text( i ) );
	}
	const auto pick = onPick;
	// what opened the list can be gone after this
	close();
	if ( pick ) {
		pick( columns );
	}
}

/*
================
idListPopup::eventFilter

The search keeps the focus, but moves through the list
================
*/
bool idListPopup::eventFilter( QObject *object, QEvent *event ) {
	if ( object == search && event->type() == QEvent::KeyPress ) {
		switch ( static_cast<QKeyEvent *>( event )->key() ) {
			case Qt::Key_Up:
			case Qt::Key_Down:
			case Qt::Key_PageUp:
			case Qt::Key_PageDown:
				QCoreApplication::sendEvent( list, event );
				return true;
			case Qt::Key_Return:
			case Qt::Key_Enter:
				PickCurrent();
				return true;
			default:
				break;
		}
	}
	return QFrame::eventFilter( object, event );
}
