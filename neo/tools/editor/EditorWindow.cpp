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
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QCloseEvent>
#include <QtGui/QDesktopServices>
#include <QtGui/QShortcut>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QToolBar>

#include "tools/editor/AssetWindow.h"
#include "tools/editor/EditorEngine.h"
#include "tools/editor/EditorWindow.h"
#include "tools/editor/LevelEditor.h"
#include "tools/style/EditorStyle.h"
#include "tools/style/StyleGallery.h"

/*
================
idEditorWindow::idEditorWindow
================
*/
idEditorWindow::idEditorWindow( const QString &file, const QString &projectContent, const QString &engineContent, idConsoleLog &log ) : references( assets, projectContent, file ), projectFile( file ), refreshTimer( NULL ), failed( false ) {
	const QString name = QString::fromUtf8( editorEngine->GetProjectName() );

	setWindowTitle( name + " - meowTech4 Editor" );
	resize( 1360, 820 );
	setDockOptions( AnimatedDocks | AllowNestedDocks | AllowTabbedDocks );
	setCorner( Qt::BottomRightCorner, Qt::RightDockWidgetArea );

	assets.SetPaths( projectContent, engineContent );
	assets.Refresh();

	browser = new idAssetBrowser( assets, name );
	mainTabs = new QTabWidget;
	mainTabs->setDocumentMode( true );
	mainTabs->setTabPosition( QTabWidget::South );
	mainTabs->setTabsClosable( true );
	mainTabs->setUsesScrollButtons( true );
	// it looks like there are no tabs while there is only the browser
	mainTabs->setTabBarAutoHide( true );
	mainTabs->addTab( browser, "Asset Browser" );
	for ( const QTabBar::ButtonPosition side : { QTabBar::LeftSide, QTabBar::RightSide } ) {
		if ( QWidget *button = mainTabs->tabBar()->tabButton( 0, side ) ) {
			mainTabs->tabBar()->setTabButton( 0, side, NULL );
			button->deleteLater();
		}
	}
	setCentralWidget( mainTabs );
	browser->setFocus();

	preview = new idAssetPreview;
	QDockWidget *previewDock = new QDockWidget( "Preview", this );
	previewDock->setObjectName( "previewDock" );
	previewDock->setWidget( preview );
	addDockWidget( Qt::RightDockWidgetArea, previewDock );

	idDeclForm::LoadOptions();
	decls = new idDeclPanel( assets, this );
	decls->SetProjectContent( projectContent );
	decls->SetMainTabs( mainTabs );
	declDock = new QDockWidget( "Decl Editor", this );
	declDock->setObjectName( "declDock" );
	declDock->setWidget( decls );
	addDockWidget( Qt::RightDockWidgetArea, declDock );
	tabifyDockWidget( previewDock, declDock );
	previewDock->raise();

	console = new idConsolePanel( log );
	QDockWidget *consoleDock = new QDockWidget( "Console", this );
	consoleDock->setObjectName( "consoleDock" );
	consoleDock->setWidget( console );
	addDockWidget( Qt::BottomDockWidgetArea, consoleDock );
	resizeDocks( { previewDock }, { 480 }, Qt::Horizontal );
	resizeDocks( { consoleDock }, { 210 }, Qt::Vertical );

	CreateMenus( previewDock, consoleDock );
	statusBar()->showMessage( QDir::toNativeSeparators( projectFile ) );
	defaultLayout = saveState();

	browser->onSelect = [this]() { preview->Show( browser->Selected() ); };
	browser->onOpen = [this]( const asset_t &asset ) { OpenAsset( asset ); };
	browser->onMenu = [this]( const asset_t &asset, QMenu &menu ) {
		if ( asset.kind == ASSET_MAP ) {
			menu.addAction( idEditorStyle::Icon( ICON_PLAY ), "Play This Map", this, [this, asset]() { Play( MapName( asset ) ); } )->setEnabled( playAction->isEnabled() );
		}
		if ( idLevelEditor::CanOpen( asset ) ) {
			menu.addAction( "Open as Text", this, [this, asset]() { OpenWithSystem( asset ); } );
		}
		if ( asset.kind == ASSET_DECL ) {
			if ( idDeclPanel::HasOwnEditor( asset ) ) {
				menu.addAction( "Open in Decl Editor", this, [this, asset]() {
					decls->Open( asset, true );
					ShowDecls();
				} );
			}
			menu.addAction( "Duplicate...", this, [this, asset]() {
				decls->CreateWithDialog( QString(), &asset );
				ShowDecls();
			} );
		}
		menu.addSeparator();
		menu.addAction( idEditorStyle::Icon( ICON_SEARCH ), "What Uses This...", this, [this, asset]() { ShowUses( asset ); } );
		menu.addAction( "Rename...", this, [this, asset]() { RenameAsset( asset ); } )->setEnabled( idAssetReferences::CanChange( asset ) );
		menu.addAction( "Delete...", this, [this, asset]() { DeleteAsset( asset ); } )->setEnabled( idAssetReferences::CanChange( asset ) );
	};
	browser->onFolderMenu = [this]( QMenu &menu ) {
		menu.addAction( idEditorStyle::Icon( ICON_NEW ), "New Decl...", this, [this]() {
			decls->CreateWithDialog( browser->ProjectFolder(), NULL );
			ShowDecls();
		} );
	};
	runDialog = []( idAssetDialog &dialog ) { return dialog.exec(); };
	runPicker = []( idAssetPickDialog &dialog ) { return dialog.exec(); };
	decls->onChanged = [this]() { UpdateActions(); };
	decls->onSaved = [this]() { Refresh(); };
	decls->onActivate = [this]() { refreshTimer->start(); };
	decls->onShowInBrowser = [this]( const asset_t &asset ) {
		ShowInBrowser( asset.Key() );
		raise();
		activateWindow();
	};
	decls->onPlay = [this]( const asset_t &asset ) {
		// a prefab can't be played alone, so that's the map that the project starts with
		if ( playAction->isEnabled() ) {
			Play( asset.kind == ASSET_MAP ? MapName( asset ) : QString() );
		}
	};
	decls->onPlayFrom = [this]( const asset_t &asset, const QString &from ) {
		if ( playAction->isEnabled() ) {
			Play( MapName( asset ), from );
		}
	};
	UpdateActions();
	runner.onFinished = [this]( const QString &, const QString &error ) {
		playAction->setEnabled( true );
		if ( !error.isEmpty() ) {
			QMessageBox::warning( this, "Play", error );
		}
	};

	// after the event that activated the window, and once if there are several
	refreshTimer = new QTimer( this );
	refreshTimer->setSingleShot( true );
	refreshTimer->setInterval( 50 );
	connect( refreshTimer, &QTimer::timeout, this, [this]() { Refresh(); } );

	const QSettings settings;
	decls->SetLocked( settings.value( "declEditor/locked", true ).toBool() );
	restoreGeometry( settings.value( "window/geometry" ).toByteArray() );
	restoreState( settings.value( "window/state" ).toByteArray() );
	browser->LoadSettings();
	console->Flush();
	// scripts that don't compile are the reason for most problems, so they shouldn't stay unnoticed
	if ( console->NumLines( idConsolePanel::LEVEL_ERROR ) > 0 ) {
		console->SetFilter( idConsolePanel::LEVEL_ERROR );
		consoleDock->show();
	}
}

