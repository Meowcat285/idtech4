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


#include <QtCore/QSettings>
#include <QtGui/QCloseEvent>
#include <QtGui/QUndoStack>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>

#include "tools/editor/AssetWindow.h"
#include "tools/editor/DeclEditor.h"
#include "tools/style/EditorStyle.h"

/*
================
idAssetWindow::idAssetWindow
================
*/
idAssetWindow::idAssetWindow( idAssetEditor *assetEditor, const QString &project, int numOthers ) : editor( assetEditor ), projectName( project ) {
	const auto add = [this]( QMenu *menu, const QIcon &icon, const QString &text, const QKeySequence &key, std::function<void()> idAssetWindow::*action ) {
		return menu->addAction( icon, text, key, this, [this, action]() {
			if ( this->*action ) {
				( this->*action )();
			}
		} );
	};

	QMenu *file = menuBar()->addMenu( "&File" );
	saveAction = add( file, idEditorStyle::Icon( ICON_SAVE ), "&Save", QKeySequence::Save, &idAssetWindow::onSave );
	add( file, idEditorStyle::Icon( ICON_SAVE_ALL ), "Save &All", QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_S ), &idAssetWindow::onSaveAll );
	file->addSeparator();
	add( file, idEditorStyle::Icon( ICON_BROWSER ), "Show in Asset &Browser", QKeySequence( Qt::CTRL | Qt::Key_B ), &idAssetWindow::onShowInBrowser );
	file->addSeparator();
	file->addAction( "&Close", QKeySequence::Close, this, &QWidget::close );

	QMenu *edit = menuBar()->addMenu( "&Edit" );
	undoAction = edit->addAction( idEditorStyle::Icon( ICON_UNDO ), "&Undo", QKeySequence::Undo, this, [this]() { editor->Undo().undo(); } );
	redoAction = edit->addAction( idEditorStyle::Icon( ICON_REDO ), "&Redo", QKeySequence::Redo, this, [this]() { editor->Undo().redo(); } );

	QMenu *game = menuBar()->addMenu( "&Game" );
	add( game, idEditorStyle::Icon( ICON_PLAY ), "&Play", QKeySequence( Qt::Key_F5 ), &idAssetWindow::onPlay );
	if ( !editor->PlayFrom().isEmpty() ) {
		add( game, QIcon(), "Play from &Camera", QKeySequence( Qt::SHIFT | Qt::Key_F5 ), &idAssetWindow::onPlayFrom );
	}

	setCentralWidget( editor );
	editor->setFocus();
	resize( 1360, 820 );
	// this also finds another monitor if the last one is gone
	const QByteArray geometry = QSettings().value( SettingsKey() ).toByteArray();
	if ( !geometry.isEmpty() ) {
		restoreGeometry( geometry );
	}
	if ( numOthers > 0 && !isMaximized() && !isFullScreen() ) {
		move( pos() + QPoint( 28, 28 ) * numOthers );
	}
	UpdateActions();
}

/*
================
idAssetWindow::SettingsKey
================
*/
QString idAssetWindow::SettingsKey() const {
	return "assetWindow/" + editor->WindowType();
}

/*
================
idAssetWindow::SaveSettings
================
*/
void idAssetWindow::SaveSettings() const {
	QSettings().setValue( SettingsKey(), saveGeometry() );
}

/*
================
idAssetWindow::UpdateActions
================
*/
void idAssetWindow::UpdateActions() {
	const QUndoStack &steps = editor->Undo();

	setWindowTitle( QString( "%1[*] - %2 - meowTech4 Editor" ).arg( editor->Title(), projectName ) );
	setWindowModified( editor->IsModified() );
	saveAction->setEnabled( editor->IsModified() );
	undoAction->setEnabled( steps.canUndo() );
	redoAction->setEnabled( steps.canRedo() );
	undoAction->setText( steps.canUndo() ? "&Undo " + steps.undoText() : QString( "&Undo" ) );
	redoAction->setText( steps.canRedo() ? "&Redo " + steps.redoText() : QString( "&Redo" ) );
}

/*
================
idAssetWindow::closeEvent
================
*/
void idAssetWindow::closeEvent( QCloseEvent *event ) {
	event->ignore();
	if ( onClose ) {
		onClose();
	}
}

/*
================
idAssetWindow::changeEvent
================
*/
void idAssetWindow::changeEvent( QEvent *event ) {
	if ( event->type() == QEvent::ActivationChange && isActiveWindow() && onActivate ) {
		onActivate();
	}
	QMainWindow::changeEvent( event );
}
