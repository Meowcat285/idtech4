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
#include <QtCore/QtMath>
#include <QtGui/QCursor>
#include <QtGui/QDropEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <cmath>

#include "tools/editor/LevelEditor.h"
#include "tools/editor/LevelView.h"
#include "tools/style/EditorStyle.h"

static const double		DRAG_DISTANCE		= 4.0;
static const double		GRID_PIXELS			= 7.0;		// lines that are closer are left out
static const float		MIN_SCALE			= 0.01f;
static const float		MAX_SCALE			= 64.0f;
static const float		START_SPEED			= 400.0f;

/*
===============================================================================

	idLevelView

===============================================================================
*/

/*
================
idLevelView::idLevelView
================
*/
idLevelView::idLevelView( idLevelEditor &levelEditor, levelViewType_t type ) : view(), editor( levelEditor ), drag( DRAG_NONE ), button( Qt::NoButton ),
		moveAxes( 0 ), frameLater( type != LEVELVIEW_3D ), isFitted( false ), speed( START_SPEED ), dragRect(), doubleClicked( false ) {
	view.type = type;
	view.fov = 90.0f;
	view.scale = 0.5f;
}

/*
================
idLevelView::View
================
*/
const levelView_t &idLevelView::View() {
	const QSize size = ViewSize();

	view.width = qMax( size.width(), 1 );
	view.height = qMax( size.height(), 1 );
	return view;
}

/*
================
idLevelView::Rect
================
*/
const float *idLevelView::Rect() {
	if ( drag != DRAG_RECT ) {
		return NULL;
	}
	dragRect[0] = qMin( pressPosition.x(), mouse.x() );
	dragRect[1] = qMin( pressPosition.y(), mouse.y() );
	dragRect[2] = qMax( pressPosition.x(), mouse.x() );
	dragRect[3] = qMax( pressPosition.y(), mouse.y() );
	return dragRect;
}

/*
================
idLevelView::Frame
================
*/
void idLevelView::Frame( const float mins[3], const float maxs[3] ) {
	float	size[3];
	double	radius = 0.0;

	isFitted = false;
	frameLater = view.type != LEVELVIEW_3D && !Widget()->isVisible();
	if ( frameLater ) {
		return;
	}
	View();
	for ( int i = 0; i < 3; i++ ) {
		view.origin[i] = ( mins[i] + maxs[i] ) * 0.5f;
		size[i] = maxs[i] - mins[i];
		radius += size[i] * size[i] * 0.25;
	}
	if ( view.type != LEVELVIEW_3D ) {
		const float width = view.type == LEVELVIEW_SIDE ? size[1] : size[0];
		const float height = view.type == LEVELVIEW_TOP ? size[1] : size[2];
		// something small isn't shown larger than it is on the grid
		view.scale = qBound( MIN_SCALE, qMin( view.width / qMax( width, 64.0f ), view.height / qMax( height, 64.0f ) ) * 0.8f, 4.0f );
	} else {
		const double angle = qMin( 1.0, (double)view.height / view.width ) * qTan( qDegreesToRadians( view.fov ) * 0.5 );
		const double distance = qMax( qSqrt( radius ), 32.0 ) * 1.1 / qSin( qAtan( angle ) );
		const double pitch = qDegreesToRadians( view.pitch );
		const double yaw = qDegreesToRadians( view.yaw );
		view.origin[0] -= qCos( pitch ) * qCos( yaw ) * distance;
		view.origin[1] -= qCos( pitch ) * qSin( yaw ) * distance;
		view.origin[2] += qSin( pitch ) * distance;
	}
	UpdateView();
}

/*
================
idLevelView::Fly
================
*/
bool idLevelView::Fly( float seconds ) {
	if ( drag != DRAG_LOOK || flyKeys.isEmpty() ) {
		return false;
	}
	const auto axis = [this]( int plus, int minus ) { return ( flyKeys.contains( plus ) ? 1 : 0 ) - ( flyKeys.contains( minus ) ? 1 : 0 ); };
	const float forward = axis( Qt::Key_W, Qt::Key_S );
	const float right = axis( Qt::Key_D, Qt::Key_A );
	const float up = axis( Qt::Key_E, Qt::Key_Q );
	const float distance = speed * seconds * ( flyKeys.contains( Qt::Key_Shift ) ? 3.0f : 1.0f );
	const float pitch = qDegreesToRadians( view.pitch );
	const float yaw = qDegreesToRadians( view.yaw );

	view.origin[0] += ( forward * qCos( pitch ) * qCos( yaw ) + right * qSin( yaw ) ) * distance;
	view.origin[1] += ( forward * qCos( pitch ) * qSin( yaw ) - right * qCos( yaw ) ) * distance;
	view.origin[2] += ( up - forward * qSin( pitch ) ) * distance;
	UpdateView();
	return true;
}

