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


#ifndef __LEVELTREE_H__
#define __LEVELTREE_H__

#include <QtCore/QAbstractItemModel>
#include <QtCore/QSet>
#include <QtWidgets/QWidget>

#include <vector>

#include "tools/editor/LevelEngine.h"

class QLineEdit;
class QMenu;
class QSortFilterProxyModel;
class QToolButton;
class QTreeView;
class idLevelEditor;

/*
===============================================================================

	Everything that is in a level, with what is in its prefabs.

	The engine lists the items after each change. If they are the same ones as
	before, only their names and colors are updated.

===============================================================================
*/

typedef struct treeItem_s {
	QByteArray				path;
	int						parent;
	int						row;
	std::vector<int>		children;
	QString					type;
	QString					name;
	QString					info;
	int						flags;
	bool					faint;				// it or something around it is hidden

							// "bulb", or what it is if it has no name
	QString					Label() const;
} treeItem_t;

class idLevelTreeModel : public QAbstractItemModel {
public:
	enum {
		COLUMN_NAME,
		COLUMN_INFO,
		COLUMN_VISIBLE,
		COLUMN_LOCKED,
		NUM_COLUMNS
	};

	explicit				idLevelTreeModel( idLevelEditor &levelEditor ) : editor( levelEditor ) {}

							// returns true if there are other items than before
	bool					Update();
	const treeItem_t &		Item( const QModelIndex &index ) const { return items[ index.internalId() ]; }
	const std::vector<treeItem_t> &	Items() const { return items; }
	QModelIndex				Index( int item, int column = COLUMN_NAME ) const { return createIndex( items[ item ].row, column, (quintptr)item ); }

	virtual QModelIndex		index( int row, int column, const QModelIndex &parent = QModelIndex() ) const override;
	virtual QModelIndex		parent( const QModelIndex &index ) const override;
	virtual int				rowCount( const QModelIndex &parent = QModelIndex() ) const override;
	virtual int				columnCount( const QModelIndex &parent = QModelIndex() ) const override;
	virtual QVariant		data( const QModelIndex &index, int role ) const override;
	virtual bool			setData( const QModelIndex &index, const QVariant &value, int role ) override;
	virtual Qt::ItemFlags	flags( const QModelIndex &index ) const override;

private:
	idLevelEditor &			editor;
	std::vector<treeItem_t>	items;
	std::vector<int>		roots;
};

class idLevelTree : public QWidget {
public:
	explicit				idLevelTree( idLevelEditor &levelEditor );

							// after the level or the selection has changed
	void					Update();

	// for the self test
	idLevelTreeModel *		model;
	QTreeView *				view;
	QLineEdit *				search;
	QToolButton *			prefabButton;
							// The item with these names, like "lamp_1/bulb". Not valid if there is none
	QModelIndex				Find( const QString &names ) const;
	void					Click( const QString &names, int column = idLevelTreeModel::COLUMN_NAME );
	void					FillMenu( QMenu &menu, const QModelIndex &index );

protected:
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;

private:
	idLevelEditor &			editor;
	QSortFilterProxyModel *	filter;
	QSet<QByteArray>		expanded;
	QList<QByteArray>		selected;			// what the engine has selected
	bool					updating;

	void					SelectionChanged();
	bool					ClickState( const QModelIndex &index );
	void					RestoreExpanded();
};

#endif /* !__LEVELTREE_H__ */
