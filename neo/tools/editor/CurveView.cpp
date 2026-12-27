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

#include <QtGui/QContextMenuEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QMenu>

#include <algorithm>
#include <cmath>

#include "tools/editor/CurveView.h"
#include "tools/editor/EditorEngine.h"
#include "tools/style/EditorStyle.h"

// for the numbers and the parts of the lines outside of the range
static const int	MARGIN_LEFT		= 58;
static const int	MARGIN_RIGHT	= 44;
static const int	MARGIN_TOP		= 34;
static const int	MARGIN_BOTTOM	= 42;

static const double	POINT_RADIUS	= 3.5;
static const double	GRAB_DISTANCE	= 8.0;		// from a point or the curve to the mouse
static const double	GRID_PIXELS_X	= 75.0;		// at least between two lines with numbers
static const double	GRID_PIXELS_Y	= 42.0;

static const double	NO_LIMIT		= 1e30;		// the compiler flags don't allow infinity

static const QColor	GRAPH_COLOR( 106, 106, 106 );
static const QColor	GRID_COLOR( 128, 128, 128 );
static const QColor	EDGE_COLOR( 190, 190, 190 );
static const QColor	CURSOR_COLOR( 225, 225, 225 );
static const QColor	CURVE_COLOR( 0, 0, 255 );
static const QColor	OUTSIDE_COLOR( 0, 0, 255, 90 );
static const QColor	SELECTED_COLOR( 255, 0, 0 );

/*
================
idCurveView::idCurveView
================
*/
idCurveView::idCurveView( QWidget *parent ) : QWidget( parent ), curve(), range( 0, 0, 1, 1 ), visible( 0, 0, 1, 1 ), showsAll( true ), linesValid( false ),
							hovering( false ), cursorX( 0.0 ), cursorValue( 0.0 ), drag( DRAG_NONE ), dragMoved( false ), dragPoint( -1 ), deselect( -1 ) {
	setMouseTracking( true );
	setFocusPolicy( Qt::StrongFocus );
	setAccessibleName( "Curve" );
	setToolTipDuration( 0 );
}

/*
================
idCurveView::FormatNumber
================
*/
QString idCurveView::FormatNumber( double value ) {
	return QString::number( std::fabs( value ) < 1e-9 ? 0.0 : value, 'g', 6 );
}

/*
================
idCurveView::Space
================
*/
QRectF idCurveView::Space() const {
	return QRectF( MARGIN_LEFT, MARGIN_TOP, qMax( 20, width() - MARGIN_LEFT - MARGIN_RIGHT ), qMax( 20, height() - MARGIN_TOP - MARGIN_BOTTOM ) );
}

/*
================
idCurveView::ToScreen
================
*/
QPointF idCurveView::ToScreen( const QPointF &position ) const {
	const QRectF space = Space();
	return QPointF( space.left() + ( position.x() - visible.left() ) / visible.width() * space.width(),
					space.bottom() - ( position.y() - visible.top() ) / visible.height() * space.height() );
}

/*
================
idCurveView::FromScreen
================
*/
QPointF idCurveView::FromScreen( const QPointF &position ) const {
	const QRectF space = Space();
	return QPointF( visible.left() + ( position.x() - space.left() ) / space.width() * visible.width(),
					visible.top() + ( space.bottom() - position.y() ) / space.height() * visible.height() );
}

/*
================
idCurveView::SetCurve
================
*/
void idCurveView::SetCurve( const curveData_t &newCurve ) {
	const bool same = newCurve.points.size() == curve.points.size();

	drag = DRAG_NONE;
	curve = newCurve;
	UpdateRange();
	if ( !same ) {
		SetSelection( QSet<int>() );
	}
}

/*
================
idCurveView::SetSelection
================
*/
void idCurveView::SetSelection( const QSet<int> &ids ) {
	if ( ids != selection ) {
		selection = ids;
		if ( onSelect ) {
			onSelect();
		}
	}
	update();
}

/*
================
idCurveView::Select
================
*/
void idCurveView::Select( const QSet<int> &ids ) {
	QSet<int> found;

	for ( const curvePoint_t &point : curve.points ) {
		if ( ids.contains( point.id ) ) {
			found.insert( point.id );
		}
	}
	SetSelection( found );
}