/*
================
idLevelView::Pan

By a distance in the view
================
*/
void idLevelView::Pan( const QPointF &distance ) {
	isFitted = false;
	if ( view.type == LEVELVIEW_3D ) {
		const float pitch = qDegreesToRadians( view.pitch );
		const float yaw = qDegreesToRadians( view.yaw );
		const float x = -distance.x();
		const float y = distance.y();
		view.origin[0] += x * qSin( yaw ) + y * qSin( pitch ) * qCos( yaw );
		view.origin[1] += -x * qCos( yaw ) + y * qSin( pitch ) * qSin( yaw );
		view.origin[2] += y * qCos( pitch );
	} else {
		view.origin[ view.type == LEVELVIEW_SIDE ? 1 : 0 ] -= distance.x() / view.scale;
		view.origin[ view.type == LEVELVIEW_TOP ? 1 : 2 ] += distance.y() / view.scale;
	}
	UpdateView();
}

/*
================
idLevelView::KeepMouseInside

The camera can be turned without an end, so the mouse comes back in on the other side
================
*/
void idLevelView::KeepMouseInside() {
#ifndef Q_OS_MACOS
	// there it needs a permission that the user has to give
	const QSize		size = ViewSize();
	QPointF			position = mouse;

	if ( mouse.x() < 0.0 || mouse.x() >= size.width() ) {
		position.setX( mouse.x() < 0.0 ? size.width() - 8 : 8 );
	}
	if ( mouse.y() < 0.0 || mouse.y() >= size.height() ) {
		position.setY( mouse.y() < 0.0 ? size.height() - 8 : 8 );
	}
	if ( position != mouse ) {
		const QPoint before = QCursor::pos();
		const QPoint after = before + ( position - mouse ).toPoint();
		QCursor::setPos( after );
		// not every system allows it
		if ( QCursor::pos() == after ) {
			mouse = position;
		}
	}
#endif
}

/*
================
idLevelView::Hover
================
*/
void idLevelView::Hover() {
	if ( editor.IsPicking() ) {
		SetViewCursor( Qt::PointingHandCursor );
		return;
	}
	const int axes = editor.level->IsPainting() ? 0 : editor.level->FindMove( View(), mouse.x(), mouse.y() );

	SetViewCursor( axes == MOVE_CLIP || editor.level->IsPainting() || ( editor.level->IsCreating() && ( !axes || ( axes & MOVE_CREATE ) ) ) ? Qt::CrossCursor : axes ? Qt::SizeAllCursor : Qt::ArrowCursor );
	if ( axes || editor.level->IsCreating() ? editor.level->ClearHover() : editor.level->SetHover( View(), mouse.x(), mouse.y() ) ) {
		editor.UpdateViews();
	}
}

/*
================
idLevelView::StopDrag
================
*/
void idLevelView::StopDrag() {
	if ( drag == DRAG_MOVE ) {
		editor.level->CancelMove();
		editor.UpdateViews();
	}
	drag = DRAG_NONE;
	flyKeys.clear();
	SetViewCursor( Qt::ArrowCursor );
	UpdateView();
}

/*
================
idLevelView::MousePress
================
*/
bool idLevelView::MousePress( QMouseEvent *event ) {
	// what is typed in a field is for what was selected until now
	editor.FinishTyping();
	TakeFocus();
	if ( drag != DRAG_NONE ) {
		return true;		// another button is down
	}
	button = event->button();
	mouse = pressPosition = event->position();
	doubleClicked = false;
	if ( button == Qt::LeftButton ) {
		drag = DRAG_CLICK;
		moveAxes = editor.level->IsPainting() ? 0 : event->modifiers() == Qt::NoModifier ? editor.level->FindMove( View(), mouse.x(), mouse.y() )
				: event->modifiers() == Qt::ShiftModifier ? editor.level->FindExtrude( View(), mouse.x(), mouse.y() ) : 0;
	} else if ( button == Qt::RightButton || button == Qt::MiddleButton ) {
		drag = view.type == LEVELVIEW_3D && button == Qt::RightButton ? DRAG_LOOK : DRAG_PAN;
		SetViewCursor( drag == DRAG_LOOK ? Qt::BlankCursor : Qt::ClosedHandCursor );
		if ( editor.level->ClearHover() ) {
			editor.UpdateViews();
		}
	}
	return true;
}

