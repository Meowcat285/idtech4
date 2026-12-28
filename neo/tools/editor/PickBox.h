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

#ifndef __PICKBOX_H__
#define __PICKBOX_H__

#include <QtCore/QPointer>
#include <QtWidgets/QComboBox>

#include <functional>

#include "tools/editor/ListPopup.h"

/*
===============================================================================

	Shows one name, and opens a list with a search and more about each name when it's
	clicked. For names that a plain list doesn't explain, or that are too many for it.

===============================================================================
*/

class idPickBox : public QComboBox {
public:
							idPickBox();

							// can be a name that isn't in the list
	void					SetName( const QString &name );
	QString					Name() const { return currentText(); }
	virtual void			showPopup() override;
	virtual void			hidePopup() override;

	std::function<void( const QString &name )>	onPick;

	// for the self test
	QPointer<idListPopup>	popup;

protected:
							// makes the list each time it's opened
	virtual idListPopup *	CreateList() = 0;
	virtual void			wheelEvent( QWheelEvent *event ) override;
};

/*
===============================================================================

	Shows the class of an entityDef, and lists all classes that it can have. Classes
	from scripts come first.

===============================================================================
*/

class idClassBox : public idPickBox {
public:
							idClassBox();

	void					SetClass( const QString &name );

	// for the self test
	bool					IsKnown() const { return known; }

protected:
	virtual idListPopup *	CreateList() override;

private:
	bool					known;
};

/*
===============================================================================

	Shows the type of a new decl, and lists all types that new decls can have, with
	what they are for. Types from scripts come first.

===============================================================================
*/

class idDeclTypeBox : public idPickBox {
public:
							idDeclTypeBox();

protected:
	virtual idListPopup *	CreateList() override;
};

#endif /* !__PICKBOX_H__ */
