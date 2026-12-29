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

#ifndef __EDITORWINDOW_H__
#define __EDITORWINDOW_H__

#include <QtCore/QScopedPointer>
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QMainWindow>

#include "tools/editor/AssetBrowser.h"
#include "tools/editor/AssetList.h"
#include "tools/editor/AssetDialogs.h"
#include "tools/editor/AssetPicker.h"
#include "tools/editor/AssetPreview.h"
#include "tools/editor/AssetReferences.h"
#include "tools/editor/ConsolePanel.h"
#include "tools/editor/DeclEditor.h"
#include "tools/launcher/ProjectRunner.h"

class QTabWidget;
class QTimer;

/*
===============================================================================

	The main window of the editor. It shows one project, another one opens in an
	editor of its own.

	The asset browser is in the middle, with a tab for each asset that has a small editor
	of its own. Everything else is a dock around it, and larger editors like the one for
	levels have their own windows, see idAssetWindow.
	The engine has to run already.

===============================================================================
*/

class idEditorWindow : public QMainWindow, private idAssetPicker {
public:
							// the folders with the content of the project and of the engine
							idEditorWindow( const QString &projectFile, const QString &projectContent, const QString &engineContent, idConsoleLog &log );

							// looks for files that were changed by other programs
	void					Refresh();

	// for the self test
	idAssetList				assets;
	idAssetReferences		references;
	idAssetBrowser *		browser;
	idAssetPreview *		preview;
	idConsolePanel *		console;
	idDeclPanel *			decls;
							// asks for a new name, or whether to delete the asset. The self test clicks the buttons itself
	void					RenameAsset( const asset_t &asset );
	void					DeleteAsset( const asset_t &asset );
	std::function<int( idAssetDialog &dialog )>	runDialog;
	std::function<int( idAssetPickDialog &dialog )>	runPicker;
	QAction *				playAction;
	QAction *				saveAction;
	QAction *				undoAction;
	QAction *				redoAction;

protected:
	virtual void			closeEvent( QCloseEvent *event ) override;
	virtual void			changeEvent( QEvent *event ) override;

private:
	QString					projectFile;
	idProjectRunner			runner;
	QTimer *				refreshTimer;
	QTabWidget *			mainTabs;
	QDockWidget *			declDock;
	QByteArray				defaultLayout;
	bool					failed;

	void					CreateMenus( QDockWidget *previewDock, QDockWidget *consoleDock );
	void					OpenAsset( const asset_t &asset );
	void					OpenWithSystem( const asset_t &asset );
	void					ShowInBrowser( const QString &assetKey );
	void					ShowUses( const asset_t &asset );
	void					OpenProject();
	void					Play( const QString &map, const QString &from = QString() );
							// what the running game uses instead of the saved files
	QScopedPointer<QTemporaryDir>	unsaved;
	static QString			MapName( const asset_t &asset );
	void					CheckEngine();
	void					ShowDecls();
	void					UpdateActions();

	virtual QString			PickAsset( const fieldInfo_t &field ) override;
	virtual QString			ValueForAsset( const fieldInfo_t &field, const QString &assetKey ) override;
	virtual void			ShowAsset( const fieldInfo_t &field, const QString &value ) override;
	virtual QString			ChooseAsset( const fieldInfo_t &field, const QString &value ) override;
	virtual void			EditAsset( const fieldInfo_t &field, const QString &value ) override;
	virtual void			ShowAssetFile( const fieldInfo_t &field, const QString &value ) override;
	virtual QStringList		AssetNames( const fieldInfo_t &field ) override;
	const asset_t *			FindAsset( const fieldInfo_t &field, const QString &value );
	static QString			AssetValue( const fieldInfo_t &field, const asset_t &asset );
};

#endif /* !__EDITORWINDOW_H__ */