/*
================
idLevelView::StartDrag

The mouse was pressed and has moved far enough
================
*/
void idLevelView::StartDrag( Qt::KeyboardModifiers modifiers ) {
	const float x = pressPosition.x();
	const float y = pressPosition.y();

	if ( editor.IsPicking() || editor.level->IsPainting() || ( editor.HasCreateTool() && !editor.level->NeedsBox() ) ) {
		// it's still a click
		return;
	}
	if ( editor.level->IsCreating() ) {
		moveAxes = moveAxes ? moveAxes : MOVE_CREATE;
	} else if ( !moveAxes && editor.level->GetTransform() == TRANSFORM_MOVE && view.type != LEVELVIEW_3D && modifiers == Qt::NoModifier ) {
		// something that isn't selected yet can be dragged right away
		editor.Select( View(), x, y, CHANGE_SELECT, false );
		moveAxes = editor.level->FindMove( View(), x, y );
	}
	drag = moveAxes ? DRAG_MOVE : DRAG_RECT;
	if ( moveAxes ) {
		editor.level->BeginMove( View(), x, y, moveAxes );
	}
	if ( editor.level->ClearHover() ) {
		editor.UpdateViews();
	}
}

/*
================
idLevelView::MouseMove
================
*/
bool idLevelView::MouseMove( QMouseEvent *event ) {
	const QPointF	before = mouse;
	const QPointF	distance = event->position() - before;

	mouse = event->position();
	if ( drag == DRAG_CLICK && ( mouse - pressPosition ).manhattanLength() >= DRAG_DISTANCE && !doubleClicked ) {
		StartDrag( event->modifiers() );
	}
	switch ( drag ) {
		case DRAG_NONE:
			Hover();
			break;
		case DRAG_MOVE:
			editor.level->DragMove( View(), mouse.x(), mouse.y(), editor.SnapGrid() );
			editor.SelectionChanged();
			break;
		case DRAG_RECT:
			UpdateView();
			break;
		case DRAG_LOOK:
			// a larger one is from before the mouse was put back in
			if ( qAbs( distance.x() ) < ViewSize().width() / 2 && qAbs( distance.y() ) < ViewSize().height() / 2 ) {
				view.yaw = std::remainder( view.yaw - distance.x() * 0.2, 360.0 );
				view.pitch = qBound( -89.0, view.pitch + distance.y() * 0.2, 89.0 );
				UpdateView();
			}
			KeepMouseInside();
			break;
		case DRAG_PAN:
			Pan( distance );
			break;
		default:
			break;
	}
	return true;
}

/*
================
idLevelView::MouseRelease
================
*/
bool idLevelView::MouseRelease( QMouseEvent *event ) {
	const drag_t			old = drag;
	const float				x = event->position().x();
	const float				y = event->position().y();
	const Qt::KeyboardModifiers	modifiers = event->modifiers();
	const selectChange_t	change = modifiers & Qt::ShiftModifier ? CHANGE_ADD : modifiers & Qt::ControlModifier ? CHANGE_REMOVE : CHANGE_SELECT;

	if ( event->button() != button || drag == DRAG_NONE ) {
		return true;
	}
	mouse = event->position();
	drag = DRAG_NONE;
	if ( old == DRAG_CLICK && editor.IsPicking() ) {
		editor.ClickEntity( View(), x, y );
	} else if ( old == DRAG_CLICK && editor.level->IsPainting() ) {
		editor.ClickPaint( View(), x, y, modifiers );
	} else if ( old == DRAG_CLICK && editor.HasCreateTool() ) {
		editor.ClickCreate( View(), x, y );
	} else if ( old == DRAG_CLICK && !doubleClicked ) {
		editor.Select( View(), x, y, change, modifiers & Qt::AltModifier );
	} else if ( old == DRAG_MOVE ) {
		editor.EndMove( moveAxes & MOVE_EXTRUDE ? "Extrude" : moveAxes & MOVE_ROTATE ? "Rotate" : moveAxes & MOVE_SCALE ? "Scale" : "Move" );
	} else if ( old == DRAG_RECT ) {
		editor.level->SelectRect( View(), pressPosition.x(), pressPosition.y(), x, y, change );
		editor.SelectionChanged();
	}
	flyKeys.clear();
	Hover();
	return true;
}

