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

#include <QtCore/QDir>
#include <QtCore/QMimeData>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtCore/QUrl>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QShortcut>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QMenu>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

#include "tools/editor/AssetBrowser.h"
#include "tools/style/EditorStyle.h"

static const int ROLE_ROOT		= Qt::UserRole;
static const int ROLE_FOLDER	= Qt::UserRole + 1;

/*
================
IsInFolder

True for the folder itself too
================
*/
static bool IsInFolder( const QString &path, const QString &folder ) {
	return folder.isEmpty() || path == folder || path.startsWith( folder + '/' );
}

/*
================
ParentFolder
================
*/
static QString ParentFolder( const QString &folder ) {
	return folder.contains( '/' ) ? folder.section( '/', 0, -2 ) : QString();
}

/*
===============================================================================

	idAssetModel

===============================================================================
*/

const char *	idAssetModel::MIME_TYPE = "application/x-meowtech4-asset";

/*
================
idAssetModel::idAssetModel
================
*/
idAssetModel::idAssetModel( const idAssetList &assetList, idThumbnails &assetThumbnails ) : assets( assetList ), thumbnails( assetThumbnails ), shortNames( true ) {
}

/*
================
idAssetModel::Show
================
*/
void idAssetModel::Show( assetRoot_t root, const QString &folder, const QString &search, const QString &type ) {
	const QStringList	words = search.split( ' ', Qt::SkipEmptyParts );
	const bool			everything = !words.isEmpty() || !type.isEmpty();

	beginResetModel();
	folders.clear();
	visible.clear();
	if ( !everything ) {
		for ( const QString &path : assets.Folders( root ) ) {
			if ( path != folder && ParentFolder( path ) == folder ) {
				folders.append( path );
			}
		}
		folders.sort( Qt::CaseInsensitive );
	}
	for ( int i = 0; i < assets.Num(); i++ ) {
		const asset_t &asset = assets[ i ];
		if ( asset.root != root || ( !type.isEmpty() && asset.type != type ) ) {
			continue;
		}
		if ( everything ? !IsInFolder( asset.Folder(), folder ) : asset.Folder() != folder ) {
			continue;
		}
		const bool found = std::all_of( words.begin(), words.end(), [&asset]( const QString &word ) {
			return asset.name.contains( word, Qt::CaseInsensitive ) || asset.file.contains( word, Qt::CaseInsensitive );
		} );
		if ( found ) {
			visible.append( i );
		}
	}
	endResetModel();
}

/*
================
idAssetModel::PicturesLoaded
================
*/
void idAssetModel::PicturesLoaded() {
	if ( !visible.isEmpty() ) {
		dataChanged( index( folders.size(), 0 ), index( rowCount() - 1, 0 ), { Qt::DecorationRole } );
	}
}

/*
================
idAssetModel::SetShortNames
================
*/
void idAssetModel::SetShortNames( bool enable ) {
	shortNames = enable;
	if ( rowCount() > 0 ) {
		dataChanged( index( 0, 0 ), index( rowCount() - 1, 0 ), { Qt::DisplayRole } );
	}
}

/*
================
idAssetModel::Asset
================
*/
const asset_t *idAssetModel::Asset( const QModelIndex &index ) const {
	const int row = index.row() - folders.size();
	return ( index.isValid() && row >= 0 && row < visible.size() ) ? &assets[ visible[ row ] ] : NULL;
}

/*
================
idAssetModel::Folder
================
*/
QString idAssetModel::Folder( const QModelIndex &index ) const {
	return ( index.isValid() && index.row() < folders.size() ) ? folders[ index.row() ] : QString();
}

/*
================
idAssetModel::Key
================
*/
QString idAssetModel::Key( const QModelIndex &index ) const {
	const asset_t *asset = Asset( index );
	return asset ? asset->Key() : Folder( index );
}

