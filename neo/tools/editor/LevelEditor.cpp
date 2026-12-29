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
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <QtCore/QMimeData>
#include <QtCore/QTimer>
#include <QtGui/QActionGroup>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <vector>

#include "tools/editor/AssetBrowser.h"
#include "tools/editor/LevelCheckPanel.h"
#include "tools/editor/LevelEditor.h"
#include "tools/style/EditorStyle.h"

static const char *	modeNames[NUM_SELECTMODES][2] = {
	{ "Corners",	"corner" },
	{ "Edges",		"edge" },
	{ "Faces",		"face" },
	{ "Meshes",		"mesh" },
	{ "Objects",	"object" }
};
static const char *		transformNames[NUM_TRANSFORMS][2] = { { "Move", "W" }, { "Rotate", "R" }, { "Scale", "E" } };
static const char *	viewNames[NUM_LEVELVIEWS] = { "3D", "Top", "Front", "Side" };

/*
===============================================================================

	idLevelCommand

===============================================================================
*/

class idLevelCommand : public QUndoCommand {
public:
							idLevelCommand( idLevelEditor &levelEditor, const QList<levelChange_t> &list, const QString &action ) :
								QUndoCommand( action ), editor( levelEditor ), changes( list ) {}

	virtual void			undo() override { editor.Replace( changes, false ); }
	virtual void			redo() override { setObsolete( !editor.Replace( changes, true ) ); }

private:
	idLevelEditor &			editor;
	QList<levelChange_t>	changes;
};

/*
===============================================================================

	idChangeList

===============================================================================
*/

class idChangeList : public idLevelEditVisitor {
public:
	explicit				idChangeList( const idEngineLevel &engineLevel ) : level( engineLevel ) {}

	virtual void			Edit( const levelEdit_t &edit ) override {
								int length;
								const char *text = level.GetFileText( edit.file, length );
								changes.append( { edit.file, edit.start, QByteArray( text + edit.start, edit.oldLength ), QByteArray( edit.newText, edit.newLength ) } );
							}

	QList<levelChange_t>	changes;

private:
	const idEngineLevel &	level;
};

/*
===============================================================================

	idLevelEditor

===============================================================================
*/

/*
================
idLevelEditor::idLevelEditor
================
*/
idLevelEditor::idLevelEditor( const asset_t &levelAsset, const QString &projectContent, idAssetPicker *assetPicker ) : level( NULL ), window( NULL ), views(), modeButtons(), viewButtons(), panes(), specialActions(), isRefused( false ),
		asset( levelAsset ), content( projectContent ), flyTime( 0 ), picker( *this, assetPicker ) {
	status = new QLabel;
	status->setTextFormat( Qt::PlainText );
	hint = new QLabel;
	hint->setTextFormat( Qt::PlainText );
	hint->setAlignment( Qt::AlignRight | Qt::AlignVCenter );

	QSplitter *splitter = new QSplitter( Qt::Vertical );
	splitter->setChildrenCollapsible( false );
	for ( QSplitter *&row : rows ) {
		row = new QSplitter( Qt::Horizontal );
		row->setChildrenCollapsible( false );
		splitter->addWidget( row );
	}

	check = new idCheckPanel( *this );
	check->hide();
	splitter->addWidget( check );
	create = new idCreatePanel( *this, &picker );
	properties = new idLevelProperties( *this, &picker );
	panels = new QStackedWidget;
	panels->addWidget( properties );
	panels->addWidget( create );
	meshTools = new idMeshPanel( *this );
	textures = new idTexturePanel( *this, &picker );
	QWidget *tools = new QWidget;
	QVBoxLayout *toolLayout = new QVBoxLayout( tools );
	toolLayout->setContentsMargins( 0, 0, 0, 0 );
	toolLayout->addWidget( textures );
	toolLayout->addWidget( meshTools );
	toolLayout->addStretch( 1 );
	toolPage = new QScrollArea;
	toolPage->setFrameShape( QFrame::NoFrame );
	toolPage->setWidgetResizable( true );
	toolPage->setWidget( tools );
	panels->addWidget( toolPage );
	tree = new idLevelTree( *this );
	column = new QSplitter( Qt::Vertical );
	column->setChildrenCollapsible( false );
	column->setMinimumWidth( 220 );
	column->addWidget( tree );
	column->addWidget( panels );
	column->setSizes( { 400, 600 } );
	column->restoreState( QSettings().value( "levelEditor/column" ).toByteArray() );
	connect( column, &QSplitter::splitterMoved, this, [this]() { SaveSettings(); } );
	sides = new QSplitter( Qt::Horizontal );
	sides->setChildrenCollapsible( false );
	sides->addWidget( splitter );
	sides->addWidget( column );
	sides->setStretchFactor( 0, 1 );
	sides->setSizes( { 1000, qMax( QSettings().value( "levelEditor/panelWidth", 360 ).toInt(), 220 ) } );
	connect( sides, &QSplitter::splitterMoved, this, [this]() { SaveSettings(); } );

	QHBoxLayout *statusLine = new QHBoxLayout;
	statusLine->setContentsMargins( 6, 3, 6, 3 );
	statusLine->addWidget( status );
	statusLine->addWidget( hint, 1 );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 0 );
	layout->addWidget( CreateToolBar() );
	pathLayout = new QHBoxLayout;
	pathLayout->setContentsMargins( 4, 0, 4, 4 );
	pathLayout->setSpacing( 3 );
	QButtonGroup *copyButtons = new QButtonGroup( this );
	const auto copyButton = [this, copyButtons]( const QString &text, const QString &tip, bool isOverride ) {
		QToolButton *b = new QToolButton;
		b->setText( text );
		b->setToolTip( tip );
		b->setCheckable( true );
		b->setFocusPolicy( Qt::NoFocus );
		b->hide();
		copyButtons->addButton( b );
		pathLayout->addWidget( b );
		connect( b, &QToolButton::clicked, this, [this, isOverride]() { SetOverriding( isOverride ); } );
		return b;
	};
	pathLayout->addSpacing( 8 );
	editButton = copyButton( "Edit", "Change the prefab, and with it all of its copies (O)", false );
	overrideButton = copyButton( "Override", "Change only this copy (O)", true );
	pathLayout->addStretch( 1 );
	layout->addLayout( pathLayout );
	layout->addWidget( sides, 1 );
	layout->addLayout( statusLine );

	clock.start();
	flyTimer = new QTimer( this );
	flyTimer->setTimerType( Qt::PreciseTimer );
	flyTimer->setInterval( 15 );
	connect( flyTimer, &QTimer::timeout, this, [this]() {
		const qint64 now = clock.elapsed();
		if ( !window || !window->Fly( qMin( now - flyTime, (qint64)100 ) * 0.001f ) ) {
			flyTimer->stop();
		}
		flyTime = now;
	} );
	connect( &undo, &QUndoStack::indexChanged, this, [this]() { Changed(); } );
	connect( &undo, &QUndoStack::cleanChanged, this, [this]() { Changed(); } );
}

/*
================
idLevelEditor::~idLevelEditor
================
*/
idLevelEditor::~idLevelEditor() {
	// clearing the steps would still report changes
	onChanged = NULL;
	undo.disconnect( this );
	if ( level ) {
		level->Free();
		level = NULL;
	}
}

/*
================
idLevelEditor::CanOpen
================
*/
bool idLevelEditor::CanOpen( const asset_t &asset ) {
	return asset.kind != ASSET_DECL && ( asset.file.endsWith( ".level", Qt::CaseInsensitive ) || asset.file.endsWith( ".prefab", Qt::CaseInsensitive ) );
}

/*
================
idLevelEditor::StartGraphics
================
*/
bool idLevelEditor::StartGraphics() {
	return levelEngine->StartGraphics( idEngineWindow::Graphics( false ) );
}

/*
================
idLevelEditor::Name
================
*/
QString idLevelEditor::Name() const {
	return asset.file.section( '/', -1 ).section( '.', 0, -2 );
}

/*
================
idLevelEditor::Title
================
*/
QString idLevelEditor::Title() const {
	return asset.file.section( '/', -1 );
}

