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


#ifndef __ENGINEWINDOW_H__
#define __ENGINEWINDOW_H__

#include <QtGui/QWindow>

#include "tools/editor/ViewportEngine.h"

/*
===============================================================================

	A window that the engine draws to. QWidget::createWindowContainer puts it into a
	widget.

	The engine starts one graphics device without any window, and each of these has a
	swap chain of its own.

===============================================================================
*/

class idEngineWindow : public QWindow {
public:
							idEngineWindow();
	virtual					~idEngineWindow() override { RemoveWindow(); }

							// call this before there is a QApplication
	static void				PrepareApplication();
							// what the engine has to know to start its graphics. The texts stay valid
	static viewportGraphics_t	Graphics( bool validation );

							// in real pixels
	QSize					PixelSize() const { return size() * devicePixelRatio(); }
							// returns false if there is nothing to draw to
	bool					DrawNow();
							// once, no matter how often it's called until then
	void					DrawSoon();
							// all windows, because a command or a CVar can change what they show
	static void				DrawAllSoon();

protected:
							// the number of the window for the engine
	virtual void			Draw( int window ) = 0;
	virtual bool			event( QEvent *event ) override;
	virtual void			exposeEvent( QExposeEvent *event ) override;

private:
	int						number;				// or -1
	bool					waiting;

	bool					AddWindow();
	void					RemoveWindow();
	static unsigned long long	CreateVulkanSurface( void *vulkanInstance, void *owner );
};

#endif /* !__ENGINEWINDOW_H__ */