/*
================
idCurveView::Sample

Also returns the range of the curve, if there are no inputs
================
*/
void idCurveView::Sample( QList<float> &inputs, QList<float> &outputs ) const {
	const QByteArray	type = curve.type.toUtf8();
	QList<float>		points;
	editorCurve_t		data;

	for ( const curvePoint_t &point : curve.points ) {
		points.append( point.x );
		points.append( point.y );
	}
	data.type		= type.constData();
	data.points		= points.constData();
	data.numPoints	= curve.points.size();
	data.clamp		= curve.clamp;
	data.xMin		= curve.xMin;
	data.xMax		= curve.xMax;
	data.yMin		= curve.yMin;
	data.yMax		= curve.yMax;
	outputs.resize( inputs.size() );
	editorEngine->SampleCurve( data, inputs.constData(), outputs.data(), inputs.size() );
}

/*
================
idCurveView::UpdateRange
================
*/
void idCurveView::UpdateRange() {
	double x0 = curve.xMin;
	double x1 = curve.xMax;
	double y0 = curve.yMin;
	double y1 = curve.yMax;

	if ( x1 <= x0 ) {
		x0 = curve.points.isEmpty() ? 0.0 : curve.points.first().x;
		x1 = curve.points.isEmpty() ? 1.0 : curve.points.last().x;
	}
	if ( x1 <= x0 ) {
		x1 = x0 + 1.0;
	}
	if ( y1 <= y0 ) {
		// curves mostly start at 0
		y0 = y1 = 0.0;
		for ( const curvePoint_t &point : curve.points ) {
			y0 = qMin( y0, point.y );
			y1 = qMax( y1, point.y );
		}
	}
	if ( y1 <= y0 ) {
		y1 = y0 + 1.0;
	}
	range = QRectF( x0, y0, x1 - x0, y1 - y0 );
	if ( showsAll ) {
		for ( const curvePoint_t &point : curve.points ) {
			x0 = qMin( x0, point.x );
			x1 = qMax( x1, point.x );
			y0 = qMin( y0, point.y );
			y1 = qMax( y1, point.y );
		}
		visible = QRectF( x0, y0, x1 - x0, y1 - y0 );
	}
	linesValid = false;
	UpdateCursor();
	update();
}

/*
================
idCurveView::ShowAll
================
*/
void idCurveView::ShowAll() {
	showsAll = true;
	UpdateRange();
}

/*
================
idCurveView::UpdateLines

One value for each column of the screen, and the points so that corners stay sharp
================
*/
void idCurveView::UpdateLines() {
	QList<float> inputs, outputs;

	linesValid = true;
	line.clear();
	before.clear();
	after.clear();
	if ( curve.points.isEmpty() ) {
		return;
	}
	const double	first = curve.points.first().x;
	const double	last = curve.points.last().x;
	const double	start = qMax( qMin( range.left(), first ), FromScreen( QPointF( -2, 0 ) ).x() );
	const double	end = qMin( qMax( range.right(), last ), FromScreen( QPointF( width() + 2, 0 ) ).x() );
	const double	step = visible.width() / Space().width();

	if ( end < start ) {
		return;
	}
	for ( double x = start; x < end; x += step ) {
		inputs.append( x );
	}
	inputs.append( end );
	QList<double> corners = { range.left(), range.right() };
	for ( const curvePoint_t &point : curve.points ) {
		corners.append( point.x );
	}
	for ( const double x : corners ) {
		if ( x >= start && x <= end ) {
			// the value right before it is another one if the curve jumps there
			inputs.append( std::nextafter( (float)x, (float)-NO_LIMIT ) );
			inputs.append( x );
		}
	}
	std::sort( inputs.begin(), inputs.end() );
	Sample( inputs, outputs );

	const float solidStart = qMax( range.left(), first );
	const float solidEnd = qMin( range.right(), last );
	for ( int i = 0; i < inputs.size(); i++ ) {
		const QPointF position = ToScreen( QPointF( inputs[ i ], outputs[ i ] ) );
		if ( inputs[ i ] <= solidStart ) {
			before.append( position );
		}
		if ( inputs[ i ] >= solidStart && inputs[ i ] <= solidEnd ) {
			line.append( position );
		}
		if ( inputs[ i ] >= solidEnd ) {
			after.append( position );
		}
	}
}

/*
================
idCurveView::UpdateCursor
================
*/
void idCurveView::UpdateCursor() {
	cursorX = qBound( range.left(), FromScreen( mouse ).x(), range.right() );
	QList<float> inputs = { (float)cursorX }, outputs;
	Sample( inputs, outputs );
	cursorValue = outputs.first();
}