/*
================
idAssetModel::Find
================
*/
QModelIndex idAssetModel::Find( const QString &key ) const {
	if ( key.isEmpty() ) {
		return QModelIndex();
	}
	const int folder = folders.indexOf( key );
	if ( folder >= 0 ) {
		return index( folder, 0 );
	}
	for ( int i = 0; i < visible.size(); i++ ) {
		if ( assets[ visible[ i ] ].Key() == key ) {
			return index( folders.size() + i, 0 );
		}
	}
	return QModelIndex();
}

/*
================
idAssetModel::rowCount
================
*/
int idAssetModel::rowCount( const QModelIndex &parent ) const {
	return parent.isValid() ? 0 : folders.size() + visible.size();
}

/*
================
idAssetModel::columnCount
================
*/
int idAssetModel::columnCount( const QModelIndex &parent ) const {
	return parent.isValid() ? 0 : NUM_COLUMNS;
}

/*
================
idAssetModel::data
================
*/
QVariant idAssetModel::data( const QModelIndex &index, int role ) const {
	const asset_t *asset = Asset( index );

	if ( role == Qt::DisplayRole ) {
		switch ( index.column() ) {
			case COLUMN_NAME:	return !asset ? Folder( index ).section( '/', -1 ) : shortNames ? asset->name.section( '/', -1 ) : asset->name;
			case COLUMN_TYPE:	return asset ? asset->type : QString( "Folder" );
			case COLUMN_FILE:	return asset ? asset->file : QString();
		}
	} else if ( role == Qt::DecorationRole && index.column() == COLUMN_NAME ) {
		return asset ? thumbnails.Get( *asset ) : idThumbnails::Folder();
	} else if ( role == Qt::ToolTipRole ) {
		return asset ? asset->name + "\n" + asset->type + ", " + asset->file : Folder( index );
	}
	return QVariant();
}

/*
================
idAssetModel::flags
================
*/
Qt::ItemFlags idAssetModel::flags( const QModelIndex &index ) const {
	const Qt::ItemFlags base = QAbstractTableModel::flags( index );
	return Asset( index ) ? base | Qt::ItemIsDragEnabled : base;
}

/*
================
idAssetModel::mimeData
================
*/
QMimeData *idAssetModel::mimeData( const QModelIndexList &indexes ) const {
	QMimeData *data = new QMimeData;

	// a row has several columns, but only one asset can be selected
	if ( !indexes.isEmpty() ) {
		data->setData( MIME_TYPE, Key( indexes.first() ).toUtf8() );
	}
	return data;
}

/*
================
idAssetModel::headerData
================
*/
QVariant idAssetModel::headerData( int section, Qt::Orientation orientation, int role ) const {
	static const char *names[ NUM_COLUMNS ] = { "Name", "Type", "File" };

	if ( orientation == Qt::Horizontal && role == Qt::DisplayRole && section < NUM_COLUMNS ) {
		return names[ section ];
	}
	return QVariant();
}

/*
===============================================================================

	idAssetBrowser

===============================================================================
*/