/*
================
idLevelEditor::CreateToolBar
================
*/
QWidget *idLevelEditor::CreateToolBar() {
	QWidget *bar = new QWidget;
	QHBoxLayout *layout = new QHBoxLayout( bar );
	layout->setContentsMargins( 4, 4, 4, 4 );
	layout->setSpacing( 3 );

	const auto add = [layout]( const QString &name, const QString &tip ) {
		QToolButton *b = new QToolButton;
		b->setToolTip( tip );
		b->setAccessibleName( name );
		// the keys stay with the view
		b->setFocusPolicy( Qt::NoFocus );
		layout->addWidget( b );
		return b;
	};
	const auto button = [this, add]( editorIcon_t icon, const QString &tip, const std::function<void()> &action ) {
		QToolButton *b = add( tip, tip );
		b->setIcon( idEditorStyle::Icon( icon ) );
		connect( b, &QToolButton::clicked, this, action );
		return b;
	};
	const auto toggle = [add]( const QString &name, const QString &tip ) {
		QToolButton *b = add( name, tip );
		b->setText( name );
		b->setCheckable( true );
		return b;
	};
	const QSettings settings;

	saveButton = button( ICON_SAVE, "Save", [this]() {
		if ( onSave ) {
			onSave();
		}
	} );
	undoButton = button( ICON_UNDO, "Undo", [this]() { undo.undo(); } );
	redoButton = button( ICON_REDO, "Redo", [this]() { undo.redo(); } );
	layout->addSpacing( 8 );

	createButton = toggle( "Create", "Create meshes, volumes and entities (B)" );
	connect( createButton, &QToolButton::clicked, this, [this]( bool checked ) { SetCreating( checked ); } );
	layout->addSpacing( 8 );

	static const char *modeTips[NUM_SELECTMODES] = {
		"Select corners of meshes (1)",
		"Select edges of meshes (2). A double-click selects the whole loop",
		"Select faces of meshes (3)",
		"Select meshes and volumes, also those of an entity (4)",
		"Select entities, models, prefabs, and meshes that belong to none (5)"
	};
	for ( int i = 0; i < NUM_SELECTMODES; i++ ) {
		modeButtons[i] = toggle( modeNames[i][0], modeTips[i] );
		connect( modeButtons[i], &QToolButton::clicked, this, [this, i]() { SetMode( (selectMode_t)i ); } );
	}
	layout->addSpacing( 8 );

	static const char *transformTips[NUM_TRANSFORMS] = {
		"Move the selection",
		"Turn the selection, in steps of 15 degrees with Snap",
		"Make the selected corners, edges or faces larger or smaller. Whole meshes have handles at their sides"
	};
	QMenu *menu = new QMenu( this );
	QActionGroup *group = new QActionGroup( menu );
	menu->setToolTipsVisible( true );
	for ( int i = 0; i < NUM_TRANSFORMS; i++ ) {
		transformActions[i] = menu->addAction( QString( "%1\t%2" ).arg( transformNames[i][0], transformNames[i][1] ) );
		transformActions[i]->setToolTip( transformTips[i] );
		transformActions[i]->setCheckable( true );
		transformActions[i]->setChecked( i == TRANSFORM_MOVE );
		group->addAction( transformActions[i] );
		connect( transformActions[i], &QAction::triggered, this, [this, i]() { SetTransform( (levelTransform_t)i ); } );
	}
	menu->addSeparator();
	for ( int i = 0; i < 3; i++ ) {
		mirrorActions[i] = menu->addAction( QString( "Mirror along %1" ).arg( QChar( 'X' + i ) ) );
		mirrorActions[i]->setToolTip( "Turn the selected meshes and volumes into their mirror image" );
		connect( mirrorActions[i], &QAction::triggered, this, [this, i]() { Mirror( i ); } );
	}
	transformButton = add( "What the handles do", "What the handles of the selection do" );
	transformButton->setText( transformNames[ TRANSFORM_MOVE ][0] );
	transformButton->setMenu( menu );
	transformButton->setPopupMode( QToolButton::InstantPopup );
	layout->addSpacing( 8 );

	clipButton = toggle( "Clip", "Cut meshes and volumes along a line that is dragged in a 2D view (C)" );
	connect( clipButton, &QToolButton::clicked, this, [this]( bool checked ) { SetClip( checked ? CLIP_BOTH : CLIP_NONE ); } );
	paintButton = toggle( "Paint", "Put a material on every face that is clicked (X)" );
	connect( paintButton, &QToolButton::clicked, this, [this]( bool checked ) { SetPainting( checked ); } );
	layout->addSpacing( 8 );

	snapButton = toggle( "Snap", "Move along the grid" );
	snapButton->setChecked( settings.value( "levelEditor/snap", true ).toBool() );
	gridBox = new QComboBox;
	gridBox->setToolTip( "Size of the grid ([ and ])" );
	gridBox->setAccessibleName( "Size of the grid" );
	gridBox->setFocusPolicy( Qt::NoFocus );
	for ( double size = 0.125; size <= 512.0; size *= 2.0 ) {
		gridBox->addItem( QString::number( size ), size );
	}
	gridBox->setCurrentIndex( qMax( gridBox->findText( settings.value( "levelEditor/grid", "16" ).toString() ), 0 ) );
	connect( gridBox, &QComboBox::currentIndexChanged, this, [this]() { UpdateViews(); } );
	layout->addWidget( gridBox );
	gridButton = toggle( "Grid", "Show the grid" );
	gridButton->setChecked( settings.value( "levelEditor/showGrid", true ).toBool() );
	lightButton = toggle( "Lighting", "Show the lights of the level. Otherwise the camera has a light" );
	lightButton->setChecked( settings.value( "levelEditor/lighting", true ).toBool() );
	connect( gridButton, &QToolButton::toggled, this, [this]() { UpdateViews(); } );
	connect( lightButton, &QToolButton::toggled, this, [this]( bool checked ) {
		if ( level ) {
			level->SetLighting( checked );
			UpdateViews();
		}
	} );
	layout->addSpacing( 8 );
	checkButton = toggle( "Check", "List problems in the level, like holes and faces that aren't flat" );
	connect( checkButton, &QToolButton::toggled, this, [this]( bool checked ) { check->setVisible( checked ); } );
	layout->addStretch( 1 );

	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		viewButtons[i] = toggle( viewNames[i], i == LEVELVIEW_3D ? QString( "Show the 3D view" ) : QString( "Show the view from the %1" ).arg( QString( viewNames[i] ).toLower() ) );
		connect( viewButtons[i], &QToolButton::clicked, this, [this, i]( bool checked ) { ShowView( i, checked ); } );
	}
	return bar;
}

