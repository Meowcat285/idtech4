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

#ifndef __ASSETBROWSER_H__
#define __ASSETBROWSER_H__

#include <QtCore/QAbstractTableModel>
#include <QtWidgets/QWidget>

#include <functional>

#include "tools/editor/AssetList.h"
#include "tools/editor/Thumbnails.h"

class QAbstractItemView;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListView;
class QMenu;
class QSlider;
class QStackedWidget;
class QToolButton;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;

/*
===============================================================================

	idAssetModel

	What the asset browser shows of a folder: the folders in it, then the assets.
	A search or a type also finds everything in the folders below.

===============================================================================
*/

class idAssetModel : public QAbstractTableModel {
public:
	enum {
		COLUMN_NAME,
		COLUMN_TYPE,
		COLUMN_FILE,
		NUM_COLUMNS
	};

							idAssetModel( const idAssetList &assetList, idThumbnails &assetThumbnails );

							// an empty type stands for all of them
	void					Show( assetRoot_t root, const QString &folder, const QString &search, const QString &type );
	void					PicturesLoaded();
							// Without the folders that are part of the names of many decls
	void					SetShortNames( bool shortNames );

							// returns NULL for a folder
	const asset_t *			Asset( const QModelIndex &index ) const;
							// path of the folder in this row
	QString					Folder( const QModelIndex &index ) const;
							// the row of an asset, or of a folder by its path
	QModelIndex				Find( const QString &key ) const;
	QString					Key( const QModelIndex &index ) const;
	int						NumAssets() const { return visible.size(); }

	virtual int				rowCount( const QModelIndex &parent = QModelIndex() ) const override;
	virtual int				columnCount( const QModelIndex &parent = QModelIndex() ) const override;
	virtual QVariant		data( const QModelIndex &index, int role ) const override;
	virtual QVariant		headerData( int section, Qt::Orientation orientation, int role ) const override;
							// an asset can be dragged to a value of a decl. The data is its key
	static const char *		MIME_TYPE;
	virtual Qt::ItemFlags	flags( const QModelIndex &index ) const override;
	virtual QStringList		mimeTypes() const override { return { MIME_TYPE }; }
	virtual QMimeData *		mimeData( const QModelIndexList &indexes ) const override;

private:
	const idAssetList &		assets;
	idThumbnails &			thumbnails;
	bool					shortNames;
	QStringList				folders;
	QList<int>				visible;			// indexes into assets
};

/*
===============================================================================

	idAssetBrowser

===============================================================================
*/

class idAssetBrowser : public QWidget {
public:
							idAssetBrowser( const idAssetList &assetList, const QString &projectName );

							// call this when the list has changed. Keeps the folder and the selection if they still exist
	void					Refresh();
	void					OpenFolder( assetRoot_t root, const QString &folder );
							// goes to the folder of an asset and selects it
	bool					ShowAsset( const QString &key );
							// shows all assets of a type, and selects one of them
	void					ShowType( const QString &type, const QString &key );
	static void				ShowInFileManager( const QString &path );
							// NULL if nothing or a folder is selected
	const asset_t *			Selected() const;
							// the open folder, or an empty text if it's one of the engine
	QString					ProjectFolder() const { return location.root == ROOT_PROJECT ? location.folder : QString(); }
	void					Back();
	void					Forward();
	void					Up();
	void					SetListMode( bool list );

	void					SaveSettings() const;
	void					LoadSettings();

							// another asset was selected, or none
	std::function<void()>	onSelect;
	std::function<void( const asset_t &asset )>	onOpen;
							// adds entries for an asset to its menu
	std::function<void( const asset_t &asset, QMenu &menu )>	onMenu;
							// the same for the space beside the assets
	std::function<void( QMenu &menu )>	onFolderMenu;

	// for the self test
	QLineEdit *				search;
	QComboBox *				typeBox;
	idAssetModel			model;

private:
	typedef struct location_s {
		assetRoot_t			root;
		QString				folder;
	} location_t;

	const idAssetList &		assets;
	idThumbnails			thumbnails;
	QString					rootNames[NUM_ASSETROOTS];
	location_t				location;
	QList<location_t>		history;
	int						historyIndex;
	bool					updating;
	QString					selectedKey;		// stays valid when the list of assets changes

	QToolButton *			backButton;
	QToolButton *			forwardButton;
	QToolButton *			upButton;
	QToolButton *			modeButton;
	QSlider *				sizeSlider;
	QHBoxLayout *			pathLayout;
	QLabel *				countLabel;
	QTreeWidget *			tree;
	QStackedWidget *		views;
	QListView *				grid;
	QTreeView *				list;

	void					GoTo( assetRoot_t root, const QString &folder );
	void					Update( const QString &selectKey = QString() );
	void					UpdatePath();
	void					UpdateTree();
	void					UpdateTypes();
	void					SelectInTree();
	void					SetSize( int size );
	void					Activate( const QModelIndex &index );
	void					ShowMenu( QAbstractItemView *view, const QPoint &position );
	QAbstractItemView *		View() const;
};

#endif /* !__ASSETBROWSER_H__ */