/*
================
idCurveView::GridStep

1, 2 or 5 with any number of zeros
================
*/
double idCurveView::GridStep( double size, double pixels, double minPixels ) {
	const double smallest = size / qMax( 1.0, pixels / minPixels );
	const double power = std::pow( 10.0, std::floor( std::log10( smallest ) ) );

	for ( const double factor : { 1.0, 2.0, 5.0 } ) {
		if ( power * factor >= smallest * 0.999 ) {
			return power * factor;
		}
	}
	return power * 10.0;
}

/*
================
idCurveView::Grid
================
*/
QPointF idCurveView::Grid() const {
	const QRectF space = Space();
	return QPointF( GridStep( visible.width(), space.width(), GRID_PIXELS_X ), GridStep( visible.height(), space.height(), GRID_PIXELS_Y ) ) / 2.0;
}

/*
================
idCurveView::DrawGrid
================
*/
void idCurveView::DrawGrid( QPainter &painter ) const {
	const QFontMetrics	metrics = painter.fontMetrics();
	const QRectF		space = Space();
	const QPointF		low = ToScreen( range.topLeft() );
	const QPointF		high = ToScreen( range.bottomRight() );
	const QColor		textColor = idEditorStyle::Color( COLOR_TEXT );
	// the numbers stay visible when the edges of the range aren't
	const double		axisX = qBound( space.left(), low.x(), width() - 10.0 );
	const double		axisY = qBound( 10.0, low.y(), space.bottom() );

	painter.fillRect( QRectF( QPointF( qMax( low.x(), 0.0 ), high.y() ), QPointF( width(), low.y() ) ), GRAPH_COLOR );

	const double stepX = GridStep( visible.width(), space.width(), GRID_PIXELS_X );
	const double stepY = GridStep( visible.height(), space.height(), GRID_PIXELS_Y );
	const auto crisp = []( double value ) { return std::floor( value ) + 0.5; };

	// half steps only have a small mark
	const QPointF start = FromScreen( QPointF( 0, height() ) );
	const QPointF end = FromScreen( QPointF( width(), 0 ) );
	for ( double i = std::ceil( qMax( start.x(), range.left() ) / stepX * 2.0 - 1e-6 ); i * stepX / 2.0 <= qMin( end.x(), range.right() ) + stepX * 1e-6; i++ ) {
		const bool		full = std::fmod( i, 2.0 ) == 0.0;
		const double	x = crisp( ToScreen( QPointF( i * stepX / 2.0, 0 ) ).x() );
		if ( full ) {
			painter.setPen( GRID_COLOR );
			painter.drawLine( QPointF( x, high.y() ), QPointF( x, low.y() ) );
			painter.setPen( textColor );
			painter.drawText( QPointF( x + 3, axisY + metrics.ascent() + 2 ), FormatNumber( i * stepX / 2.0 ) );
		}
		painter.setPen( EDGE_COLOR );
		painter.drawLine( QPointF( x, axisY ), QPointF( x, axisY + ( full ? 10 : 5 ) ) );
	}
	for ( double i = std::ceil( qMax( start.y(), range.top() ) / stepY * 2.0 - 1e-6 ); i * stepY / 2.0 <= qMin( end.y(), range.bottom() ) + stepY * 1e-6; i++ ) {
		const bool		full = std::fmod( i, 2.0 ) == 0.0;
		const double	y = crisp( ToScreen( QPointF( 0, i * stepY / 2.0 ) ).y() );
		if ( full ) {
			const QString text = FormatNumber( i * stepY / 2.0 );
			painter.setPen( GRID_COLOR );
			painter.drawLine( QPointF( qMax( low.x(), 0.0 ), y ), QPointF( high.x(), y ) );
			painter.setPen( textColor );
			painter.drawText( QPointF( axisX - 5 - metrics.horizontalAdvance( text ), y - 3 ), text );
		}
		painter.setPen( EDGE_COLOR );
		painter.drawLine( QPointF( axisX - ( full ? 10 : 5 ), y ), QPointF( axisX, y ) );
	}

	painter.setPen( EDGE_COLOR );
	for ( const double x : { low.x(), high.x() } ) {
		painter.drawLine( QPointF( crisp( x ), 0 ), QPointF( crisp( x ), height() ) );
	}
	for ( const double y : { low.y(), high.y() } ) {
		painter.drawLine( QPointF( 0, crisp( y ) ), QPointF( width(), crisp( y ) ) );
	}
}

