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

#include <QtGui/QFontDatabase>
#include <QtGui/QPainter>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/style/EditorStyle.h"
#include "tools/style/StyleGallery.h"

/*
================
ToolButton
================
*/
static QToolButton *ToolButton( editorIcon_t icon, const QString &tip, bool flat ) {
	QToolButton *button = new QToolButton;
	button->setIcon( idEditorStyle::Icon( icon ) );
	button->setToolTip( tip );
	button->setAccessibleName( tip );
	button->setAutoRaise( flat );
	return button;
}

/*
================
idStyleGallery::idStyleGallery
================
*/
idStyleGallery::idStyleGallery( QWidget *parent ) : QMainWindow( parent ) {
	setWindowTitle( "Style Gallery" );
	resize( 1280, 800 );
	setDockOptions( AnimatedDocks | AllowNestedDocks | AllowTabbedDocks );

	QMenu *file = menuBar()->addMenu( "&File" );
	file->addAction( idEditorStyle::Icon( ICON_NEW ), "&New" )->setShortcut( QKeySequence::New );
	file->addAction( idEditorStyle::Icon( ICON_SAVE ), "&Save" )->setEnabled( false );
	QAction *checked = file->addAction( "A &checked entry" );
	checked->setCheckable( true );
	checked->setChecked( true );
	file->addMenu( "&More" )->addAction( "An entry" );
	file->addSeparator();
	file->addAction( "&Close", this, &QWidget::close );
	QMenu *view = menuBar()->addMenu( "&View" );
	CreateToolBar();

	QTabWidget *documents = new QTabWidget;
	documents->setDocumentMode( true );
	documents->setTabsClosable( true );
	documents->addTab( CreateControls(), "Controls" );
	documents->addTab( CreateTable(), "Table" );
	setCentralWidget( documents );

	const auto addDock = [this, view]( const QString &title, QWidget *widget, Qt::DockWidgetArea area ) {
		QDockWidget *dock = new QDockWidget( title, this );
		dock->setWidget( widget );
		addDockWidget( area, dock );
		view->addAction( dock->toggleViewAction() );
		return dock;
	};
	setCorner( Qt::BottomLeftCorner, Qt::LeftDockWidgetArea );
	setCorner( Qt::BottomRightCorner, Qt::RightDockWidgetArea );
	QDockWidget *browser = addDock( "Asset Browser", CreateBrowser(), Qt::LeftDockWidgetArea );
	tabifyDockWidget( browser, addDock( "Layers", new QTreeWidget, Qt::LeftDockWidgetArea ) );
	browser->raise();
	QDockWidget *properties = addDock( "Decl Editor", CreateProperties(), Qt::RightDockWidgetArea );
	QDockWidget *log = addDock( "Console", CreateLog(), Qt::BottomDockWidgetArea );
	resizeDocks( { browser, properties }, { 430, 420 }, Qt::Horizontal );
	resizeDocks( { log }, { 180 }, Qt::Vertical );

	statusBar()->showMessage( "Examples of every control. Nothing here changes a project." );
}

/*
================
idStyleGallery::CreateToolBar
================
*/
void idStyleGallery::CreateToolBar() {
	QToolBar *bar = addToolBar( "Main" );
	bar->addAction( idEditorStyle::Icon( ICON_NEW ), "New" );
	bar->addAction( idEditorStyle::Icon( ICON_OPEN ), "Open" );
	bar->addAction( idEditorStyle::Icon( ICON_SAVE ), "Save" );
	bar->addSeparator();
	bar->addAction( idEditorStyle::Icon( ICON_UNDO ), "Undo" );
	bar->addAction( idEditorStyle::Icon( ICON_REDO ), "Redo" )->setEnabled( false );
	bar->addSeparator();
	QAction *grid = bar->addAction( idEditorStyle::Icon( ICON_GRID ), "Grid" );
	grid->setCheckable( true );
	grid->setChecked( true );
	bar->addAction( idEditorStyle::Icon( ICON_PLAY ), "Play" );
	bar->addAction( idEditorStyle::Icon( ICON_EXPORT ), "Export" );
	bar->addAction( idEditorStyle::Icon( ICON_SETTINGS ), "Settings" );
}

