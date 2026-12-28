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
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <vector>

#include "tools/editor/LevelEditor.h"
#include "tools/style/EditorStyle.h"

static const char *	modeNames[NUM_SELECTMODES][2] = {
	{ "Corners",	"corner" },
	{ "Edges",		"edge" },
	{ "Faces",		"face" },
	{ "Meshes",		"mesh" },
	{ "Objects",	"object" }
};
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
idLevelEditor::idLevelEditor( const asset_t &levelAsset, const QString &projectContent ) : level( NULL ), window( NULL ), views(), modeButtons(), viewButtons(),
		asset( levelAsset ), content( projectContent ), flyTime( 0 ), panes() {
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
	copies = new QLabel;
	pathLayout->addWidget( copies );
	pathLayout->addStretch( 1 );
	layout->addLayout( pathLayout );
	layout->addWidget( splitter, 1 );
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
	return levelEngine->StartGraphics( idRenderWindow::Graphics( false ) );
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
	bool				anyView = false;

	if ( StartGraphics() ) {
		window = new idLevelWindow( *this );
		views[ LEVELVIEW_3D ] = window;
		panes[ LEVELVIEW_3D ] = window->Widget();
	} else {
		QLabel *label = new QLabel( QString( "The 3D view needs a graphics card with Vulkan.\n\n%1" ).arg( QString::fromUtf8( levelEngine->GetGraphicsError() ).trimmed() ) );
		label->setTextFormat( Qt::PlainText );
		label->setWordWrap( true );
		label->setAlignment( Qt::AlignCenter );
		label->setMinimumSize( 120, 90 );
		panes[ LEVELVIEW_3D ] = label;
	}
	for ( int i = LEVELVIEW_TOP; i < NUM_LEVELVIEWS; i++ ) {
		views[i] = new idLevelFlatView( *this, (levelViewType_t)i );
		panes[i] = views[i]->Widget();
	}
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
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
	for ( int i = 0; i < 2; i++ ) {
		rows[i]->setVisible( viewButtons[ i * 2 ]->isChecked() || viewButtons[ i * 2 + 1 ]->isChecked() );
		rows[i]->setSizes( { 1000, 1000 } );
	}
	static_cast<QSplitter *>( rows[0]->parentWidget() )->setSizes( { 1000, 1000 } );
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
idLevelEditor::SaveSettings
================
*/
void idLevelEditor::SaveSettings() const {
	QSettings	settings;
	QStringList	shown;

	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		if ( viewButtons[i]->isChecked() ) {
			shown.append( viewNames[i] );
		}
	}
	settings.setValue( "levelEditor/views", shown.join( ',' ) );
	settings.setValue( "levelEditor/snap", snapButton->isChecked() );
	settings.setValue( "levelEditor/grid", gridBox->currentText() );
	settings.setValue( "levelEditor/showGrid", gridButton->isChecked() );
	settings.setValue( "levelEditor/lighting", lightButton->isChecked() );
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
	if ( !replaced ) {
		ShowHint( QString::fromUtf8( level->GetError() ) );
	}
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
	undo.push( new idLevelCommand( *this, changes, action ) );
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
	const int mode = level->GetSelectMode();
	if ( info.num == 0 ) {
		text = "Nothing selected";
	} else {
		const QString name = QString::fromUtf8( info.name );
		text = info.num > 1 ? QString( "%1 %2" ).arg( info.num ).arg( QString( modeNames[ mode ][0] ).toLower() ) : !name.isEmpty() && mode >= SELECT_MESHES ? name
						: QString( "1 %1" ).arg( modeNames[ mode ][1] ) + ( name.isEmpty() ? "" : " (" + name + ")" );
		const auto number = []( float value ) { return QString::number( qRound64( value * 1000.0 ) / 1000.0 ); };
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
	status->setText( text );
	UpdatePath();
	UpdateViews();
}

/*
================
idLevelEditor::UpdatePath
================
*/
void idLevelEditor::UpdatePath() {
	QStringList	names = { Name() };

	for ( int i = 1; i < level->NumOpenPrefabs(); i++ ) {
		const QString name = QString::fromUtf8( level->GetOpenPrefab( i ) );
		names.append( name.isEmpty() ? QString( "prefab" ) : name );
	}
	const int num = level->NumCopies();
	copies->setText( num > 1 ? QString( "Changes here apply to all %1 copies" ).arg( num ) : QString() );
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
			level->LeavePrefabs( i );
			ShowHint( QString() );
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
		ShowHint( "Escape goes back" );
	}
	SelectionChanged();
}

/*
================
idLevelEditor::SetMode
================
*/
void idLevelEditor::SetMode( selectMode_t mode ) {
	level->SetSelectMode( mode );
	for ( int i = 0; i < NUM_SELECTMODES; i++ ) {
		modeButtons[i]->setChecked( i == mode );
	}
	SelectionChanged();
}

/*
================
idLevelEditor::Escape
================
*/
void idLevelEditor::Escape() {
	levelSelection_t info;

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
void idLevelEditor::EndMove() {
	idChangeList list( *level );

	if ( level->EndMove( list ) ) {
		Push( list.changes, "Move" );
	}
	SelectionChanged();
}

/*
================
idLevelEditor::Move
================
*/
void idLevelEditor::Move( const float distance[3] ) {
	idChangeList list( *level );

	if ( level->Move( distance, list ) ) {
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
