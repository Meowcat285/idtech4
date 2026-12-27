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

#ifndef __CURVEVIEW_H__
#define __CURVEVIEW_H__

#include <QtCore/QList>
#include <QtCore/QPointF>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtGui/QPolygonF>
#include <QtWidgets/QWidget>

#include <functional>

class QMenu;

/*
===============================================================================

	A graph of a curve through points, which can be added, moved and removed with the
	mouse. It has nothing to do with decls, so any editor can use it: it shows a
	copy of the curve and tells its owner what the user wants to change.

===============================================================================
*/

typedef struct curvePoint_s {
	int						id;					// whatever the owner uses to find it
	double					x;
	double					y;
} curvePoint_t;

typedef struct curveData_s {
	QString					type;				// linear, spline or step
	QList<curvePoint_t>		points;				// in the order of x
	bool					clamp;
	double					xMin;				// the points are the range if the maximum isn't higher than the minimum
	double					xMax;
	double					yMin;				// the same, but then there is no limit
	double					yMax;
} curveData_t;

class idCurveView : public QWidget {
public:
	explicit				idCurveView( QWidget *parent = NULL );

							// keeps what is selected if there still are as many points
	void					SetCurve( const curveData_t &newCurve );
	const curveData_t &		Curve() const { return curve; }

	const QSet<int> &		Selection() const { return selection; }
	void					Select( const QSet<int> &ids );
							// makes everything visible, and keeps it that way when the curve changes
	void					ShowAll();
							// how a number is shown and written, without digits that are only rounding errors
	static QString			FormatNumber( double value );

	std::function<void( const QPointF &position )>				onAdd;
							// the ones that moved, with their new places. This comes when the button is released
	std::function<void( const QList<curvePoint_t> &moved )>		onMove;
	std::function<void( const QList<int> &ids )>				onRemove;
	std::function<void()>	onSelect;

	// for the self test
	QPointF					ToScreen( const QPointF &position ) const;
	QPointF					FromScreen( const QPointF &position ) const;
							// the value of the curve under the mouse
	double					CursorValue() const { return cursorValue; }
							// the distance between two marks, which depends on the size and zoom of the view
	QPointF					Grid() const;

	virtual QSize			minimumSizeHint() const override { return QSize( 200, 160 ); }
	virtual QSize			sizeHint() const override { return QSize( 640, 480 ); }

protected:
	virtual void			paintEvent( QPaintEvent *event ) override;
	virtual void			resizeEvent( QResizeEvent *event ) override;
	virtual void			mousePressEvent( QMouseEvent *event ) override;
	virtual void			mouseMoveEvent( QMouseEvent *event ) override;
	virtual void			mouseReleaseEvent( QMouseEvent *event ) override;
	virtual void			mouseDoubleClickEvent( QMouseEvent *event ) override;
	virtual void			leaveEvent( QEvent *event ) override;
	virtual void			wheelEvent( QWheelEvent *event ) override;
	virtual void			keyPressEvent( QKeyEvent *event ) override;
	virtual void			contextMenuEvent( QContextMenuEvent *event ) override;

private:
	typedef enum {
		DRAG_NONE,
		DRAG_POINTS,
		DRAG_SELECT,			// a box around points
		DRAG_VIEW
	} dragMode_t;

	curveData_t				curve;
	QSet<int>				selection;

	QRectF					range;				// what the lines at the edges show, with y going up
	QRectF					visible;			// what fits into the space inside the margins
	bool					showsAll;

	bool					linesValid;
	QPolygonF				line;				// on the screen
	QPolygonF				before;				// parts outside of the range or the points
	QPolygonF				after;

	bool					hovering;
	QPointF					mouse;
	double					cursorX;
	double					cursorValue;

	dragMode_t				drag;
	bool					dragMoved;
	QPointF					dragStart;
	QRectF					dragVisible;
	QList<curvePoint_t>		dragPoints;			// before they were moved
	int						dragPoint;			// the one that the mouse has, by its index
	int						deselect;			// a click without moving takes this one out of the selection, or -1
	QSet<int>				dragSelection;

	QRectF					Space() const;
	void					UpdateRange();
	void					Sample( QList<float> &inputs, QList<float> &outputs ) const;
	void					UpdateLines();
	void					UpdateCursor();
	int						PointAt( const QPointF &position ) const;
	QPointF					Rounded( const QPointF &position ) const;
	QPointF					NewPoint( const QPointF &screen ) const;
	void					MovePoints( const QPointF &screen, bool snap );
	void					CancelDrag();
	void					RemoveSelected();
	void					SetSelection( const QSet<int> &ids );
	static double			GridStep( double size, double pixels, double minPixels );
	void					DrawGrid( QPainter &painter ) const;
	void					DrawCursor( QPainter &painter ) const;
};

#endif /* !__CURVEVIEW_H__ */
