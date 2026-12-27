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

#ifndef __BLOCKTREE_H__
#define __BLOCKTREE_H__

#include <QtCore/QSet>
#include <QtWidgets/QWidget>

#include <functional>

#include "tools/editor/DeclDocument.h"

class QLineEdit;
class QMenu;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class idDeclForm;

/*
===============================================================================

	The blocks of a decl, like the stages of a particle, with the decl itself at the
	top. The form shows the properties of the current one.

	Several blocks can be selected if they are in the same one. They are moved by
	dragging them.

===============================================================================
*/

class idBlockTree : public QWidget {
public:
							idBlockTree( idDeclDocument &declDocument, idDeclForm *declForm );

							// call this when the text has changed. It also brings the form up to date
	void					Update();
							// true for a decl that has blocks, or that can have some
	bool					IsNeeded() const;
							// the last one is the current one
	void					Select( const QList<blockPath_t> &paths );

	void					Add( const QString &type );
	void					Duplicate();
	void					Remove();
							// The place is one between the blocks as they are now, with the selected ones still there
	void					MoveTo( int before );
	void					MoveBy( int direction );
	void					Copy();
	void					Paste();

	// for the self test
	QTreeWidget *			tree;
	QLineEdit *				nameField;
	QToolButton *			addButton;
	const blockPath_t &		Current() const { return current; }

private:
	idDeclDocument &		document;
	idDeclForm *			form;
	bool					updating;
	blockPath_t				current;
	QList<blockPath_t>		selection;			// from the top to the bottom, all in the same block
	QToolButton *			duplicateButton;
	QToolButton *			upButton;
	QToolButton *			downButton;
	QToolButton *			removeButton;

	blockPath_t				Parent() const { return current.mid( 0, current.size() - 1 ); }
	int						NumSiblings() const;
	blockPath_t				AddPlace() const;
	void					FillAddMenu( QMenu &menu );
	void					FillMenu( QMenu &menu );
	void					ShowAddMenu();
	void					SelectionChanged();
	void					AddItems( QTreeWidgetItem *parent, const docBlock_t &block, const blockPath_t &path, const QSet<blockPath_t> &closed );
	QTreeWidgetItem *		FindItem( const blockPath_t &path ) const;
	void					UpdateButtons();
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
};

#endif /* !__BLOCKTREE_H__ */