/*
================
idAssetBrowser::idAssetBrowser
================
*/
idAssetBrowser::idAssetBrowser( const idAssetList &assetList, const QString &projectName ) : model( assetList, thumbnails ), assets( assetList ), historyIndex( 0 ), updating( false ) {
	rootNames[ ROOT_PROJECT ] = projectName;
	rootNames[ ROOT_ENGINE ] = "Engine";
	location.root = ROOT_PROJECT;
	history.append( location );
	thumbnails.onLoaded = [this]() { model.PicturesLoaded(); };

	const auto button = []( editorIcon_t icon, const QString &tip ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		b->setAutoRaise( true );
		return b;
	};
	backButton = button( ICON_BACK, "Back" );
	forwardButton = button( ICON_FORWARD, "Forward" );
	upButton = button( ICON_UP, "Up" );
	modeButton = button( ICON_LIST, "List" );
	modeButton->setCheckable( true );
	search = CreateSearchField( "Search in this folder" );
	typeBox = new QComboBox;
	typeBox->setAccessibleName( "Type" );
	typeBox->setSizeAdjustPolicy( QComboBox::AdjustToContents );
	sizeSlider = new QSlider( Qt::Horizontal );
	sizeSlider->setRange( 64, 192 );
	sizeSlider->setMaximumWidth( 110 );
	sizeSlider->setToolTip( "Size of the pictures" );
	sizeSlider->setAccessibleName( "Size of the pictures" );

	QHBoxLayout *bar = new QHBoxLayout;
	bar->setSpacing( 4 );
	bar->addWidget( backButton );
	bar->addWidget( forwardButton );
	bar->addWidget( upButton );
	bar->addWidget( search, 1 );
	bar->addWidget( typeBox );
	bar->addWidget( sizeSlider );
	bar->addWidget( modeButton );

	pathLayout = new QHBoxLayout;
	pathLayout->setSpacing( 0 );
	countLabel = new QLabel;
	countLabel->setTextInteractionFlags( Qt::NoTextInteraction );
	QHBoxLayout *pathBar = new QHBoxLayout;
	pathBar->addLayout( pathLayout );
	pathBar->addStretch( 1 );
	pathBar->addWidget( countLabel );

	tree = new QTreeWidget;
	tree->setHeaderHidden( true );
	tree->setAccessibleName( "Folders" );

	grid = new QListView;
	grid->setModel( &model );
	grid->setViewMode( QListView::IconMode );
	grid->setResizeMode( QListView::Adjust );
	grid->setMovement( QListView::Static );
	grid->setUniformItemSizes( true );
	grid->setTextElideMode( Qt::ElideMiddle );
	grid->setAccessibleName( "Assets" );
	list = new QTreeView;
	list->setModel( &model );
	list->setRootIsDecorated( false );
	list->setUniformRowHeights( true );
	list->setIconSize( QSize( 20, 20 ) );
	list->setAccessibleName( "Assets" );
	for ( QAbstractItemView *view : { (QAbstractItemView *)grid, (QAbstractItemView *)list } ) {
		view->setDragEnabled( true );
		view->setDragDropMode( QAbstractItemView::DragOnly );
		view->setDefaultDropAction( Qt::CopyAction );
	}
	list->header()->resizeSection( idAssetModel::COLUMN_NAME, 300 );
	list->header()->resizeSection( idAssetModel::COLUMN_TYPE, 110 );
	// both show the same selection
	list->setSelectionModel( grid->selectionModel() );
	list->setSelectionBehavior( QAbstractItemView::SelectRows );
	grid->setSelectionBehavior( QAbstractItemView::SelectRows );

	views = new QStackedWidget;
	views->addWidget( grid );
	views->addWidget( list );

	QSplitter *splitter = new QSplitter;
	splitter->setObjectName( "assetSplitter" );
	splitter->addWidget( tree );
	splitter->addWidget( views );
	splitter->setStretchFactor( 1, 1 );
	splitter->setSizes( { 220, 700 } );
	splitter->setChildrenCollapsible( false );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addLayout( bar );
	layout->addLayout( pathBar );
	layout->addWidget( splitter, 1 );

	connect( backButton, &QToolButton::clicked, this, [this]() { Back(); } );
	connect( forwardButton, &QToolButton::clicked, this, [this]() { Forward(); } );
	connect( upButton, &QToolButton::clicked, this, [this]() { Up(); } );
	connect( modeButton, &QToolButton::toggled, this, [this]( bool checked ) { SetListMode( checked ); } );
	connect( sizeSlider, &QSlider::valueChanged, this, [this]( int value ) { SetSize( value ); } );
	connect( search, &QLineEdit::textChanged, this, [this]() { Update( selectedKey ); } );
	connect( typeBox, &QComboBox::currentIndexChanged, this, [this]() { Update( selectedKey ); } );
	connect( tree, &QTreeWidget::currentItemChanged, this, [this]( QTreeWidgetItem *item ) {
		if ( item && !updating ) {
			OpenFolder( (assetRoot_t)item->data( 0, ROLE_ROOT ).toInt(), item->data( 0, ROLE_FOLDER ).toString() );
		}
	} );
	connect( grid->selectionModel(), &QItemSelectionModel::currentChanged, this, [this]( const QModelIndex &index ) {
		if ( updating ) {
			return;
		}
		selectedKey = model.Key( index );
		if ( onSelect ) {
			onSelect();
		}
	} );
	for ( QAbstractItemView *view : { (QAbstractItemView *)grid, (QAbstractItemView *)list } ) {
		view->setContextMenuPolicy( Qt::CustomContextMenu );
		connect( view, &QWidget::customContextMenuRequested, this, [this, view]( const QPoint &position ) { ShowMenu( view, position ); } );
		connect( view, &QAbstractItemView::doubleClicked, this, [this]( const QModelIndex &index ) { Activate( index ); } );
		// not the activated signal, which a double click sends too on some systems
		for ( const int key : { Qt::Key_Return, Qt::Key_Enter } ) {
			QShortcut *shortcut = new QShortcut( QKeySequence( key ), view, NULL, NULL, Qt::WidgetShortcut );
			connect( shortcut, &QShortcut::activated, this, [this, view]() { Activate( view->currentIndex() ); } );
		}
	}

	const auto shortcut = [this]( const QKeySequence &key, void ( idAssetBrowser::*function )() ) {
		QShortcut *s = new QShortcut( key, this, NULL, NULL, Qt::WidgetWithChildrenShortcut );
		connect( s, &QShortcut::activated, this, [this, function]() { ( this->*function )(); } );
	};
	shortcut( QKeySequence( Qt::ALT | Qt::Key_Left ), &idAssetBrowser::Back );
	shortcut( QKeySequence( Qt::ALT | Qt::Key_Right ), &idAssetBrowser::Forward );
	shortcut( QKeySequence( Qt::ALT | Qt::Key_Up ), &idAssetBrowser::Up );
	QShortcut *find = new QShortcut( QKeySequence::Find, this, NULL, NULL, Qt::WindowShortcut );
	connect( find, &QShortcut::activated, search, [this]() {
		search->setFocus();
		search->selectAll();
	} );

	setFocusProxy( grid );
	sizeSlider->setValue( 112 );
	SetSize( 112 );
	Refresh();
}

