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

#include <QtGui/QWheelEvent>

#include "tools/editor/ClassBox.h"
#include "tools/editor/EditorEngine.h"
#include "tools/style/EditorStyle.h"

#include <algorithm>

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
	editorClass_t		entityClass;
	QList<QStringList>	classes;

	if ( popup ) {
		return;
	}
	for ( int i = 0; editorEngine->GetEntityClass( i, entityClass ); i++ ) {
		classes.append( { QString::fromUtf8( entityClass.name ), QString::fromUtf8( entityClass.baseName ), entityClass.isScript ? "Script" : "C++" } );
	}
	std::sort( classes.begin(), classes.end(), []( const QStringList &a, const QStringList &b ) {
		// the ones from scripts first
		return a[2] != b[2] ? a[2] > b[2] : a[0].compare( b[0], Qt::CaseInsensitive ) < 0;
	} );
	popup = new idListPopup( "Search classes", { "Class", "Inherits from", "Made in" }, { 185, 150 }, classes, this );
	popup->onPick = [this]( const QStringList &columns ) {
		if ( onPick ) {
			onPick( columns[0] );
		}
	};
	popup->Select( itemText( 0 ) );
	popup->ShowAt( this );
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
