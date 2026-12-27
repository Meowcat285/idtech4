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

#include "tools/editor/ClassBox.h"
#include "tools/editor/EditorEngine.h"
#include "tools/style/EditorStyle.h"

#include <algorithm>

static const int POPUP_WIDTH	= 420;
static const int POPUP_HEIGHT	= 360;

/*
================
idClassPopup::idClassPopup
================
*/
idClassPopup::idClassPopup( const QString &current, QWidget *parent ) : QFrame( parent, Qt::Popup ) {
	setAttribute( Qt::WA_DeleteOnClose );
	// so that another click on the box closes the list instead of opening it again
	setAttribute( Qt::WA_NoMouseReplay );
	setFrameShape( QFrame::StyledPanel );

	search = CreateSearchField( "Search classes" );
	search->installEventFilter( this );
	list = new QTreeWidget;
	list->setHeaderLabels( { "Class", "Inherits from", "Made in" } );
	list->setRootIsDecorated( false );
	list->setUniformRowHeights( true );
	list->setFocusPolicy( Qt::NoFocus );
	list->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	list->setAccessibleName( "Classes" );

	QTreeWidgetItem *		selected = NULL;
	editorClass_t			entityClass;
	QVector<QStringList>	classes;
	for ( int i = 0; editorEngine->GetEntityClass( i, entityClass ); i++ ) {
		classes.append( { QString::fromUtf8( entityClass.name ), QString::fromUtf8( entityClass.baseName ), entityClass.isScript ? "Script" : "C++" } );
	}
	std::sort( classes.begin(), classes.end(), []( const QStringList &a, const QStringList &b ) {
		// the ones from scripts first
		return a[2] != b[2] ? a[2] > b[2] : a[0].compare( b[0], Qt::CaseInsensitive ) < 0;
	} );
	for ( const QStringList &columns : classes ) {
		QTreeWidgetItem *item = new QTreeWidgetItem( list, columns );
		if ( columns[0] == current ) {
			selected = item;
		}
	}
	list->header()->setStretchLastSection( true );
	list->setColumnWidth( 0, 185 );
	list->setColumnWidth( 1, 150 );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 4, 4, 4, 4 );
	layout->addWidget( search );
	layout->addWidget( list, 1 );
	setFocusProxy( search );
	resize( POPUP_WIDTH, POPUP_HEIGHT );

	connect( search, &QLineEdit::textChanged, this, [this]() { Filter(); } );
	connect( list, &QTreeWidget::itemClicked, this, [this]() { PickCurrent(); } );
	if ( selected ) {
		list->setCurrentItem( selected );
		list->scrollToItem( selected, QAbstractItemView::PositionAtCenter );
	}
}

/*
================
idClassPopup::Filter
================
*/
void idClassPopup::Filter() {
	QTreeWidgetItem *	first = NULL;
	const QString		text = search->text().trimmed();

	for ( int i = 0; i < list->topLevelItemCount(); i++ ) {
		QTreeWidgetItem *item = list->topLevelItem( i );
		// the base class too, so that all kinds of movers can be found with the name of one
		const bool visible = item->text( 0 ).contains( text, Qt::CaseInsensitive ) || item->text( 1 ).contains( text, Qt::CaseInsensitive );
		item->setHidden( !visible );
		// a class with the name itself is more likely than one that inherits from it
		if ( visible && ( !first || ( item->text( 0 ).contains( text, Qt::CaseInsensitive ) && !first->text( 0 ).contains( text, Qt::CaseInsensitive ) ) ) ) {
			first = item;
		}
	}
	list->setCurrentItem( first );
}

/*
================
idClassPopup::PickCurrent
================
*/
void idClassPopup::PickCurrent() {
	const QTreeWidgetItem *item = list->currentItem();

	if ( !item || item->isHidden() ) {
		return;
	}
	const QString name = item->text( 0 );
	const auto pick = onPick;
	// the form with the box can be made again after this
	close();
	if ( pick ) {
		pick( name );
	}
}

/*
================
idClassPopup::eventFilter

The search keeps the focus, but moves through the list
================
*/
bool idClassPopup::eventFilter( QObject *object, QEvent *event ) {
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

/*
================
idClassBox::idClassBox
================
*/
idClassBox::idClassBox() : known( true ) {
	setSizeAdjustPolicy( QComboBox::AdjustToMinimumContentsLengthWithIcon );
	setFocusPolicy( Qt::StrongFocus );
	addItem( QString() );
}

/*
================
idClassBox::SetClass
================
*/
void idClassBox::SetClass( const QString &name ) {
	editorClass_t entityClass;

	known = name.isEmpty();
	for ( int i = 0; !known && editorEngine->GetEntityClass( i, entityClass ); i++ ) {
		known = ( name == QString::fromUtf8( entityClass.name ) );
	}
	setItemText( 0, name );

	QPalette red;
	if ( !known ) {
		red.setColor( QPalette::ButtonText, idEditorStyle::Color( COLOR_ERROR ) );
		red.setColor( QPalette::Text, idEditorStyle::Color( COLOR_ERROR ) );
	}
	setPalette( red );
	setToolTip( known ? QString() : QString( "There is no entity class with the name %1" ).arg( name ) );
}

/*
================
idClassBox::showPopup
================
*/
void idClassBox::showPopup() {
	if ( popup ) {
		return;
	}
	popup = new idClassPopup( itemText( 0 ), this );
	popup->onPick = onPick;

	// below the box, or above it if there isn't enough space
	const QRect available = screen()->availableGeometry();
	popup->resize( qMax( width(), POPUP_WIDTH ), POPUP_HEIGHT );
	QPoint position = mapToGlobal( QPoint( width() - popup->width(), height() ) );
	if ( position.y() + popup->height() > available.bottom() ) {
		position.setY( mapToGlobal( QPoint( 0, 0 ) ).y() - popup->height() );
	}
	position.setX( qBound( available.left(), position.x(), qMax( available.left(), available.right() - popup->width() ) ) );
	position.setY( qMax( available.top(), position.y() ) );
	popup->move( position );
	popup->show();
	popup->search->setFocus();
}

/*
================
idClassBox::hidePopup
================
*/
void idClassBox::hidePopup() {
	if ( popup ) {
		popup->close();
	}
	QComboBox::hidePopup();
}

/*
================
idClassBox::wheelEvent
================
*/
void idClassBox::wheelEvent( QWheelEvent *event ) {
	// scrolls the form
	event->ignore();
}