/*
================
idStyleGallery::CreateBrowser
================
*/
QWidget *idStyleGallery::CreateBrowser() {
	QTreeWidget *tree = new QTreeWidget;
	tree->setHeaderLabel( "Folders" );
	for ( const char *name : { "materials", "models", "particles", "sounds" } ) {
		QTreeWidgetItem *item = new QTreeWidgetItem( tree, { name } );
		for ( const char *child : { "characters", "props", "walls" } ) {
			new QTreeWidgetItem( new QTreeWidgetItem( item, { child } ), { "metal" } );
		}
	}
	tree->topLevelItem( 0 )->setExpanded( true );
	tree->setCurrentItem( tree->topLevelItem( 0 )->child( 2 ) );

	QListWidget *assets = new QListWidget;
	assets->setViewMode( QListView::IconMode );
	assets->setIconSize( QSize( 88, 88 ) );
	assets->setGridSize( QSize( 104, 118 ) );
	assets->setResizeMode( QListView::Adjust );
	assets->setMovement( QListView::Static );
	for ( int i = 0; i < 14; i++ ) {
		QPixmap picture( 88, 88 );
		QPainter painter( &picture );
		QLinearGradient gradient( 0, 0, 88, 88 );
		gradient.setColorAt( 0.0, QColor::fromHsl( i * 47 % 360, 50, 130 ) );
		gradient.setColorAt( 1.0, QColor::fromHsl( i * 47 % 360, 50, 50 ) );
		painter.fillRect( picture.rect(), gradient );
		painter.end();
		new QListWidgetItem( QIcon( picture ), QString( "wall_%1" ).arg( i + 1, 2, 10, QChar( '0' ) ), assets );
	}
	assets->setCurrentRow( 1 );

	QSplitter *splitter = new QSplitter;
	splitter->addWidget( tree );
	splitter->addWidget( assets );
	splitter->setSizes( { 170, 260 } );

	QSlider *size = new QSlider( Qt::Horizontal );
	size->setValue( 60 );
	size->setMaximumWidth( 90 );
	QHBoxLayout *bar = new QHBoxLayout;
	bar->setSpacing( 2 );
	bar->addWidget( ToolButton( ICON_BACK, "Back", true ) );
	bar->addWidget( ToolButton( ICON_FORWARD, "Forward", true ) );
	bar->addWidget( ToolButton( ICON_UP, "Up", true ) );
	bar->addWidget( CreateSearchField( "Search assets" ), 1 );
	bar->addWidget( size );
	bar->addWidget( ToolButton( ICON_LIST, "List", true ) );

	QWidget *widget = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( widget );
	layout->addLayout( bar );
	layout->addWidget( splitter, 1 );
	return widget;
}

/*
================
idStyleGallery::CreateProperties
================
*/
QWidget *idStyleGallery::CreateProperties() {
	QWidget *			page = new QWidget;
	idPropertyForm *	form = new idPropertyForm( page );

	const auto vector = []( std::initializer_list<const char *> names ) {
		QHBoxLayout *layout = new QHBoxLayout;
		layout->setSpacing( 4 );
		for ( const char *name : names ) {
			QDoubleSpinBox *box = new QDoubleSpinBox;
			box->setRange( -99999.0, 99999.0 );
			box->setButtonSymbols( QAbstractSpinBox::NoButtons );
			box->setMinimumWidth( 40 );
			layout->addWidget( new QLabel( name ) );
			layout->addWidget( box, 1 );
			layout->addSpacing( name == *( names.end() - 1 ) ? 0 : 4 );
		}
		return layout;
	};
	const auto decl = []( const QString &name ) {
		QHBoxLayout *layout = new QHBoxLayout;
		layout->setSpacing( 2 );
		layout->addWidget( new QLineEdit( name ), 1 );
		layout->addWidget( ToolButton( ICON_FOLDER, "Choose", false ) );
		layout->addWidget( ToolButton( ICON_CLEAR, "Clear", false ) );
		layout->addWidget( ToolButton( ICON_VISIBLE, "Visible", false ) );
		layout->addWidget( ToolButton( ICON_HIDDEN, "Hidden", false ) );
		return layout;
	};

	QLineEdit *inherit = new QLineEdit( "monster_default" );
	inherit->setEnabled( false );
	form->AddProperty( "Inherit", inherit );
	form->AddProperty( "Spawn Position", vector( { "X", "Y", "Z" } ) );
	form->AddProperty( "Spawn Orientation", vector( { "P", "Y", "R" } ) );
	QDoubleSpinBox *mass = new QDoubleSpinBox;
	mass->setMaximum( 10000.0 );
	mass->setValue( 120.0 );
	idPropertyLabel *label = form->AddProperty( "Mass", mass );
	label->setToolTip( "Orange names have a value of their own instead of the inherited one" );
	label->SetModified( true );
	form->AddProperty( "Model", decl( "models/props/crate.gltf" ) );
	form->AddProperty( "Skin", decl( "" ) );
	QComboBox *team = new QComboBox;
	team->addItems( { "None", "Player", "Monsters" } );
	form->AddProperty( "Team", team );
	QComboBox *joint = new QComboBox;
	joint->setEditable( true );
	joint->addItems( { "origin", "head", "hand" } );
	form->AddProperty( "Joint", joint );
	QCheckBox *solid = new QCheckBox;
	solid->setChecked( true );
	form->AddProperty( "Solid", solid );
	form->AddProperty( "Hidden", new QCheckBox );
	QSlider *volume = new QSlider( Qt::Horizontal );
	volume->setValue( 70 );
	form->AddProperty( "Volume", volume );

	QScrollArea *scroll = new QScrollArea;
	scroll->setFrameShape( QFrame::NoFrame );
	scroll->setWidgetResizable( true );
	scroll->setWidget( page );
	page->setAutoFillBackground( false );
	scroll->viewport()->setAutoFillBackground( false );

	QWidget *widget = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( widget );
	layout->addWidget( CreateSearchField( "Search properties" ) );
	layout->addWidget( scroll, 1 );
	return widget;
}