/*
================
idEditorWindow::CreateMenus
================
*/
void idEditorWindow::CreateMenus( QDockWidget *previewDock, QDockWidget *consoleDock ) {
	QMenu *file = menuBar()->addMenu( "&File" );
	file->addAction( idEditorStyle::Icon( ICON_NEW ), "&New Decl...", QKeySequence::New, this, [this]() {
		decls->CreateWithDialog( browser->ProjectFolder(), NULL );
		ShowDecls();
	} );
	QAction *open = file->addAction( idEditorStyle::Icon( ICON_OPEN ), "&Open Project...", QKeySequence::Open, this, [this]() { OpenProject(); } );
	file->addAction( idEditorStyle::Icon( ICON_FOLDER ), "&Show Project Folder", this, [this]() {
		QDesktopServices::openUrl( QUrl::fromLocalFile( QFileInfo( projectFile ).path() ) );
	} );
	file->addAction( "&Refresh Assets", QKeySequence( Qt::CTRL | Qt::Key_R ), this, [this]() { Refresh(); } );
	file->addSeparator();
	saveAction = file->addAction( idEditorStyle::Icon( ICON_SAVE ), "&Save", QKeySequence::Save, this, [this]() {
		if ( decls->Active() ) {
			decls->Save( decls->Active() );
		}
	} );
	file->addAction( "Save &All", QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_S ), this, [this]() { decls->SaveAll(); } );
	file->addSeparator();
	file->addAction( "&Quit", QKeySequence::Quit, this, &QWidget::close );

	QMenu *edit = menuBar()->addMenu( "&Edit" );
	undoAction = edit->addAction( idEditorStyle::Icon( ICON_UNDO ), "&Undo", QKeySequence::Undo, this, [this]() {
		if ( decls->Active() ) {
			decls->Active()->Undo().undo();
		}
	} );
	redoAction = edit->addAction( idEditorStyle::Icon( ICON_REDO ), "&Redo", QKeySequence::Redo, this, [this]() {
		if ( decls->Active() ) {
			decls->Active()->Undo().redo();
		}
	} );

	edit->addSeparator();
	// only while the browser has the focus, because Delete is also needed in text
	const auto forSelected = [this, edit]( const QString &label, const QKeySequence &key, void ( idEditorWindow::*action )( const asset_t &asset ), bool change ) {
		QAction *entry = edit->addAction( label, this, [this, action, change]() {
			const asset_t *selected = browser->Selected();
			if ( selected && ( !change || idAssetReferences::CanChange( *selected ) ) ) {
				( this->*action )( asset_t( *selected ) );
			} else {
				statusBar()->showMessage( selected ? "Assets of the engine can't be changed" : "Select an asset in the browser first", 8000 );
			}
		} );
		if ( !key.isEmpty() ) {
			QShortcut *shortcut = new QShortcut( key, browser, entry, &QAction::trigger, Qt::WidgetWithChildrenShortcut );
			shortcut->setAutoRepeat( false );
		}
	};
	forSelected( "&What Uses This...", QKeySequence(), &idEditorWindow::ShowUses, false );
	forSelected( "Re&name Asset...", QKeySequence( Qt::Key_F2 ), &idEditorWindow::RenameAsset, true );
	forSelected( "&Delete Asset...", QKeySequence( QKeySequence::Delete ), &idEditorWindow::DeleteAsset, true );

	QMenu *view = menuBar()->addMenu( "&View" );
	view->addAction( previewDock->toggleViewAction() );
	view->addAction( declDock->toggleViewAction() );
	view->addAction( consoleDock->toggleViewAction() );
	view->addAction( "&Reset Layout", this, [this]() { restoreState( defaultLayout ); } );
	view->addSeparator();
	view->addAction( "Style &Gallery", this, [this]() {
		idStyleGallery *gallery = new idStyleGallery( this );
		gallery->setAttribute( Qt::WA_DeleteOnClose );
		gallery->show();
	} );

	QMenu *game = menuBar()->addMenu( "&Game" );
	playAction = game->addAction( idEditorStyle::Icon( ICON_PLAY ), "&Play", QKeySequence( Qt::Key_F5 ), this, [this]() { Play( QString() ); } );

	QToolBar *bar = addToolBar( "Main" );
	bar->setObjectName( "mainToolBar" );
	bar->addAction( open );
	bar->addAction( saveAction );
	bar->addSeparator();
	bar->addAction( playAction );
	bar->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
}

