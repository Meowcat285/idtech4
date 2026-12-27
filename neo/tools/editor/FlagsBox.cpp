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

#include <QtCore/QRegularExpression>
#include <QtGui/QKeyEvent>
#include <QtGui/QScreen>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/FlagsBox.h"

static const int	POPUP_WIDTH	= 220;
static const int	MAX_ROWS	= 12;
// an empty value would be the default instead
static const char *	NO_FLAGS	= "none";

/*
================
idFlagsBox::idFlagsBox
================
*/
idFlagsBox::idFlagsBox( const QStringList &flags ) : options( flags ) {
	setSizeAdjustPolicy( QComboBox::AdjustToMinimumContentsLengthWithIcon );
	setFocusPolicy( Qt::StrongFocus );
	addItem( QString() );
}

/*
================
idFlagsBox::FindFlag
================
*/
int idFlagsBox::FindFlag( const QString &name ) const {
	for ( int i = 0; i < set.size(); i++ ) {
		if ( set[ i ].compare( name, Qt::CaseInsensitive ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
idFlagsBox::SetFlags
================
*/
void idFlagsBox::SetFlags( const QString &value ) {
	set.clear();
	for ( const QString &name : value.split( QRegularExpression( "[\\s,]+" ), Qt::SkipEmptyParts ) ) {
		if ( name.compare( NO_FLAGS, Qt::CaseInsensitive ) == 0 ) {
			set.clear();
		} else if ( FindFlag( name ) < 0 ) {
			set.append( name );
		}
	}
	setItemText( 0, set.isEmpty() ? value.trimmed() : set.join( ", " ) );
	UpdateList();
}

/*
================
idFlagsBox::Changed
================
*/
void idFlagsBox::Changed() {
	QStringList names;

	// always in the same order, with what isn't an option at the end
	for ( const QString &option : options ) {
		if ( FindFlag( option ) >= 0 ) {
			names.append( option );
		}
	}
	for ( const QString &name : set ) {
		if ( !options.contains( name, Qt::CaseInsensitive ) ) {
			names.append( name );
		}
	}
	const QString value = names.isEmpty() ? QString( NO_FLAGS ) : names.join( ' ' );
	SetFlags( value );
	if ( onEdited ) {
		onEdited( value );
	}
}

/*
================
idFlagsBox::Toggle
================
*/
void idFlagsBox::Toggle( QListWidgetItem *item ) {
	if ( !item ) {
		return;
	}
	const int index = FindFlag( item->text() );
	if ( index >= 0 ) {
		set.removeAt( index );
	} else {
		set.append( item->text() );
	}
	Changed();
}

/*
================
idFlagsBox::CheckAll
================
*/
void idFlagsBox::CheckAll( bool checked ) {
	set = checked ? options + set : QStringList();
	set.removeDuplicates();
	Changed();
}

/*
================
idFlagsBox::UpdateList
================
*/
void idFlagsBox::UpdateList() {
	for ( int i = 0; list && i < list->count(); i++ ) {
		list->item( i )->setCheckState( FindFlag( list->item( i )->text() ) >= 0 ? Qt::Checked : Qt::Unchecked );
	}
}

/*
================
idFlagsBox::showPopup
================
*/
void idFlagsBox::showPopup() {
	if ( popup ) {
		return;
	}
	popup = new QFrame( this, Qt::Popup );
	popup->setAttribute( Qt::WA_DeleteOnClose );
	// so that another click on the field closes the list instead of opening it again
	popup->setAttribute( Qt::WA_NoMouseReplay );
	popup->setFrameShape( QFrame::StyledPanel );

	list = new QListWidget;
	list->setAccessibleName( accessibleName() );
	list->setUniformItemSizes( true );
	list->installEventFilter( this );
	QStringList names = options;
	for ( const QString &name : set ) {
		if ( !options.contains( name, Qt::CaseInsensitive ) ) {
			names.append( name );
		}
	}
	for ( const QString &name : names ) {
		// a click anywhere in the row changes it, so the box doesn't do it by itself
		QListWidgetItem *item = new QListWidgetItem( name, list );
		item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsSelectable );
	}
	UpdateList();
	connect( list, &QListWidget::itemClicked, this, [this]( QListWidgetItem *item ) { Toggle( item ); } );

	QHBoxLayout *buttons = new QHBoxLayout;
	for ( const bool checked : { true, false } ) {
		QPushButton *button = new QPushButton( checked ? "Check all" : "Uncheck all" );
		button->setFocusPolicy( Qt::NoFocus );
		connect( button, &QPushButton::clicked, this, [this, checked]() { CheckAll( checked ); } );
		buttons->addWidget( button );
	}
	QVBoxLayout *layout = new QVBoxLayout( popup );
	layout->setContentsMargins( 4, 4, 4, 4 );
	layout->addWidget( list );
	layout->addLayout( buttons );
	list->setFixedHeight( qMin( int( names.size() ), MAX_ROWS ) * list->sizeHintForRow( 0 ) + 2 * list->frameWidth() );

	const QRect available = screen()->availableGeometry();
	popup->resize( qMax( width(), POPUP_WIDTH ), popup->sizeHint().height() );
	QPoint position = mapToGlobal( QPoint( 0, height() ) );
	if ( position.y() + popup->height() > available.bottom() ) {
		position.setY( mapToGlobal( QPoint( 0, 0 ) ).y() - popup->height() );
	}
	position.setX( qBound( available.left(), position.x(), qMax( available.left(), available.right() - popup->width() ) ) );
	position.setY( qMax( available.top(), position.y() ) );
	popup->move( position );
	popup->show();
	list->setCurrentRow( 0 );
	list->setFocus();
}

/*
================
idFlagsBox::hidePopup
================
*/
void idFlagsBox::hidePopup() {
	if ( popup ) {
		popup->close();
	}
	QComboBox::hidePopup();
}

/*
================
idFlagsBox::eventFilter
================
*/
bool idFlagsBox::eventFilter( QObject *object, QEvent *event ) {
	if ( object == list && event->type() == QEvent::KeyPress ) {
		switch ( static_cast<QKeyEvent *>( event )->key() ) {
			case Qt::Key_Space:
				Toggle( list->currentItem() );
				return true;
			case Qt::Key_Return:
			case Qt::Key_Enter:
				hidePopup();
				return true;
			default:
				break;
		}
	}
	return QComboBox::eventFilter( object, event );
}

/*
================
idFlagsBox::wheelEvent
================
*/
void idFlagsBox::wheelEvent( QWheelEvent *event ) {
	// scrolls the form
	event->ignore();
}
