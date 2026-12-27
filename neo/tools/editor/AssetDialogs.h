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

#ifndef __ASSETDIALOGS_H__
#define __ASSETDIALOGS_H__

#include <QtWidgets/QDialog>

#include "tools/editor/AssetReferences.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

/*
===============================================================================

	Shows what uses an asset, and renames or deletes it.

===============================================================================
*/

typedef enum {
	ASSETDIALOG_USES,
	ASSETDIALOG_RENAME,
	ASSETDIALOG_DELETE
} assetDialogMode_t;

class idAssetDialog : public QDialog {
public:
							idAssetDialog( idAssetReferences &assetReferences, const asset_t &shownAsset, assetDialogMode_t dialogMode, QWidget *parent );

							// the name after renaming
	QString					NewName() const;
							// the user wants to see one of the places
	std::function<void( const assetUse_t &use )>	onShow;

	// for the self test
	QLineEdit *				name;
	QTreeWidget *			list;
	QPushButton *			okButton;

private:
	idAssetReferences &		references;
	asset_t					asset;
	assetDialogMode_t		mode;
	QList<assetUse_t>		uses;
	QLabel *				note;
	QLabel *				problem;

	void					UpdateName();
	void					Apply();
};

#endif /* !__ASSETDIALOGS_H__ */