/*
================
idEditorWindow::MapName

The engine wants it without the folder and the extension
================
*/
QString idEditorWindow::MapName( const asset_t &asset ) {
	return asset.file.section( '/', 1 ).section( '.', 0, -2 );
}

/*
================
idEditorWindow::Refresh
================
*/
void idEditorWindow::Refresh() {
	if ( failed ) {
		return;
	}
	if ( assets.Refresh() ) {
		browser->Refresh();
		decls->Refresh();
		console->Flush();
	}
	CheckEngine();
}

/*
================
idEditorWindow::CheckEngine
================
*/
void idEditorWindow::CheckEngine() {
	if ( !failed && editorEngine->HasFailed() ) {
		failed = true;
		centralWidget()->setEnabled( false );
		decls->setEnabled( false );
		for ( idAssetWindow *window : decls->Windows() ) {
			window->setEnabled( false );
		}
		console->DisableCommands();
		QMessageBox::critical( this, "Editor", QString( "The engine stopped with an error. Please restart the editor.\n\n%1" )
										.arg( QString::fromUtf8( editorEngine->GetError() ) ) );
	}
}

/*
================
idEditorWindow::OpenAsset

Types without an editor of their own open in the program that the system uses for them
================
*/
void idEditorWindow::OpenAsset( const asset_t &asset ) {
	if ( asset.kind == ASSET_DECL || idLevelEditor::CanOpen( asset ) ) {
		if ( decls->Open( asset ) ) {
			ShowDecls();
		}
		return;
	}
	OpenWithSystem( asset );
}