/*
================
idLevelEditor::CreateViews
================
*/
void idLevelEditor::CreateViews() {
	const QStringList	shown = QSettings().value( "levelEditor/views", "3D" ).toString().split( ',' );
	const QStringList	special = QSettings().value( "levelEditor/specialMaterials" ).toString().split( ',' );
	const QStringList	collision = QSettings().value( "levelEditor/collision" ).toString().split( ',' );
	const QStringList	navigationViews = QSettings().value( "levelEditor/navigationViews" ).toString().split( ',' );
	QWidget *			widgets[NUM_LEVELVIEWS];
	bool				anyView = false;

	navigation = QSettings().value( "levelEditor/navigation" ).toString();
	layerDelay = 0;
	layerTimer = new QTimer( this );
	layerTimer->setSingleShot( true );
	connect( layerTimer, &QTimer::timeout, this, &idLevelEditor::UpdateLayers );

	if ( StartGraphics() ) {
		window = new idLevelWindow( *this );
		views[ LEVELVIEW_3D ] = window;
		widgets[ LEVELVIEW_3D ] = window->Widget();
	} else {
		QLabel *label = new QLabel( QString( "The 3D view needs a graphics card with Vulkan.\n\n%1" ).arg( QString::fromUtf8( levelEngine->GetGraphicsError() ).trimmed() ) );
		label->setTextFormat( Qt::PlainText );
		label->setWordWrap( true );
		label->setAlignment( Qt::AlignCenter );
		label->setMinimumSize( 120, 90 );
		widgets[ LEVELVIEW_3D ] = label;
	}
	for ( int i = LEVELVIEW_TOP; i < NUM_LEVELVIEWS; i++ ) {
		views[i] = new idLevelFlatView( *this, (levelViewType_t)i );
		widgets[i] = views[i]->Widget();
	}
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		QMenu *menu = NULL;
		if ( views[i] ) {
			menu = new QMenu( this );
			specialActions[i] = menu->addAction( "Special Materials\tT" );
			specialActions[i]->setToolTip( "Show clips, triggers and other faces that aren't drawn in the game" );
			specialActions[i]->setCheckable( true );
			specialActions[i]->setChecked( special.contains( viewNames[i] ) );
			views[i]->view.showSpecial = specialActions[i]->isChecked();
			menu->setToolTipsVisible( true );
			connect( specialActions[i], &QAction::triggered, this, [this, i]( bool checked ) { SetShowSpecial( i, checked ); } );
			collisionActions[i] = menu->addAction( "Collision" );
			collisionActions[i]->setToolTip( "Show what things collide with. Blue is solid, purple stops players, and orange only monsters" );
			collisionActions[i]->setCheckable( true );
			collisionActions[i]->setChecked( collision.contains( viewNames[i] ) );
			views[i]->view.showCollision = collisionActions[i]->isChecked();
			connect( collisionActions[i], &QAction::triggered, this, [this, i]( bool checked ) { SetShowCollision( i, checked ); } );
			for ( int j = 0; levelEngine->GetNavigation( j ); j++ ) {
				const QString name = QString::fromUtf8( levelEngine->GetNavigation( j ) );
				QAction *action = menu->addAction( QString( "Navigation: %1" ).arg( name ) );
				action->setToolTip( "Show the floors that characters of this size can walk on" );
				action->setCheckable( true );
				action->setChecked( navigationViews.contains( viewNames[i] ) && navigation == name );
				views[i]->view.showNavigation |= action->isChecked();
				navigationActions[i].append( action );
				connect( action, &QAction::triggered, this, [this, i, name]( bool checked ) { SetNavigation( i, checked ? name : QString() ); } );
			}
			if ( i == LEVELVIEW_3D ) {
				CreateViewModes( menu );
			}
		}
		panes[i] = new idLevelPane( viewNames[i], widgets[i], menu );
		rows[ i / 2 ]->addWidget( panes[i] );
		viewButtons[i]->setChecked( shown.contains( viewNames[i] ) );
		anyView |= viewButtons[i]->isChecked() && views[i];
	}
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		// without the 3D view there would be nothing else
		if ( !anyView ) {
			viewButtons[i]->setChecked( true );
		}
		panes[i]->setVisible( viewButtons[i]->isChecked() );
	}
	if ( window ) {
		ShowViewMode();
	}
	for ( int i = 0; i < 2; i++ ) {
		rows[i]->setVisible( viewButtons[ i * 2 ]->isChecked() || viewButtons[ i * 2 + 1 ]->isChecked() );
		rows[i]->setSizes( { 1000, 1000 } );
	}
	static_cast<QSplitter *>( rows[0]->parentWidget() )->setSizes( { 1000, 1000, 400 } );
	LayersChanged( 0 );
}

/*
================
idLevelEditor::LayersChanged

What is shown is the old one until then
================
*/
void idLevelEditor::LayersChanged( int delay ) {
	for ( idLevelView *view : views ) {
		if ( view && ( view->view.showCollision || view->view.showNavigation ) ) {
			layerTimer->start( delay );
			return;
		}
	}
	layerTimer->stop();
}

/*
================
idLevelEditor::UpdateLayers

In a large level this takes longer, and then it waits for a longer pause between changes
================
*/
void idLevelEditor::UpdateLayers() {
	const char *	problem;
	bool			showCollision = false;
	bool			showNavigation = false;
	QElapsedTimer	timer;

	if ( !level ) {
		return;
	}
	for ( idLevelView *view : views ) {
		showCollision |= view && view->view.showCollision;
		showNavigation |= view && view->view.showNavigation;
	}
	timer.start();
	if ( !level->UpdateLayers( showCollision, showNavigation ? navigation.toUtf8().constData() : "", problem ) ) {
		return;
	}
	layerDelay = qBound( 300, (int)timer.elapsed() * 3, 5000 );
	if ( problem[0] ) {
		ShowHint( QString::fromUtf8( problem ) );
	}
	UpdateViews();
}

/*
================
idLevelEditor::SetShowCollision
================
*/
void idLevelEditor::SetShowCollision( int type, bool enable ) {
	views[ type ]->view.showCollision = enable;
	collisionActions[ type ]->setChecked( enable );
	views[ type ]->UpdateView();
	LayersChanged( 0 );
	SaveSettings();
}

/*
================
idLevelEditor::SetNavigation

Another size also replaces the one in the other views
================
*/
void idLevelEditor::SetNavigation( int type, const QString &name ) {
	if ( !name.isEmpty() ) {
		navigation = name;
	}
	views[ type ]->view.showNavigation = !name.isEmpty();
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		for ( int j = 0; j < navigationActions[i].size(); j++ ) {
			navigationActions[i][j]->setChecked( views[i]->view.showNavigation && navigation == QString::fromUtf8( levelEngine->GetNavigation( j ) ) );
		}
	}
	LayersChanged( 0 );
	UpdateViews();
	SaveSettings();
}

/*
================
idLevelEditor::ShowView
================
*/
void idLevelEditor::ShowView( int type, bool show ) {
	bool others = false;

	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		others |= ( i != type && viewButtons[i]->isChecked() );
	}
	// one always stays
	show |= !others;
	viewButtons[ type ]->setChecked( show );
	panes[ type ]->setVisible( show );
	rows[ type / 2 ]->setVisible( viewButtons[ type & ~1 ]->isChecked() || viewButtons[ type | 1 ]->isChecked() );
	SaveSettings();
	UpdateViews();
}

/*
================
idLevelEditor::SetShowSpecial
================
*/
void idLevelEditor::SetShowSpecial( int type, bool enable ) {
	views[ type ]->view.showSpecial = enable;
	specialActions[ type ]->setChecked( enable );
	views[ type ]->UpdateView();
	SaveSettings();
}

// the same as in Unreal. The keys without Alt choose what to select
static const struct {
	int				key;
	const char *	mode;
} viewModeKeys[] = {
	{ Qt::Key_2, "wireframe" },
	{ Qt::Key_3, "unlit" },
	{ Qt::Key_4, "lit" },
	{ Qt::Key_5, "detailLighting" },
	{ Qt::Key_6, "lightingOnly" },
	{ Qt::Key_7, "lightComplexity" },
	{ Qt::Key_8, "overdraw" }
};

/*
================
idLevelEditor::CreateViewModes

Adds them to the menu of the 3D view, one of them is always on
================
*/
void idLevelEditor::CreateViewModes( QMenu *menu ) {
	const QString	saved = QSettings().value( "levelEditor/viewMode" ).toString();
	QActionGroup *	group = new QActionGroup( menu );
	QString			heading;
	levelViewMode_t	mode;

	menu->addSeparator();
	for ( int i = 0; levelEngine->GetViewMode( i, mode ); i++ ) {
		QString text = mode.label;
		if ( heading != mode.group ) {
			heading = mode.group;
			menu->addSection( heading );
		}
		for ( const auto &shortcut : viewModeKeys ) {
			if ( !strcmp( shortcut.mode, mode.name ) ) {
				text += '\t' + QKeySequence( Qt::ALT | (Qt::Key)shortcut.key ).toString( QKeySequence::NativeText );
			}
		}
		QAction *action = menu->addAction( text );
		action->setToolTip( mode.description );
		action->setCheckable( true );
		action->setChecked( i == 0 || saved == mode.name );
		group->addAction( action );
		if ( action->isChecked() ) {
			window->view.mode = i;
		}
		viewModeActions.append( action );
		connect( action, &QAction::triggered, this, [this, i]() { SetViewMode( i ); } );
	}
}

/*
================
idLevelEditor::ShowViewMode

A picture that looks wrong should say why, so everything but the normal mode is next to the view's name
================
*/
void idLevelEditor::ShowViewMode() {
	levelViewMode_t mode;

	levelEngine->GetViewMode( window->view.mode, mode );
	panes[ LEVELVIEW_3D ]->SetName( window->view.mode == 0 ? QString( viewNames[ LEVELVIEW_3D ] ) : QString( "%1: %2" ).arg( viewNames[ LEVELVIEW_3D ], mode.label ) );
}

/*
================
idLevelEditor::SetViewMode
================
*/
void idLevelEditor::SetViewMode( int mode ) {
	if ( !window || mode < 0 || mode >= viewModeActions.size() ) {
		return;
	}
	window->view.mode = mode;
	viewModeActions[ mode ]->setChecked( true );
	ShowViewMode();
	window->UpdateView();
	SaveSettings();
}