/*
================
idAssetBrowser::View
================
*/
QAbstractItemView *idAssetBrowser::View() const {
	return views->currentIndex() == 0 ? (QAbstractItemView *)grid : (QAbstractItemView *)list;
}

/*
================
idAssetBrowser::Refresh
================
*/
void idAssetBrowser::Refresh() {
	thumbnails.Clear();
	// a folder can be gone, then the closest one that is left is next
	while ( !location.folder.isEmpty() && !assets.Folders( location.root ).contains( location.folder ) ) {
		location.folder = ParentFolder( location.folder );
	}
	UpdateTypes();
	UpdateTree();
	Update( selectedKey );
}

/*
================
idAssetBrowser::UpdateTypes
================
*/
void idAssetBrowser::UpdateTypes() {
	const QSignalBlocker	blocker( typeBox );
	const QString			type = typeBox->currentData().toString();

	typeBox->clear();
	typeBox->addItem( "All types", QString() );
	for ( const QString &name : assets.Types() ) {
		typeBox->addItem( name, name );
	}
	typeBox->setCurrentIndex( qMax( 0, typeBox->findData( type ) ) );
}

/*
================
idAssetBrowser::UpdateTree
================
*/
void idAssetBrowser::UpdateTree() {
	QSet<QString>	expanded;
	const bool		first = tree->topLevelItemCount() == 0;

	const auto id = []( const QTreeWidgetItem *item ) {
		return QString::number( item->data( 0, ROLE_ROOT ).toInt() ) + item->data( 0, ROLE_FOLDER ).toString();
	};
	for ( QTreeWidgetItemIterator it( tree ); *it; ++it ) {
		if ( ( *it )->isExpanded() ) {
			expanded.insert( id( *it ) );
		}
	}

	updating = true;
	tree->clear();
	for ( int root = 0; root < NUM_ASSETROOTS; root++ ) {
		QHash<QString, QTreeWidgetItem *>	items;
		const QSet<QString> &				folders = assets.Folders( (assetRoot_t)root );
		QStringList							paths( folders.begin(), folders.end() );

		// a folder always comes after the one that it's in
		paths.sort( Qt::CaseInsensitive );
		std::stable_sort( paths.begin(), paths.end(), []( const QString &a, const QString &b ) { return a.count( '/' ) < b.count( '/' ); } );
		paths.prepend( QString() );
		for ( const QString &path : paths ) {
			QTreeWidgetItem *item = path.isEmpty() ? new QTreeWidgetItem( tree ) : new QTreeWidgetItem( items.value( ParentFolder( path ) ) );
			item->setText( 0, path.isEmpty() ? rootNames[ root ] : path.section( '/', -1 ) );
			item->setIcon( 0, idEditorStyle::Icon( ICON_FOLDER ) );
			item->setData( 0, ROLE_ROOT, root );
			item->setData( 0, ROLE_FOLDER, path );
			items.insert( path, item );
			item->setExpanded( expanded.contains( id( item ) ) || ( first && path.isEmpty() && root == ROOT_PROJECT ) );
		}
	}
	updating = false;
}

