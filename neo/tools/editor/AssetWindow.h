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


#ifndef __ASSETWINDOW_H__
#define __ASSETWINDOW_H__

#include <QtWidgets/QMainWindow>

#include <functional>

class idAssetEditor;

/*
===============================================================================

	A window of its own for one asset. This is for the larger editors, which want the
	whole screen or another monitor.

	It has its own menus, so undo, save and their keys are for the asset in it. Every
	kind of editor remembers its own size and place.

	idDeclPanel makes these for all editors that have a WindowType, and still knows
	all of them when it saves or closes everything.

===============================================================================
*/

class idAssetWindow : public QMainWindow {
public:
							// takes over the editor. The other windows of this type are open already
							idAssetWindow( idAssetEditor *assetEditor, const QString &project, int numOthers );

	idAssetEditor *			Editor() const { return editor; }
							// call this after the title or what can be undone or saved has changed
	void					UpdateActions();

	std::function<void()>	onSave;
	std::function<void()>	onSaveAll;
	std::function<void()>	onShowInBrowser;
	std::function<void()>	onPlay;
							// only if the editor has a place for it
	std::function<void()>	onPlayFrom;
							// the user wants to close it. The one who made the window does that, after asking
	std::function<void()>	onClose;
							// files may have been changed by another program until now
	std::function<void()>	onActivate;

	QAction *				saveAction;
	QAction *				undoAction;
	QAction *				redoAction;

							// keeps the size and place for the next one
	void					SaveSettings() const;

protected:
	virtual void			closeEvent( QCloseEvent *event ) override;
	virtual void			changeEvent( QEvent *event ) override;

private:
	idAssetEditor *			editor;
	QString					projectName;

	QString					SettingsKey() const;
};

#endif /* !__ASSETWINDOW_H__ */