/*
================
idLevelEditor::SetViewModeForKey
================
*/
bool idLevelEditor::SetViewModeForKey( int key ) {
	levelViewMode_t mode;

	for ( const auto &shortcut : viewModeKeys ) {
		for ( int i = 0; shortcut.key == key && levelEngine->GetViewMode( i, mode ); i++ ) {
			if ( !strcmp( shortcut.mode, mode.name ) ) {
				SetViewMode( i );
				return true;
			}
		}
	}
	return false;
}

/*
================
idLevelEditor::SaveSettings
================
*/
void idLevelEditor::SaveSettings() const {
	QSettings	settings;
	QStringList	shown, special, collision, navigationViews;

	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		if ( viewButtons[i]->isChecked() ) {
			shown.append( viewNames[i] );
		}
		if ( views[i] && views[i]->view.showSpecial ) {
			special.append( viewNames[i] );
		}
		if ( views[i] && views[i]->view.showCollision ) {
			collision.append( viewNames[i] );
		}
		if ( views[i] && views[i]->view.showNavigation ) {
			navigationViews.append( viewNames[i] );
		}
	}
	settings.setValue( "levelEditor/views", shown.join( ',' ) );
	settings.setValue( "levelEditor/specialMaterials", special.join( ',' ) );
	settings.setValue( "levelEditor/collision", collision.join( ',' ) );
	settings.setValue( "levelEditor/navigationViews", navigationViews.join( ',' ) );
	settings.setValue( "levelEditor/navigation", navigation );
	levelViewMode_t mode;
	if ( window && levelEngine->GetViewMode( window->view.mode, mode ) ) {
		settings.setValue( "levelEditor/viewMode", mode.name );
	}
	settings.setValue( "levelEditor/snap", snapButton->isChecked() );
	settings.setValue( "levelEditor/grid", gridBox->currentText() );
	settings.setValue( "levelEditor/showGrid", gridButton->isChecked() );
	settings.setValue( "levelEditor/lighting", lightButton->isChecked() );
	settings.setValue( "levelEditor/panelWidth", column->width() );
	settings.setValue( "levelEditor/column", column->saveState() );
}

/*
================
idLevelEditor::Load
================
*/
bool idLevelEditor::Load() {
	level = levelEngine->Open( asset.file.toUtf8() );
	if ( !level ) {
		return false;
	}
	FindFiles();
	level->SetLighting( lightButton->isChecked() );
	CreateViews();
	if ( window ) {
		level->GetStart( window->view );
	}
	// its window gives it the keyboard, so the shortcuts work right away
	setFocusProxy( views[ LEVELVIEW_TOP ]->Widget() );
	SetMode( SELECT_OBJECTS );
	Changed();
	return true;
}

/*
================
idLevelEditor::Text
================
*/
QByteArray idLevelEditor::Text( int file ) const {
	int length;
	const char *text = level->GetFileText( file, length );
	return QByteArray( text, length );
}

/*
================
idLevelEditor::ReadFile
================
*/
bool idLevelEditor::ReadFile( const QString &path, QByteArray &text ) {
	QFile file( path );

	if ( !file.open( QIODevice::ReadOnly ) ) {
		return false;
	}
	text = file.readAll();
	return true;
}

/*
================
idLevelEditor::FindFiles

The engine reads more files when a prefab is placed that wasn't there before
================
*/
void idLevelEditor::FindFiles() {
	for ( int i = files.size(); i < level->NumFiles(); i++ ) {
		const QString name = QString::fromUtf8( level->GetFileName( i ) );
		files.append( { name, Text( i ), QFile::exists( content + '/' + name ) } );
	}
}

/*
================
idLevelEditor::Refresh
================
*/
void idLevelEditor::Refresh( const asset_t *newAsset ) {
	QList<levelChange_t> changes;

	if ( newAsset ) {
		asset = *newAsset;
	}
	// changes that aren't saved stay, and saving them asks first
	for ( int i = 0; i < files.size() && undo.isClean(); i++ ) {
		QByteArray now;
		if ( ReadFile( content + '/' + files[i].name, now ) && now != files[i].saved ) {
			changes.append( { i, 0, files[i].saved, now } );
		}
	}
	if ( !changes.isEmpty() ) {
		if ( Replace( changes, true ) ) {
			for ( const levelChange_t &change : changes ) {
				files[ change.file ].saved = change.after;
				files[ change.file ].inProject = true;
			}
			undo.clear();
		} else {
			ShowHint( QString( "Another program has changed the level, and it can't be read: %1" ).arg( QString::fromUtf8( level->GetError() ) ) );
		}
	}
	// materials and entities may look different now
	level->Refresh();
	LayersChanged( layerDelay );
	if ( HasCreateTool() ) {
		// so may its shape
		create->Apply();
	}
	properties->Update( true );
	Changed();
}

/*
================
idLevelEditor::Save
================
*/
saveResult_t idLevelEditor::Save( const QString &projectContent, bool force, QString &error ) {
	for ( int pass = 0; pass < 2; pass++ ) {
		for ( int i = 0; i < files.size(); i++ ) {
			const QString		target = projectContent + '/' + files[i].name;
			const QByteArray	text = Text( i );
			QByteArray			now;

			if ( text == files[i].saved ) {
				continue;
			}
			// first look at all of them, so that it's all or nothing
			if ( pass == 0 ) {
				const bool exists = ReadFile( target, now );
				if ( !force && ( exists != files[i].inProject || ( exists && now != files[i].saved ) ) ) {
					return SAVE_CONFLICT;
				}
				continue;
			}
			// the old file stays until the new one is complete
			QDir().mkpath( QFileInfo( target ).path() );
			QSaveFile file( target );
			if ( !file.open( QIODevice::WriteOnly ) || file.write( text ) != text.size() || !file.commit() ) {
				error = QString( "%1: %2" ).arg( QDir::toNativeSeparators( target ), file.errorString() );
				return SAVE_FAILED;
			}
			files[i].saved = text;
			files[i].inProject = true;
		}
	}
	undo.setClean();
	return SAVE_OK;
}

/*
================
idLevelEditor::SaveCopy
================
*/
bool idLevelEditor::SaveCopy( const QString &folder, QString &error ) {
	for ( int i = 0; i < files.size(); i++ ) {
		const QString		target = folder + '/' + files[i].name;
		const QByteArray	text = Text( i );

		if ( text == files[i].saved ) {
			continue;
		}
		QDir().mkpath( QFileInfo( target ).path() );
		QFile file( target );
		if ( !file.open( QIODevice::WriteOnly ) || file.write( text ) != text.size() ) {
			error = QString( "%1: %2" ).arg( QDir::toNativeSeparators( target ), file.errorString() );
			return false;
		}
	}
	return true;
}

/*
================
idLevelEditor::PlayFrom
================
*/
QString idLevelEditor::PlayFrom() {
	if ( asset.kind != ASSET_MAP || !views[ LEVELVIEW_3D ] ) {
		return QString();
	}
	const levelView_t &view = views[ LEVELVIEW_3D ]->view;
	return QString( "%1,%2,%3,%4,%5" ).arg( view.origin[0] ).arg( view.origin[1] ).arg( view.origin[2] ).arg( view.pitch ).arg( view.yaw );
}

/*
================
idLevelEditor::Replace
================
*/
bool idLevelEditor::Replace( const QList<levelChange_t> &changes, bool forward ) {
	std::vector<levelEdit_t>	edits;
	QHash<int, int>				moved;			// how far the text is from where it was, for each file

	for ( const levelChange_t &change : changes ) {
		const QByteArray &	from = forward ? change.before : change.after;
		const QByteArray &	to = forward ? change.after : change.before;
		edits.push_back( { change.file, change.start + ( forward ? 0 : moved[ change.file ] ), (int)from.size(), to.constData(), (int)to.size() } );
		moved[ change.file ] += change.after.size() - change.before.size();
	}
	const bool replaced = level->ReplaceText( edits.data(), (int)edits.size() );
	ShowHint( replaced ? QString() : QString::fromUtf8( level->GetError() ) );
	FindFiles();
	SelectionChanged();
	return replaced;
}

