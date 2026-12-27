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

#ifndef __LISTPOPUP_H__
#define __LISTPOPUP_H__

#include <QtWidgets/QFrame>

#include <functional>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

/*
===============================================================================

	A list below a button to pick one row from, with a search that also works with
	the keyboard alone. It deletes itself when it closes.

===============================================================================
*/

class idListPopup : public QFrame {
public:
							// the name of what is picked is in the first column
							idListPopup( const QString &hint, const QStringList &headers, const QList<int> &widths, const QList<QStringList> &rows, QWidget *parent );

	void					Select( const QString &name );
							// below the widget, or above it if there isn't enough space
	void					ShowAt( const QWidget *anchor );

	std::function<void( const QStringList &columns )>	onPick;

	// for the self test
	QLineEdit *				search;
	QTreeWidget *			list;
	void					PickCurrent();

protected:
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;

private:
	void					Filter();
};

#endif /* !__LISTPOPUP_H__ */
