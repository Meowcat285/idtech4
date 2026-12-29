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

#ifndef __DECLEDITOR_H__
#define __DECLEDITOR_H__

#include <QtCore/QPointer>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QWidget>

#include <functional>

#include "tools/editor/DeclDocument.h"
#include "tools/editor/DeclForm.h"
#include "tools/editor/ListPopup.h"

class QFormLayout;
class QLabel;
class QPlainTextEdit;
class QStackedWidget;
class idBlockTree;
class QTabWidget;
class QToolButton;
class idAssetWindow;

/*
===============================================================================

	Edits one asset. Each type can have an editor of its own, and idDeclPanel opens,
	saves and closes all of them.

===============================================================================
*/

class idAssetEditor : public QWidget {
public:
							// returns false if the asset can't be read
	virtual bool			Load() = 0;
							// call this when files or decl types have changed. The asset is NULL if it's gone
	virtual void			Refresh( const asset_t *asset ) = 0;
							// the name of its tab
	virtual QString			Title() const = 0;
							// Larger editors have a window of their own. This is a name for what they edit, for the settings of the
							// window. The others are in tabs
	virtual QString			WindowType() const { return QString(); }
	virtual const asset_t &	Asset() const = 0;
	virtual QUndoStack &	Undo() = 0;
	bool					IsModified() { return !Undo().isClean(); }
							// writes it into the project, see idDeclDocument::Save
	virtual saveResult_t	Save( const QString &projectContent, bool force, QString &error ) = 0;
							// Writes what isn't saved into another folder, for the game. Files that are there already have the
							// changes of another editor
	virtual bool			SaveCopy( const QString &folder, QString &error ) = 0;
							// takes over what is still being typed in a field
	void					FinishTyping();
							// for playing from the camera, as g_playFrom wants it. Empty if this isn't possible
	virtual QString			PlayFrom() { return QString(); }

							// what is edited, or whether it is saved, has changed
	std::function<void()>	onChanged;
};

// one that edits a decl
class idDocumentEditor : public idAssetEditor {
public:
	explicit				idDocumentEditor( const asset_t &asset ) : document( asset ) {}

	virtual const asset_t &	Asset() const override { return document.Asset(); }
	virtual QUndoStack &	Undo() override { return document.undo; }
	virtual saveResult_t	Save( const QString &projectContent, bool force, QString &error ) override { return document.Save( projectContent, force, error ); }
	virtual bool			SaveCopy( const QString &folder, QString &error ) override { return document.SaveCopy( folder, error ); }

	idDeclDocument			document;
};

/*
===============================================================================

	Edits one decl, as a form or as text. Types that don't use the common decl
	format, like materials, only have the text.

===============================================================================
*/

class idDeclEditor : public idDocumentEditor {
public:
							idDeclEditor( const asset_t &asset, idAssetPicker *picker );
	virtual					~idDeclEditor();

	virtual bool			Load() override;
	virtual void			Refresh( const asset_t *asset ) override;
	virtual QString			Title() const override;
	void					ShowText( bool show );
	bool					HasForm() const { return hasForm; }

	// for the self test
	idDeclForm *			form;
	idBlockTree *			blocks;
	QPlainTextEdit *		text;

private:
	bool					hasForm;
	bool					updating;

	QFormLayout *			header;
	QLineEdit *				nameField;
	QLineEdit *				fileField;
	QLabel *				status;
	QLabel *				note;
	QLabel *				errorLabel;
	QToolButton *			formButton;
	QToolButton *			textButton;
	QStackedWidget *		pages;

	void					Changed();
	void					UpdateHeader();
	void					UpdateText();
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
};

/*
===============================================================================

	All decls that are open, with a tab for each one and a toolbar for the one in
	front.

	While it's locked, every decl opens in a new tab. Otherwise it takes the place of
	the one in front.

	Types with an editor of their own, like tables, have their tabs beside the asset
	browser instead, where there is more space. Levels have a window of their own.

===============================================================================
*/

class idDeclPanel : public QWidget {
public:
							idDeclPanel( const idAssetList &assetList, idAssetPicker *assetPicker );
	virtual					~idDeclPanel();