/*
================
idLevelEditor::Push
================
*/
void idLevelEditor::Push( const QList<levelChange_t> &changes, const QString &action ) {
	bool lostShape = false;

	for ( const levelChange_t &change : changes ) {
		lostShape |= change.after.isEmpty() && change.before.trimmed().startsWith( "shape" );
	}
	undo.push( new idLevelCommand( *this, changes, action ) );
	if ( lostShape ) {
		ShowHint( "The mesh isn't made from its shape anymore. Undo brings the settings of the shape back" );
	}
}

/*
================
idLevelEditor::Change
================
*/
bool idLevelEditor::Change( const std::function<bool( idLevelEditVisitor &visitor )> &make, const QString &action, const QString &failHint ) {
	if ( level->IsOverriding() ) {
		RefuseOverride( "One copy can only have other properties and positions" );
		return false;
	}
	return MakeChange( make, action, failHint );
}

/*
================
idLevelEditor::MakeChange
================
*/
bool idLevelEditor::MakeChange( const std::function<bool( idLevelEditVisitor &visitor )> &make, const QString &action, const QString &failHint ) {
	idChangeList list( *level );

	if ( !make( list ) || list.changes.isEmpty() ) {
		FindFiles();
		ShowHint( failHint.isEmpty() ? QString::fromUtf8( level->GetError() ) : failHint );
		return false;
	}
	ShowHint( QString() );
	// a new file is still empty now, which is what undo goes back to
	FindFiles();
	Push( list.changes, action );
	// something new is selected as what it is
	UpdateModeButtons();
	return true;
}

/*
================
idLevelEditor::ReplaceBlock

Only the part that is different gets into the step
================
*/
bool idLevelEditor::ReplaceBlock( QByteArray text, const QString &action ) {
	levelBlock_t	block;
	int				start = 0, end = 0;

	if ( !level->GetSelectedBlock( block ) ) {
		return false;
	}
	const QByteArray old = Text( block.file ).mid( block.start, block.length );
	if ( old.contains( "\r\n" ) ) {
		text.replace( "\r\n", "\n" );
		text.replace( "\n", "\r\n" );
	}
	const int shorter = qMin( old.size(), text.size() );
	while ( start < shorter && old[ start ] == text[ start ] ) {
		start++;
	}
	while ( end < shorter - start && old[ old.size() - 1 - end ] == text[ text.size() - 1 - end ] ) {
		end++;
	}
	if ( old == text ) {
		return false;
	}
	const int steps = undo.index();
	ShowHint( QString() );
	Push( { { block.file, block.start + start, old.mid( start, old.size() - start - end ), text.mid( start, text.size() - start - end ) } }, action );
	return undo.index() != steps;
}

/*
================
idLevelEditor::ChangeShape
================
*/
bool idLevelEditor::ChangeShape( const QByteArray &shape ) {
	return Change( [this, &shape]( idLevelEditVisitor &visitor ) { return level->ChangeShape( shape, visitor ); }, "Change the shape" );
}

/*
================
idLevelEditor::Rename
================
*/
bool idLevelEditor::Rename( const QString &name ) {
	return Change( [this, &name]( idLevelEditVisitor &visitor ) { return level->Rename( name.toUtf8(), visitor ); }, "Rename" );
}

/*
================
idLevelEditor::ChangeCopy
================
*/
bool idLevelEditor::ChangeCopy( const QByteArray &values ) {
	return MakeChange( [this, &values]( idLevelEditVisitor &visitor ) { return level->ChangeCopy( values, visitor ); }, "Change one copy" );
}

/*
================
idLevelEditor::SetOverriding
================
*/
void idLevelEditor::SetOverriding( bool enable ) {
	if ( HasCreateTool() ) {
		SetCreating( false );
	}
	level->SetOverriding( enable );
	ShowHint( enable && !level->IsOverriding() ? "Double-click a prefab to enter it first" : QString() );
	UpdateModeButtons();
	SelectionChanged();
}

/*
================
idLevelEditor::ResetOverrides
================
*/
void idLevelEditor::ResetOverrides() {
	Change( [this]( idLevelEditVisitor &visitor ) { return level->ResetOverrides( NULL, visitor ); }, "Reset changes", "This copy has no changes" );
}

/*
================
idLevelEditor::SelectPaths
================
*/
bool idLevelEditor::SelectPaths( const QList<QByteArray> &paths ) {
	std::vector<const char *> list;

	if ( HasCreateTool() ) {
		SetCreating( false );
	}
	for ( const QByteArray &path : paths ) {
		list.push_back( path.constData() );
	}
	const bool selected = level->SelectPaths( list.data(), (int)list.size() );
	ShowHint( selected ? QString() : QString::fromUtf8( level->GetError() ) );
	UpdateModeButtons();
	SelectionChanged();
	return selected;
}

/*
================
idLevelEditor::OpenPath
================
*/
void idLevelEditor::OpenPath( const QByteArray &path ) {
	if ( HasCreateTool() ) {
		SetCreating( false );
	}
	ShowHint( level->OpenPath( path ) ? QString() : QString::fromUtf8( level->GetError() ) );
	UpdateModeButtons();
	SelectionChanged();
}

/*
================
idLevelEditor::EnterSelected
================
*/
void idLevelEditor::EnterSelected() {
	for ( const treeItem_t &item : tree->model->Items() ) {
		if ( item.flags & LEVELTREE_SELECTED ) {
			OpenPath( QByteArray( item.path ) );
			return;
		}
	}
}

/*
================
idLevelEditor::SetTreeState
================
*/
void idLevelEditor::SetTreeState( const QByteArray &path, int flag, bool enable ) {
	level->SetTreeState( path, flag, enable );
	ShowHint( QString() );
	SelectionChanged();
}

/*
================
idLevelEditor::HideSelection
================
*/
void idLevelEditor::HideSelection() {
	ShowHint( level->HideSelection() ? "Shift+H shows everything again" : "Select what should be hidden first" );
	SelectionChanged();
}

/*
================
idLevelEditor::ShowAll
================
*/
void idLevelEditor::ShowAll() {
	level->ShowAll();
	ShowHint( QString() );
	SelectionChanged();
}

/*
================
idLevelEditor::AskMakePrefab

Prefabs of a level are in a folder with its name
================
*/
void idLevelEditor::AskMakePrefab() {
	const QDir	root( content );
	const bool	isLevel = asset.file.endsWith( ".level", Qt::CaseInsensitive );
	const QString folder = root.absoluteFilePath( isLevel ? asset.file.section( '.', 0, -2 ) : asset.file.section( '/', 0, -2 ) );

	// it's removed again if nothing is saved in it
	root.mkpath( folder );
	const QString fileName = QFileDialog::getSaveFileName( this, "Make Prefab", folder + "/new_prefab.prefab", "Prefabs (*.prefab)" );
	root.rmdir( folder );
	if ( !fileName.isEmpty() ) {
		MakePrefab( root.relativeFilePath( fileName ) );
	}
}

/*
================
idLevelEditor::MakePrefab
================
*/
bool idLevelEditor::MakePrefab( const QString &fileName ) {
	if ( !Change( [this, &fileName]( idLevelEditVisitor &visitor ) { return level->MakePrefab( fileName.toUtf8(), SnapGrid(), visitor ); }, "Make prefab" ) ) {
		return false;
	}
	ShowHint( "The file of the prefab is written when you save the level" );
	return true;
}

/*
================
idLevelEditor::Collapse
================
*/
void idLevelEditor::Collapse() {
	if ( Change( [this]( idLevelEditVisitor &visitor ) { return level->Collapse( visitor ); }, "Replace prefab" ) ) {
		ShowHint( "Scripts that use names of what was in the prefab have to be changed" );
	}
}

/*
================
idLevelEditor::SetCreating
================
*/
void idLevelEditor::SetCreating( bool creating ) {
	if ( creating && level->IsOverriding() ) {
		createButton->setChecked( false );
		RefuseOverride( "Nothing can be added to only one copy" );
		return;
	}
	onPicked = NULL;
	if ( creating ) {
		SetClip( CLIP_NONE );
		SetPainting( false );
	}
	createButton->setChecked( creating );
	if ( creating ) {
		panels->setCurrentWidget( create );
		create->Apply();
	} else {
		level->SetCreate( NULL );
		UpdatePanel();
		ShowHint( QString() );
		SelectionChanged();
	}
}

