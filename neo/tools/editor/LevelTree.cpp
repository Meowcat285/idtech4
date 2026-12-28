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


#include <QtCore/QSortFilterProxyModel>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/LevelEditor.h"
#include "tools/editor/LevelTree.h"
#include "tools/style/EditorStyle.h"

/*
===============================================================================

	idLevelTreeModel

===============================================================================
*/

/*
================
treeItem_s::Label
================
*/
QString treeItem_s::Label() const {
	return name.isEmpty() ? type.left( 1 ).toUpper() + type.mid( 1 ) : name;
}

class idTreeCollector : public idLevelTreeVisitor {
public:
	std::vector<treeItem_t>	items;
	std::vector<int>		roots;

	virtual void			Item( const levelTreeItem_t &item ) override {
								std::vector<int> &siblings = item.parent < 0 ? roots : items[ item.parent ].children;
								const int row = (int)siblings.size();
								const bool faint = ( item.flags & ( LEVELTREE_HIDDEN | LEVELTREE_DISABLED ) ) || ( item.parent >= 0 && items[ item.parent ].faint );
								siblings.push_back( (int)items.size() );
								items.push_back( { QByteArray( item.path ), item.parent, row, {}, QString::fromUtf8( item.type ).toLower(), QString::fromUtf8( item.name ), QString::fromUtf8( item.info ), item.flags, faint } );
							}
};

/*
================
idLevelTreeModel::Update
================
*/
bool idLevelTreeModel::Update() {
	idTreeCollector collector;

	editor.level->GetTree( collector );
	bool same = ( collector.items.size() == items.size() );
	for ( size_t i = 0; i < items.size() && same; i++ ) {
		same = ( items[i].path == collector.items[i].path && items[i].parent == collector.items[i].parent );
	}
	if ( !same ) {
		beginResetModel();
	}
	items.swap( collector.items );
	roots.swap( collector.roots );
	if ( !same ) {
		endResetModel();
		return true;
	}
	// one signal for each group of siblings that has something new
	const std::vector<treeItem_t> &old = collector.items;
	for ( int i = -1; i < (int)items.size(); i++ ) {
		const std::vector<int> &children = i < 0 ? roots : items[i].children;
		for ( const int child : children ) {
			if ( items[ child ].name != old[ child ].name || items[ child ].info != old[ child ].info || items[ child ].flags != old[ child ].flags || items[ child ].faint != old[ child ].faint ) {
				Q_EMIT dataChanged( Index( children.front() ), Index( children.back(), NUM_COLUMNS - 1 ) );
				break;
			}
		}
	}
	return false;
}

/*
================
idLevelTreeModel::index
================
*/
QModelIndex idLevelTreeModel::index( int row, int column, const QModelIndex &parent ) const {
	const std::vector<int> &children = parent.isValid() ? Item( parent ).children : roots;

	return row >= 0 && row < (int)children.size() && column >= 0 && column < NUM_COLUMNS ? createIndex( row, column, (quintptr)children[ row ] ) : QModelIndex();
}

/*
================
idLevelTreeModel::parent
================
*/
QModelIndex idLevelTreeModel::parent( const QModelIndex &index ) const {
	const int parent = index.isValid() ? Item( index ).parent : -1;

	return parent >= 0 ? Index( parent ) : QModelIndex();
}

/*
================
idLevelTreeModel::rowCount
================
*/
int idLevelTreeModel::rowCount( const QModelIndex &parent ) const {
	if ( parent.column() > 0 ) {
		return 0;
	}
	return (int)( parent.isValid() ? Item( parent ).children : roots ).size();
}

/*
================
idLevelTreeModel::columnCount
================
*/
int idLevelTreeModel::columnCount( const QModelIndex & ) const {
	return NUM_COLUMNS;
}

