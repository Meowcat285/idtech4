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

#ifndef __CLASSBOX_H__
#define __CLASSBOX_H__

#include <QtCore/QPointer>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFrame>

#include <functional>

class QLineEdit;
class QTreeWidget;

/*
===============================================================================

	The list of all classes that an entityDef can have, with a search. Classes from
	scripts come first.

===============================================================================
*/

class idClassPopup : public QFrame {
public:
							idClassPopup( const QString &current, QWidget *parent );

	std::function<void( const QString &name )>	onPick;

	// for the self test
	QLineEdit *				search;
	QTreeWidget *			list;
	void					PickCurrent();

protected:
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;

private:
	void					Filter();
};

/*
===============================================================================

	Shows a class, and opens the list when it's clicked.

===============================================================================
*/

class idClassBox : public QComboBox {
public:
							idClassBox();

	void					SetClass( const QString &name );
	virtual void			showPopup() override;
	virtual void			hidePopup() override;

	std::function<void( const QString &name )>	onPick;

	// for the self test
	bool					IsKnown() const { return known; }
	QPointer<idClassPopup>	popup;

protected:
	virtual void			wheelEvent( QWheelEvent *event ) override;

private:
	bool					known;
};

#endif /* !__CLASSBOX_H__ */