/*
================
idLevelEditor::HasCreateTool

Also if nothing is chosen in it yet
================
*/
bool idLevelEditor::HasCreateTool() const {
	return createButton->isChecked();
}

/*
================
idLevelEditor::ClickCreate
================
*/
void idLevelEditor::ClickCreate( const levelView_t &view, float x, float y ) {
	if ( !level->IsCreating() ) {
		ShowHint( "Choose an entity first" );
		return;
	}
	if ( level->NeedsBox() ) {
		ShowHint( "Drag to make a box" );
		return;
	}
	const QByteArray	name = create->entityBox->Name().toUtf8();
	const levelCreate_t	entity = { CREATE_ENTITY, name, "", "" };
	if ( Change( [&]( idLevelEditVisitor &visitor ) { return level->Place( entity, view, x, y, SnapGrid(), visitor ); }, "Create " + create->entityBox->Name() ) ) {
		SetCreating( false );
	}
}

/*
================
idLevelEditor::FinishCreate
================
*/
void idLevelEditor::FinishCreate() {
	if ( Change( [this]( idLevelEditVisitor &visitor ) { return level->FinishCreate( visitor ); }, "Create" ) ) {
		SetCreating( false );
	}
}

/*
================
idLevelEditor::FailHint
================
*/
QString idLevelEditor::FailHint( const QString &action ) const {
	levelInside_t inside;

	return level->GetInside( inside ) ? QString( "It's in a prefab, which has to be entered before it can be %1. Double-click it in the tree" ).arg( action )
			: QString( "Only whole meshes (4) and objects (5) can be %1" ).arg( action );
}

/*
================
idLevelEditor::Delete
================
*/
void idLevelEditor::Delete() {
	Change( [this]( idLevelEditVisitor &visitor ) { return level->Delete( visitor ); }, "Delete", level->GetSelectMode() < SELECT_MESHES ? QString() : FailHint( "deleted" ) );
}

/*
================
idLevelEditor::Duplicate
================
*/
void idLevelEditor::Duplicate() {
	Change( [this]( idLevelEditVisitor &visitor ) { return level->Duplicate( visitor ); }, "Duplicate", FailHint( "duplicated" ) );
}

/*
================
idLevelEditor::Copy
================
*/
bool idLevelEditor::Copy() {
	const QString text = QString::fromUtf8( level->Copy() );

	if ( text.isEmpty() ) {
		ShowHint( "Only objects (5) can be copied" );
		return false;
	}
	QGuiApplication::clipboard()->setText( text );
	ShowHint( QString() );
	return true;
}

/*
================
idLevelEditor::Paste
================
*/
void idLevelEditor::Paste() {
	const QByteArray text = QGuiApplication::clipboard()->text().toUtf8();

	Change( [this, &text]( idLevelEditVisitor &visitor ) { return level->Paste( text, visitor ); }, "Paste" );
}

/*
================
idLevelEditor::Flip
================
*/
void idLevelEditor::Flip() {
	if ( level->IsCreating() ) {
		create->ToggleInside();
	} else {
		Change( [this]( idLevelEditVisitor &visitor ) { return level->Flip( visitor ); }, "Flip faces", "Select meshes to turn their faces around" );
	}
}

/*
================
idLevelEditor::Mirror
================
*/
void idLevelEditor::Mirror( int axis ) {
	if ( !level->IsCreating() ) {
		Change( [this, axis]( idLevelEditVisitor &visitor ) { return level->Mirror( axis, visitor ); }, "Mirror" );
	}
}

/*
================
idLevelEditor::NextClip
================
*/
void idLevelEditor::NextClip() {
	const levelClip_t clip = level->GetClip();

	SetClip( clip == CLIP_NONE || clip == CLIP_RIGHT || level->GetSelectMode() == SELECT_FACES ? CLIP_BOTH : (levelClip_t)( clip + 1 ) );
}

/*
================
idLevelEditor::SetClip
================
*/
void idLevelEditor::SetClip( levelClip_t clip ) {
	if ( clip != CLIP_NONE && level->IsOverriding() ) {
		clipButton->setChecked( false );
		RefuseOverride( "Meshes and volumes can't be different in one copy" );
		return;
	}
	if ( clip == CLIP_NONE && level->GetClip() == CLIP_NONE ) {
		clipButton->setChecked( false );
		return;
	}
	if ( clip != CLIP_NONE && HasCreateTool() ) {
		SetCreating( false );
	}
	if ( clip != CLIP_NONE ) {
		SetPainting( false );
	}
	onPicked = NULL;
	level->SetClip( clip );
	clipButton->setChecked( clip != CLIP_NONE );
	SelectionChanged();

	bool hasFlatView = false;
	for ( int i = LEVELVIEW_TOP; i < NUM_LEVELVIEWS; i++ ) {
		hasFlatView |= viewButtons[i]->isChecked();
	}
	if ( clip == CLIP_NONE ) {
		ShowHint( QString() );
	} else if ( !hasFlatView ) {
		ShowHint( "Show a 2D view to drag the line for the cut in" );
	} else if ( level->GetSelectMode() == SELECT_FACES ) {
		ShowHint( "Drag a line in a 2D view, and press Enter to cut the selected faces" );
	} else {
		ShowHint( QString( "Drag a line in a 2D view. Enter %1, and C changes that" ).arg( clip == CLIP_BOTH ? "divides the selection" : "keeps the side with the arrow" ) );
	}
}

/*
================
idLevelEditor::FinishClip

The tool stays on for the next line
================
*/
void idLevelEditor::FinishClip() {
	if ( Change( [this]( idLevelEditVisitor &visitor ) { return level->Clip( visitor ); }, "Clip" ) ) {
		SelectionChanged();
	}
}

/*
================
idLevelEditor::SetTransform
================
*/
void idLevelEditor::SetTransform( levelTransform_t transform ) {
	level->SetTransform( transform );
	transformButton->setText( transformNames[ transform ][0] );
	transformActions[ transform ]->setChecked( true );
	SelectionChanged();
	if ( transform == TRANSFORM_SCALE && level->GetSelectMode() >= SELECT_MESHES ) {
		ShowHint( "Only corners, edges and faces are scaled. Whole meshes have handles at their sides" );
	}
}

/*
================
idLevelEditor::UseMeshTool
================
*/
void idLevelEditor::UseMeshTool( levelMeshTool_t tool ) {
	static const char *names[NUM_MESHTOOLS] = { "Bevel", "Bridge", "Fill", "Connect", "Merge", "Dissolve", "Smooth" };

	if ( !level->IsCreating() ) {
		Change( [this, tool]( idLevelEditVisitor &visitor ) { return level->UseMeshTool( tool, meshTools->Settings(), visitor ); }, names[ tool ] );
	}
}

/*
================
idLevelEditor::RebuildShapes
================
*/
void idLevelEditor::RebuildShapes() {
	Change( [this]( idLevelEditVisitor &visitor ) { return level->RebuildShapes( visitor ); }, "Rebuild shapes" );
}

/*
================
idLevelEditor::SetPainting
================
*/
void idLevelEditor::SetPainting( bool paint ) {
	if ( paint && level->IsOverriding() ) {
		paintButton->setChecked( false );
		RefuseOverride( "Meshes can't be different in one copy" );
		return;
	}
	if ( paint == level->IsPainting() ) {
		paintButton->setChecked( paint );
		return;
	}
	if ( paint ) {
		if ( HasCreateTool() ) {
			SetCreating( false );
		}
		SetClip( CLIP_NONE );
		onPicked = NULL;
	}
	level->SetPainting( paint );
	paintButton->setChecked( paint );
	UpdatePanel();
	SelectionChanged();
	ShowHint( paint ? QString( "Click a face to paint it. Shift: the whole mesh, Alt: go on from the last face, %1: pick a material" ).arg(
								QKeySequence( Qt::CTRL ).toString( QKeySequence::NativeText ).remove( '+' ) ) : QString() );
}