/*
================
idLevelView::DoubleClick
================
*/
bool idLevelView::DoubleClick( QMouseEvent *event ) {
	MousePress( event );
	if ( button == Qt::LeftButton && event->modifiers() == Qt::NoModifier && !editor.IsPicking() && !editor.HasCreateTool() && !editor.level->IsPainting() ) {
		// the button is still down
		doubleClicked = true;
		editor.DoubleClick( View(), mouse.x(), mouse.y() );
	}
	return true;
}

/*
================
idLevelView::Wheel
================
*/
bool idLevelView::Wheel( QWheelEvent *event ) {
	const float steps = event->angleDelta().y() / 120.0f;

	if ( steps == 0.0f ) {
		return true;
	}
	if ( view.type != LEVELVIEW_3D ) {
		// what is under the mouse stays there
		const QPointF	center( ViewSize().width() * 0.5, ViewSize().height() * 0.5 );
		const QPointF	offset = event->position() - center;
		const float		scale = qBound( MIN_SCALE, view.scale * (float)qPow( 1.2, steps ), MAX_SCALE );
		const float		factor = scale / view.scale;
		Pan( offset * ( 1.0 - 1.0 / factor ) * -1.0 );
		view.scale = scale;
		isFitted = false;
	} else if ( drag == DRAG_LOOK ) {
		speed = qBound( 25.0f, speed * (float)qPow( 1.25, steps ), 12800.0f );
		editor.ShowHint( QString( "Camera speed: %1 units per second" ).arg( qRound( speed ) ) );
		return true;
	} else {
		const float pitch = qDegreesToRadians( view.pitch );
		const float yaw = qDegreesToRadians( view.yaw );
		const float distance = steps * speed * 0.16f;
		view.origin[0] += qCos( pitch ) * qCos( yaw ) * distance;
		view.origin[1] += qCos( pitch ) * qSin( yaw ) * distance;
		view.origin[2] -= qSin( pitch ) * distance;
	}
	UpdateView();
	return true;
}

