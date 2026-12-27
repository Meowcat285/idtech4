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

#ifndef __ASSETLIST_H__
#define __ASSETLIST_H__

#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QSet>
#include <QtCore/QString>

#include <functional>

/*
===============================================================================

	Everything in the project that can be opened, and what the engine comes with.

	A decl is an asset, no matter in which file it is. Other files are one asset
	each. Files of the engine that the project replaces are left out, and so are
	the ones that compiling a map makes.

===============================================================================
*/

typedef enum {
	ROOT_PROJECT,
	ROOT_ENGINE,
	NUM_ASSETROOTS
} assetRoot_t;

typedef enum {
	ASSET_DECL,
	ASSET_MAP,
	ASSET_MODEL,
	ASSET_IMAGE,
	ASSET_AUDIO,
	ASSET_SCRIPT,
	ASSET_GUI,
	ASSET_TEXT,
	ASSET_OTHER
} assetKind_t;

typedef struct asset_s {
	QString					name;
	assetKind_t				kind;
	QString					type;				// the name of the decl type, or a name for the kind of file
	assetRoot_t				root;
	QString					file;				// relative to the content folder
	QString					path;				// where it is on disk
	int						line;				// where a decl starts, otherwise 0

	QString					Folder() const { return file.contains( '/' ) ? file.section( '/', 0, -2 ) : QString(); }
							// stays the same when the list is made again
	QString					Key() const { return type + '\n' + file + '\n' + name; }
} asset_t;

class idAssetList {
public:
							// the folders with the content of the project and of the engine
	void					SetPaths( const QString &project, const QString &engine );

							// Looks for changed files, and lets the engine read them if there are any. Returns false if
							// everything is still the same
	bool					Refresh();
							// a copy of another list with only some of its assets, and the folders that these are in
	void					Filter( const idAssetList &all, const std::function<bool( const asset_t &asset )> &fits );

	int						Num() const { return assets.size(); }
	const asset_t &			operator[]( int index ) const { return assets[ index ]; }
							// all folders of a root, with the ones above them
	const QSet<QString> &	Folders( assetRoot_t root ) const { return folders[ root ]; }
							// types that at least one asset has, in alphabetical order
	QStringList				Types() const;

private:
	typedef struct file_s {
		assetRoot_t			root;
		QString				file;
		QString				path;
		QDateTime			changed;
	} file_t;
	typedef QHash<QString, file_t> fileTable_t;	// by the lower case relative path

	QString					paths[NUM_ASSETROOTS];
	fileTable_t				files;
	QList<asset_t>			assets;
	QSet<QString>			folders[NUM_ASSETROOTS];

	void					FindFiles( fileTable_t &list );
	void					FindAssets();
};

#endif /* !__ASSETLIST_H__ */
