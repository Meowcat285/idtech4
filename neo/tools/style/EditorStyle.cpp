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

#include <QtCore/QtMath>
#include <QtGui/QMouseEvent>
#include <QtGui/QIconEngine>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QStyleHints>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QStyleOption>
#include <QtWidgets/QToolTip>

#include "tools/style/EditorStyle.h"

static const QRgb editorColors[NUM_EDITORCOLORS] = {
	0xff4e4f51,		// COLOR_WINDOW
	0xff2e2f31,		// COLOR_VIEW
	0xff343537,		// COLOR_VIEW_ALTERNATE
	0xff636467,		// COLOR_FIELD
	0xff545557,		// COLOR_FIELD_DISABLED
	0xff6d6e71,		// COLOR_BUTTON_TOP
	0xff595a5d,		// COLOR_BUTTON_BOTTOM
	0xff7f8083,		// COLOR_BUTTON_EDGE
	0xff353638,		// COLOR_BORDER
	0xff414244,		// COLOR_TITLE
	0xfff2f2f2,		// COLOR_TEXT
	0xffb4b5b8,		// COLOR_TEXT_FAINT
	0xff8e8f92,		// COLOR_TEXT_DISABLED
	0xffc2570c,		// COLOR_ACCENT
	0xff80502f,		// COLOR_ACCENT_INACTIVE
	0xffffa35c,		// COLOR_ACCENT_BRIGHT
	0xfff2cf4a,		// COLOR_WARNING
	0xffff8a80,		// COLOR_ERROR
};

/*
===============================================================================

	Drawing helpers

===============================================================================
*/

/*
================
DrawBox

A rounded rectangle with a line of one pixel around it
================
*/
static void DrawBox( QPainter *painter, const QRect &rect, const QBrush &fill, const QColor &border, qreal radius = 2.0 ) {
	painter->save();
	painter->setRenderHint( QPainter::Antialiasing );
	painter->setPen( border );
	painter->setBrush( fill );
	painter->drawRoundedRect( QRectF( rect ).adjusted( 0.5, 0.5, -0.5, -0.5 ), radius, radius );
	painter->restore();
}

/*
================
DrawButton
================
*/
static void DrawButton( QPainter *painter, const QRect &rect, QStyle::State state, bool isDefault = false ) {
	const bool	enabled = state & QStyle::State_Enabled;
	const bool	down = state & ( QStyle::State_Sunken | QStyle::State_On );
	QColor		top = idEditorStyle::Color( COLOR_BUTTON_TOP );
	QColor		bottom = idEditorStyle::Color( COLOR_BUTTON_BOTTOM );
	QColor		edge = idEditorStyle::Color( COLOR_BUTTON_EDGE );
	QColor		border = idEditorStyle::Color( COLOR_BORDER );

	if ( !enabled ) {
		top = bottom = edge = idEditorStyle::Color( COLOR_FIELD_DISABLED );
	} else {
		if ( isDefault ) {
			top = idEditorStyle::Color( COLOR_ACCENT );
			bottom = top.darker( 115 );
			edge = top.lighter( 125 );
		}
		if ( down ) {
			top = edge = isDefault ? bottom.darker( 110 ) : idEditorStyle::Color( COLOR_TITLE );
			bottom = top;
		} else if ( state & QStyle::State_MouseOver ) {
			top = top.lighter( 108 );
			bottom = bottom.lighter( 108 );
		}
		if ( state & QStyle::State_HasFocus ) {
			border = idEditorStyle::Color( COLOR_ACCENT_BRIGHT );
		}
	}

	QLinearGradient gradient( rect.topLeft(), rect.bottomLeft() );
	gradient.setColorAt( 0.0, top );
	gradient.setColorAt( 1.0, bottom );
	DrawBox( painter, rect, gradient, border );
	painter->fillRect( rect.adjusted( 2, 1, -2, 1 - rect.height() + 1 ), edge );
}

/*
================
DrawField
================
*/
static void DrawField( QPainter *painter, const QRect &rect, QStyle::State state ) {
	const bool enabled = state & QStyle::State_Enabled;
	const bool focus = enabled && ( state & QStyle::State_HasFocus );
	DrawBox( painter, rect, idEditorStyle::Color( enabled ? COLOR_FIELD : COLOR_FIELD_DISABLED ),
				idEditorStyle::Color( focus ? COLOR_ACCENT_BRIGHT : COLOR_BORDER ) );
}

/*
================
DrawArrow

A small triangle in the middle of the rectangle
================
*/
static void DrawArrow( QPainter *painter, const QRect &rect, Qt::ArrowType type, bool enabled ) {
	const qreal	size = qMin( 3.5, qMin( rect.width(), rect.height() ) * 0.4 );
	QPolygonF	arrow;

	arrow << QPointF( -size, -size * 0.55 ) << QPointF( size, -size * 0.55 ) << QPointF( 0.0, size * 0.65 );
	painter->save();
	painter->setRenderHint( QPainter::Antialiasing );
	painter->translate( QRectF( rect ).center() );
	switch ( type ) {
		case Qt::UpArrow:		painter->rotate( 180.0 ); break;
		case Qt::LeftArrow:		painter->rotate( 90.0 ); break;
		case Qt::RightArrow:	painter->rotate( -90.0 ); break;
		default:				break;
	}
	painter->setPen( Qt::NoPen );
	painter->setBrush( idEditorStyle::Color( enabled ? COLOR_TEXT : COLOR_TEXT_DISABLED ) );
	painter->drawPolygon( arrow );
	painter->restore();
}

/*
===============================================================================

	idEditorIconEngine

	Draws the icons from lines on a grid of 16 x 16, so they are sharp on every
	screen and no image files or Qt's SVG module are needed.

===============================================================================
*/

class idEditorIconEngine : public QIconEngine {
public:
	explicit				idEditorIconEngine( editorIcon_t editorIcon ) : icon( editorIcon ) {}

	virtual void			paint( QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state ) override;
	virtual QPixmap			pixmap( const QSize &size, QIcon::Mode mode, QIcon::State state ) override;
	virtual QIconEngine *	clone() const override { return new idEditorIconEngine( icon ); }

private:
	editorIcon_t			icon;

	void					AddLines( QPainterPath &path ) const;
};

