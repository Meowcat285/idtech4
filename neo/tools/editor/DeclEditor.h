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
class QTabWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

/*
===============================================================================

	Edits one decl, as a form or as text. Types that don't use the common decl
	format, like materials, only have the text.

===============================================================================
*/

class idDeclEditor : public QWidget {
public:
							idDeclEditor( const asset_t &asset, idAssetPicker *picker );
	virtual					~idDeclEditor();

							// returns false if the decl can't be read
	bool					Load();
							// call this when files or decl types have changed. The asset is NULL if the decl is gone
	void					Refresh( const asset_t *asset );
							// takes over what is still being typed in a field
	void					FinishTyping();
	void					ShowText( bool show );
	bool					HasForm() const { return hasForm; }
	void					SelectBlock( const blockPath_t &path );

	idDeclDocument			document;
							// the text, or whether it is saved, has changed
	std::function<void()>	onChanged;

	// for the self test
	idDeclForm *			form;
	QPlainTextEdit *		text;
	QTreeWidget *			tree;

private:
	bool					hasForm;
	bool					updating;
	blockPath_t				blockPath;

	QFormLayout *			header;
	QLineEdit *				nameField;
	QLineEdit *				fileField;
	QLabel *				status;
	QLabel *				note;
	QLabel *				errorLabel;
	QToolButton *			formButton;
	QToolButton *			textButton;
	QStackedWidget *		pages;
	QWidget *				blockPanel;
	QLineEdit *				blockName;
	QToolButton *			addButton;
	QToolButton *			duplicateButton;
	QToolButton *			upButton;
	QToolButton *			downButton;
	QToolButton *			removeButton;

	void					CreateBlockPanel();
	void					Changed();
	void					UpdateHeader();
	void					UpdateTree();
	void					AddTreeItems( QTreeWidgetItem *parent, const docBlock_t &block, const blockPath_t &path );
	void					UpdateBlockButtons();
	void					UpdateText();
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
};

/*
===============================================================================

	All decls that are open, with a tab for each one and a toolbar for the one in
	front.

	While it's locked, every decl opens in a new tab. Otherwise it takes the place of
	the one in front.

===============================================================================
*/

class idDeclPanel : public QWidget {
public:
							idDeclPanel( const idAssetList &assetList, idAssetPicker *assetPicker );

	void					SetProjectContent( const QString &content ) { projectContent = content; }

							// goes to its tab if it is open already
	bool					Open( const asset_t &asset );
	idDeclEditor *			Current() const;
	int						NumOpen() const;
	idDeclEditor *			Editor( int index ) const;

	void					SetLocked( bool lock );
	bool					IsLocked() const { return locked; }
							// a list of all decls to open one
	void					OpenWithList();

							// these return false if the user has to do something first
	bool					Save( idDeclEditor *editor );
	bool					SaveAll();
							// saves everything after asking, because files are about to change
	bool					SaveBeforeChanges();
							// for a decl that was renamed or deleted
	void					Forget( const asset_t &asset );
	bool					Close( idDeclEditor *editor );
							// asks about everything that isn't saved
	bool					CanClose();
	bool					IsModified() const;

							// call this after the asset list has changed
	void					Refresh();
							// Writes a file with one new decl into the project. An empty text makes an empty decl, otherwise it
							// is a copy of that one. Returns false and an error if that isn't possible
	bool					Create( const QString &type, const QString &name, const QString &file, const QByteArray &copyOf, QString &error );
							// asks for type and name, and creates it. The open folder is used if the type can be there
	void					CreateWithDialog( const QString &openFolder, const asset_t *copyOf );
							// where a new decl goes if the user doesn't want something else
	static QString			FileForDecl( const QString &type, const QString &name, const QString &openFolder = QString() );

							// what can be undone or saved has changed, or the decl in front
	std::function<void()>	onChanged;
							// files were written
	std::function<void()>	onSaved;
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
	bool					locked;
	QToolButton *			openButton;
	QToolButton *			saveButton;
	QToolButton *			saveAllButton;
	QToolButton *			showButton;
	QToolButton *			undoButton;
	QToolButton *			redoButton;
	QToolButton *			lockButton;

	QWidget *				CreateToolBar();
	void					UpdateToolBar();
	void					AddRecent( const asset_t &asset );
	QString					RecentKey() const;
	void					Changed();
	void					UpdateTab( idDeclEditor *editor );
};

#endif /* !__DECLEDITOR_H__ */
