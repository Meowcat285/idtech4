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

#include <QtGui/QDropEvent>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/BlockTree.h"
#include "tools/editor/DeclForm.h"
#include "tools/style/EditorStyle.h"

#include <algorithm>

/*
===============================================================================

	idBlockTreeWidget

	Only finds the place where something is dropped. The text of the decl changes, and
	the tree is made from it again.

===============================================================================
*/

class idBlockTreeWidget : public QTreeWidget {
public:
	std::function<void( int before )>	onDrop;

protected:
	virtual void			dragMoveEvent( QDragMoveEvent *event ) override;
	virtual void			dropEvent( QDropEvent *event ) override;

private:
	int						DropPlace( const QPoint &position ) const;
};

/*
================
idBlockTreeWidget::DropPlace

Blocks stay in the block that they are in, because others may not know their type. Returns -1 if
it's another one
================
*/
int idBlockTreeWidget::DropPlace( const QPoint &position ) const {
	const QTreeWidgetItem *	parent = currentItem() ? currentItem()->parent() : NULL;
	QTreeWidgetItem *		item = itemAt( position );

	if ( !parent ) {
		return -1;
	}
	if ( !item ) {
		return parent->childCount();
	}
	if ( item->parent() == parent ) {
		const int index = parent->indexOfChild( item );
		return position.y() < visualItemRect( item ).center().y() ? index : index + 1;
	}
	if ( item == parent ) {
		return 0;
	}
	// inside of one of them means after it
	while ( item && item->parent() != parent ) {
		item = item->parent();
	}
	return item ? parent->indexOfChild( item ) + 1 : -1;
}

/*
================
idBlockTreeWidget::dragMoveEvent
================
*/
void idBlockTreeWidget::dragMoveEvent( QDragMoveEvent *event ) {
	// draws the line and scrolls
	QTreeWidget::dragMoveEvent( event );
	if ( event->source() == this && DropPlace( event->position().toPoint() ) >= 0 ) {
		event->accept();
	} else {
		event->ignore();
	}
}

/*
================
idBlockTreeWidget::dropEvent
================
*/
void idBlockTreeWidget::dropEvent( QDropEvent *event ) {
	const int place = event->source() == this ? DropPlace( event->position().toPoint() ) : -1;

	// otherwise the tree removes the items that were dragged
	event->setDropAction( Qt::IgnoreAction );
	event->accept();
	setState( NoState );
	viewport()->update();
	if ( place >= 0 ) {
		// the tree is made again, which has to wait until the drag is over
		QMetaObject::invokeMethod( this, [this, place]() { onDrop( place ); }, Qt::QueuedConnection );
	}
}

/*
===============================================================================

	idBlockTree

===============================================================================
*/

/*
================
PathToData

A tree item keeps the way to its block as text
================
*/
static QString PathToData( const blockPath_t &path ) {
	QStringList parts;

	for ( const int index : path ) {
		parts.append( QString::number( index ) );
	}
	return parts.join( '/' );
}

/*
================
ItemPath
================
*/
static blockPath_t ItemPath( const QTreeWidgetItem *item ) {
	blockPath_t path;

	for ( const QString &part : item->data( 0, Qt::UserRole ).toString().split( '/', Qt::SkipEmptyParts ) ) {
		path.append( part.toInt() );
	}
	return path;
}