/*
================
idStyleGallery::CreateControls
================
*/
QWidget *idStyleGallery::CreateControls() {
	QGroupBox *buttons = new QGroupBox( "Buttons" );
	QHBoxLayout *row = new QHBoxLayout( buttons );
	QPushButton *main = new QPushButton( "Default" );
	main->setDefault( true );
	QPushButton *toggled = new QPushButton( "Checked" );
	toggled->setCheckable( true );
	toggled->setChecked( true );
	QPushButton *disabled = new QPushButton( "Disabled" );
	disabled->setEnabled( false );
	row->addWidget( main );
	row->addWidget( new QPushButton( idEditorStyle::Icon( ICON_ADD ), "Normal" ) );
	row->addWidget( toggled );
	row->addWidget( disabled );
	row->addStretch();

	QGroupBox *choices = new QGroupBox( "Choices" );
	row = new QHBoxLayout( choices );
	QRadioButton *first = new QRadioButton( "First" );
	first->setChecked( true );
	QCheckBox *partly = new QCheckBox( "Partly" );
	partly->setTristate( true );
	partly->setCheckState( Qt::PartiallyChecked );
	QCheckBox *locked = new QCheckBox( "Disabled" );
	locked->setChecked( true );
	locked->setEnabled( false );
	row->addWidget( first );
	row->addWidget( new QRadioButton( "Second" ) );
	row->addWidget( partly );
	row->addWidget( locked );
	row->addStretch();

	QGroupBox *numbers = new QGroupBox( "Values" );
	QFormLayout *form = new QFormLayout( numbers );
	form->addRow( "Number", new QSpinBox );
	QProgressBar *progress = new QProgressBar;
	progress->setValue( 45 );
	form->addRow( "Progress", progress );
	form->addRow( "Empty", new QLineEdit );

	QGroupBox *icons = new QGroupBox( "Icons" );
	row = new QHBoxLayout( icons );
	row->setSpacing( 0 );
	for ( int i = 0; i < NUM_EDITORICONS; i++ ) {
		row->addWidget( ToolButton( (editorIcon_t)i, QString( "Icon %1" ).arg( i ), true ) );
	}
	row->addStretch();

	QWidget *widget = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( widget );
	layout->addWidget( buttons );
	layout->addWidget( choices );
	layout->addWidget( numbers );
	layout->addWidget( icons );
	layout->addStretch();
	return widget;
}

/*
================
idStyleGallery::CreateTable
================
*/
QWidget *idStyleGallery::CreateTable() {
	QTableWidget *table = new QTableWidget( 12, 3 );
	table->setHorizontalHeaderLabels( { "Name", "Type", "Size" } );
	table->setAlternatingRowColors( true );
	table->setSelectionBehavior( QAbstractItemView::SelectRows );
	table->horizontalHeader()->setStretchLastSection( true );
	for ( int i = 0; i < table->rowCount(); i++ ) {
		table->setItem( i, 0, new QTableWidgetItem( QString( "asset_%1" ).arg( i + 1 ) ) );
		table->setItem( i, 1, new QTableWidgetItem( i % 3 ? "material" : "model" ) );
		table->setItem( i, 2, new QTableWidgetItem( QString( "%1 KB" ).arg( i * 37 + 5 ) ) );
	}
	table->selectRow( 2 );
	return table;
}

/*
================
idStyleGallery::CreateLog
================
*/
QWidget *idStyleGallery::CreateLog() {
	QPlainTextEdit *text = new QPlainTextEdit;
	text->setReadOnly( true );
	text->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
	text->appendPlainText( "Normal output of the engine" );
	text->appendHtml( QString( "<span style='color:%1'>WARNING: an example of a warning</span>" ).arg( idEditorStyle::Color( COLOR_WARNING ).name() ) );
	text->appendHtml( QString( "<span style='color:%1'>ERROR: an example of an error</span>" ).arg( idEditorStyle::Color( COLOR_ERROR ).name() ) );

	QLineEdit *input = new QLineEdit;
	input->setPlaceholderText( "Command" );
	QWidget *widget = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( widget );
	layout->addWidget( text, 1 );
	layout->addWidget( input );
	return widget;
}