/*
================
idAssetBrowser::SelectInTree
================
*/
void idAssetBrowser::SelectInTree() {
	for ( QTreeWidgetItemIterator it( tree ); *it; ++it ) {
		if ( ( *it )->data( 0, ROLE_ROOT ).toInt() == location.root && ( *it )->data( 0, ROLE_FOLDER ).toString() == location.folder ) {
			updating = true;
			tree->setCurrentItem( *it );
			updating = false;
			return;
		}
	}
}

/*
================
idAssetBrowser::UpdatePath
================
*/
void idAssetBrowser::UpdatePath() {
	while ( QLayoutItem *item = pathLayout->takeAt( 0 ) ) {
		// one of them can be what was just clicked
		item->widget()->hide();
		item->widget()->deleteLater();
		delete item;
	}

	const assetRoot_t	root = location.root;
	const QStringList	names = location.folder.split( '/', Qt::SkipEmptyParts );
	for ( int i = 0; i <= names.size(); i++ ) {
		const QString folder = names.mid( 0, i ).join( '/' );
		if ( i > 0 ) {
			pathLayout->addWidget( new QLabel( "/" ) );
		}
		QToolButton *button = new QToolButton;
		// an & in the name isn't a shortcut
		button->setText( QString( i == 0 ? rootNames[ root ] : names[ i - 1 ] ).replace( "&", "&&" ) );
		button->setAutoRaise( true );
		connect( button, &QToolButton::clicked, this, [this, root, folder]() { OpenFolder( root, folder ); } );
		pathLayout->addWidget( button );
	}
}

/*
================
idAssetBrowser::Update
================
*/
void idAssetBrowser::Update( const QString &selectKey ) {
	updating = true;
	model.Show( location.root, location.folder, search->text(), typeBox->currentData().toString() );
	const QModelIndex index = model.Find( selectKey );
	if ( index.isValid() ) {
		grid->selectionModel()->setCurrentIndex( index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows );
		View()->scrollTo( index );
	}
	selectedKey = model.Key( index );
	updating = false;

	SelectInTree();
	UpdatePath();
	countLabel->setText( model.NumAssets() == 1 ? QString( "1 asset" ) : QString( "%1 assets" ).arg( model.NumAssets() ) );
	backButton->setEnabled( historyIndex > 0 );
	forwardButton->setEnabled( historyIndex < history.size() - 1 );
	upButton->setEnabled( !location.folder.isEmpty() );
	// also after a refresh, because the asset itself can be another one
	if ( onSelect ) {
		onSelect();
	}
}