/*
================
idBlockTree::idBlockTree
================
*/
idBlockTree::idBlockTree( idDeclDocument &declDocument, idDeclForm *declForm ) : document( declDocument ), form( declForm ), updating( false ), selection( { blockPath_t() } ) {
	idBlockTreeWidget *widget = new idBlockTreeWidget;
	widget->onDrop = [this]( int before ) { MoveTo( before ); };
	tree = widget;
	tree->setHeaderHidden( true );
	tree->setMinimumHeight( 70 );
	tree->setAccessibleName( "Blocks of the decl" );
	tree->setSelectionMode( QAbstractItemView::ExtendedSelection );
	tree->setDragDropMode( QAbstractItemView::InternalMove );
	tree->setContextMenuPolicy( Qt::CustomContextMenu );
	tree->installEventFilter( this );

	const auto button = [this]( editorIcon_t icon, const QString &tip, const std::function<void()> &action ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		connect( b, &QToolButton::clicked, this, action );
		return b;
	};
	addButton = button( ICON_ADD, "Add a block", [this]() { ShowAddMenu(); } );
	duplicateButton = button( ICON_NEW, "Duplicate the block", [this]() { Duplicate(); } );
	upButton = button( ICON_UP, "Move the block up", [this]() { MoveBy( -1 ); } );
	downButton = button( ICON_DOWN, "Move the block down", [this]() { MoveBy( 1 ); } );
	removeButton = button( ICON_REMOVE, "Remove the block", [this]() { Remove(); } );

	nameField = new QLineEdit;
	nameField->setPlaceholderText( "Name of the block" );
	nameField->setAccessibleName( "Name of the block" );
	connect( nameField, &QLineEdit::editingFinished, this, [this]() {
		if ( nameField->isModified() ) {
			nameField->setModified( false );
			document.RenameBlock( current, nameField->text().trimmed() );
		}
	} );

	QHBoxLayout *bar = new QHBoxLayout;
	for ( QToolButton *b : { addButton, duplicateButton, upButton, downButton, removeButton } ) {
		bar->addWidget( b );
	}
	bar->addWidget( nameField, 1 );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->addLayout( bar );
	layout->addWidget( tree, 1 );

	connect( tree, &QTreeWidget::itemSelectionChanged, this, [this]() { SelectionChanged(); } );
	connect( tree, &QTreeWidget::customContextMenuRequested, this, [this]( const QPoint &position ) {
		QMenu menu;
		FillMenu( menu );
		menu.exec( tree->viewport()->mapToGlobal( position ) );
	} );
}

/*
================
idBlockTree::IsNeeded
================
*/
bool idBlockTree::IsNeeded() const {
	return !document.Root().blocks.empty() || !form->BlockTypes( blockPath_t() ).isEmpty();
}

/*
================
idBlockTree::SelectionChanged
================
*/
void idBlockTree::SelectionChanged() {
	const QList<QTreeWidgetItem *> selected = tree->selectedItems();

	if ( updating || selected.isEmpty() ) {
		return;
	}
	const QTreeWidgetItem *item = selected.contains( tree->currentItem() ) ? tree->currentItem() : selected.last();
	current = ItemPath( item );
	selection.clear();
	for ( QTreeWidgetItem *other : selected ) {
		// what is done to several needs them to be in the same block
		if ( other->parent() == item->parent() ) {
			selection.append( ItemPath( other ) );
		}
	}
	std::sort( selection.begin(), selection.end() );
	form->SetBlock( current );
	UpdateButtons();
}

/*
================
idBlockTree::Select
================
*/
void idBlockTree::Select( const QList<blockPath_t> &paths ) {
	if ( paths.isEmpty() ) {
		return;
	}
	current = paths.last();
	selection = paths;
	std::sort( selection.begin(), selection.end() );
	Update();
}

/*
================
idBlockTree::FindItem
================
*/
QTreeWidgetItem *idBlockTree::FindItem( const blockPath_t &path ) const {
	QTreeWidgetItem *item = tree->topLevelItem( 0 );

	for ( const int index : path ) {
		item = item ? item->child( index ) : NULL;
	}
	return item;
}

/*
================
idBlockTree::AddItems
================
*/
void idBlockTree::AddItems( QTreeWidgetItem *item, const docBlock_t &block, const blockPath_t &path, const QSet<blockPath_t> &closed ) {
	const Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;

	item->setText( 0, block.name.isEmpty() ? block.type : block.type + ' ' + block.name );
	item->setData( 0, Qt::UserRole, PathToData( path ) );
	// drops go between the items, so only what has some takes them
	item->setFlags( flags | ( path.isEmpty() ? Qt::NoItemFlags : Qt::ItemIsDragEnabled ) | ( block.blocks.empty() ? Qt::NoItemFlags : Qt::ItemIsDropEnabled ) );
	for ( int i = 0; i < (int)block.blocks.size(); i++ ) {
		blockPath_t child = path;
		child.append( i );
		AddItems( new QTreeWidgetItem( item ), block.blocks[ i ], child, closed );
	}
	item->setExpanded( !closed.contains( path ) );
}