/*
================
idCurveView::DrawCursor

The value of the curve at the x of the mouse
================
*/
void idCurveView::DrawCursor( QPainter &painter ) const {
	const QFontMetrics	metrics = painter.fontMetrics();
	const QPointF		position = ToScreen( QPointF( cursorX, cursorValue ) );
	const QString		x = QString::number( cursorX, 'g', 5 );
	const QString		y = QString::number( cursorValue, 'g', 5 );
	const double		left = qMin( position.x() + 4, width() - metrics.horizontalAdvance( x ) - 2.0 );
	const QColor		background = palette().color( QPalette::Window );

	painter.setPen( CURSOR_COLOR );
	painter.drawLine( QPointF( std::floor( position.x() ) + 0.5, 0 ), QPointF( std::floor( position.x() ) + 0.5, height() ) );
	painter.drawLine( QPointF( 0, std::floor( position.y() ) + 0.5 ), QPointF( width(), std::floor( position.y() ) + 0.5 ) );

	// over the numbers of the grid, which it could be mixed up with
	const auto text = [&]( const QPointF &corner, const QString &number, double space ) {
		painter.fillRect( QRectF( corner.x() - 1, corner.y() - metrics.ascent(), qMax( space, metrics.horizontalAdvance( number ) + 2.0 ), metrics.height() - 1 ), background );
		painter.setPen( idEditorStyle::Color( COLOR_TEXT ) );
		painter.drawText( corner, number );
	};
	text( QPointF( left, height() - metrics.descent() - 2 ), x, 0.0 );
	text( QPointF( 3, qMax( position.y() - 3, metrics.ascent() + 1.0 ) ), y, MARGIN_LEFT - 6.0 );
}