/*
================
idAssetBrowser::GoTo
================
*/
void idAssetBrowser::GoTo( assetRoot_t root, const QString &folder ) {
	location.root = root;
	location.folder = folder;
	// a deleted folder can still be in the history
	while ( !location.folder.isEmpty() && !assets.Folders( root ).contains( location.folder ) ) {
		location.folder = ParentFolder( location.folder );
	}
	Update();
}

/*
================
idAssetBrowser::OpenFolder
================
*/
void idAssetBrowser::OpenFolder( assetRoot_t root, const QString &folder ) {
	{
		// a search is over when another folder is opened
		const QSignalBlocker blocker( search );
		search->clear();
	}
	if ( root != location.root || folder != location.folder ) {
		history = history.mid( 0, historyIndex + 1 );
		history.append( { root, folder } );
		historyIndex = history.size() - 1;
	}
	GoTo( root, folder );
}

/*
================
idAssetBrowser::ShowAsset
================
*/
bool idAssetBrowser::ShowAsset( const QString &key ) {
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].Key() == key ) {
			const asset_t asset = assets[ i ];
			{
				const QSignalBlocker blocker( typeBox );
				typeBox->setCurrentIndex( 0 );
			}
			OpenFolder( asset.root, asset.Folder() );
			Update( key );
			return true;
		}
	}
	return false;
}

/*
================
idAssetBrowser::ShowType
================
*/
void idAssetBrowser::ShowType( const QString &type, const QString &key ) {
	assetRoot_t	root = NUM_ASSETROOTS;

	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].type == type && ( assets[ i ].Key() == key || ( root != ROOT_PROJECT && key.isEmpty() ) ) ) {
			root = assets[ i ].root;
		}
	}
	if ( root == NUM_ASSETROOTS ) {
		return;
	}
	{
		const QSignalBlocker blocker( typeBox );
		typeBox->setCurrentIndex( qMax( 0, typeBox->findData( type ) ) );
	}
	OpenFolder( root, QString() );
	Update( key );
}

/*
================
idAssetBrowser::Selected
================
*/
const asset_t *idAssetBrowser::Selected() const {
	return model.Asset( grid->selectionModel()->currentIndex() );
}

/*
================
idAssetBrowser::Back
================
*/
void idAssetBrowser::Back() {
	if ( historyIndex > 0 ) {
		historyIndex--;
		GoTo( history[ historyIndex ].root, history[ historyIndex ].folder );
	}
}

/*
================
idAssetBrowser::Forward
================
*/
void idAssetBrowser::Forward() {
	if ( historyIndex < history.size() - 1 ) {
		historyIndex++;
		GoTo( history[ historyIndex ].root, history[ historyIndex ].folder );
	}
}

/*
================
idAssetBrowser::Up
================
*/
void idAssetBrowser::Up() {
	const QString folder = location.folder;

	if ( !folder.isEmpty() ) {
		OpenFolder( location.root, ParentFolder( folder ) );
		Update( folder );
	}
}

/*
================
idAssetBrowser::SetListMode
================
*/
void idAssetBrowser::SetListMode( bool listMode ) {
	const QSignalBlocker blocker( modeButton );

	modeButton->setChecked( listMode );
	model.SetShortNames( !listMode );
	views->setCurrentIndex( listMode ? 1 : 0 );
	sizeSlider->setEnabled( !listMode );
	View()->scrollTo( View()->currentIndex() );
}

