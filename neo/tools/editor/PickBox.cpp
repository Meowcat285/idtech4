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

#include "tools/editor/EditorEngine.h"
#include "tools/editor/PickBox.h"
#include "tools/style/EditorStyle.h"

#include <algorithm>

static const char *	MADE_IN_SCRIPT	= "Script";
static const char *	MADE_IN_CPP		= "C++";

/*
================
SortRows

The ones from scripts first. The last column says where they are from
================
*/
static void SortRows( QList<QStringList> &rows ) {
	std::sort( rows.begin(), rows.end(), []( const QStringList &a, const QStringList &b ) {
		return a.last() != b.last() ? a.last() == MADE_IN_SCRIPT : a.first().compare( b.first(), Qt::CaseInsensitive ) < 0;
	} );
}

/*
================
idPickBox::idPickBox
================
*/
idPickBox::idPickBox() {
	setSizeAdjustPolicy( QComboBox::AdjustToMinimumContentsLengthWithIcon );
	setFocusPolicy( Qt::StrongFocus );
	addItem( QString() );
	setCurrentIndex( -1 );
}

/*
================
idPickBox::SetName
================
*/
void idPickBox::SetName( const QString &name ) {
	setItemText( 0, name );
	// without a name it shows the placeholder
	setCurrentIndex( name.isEmpty() ? -1 : 0 );
}

/*
================
idPickBox::showPopup
================
*/
void idPickBox::showPopup() {
	if ( popup ) {
		return;
	}
	popup = CreateList();
	popup->onPick = [this]( const QStringList &columns ) {
		if ( onPick ) {
			onPick( columns[ 0 ] );
		}
	};
	popup->Select( Name() );
	popup->ShowAt( this );
}

/*
================
idPickBox::hidePopup
================
*/
void idPickBox::hidePopup() {
	if ( popup ) {
		popup->close();
	}
	QComboBox::hidePopup();
}

/*
================
idPickBox::wheelEvent
================
*/
void idPickBox::wheelEvent( QWheelEvent *event ) {
	// scrolls the form
	event->ignore();
}

/*
================
idClassBox::idClassBox
================
*/
idClassBox::idClassBox() : known( true ) {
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
	SetName( name );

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
idClassBox::CreateList
================
*/
idListPopup *idClassBox::CreateList() {
	editorClass_t		entityClass;
	QList<QStringList>	rows;

	for ( int i = 0; editorEngine->GetEntityClass( i, entityClass ); i++ ) {
		rows.append( { QString::fromUtf8( entityClass.name ), QString::fromUtf8( entityClass.baseName ), entityClass.isScript ? MADE_IN_SCRIPT : MADE_IN_CPP } );
	}
	SortRows( rows );
	return new idListPopup( "Search classes", { "Class", "Inherits from", "Made in" }, { 185, 150 }, rows, this );
}

/*
================
idDeclTypeBox::idDeclTypeBox
================
*/
idDeclTypeBox::idDeclTypeBox() {
	setPlaceholderText( "Choose a type" );
}

/*
================
idDeclTypeBox::CreateList
================
*/
idListPopup *idDeclTypeBox::CreateList() {
	QList<QStringList> rows;

	for ( int i = 0; i < editorEngine->NumDeclTypes(); i++ ) {
		const char *type = editorEngine->GetDeclTypeName( i );
		if ( editorEngine->GetDeclFolder( type ) ) {
			rows.append( { QString::fromUtf8( type ), QString::fromUtf8( editorEngine->GetDeclTypeDescription( i ) ), editorEngine->IsScriptDeclType( i ) ? MADE_IN_SCRIPT : MADE_IN_CPP } );
		}
	}
	SortRows( rows );
	return new idListPopup( "Search types", { "Type", "Description", "Made in" }, { 130, 400 }, rows, this );
}