/*
================
idCurveView::paintEvent
================
*/
void idCurveView::paintEvent( QPaintEvent * ) {
	QPainter painter( this );

	if ( !linesValid ) {
		UpdateLines();
	}
	DrawGrid( painter );
	const bool cursor = hovering && drag != DRAG_VIEW && drag != DRAG_SELECT && !curve.points.isEmpty() && isEnabled();
	if ( cursor ) {
		DrawCursor( painter );
	}

	painter.setRenderHint( QPainter::Antialiasing );
	painter.setPen( QPen( OUTSIDE_COLOR, 2 ) );
	painter.drawPolyline( before );
	painter.drawPolyline( after );
	painter.setPen( QPen( CURVE_COLOR, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
	painter.drawPolyline( line );

	const QFontMetrics metrics = painter.fontMetrics();
	for ( const curvePoint_t &point : curve.points ) {
		const QPointF	center = ToScreen( QPointF( point.x, point.y ) );
		const bool		selected = selection.contains( point.id );
		painter.setPen( Qt::NoPen );
		painter.setBrush( selected ? SELECTED_COLOR : QColor( Qt::white ) );
		painter.drawEllipse( center, POINT_RADIUS, POINT_RADIUS );
		if ( !selected ) {
			painter.setBrush( CURVE_COLOR );
			painter.drawEllipse( center, 1.5, 1.5 );
		}
	}
	// more would cover the curve
	if ( selection.size() <= 8 ) {
		painter.setPen( idEditorStyle::Color( COLOR_TEXT ) );
		for ( const curvePoint_t &point : curve.points ) {
			if ( selection.contains( point.id ) ) {
				const QPointF	center = ToScreen( QPointF( point.x, point.y ) );
				const QString	text = QString( "%1: %2" ).arg( QString::number( point.x, 'g', 5 ), QString::number( point.y, 'g', 5 ) );
				const int		size = metrics.horizontalAdvance( text );
				painter.drawText( QPointF( center.x() + 20 + size > width() ? center.x() - 14 - size : center.x() + 20, center.y() ), text );
			}
		}
	}

	if ( drag == DRAG_SELECT && dragMoved ) {
		QColor fill = idEditorStyle::Color( COLOR_ACCENT );
		painter.setRenderHint( QPainter::Antialiasing, false );
		painter.setPen( fill );
		fill.setAlpha( 50 );
		painter.setBrush( fill );
		painter.drawRect( QRectF( dragStart, mouse ).normalized() );
	}
	if ( curve.points.isEmpty() && isEnabled() ) {
		painter.setPen( idEditorStyle::Color( COLOR_TEXT ) );
		painter.drawText( Space(), Qt::AlignCenter, "Double-click to add a point" );
	}
}

/*
================
idCurveView::resizeEvent
================
*/
void idCurveView::resizeEvent( QResizeEvent * ) {
	linesValid = false;
}

/*
================
idCurveView::PointAt

Returns the index of the closest one, or -1
================
*/
int idCurveView::PointAt( const QPointF &position ) const {
	double	best = GRAB_DISTANCE;
	int		found = -1;

	for ( int i = 0; i < curve.points.size(); i++ ) {
		const QPointF offset = ToScreen( QPointF( curve.points[ i ].x, curve.points[ i ].y ) ) - position;
		const double distance = std::hypot( offset.x(), offset.y() );
		if ( distance < best ) {
			best = distance;
			found = i;
		}
	}
	return found;
}

/*
================
idCurveView::Rounded

To the number of digits that make a difference on the screen
================
*/
QPointF idCurveView::Rounded( const QPointF &position ) const {
	const QRectF space = Space();
	const auto round = []( double value, double pixel ) {
		const double unit = std::pow( 10.0, std::floor( std::log10( pixel ) ) );
		return std::round( value / unit ) * unit;
	};
	return QPointF( round( position.x(), visible.width() / space.width() ), round( position.y(), visible.height() / space.height() ) );
}

/*
================
idCurveView::NewPoint

Close to the curve it goes on it, so that the curve stays the same
================
*/
QPointF idCurveView::NewPoint( const QPointF &screen ) const {
	QPointF position = Rounded( FromScreen( screen ) );

	if ( curve.xMax > curve.xMin ) {
		position.setX( qBound( curve.xMin, position.x(), curve.xMax ) );
	}
	if ( !curve.points.isEmpty() ) {
		QList<float> inputs = { (float)position.x() }, outputs;
		Sample( inputs, outputs );
		if ( std::fabs( ToScreen( QPointF( position.x(), outputs.first() ) ).y() - screen.y() ) < GRAB_DISTANCE ) {
			position.setY( outputs.first() );
		}
	}
	if ( curve.yMax > curve.yMin ) {
		position.setY( qBound( curve.yMin, position.y(), curve.yMax ) );
	}
	return position;
}

/*
================
idCurveView::MovePoints

A point can't pass the ones beside it, and stays in the range
================
*/
void idCurveView::MovePoints( const QPointF &screen, bool snap ) {
	const curvePoint_t	grabbed = dragPoints[ dragPoint ];
	QPointF				target = Rounded( QPointF( grabbed.x, grabbed.y ) + FromScreen( screen ) - FromScreen( dragStart ) );

	if ( snap ) {
		const QPointF grid = Grid();
		target = QPointF( std::round( target.x() / grid.x() ) * grid.x(), std::round( target.y() / grid.y() ) * grid.y() );
	}
	// a direction in which the mouse didn't move keeps all of its digits
	double	moveX = std::fabs( screen.x() - dragStart.x() ) < 1.0 && !snap ? 0.0 : target.x() - grabbed.x;
	double	moveY = std::fabs( screen.y() - dragStart.y() ) < 1.0 && !snap ? 0.0 : target.y() - grabbed.y;
	double	low[2] = { -NO_LIMIT, -NO_LIMIT };
	double	high[2] = { NO_LIMIT, NO_LIMIT };

	for ( int i = 0; i < dragPoints.size(); i++ ) {
		const curvePoint_t &point = dragPoints[ i ];
		if ( !selection.contains( point.id ) ) {
			continue;
		}
		if ( i > 0 && !selection.contains( dragPoints[ i - 1 ].id ) ) {
			low[0] = qMax( low[0], dragPoints[ i - 1 ].x - point.x );
		}
		if ( i < dragPoints.size() - 1 && !selection.contains( dragPoints[ i + 1 ].id ) ) {
			high[0] = qMin( high[0], dragPoints[ i + 1 ].x - point.x );
		}
		if ( curve.xMax > curve.xMin ) {
			low[0] = qMax( low[0], curve.xMin - point.x );
			high[0] = qMin( high[0], curve.xMax - point.x );
		}
		if ( curve.yMax > curve.yMin ) {
			low[1] = qMax( low[1], curve.yMin - point.y );
			high[1] = qMin( high[1], curve.yMax - point.y );
		}
	}
	// one that is outside already doesn't have to come back
	moveX = qBound( qMin( low[0], 0.0 ), moveX, qMax( high[0], 0.0 ) );
	moveY = qBound( qMin( low[1], 0.0 ), moveY, qMax( high[1], 0.0 ) );

	for ( int i = 0; i < dragPoints.size(); i++ ) {
		if ( selection.contains( dragPoints[ i ].id ) ) {
			curve.points[ i ].x = dragPoints[ i ].x + moveX;
			curve.points[ i ].y = dragPoints[ i ].y + moveY;
		}
	}
	linesValid = false;
	UpdateCursor();
	if ( onSelect ) {
		onSelect();
	}
	update();
}

/*
================
idCurveView::mousePressEvent
================
*/
void idCurveView::mousePressEvent( QMouseEvent *event ) {
	if ( drag != DRAG_NONE ) {
		return;
	}
	mouse = dragStart = event->position();
	dragMoved = false;
	deselect = -1;

	if ( event->button() == Qt::MiddleButton ) {
		drag = DRAG_VIEW;
		dragVisible = visible;
		setCursor( Qt::ClosedHandCursor );
		return;
	}
	if ( event->button() != Qt::LeftButton ) {
		return;
	}
	const bool	several = event->modifiers() & ( Qt::ControlModifier | Qt::ShiftModifier );
	const int	index = PointAt( mouse );
	if ( index < 0 ) {
		drag = DRAG_SELECT;
		dragSelection = several ? selection : QSet<int>();
		SetSelection( dragSelection );
		return;
	}
	const int id = curve.points[ index ].id;
	if ( !selection.contains( id ) ) {
		QSet<int> ids = several ? selection : QSet<int>();
		ids.insert( id );
		SetSelection( ids );
	} else if ( several ) {
		deselect = id;
	}
	drag = DRAG_POINTS;
	dragPoint = index;
	dragPoints = curve.points;
}

/*
================
idCurveView::mouseMoveEvent
================
*/
void idCurveView::mouseMoveEvent( QMouseEvent *event ) {
	mouse = event->position();
	hovering = true;
	// a click isn't always completely still
	dragMoved |= drag != DRAG_NONE && ( mouse - dragStart ).manhattanLength() >= 3.0;

	if ( drag == DRAG_POINTS && dragMoved ) {
		MovePoints( mouse, event->modifiers() & Qt::ControlModifier );
	} else if ( drag == DRAG_SELECT && dragMoved ) {
		const QRectF	box = QRectF( dragStart, mouse ).normalized();
		QSet<int>		ids = dragSelection;
		for ( const curvePoint_t &point : curve.points ) {
			if ( box.contains( ToScreen( QPointF( point.x, point.y ) ) ) ) {
				ids.insert( point.id );
			}
		}
		SetSelection( ids );
	} else if ( drag == DRAG_VIEW && dragMoved ) {
		const QRectF space = Space();
		showsAll = false;
		visible = dragVisible.translated( ( dragStart.x() - mouse.x() ) / space.width() * dragVisible.width(), ( mouse.y() - dragStart.y() ) / space.height() * dragVisible.height() );
		linesValid = false;
	} else if ( drag == DRAG_NONE ) {
		setCursor( PointAt( mouse ) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor );
	}
	UpdateCursor();
	update();
}

/*
================
idCurveView::mouseReleaseEvent
================
*/
void idCurveView::mouseReleaseEvent( QMouseEvent *event ) {
	const dragMode_t mode = drag;

	if ( mode == DRAG_NONE || event->button() != ( mode == DRAG_VIEW ? Qt::MiddleButton : Qt::LeftButton ) ) {
		return;
	}
	drag = DRAG_NONE;
	update();
	if ( mode == DRAG_VIEW ) {
		setCursor( Qt::ArrowCursor );
	} else if ( mode == DRAG_POINTS && !dragMoved ) {
		if ( deselect >= 0 ) {
			QSet<int> ids = selection;
			ids.remove( deselect );
			SetSelection( ids );
		}
	} else if ( mode == DRAG_POINTS ) {
		QList<curvePoint_t> moved;
		for ( int i = 0; i < curve.points.size(); i++ ) {
			if ( curve.points[ i ].x != dragPoints[ i ].x || curve.points[ i ].y != dragPoints[ i ].y ) {
				moved.append( curve.points[ i ] );
			}
		}
		if ( !moved.isEmpty() && onMove ) {
			onMove( moved );
		}
	}
}

/*
================
idCurveView::CancelDrag
================
*/
void idCurveView::CancelDrag() {
	if ( drag == DRAG_POINTS ) {
		curve.points = dragPoints;
		if ( onSelect ) {
			onSelect();
		}
	} else if ( drag == DRAG_VIEW ) {
		visible = dragVisible;
	}
	drag = DRAG_NONE;
	linesValid = false;
	UpdateCursor();
	update();
}

/*
================
idCurveView::mouseDoubleClickEvent
================
*/
void idCurveView::mouseDoubleClickEvent( QMouseEvent *event ) {
	if ( event->button() == Qt::LeftButton && PointAt( event->position() ) < 0 ) {
		drag = DRAG_NONE;
		if ( onAdd ) {
			onAdd( NewPoint( event->position() ) );
		}
	} else {
		mousePressEvent( event );
	}
}

/*
================
idCurveView::leaveEvent
================
*/
void idCurveView::leaveEvent( QEvent * ) {
	hovering = false;
	update();
}

/*
================
idCurveView::wheelEvent
================
*/
void idCurveView::wheelEvent( QWheelEvent *event ) {
	// with Shift or Alt some systems turn the wheel sideways
	const int		delta = event->angleDelta().y() ? event->angleDelta().y() : event->angleDelta().x();
	const double	scale = std::pow( 0.999, delta );
	const QPointF	center = FromScreen( event->position() );
	const double	scaleX = ( event->modifiers() & Qt::ControlModifier ) ? 1.0 : scale;
	const double	scaleY = ( event->modifiers() & Qt::ShiftModifier ) ? 1.0 : scale;
	const QRectF	zoomed( center.x() + ( visible.left() - center.x() ) * scaleX, center.y() + ( visible.top() - center.y() ) * scaleY,
							visible.width() * scaleX, visible.height() * scaleY );

	event->accept();
	// the values are floats, so there is nothing more to see
	if ( drag != DRAG_NONE || !delta || zoomed.width() < range.width() * 1e-4 || zoomed.height() < range.height() * 1e-4 || zoomed.width() > range.width() * 100.0 || zoomed.height() > range.height() * 100.0 ) {
		return;
	}
	showsAll = false;
	visible = zoomed;
	linesValid = false;
	UpdateCursor();
	update();
}

/*
================
idCurveView::RemoveSelected
================
*/
void idCurveView::RemoveSelected() {
	if ( !selection.isEmpty() && onRemove ) {
		onRemove( selection.values() );
	}
}

/*
================
idCurveView::keyPressEvent
================
*/
void idCurveView::keyPressEvent( QKeyEvent *event ) {
	if ( drag != DRAG_NONE ) {
		if ( event->key() == Qt::Key_Escape ) {
			CancelDrag();
		}
		return;
	}
	if ( event->matches( QKeySequence::Delete ) || event->key() == Qt::Key_Backspace ) {
		RemoveSelected();
	} else if ( event->matches( QKeySequence::SelectAll ) ) {
		QSet<int> ids;
		for ( const curvePoint_t &point : curve.points ) {
			ids.insert( point.id );
		}
		SetSelection( ids );
	} else if ( event->key() == Qt::Key_F && !event->modifiers() ) {
		ShowAll();
	} else {
		QWidget::keyPressEvent( event );
	}
}

/*
================
idCurveView::contextMenuEvent
================
*/
void idCurveView::contextMenuEvent( QContextMenuEvent *event ) {
	const QPointF	position = event->reason() == QContextMenuEvent::Mouse ? QPointF( event->pos() ) : Space().center();
	const int		index = PointAt( position );
	QMenu			menu( this );

	if ( drag != DRAG_NONE ) {
		return;
	}
	if ( index >= 0 && !selection.contains( curve.points[ index ].id ) ) {
		SetSelection( { curve.points[ index ].id } );
	}
	menu.addAction( idEditorStyle::Icon( ICON_ADD ), "Add Point", this, [this, position]() {
		if ( onAdd ) {
			onAdd( NewPoint( position ) );
		}
	} )->setEnabled( index < 0 );
	menu.addAction( selection.size() > 1 ? QString( "Remove %1 Points" ).arg( selection.size() ) : QString( "Remove Point" ), this, [this]() { RemoveSelected(); } )->setEnabled( !selection.isEmpty() );
	menu.addSeparator();
	menu.addAction( "Show All", this, [this]() { ShowAll(); } );
	menu.exec( event->globalPos() );
}
