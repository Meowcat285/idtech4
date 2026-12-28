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

#ifndef __EDITORSTYLE_H__
#define __EDITORSTYLE_H__

#include <QtGui/QIcon>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QProxyStyle>

#include <functional>

class QApplication;
class QLineEdit;

/*
===============================================================================

	The look of the editor and the launcher.

	It draws the controls itself on top of Qt's Fusion style, so it's the same on
	every system. Code that uses it only needs normal Qt widgets.
	The gallery in StyleGallery.cpp shows all of them.

===============================================================================
*/

typedef enum {
	COLOR_WINDOW,			// panels, toolbars and dialogs
	COLOR_VIEW,				// lists, trees, tables and text
	COLOR_VIEW_ALTERNATE,	// every second row, if a view uses that
	COLOR_FIELD,			// where something can be typed
	COLOR_FIELD_DISABLED,
	COLOR_BUTTON_TOP,		// buttons go from this color to the next one
	COLOR_BUTTON_BOTTOM,
	COLOR_BUTTON_EDGE,		// light line at the top of a button
	COLOR_BORDER,
	COLOR_TITLE,			// titles of docks, tabs that aren't selected
	COLOR_TEXT,
	COLOR_TEXT_FAINT,		// hints in empty fields, dotted lines
	COLOR_TEXT_DISABLED,
	COLOR_ACCENT,			// background of what is selected
	COLOR_ACCENT_INACTIVE,	// the same in a window that isn't active
	COLOR_ACCENT_BRIGHT,	// the field with the focus, and text that stands out
	COLOR_WARNING,
	COLOR_ERROR,
	NUM_EDITORCOLORS
} editorColor_t;

typedef enum {
	ICON_NEW,
	ICON_OPEN,
	ICON_SAVE,
	ICON_FOLDER,
	ICON_SEARCH,
	ICON_SETTINGS,
	ICON_ADD,
	ICON_REMOVE,
	ICON_CLOSE,
	ICON_UNDOCK,
	ICON_BACK,
	ICON_FORWARD,
	ICON_UP,
	ICON_DOWN,
	ICON_UNDO,
	ICON_REDO,
	ICON_PLAY,
	ICON_EXPORT,
	ICON_LIST,
	ICON_GRID,
	ICON_SAVE_ALL,
	ICON_BROWSER,
	ICON_LOCKED,
	ICON_UNLOCKED,
	ICON_MENU,
	ICON_FAVORITE,
	ICON_EDIT,
	ICON_CLEAR,
	ICON_VISIBLE,
	ICON_HIDDEN,
	NUM_EDITORICONS
} editorIcon_t;

class idEditorStyle : public QProxyStyle {
public:
							idEditorStyle();

							// call it before creating any widget
	static void				Apply( QApplication &app );
	static QColor			Color( editorColor_t color );
							// drawn at any size, in the color of the text around it
	static QIcon			Icon( editorIcon_t icon );

	virtual QPalette		standardPalette() const override;
	virtual void			polish( QWidget *widget ) override;
	using					QProxyStyle::polish;
	virtual void			drawPrimitive( PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget ) const override;
	virtual void			drawControl( ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget ) const override;
	virtual void			drawComplexControl( ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const override;
	virtual QSize			sizeFromContents( ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget ) const override;
	virtual int				pixelMetric( PixelMetric metric, const QStyleOption *option, const QWidget *widget ) const override;
	virtual int				styleHint( StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData ) const override;
	virtual QIcon			standardIcon( StandardPixmap standardIcon, const QStyleOption *option, const QWidget *widget ) const override;

private:
	void					DrawTab( const QStyleOption *option, QPainter *painter ) const;
	void					DrawDockTitle( const QStyleOption *option, QPainter *painter, const QWidget *widget ) const;
	void					DrawComboBox( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const;
	void					DrawSpinBox( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const;
	void					DrawScrollBar( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const;
	void					DrawSlider( const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget ) const;
};

/*
===============================================================================

	idPropertyLabel, idPropertyForm

	Names and values of properties, with a dotted line from each name to its value.
	A name can have an arrow to fold what belongs to it, and a heart if it's one of
	the user's favorites. Both are in the space that SetIndent leaves.

===============================================================================
*/

class idPropertyLabel : public QLabel {
public:
	explicit				idPropertyLabel( const QString &text, QWidget *parent = NULL );

							// for a value that isn't the default or the inherited one
	void					SetModified( bool modified );
							// free space before the name
	void					SetIndent( int indent );
	void					SetDotted( bool dotted );
	void					SetFavorite( bool favorite );
							// for a name on the color of what is selected
	void					SetSelected( bool selected );
							// marks these words in the name
	void					SetFound( const QStringList &words );
	void					SetArrow( bool visible, bool expanded );

							// a click on the name or its arrow
	std::function<void()>	onClick;
							// If these are set, the name can be dragged and a click is when the button is released.
							// They get the place of the mouse on the screen
	std::function<void( const QPoint &position )>	onDrag;
	std::function<void( const QPoint &position )>	onDrop;

	virtual QSize			sizeHint() const override;
							// never cuts off the name
	virtual QSize			minimumSizeHint() const override { return QLabel::sizeHint(); }

protected:
	virtual void			paintEvent( QPaintEvent *event ) override;
	virtual void			mousePressEvent( QMouseEvent *event ) override;
	virtual void			mouseMoveEvent( QMouseEvent *event ) override;
	virtual void			mouseReleaseEvent( QMouseEvent *event ) override;

private:
	bool					pressed;
	bool					dragging;
	QPoint					pressPosition;
	bool					dotted;
	bool					favorite;
	bool					arrow;
	bool					expanded;
	bool					modified;
	bool					selected;
	QStringList				found;

	void					UpdateColor();
};

class idPropertyForm : public QFormLayout {
public:
	explicit				idPropertyForm( QWidget *parent = NULL ) : QFormLayout( parent ) {}

	idPropertyLabel *		AddProperty( const QString &name, QWidget *value );
	idPropertyLabel *		AddProperty( const QString &name, QLayout *value );

	virtual void			setGeometry( const QRect &rect ) override;
};

// a field with a magnifying glass and a button that clears it
QLineEdit *					CreateSearchField( const QString &hint, QWidget *parent = NULL );

#endif /* !__EDITORSTYLE_H__ */