/*
================
idAssetBrowser::SetSize
================
*/
void idAssetBrowser::SetSize( int size ) {
	grid->setIconSize( QSize( size, size ) );
	grid->setGridSize( QSize( size + 20, size + 14 + grid->fontMetrics().height() ) );
}

/*
================
idAssetBrowser::Activate
================
*/
void idAssetBrowser::Activate( const QModelIndex &index ) {
	const asset_t *asset = model.Asset( index );

	if ( !asset ) {
		if ( index.isValid() ) {
			OpenFolder( location.root, model.Folder( index ) );
		}
	} else if ( onOpen ) {
		// opening it can change the list
		const asset_t copy = *asset;
		onOpen( copy );
	}
}

/*
================
idAssetBrowser::ShowMenu
================
*/
void idAssetBrowser::ShowMenu( QAbstractItemView *view, const QPoint &position ) {
	const QPersistentModelIndex	index = view->indexAt( position );
	const asset_t *				asset = model.Asset( index );
	QMenu						menu;

	if ( !index.isValid() ) {
		if ( onFolderMenu ) {
			onFolderMenu( menu );
			menu.exec( view->viewport()->mapToGlobal( position ) );
		}
		return;
	}
	menu.setDefaultAction( menu.addAction( "Open", this, [this, index]() { Activate( index ); } ) );
	if ( asset ) {
		const asset_t copy = *asset;
		if ( onMenu ) {
			onMenu( copy, menu );
		}
		menu.addSeparator();
		if ( !model.Find( copy.Folder() ).isValid() && copy.Folder() != location.folder ) {
			menu.addAction( "Go to Its Folder", this, [this, copy]() { ShowAsset( copy.Key() ); } );
		}
		menu.addAction( "Show in File Manager", this, [copy]() { ShowInFileManager( copy.path ); } );
		menu.addAction( "Copy Name", this, [copy]() { QGuiApplication::clipboard()->setText( copy.name ); } );
		menu.addAction( "Copy Path", this, [copy]() { QGuiApplication::clipboard()->setText( copy.file ); } );
	}
	menu.exec( view->viewport()->mapToGlobal( position ) );
}

/*
================
idAssetBrowser::ShowInFileManager
================
*/
void idAssetBrowser::ShowInFileManager( const QString &path ) {
#if defined( Q_OS_WIN )
	QProcess explorer;
	explorer.setProgram( "explorer.exe" );
	// it doesn't understand quotes around the whole argument, which Qt would use
	explorer.setNativeArguments( "/select,\"" + QDir::toNativeSeparators( path ) + "\"" );
	explorer.startDetached();
#elif defined( Q_OS_MACOS )
	QProcess::startDetached( "/usr/bin/open", { "-R", path } );
#else
	QDesktopServices::openUrl( QUrl::fromLocalFile( QFileInfo( path ).path() ) );
#endif
}

/*
================
idAssetBrowser::SaveSettings
================
*/
void idAssetBrowser::SaveSettings() const {
	QSettings settings;

	settings.setValue( "assetBrowser/list", modeButton->isChecked() );
	settings.setValue( "assetBrowser/size", sizeSlider->value() );
	settings.setValue( "assetBrowser/splitter", findChild<QSplitter *>( "assetSplitter" )->saveState() );
	settings.setValue( "assetBrowser/columns", list->header()->saveState() );
}

/*
================
idAssetBrowser::LoadSettings
================
*/
void idAssetBrowser::LoadSettings() {
	const QSettings settings;

	SetListMode( settings.value( "assetBrowser/list" ).toBool() );
	sizeSlider->setValue( settings.value( "assetBrowser/size", sizeSlider->value() ).toInt() );
	findChild<QSplitter *>( "assetSplitter" )->restoreState( settings.value( "assetBrowser/splitter" ).toByteArray() );
	list->header()->restoreState( settings.value( "assetBrowser/columns" ).toByteArray() );
}
