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

#include <QtCore/QElapsedTimer>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include "tools/editor/EditorEngine.h"
#include "tools/editor/Thumbnails.h"
#include "tools/style/EditorStyle.h"

// milliseconds of loading before the editor reacts to the user again
static const int LOAD_TIME	= 15;

/*
================
PictureIcon

Views tint icons in selected rows, unless there is a picture for that
================
*/
static QIcon PictureIcon( const QPixmap &picture ) {
	QIcon icon( picture );
	icon.addPixmap( picture, QIcon::Selected );
	return icon;
}

/*
================
idThumbnails::idThumbnails
================
*/
idThumbnails::idThumbnails() {
	timer.setInterval( 0 );
	QObject::connect( &timer, &QTimer::timeout, &timer, [this]() { LoadNext(); } );
}

/*
================
idThumbnails::Clear
================
*/
void idThumbnails::Clear() {
	pictures.clear();
	queue.clear();
	timer.stop();
}

/*
================
idThumbnails::Get
================
*/
QIcon idThumbnails::Get( const asset_t &asset ) {
	const bool hasPicture = asset.kind == ASSET_IMAGE || ( asset.kind == ASSET_DECL && asset.type == "material" );

	if ( hasPicture ) {
		const auto picture = pictures.constFind( asset.Key() );
		if ( picture == pictures.constEnd() ) {
			pictures.insert( asset.Key(), QIcon() );
			queue.append( asset );
			timer.start();
		} else if ( !picture->isNull() ) {
			return *picture;
		}
	}
	return Card( asset );
}

/*
================
idThumbnails::LoadNext
================
*/
void idThumbnails::LoadNext() {
	QElapsedTimer time;

	time.start();
	while ( !queue.isEmpty() && time.elapsed() < LOAD_TIME ) {
		// the last ones that were asked for are the ones that are visible now
		const asset_t asset = queue.takeLast();
		const QImage image = LoadPicture( asset );
		if ( image.isNull() ) {
			continue;
		}
		QPixmap picture( THUMBNAIL_SIZE, THUMBNAIL_SIZE );
		picture.fill( idEditorStyle::Color( COLOR_VIEW ).darker( 130 ) );
		QPainter painter( &picture );
		painter.setRenderHint( QPainter::SmoothPixmapTransform );
		QRect rect( QPoint(), image.size().scaled( picture.size(), Qt::KeepAspectRatio ) );
		rect.moveCenter( picture.rect().center() );
		painter.drawImage( rect, image );
		painter.end();
		pictures.insert( asset.Key(), PictureIcon( picture ) );
	}
	if ( queue.isEmpty() ) {
		timer.stop();
	}
	if ( onLoaded ) {
		onLoaded();
	}
}

/*
================
idThumbnails::LoadPicture
================
*/
QImage idThumbnails::LoadPicture( const asset_t &asset ) {
	QByteArray	name;
	int			width, height;

	if ( asset.kind == ASSET_IMAGE ) {
		// the engine doesn't read these
		if ( asset.file.endsWith( ".png", Qt::CaseInsensitive ) ) {
			return QImage( asset.path );
		}
		name = '"' + asset.file.toUtf8() + '"';
	} else if ( asset.kind == ASSET_DECL && asset.type == "material" ) {
		name = editorEngine->GetMaterialImage( asset.name.toUtf8() );
	}
	if ( name.isEmpty() ) {
		return QImage();
	}

	unsigned char *pixels = editorEngine->ReadImage( name, width, height );
	if ( !pixels ) {
		return QImage();
	}
	// the alpha of a material is rarely about transparency
	const QImage::Format format = ( asset.kind == ASSET_IMAGE ) ? QImage::Format_RGBA8888 : QImage::Format_RGBX8888;
	QImage image = QImage( pixels, width, height, width * 4, format ).copy();
	if ( format == QImage::Format_RGBX8888 ) {
		image = image.convertToFormat( QImage::Format_RGB888 );
	}
	editorEngine->FreeImage( pixels );
	return image;
}

/*
================
TypeColor

Decl types that scripts add get a color too, which is always the same for a name
================
*/
static QColor TypeColor( const QString &type ) {
	int hue = 0;

	for ( const QChar &c : type ) {
		hue = ( hue * 31 + c.unicode() ) % 360;
	}
	return QColor::fromHsl( hue, 110, 125 );
}

/*
================
idThumbnails::Card
================
*/
QIcon idThumbnails::Card( const asset_t &asset ) {
	const auto card = cards.constFind( asset.type );
	if ( card != cards.constEnd() ) {
		return *card;
	}

	const QColor	color = TypeColor( asset.type );
	const int		size = THUMBNAIL_SIZE;
	QPixmap			picture( size, size );
	QPainter		painter( &picture );
	QLinearGradient	gradient( 0, 0, 0, size );

	gradient.setColorAt( 0.0, color.darker( 200 ) );
	gradient.setColorAt( 1.0, color.darker( 320 ) );
	painter.fillRect( picture.rect(), gradient );
	painter.fillRect( 0, size - 20, size, 20, color );

	// the type has to be readable at a size of 64 pixels too
	QFont font = painter.font();
	font.setBold( true );
	int pixels = 72;
	do {
		pixels -= 2;
		font.setPixelSize( pixels );
	} while ( pixels > 20 && QFontMetrics( font ).horizontalAdvance( asset.type ) > size - 24 );
	painter.setFont( font );
	painter.setPen( Qt::white );
	painter.drawText( QRect( 0, 0, size, size - 20 ), Qt::AlignCenter, asset.type );
	painter.end();

	const QIcon icon = PictureIcon( picture );
	cards.insert( asset.type, icon );
	return icon;
}

/*
================
idThumbnails::Folder
================
*/
QIcon idThumbnails::Folder() {
	static QIcon icon;

	if ( icon.isNull() ) {
		const int	size = THUMBNAIL_SIZE;
		QPixmap		picture( size, size );
		picture.fill( Qt::transparent );
		QPainter painter( &picture );
		painter.setRenderHint( QPainter::Antialiasing );
		const QColor color( 196, 154, 92 );
		painter.setPen( Qt::NoPen );
		painter.setBrush( color.darker( 135 ) );
		painter.drawRoundedRect( QRect( 24, 52, 96, 60 ), 10, 10 );
		painter.drawRoundedRect( QRect( 24, 72, 208, 130 ), 10, 10 );
		painter.setBrush( color );
		painter.drawRoundedRect( QRect( 24, 92, 208, 120 ), 10, 10 );
		painter.end();
		icon = PictureIcon( picture );
	}
	return icon;
}