							// where the editors of their own go. The first tab has something else and stays
	void					SetMainTabs( QTabWidget *widget );
	void					SetProjectContent( const QString &content ) { projectContent = content; }

							// Goes to its tab if it is open already. With asDecl it's the form and the text, also if
							// the type has an editor of its own. Returns false if the asset can't be opened
	bool					Open( const asset_t &asset, bool asDecl = false );
	static bool				HasOwnEditor( const asset_t &asset );
							// the one that the user works with, which is what the menus of the main window are for. Windows have
							// their own
	idAssetEditor *			Active() const;
							// these are only for the tabs in this panel
	idDeclEditor *			Current() const;
	int						NumOpen() const;
	idDeclEditor *			Editor( int index ) const;
	const QList<idAssetWindow *> &	Windows() const { return windows; }
							// without asking
	void					CloseWindows();

	void					SetLocked( bool lock );
	bool					IsLocked() const { return locked; }
							// a list of all decls of a type to open one, or of all types if it is empty.
							// It opens below the button that is the anchor
	void					OpenWithList( const QString &type = QString(), const QWidget *anchor = NULL );

							// these return false if the user has to do something first
	bool					Save( idAssetEditor *editor );
	bool					SaveAll();
							// Writes everything that isn't saved into another folder, and says if there was any. This is for
							// playing with unsaved changes
	bool					SaveCopies( const QString &folder, bool &any );
							// saves everything after asking, because files are about to change
	bool					SaveBeforeChanges();
							// for a decl that was renamed or deleted
	void					Forget( const asset_t &asset );
	bool					Close( idAssetEditor *editor );
							// asks about everything that isn't saved
	bool					CanClose();
	bool					IsModified() const;

							// call this after the asset list has changed
	void					Refresh();
							// Writes a file with one new decl into the project. An empty text makes an empty decl, otherwise it
							// is a copy of that one. Returns false and an error if that isn't possible
	bool					Create( const QString &type, const QString &name, const QString &file, const QByteArray &copyOf, QString &error );
							// asks for type and name, and creates it in the open folder
	void					CreateWithDialog( const QString &openFolder, const asset_t *copyOf );
							// where a new decl goes if the user doesn't want something else. Without a type, that's only
							// known if a folder is open
	static QString			FileForDecl( const QString &type, const QString &name, const QString &openFolder = QString() );

							// what can be undone or saved has changed, or the decl in front
	std::function<void()>	onChanged;
							// files were written
	std::function<void()>	onSaved;
							// for the menus of the windows
	std::function<void( const asset_t &asset )>	onShowInBrowser;
	std::function<void( const asset_t &asset )>	onPlay;
	std::function<void( const asset_t &asset, const QString &from )>	onPlayFrom;
							// one of the windows is in front now
	std::function<void()>	onActivate;
							// shows a question. The self test has its own answers
	std::function<QMessageBox::StandardButton( const QString &question, QMessageBox::StandardButtons buttons )>	ask;

	// for the self test
	QPointer<idListPopup>	popup;

private:
	const idAssetList &		assets;
	idAssetPicker *			picker;
	QString					projectContent;
	QStackedWidget *		pages;
	QTabWidget *			tabs;
	QTabWidget *			mainTabs;
	QPointer<idAssetEditor>	active;
	QList<idAssetWindow *>	windows;
	bool					locked;
	QToolButton *			openButton;
	QToolButton *			saveButton;
	QToolButton *			saveAllButton;
	QToolButton *			showButton;
	QToolButton *			undoButton;
	QToolButton *			redoButton;
	QToolButton *			lockButton;

	QList<idAssetEditor *>	TabEditors() const;
	QList<idAssetEditor *>	AllEditors() const;
	idAssetWindow *			FindWindow( const idAssetEditor *editor ) const;
	void					OpenWindow( idAssetEditor *editor );
	void					CloseWindow( idAssetWindow *window );
	void					ShowEditor( idAssetEditor *editor );
	QWidget *				CreateToolBar();
	void					UpdateToolBar();
	void					AddRecent( const asset_t &asset );
	QString					RecentKey() const;
	void					Changed();
	void					UpdateTab( idAssetEditor *editor );
};

#endif /* !__DECLEDITOR_H__ */