/*
================
idEditorWindow::OpenWithSystem
================
*/
void idEditorWindow::OpenWithSystem( const asset_t &asset ) {
	if ( !QDesktopServices::openUrl( QUrl::fromLocalFile( asset.path ) ) ) {
		statusBar()->showMessage( QString( "This computer has no program for .%1 files" ).arg( QFileInfo( asset.path ).suffix() ), 8000 );
	}
}

/*
================
idEditorWindow::ShowInBrowser
================
*/
void idEditorWindow::ShowInBrowser( const QString &assetKey ) {
	mainTabs->setCurrentWidget( browser );
	browser->ShowAsset( assetKey );
}

/*
================
idEditorWindow::ShowUses
================
*/
void idEditorWindow::ShowUses( const asset_t &asset ) {
	// it stays open while the user looks at the places
	idAssetDialog *dialog = new idAssetDialog( references, asset, ASSETDIALOG_USES, this );
	dialog->setAttribute( Qt::WA_DeleteOnClose );
	dialog->onShow = [this]( const assetUse_t &use ) { ShowInBrowser( use.asset.Key() ); };
	dialog->show();
}

/*
================
idEditorWindow::RenameAsset
================
*/
void idEditorWindow::RenameAsset( const asset_t &asset ) {
	if ( !decls->SaveBeforeChanges() ) {
		return;
	}
	// the list of places has to fit to the files
	Refresh();
	idAssetDialog dialog( references, asset, ASSETDIALOG_RENAME, this );
	if ( runDialog( dialog ) != QDialog::Accepted ) {
		return;
	}
	const QString newName = dialog.NewName();
	const QString newFile = references.NewFile( asset, newName );
	decls->Forget( asset );
	Refresh();
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].type == asset.type && ( asset.kind == ASSET_DECL ? assets[ i ].name.compare( newName, Qt::CaseInsensitive ) == 0 : assets[ i ].file == newFile ) ) {
			browser->ShowAsset( assets[ i ].Key() );
			break;
		}
	}
}

/*
================
idEditorWindow::DeleteAsset
================
*/
void idEditorWindow::DeleteAsset( const asset_t &asset ) {
	if ( !decls->SaveBeforeChanges() ) {
		return;
	}
	Refresh();
	idAssetDialog dialog( references, asset, ASSETDIALOG_DELETE, this );
	if ( runDialog( dialog ) == QDialog::Accepted ) {
		decls->Forget( asset );
		Refresh();
	}
}