/*
================
idLevelView::Nudge

By a step of the grid, in the direction that is right or up in the view
================
*/
void idLevelView::Nudge( int right, int up ) {
	const float	step = editor.Grid();
	float		distance[3] = { 0.0f, 0.0f, 0.0f };

	if ( view.type == LEVELVIEW_3D ) {
		// up goes away from the camera, along the closest axis
		const int turns = qRound( view.yaw / 90.0f ) & 3;
		static const int forward[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
		distance[0] = ( forward[ turns ][0] * up + forward[ turns ][1] * right ) * step;
		distance[1] = ( forward[ turns ][1] * up - forward[ turns ][0] * right ) * step;
	} else {
		distance[ view.type == LEVELVIEW_SIDE ? 1 : 0 ] = right * step;
		distance[ view.type == LEVELVIEW_TOP ? 1 : 2 ] = up * step;
	}
	editor.Move( distance );
}

/*
================
idLevelView::KeyPress
================
*/
bool idLevelView::KeyPress( QKeyEvent *event ) {
	const int key = event->key();

	if ( drag == DRAG_LOOK ) {
		if ( !event->isAutoRepeat() ) {
			flyKeys.insert( key );
			editor.StartFlying();
		}
		return true;
	}
	if ( key == Qt::Key_Escape && drag != DRAG_NONE ) {
		StopDrag();
		editor.SelectionChanged();
		return true;
	}
	if ( drag != DRAG_NONE ) {
		return true;
	}
	if ( event->matches( QKeySequence::SelectAll ) ) {
		editor.level->SelectAll();
		editor.SelectionChanged();
		return true;
	}
	if ( event->matches( QKeySequence::Copy ) ) {
		editor.Copy();
		return true;
	}
	// for whole objects, this cuts on some systems
	if ( ( key == Qt::Key_Delete || key == Qt::Key_Backspace ) && event->modifiers() == Qt::ShiftModifier && editor.level->GetSelectMode() < SELECT_MESHES ) {
		editor.UseMeshTool( MESHTOOL_DISSOLVE );
		return true;
	}
	if ( event->matches( QKeySequence::Cut ) ) {
		if ( editor.Copy() ) {
			editor.Delete();
		}
		return true;
	}
	if ( event->matches( QKeySequence::Paste ) ) {
		editor.Paste();
		return true;
	}
	if ( key == Qt::Key_D && event->modifiers() == Qt::ControlModifier ) {
		editor.Duplicate();
		return true;
	}
	if ( key == Qt::Key_F && event->modifiers() == Qt::ShiftModifier ) {
		editor.Flip();
		return true;
	}
	if ( key == Qt::Key_T && event->modifiers() == Qt::ShiftModifier ) {
		editor.ApplyMaterial();
		return true;
	}
	if ( key == Qt::Key_H && event->modifiers() == Qt::ShiftModifier ) {
		editor.ShowAll();
		return true;
	}
	if ( ( event->modifiers() & ~Qt::KeypadModifier ) == Qt::AltModifier && editor.SetViewModeForKey( key ) ) {
		return true;
	}
	// the keypad has the arrows too
	if ( event->modifiers() & ~Qt::KeypadModifier ) {
		return false;
	}
	switch ( key ) {
		case Qt::Key_1:
		case Qt::Key_2:
		case Qt::Key_3:
		case Qt::Key_4:
		case Qt::Key_5:
			editor.SetMode( (selectMode_t)( key - Qt::Key_1 ) );
			return true;
		case Qt::Key_Space:
			editor.SetMode( (selectMode_t)( ( editor.level->GetSelectMode() + 1 ) % NUM_SELECTMODES ) );
			return true;
		case Qt::Key_B:
			editor.SetCreating( !editor.HasCreateTool() );
			return true;
		case Qt::Key_C:
			editor.NextClip();
			return true;
		case Qt::Key_X:
			editor.SetPainting( !editor.level->IsPainting() );
			return true;
		case Qt::Key_Return:
		case Qt::Key_Enter:
			if ( editor.level->GetClip() != CLIP_NONE ) {
				editor.FinishClip();
				return true;
			}
			if ( !editor.level->IsCreating() ) {
				return false;
			}
			editor.FinishCreate();
			return true;
		case Qt::Key_Delete:
		case Qt::Key_Backspace:
			editor.Delete();
			return true;
		case Qt::Key_BracketLeft:
			editor.ChangeGrid( -1 );
			return true;
		case Qt::Key_BracketRight:
			editor.ChangeGrid( 1 );
			return true;
		case Qt::Key_F:
			editor.Frame();
			return true;
		case Qt::Key_H:
			editor.HideSelection();
			return true;
		case Qt::Key_O:
			editor.SetOverriding( !editor.level->IsOverriding() );
			return true;
		case Qt::Key_W:
			editor.SetTransform( TRANSFORM_MOVE );
			return true;
		case Qt::Key_R:
			editor.SetTransform( TRANSFORM_ROTATE );
			return true;
		case Qt::Key_E:
			editor.SetTransform( TRANSFORM_SCALE );
			return true;
		case Qt::Key_L:
			editor.UseMeshTool( MESHTOOL_BEVEL );
			return true;
		case Qt::Key_J:
			editor.UseMeshTool( MESHTOOL_BRIDGE );
			return true;
		case Qt::Key_P:
			editor.UseMeshTool( MESHTOOL_FILL );
			return true;
		case Qt::Key_V:
			editor.UseMeshTool( MESHTOOL_CONNECT );
			return true;
		case Qt::Key_M:
			editor.UseMeshTool( MESHTOOL_MERGE );
			return true;
		case Qt::Key_S:
			editor.UseMeshTool( MESHTOOL_SMOOTH );
			return true;
		case Qt::Key_T:
			editor.SetShowSpecial( view.type, !view.showSpecial );
			return true;
		case Qt::Key_Escape:
			editor.Escape();
			return true;
		case Qt::Key_Left:
			Nudge( -1, 0 );
			return true;
		case Qt::Key_Right:
			Nudge( 1, 0 );
			return true;
		case Qt::Key_Up:
			Nudge( 0, 1 );
			return true;
		case Qt::Key_Down:
			Nudge( 0, -1 );
			return true;
		case Qt::Key_PageUp:
		case Qt::Key_PageDown: {
			const float distance[3] = { 0.0f, 0.0f, key == Qt::Key_PageUp ? editor.Grid() : -editor.Grid() };
			editor.Move( distance );
			return true;
		}
		default:
			return false;
	}
}

/*
================
idLevelView::HandleEvent
================
*/
bool idLevelView::HandleEvent( QEvent *event ) {
	if ( !editor.level ) {
		return false;
	}
	switch ( event->type() ) {
		case QEvent::MouseButtonPress:
			return MousePress( static_cast<QMouseEvent *>( event ) );
		case QEvent::MouseMove:
			return MouseMove( static_cast<QMouseEvent *>( event ) );
		case QEvent::MouseButtonRelease:
			return MouseRelease( static_cast<QMouseEvent *>( event ) );
		case QEvent::MouseButtonDblClick:
			return DoubleClick( static_cast<QMouseEvent *>( event ) );
		case QEvent::Wheel:
			return Wheel( static_cast<QWheelEvent *>( event ) );
		case QEvent::KeyPress:
			return KeyPress( static_cast<QKeyEvent *>( event ) );
		case QEvent::KeyRelease:
			if ( !static_cast<QKeyEvent *>( event )->isAutoRepeat() ) {
				flyKeys.remove( static_cast<QKeyEvent *>( event )->key() );
			}
			return false;
		case QEvent::DragEnter:
		case QEvent::DragMove: {
			QDropEvent *drop = static_cast<QDropEvent *>( event );
			if ( !idLevelEditor::CanDrop( drop->mimeData() ) ) {
				return false;
			}
			drop->setDropAction( Qt::CopyAction );
			return true;
		}
		case QEvent::Drop: {
			QDropEvent *drop = static_cast<QDropEvent *>( event );
			if ( !idLevelEditor::CanDrop( drop->mimeData() ) ) {
				return false;
			}
			drop->setDropAction( Qt::CopyAction );
			editor.Drop( drop->mimeData(), View(), drop->position().x(), drop->position().y() );
			return true;
		}
		case QEvent::Leave:
			if ( drag == DRAG_NONE && editor.level->ClearHover() ) {
				editor.UpdateViews();
			}
			return false;
		case QEvent::FocusOut:
			// the button or the keys can be released in another window
			if ( drag != DRAG_NONE ) {
				StopDrag();
			}
			return false;
		default:
			return false;
	}
}

/*
===============================================================================

	idLevelPane

===============================================================================
*/

static const int PANE_BORDER = 3;

/*
================
idLevelPane::idLevelPane
================
*/
idLevelPane::idLevelPane( const QString &viewName, QWidget *view, QMenu *menu ) {
	QVBoxLayout *layout = new QVBoxLayout( this );

	layout->setContentsMargins( PANE_BORDER, 0, PANE_BORDER, PANE_BORDER );
	layout->setSpacing( 0 );
	button = new QToolButton;
	button->setObjectName( "viewMenu" );
	button->setText( viewName );
	button->setAutoRaise( true );
	button->setFocusPolicy( Qt::NoFocus );
	button->setFixedHeight( fontMetrics().height() + 6 );
	if ( menu ) {
		button->setMenu( menu );
		button->setPopupMode( QToolButton::InstantPopup );
		button->setToolTip( "What this view shows" );
	} else {
		button->setEnabled( false );
	}
	layout->addWidget( button, 0, Qt::AlignLeft );
	layout->addWidget( view, 1 );
}

/*
================
idLevelPane::SetName
================
*/
void idLevelPane::SetName( const QString &viewName ) {
	button->setText( viewName );
	button->adjustSize();
	update();				// the text of the outline is next to it
}

/*
================
idLevelPane::Name
================
*/
QString idLevelPane::Name() const {
	return button->text();
}

/*
================
idLevelPane::SetOutline
================
*/
void idLevelPane::SetOutline( const QString &outlineText, const QColor &outlineColor ) {
	if ( outlineText != text || outlineColor != color ) {
		text = outlineText;
		color = outlineColor;
		setToolTip( text );
		update();
	}
}

/*
================
idLevelPane::paintEvent
================
*/
void idLevelPane::paintEvent( QPaintEvent * ) {
	QPainter	painter( this );
	QFont		bold = font();
	QRect		area( button->geometry().right() + 8, 0, 0, button->height() );
	const bool	isOpen = !text.isEmpty();

	painter.fillRect( rect(), isOpen ? color : idEditorStyle::Color( COLOR_TITLE ) );
	if ( isOpen ) {
		bold.setBold( true );
		area.setRight( width() - 6 );
		painter.setFont( bold );
		painter.setPen( Qt::white );
		painter.drawText( area, Qt::AlignLeft | Qt::AlignVCenter, painter.fontMetrics().elidedText( text, Qt::ElideRight, area.width() ) );
	}
}

/*
===============================================================================

	idLevelFlatView

===============================================================================
*/

/*
================
idLevelFlatView::idLevelFlatView
================
*/
idLevelFlatView::idLevelFlatView( idLevelEditor &levelEditor, levelViewType_t type ) : idLevelView( levelEditor, type ) {
	static const char *names[NUM_LEVELVIEWS] = { "3D view", "Top view", "Front view", "Side view" };

	setAccessibleName( names[ type ] );
	setFocusPolicy( Qt::StrongFocus );
	setMouseTracking( true );
	setAcceptDrops( true );
	setMinimumSize( 80, 60 );
}

/*
================
idLevelFlatView::event
================
*/
bool idLevelFlatView::event( QEvent *event ) {
	if ( HandleEvent( event ) ) {
		event->accept();
		return true;
	}
	return QWidget::event( event );
}

/*
================
idLevelFlatView::resizeEvent
================
*/
void idLevelFlatView::resizeEvent( QResizeEvent *event ) {
	levelSelection_t info;

	QWidget::resizeEvent( event );
	if ( isFitted && editor.level ) {
		editor.level->GetSelection( info );
		// the selection would be shown instead
		frameLater = ( info.num == 0 );
	}
}

/*
================
idLevelFlatView::DrawGrid
================
*/
void idLevelFlatView::DrawGrid( QPainter &painter ) {
	const double	scale = view.scale;
	const double	centerX = view.origin[ view.type == LEVELVIEW_SIDE ? 1 : 0 ];
	const double	centerY = view.origin[ view.type == LEVELVIEW_TOP ? 1 : 2 ];
	double			step = editor.Grid();
	QList<QLineF>	lines[3];

	while ( step * scale < GRID_PIXELS ) {
		step *= 2.0;
	}
	// every eighth one and the one at 0 can be seen better
	const auto add = [&lines]( double n, const QLineF &line ) { lines[ n == 0.0 ? 2 : std::fmod( n, 8.0 ) == 0.0 ? 1 : 0 ].append( line ); };
	for ( double n = std::ceil( ( centerX - width() * 0.5 / scale ) / step ); ; n += 1.0 ) {
		const double x = width() * 0.5 + ( n * step - centerX ) * scale;
		if ( x > width() ) {
			break;
		}
		add( n, QLineF( x, 0, x, height() ) );
	}
	for ( double n = std::ceil( ( centerY - height() * 0.5 / scale ) / step ); ; n += 1.0 ) {
		const double y = height() * 0.5 - ( n * step - centerY ) * scale;
		if ( y < 0.0 ) {
			break;
		}
		add( n, QLineF( 0, y, width(), y ) );
	}
	const QColor colors[3] = { QColor( 43, 46, 51 ), QColor( 56, 60, 66 ), QColor( 88, 94, 104 ) };
	for ( int i = 0; i < 3; i++ ) {
		painter.setPen( colors[i] );
		painter.drawLines( lines[i] );
	}
}

/*
================
idLevelFlatView::paintEvent
================
*/
void idLevelFlatView::paintEvent( QPaintEvent * ) {
	QPainter			painter( this );
	int					num;

	painter.fillRect( rect(), QColor( 33, 36, 41 ) );
	if ( !editor.level ) {
		return;
	}
	if ( frameLater ) {
		levelSelection_t	info;
		float				mins[3], maxs[3];

		editor.level->GetBounds( mins, maxs );
		Frame( mins, maxs );
		editor.level->GetSelection( info );
		isFitted = ( info.num == 0 );
	}
	View();
	if ( editor.ShowsGrid() ) {
		DrawGrid( painter );
	}

	const levelTriangleFill_t *fills = editor.level->GetFills( view, num );
	painter.setPen( Qt::NoPen );
	for ( int i = 0; i < num; i++ ) {
		const QPointF corners[3] = { QPointF( fills[i].x[0], fills[i].y[0] ), QPointF( fills[i].x[1], fills[i].y[1] ), QPointF( fills[i].x[2], fills[i].y[2] ) };
		QColor color( (QRgb)fills[i].color );
		color.setAlpha( 90 );
		painter.setBrush( color );
		painter.drawPolygon( corners, 3 );
	}
	painter.setBrush( Qt::NoBrush );

	// lines of the same color are next to each other
	const levelLine_t *lines = editor.level->GetLines( view, num );
	QList<QLineF> sameLines;
	for ( int i = 0; i < num; i++ ) {
		sameLines.append( QLineF( lines[i].x1, lines[i].y1, lines[i].x2, lines[i].y2 ) );
		if ( i + 1 == num || lines[ i + 1 ].color != lines[i].color || lines[ i + 1 ].thick != lines[i].thick ) {
			painter.setPen( QPen( QColor( (QRgb)lines[i].color ), lines[i].thick ? 2.0 : 1.0 ) );
			painter.drawLines( sameLines );
			sameLines.clear();
		}
	}
	const levelPoint_t *points = editor.level->GetPoints( view, num );
	for ( int i = 0; i < num; i++ ) {
		painter.fillRect( QRectF( points[i].x - 3.0, points[i].y - 3.0, 6.0, 6.0 ), QColor( (QRgb)points[i].color ) );
	}

	if ( const float *box = Rect() ) {
		painter.setPen( QPen( idEditorStyle::Color( COLOR_ACCENT_BRIGHT ), 1.0, Qt::DashLine ) );
		painter.drawRect( QRectF( QPointF( box[0], box[1] ), QPointF( box[2], box[3] ) ) );
	}
}

/*
===============================================================================

	idLevelWindow

===============================================================================
*/

/*
================
idLevelWindow::idLevelWindow
================
*/
idLevelWindow::idLevelWindow( idLevelEditor &levelEditor ) : idLevelView( levelEditor, LEVELVIEW_3D ) {
	container = QWidget::createWindowContainer( this );
	container->setAccessibleName( "3D view" );
	container->setFocusPolicy( Qt::StrongFocus );
	container->setMinimumSize( 120, 90 );
	statsTimer.setSingleShot( true );
	statsTimer.setTimerType( Qt::PreciseTimer );
	connect( &statsTimer, &QTimer::timeout, this, [this]() { DrawNow(); } );
}

/*
================
idLevelWindow::UpdateView
================
*/
void idLevelWindow::UpdateView() {
	// other frames in between would make the frame rate look higher
	if ( !statsTimer.isActive() ) {
		DrawSoon();
	}
}

/*
================
idLevelWindow::Draw
================
*/
void idLevelWindow::Draw( int window ) {
	const QSize		pixels = PixelSize();
	const bool		showedStats = levelEngine->ShowsStats();
	QElapsedTimer	drawTime;

	drawTime.start();
	if ( editor.level && !editor.level->Render( window, View(), pixels.width(), pixels.height(), editor.Time(), editor.ShowsGrid(), editor.Grid(), Rect() ) ) {
		editor.ShowHint( QString::fromUtf8( editor.level->GetError() ) );
		return;
	}

	// The view is usually only drawn after a change. But a frame rate needs one frame after the other, like in the game,
	// and at most as many as the display shows. The last one removes the numbers
	if ( showedStats || levelEngine->ShowsStats() ) {
		const double frameTime = 1000.0 / qMax( screen()->refreshRate(), 60.0 );
		statsTimer.start( qMax( 0, (int)( frameTime - drawTime.nsecsElapsed() * 0.000001 ) ) );
	}
}

/*
================
idLevelWindow::event
================
*/
bool idLevelWindow::event( QEvent *event ) {
	if ( HandleEvent( event ) ) {
		event->accept();
		return true;
	}
	return idEngineWindow::event( event );
}
