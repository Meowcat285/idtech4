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

#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtGui/QFontDatabase>
#include <QtGui/QTextBlock>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/AssetPreview.h"
#include "tools/editor/Thumbnails.h"
#include "tools/style/EditorStyle.h"

// maps can be big, and nobody reads all of one here
static const int MAX_PREVIEW_TEXT	= 256 * 1024;

/*
================
idAssetPreview::idAssetPreview
================
*/
idAssetPreview::idAssetPreview() {
	title = new QLabel;
	title->setTextFormat( Qt::PlainText );
	title->setWordWrap( true );
	QFont font = title->font();
	font.setBold( true );
	title->setFont( font );
	details = new QLabel;
	details->setTextFormat( Qt::PlainText );
	details->setWordWrap( true );
	details->setTextInteractionFlags( Qt::TextSelectableByMouse );

	picture = new QLabel;
	picture->setAlignment( Qt::AlignCenter );
	picture->setMinimumSize( 80, 80 );
	// it follows the size of the dock, not the other way around
	picture->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Ignored );

	text = new QPlainTextEdit;
	text->setReadOnly( true );
	text->setLineWrapMode( QPlainTextEdit::NoWrap );
	text->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
	text->setTabStopDistance( 4 * QFontMetricsF( text->font() ).horizontalAdvance( ' ' ) );
	text->setAccessibleName( "Text" );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addWidget( title );
	layout->addWidget( details );
	layout->addWidget( picture, 1 );
	layout->addWidget( text, 1 );
	layout->addStretch( 0 );
	Show( NULL );
}

/*
================
idAssetPreview::Show
================
*/
void idAssetPreview::Show( const asset_t *asset ) {
	if ( !asset ) {
		shown.clear();
		image = QImage();
		title->setText( "Nothing selected" );
		details->clear();
		picture->hide();
		text->hide();
		return;
	}

	const QFileInfo info( asset->path );
	const QString now = asset->Key() + '\n' + QString::number( asset->line ) + '\n' + info.lastModified().toString( Qt::ISODateWithMs );
	if ( now == shown ) {
		return;
	}
	shown = now;

	image = idThumbnails::LoadPicture( *asset );
	QString size = QLocale().formattedDataSize( info.size() );
	if ( asset->kind == ASSET_IMAGE && !image.isNull() ) {
		size = QString( "%1 x %2, " ).arg( image.width() ).arg( image.height() ) + size;
	}
	title->setText( asset->name );
	if ( asset->kind == ASSET_DECL ) {
		details->setText( QString( "%1\n%2, line %3" ).arg( asset->type, asset->file ).arg( asset->line ) );
	} else {
		details->setText( QString( "%1\n%2\n%3" ).arg( asset->type, asset->file, size ) );
	}
	picture->setVisible( !image.isNull() );
	UpdatePicture();

	const bool hasText = asset->kind != ASSET_IMAGE && asset->kind != ASSET_AUDIO && asset->kind != ASSET_MODEL && asset->kind != ASSET_OTHER;
	text->setVisible( hasText );
	if ( hasText ) {
		ShowText( *asset );
	} else {
		text->clear();
	}
}

/*
================
idAssetPreview::ShowText
================
*/
void idAssetPreview::ShowText( const asset_t &asset ) {
	QFile file( asset.path );
	if ( !file.open( QIODevice::ReadOnly ) ) {
		text->setPlainText( file.errorString() );
		return;
	}
	// far enough to always have the decl
	QByteArray data;
	int line = 0;
	while ( !file.atEnd() && ( data.size() < MAX_PREVIEW_TEXT || line < asset.line + 200 ) ) {
		data += file.readLine( MAX_PREVIEW_TEXT );
		line++;
	}
	text->setPlainText( QString::fromUtf8( data ) + ( file.atEnd() ? "" : "\n..." ) );

	QList<QTextEdit::ExtraSelection> selections;
	if ( asset.line > 0 ) {
		QTextEdit::ExtraSelection selection;
		selection.cursor = QTextCursor( text->document()->findBlockByNumber( asset.line - 1 ) );
		selection.format.setBackground( idEditorStyle::Color( COLOR_ACCENT_INACTIVE ) );
		selection.format.setProperty( QTextFormat::FullWidthSelection, true );
		selections.append( selection );
	}
	text->setExtraSelections( selections );
	// without wrapping, the scroll bar counts lines
	text->verticalScrollBar()->setValue( qMax( 0, asset.line - 1 ) );
}

/*
================
idAssetPreview::UpdatePicture
================
*/
void idAssetPreview::UpdatePicture() {
	if ( image.isNull() ) {
		picture->clear();
		return;
	}
	const qreal	scale = devicePixelRatio();
	const QSize	space = picture->size() * scale;
	QSize		size = image.size();
	// small textures aren't blurred
	if ( size.width() > space.width() || size.height() > space.height() ) {
		size.scale( space, Qt::KeepAspectRatio );
	}
	QPixmap pixmap = QPixmap::fromImage( image.scaled( size.expandedTo( QSize( 1, 1 ) ), Qt::IgnoreAspectRatio, Qt::SmoothTransformation ) );
	pixmap.setDevicePixelRatio( scale );
	picture->setPixmap( pixmap );
}

/*
================
idAssetPreview::resizeEvent
================
*/
void idAssetPreview::resizeEvent( QResizeEvent *event ) {
	QWidget::resizeEvent( event );
	layout()->activate();
	UpdatePicture();
}