/*
================
idEditorWindow::OpenProject
================
*/
void idEditorWindow::OpenProject() {
	const QString file = QFileDialog::getOpenFileName( this, "Open Project", QFileInfo( projectFile ).dir().filePath( ".." ), "Projects (*.idproject)" );
	if ( file.isEmpty() ) {
		return;
	}
	// the engine can only have one project
	if ( !QProcess::startDetached( QCoreApplication::applicationFilePath(), { file } ) ) {
		QMessageBox::warning( this, "Open Project", "Couldn't start another editor." );
	}
}

/*
================
idEditorWindow::Play
================
*/
void idEditorWindow::Play( const QString &map, const QString &from ) {
	QStringList	arguments;
	QString		error;
	bool		any;

	// The game gets what isn't saved in a folder of its own, so trying something doesn't change the project. The one from
	// the last time goes away here and not when the game ends, because it can end after the editor
	unsaved.reset( new QTemporaryDir );
	if ( !unsaved->isValid() ) {
		QMessageBox::warning( this, "Play", unsaved->errorString() );
		return;
	}
	if ( !decls->SaveCopies( unsaved->filePath( "content" ), any ) ) {
		return;
	}
	if ( any ) {
		arguments += { "+set", "fs_unsavedPath", unsaved->path() };
	}
	if ( !from.isEmpty() ) {
		arguments += { "+set", "g_playFrom", from };
	}
	if ( !map.isEmpty() ) {
		arguments += { "+map", map };
	}
	if ( !runner.Run( PROGRAM_GAME, projectFile, arguments, error ) ) {
		QMessageBox::warning( this, "Play", error );
		return;
	}
	playAction->setEnabled( false );
	statusBar()->showMessage( "The game is starting", 5000 );
}

/*
================
idEditorWindow::closeEvent
================
*/
void idEditorWindow::closeEvent( QCloseEvent *event ) {
	// after an error of the engine nothing can be checked or saved anymore
	if ( !failed && !decls->CanClose() ) {
		event->ignore();
		return;
	}
	QSettings settings;

	settings.setValue( "window/geometry", saveGeometry() );
	settings.setValue( "window/state", saveState() );
	settings.setValue( "declEditor/locked", decls->IsLocked() );
	browser->SaveSettings();
	decls->CloseWindows();
	QMainWindow::closeEvent( event );
}

/*
================
idEditorWindow::changeEvent
================
*/
void idEditorWindow::changeEvent( QEvent *event ) {
	// the user may have changed files in another program
	if ( event->type() == QEvent::ActivationChange && isActiveWindow() && refreshTimer ) {
		refreshTimer->start();
	}
	QMainWindow::changeEvent( event );
}

/*
================
idEditorWindow::ShowDecls
================
*/
void idEditorWindow::ShowDecls() {
	// tables are in the middle, and levels in their own window
	if ( decls->Current() && decls->Active() == decls->Current() ) {
		declDock->show();
		declDock->raise();
	}
}

/*
================
idEditorWindow::UpdateActions
================
*/
void idEditorWindow::UpdateActions() {
	idAssetEditor *current = decls->Active();

	saveAction->setEnabled( current != NULL );
	undoAction->setEnabled( current && current->Undo().canUndo() );
	redoAction->setEnabled( current && current->Undo().canRedo() );
	undoAction->setText( undoAction->isEnabled() ? "&Undo " + current->Undo().undoText() : QString( "&Undo" ) );
	redoAction->setText( redoAction->isEnabled() ? "&Redo " + current->Undo().redoText() : QString( "&Redo" ) );
}

/*
================
idEditorWindow::AssetValue

What a field has to contain for this asset, or an empty text if it can't be used there
================
*/
QString idEditorWindow::AssetValue( const fieldInfo_t &field, const asset_t &asset ) {
	switch ( field.type ) {
		case EDITFIELD_DECL:
			return asset.kind == ASSET_DECL && ( field.options.isEmpty() || field.options.contains( asset.type, Qt::CaseInsensitive ) ) ? asset.name : QString();
		case EDITFIELD_MODEL:
			// the engine also takes a modelDef with animations
			return asset.kind == ASSET_MODEL ? asset.file : asset.kind == ASSET_DECL && asset.type == "model" ? asset.name : QString();
		case EDITFIELD_FILE:
			return asset.kind != ASSET_DECL && ( field.options.isEmpty() || field.options.contains( QFileInfo( asset.file ).suffix(), Qt::CaseInsensitive ) ) ? asset.file : QString();
		default:
			return QString();
	}
}