/*
================
idLevelTreeModel::data
================
*/
QVariant idLevelTreeModel::data( const QModelIndex &index, int role ) const {
	const treeItem_t &	item = Item( index );
	const int			column = index.column();

	switch ( role ) {
		case Qt::EditRole:
			return column == COLUMN_NAME ? item.name : QVariant();
		case Qt::DisplayRole:
			if ( column == COLUMN_NAME ) {
				return item.Label();
			}
			if ( column == COLUMN_INFO ) {
				return ( item.flags & LEVELTREE_MERGED ? "merged, " : item.flags & LEVELTREE_DISABLED ? "disabled, " : item.flags & LEVELTREE_SWITCHABLE ? "switchable, " : "" )
						+ ( item.type == "entity" ? item.info : item.info.section( '/', -1 ) );
			}
			return QVariant();
		case Qt::DecorationRole:
			if ( column == COLUMN_VISIBLE ) {
				return idEditorStyle::Icon( item.flags & LEVELTREE_HIDDEN ? ICON_HIDDEN : ICON_VISIBLE );
			}
			if ( column == COLUMN_LOCKED ) {
				return idEditorStyle::Icon( item.flags & LEVELTREE_LOCKED ? ICON_LOCKED : ICON_UNLOCKED );
			}
			return QVariant();
		case Qt::FontRole: {
			QFont font = editor.font();
			font.setBold( ( item.flags & LEVELTREE_ACTIVE ) != 0 );
			return font;
		}
		case Qt::ForegroundRole:
			if ( item.flags & LEVELTREE_MISSING ) {
				return idEditorStyle::Color( COLOR_ERROR );
			}
			if ( item.faint ) {
				return idEditorStyle::Color( COLOR_TEXT_DISABLED );
			}
			if ( column == COLUMN_NAME && ( item.flags & LEVELTREE_CHANGED ) ) {
				return idEditorStyle::Color( COLOR_ACCENT_BRIGHT );
			}
			return column == COLUMN_INFO ? idEditorStyle::Color( COLOR_TEXT_FAINT ) : QVariant();
		case Qt::ToolTipRole: {
			if ( column == COLUMN_VISIBLE ) {
				return "Hide or show it in the editor. The game doesn't know about this";
			}
			if ( column == COLUMN_LOCKED ) {
				return "Lock it, so that it can't be selected";
			}
			QStringList lines = { item.type + ' ' + item.name, item.info };
			if ( item.flags & LEVELTREE_CHANGED ) {
				lines.append( item.type == "prefab" ? "Something in this copy is different from its file" : "This copy is different from the file of the prefab" );
			}
			if ( item.flags & LEVELTREE_MISSING ) {
				lines.append( "Its file can't be read, or it changes something that isn't in there" );
			}
			if ( item.flags & LEVELTREE_SWITCHABLE ) {
				lines.append( item.flags & LEVELTREE_DISABLED ? "It's disabled until a script enables it, and is drawn separately from the level"
						: "Scripts can enable and disable it, so it's drawn separately from the level" );
			}
			if ( item.flags & LEVELTREE_MERGED ) {
				lines.append( "It's drawn together with the meshes of the level" );
			}
			return lines.join( '\n' );
		}
		default:
			return QVariant();
	}
}

/*
================
idLevelTreeModel::setData
================
*/
bool idLevelTreeModel::setData( const QModelIndex &index, const QVariant &value, int role ) {
	const QString name = value.toString().trimmed();

	if ( role != Qt::EditRole || index.column() != COLUMN_NAME || name == Item( index ).name ) {
		return false;
	}
	// Only what is selected can get another name. The view still uses the field now, so this comes afterwards
	const QByteArray path = Item( index ).path;
	QMetaObject::invokeMethod( this, [this, path, name]() {
		if ( editor.SelectPaths( { path } ) ) {
			editor.Rename( name );
		}
	}, Qt::QueuedConnection );
	return true;
}

/*
================
idLevelTreeModel::flags
================
*/
Qt::ItemFlags idLevelTreeModel::flags( const QModelIndex &index ) const {
	Qt::ItemFlags result = Qt::ItemIsEnabled | Qt::ItemIsSelectable;

	if ( index.column() == COLUMN_NAME ) {
		const treeItem_t &item = Item( index );
		// the name of something in a prefab belongs to the prefab
		bool isOpen = true;
		for ( int i = item.parent; i >= 0; i = items[i].parent ) {
			isOpen &= ( items[i].flags & LEVELTREE_OPEN ) || items[i].type != "prefab";
		}
		if ( isOpen && ( item.type == "entity" || item.type == "prefab" || item.type == "model" ) ) {
			result |= Qt::ItemIsEditable;
		}
	}
	return result;
}

