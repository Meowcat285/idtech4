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
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QToolBar>

#include "tools/editor/EditorEngine.h"
#include "tools/editor/EditorWindow.h"
#include "tools/style/EditorStyle.h"
#include "tools/style/StyleGallery.h"

/*
================
idEditorWindow::idEditorWindow
================
*/
idEditorWindow::idEditorWindow( const QString &file, const QString &projectContent, const QString &engineContent, idConsoleLog &log ) : projectFile( file ), refreshTimer( NULL ), failed( false ) {
	const QString name = QString::fromUtf8( editorEngine->GetProjectName() );

	setWindowTitle( name + " - Editor" );
	resize( 1360, 820 );
	setDockOptions( AnimatedDocks | AllowNestedDocks | AllowTabbedDocks );
	setCorner( Qt::BottomRightCorner, Qt::RightDockWidgetArea );

	assets.SetPaths( projectContent, engineContent );
	assets.Refresh();

	browser = new idAssetBrowser( assets, name );
	setCentralWidget( browser );
	browser->setFocus();

	preview = new idAssetPreview;
	QDockWidget *previewDock = new QDockWidget( "Preview", this );
	previewDock->setObjectName( "previewDock" );
	previewDock->setWidget( preview );
	addDockWidget( Qt::RightDockWidgetArea, previewDock );

	console = new idConsolePanel( log );
	QDockWidget *consoleDock = new QDockWidget( "Console", this );
	consoleDock->setObjectName( "consoleDock" );
	consoleDock->setWidget( console );
	addDockWidget( Qt::BottomDockWidgetArea, consoleDock );
	resizeDocks( { previewDock }, { 400 }, Qt::Horizontal );
	resizeDocks( { consoleDock }, { 210 }, Qt::Vertical );

	CreateMenus( previewDock, consoleDock );
	statusBar()->showMessage( QDir::toNativeSeparators( projectFile ) );
	defaultLayout = saveState();

	browser->onSelect = [this]() { preview->Show( browser->Selected() ); };
	browser->onOpen = [this]( const asset_t &asset ) { OpenAsset( asset ); };
	browser->onMenu = [this]( const asset_t &asset, QMenu &menu ) {
		if ( asset.kind == ASSET_MAP ) {
			// the engine wants the name without the folder and the extension
			const QString map = asset.file.section( '/', 1 ).section( '.', 0, -2 );
			menu.addAction( idEditorStyle::Icon( ICON_PLAY ), "Play This Map", this, [this, map]() { Play( map ); } )->setEnabled( playAction->isEnabled() );
		}
	};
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
	QAction *open = file->addAction( idEditorStyle::Icon( ICON_OPEN ), "&Open Project...", QKeySequence::Open, this, [this]() { OpenProject(); } );
	file->addAction( idEditorStyle::Icon( ICON_FOLDER ), "&Show Project Folder", this, [this]() {
		QDesktopServices::openUrl( QUrl::fromLocalFile( QFileInfo( projectFile ).path() ) );
	} );
	file->addAction( "&Refresh Assets", QKeySequence( Qt::CTRL | Qt::Key_R ), this, [this]() { Refresh(); } );
	file->addSeparator();
	file->addAction( "&Quit", QKeySequence::Quit, this, &QWidget::close );

	QMenu *view = menuBar()->addMenu( "&View" );
	view->addAction( previewDock->toggleViewAction() );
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
	bar->addSeparator();
	bar->addAction( playAction );
	bar->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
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
		browser->setEnabled( false );
		console->input->setEnabled( false );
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
	if ( !QDesktopServices::openUrl( QUrl::fromLocalFile( asset.path ) ) ) {
		statusBar()->showMessage( QString( "This computer has no program for .%1 files" ).arg( QFileInfo( asset.path ).suffix() ), 8000 );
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
void idEditorWindow::Play( const QString &map ) {
	QString error;

	if ( !runner.Run( PROGRAM_GAME, projectFile, map.isEmpty() ? QStringList() : QStringList( { "+map", map } ), error ) ) {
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
	QSettings settings;

	settings.setValue( "window/geometry", saveGeometry() );
	settings.setValue( "window/state", saveState() );
	browser->SaveSettings();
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
