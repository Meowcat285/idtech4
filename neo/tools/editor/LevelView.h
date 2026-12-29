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


#ifndef __LEVELVIEW_H__
#define __LEVELVIEW_H__

#include <QtCore/QPointF>
#include <QtCore/QSet>
#include <QtCore/QTimer>
#include <QtWidgets/QWidget>

#include "tools/editor/LevelEngine.h"
#include "tools/editor/EngineWindow.h"

class QMenu;
class QToolButton;
class idLevelEditor;

/*
===============================================================================

	A view of a level, with what the mouse and the keys do in it.

	There are two kinds: the engine draws the 3D view in a window of its own, and the
	flat views from the top, the front and the side are lines that Qt draws.

===============================================================================
*/

class idLevelView {
public:
							idLevelView( idLevelEditor &levelEditor, levelViewType_t type );
	virtual					~idLevelView() {}

							// what goes into the layout
	virtual QWidget *		Widget() = 0;
							// around the views while a prefab is open
	static QColor			OutlineColor( bool isOverriding ) { return isOverriding ? QColor( 0xb8, 0x5c, 0x10 ) : QColor( 0x2a, 0x6f, 0xb5 ); }
							// draws it soon
	virtual void			UpdateView() = 0;
	virtual void			SetViewCursor( Qt::CursorShape shape ) = 0;
	virtual QSize			ViewSize() const = 0;
	virtual void			TakeFocus() = 0;

							// with the current size
	const levelView_t &		View();
							// moves it so that a box fits in
	void					Frame( const float mins[3], const float maxs[3] );
							// moves the camera while its keys are down. Returns false if it doesn't move
	bool					Fly( float seconds );
							// for the mouse, the wheel and the keys. Returns false if it's something else
	bool					HandleEvent( QEvent *event );

	levelView_t				view;

protected:
	typedef enum {
		DRAG_NONE,
		DRAG_CLICK,				// not far enough for anything else
		DRAG_MOVE,				// the selection
		DRAG_RECT,
		DRAG_LOOK,				// the camera
		DRAG_PAN
	} drag_t;

	idLevelEditor &			editor;
	drag_t					drag;
	Qt::MouseButton			button;
	QPointF					pressPosition;
	QPointF					mouse;
	int						moveAxes;			// under the mouse when the button was pressed
	bool					frameLater;			// a flat view shows everything when it's drawn for the first time, because it has a size then
	bool					isFitted;			// and nobody has moved it since, so it does that again after a change of its size

							// the rectangle that is dragged, or NULL
	const float *			Rect();

private:
	QSet<int>				flyKeys;
	float					speed;				// in units per second
	float					dragRect[4];
	bool					doubleClicked;

	bool					MousePress( QMouseEvent *event );
	bool					MouseMove( QMouseEvent *event );
	bool					MouseRelease( QMouseEvent *event );
	bool					DoubleClick( QMouseEvent *event );
	bool					Wheel( QWheelEvent *event );
	bool					KeyPress( QKeyEvent *event );
	void					StartDrag( Qt::KeyboardModifiers modifiers );
	void					Hover();
	void					Pan( const QPointF &distance );
	void					KeepMouseInside();
	void					Nudge( int right, int up );
	void					StopDrag();
};

// What is around a view: its name, and a colored outline while a prefab is open. It always takes the same space, so
// nothing moves when a prefab is entered
class idLevelPane : public QWidget {
public:
							// the menu can be NULL
							idLevelPane( const QString &viewName, QWidget *view, QMenu *menu );

	void					SetName( const QString &viewName );
	QString					Name() const;
							// without a text there is no outline
	void					SetOutline( const QString &outlineText, const QColor &outlineColor );
	const QString &			OutlineText() const { return text; }

protected:
	virtual void			paintEvent( QPaintEvent *event ) override;

private:
	QToolButton *			button;				// has the name of the view and its menu
	QString					text;
	QColor					color;
};

class idLevelFlatView : public QWidget, public idLevelView {
public:
							idLevelFlatView( idLevelEditor &levelEditor, levelViewType_t type );

	virtual QWidget *		Widget() override { return this; }
	virtual void			UpdateView() override { update(); }
	virtual void			SetViewCursor( Qt::CursorShape shape ) override { setCursor( shape ); }
	virtual QSize			ViewSize() const override { return size(); }
	virtual void			TakeFocus() override { setFocus(); }

protected:
	virtual bool			event( QEvent *event ) override;
	virtual void			paintEvent( QPaintEvent *event ) override;
	virtual void			resizeEvent( QResizeEvent *event ) override;

private:
	void					DrawGrid( QPainter &painter );
};

class idLevelWindow : public idEngineWindow, public idLevelView {
public:
	explicit				idLevelWindow( idLevelEditor &levelEditor );

	virtual QWidget *		Widget() override { return container; }
	virtual void			UpdateView() override;
	virtual void			SetViewCursor( Qt::CursorShape shape ) override { setCursor( shape ); }
	virtual QSize			ViewSize() const override { return size(); }
	virtual void			TakeFocus() override { requestActivate(); }

protected:
	virtual void			Draw( int window ) override;
	virtual bool			event( QEvent *event ) override;

private:
	QWidget *				container;			// owns the window
	QTimer					statsTimer;			// draws the next frame while the debug overlay is shown
};

#endif /* !__LEVELVIEW_H__ */