/*
================
idEditorWindow::PickAsset
================
*/
QString idEditorWindow::PickAsset( const fieldInfo_t &field ) {
	const asset_t *selected = browser->Selected();
	const QString value = selected ? AssetValue( field, *selected ) : QString();

	if ( value.isEmpty() ) {
		const QString wanted = field.type == EDITFIELD_MODEL ? QString( "a model" ) : field.options.isEmpty() ? QString( "another asset" ) : field.options.join( " or " );
		statusBar()->showMessage( QString( "Select %1 in the asset browser first" ).arg( wanted ), 8000 );
	}
	return value;
}

/*
================
idEditorWindow::ValueForAsset
================
*/
QString idEditorWindow::ValueForAsset( const fieldInfo_t &field, const QString &assetKey ) {
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].Key() == assetKey ) {
			return AssetValue( field, assets[ i ] );
		}
	}
	return QString();
}

/*
================
idEditorWindow::FindAsset

Tells the user if there is none
================
*/
const asset_t *idEditorWindow::FindAsset( const fieldInfo_t &field, const QString &value ) {
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( AssetValue( field, assets[ i ] ).compare( value, Qt::CaseInsensitive ) == 0 ) {
			return &assets[ i ];
		}
	}
	statusBar()->showMessage( QString( "The project has no asset with the name %1" ).arg( value ), 8000 );
	return NULL;
}

/*
================
idEditorWindow::ShowAsset
================
*/
void idEditorWindow::ShowAsset( const fieldInfo_t &field, const QString &value ) {
	if ( const asset_t *asset = FindAsset( field, value ) ) {
		ShowInBrowser( asset->Key() );
	}
}

/*
================
idEditorWindow::ShowAssetFile
================
*/
void idEditorWindow::ShowAssetFile( const fieldInfo_t &field, const QString &value ) {
	if ( const asset_t *asset = FindAsset( field, value ) ) {
		idAssetBrowser::ShowInFileManager( asset->path );
	}
}

/*
================
idEditorWindow::ChooseAsset
================
*/
QString idEditorWindow::ChooseAsset( const fieldInfo_t &field, const QString &value ) {
	const auto	fits = [&field]( const asset_t &asset ) { return !AssetValue( field, asset ).isEmpty(); };
	QString		current;

	for ( int i = 0; i < assets.Num() && !value.isEmpty(); i++ ) {
		if ( AssetValue( field, assets[ i ] ).compare( value, Qt::CaseInsensitive ) == 0 ) {
			current = assets[ i ].Key();
			break;
		}
	}
	idAssetPickDialog dialog( "Choose " + idValueEdit::TypeName( field ), assets, fits, QString::fromUtf8( editorEngine->GetProjectName() ), current, this );
	return runPicker( dialog ) == QDialog::Accepted && dialog.Selected() ? AssetValue( field, *dialog.Selected() ) : QString();
}

/*
================
idEditorWindow::EditAsset
================
*/
void idEditorWindow::EditAsset( const fieldInfo_t &field, const QString &value ) {
	if ( const asset_t *asset = FindAsset( field, value ) ) {
		OpenAsset( asset_t( *asset ) );
	}
}

/*
================
idEditorWindow::AssetNames
================
*/
QStringList idEditorWindow::AssetNames( const fieldInfo_t &field ) {
	QStringList names;

	for ( int i = 0; i < assets.Num(); i++ ) {
		const QString value = AssetValue( field, assets[ i ] );
		if ( !value.isEmpty() ) {
			names.append( value );
		}
	}
	names.sort( Qt::CaseInsensitive );
	return names;
}
