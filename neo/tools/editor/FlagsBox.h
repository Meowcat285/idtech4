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

#ifndef __FLAGSBOX_H__
#define __FLAGSBOX_H__

#include <QtCore/QPointer>
#include <QtCore/QStringList>
#include <QtWidgets/QComboBox>

#include <functional>

class QFrame;
class QListWidget;
class QListWidgetItem;

/*
===============================================================================

	Shows the flags that are set, and opens a list with a checkbox for each one. The
	list stays open while they are changed.

===============================================================================
*/

class idFlagsBox : public QComboBox {
public:
							idFlagsBox( const QStringList &flags );

							// the names of the flags that are set, separated by spaces
	void					SetFlags( const QString &value );
	void					CheckAll( bool checked );
	virtual void			showPopup() override;
	virtual void			hidePopup() override;

	std::function<void( const QString &value )>	onEdited;

	// for the self test
	QPointer<QFrame>		popup;
	QPointer<QListWidget>	list;
	void					Toggle( QListWidgetItem *item );

protected:
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
	virtual void			wheelEvent( QWheelEvent *event ) override;

private:
	QStringList				options;
	QStringList				set;			// also has names that aren't an option

	int						FindFlag( const QString &name ) const;
	void					Changed();
	void					UpdateList();
};

#endif /* !__FLAGSBOX_H__ */