/*
===============================================================================

	idLevelTree

===============================================================================
*/

/*
================
idLevelTree::idLevelTree
================
*/
idLevelTree::idLevelTree( idLevelEditor &levelEditor ) : editor( levelEditor ), updating( false ) {
	model = new idLevelTreeModel( editor );
	model->setParent( this );
	filter = new QSortFilterProxyModel( this );
	filter->setSourceModel( model );
	filter->setRecursiveFilteringEnabled( true );
	filter->setFilterCaseSensitivity( Qt::CaseInsensitive );
	filter->setFilterKeyColumn( -1 );

	view = new QTreeView;
	view->setModel( filter );
	view->setAccessibleName( "Tree of the level" );
	view->setHeaderHidden( true );
	view->setUniformRowHeights( true );
	view->setSelectionMode( QAbstractItemView::ExtendedSelection );
	view->setEditTriggers( QAbstractItemView::EditKeyPressed );
	view->setExpandsOnDoubleClick( false );
	view->setContextMenuPolicy( Qt::CustomContextMenu );
	view->installEventFilter( this );
	view->viewport()->installEventFilter( this );
	QHeaderView *header = view->header();
	header->setStretchLastSection( false );
	header->setMinimumSectionSize( 20 );
	header->setSectionResizeMode( idLevelTreeModel::COLUMN_NAME, QHeaderView::Stretch );
	header->setSectionResizeMode( idLevelTreeModel::COLUMN_INFO, QHeaderView::Interactive );
	header->resizeSection( idLevelTreeModel::COLUMN_INFO, 120 );
	for ( const int column : { idLevelTreeModel::COLUMN_VISIBLE, idLevelTreeModel::COLUMN_LOCKED } ) {
		header->setSectionResizeMode( column, QHeaderView::Fixed );
		header->resizeSection( column, 24 );
	}

	search = new QLineEdit;
	search->setPlaceholderText( "Search the level" );
	search->setAccessibleName( "Search the level" );
	search->setClearButtonEnabled( true );
	connect( search, &QLineEdit::textChanged, this, [this]( const QString &text ) {
		updating = true;
		filter->setFilterFixedString( text );
		if ( text.isEmpty() ) {
			RestoreExpanded();
		} else {
			view->expandAll();
		}
		updating = false;
		selected.clear();
		Update();
	} );

	const auto button = [this]( editorIcon_t icon, const QString &tip, const std::function<void()> &action ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		b->setFocusPolicy( Qt::NoFocus );
		connect( b, &QToolButton::clicked, this, action );
		return b;
	};
	prefabButton = button( ICON_ADD, "Make a prefab from the selection", [this]() { editor.AskMakePrefab(); } );
	QHBoxLayout *bar = new QHBoxLayout;
	bar->setSpacing( 3 );
	bar->addWidget( search, 1 );
	bar->addWidget( prefabButton );
	bar->addWidget( button( ICON_VISIBLE, "Show everything that is hidden (Shift+H)", [this]() { editor.ShowAll(); } ) );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 6, 6, 6, 0 );
	layout->addLayout( bar );
	layout->addWidget( view, 1 );

	connect( view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() { SelectionChanged(); } );
	connect( view, &QTreeView::doubleClicked, this, [this]( const QModelIndex &index ) {
		if ( index.column() <= idLevelTreeModel::COLUMN_INFO ) {
			editor.OpenPath( QByteArray( model->Item( filter->mapToSource( index ) ).path ) );
		}
	} );
	connect( view, &QTreeView::expanded, this, [this]( const QModelIndex &index ) {
		if ( !updating && search->text().isEmpty() ) {
			expanded.insert( model->Item( filter->mapToSource( index ) ).path );
		}
	} );
	connect( view, &QTreeView::collapsed, this, [this]( const QModelIndex &index ) {
		if ( !updating && search->text().isEmpty() ) {
			expanded.remove( model->Item( filter->mapToSource( index ) ).path );
		}
	} );
	connect( view, &QTreeView::customContextMenuRequested, this, [this]( const QPoint &position ) {
		QMenu menu;
		FillMenu( menu, filter->mapToSource( view->indexAt( position ) ) );
		menu.exec( view->viewport()->mapToGlobal( position ) );
	} );
}