/*
================
idEditorIconEngine::AddLines
================
*/
void idEditorIconEngine::AddLines( QPainterPath &path ) const {
	const auto line = [&path]( std::initializer_list<QPointF> points ) {
		path.moveTo( *points.begin() );
		for ( const QPointF &point : points ) {
			path.lineTo( point );
		}
	};

	switch ( icon ) {
		case ICON_NEW:
			line( { { 9, 2 }, { 3.5, 2 }, { 3.5, 14 }, { 12.5, 14 }, { 12.5, 5.5 }, { 9, 2 }, { 9, 5.5 }, { 12.5, 5.5 } } );
			break;
		case ICON_OPEN:
			line( { { 4, 13 }, { 2, 13 }, { 2, 3.5 }, { 6, 3.5 }, { 7.5, 5 }, { 12.5, 5 }, { 12.5, 7 } } );
			line( { { 2, 13 }, { 4.5, 7 }, { 14.5, 7 }, { 12, 13 }, { 2, 13 } } );
			break;
		case ICON_SAVE:
			line( { { 2.5, 2.5 }, { 11.5, 2.5 }, { 13.5, 4.5 }, { 13.5, 13.5 }, { 2.5, 13.5 }, { 2.5, 2.5 } } );
			line( { { 5, 2.5 }, { 5, 6 }, { 10.5, 6 }, { 10.5, 2.5 } } );
			line( { { 4.5, 13.5 }, { 4.5, 9 }, { 11.5, 9 }, { 11.5, 13.5 } } );
			break;
		case ICON_FOLDER:
			line( { { 2, 13 }, { 2, 3.5 }, { 6, 3.5 }, { 7.5, 5.5 }, { 14, 5.5 }, { 14, 13 }, { 2, 13 } } );
			break;
		case ICON_SEARCH:
			path.addEllipse( QPointF( 6.5, 6.5 ), 4.0, 4.0 );
			line( { { 9.5, 9.5 }, { 13.5, 13.5 } } );
			break;
		case ICON_SETTINGS:
			// three sliders
			line( { { 2, 4 }, { 8, 4 } } );
			line( { { 12, 4 }, { 14, 4 } } );
			path.addEllipse( QPointF( 10, 4 ), 1.7, 1.7 );
			line( { { 2, 8 }, { 4, 8 } } );
			line( { { 8, 8 }, { 14, 8 } } );
			path.addEllipse( QPointF( 6, 8 ), 1.7, 1.7 );
			line( { { 2, 12 }, { 9, 12 } } );
			line( { { 13, 12 }, { 14, 12 } } );
			path.addEllipse( QPointF( 11, 12 ), 1.7, 1.7 );
			break;
		case ICON_ADD:
			line( { { 8, 3 }, { 8, 13 } } );
			line( { { 3, 8 }, { 13, 8 } } );
			break;
		case ICON_REMOVE:
			line( { { 3, 8 }, { 13, 8 } } );
			break;
		case ICON_CLOSE:
			line( { { 4, 4 }, { 12, 12 } } );
			line( { { 12, 4 }, { 4, 12 } } );
			break;
		case ICON_UNDOCK:
			line( { { 6, 5 }, { 6, 3 }, { 13, 3 }, { 13, 10 }, { 11, 10 } } );
			path.addRect( 3, 6, 7, 7 );
			break;
		case ICON_BACK:
			line( { { 7, 3.5 }, { 2.5, 8 }, { 7, 12.5 } } );
			line( { { 2.5, 8 }, { 13.5, 8 } } );
			break;
		case ICON_FORWARD:
			line( { { 9, 3.5 }, { 13.5, 8 }, { 9, 12.5 } } );
			line( { { 13.5, 8 }, { 2.5, 8 } } );
			break;
		case ICON_UP:
			line( { { 3.5, 7 }, { 8, 2.5 }, { 12.5, 7 } } );
			line( { { 8, 2.5 }, { 8, 13.5 } } );
			break;
		case ICON_DOWN:
			line( { { 3.5, 9 }, { 8, 13.5 }, { 12.5, 9 } } );
			line( { { 8, 13.5 }, { 8, 2.5 } } );
			break;
		case ICON_UNDO:
			line( { { 5.5, 2.5 }, { 2.5, 5.5 }, { 5.5, 8.5 } } );
			path.moveTo( 2.5, 5.5 );
			path.lineTo( 9.5, 5.5 );
			path.arcTo( QRectF( 5.5, 5.5, 8, 8 ), 90, -180 );
			path.lineTo( 6, 13.5 );
			break;
		case ICON_REDO:
			line( { { 10.5, 2.5 }, { 13.5, 5.5 }, { 10.5, 8.5 } } );
			path.moveTo( 13.5, 5.5 );
			path.lineTo( 6.5, 5.5 );
			path.arcTo( QRectF( 2.5, 5.5, 8, 8 ), 90, 180 );
			path.lineTo( 10, 13.5 );
			break;
		case ICON_PLAY:
			line( { { 4.5, 2.5 }, { 13, 8 }, { 4.5, 13.5 }, { 4.5, 2.5 } } );
			break;
		case ICON_EXPORT:
			line( { { 5, 6 }, { 2.5, 6 }, { 2.5, 13.5 }, { 13.5, 13.5 }, { 13.5, 6 }, { 11, 6 } } );
			line( { { 8, 10 }, { 8, 2 } } );
			line( { { 5, 5 }, { 8, 2 }, { 11, 5 } } );
			break;
		case ICON_LIST:
			for ( int y = 4; y <= 12; y += 4 ) {
				line( { { 2.5, (qreal)y }, { 3.5, (qreal)y } } );
				line( { { 6, (qreal)y }, { 13.5, (qreal)y } } );
			}
			break;
		case ICON_GRID:
			path.addRect( 2.5, 2.5, 4, 4 );
			path.addRect( 9.5, 2.5, 4, 4 );
			path.addRect( 2.5, 9.5, 4, 4 );
			path.addRect( 9.5, 9.5, 4, 4 );
			break;
		case ICON_SAVE_ALL:
			line( { { 5.5, 2.5 }, { 12.5, 2.5 }, { 13.5, 3.5 }, { 13.5, 10.5 }, { 5.5, 10.5 }, { 5.5, 2.5 } } );
			line( { { 7.5, 2.5 }, { 7.5, 5 }, { 11.5, 5 }, { 11.5, 2.5 } } );
			line( { { 2.5, 5.5 }, { 2.5, 13.5 }, { 10.5, 13.5 } } );
			break;
		case ICON_BROWSER:
			// a window with a tree and an asset
			path.addRect( 2, 2.5, 12, 11 );
			line( { { 6, 2.5 }, { 6, 13.5 } } );
			path.addRect( 8.5, 5.5, 3, 3 );
			line( { { 8.5, 11 }, { 11.5, 11 } } );
			break;
		case ICON_LOCKED:
		case ICON_UNLOCKED:
			path.addRect( 3.5, 7.5, 9, 6 );
			path.moveTo( 5.5, 7.5 );
			path.lineTo( 5.5, 5 );
			path.arcTo( QRectF( 5.5, 2.5, 5, 5 ), 180, icon == ICON_LOCKED ? -180 : -140 );
			if ( icon == ICON_LOCKED ) {
				path.lineTo( 10.5, 7.5 );
			}
			break;
		case ICON_MENU:
			for ( int y = 4; y <= 12; y += 4 ) {
				line( { { 2.5, (qreal)y }, { 13.5, (qreal)y } } );
			}
			break;
		case ICON_EDIT:
			line( { { 3, 13 }, { 3.8, 9.8 }, { 11, 2.6 }, { 13.4, 5 }, { 6.2, 12.2 }, { 3, 13 } } );
			line( { { 9.2, 4.4 }, { 11.6, 6.8 } } );
			break;
		case ICON_CLEAR:
			// an eraser
			line( { { 2.5, 9.5 }, { 9, 3 }, { 13, 7 }, { 6.5, 13.5 }, { 2.5, 9.5 } } );
			line( { { 5.6, 6.4 }, { 9.6, 10.4 } } );
			line( { { 6.5, 13.5 }, { 13.5, 13.5 } } );
			break;
		case ICON_VISIBLE:
		case ICON_HIDDEN:
			// an eye
			path.moveTo( 1.5, 8 );
			path.quadTo( 8, 0.5, 14.5, 8 );
			path.quadTo( 8, 15.5, 1.5, 8 );
			path.addEllipse( QPointF( 8, 8 ), 2.0, 2.0 );
			if ( icon == ICON_HIDDEN ) {
				line( { { 3, 13.5 }, { 13, 2.5 } } );
			}
			break;
		case ICON_FAVORITE:
			path.moveTo( 8, 13.5 );
			path.cubicTo( 1, 8.5, 1.5, 3, 5, 3 );
			path.cubicTo( 6.7, 3, 7.6, 4, 8, 5 );
			path.cubicTo( 8.4, 4, 9.3, 3, 11, 3 );
			path.cubicTo( 14.5, 3, 15, 8.5, 8, 13.5 );
			break;
		default:
			break;
	}
}