/*
================
idLevelEditor::ClickPaint
================
*/
void idLevelEditor::ClickPaint( const levelView_t &view, float x, float y, Qt::KeyboardModifiers modifiers ) {
	if ( modifiers & Qt::ControlModifier ) {
		const QString material = QString::fromUtf8( level->PickMaterial( view, x, y ) );
		if ( material.isEmpty() ) {
			ShowHint( QString::fromUtf8( level->GetError() ) );
		} else {
			textures->SetMaterial( material );
			ShowHint( "Picked " + material );
		}
		return;
	}
	const levelPaint_t	paint = modifiers & Qt::ShiftModifier ? PAINT_MESH : modifiers & Qt::AltModifier ? PAINT_CONTINUE : PAINT_FACE;
	const QByteArray	material = textures->Material().toUtf8();
	Change( [&]( idLevelEditVisitor &visitor ) { return level->Paint( view, x, y, paint, material, visitor ); }, "Paint" );
}

/*
================
idLevelEditor::ApplyMaterial
================
*/
void idLevelEditor::ApplyMaterial() {
	const QByteArray material = textures->Material().toUtf8();

	if ( !level->IsCreating() ) {
		Change( [&]( idLevelEditVisitor &visitor ) { return level->SetMaterial( material, visitor ); }, "Apply material" );
	}
}

/*
================
idLevelEditor::SetTextureValue
================
*/
void idLevelEditor::SetTextureValue( int which, double value ) {
	static const char *names[NUM_TEXTUREVALUES] = { "Texture width", "Texture height", "Rotate texture", "Move texture", "Move texture" };

	if ( !Change( [this, which, value]( idLevelEditVisitor &visitor ) { return level->SetTextureValue( which, value, visitor ); }, names[ which ] ) ) {
		textures->Update();
	}
}

/*
================
idLevelEditor::UseTextureTool
================
*/
void idLevelEditor::UseTextureTool( levelTextureTool_t tool ) {
	static const char *names[NUM_TEXTURETOOLS] = { "Align texture to world", "Align texture to face", "Fit texture", "Continue texture" };

	Change( [this, tool]( idLevelEditVisitor &visitor ) { return level->UseTextureTool( tool, visitor ); }, names[ tool ] );
}

/*
================
idLevelEditor::PickEntity
================
*/
void idLevelEditor::PickEntity( const std::function<void( const QString &name )> &picked ) {
	onPicked = picked;
	ShowHint( "Click on an entity. Escape cancels" );
	UpdateViews();
}

/*
================
idLevelEditor::ClickEntity
================
*/
void idLevelEditor::ClickEntity( const levelView_t &view, float x, float y ) {
	const QString name = QString::fromUtf8( level->GetEntityName( view, x, y ) );

	if ( name.isEmpty() ) {
		ShowHint( "There is no entity with a name here. Click on another one, or press Escape" );
		return;
	}
	const auto picked = onPicked;
	onPicked = NULL;
	ShowHint( QString() );
	picked( name );
}

/*
================
idLevelEditor::CanDrop

The key of an asset has its type, file and name
================
*/
bool idLevelEditor::CanDrop( const QMimeData *data ) {
	const QStringList	parts = QString::fromUtf8( data->data( idAssetModel::MIME_TYPE ) ).split( '\n' );

	return parts.size() == 3 && ( parts[0].compare( "entityDef", Qt::CaseInsensitive ) == 0 || parts[0].compare( "material", Qt::CaseInsensitive ) == 0 || parts[0] == "Model file" || parts[1].endsWith( ".prefab", Qt::CaseInsensitive ) );
}

/*
================
idLevelEditor::Drop
================
*/
void idLevelEditor::Drop( const QMimeData *data, const levelView_t &view, float x, float y ) {
	const QStringList parts = QString::fromUtf8( data->data( idAssetModel::MIME_TYPE ) ).split( '\n' );

	if ( !CanDrop( data ) ) {
		return;
	}
	if ( HasCreateTool() ) {
		SetCreating( false );
	}
	if ( parts[0].compare( "material", Qt::CaseInsensitive ) == 0 ) {
		const QByteArray	material = parts[2].toUtf8();
		const levelPaint_t	paint = level->GetSelectMode() >= SELECT_MESHES ? PAINT_MESH : PAINT_FACE;
		if ( Change( [&]( idLevelEditVisitor &visitor ) { return level->Paint( view, x, y, paint, material, visitor ); }, "Paint" ) ) {
			textures->SetMaterial( parts[2] );
		}
		return;
	}
	const bool			isEntity = parts[0].compare( "entityDef", Qt::CaseInsensitive ) == 0;
	const bool			isPrefab = !isEntity && parts[1].endsWith( ".prefab", Qt::CaseInsensitive );
	const QByteArray	name = ( isEntity ? parts[2] : parts[1] ).toUtf8();
	const levelCreate_t	placed = { isEntity ? CREATE_ENTITY : isPrefab ? CREATE_PREFAB : CREATE_MODEL, name, "shape BoxShape { }", "" };
	Change( [&]( idLevelEditVisitor &visitor ) { return level->Place( placed, view, x, y, SnapGrid(), visitor ); }, "Place " + parts[2] );
}

/*
================
idLevelEditor::Changed
================
*/
void idLevelEditor::Changed() {
	saveButton->setEnabled( IsModified() );
	undoButton->setEnabled( undo.canUndo() );
	redoButton->setEnabled( undo.canRedo() );
	SelectionChanged();
	check->LevelChanged();
	LayersChanged( layerDelay );
	if ( onChanged ) {
		onChanged();
	}
}

/*
================
idLevelEditor::UpdateViews
================
*/
void idLevelEditor::UpdateViews() {
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		if ( views[i] && viewButtons[i]->isChecked() ) {
			views[i]->UpdateView();
		}
	}
}

/*
================
idLevelEditor::ShowHint
================
*/
void idLevelEditor::ShowHint( const QString &text ) {
	hint->setText( text );
	if ( isRefused ) {
		UpdatePath();
	}
}

/*
================
idLevelEditor::RefuseOverride
================
*/
void idLevelEditor::RefuseOverride( const QString &text ) {
	ShowHint( text + ". Press O to edit all copies" );
	for ( idLevelPane *pane : panes ) {
		pane->SetOutline( "Not possible in one copy, press O to edit all", idLevelView::OutlineColor( true ) );
	}
	isRefused = true;
}

/*
================
idLevelEditor::SelectionChanged
================
*/
void idLevelEditor::SelectionChanged() {
	levelSelection_t	info;
	QString				text;

	if ( !level ) {
		return;
	}
	level->GetSelection( info );
	const int	mode = level->GetSelectMode();
	const auto	number = []( float value ) { return QString::number( qRound64( value * 1000.0 ) / 1000.0 ); };
	float		mins[3], maxs[3];
	if ( level->IsCreating() ) {
		text = "New";
		if ( level->GetCreateBox( mins, maxs ) ) {
			text += QString::fromUtf8( " box, %1 \xC3\x97 %2 \xC3\x97 %3" ).arg( number( maxs[0] - mins[0] ), number( maxs[1] - mins[1] ), number( maxs[2] - mins[2] ) );
		}
		create->BoxChanged();
	} else if ( info.num == 0 ) {
		text = "Nothing selected";
	} else {
		const QString name = QString::fromUtf8( info.name );
		text = info.num > 1 ? QString( "%1 %2" ).arg( info.num ).arg( QString( modeNames[ mode ][0] ).toLower() ) : !name.isEmpty() && mode >= SELECT_MESHES ? name
						: QString( "1 %1" ).arg( modeNames[ mode ][1] ) + ( name.isEmpty() ? "" : " (" + name + ")" );
		QStringList size, position;
		for ( int i = 0; i < 3; i++ ) {
			size.append( number( info.maxs[i] - info.mins[i] ) );
			position.append( number( ( info.maxs[i] + info.mins[i] ) * 0.5f ) );
		}
		if ( info.num > 1 || mode != SELECT_CORNERS ) {
			text += QString( ", %1 at %2" ).arg( size.join( QString::fromUtf8( " \xC3\x97 " ) ), position.join( ' ' ) );
		} else {
			text += QString( " at %1" ).arg( position.join( ' ' ) );
		}
	}
	const QString change = QString::fromUtf8( level->GetMoveText() );
	if ( !change.isEmpty() ) {
		text += ", " + change;
	}
	status->setText( text );
	tree->Update();
	properties->Update();
	textures->Update();
	UpdatePath();
	UpdateViews();
}