/*
================
idBlockTree::Update
================
*/
void idBlockTree::Update() {
	QSet<blockPath_t> closed;

	while ( !document.Block( current ) ) {
		current.removeLast();
	}
	selection.removeIf( [this]( const blockPath_t &path ) { return !document.Block( path ) || path.size() != current.size() || path.mid( 0, path.size() - 1 ) != Parent(); } );
	if ( !selection.contains( current ) ) {
		selection.append( current );
		std::sort( selection.begin(), selection.end() );
	}

	updating = true;
	for ( QTreeWidgetItemIterator it( tree ); *it; ++it ) {
		if ( ( *it )->childCount() > 0 && !( *it )->isExpanded() ) {
			closed.insert( ItemPath( *it ) );
		}
	}
	tree->clear();
	AddItems( new QTreeWidgetItem( tree ), document.Root(), blockPath_t(), closed );
	tree->setCurrentItem( FindItem( current ), 0, QItemSelectionModel::ClearAndSelect );
	for ( const blockPath_t &path : selection ) {
		FindItem( path )->setSelected( true );
	}
	updating = false;
	form->SetBlock( current );
	UpdateButtons();
}

/*
================
idBlockTree::NumSiblings
================
*/
int idBlockTree::NumSiblings() const {
	return current.isEmpty() ? 0 : (int)document.Block( Parent() )->blocks.size();
}

/*
================
idBlockTree::UpdateButtons
================
*/
void idBlockTree::UpdateButtons() {
	const bool isChild = !current.isEmpty();

	addButton->setEnabled( !form->BlockTypes( AddPlace() ).isEmpty() );
	duplicateButton->setEnabled( isChild );
	upButton->setEnabled( isChild && selection.first().last() > 0 );
	downButton->setEnabled( isChild && selection.last().last() < NumSiblings() - 1 );
	removeButton->setEnabled( isChild );
	nameField->setEnabled( isChild );
	const QString name = isChild ? document.Block( current )->name : QString();
	if ( nameField->text() != name ) {
		nameField->setText( name );
	}
}

/*
================
idBlockTree::AddPlace

The current block, or the one around it if nothing can be inside. That way another stage can be added
while one is selected
================
*/
blockPath_t idBlockTree::AddPlace() const {
	blockPath_t place = current;

	while ( !place.isEmpty() && form->BlockTypes( place ).isEmpty() ) {
		place.removeLast();
	}
	return place;
}

/*
================
idBlockTree::FillAddMenu
================
*/
void idBlockTree::FillAddMenu( QMenu &menu ) {
	for ( const QString &type : form->BlockTypes( AddPlace() ) ) {
		menu.addAction( type, this, [this, type]() { Add( type ); } );
	}
}

/*
================
idBlockTree::ShowAddMenu
================
*/
void idBlockTree::ShowAddMenu() {
	const QStringList types = form->BlockTypes( AddPlace() );

	if ( types.size() == 1 ) {
		Add( types.first() );
		return;
	}
	QMenu menu;
	FillAddMenu( menu );
	menu.exec( addButton->mapToGlobal( QPoint( 0, addButton->height() ) ) );
}

/*
================
idBlockTree::FillMenu
================
*/
void idBlockTree::FillMenu( QMenu &menu ) {
	QMenu *add = menu.addMenu( "Add" );
	FillAddMenu( *add );
	add->setEnabled( !add->isEmpty() );
	menu.addAction( "Duplicate", this, [this]() { Duplicate(); } )->setEnabled( duplicateButton->isEnabled() );
	menu.addAction( "Move Up", this, [this]() { MoveBy( -1 ); } )->setEnabled( upButton->isEnabled() );
	menu.addAction( "Move Down", this, [this]() { MoveBy( 1 ); } )->setEnabled( downButton->isEnabled() );
	menu.addAction( "Remove", this, [this]() { Remove(); } )->setEnabled( removeButton->isEnabled() );
	menu.addSeparator();
	menu.addAction( "Copy", this, [this]() { Copy(); } )->setEnabled( !current.isEmpty() );
	menu.addAction( "Paste", this, [this]() { Paste(); } )->setEnabled( idDeclForm::CanPaste() );
}

