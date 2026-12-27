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

#ifndef __ASSETREFERENCES_H__
#define __ASSETREFERENCES_H__

#include <QtCore/QList>
#include <QtCore/QStringList>

#include <functional>

#include "tools/editor/AssetList.h"

/*
===============================================================================

	Finds what uses an asset, and renames and deletes assets.

	The engine only knows names, and it looks them up while the game runs. So a use
	is any place in a text file that has the name and isn't a comment. Places that
	can't mean this asset are left out, but another thing with the same name can
	still be among them. Nothing is changed without showing the list first.

===============================================================================
*/

typedef struct assetUse_s {
	asset_t					asset;				// where the name is. It has no name in the project file
	QString					file;				// relative to the content folder
	QString					path;
	int						line;
	QString					text;				// the line
	int						position;			// of the name in the file, in bytes
	QByteArray				word;				// how it is written there
	bool					hasExtension;		// images can be used without theirs
	bool					isSure;				// false for a word inside a longer text, which may only be a word
} assetUse_t;

class idAssetReferences {
public:
							// the project file has the name of the first map
							idAssetReferences( const idAssetList &assetList, const QString &projectContent, const QString &projectFile );

	QList<assetUse_t>		Find( const asset_t &asset ) const;

							// engine assets can't be renamed or deleted
	static bool				CanChange( const asset_t &asset ) { return asset.root == ROOT_PROJECT; }
							// What the user edits: the name of a decl, or the path of a file in the content folder without its extension
	static QString			EditableName( const asset_t &asset );
							// The file that the asset is in after renaming it. The file of a decl only changes if it has
							// the name of the decl and nothing else is in it
	QString					NewFile( const asset_t &asset, const QString &newName ) const;
							// returns false if the name can't be used
	bool					CheckName( const asset_t &asset, const QString &newName, QString &error ) const;
							// Changes the name, and also in these places. Either everything is possible or nothing is written
	bool					Rename( const asset_t &asset, const QString &newName, const QList<assetUse_t> &uses, QString &error );
							// a decl that shares its file with others is removed from it, otherwise the file goes to the trash
	bool					Delete( const asset_t &asset, QString &error );
	bool					IsAlone( const asset_t &asset ) const;

							// moves a file to the trash. The self test doesn't want to fill it
	std::function<bool( const QString &path )>	trash;

private:
	const idAssetList &		assets;
	QString					content;
	QString					project;

	void					FindInFile( const asset_t &asset, const QString &file, const QString &path, const QList<asset_t> &inFile, QList<assetUse_t> &uses ) const;
	static QStringList		CompiledFiles( const asset_t &asset );
};

#endif /* !__ASSETREFERENCES_H__ */