/*
================
idLevelEditor::UpdatePath
================
*/
void idLevelEditor::UpdatePath() {
	isRefused = false;
	const bool	isOverriding = level->IsOverriding();
	const bool	isOpen = level->NumOpenPrefabs() > 1;
	QStringList	names = { Name() };
	QString		outline;

	for ( int i = 1; i < level->NumOpenPrefabs(); i++ ) {
		const QString name = QString::fromUtf8( level->GetOpenPrefab( i ) );
		names.append( name.isEmpty() ? QString( "prefab" ) : name );
	}
	if ( isOpen ) {
		const int		num = level->NumCopies();
		const QString	file = QString::fromUtf8( level->GetFileName( level->GetOpenFile() ) ).section( '/', -1 ).section( '.', 0, 0 );
		outline = isOverriding ? QString( "Overriding this copy of %1" ).arg( file ) + ( file == names.last() ? QString() : " (" + names.last() + ")" )
				: QString( "Editing %1, %2 %3" ).arg( file ).arg( num ).arg( num == 1 ? "copy" : "copies" );
	}
	for ( idLevelPane *pane : panes ) {
		pane->SetOutline( outline, idLevelView::OutlineColor( isOverriding ) );
	}
	editButton->setVisible( isOpen );
	overrideButton->setVisible( isOpen );
	( isOverriding ? overrideButton : editButton )->setChecked( true );
	if ( names.join( '\n' ) == pathText ) {
		return;
	}
	pathText = names.join( '\n' );
	for ( QToolButton *old : path ) {
		// it can be the one that was clicked
		old->hide();
		old->deleteLater();
	}
	path.clear();
	for ( int i = 0; i < names.size(); i++ ) {
		QToolButton *b = new QToolButton;
		b->setText( ( i > 0 ? QString::fromUtf8( "\xE2\x80\xBA " ) : QString() ) + QString( names[i] ).replace( '&', "&&" ) );
		b->setAutoRaise( true );
		b->setFocusPolicy( Qt::NoFocus );
		b->setEnabled( i + 1 < names.size() );
		b->setToolTip( "Go back to this one" );
		connect( b, &QToolButton::clicked, this, [this, i]() {
			SetCreating( false );
			level->LeavePrefabs( i );
			SelectionChanged();
		} );
		pathLayout->insertWidget( i, b );
		path.append( b );
	}
}

/*
================
idLevelEditor::Select
================
*/
void idLevelEditor::Select( const levelView_t &view, float x, float y, selectChange_t change, bool next ) {
	const bool selected = level->Select( view, x, y, change, next );

	ShowHint( selected ? QString() : QString( "This is in a prefab. Double-click to edit it" ) );
	SelectionChanged();
}

/*
================
idLevelEditor::DoubleClick
================
*/
void idLevelEditor::DoubleClick( const levelView_t &view, float x, float y ) {
	levelSelection_t info;

	level->GetSelection( info );
	if ( level->GetSelectMode() == SELECT_EDGES && info.num > 0 ) {
		level->SelectLoop();
	} else if ( level->EnterPrefab( view, x, y ) ) {
		ShowHint( "Escape goes back, O edits all copies" );
	}
	SelectionChanged();
}

/*
================
idLevelEditor::SetMode
================
*/
void idLevelEditor::SetMode( selectMode_t mode ) {
	if ( HasCreateTool() ) {
		SetCreating( false );
	}
	if ( mode != SELECT_OBJECTS && level->IsOverriding() ) {
		UpdateModeButtons();
		RefuseOverride( "Only whole objects can be different in one copy" );
		return;
	}
	level->SetSelectMode( mode );
	UpdateModeButtons();
	SelectionChanged();
}

/*
================
idLevelEditor::UpdateModeButtons
================
*/
void idLevelEditor::UpdateModeButtons() {
	for ( int i = 0; i < NUM_SELECTMODES; i++ ) {
		modeButtons[i]->setChecked( i == level->GetSelectMode() );
	}
	if ( level->IsOverriding() && level->GetClip() != CLIP_NONE ) {
		SetClip( CLIP_NONE );
	}
	if ( level->IsOverriding() ) {
		SetPainting( false );
	}
	UpdatePanel();
}

/*
================
idLevelEditor::UpdatePanel

Single corners, edges and faces have tools instead of properties, and so does painting
================
*/
void idLevelEditor::UpdatePanel() {
	const selectMode_t mode = level->GetSelectMode();

	if ( !HasCreateTool() ) {
		panels->setCurrentWidget( mode < SELECT_MESHES || level->IsPainting() ? static_cast<QWidget *>( toolPage ) : properties );
		textures->setVisible( mode == SELECT_FACES || level->IsPainting() );
		meshTools->setVisible( mode < SELECT_MESHES );
		meshTools->SetMode( mode );
	}
}

/*
================
idLevelEditor::Escape
================
*/
void idLevelEditor::Escape() {
	levelSelection_t	info;
	float				mins[3], maxs[3];

	if ( onPicked ) {
		onPicked = NULL;
		ShowHint( QString() );
		return;
	}
	if ( level->IsPainting() ) {
		SetPainting( false );
		return;
	}
	if ( level->GetClip() != CLIP_NONE ) {
		if ( level->HasClipLine() ) {
			level->ClearClipLine();
			SelectionChanged();
		} else {
			SetClip( CLIP_NONE );
		}
		return;
	}
	if ( HasCreateTool() ) {
		// first only the box
		if ( level->GetCreateBox( mins, maxs ) ) {
			level->SetCreateBox( NULL, NULL );
			SelectionChanged();
		} else {
			SetCreating( false );
		}
		return;
	}
	level->GetSelection( info );
	if ( info.num > 0 ) {
		level->SelectNone();
	} else if ( level->NumOpenPrefabs() > 1 ) {
		level->LeavePrefabs( level->NumOpenPrefabs() - 2 );
	}
	ShowHint( QString() );
	SelectionChanged();
}

/*
================
idLevelEditor::EndMove
================
*/
void idLevelEditor::EndMove( const QString &action ) {
	idChangeList list( *level );

	if ( level->EndMove( list ) ) {
		Push( list.changes, action );
		UpdateModeButtons();
	}
	SelectionChanged();
	if ( action == "Extrude" && list.changes.isEmpty() && *level->GetError() ) {
		ShowHint( level->GetError() );
	}
}

/*
================
idLevelEditor::Move
================
*/
void idLevelEditor::Move( const float distance[3] ) {
	idChangeList	list( *level );
	levelInside_t	inside;

	if ( level->GetInside( inside ) ) {
		ShowHint( FailHint( "moved" ) );
	} else if ( !level->CanOverride() ) {
		RefuseOverride( "Only entities and models with a name can be moved in one copy" );
	} else if ( level->Move( distance, list ) ) {
		Push( list.changes, "Move" );
	}
}

/*
================
idLevelEditor::Frame
================
*/
void idLevelEditor::Frame() {
	float mins[3], maxs[3];

	level->GetBounds( mins, maxs );
	for ( idLevelView *view : views ) {
		if ( view ) {
			view->Frame( mins, maxs );
		}
	}
}

/*
================
idLevelEditor::ShowProblem
================
*/
void idLevelEditor::ShowProblem( int index ) {
	if ( HasCreateTool() ) {
		SetCreating( false );
	}
	SetPainting( false );
	SetClip( CLIP_NONE );
	const bool selected = level->SelectProblem( index );
	const QString hintText = selected ? QString() : QString::fromUtf8( level->GetError() );
	UpdateModeButtons();
	SelectionChanged();
	if ( selected ) {
		Frame();
	}
	ShowHint( hintText );
}

/*
================
idLevelEditor::ChangeGrid
================
*/
void idLevelEditor::ChangeGrid( int direction ) {
	gridBox->setCurrentIndex( qBound( 0, gridBox->currentIndex() + direction, gridBox->count() - 1 ) );
	SaveSettings();
}

/*
================
idLevelEditor::Grid
================
*/
float idLevelEditor::Grid() const {
	return gridBox->currentData().toFloat();
}

/*
================
idLevelEditor::SnapGrid
================
*/
float idLevelEditor::SnapGrid() const {
	return snapButton->isChecked() ? Grid() : 0.0f;
}

/*
================
idLevelEditor::ShowsGrid
================
*/
bool idLevelEditor::ShowsGrid() const {
	return gridButton->isChecked();
}

/*
================
idLevelEditor::StartFlying
================
*/
void idLevelEditor::StartFlying() {
	if ( !flyTimer->isActive() ) {
		flyTime = clock.elapsed();
		flyTimer->start();
	}
}