/*
================
idLevelTree::RestoreExpanded
================
*/
void idLevelTree::RestoreExpanded() {
	view->collapseAll();
	for ( int i = 0; i < (int)model->Items().size(); i++ ) {
		if ( expanded.contains( model->Items()[i].path ) ) {
			view->setExpanded( filter->mapFromSource( model->Index( i ) ), true );
		}
	}
}

/*
================
idLevelTree::Update
================
*/
void idLevelTree::Update() {
	QList<QByteArray>	now;
	QItemSelection		selection;
	QModelIndex			last;

	updating = true;
	const bool isOther = model->Update();
	if ( isOther ) {
		if ( search->text().isEmpty() ) {
			RestoreExpanded();
		} else {
			view->expandAll();
		}
	}
	const std::vector<treeItem_t> &items = model->Items();
	for ( int i = 0; i < (int)items.size(); i++ ) {
		if ( items[i].flags & LEVELTREE_SELECTED ) {
			now.append( items[i].path );
			const QModelIndex index = filter->mapFromSource( model->Index( i ) );
			if ( index.isValid() ) {
				selection.select( index, index );
				last = index;
			}
		}
	}
	if ( isOther || now != selected || view->selectionModel()->selectedRows().size() != selection.size() ) {
		view->selectionModel()->select( selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows );
		if ( now != selected && last.isValid() ) {
			view->selectionModel()->setCurrentIndex( last, QItemSelectionModel::NoUpdate );
			// this also unfolds what is around it
			view->scrollTo( last );
			for ( QModelIndex parent = last.parent(); parent.isValid() && search->text().isEmpty(); parent = parent.parent() ) {
				expanded.insert( model->Item( filter->mapToSource( parent ) ).path );
			}
		}
		selected = now;
	}
	updating = false;
}

/*
================
idLevelTree::SelectionChanged
================
*/
void idLevelTree::SelectionChanged() {
	QList<QByteArray>	paths;
	QByteArray			current;

	if ( updating ) {
		return;
	}
	for ( const QModelIndex &index : view->selectionModel()->selectedRows() ) {
		const QByteArray &path = model->Item( filter->mapToSource( index ) ).path;
		if ( index.row() == view->currentIndex().row() && index.parent() == view->currentIndex().parent() ) {
			current = path;
		} else {
			paths.append( path );
		}
	}
	// the last one decides which prefab they have to be in
	if ( !current.isEmpty() ) {
		paths.append( current );
	}
	editor.SelectPaths( paths );
}

/*
================
idLevelTree::ClickState

Returns false if it isn't one of the columns with a state
================
*/
bool idLevelTree::ClickState( const QModelIndex &index ) {
	const int flag = index.column() == idLevelTreeModel::COLUMN_VISIBLE ? LEVELTREE_HIDDEN : index.column() == idLevelTreeModel::COLUMN_LOCKED ? LEVELTREE_LOCKED : 0;

	if ( flag ) {
		const treeItem_t item = model->Item( index );
		editor.SetTreeState( item.path, flag, !( item.flags & flag ) );
	}
	return flag != 0;
}