/*
================
idEditorIconEngine::paint
================
*/
void idEditorIconEngine::paint( QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state ) {
	const qreal		scale = qMin( rect.width(), rect.height() ) / 16.0;
	QPainterPath	path;

	AddLines( path );
	painter->save();
	painter->setRenderHint( QPainter::Antialiasing );
	painter->translate( rect.x() + ( rect.width() - 16.0 * scale ) * 0.5, rect.y() + ( rect.height() - 16.0 * scale ) * 0.5 );
	painter->scale( scale, scale );
	painter->setPen( QPen( idEditorStyle::Color( mode == QIcon::Disabled ? COLOR_TEXT_DISABLED : COLOR_TEXT ), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
	painter->setBrush( Qt::NoBrush );
	painter->drawPath( path );
	painter->restore();
}

/*
================
idEditorIconEngine::pixmap
================
*/
QPixmap idEditorIconEngine::pixmap( const QSize &size, QIcon::Mode mode, QIcon::State state ) {
	QPixmap result( size );
	result.fill( Qt::transparent );
	QPainter painter( &result );
	paint( &painter, QRect( QPoint( 0, 0 ), size ), mode, state );
	return result;
}

/*
===============================================================================

	idEditorStyle

===============================================================================
*/

/*
================
idEditorStyle::idEditorStyle
================
*/
idEditorStyle::idEditorStyle() : QProxyStyle( "Fusion" ) {
}

/*
================
idEditorStyle::Apply
================
*/
void idEditorStyle::Apply( QApplication &app ) {
#if QT_VERSION >= QT_VERSION_CHECK( 6, 8, 0 )
	// the system draws the title bars, and on macOS the menus and file dialogs
	app.styleHints()->setColorScheme( Qt::ColorScheme::Dark );
#endif
	idEditorStyle *style = new idEditorStyle;
	app.setStyle( style );
	app.setPalette( style->standardPalette() );
	QToolTip::setPalette( style->standardPalette() );
}

/*
================
idEditorStyle::Color
================
*/
QColor idEditorStyle::Color( editorColor_t color ) {
	return QColor::fromRgb( editorColors[ color ] );
}

/*
================
idEditorStyle::Icon
================
*/
QIcon idEditorStyle::Icon( editorIcon_t icon ) {
	return QIcon( new idEditorIconEngine( icon ) );
}

/*
================
idEditorStyle::standardPalette
================
*/
QPalette idEditorStyle::standardPalette() const {
	QPalette palette( Color( COLOR_TEXT ), Color( COLOR_WINDOW ) );

	palette.setColor( QPalette::Base, Color( COLOR_VIEW ) );
	palette.setColor( QPalette::AlternateBase, Color( COLOR_VIEW_ALTERNATE ) );
	palette.setColor( QPalette::Button, Color( COLOR_BUTTON_BOTTOM ) );
	palette.setColor( QPalette::Light, Color( COLOR_BUTTON_EDGE ) );
	palette.setColor( QPalette::Midlight, Color( COLOR_BUTTON_TOP ) );
	palette.setColor( QPalette::Mid, Color( COLOR_TITLE ) );
	palette.setColor( QPalette::Dark, Color( COLOR_BORDER ) );
	palette.setColor( QPalette::Shadow, Color( COLOR_VIEW ) );
	palette.setColor( QPalette::Text, Color( COLOR_TEXT ) );
	palette.setColor( QPalette::ButtonText, Color( COLOR_TEXT ) );
	palette.setColor( QPalette::BrightText, Qt::white );
	palette.setColor( QPalette::PlaceholderText, Color( COLOR_TEXT_FAINT ) );
	palette.setColor( QPalette::ToolTipBase, Color( COLOR_TITLE ) );
	palette.setColor( QPalette::ToolTipText, Color( COLOR_TEXT ) );
	palette.setColor( QPalette::Highlight, Color( COLOR_ACCENT ) );
	palette.setColor( QPalette::Inactive, QPalette::Highlight, Color( COLOR_ACCENT_INACTIVE ) );
	palette.setColor( QPalette::HighlightedText, Qt::white );
	palette.setColor( QPalette::Link, Color( COLOR_ACCENT_BRIGHT ) );
	palette.setColor( QPalette::LinkVisited, Color( COLOR_ACCENT_BRIGHT ) );
	for ( const QPalette::ColorRole role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText, QPalette::PlaceholderText } ) {
		palette.setColor( QPalette::Disabled, role, Color( COLOR_TEXT_DISABLED ) );
	}
	palette.setColor( QPalette::Disabled, QPalette::Highlight, Color( COLOR_FIELD_DISABLED ) );
	return palette;
}

/*
================
idEditorStyle::polish
================
*/
void idEditorStyle::polish( QWidget *widget ) {
	QProxyStyle::polish( widget );
	// so that these are drawn again when the mouse enters or leaves them
	if ( qobject_cast<QAbstractItemView *>( widget ) ) {
		static_cast<QAbstractItemView *>( widget )->viewport()->setAttribute( Qt::WA_Hover );
	}
}

/*
================
idEditorStyle::drawPrimitive
================
*/
void idEditorStyle::drawPrimitive( PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget ) const {
	const bool enabled = option->state & State_Enabled;

	switch ( element ) {
		case PE_PanelLineEdit: {
			const QStyleOptionFrame *frame = qstyleoption_cast<const QStyleOptionFrame *>( option );
			if ( frame && frame->lineWidth > 0 ) {
				DrawField( painter, option->rect, option->state );
			} else if ( !widget || !( qobject_cast<const QComboBox *>( widget->parentWidget() ) || qobject_cast<const QAbstractSpinBox *>( widget->parentWidget() ) ) ) {
				// for example the editor of a row in a list
				painter->fillRect( option->rect, Color( COLOR_FIELD ) );
			}
			return;
		}
		case PE_FrameLineEdit:
			return;		// PE_PanelLineEdit draws both
		case PE_PanelButtonCommand: {
			const QStyleOptionButton *button = qstyleoption_cast<const QStyleOptionButton *>( option );
			if ( button && ( button->features & QStyleOptionButton::Flat ) && !( option->state & ( State_Sunken | State_On | State_MouseOver ) ) ) {
				return;
			}
			DrawButton( painter, option->rect, option->state, button && ( button->features & QStyleOptionButton::DefaultButton ) );
			return;
		}
		case PE_PanelButtonTool:
			// flat until the mouse is over it, if it's in a toolbar
			if ( !( option->state & State_AutoRaise ) || ( enabled && ( option->state & ( State_Sunken | State_On | State_MouseOver ) ) ) ) {
				DrawButton( painter, option->rect, option->state & ~State_HasFocus );
			}
			return;
		case PE_FrameFocusRect:
			// buttons, fields and selected rows show it themselves
			if ( widget && ( widget->inherits( "QCheckBox" ) || widget->inherits( "QRadioButton" ) || widget->inherits( "QSlider" ) ) ) {
				DrawBox( painter, option->rect, Qt::NoBrush, Color( COLOR_ACCENT_BRIGHT ) );
			}
			return;
		case PE_IndicatorItemViewItemCheck:
		case PE_IndicatorCheckBox: {
			const int	size = qMin( option->rect.width(), option->rect.height() );
			const QRect	box = QStyle::alignedRect( option->direction, Qt::AlignCenter, QSize( size, size ), option->rect );
			DrawField( painter, box, option->state & ~State_HasFocus );
			if ( ( option->state & State_MouseOver ) && enabled ) {
				DrawBox( painter, box, Qt::NoBrush, Color( COLOR_TEXT_FAINT ) );
			}
			painter->save();
			painter->setRenderHint( QPainter::Antialiasing );
			painter->setPen( QPen( Color( enabled ? COLOR_TEXT : COLOR_TEXT_DISABLED ), size * 0.13, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
			painter->translate( box.topLeft() );
			if ( option->state & State_NoChange ) {
				painter->drawLine( QPointF( size * 0.28, size * 0.5 ), QPointF( size * 0.72, size * 0.5 ) );
			} else if ( option->state & State_On ) {
				const QPointF check[] = { { size * 0.25, size * 0.52 }, { size * 0.43, size * 0.70 }, { size * 0.76, size * 0.28 } };
				painter->drawPolyline( check, 3 );
			}
			painter->restore();
			return;
		}
		case PE_IndicatorRadioButton: {
			const int	size = qMin( option->rect.width(), option->rect.height() );
			const QRect	box = QStyle::alignedRect( option->direction, Qt::AlignCenter, QSize( size, size ), option->rect );
			const bool	hover = enabled && ( option->state & State_MouseOver );
			DrawBox( painter, box, Color( enabled ? COLOR_FIELD : COLOR_FIELD_DISABLED ), Color( hover ? COLOR_TEXT_FAINT : COLOR_BORDER ), size * 0.5 );
			if ( option->state & State_On ) {
				painter->save();
				painter->setRenderHint( QPainter::Antialiasing );
				painter->setPen( Qt::NoPen );
				painter->setBrush( Color( enabled ? COLOR_TEXT : COLOR_TEXT_DISABLED ) );
				painter->drawEllipse( QRectF( box ).center(), size * 0.22, size * 0.22 );
				painter->restore();
			}
			return;
		}
		case PE_IndicatorBranch:
			if ( option->state & State_Children ) {
				const Qt::ArrowType closed = option->direction == Qt::RightToLeft ? Qt::LeftArrow : Qt::RightArrow;
				DrawArrow( painter, option->rect, ( option->state & State_Open ) ? Qt::DownArrow : closed, true );
			}
			return;
		case PE_FrameTabBarBase:
			return;		// the tabs are enough
		case PE_IndicatorArrowUp:
			DrawArrow( painter, option->rect, Qt::UpArrow, enabled );
			return;
		case PE_IndicatorArrowDown:
			DrawArrow( painter, option->rect, Qt::DownArrow, enabled );
			return;
		case PE_IndicatorArrowLeft:
			DrawArrow( painter, option->rect, Qt::LeftArrow, enabled );
			return;
		case PE_IndicatorArrowRight:
			DrawArrow( painter, option->rect, Qt::RightArrow, enabled );
			return;
		case PE_PanelItemViewItem: {
			const QStyleOptionViewItem *item = qstyleoption_cast<const QStyleOptionViewItem *>( option );
			if ( item && item->backgroundBrush.style() != Qt::NoBrush ) {
				painter->fillRect( option->rect, item->backgroundBrush );
			}
			if ( option->state & State_Selected ) {
				const QPalette::ColorGroup group = !enabled ? QPalette::Disabled : ( option->state & State_Active ) ? QPalette::Active : QPalette::Inactive;
				painter->fillRect( option->rect, option->palette.brush( group, QPalette::Highlight ) );
			} else if ( enabled && ( option->state & State_MouseOver ) ) {
				painter->fillRect( option->rect, QColor( 255, 255, 255, 20 ) );
			}
			return;
		}
		case PE_IndicatorTabClose:
			if ( option->state & State_MouseOver ) {
				DrawBox( painter, option->rect, Color( COLOR_BUTTON_TOP ), Color( COLOR_BORDER ) );
			}
			Icon( ICON_CLOSE ).paint( painter, option->rect.adjusted( 2, 2, -2, -2 ) );
			return;
		case PE_PanelTipLabel:
			painter->fillRect( option->rect, Color( COLOR_BORDER ) );
			painter->fillRect( option->rect.adjusted( 1, 1, -1, -1 ), Color( COLOR_TITLE ) );
			return;
		default:
			QProxyStyle::drawPrimitive( element, option, painter, widget );
	}
}

/*
================
idEditorStyle::DrawTab
================
*/
void idEditorStyle::DrawTab( const QStyleOption *option, QPainter *painter ) const {
	const QStyleOptionTab *	tab = qstyleoption_cast<const QStyleOptionTab *>( option );
	const bool				selected = option->state & State_Selected;
	const bool				hover = ( option->state & State_Enabled ) && ( option->state & State_MouseOver );
	const QRect				rect = option->rect;
	QRect					line = rect;

	if ( !tab ) {
		return;
	}
	// the colored line is on the side that is away from the page
	switch ( tab->shape ) {
		case QTabBar::RoundedSouth:
		case QTabBar::TriangularSouth:	line.setTop( rect.bottom() - 1 ); break;
		case QTabBar::RoundedWest:
		case QTabBar::TriangularWest:	line.setRight( rect.left() + 1 ); break;
		case QTabBar::RoundedEast:
		case QTabBar::TriangularEast:	line.setLeft( rect.right() - 1 ); break;
		default:						line.setBottom( rect.top() + 1 ); break;
	}
	painter->fillRect( rect, Color( selected ? COLOR_FIELD : hover ? COLOR_BUTTON_BOTTOM : COLOR_TITLE ) );
	if ( selected ) {
		painter->fillRect( line, Color( COLOR_ACCENT_BRIGHT ) );
	}
	if ( line.width() > line.height() ) {
		painter->fillRect( QRect( rect.right(), rect.top(), 1, rect.height() ), Color( COLOR_BORDER ) );
	} else {
		painter->fillRect( QRect( rect.left(), rect.bottom(), rect.width(), 1 ), Color( COLOR_BORDER ) );
	}
}

/*
================
idEditorStyle::DrawDockTitle
================
*/
void idEditorStyle::DrawDockTitle( const QStyleOption *option, QPainter *painter, const QWidget *widget ) const {
	const QStyleOptionDockWidget *dock = qstyleoption_cast<const QStyleOptionDockWidget *>( option );
	if ( !dock ) {
		return;
	}
	painter->fillRect( option->rect, Color( COLOR_TITLE ) );
	const QRect rect = proxy()->subElementRect( SE_DockWidgetTitleBarText, option, widget );
	painter->setPen( Color( COLOR_TEXT ) );
	painter->drawText( rect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic,
						option->fontMetrics.elidedText( dock->title, Qt::ElideRight, rect.width() ) );
}

/*
================
idEditorStyle::drawControl
================
*/
void idEditorStyle::drawControl( ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget ) const {
	switch ( element ) {
		case CE_TabBarTabShape:
			DrawTab( option, painter );
			return;
		case CE_DockWidgetTitle:
			painter->save();
			DrawDockTitle( option, painter, widget );
			painter->restore();
			return;
		case CE_HeaderSection:
		case CE_HeaderEmptyArea: {
			QLinearGradient gradient( option->rect.topLeft(), option->rect.bottomLeft() );
			gradient.setColorAt( 0.0, Color( COLOR_BUTTON_TOP ) );
			gradient.setColorAt( 1.0, Color( COLOR_BUTTON_BOTTOM ) );
			painter->fillRect( option->rect, gradient );
			painter->fillRect( QRect( option->rect.left(), option->rect.bottom(), option->rect.width(), 1 ), Color( COLOR_BORDER ) );
			if ( element == CE_HeaderSection ) {
				painter->fillRect( QRect( option->rect.right(), option->rect.top(), 1, option->rect.height() ), Color( COLOR_BORDER ) );
			}
			return;
		}
		case CE_ProgressBarGroove:
			DrawBox( painter, option->rect, Color( COLOR_VIEW ), Color( COLOR_BORDER ) );
			return;
		case CE_ToolBar:
			painter->fillRect( option->rect, Color( COLOR_WINDOW ) );
			painter->fillRect( QRect( option->rect.left(), option->rect.bottom(), option->rect.width(), 1 ), Color( COLOR_BORDER ) );
			return;
		case CE_MenuBarEmptyArea:
			painter->fillRect( option->rect, Color( COLOR_WINDOW ) );
			return;
		case CE_MenuBarItem: {
			const QStyleOptionMenuItem *item = qstyleoption_cast<const QStyleOptionMenuItem *>( option );
			const bool selected = ( option->state & State_Selected ) && ( option->state & State_Enabled );
			painter->fillRect( option->rect, Color( selected ? COLOR_ACCENT : COLOR_WINDOW ) );
			if ( item ) {
				const int flags = Qt::AlignCenter | Qt::TextDontClip | Qt::TextSingleLine
								| ( proxy()->styleHint( SH_UnderlineShortcut, option, widget, NULL ) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic );
				proxy()->drawItemText( painter, option->rect, flags, option->palette, option->state & State_Enabled, item->text, QPalette::WindowText );
			}
			return;
		}
		default:
			QProxyStyle::drawControl( element, option, painter, widget );
	}
}

/*
================
idEditorStyle::DrawComboBox
================
*/
void idEditorStyle::DrawComboBox( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const {
	const QStyleOptionComboBox *	combo = qstyleoption_cast<const QStyleOptionComboBox *>( option );
	const QRect						arrow = proxy()->subControlRect( CC_ComboBox, option, SC_ComboBoxArrow, widget );
	const bool						enabled = option->state & State_Enabled;

	if ( combo && combo->frame ) {
		if ( combo->editable ) {
			DrawField( painter, option->rect, option->state );
		} else {
			DrawButton( painter, option->rect, option->state & ~( State_Sunken | State_On ) );
		}
		const int x = option->direction == Qt::RightToLeft ? arrow.right() : arrow.left();
		painter->fillRect( QRect( x, option->rect.top() + 1, 1, option->rect.height() - 2 ), Color( COLOR_BORDER ) );
	}
	DrawArrow( painter, arrow, Qt::DownArrow, enabled );
}

/*
================
idEditorStyle::DrawSpinBox
================
*/
void idEditorStyle::DrawSpinBox( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const {
	const QStyleOptionSpinBox *spin = qstyleoption_cast<const QStyleOptionSpinBox *>( option );
	if ( !spin ) {
		return;
	}
	if ( spin->frame ) {
		DrawField( painter, option->rect, option->state );
	}
	if ( spin->buttonSymbols == QAbstractSpinBox::NoButtons ) {
		return;
	}
	const QRect	up = proxy()->subControlRect( CC_SpinBox, option, SC_SpinBoxUp, widget );
	const QRect	down = proxy()->subControlRect( CC_SpinBox, option, SC_SpinBoxDown, widget );
	const bool	enabled = option->state & State_Enabled;
	const bool	hover = enabled && ( option->state & State_MouseOver );
	if ( hover && option->activeSubControls == SC_SpinBoxUp ) {
		painter->fillRect( up, Color( COLOR_BUTTON_EDGE ) );
	} else if ( hover && option->activeSubControls == SC_SpinBoxDown ) {
		painter->fillRect( down, Color( COLOR_BUTTON_EDGE ) );
	}
	DrawArrow( painter, up, Qt::UpArrow, enabled && ( spin->stepEnabled & QAbstractSpinBox::StepUpEnabled ) );
	DrawArrow( painter, down, Qt::DownArrow, enabled && ( spin->stepEnabled & QAbstractSpinBox::StepDownEnabled ) );
}

/*
================
idEditorStyle::DrawScrollBar
================
*/
void idEditorStyle::DrawScrollBar( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const {
	const QStyleOptionSlider *bar = qstyleoption_cast<const QStyleOptionSlider *>( option );
	if ( !bar ) {
		return;
	}
	const bool	horizontal = bar->orientation == Qt::Horizontal;
	const bool	canScroll = ( option->state & State_Enabled ) && bar->maximum > bar->minimum;
	const bool	reversed = horizontal && option->direction == Qt::RightToLeft;
	const QRect	less = proxy()->subControlRect( CC_ScrollBar, option, SC_ScrollBarSubLine, widget );
	const QRect	more = proxy()->subControlRect( CC_ScrollBar, option, SC_ScrollBarAddLine, widget );
	const QRect	handle = proxy()->subControlRect( CC_ScrollBar, option, SC_ScrollBarSlider, widget );

	painter->fillRect( option->rect, Color( COLOR_TITLE ) );
	if ( horizontal ) {
		DrawArrow( painter, less, reversed ? Qt::RightArrow : Qt::LeftArrow, canScroll );
		DrawArrow( painter, more, reversed ? Qt::LeftArrow : Qt::RightArrow, canScroll );
	} else {
		DrawArrow( painter, less, Qt::UpArrow, canScroll );
		DrawArrow( painter, more, Qt::DownArrow, canScroll );
	}
	if ( canScroll ) {
		State state = option->state & ~( State_HasFocus | State_Sunken | State_On | State_MouseOver );
		if ( option->activeSubControls & SC_ScrollBarSlider ) {
			state |= option->state & State_MouseOver;
		}
		DrawButton( painter, horizontal ? handle.adjusted( 0, 1, 0, -1 ) : handle.adjusted( 1, 0, -1, 0 ), state );
	}
}

/*
================
idEditorStyle::DrawSlider
================
*/
void idEditorStyle::DrawSlider( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const {
	const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>( option );
	if ( !slider ) {
		return;
	}
	const bool	horizontal = slider->orientation == Qt::Horizontal;
	const bool	enabled = option->state & State_Enabled;
	const QRect	handle = proxy()->subControlRect( CC_Slider, option, SC_SliderHandle, widget );
	QRect		groove = proxy()->subControlRect( CC_Slider, option, SC_SliderGroove, widget );

	if ( slider->tickPosition != QSlider::NoTicks ) {
		QStyleOptionSlider ticks( *slider );
		ticks.subControls = SC_SliderTickmarks;
		QProxyStyle::drawComplexControl( CC_Slider, &ticks, painter, widget );
	}

	// the part before the handle has the color of the selection
	QRect filled;
	if ( horizontal ) {
		groove = QRect( groove.left(), groove.center().y() - 1, groove.width(), 4 );
		filled = groove;
		if ( slider->upsideDown ) {
			filled.setLeft( handle.center().x() );
		} else {
			filled.setRight( handle.center().x() );
		}
	} else {
		groove = QRect( groove.center().x() - 1, groove.top(), 4, groove.height() );
		filled = groove;
		if ( slider->upsideDown ) {
			filled.setTop( handle.center().y() );
		} else {
			filled.setBottom( handle.center().y() );
		}
	}
	painter->fillRect( groove, Color( COLOR_BORDER ) );
	if ( enabled ) {
		painter->fillRect( filled, Color( COLOR_ACCENT ).lighter( 115 ) );
	}
	State state = option->state & ~( State_Sunken | State_On );
	const int narrow = 2;
	DrawButton( painter, horizontal ? handle.adjusted( narrow, 0, -narrow, 0 ) : handle.adjusted( 0, narrow, 0, -narrow ), state );
}

/*
================
idEditorStyle::drawComplexControl
================
*/
void idEditorStyle::drawComplexControl( ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const {
	switch ( control ) {
		case CC_ComboBox:
			DrawComboBox( option, painter, widget );
			return;
		case CC_SpinBox:
			DrawSpinBox( option, painter, widget );
			return;
		case CC_ScrollBar:
			DrawScrollBar( option, painter, widget );
			return;
		case CC_Slider:
			DrawSlider( option, painter, widget );
			return;
		default:
			QProxyStyle::drawComplexControl( control, option, painter, widget );
	}
}

/*
================
idEditorStyle::sizeFromContents
================
*/
QSize idEditorStyle::sizeFromContents( ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget ) const {
	QSize result = QProxyStyle::sizeFromContents( type, option, size, widget );
	switch ( type ) {
		case CT_ItemViewItem:
			result.rheight() += 3;
			break;
		case CT_PushButton:
			result.rwidth() += 8;
			break;
		default:
			break;
	}
	return result;
}

/*
================
idEditorStyle::pixelMetric
================
*/
int idEditorStyle::pixelMetric( PixelMetric metric, const QStyleOption *option, const QWidget *widget ) const {
	switch ( metric ) {
		// close together, because an editor shows a lot at once
		case PM_LayoutLeftMargin:
		case PM_LayoutRightMargin:
		case PM_LayoutTopMargin:
		case PM_LayoutBottomMargin:
			// dialogs have more room
			return widget && widget->isWindow() ? 10 : 6;
		case PM_LayoutHorizontalSpacing:
			return 6;
		case PM_LayoutVerticalSpacing:
			return 4;
		case PM_ToolBarIconSize:
		case PM_SmallIconSize:
		case PM_ButtonIconSize:
			return 16;
		case PM_ToolBarItemSpacing:
			return 2;
		case PM_ScrollBarExtent:
			return 15;
		case PM_DockWidgetSeparatorExtent:
		case PM_SplitterWidth:
			return 5;
		case PM_DockWidgetTitleMargin:
			return 3;
		case PM_TreeViewIndentation:
			return 16;
		case PM_ButtonShiftHorizontal:
		case PM_ButtonShiftVertical:
		case PM_TabBarTabShiftHorizontal:
		case PM_TabBarTabShiftVertical:
			return 0;
		default:
			return QProxyStyle::pixelMetric( metric, option, widget );
	}
}

/*
================
idEditorStyle::styleHint
================
*/
int idEditorStyle::styleHint( StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData ) const {
	switch ( hint ) {
		case SH_FormLayoutLabelAlignment:
			return Qt::AlignLeft | Qt::AlignVCenter;
		case SH_DialogButtonBox_ButtonsHaveIcons:
			return 0;
		case SH_ItemView_ShowDecorationSelected:
			return 1;		// the whole row
		case SH_EtchDisabledText:
		case SH_DitherDisabledText:
			return 0;
		default:
			return QProxyStyle::styleHint( hint, option, widget, returnData );
	}
}

/*
================
idEditorStyle::standardIcon
================
*/
QIcon idEditorStyle::standardIcon( StandardPixmap standardIcon, const QStyleOption *option, const QWidget *widget ) const {
	switch ( standardIcon ) {
		case SP_TitleBarCloseButton:
		case SP_DockWidgetCloseButton:
		case SP_LineEditClearButton:
			return Icon( ICON_CLOSE );
		case SP_TitleBarNormalButton:
			return Icon( ICON_UNDOCK );
		default:
			return QProxyStyle::standardIcon( standardIcon, option, widget );
	}
}

/*
===============================================================================

	idPropertyLabel

===============================================================================
*/

/*
================
idPropertyLabel::idPropertyLabel
================
*/
idPropertyLabel::idPropertyLabel( const QString &text, QWidget *parent ) : QLabel( text, parent ), pressed( false ), dragging( false ), dotted( true ), favorite( false ), arrow( false ), expanded( true ), modified( false ), selected( false ) {
	setTextFormat( Qt::PlainText );
}

/*
================
idPropertyLabel::SetModified
================
*/
void idPropertyLabel::SetModified( bool newModified ) {
	modified = newModified;
	UpdateColor();
}

/*
================
idPropertyLabel::SetSelected
================
*/
void idPropertyLabel::SetSelected( bool newSelected ) {
	selected = newSelected;
	UpdateColor();
}

/*
================
idPropertyLabel::SetFound
================
*/
void idPropertyLabel::SetFound( const QStringList &words ) {
	if ( words != found ) {
		found = words;
		update();
	}
}

/*
================
idPropertyLabel::UpdateColor
================
*/
void idPropertyLabel::UpdateColor() {
	QPalette changed;

	if ( modified || selected ) {
		const QColor color = selected ? QColor( Qt::white ) : idEditorStyle::Color( COLOR_ACCENT_BRIGHT );
		changed.setColor( QPalette::Active, QPalette::WindowText, color );
		changed.setColor( QPalette::Inactive, QPalette::WindowText, color );
	}
	setPalette( changed );
}

/*
================
idPropertyLabel::SetIndent
================
*/
void idPropertyLabel::SetIndent( int indent ) {
	if ( layoutDirection() == Qt::RightToLeft ) {
		setContentsMargins( 0, 0, indent, 0 );
	} else {
		setContentsMargins( indent, 0, 0, 0 );
	}
}

/*
================
idPropertyLabel::SetDotted
================
*/
void idPropertyLabel::SetDotted( bool newDotted ) {
	dotted = newDotted;
	update();
}

/*
================
idPropertyLabel::SetFavorite
================
*/
void idPropertyLabel::SetFavorite( bool newFavorite ) {
	favorite = newFavorite;
	update();
}

/*
================
idPropertyLabel::SetArrow
================
*/
void idPropertyLabel::SetArrow( bool visible, bool newExpanded ) {
	arrow = visible;
	expanded = newExpanded;
	setCursor( visible ? Qt::PointingHandCursor : Qt::ArrowCursor );
	update();
}

/*
================
idPropertyLabel::mousePressEvent
================
*/
void idPropertyLabel::mousePressEvent( QMouseEvent *event ) {
	if ( event->button() == Qt::LeftButton && onDrag ) {
		pressed = true;
		dragging = false;
		pressPosition = event->globalPosition().toPoint();
		event->accept();
		return;
	}
	if ( event->button() == Qt::LeftButton && onClick ) {
		// this can delete the label
		const std::function<void()> click = onClick;
		event->accept();
		click();
		return;
	}
	QLabel::mousePressEvent( event );
}

/*
================
idPropertyLabel::mouseMoveEvent
================
*/
void idPropertyLabel::mouseMoveEvent( QMouseEvent *event ) {
	const QPoint position = event->globalPosition().toPoint();

	if ( pressed ) {
		dragging |= ( position - pressPosition ).manhattanLength() >= QApplication::startDragDistance();
		if ( dragging ) {
			const std::function<void( const QPoint & )> drag = onDrag;
			drag( position );
		}
		return;
	}
	QLabel::mouseMoveEvent( event );
}

/*
================
idPropertyLabel::mouseReleaseEvent
================
*/
void idPropertyLabel::mouseReleaseEvent( QMouseEvent *event ) {
	if ( event->button() != Qt::LeftButton || !pressed ) {
		QLabel::mouseReleaseEvent( event );
		return;
	}
	const bool drop = dragging;
	pressed = false;
	dragging = false;
	// these can delete the label
	const std::function<void()> click = onClick;
	const std::function<void( const QPoint & )> dropped = onDrop;
	const QPoint position = event->globalPosition().toPoint();
	if ( drop && dropped ) {
		dropped( position );
	} else if ( !drop && click ) {
		click();
	}
}

/*
================
idPropertyLabel::sizeHint
================
*/
QSize idPropertyLabel::sizeHint() const {
	// room for a few dots after the longest name
	return QLabel::sizeHint() + QSize( dotted ? 24 : 0, 0 );
}

/*
================
idPropertyLabel::paintEvent
================
*/
void idPropertyLabel::paintEvent( QPaintEvent *event ) {
	if ( !found.isEmpty() && layoutDirection() == Qt::LeftToRight ) {
		QPainter painter( this );
		painter.setRenderHint( QPainter::Antialiasing );
		painter.setPen( Qt::NoPen );
		// has to stand out from the color of what is selected
		painter.setBrush( idEditorStyle::Color( selected ? COLOR_VIEW : COLOR_ACCENT ) );
		for ( const QString &word : found ) {
			for ( int at = text().indexOf( word, 0, Qt::CaseInsensitive ); at >= 0 && !word.isEmpty(); at = text().indexOf( word, at + word.size(), Qt::CaseInsensitive ) ) {
				const int left = contentsMargins().left() + fontMetrics().horizontalAdvance( text().left( at ) );
				const int width = fontMetrics().horizontalAdvance( text().mid( at, word.size() ) );
				painter.drawRoundedRect( QRect( left, ( height() - fontMetrics().height() ) / 2, width, fontMetrics().height() ), 2, 2 );
			}
		}
	}
	QLabel::paintEvent( event );

	const bool	rightToLeft = layoutDirection() == Qt::RightToLeft;
	const int	indent = rightToLeft ? contentsMargins().right() : contentsMargins().left();
	const int	textWidth = indent + fontMetrics().horizontalAdvance( text() ) + 4;
	const int	y = ( height() + fontMetrics().ascent() ) / 2;
	QPainter	painter( this );
	QColor		color = idEditorStyle::Color( COLOR_TEXT_FAINT );

	if ( arrow ) {
		QPolygonF		triangle;
		const QPointF	center( rightToLeft ? width() - indent + 8 : indent - 8, height() * 0.5 );
		const qreal		side = rightToLeft ? -1.0 : 1.0;
		if ( expanded ) {
			triangle << center + QPointF( -4, -2 ) << center + QPointF( 4, -2 ) << center + QPointF( 0, 2.5 );
		} else {
			triangle << center + QPointF( -2 * side, -4 ) << center + QPointF( 2.5 * side, 0 ) << center + QPointF( -2 * side, 4 );
		}
		painter.setRenderHint( QPainter::Antialiasing );
		painter.setPen( Qt::NoPen );
		painter.setBrush( palette().color( QPalette::WindowText ) );
		painter.drawPolygon( triangle );
		painter.setRenderHint( QPainter::Antialiasing, false );
	}
	if ( favorite ) {
		const int size = 13;
		idEditorStyle::Icon( ICON_FAVORITE ).paint( &painter, rightToLeft ? width() - size - 1 : 1, ( height() - size ) / 2, size, size );
	}
	if ( !dotted || selected ) {
		return;
	}
	color.setAlphaF( 0.75f );
	for ( int x = ( textWidth + 3 ) & ~3; x < width(); x += 4 ) {
		painter.fillRect( rightToLeft ? width() - 1 - x : x, y, 1, 1, color );
	}
}

/*
===============================================================================

	idPropertyForm

===============================================================================
*/

/*
================
idPropertyForm::AddProperty
================
*/
idPropertyLabel *idPropertyForm::AddProperty( const QString &name, QWidget *value ) {
	idPropertyLabel *label = new idPropertyLabel( name );
	addRow( label, value );
	return label;
}

/*
================
idPropertyForm::AddProperty
================
*/
idPropertyLabel *idPropertyForm::AddProperty( const QString &name, QLayout *value ) {
	idPropertyLabel *label = new idPropertyLabel( name );
	addRow( label, value );
	return label;
}

/*
================
idPropertyForm::setGeometry

QFormLayout makes labels only as wide as their text. These have to reach the value
================
*/
void idPropertyForm::setGeometry( const QRect &rect ) {
	QFormLayout::setGeometry( rect );

	for ( int i = 0; i < rowCount(); i++ ) {
		QLayoutItem *	name = itemAt( i, LabelRole );
		QLayoutItem *	value = itemAt( i, FieldRole );
		if ( !name || !value || !dynamic_cast<idPropertyLabel *>( name->widget() ) ) {
			continue;
		}
		QRect line = name->widget()->geometry();
		if ( value->geometry().left() > line.left() ) {
			line.setRight( value->geometry().left() - horizontalSpacing() );
		} else {
			line.setLeft( value->geometry().right() + horizontalSpacing() );
		}
		name->widget()->setGeometry( line );
	}
}

/*
================
CreateSearchField
================
*/
QLineEdit *CreateSearchField( const QString &hint, QWidget *parent ) {
	QLineEdit *field = new QLineEdit( parent );
	field->setPlaceholderText( hint );
	field->setClearButtonEnabled( true );
	field->addAction( idEditorStyle::Icon( ICON_SEARCH ), QLineEdit::LeadingPosition );
	return field;
}