/*
================
idBlockTree::Add
================
*/
void idBlockTree::Add( const QString &type ) {
	const blockPath_t	place = AddPlace();
	blockPath_t			added = place;

	added.append( (int)document.Block( place )->blocks.size() );
	document.AddBlock( place, type, QString() );
	Select( { added } );
}

/*
================
idBlockTree::Duplicate

Each copy comes after what it was made from
================
*/
void idBlockTree::Duplicate() {
	const QList<blockPath_t>	paths = selection;
	QList<blockPath_t>			copies;

	if ( current.isEmpty() ) {
		return;
	}
	document.undo.beginMacro( "Duplicate" );
	for ( int i = paths.size() - 1; i >= 0; i-- ) {
		document.DuplicateBlock( paths[ i ] );
	}
	document.undo.endMacro();
	for ( int i = 0; i < paths.size(); i++ ) {
		blockPath_t copy = paths[ i ];
		copy.last() += i + 1;
		copies.append( copy );
	}
	Select( copies );
}

/*
================
idBlockTree::Remove
================
*/
void idBlockTree::Remove() {
	const QList<blockPath_t> paths = selection;

	if ( current.isEmpty() ) {
		return;
	}
	// the one that takes the place of the first one, or the one before it
	blockPath_t next = paths.first();
	if ( next.last() >= NumSiblings() - paths.size() ) {
		next.last()--;
	}
	if ( next.last() < 0 ) {
		next.removeLast();
	}
	document.undo.beginMacro( "Remove" );
	// from the end, so that the places of the others stay the same
	for ( int i = paths.size() - 1; i >= 0; i-- ) {
		document.RemoveBlock( paths[ i ] );
	}
	document.undo.endMacro();
	Select( { next } );
}

/*
================
idBlockTree::MoveTo
================
*/
void idBlockTree::MoveTo( int before ) {
	const blockPath_t	parent = Parent();
	const int			count = NumSiblings();
	QList<int>			places, order, moving;
	QList<blockPath_t>	moved;

	if ( current.isEmpty() ) {
		return;
	}
	for ( const blockPath_t &path : selection ) {
		moving.append( path.last() );
	}
	for ( int i = 0; i <= count; i++ ) {
		if ( i == qBound( 0, before, count ) ) {
			for ( const int block : moving ) {
				blockPath_t path = parent;
				path.append( (int)order.size() );
				if ( block == current.last() ) {
					moved.append( path );
				} else {
					moved.prepend( path );
				}
				order.append( block );
			}
		}
		if ( i < count ) {
			places.append( i );
			if ( !moving.contains( i ) ) {
				order.append( i );
			}
		}
	}
	if ( !std::is_sorted( order.begin(), order.end() ) ) {
		document.ReorderBlocks( parent, places, order );
		Select( moved );
	}
}

/*
================
idBlockTree::MoveBy
================
*/
void idBlockTree::MoveBy( int direction ) {
	if ( !current.isEmpty() ) {
		MoveTo( direction < 0 ? selection.first().last() - 1 : selection.last().last() + 2 );
	}
}

/*
================
idBlockTree::Copy
================
*/
void idBlockTree::Copy() {
	if ( !current.isEmpty() ) {
		form->CopyBlocks( selection );
	}
}

/*
================
idBlockTree::Paste
================
*/
void idBlockTree::Paste() {
	form->PasteInto( current );
}

/*
================
idBlockTree::eventFilter
================
*/
bool idBlockTree::eventFilter( QObject *object, QEvent *event ) {
	if ( object == tree && ( event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress ) ) {
		const QKeyEvent *	key = static_cast<QKeyEvent *>( event );
		const bool			copy = key->matches( QKeySequence::Copy );
		const bool			paste = key->matches( QKeySequence::Paste );
		const bool			remove = key->matches( QKeySequence::Delete );
		if ( copy || paste || remove ) {
			event->accept();
			if ( event->type() == QEvent::KeyPress ) {
				if ( copy ) {
					Copy();
				} else if ( paste ) {
					Paste();
				} else {
					Remove();
				}
			}
			return true;
		}
	}
	return QWidget::eventFilter( object, event );
}