/*
================
idLevelTree::FillMenu
================
*/
void idLevelTree::FillMenu( QMenu &menu, const QModelIndex &index ) {
	const treeItem_t	item = index.isValid() ? model->Item( index ) : treeItem_t();
	const bool			any = view->selectionModel()->hasSelection();
	const bool			isSelected = index.isValid() && ( item.flags & LEVELTREE_SELECTED );
	const bool			isDirect = isSelected && ( model->flags( index.siblingAtColumn( idLevelTreeModel::COLUMN_NAME ) ) & Qt::ItemIsEditable );
	const bool			isPrefab = ( item.type == "prefab" );
	const QByteArray	path = item.path;
	const int			flags = item.flags;

	const auto add = [&menu]( const QString &text, bool enable, const std::function<void()> &action ) {
		menu.addAction( text, action )->setEnabled( enable );
	};
	const bool canEnter = index.isValid() && !( flags & LEVELTREE_ACTIVE ) && ( isPrefab || index.parent().isValid() );
	add( "Enter Prefab", canEnter, [this, path]() {
		editor.OpenPath( path );
		editor.SetOverriding( false );
	} );
	add( "Override in This Copy", canEnter, [this, path]() {
		editor.OpenPath( path );
		editor.SetOverriding( true );
	} );
	add( "Make Prefab...", any, [this]() { editor.AskMakePrefab(); } );
	add( "Replace with Its Contents", isPrefab && isDirect, [this]() { editor.Collapse(); } );
	add( "Reset All Changes in This Copy", isPrefab && isDirect && ( flags & ( LEVELTREE_CHANGED | LEVELTREE_MISSING ) ), [this]() { editor.ResetOverrides(); } );
	menu.addSeparator();
	add( "Rename", isDirect, [this, index]() { view->edit( filter->mapFromSource( index.siblingAtColumn( idLevelTreeModel::COLUMN_NAME ) ) ); } );
	add( "Duplicate", any, [this]() { editor.Duplicate(); } );
	add( "Delete", any, [this]() { editor.Delete(); } );
	menu.addSeparator();
	add( flags & LEVELTREE_HIDDEN ? "Show" : "Hide", index.isValid(), [this, path, flags]() { editor.SetTreeState( path, LEVELTREE_HIDDEN, !( flags & LEVELTREE_HIDDEN ) ); } );
	add( flags & LEVELTREE_LOCKED ? "Unlock" : "Lock", index.isValid(), [this, path, flags]() { editor.SetTreeState( path, LEVELTREE_LOCKED, !( flags & LEVELTREE_LOCKED ) ); } );
	add( "Show All", true, [this]() { editor.ShowAll(); } );
}

/*
================
idLevelTree::eventFilter
================
*/
bool idLevelTree::eventFilter( QObject *object, QEvent *event ) {
	if ( object == view->viewport() && ( event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick ) ) {
		const QMouseEvent *	mouse = static_cast<QMouseEvent *>( event );
		const QModelIndex	index = view->indexAt( mouse->position().toPoint() );
		// this doesn't select anything
		return mouse->button() == Qt::LeftButton && index.isValid() && ClickState( filter->mapToSource( index ) );
	}
	if ( object != view || event->type() != QEvent::KeyPress ) {
		return QWidget::eventFilter( object, event );
	}
	const QKeyEvent *		key = static_cast<QKeyEvent *>( event );
	const QModelIndexList	rows = view->selectionModel()->selectedRows();

	if ( key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace ) {
		editor.Delete();
	} else if ( key->key() == Qt::Key_Escape ) {
		editor.Escape();
	} else if ( ( key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ) && rows.size() == 1 ) {
		editor.OpenPath( QByteArray( model->Item( filter->mapToSource( rows.first() ) ).path ) );
	} else {
		return false;
	}
	return true;
}

/*
================
idLevelTree::Find
================
*/
QModelIndex idLevelTree::Find( const QString &names ) const {
	QModelIndex parent;

	for ( const QString &name : names.split( '/' ) ) {
		QModelIndex found;
		for ( int i = 0; i < model->rowCount( parent ) && !found.isValid(); i++ ) {
			const QModelIndex child = model->index( i, 0, parent );
			if ( model->Item( child ).Label() == name ) {
				found = child;
			}
		}
		if ( !found.isValid() ) {
			return found;
		}
		parent = found;
	}
	return parent;
}

/*
================
idLevelTree::Click
================
*/
void idLevelTree::Click( const QString &names, int column ) {
	const QModelIndex found = Find( names );

	if ( !found.isValid() ) {
		return;
	}
	if ( !ClickState( found.siblingAtColumn( column ) ) ) {
		view->selectionModel()->setCurrentIndex( filter->mapFromSource( found ), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows );
	}
}
