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
#include <QtCore/QDirIterator>
#include <QtCore/QFileInfo>

#include <algorithm>

#include "tools/editor/AssetList.h"
#include "tools/editor/EditorEngine.h"

typedef struct fileKind_s {
	const char *			extension;
	assetKind_t				kind;
	const char *			type;
} fileKind_t;

static const fileKind_t fileKinds[] = {
	{ "level",	ASSET_MAP,		"Level" },
	{ "prefab",	ASSET_TEXT,		"Prefab" },
	{ "glb",	ASSET_MODEL,	"Model file" },
	{ "gltf",	ASSET_MODEL,	"Model file" },
	{ "tga",	ASSET_IMAGE,	"Image" },
	{ "jpg",	ASSET_IMAGE,	"Image" },
	{ "bmp",	ASSET_IMAGE,	"Image" },
	{ "pcx",	ASSET_IMAGE,	"Image" },
	{ "png",	ASSET_IMAGE,	"Image" },
	{ "dds",	ASSET_IMAGE,	"Image" },
	{ "wav",	ASSET_AUDIO,	"Audio file" },
	{ "ogg",	ASSET_AUDIO,	"Audio file" },
	{ "as",		ASSET_SCRIPT,	"Script" },
	{ "gui",	ASSET_GUI,		"GUI" },
	{ "lang",	ASSET_TEXT,		"Strings" },
	{ "cfg",	ASSET_TEXT,		"Config" },
	{ "slang",	ASSET_TEXT,		"Shader" },
	{ "vfp",	ASSET_TEXT,		"Shader" },
	{ "vp",		ASSET_TEXT,		"Shader" },
	{ "txt",	ASSET_TEXT,		"Text" },
	// decl files without any decls
	{ "def",	ASSET_TEXT,		"Text" },
	{ "mtr",	ASSET_TEXT,		"Text" },
	{ "decl",	ASSET_TEXT,		"Text" },
	{ "sndshd",	ASSET_TEXT,		"Text" },
	{ "skin",	ASSET_TEXT,		"Text" },
	{ "prt",	ASSET_TEXT,		"Text" },
	{ "fx",		ASSET_TEXT,		"Text" },
	{ "af",		ASSET_TEXT,		"Text" },
	{ "environment", ASSET_TEXT,	"Text" },
};

/*
================
IsHiddenFile

True for files that compiling a map makes, and for backups
================
*/
static bool IsHiddenFile( const QString &suffix ) {
	return suffix == "proc" || suffix == "cm" || suffix == "lin" || suffix == "bak" || suffix.startsWith( "aas" );
}

/*
================
idAssetList::SetPaths
================
*/
void idAssetList::SetPaths( const QString &project, const QString &engine ) {
	paths[ ROOT_PROJECT ] = project;
	paths[ ROOT_ENGINE ] = engine;
}

/*
================
idAssetList::FindFiles
================
*/
void idAssetList::FindFiles( fileTable_t &list ) {
	for ( int i = 0; i < NUM_ASSETROOTS; i++ ) {
		const QDir dir( paths[ i ] );

		folders[ i ].clear();
		QDirIterator it( paths[ i ], QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories );
		while ( it.hasNext() ) {
			it.next();
			const QFileInfo info = it.fileInfo();
			const QString file = dir.relativeFilePath( info.filePath() );
			if ( info.isDir() ) {
				folders[ i ].insert( file );
				continue;
			}
			// the project comes first, so its files are used instead of the engine's
			const QString key = file.toLower();
			if ( !list.contains( key ) ) {
				list.insert( key, { (assetRoot_t)i, file, info.filePath(), info.lastModified() } );
			}
		}
	}
}

/*
================
idAssetList::FindAssets
================
*/
void idAssetList::FindAssets() {
	QSet<QString>	declFiles;

	assets.clear();
	for ( int type = 0; type < editorEngine->NumDeclTypes(); type++ ) {
		const QString	typeName = QString::fromUtf8( editorEngine->GetDeclTypeName( type ) );
		editorDecl_t	decl;

		for ( int i = editorEngine->NextDecl( type, -1, decl ); i >= 0; i = editorEngine->NextDecl( type, i, decl ) ) {
			const QString key = QString::fromUtf8( decl.fileName ).toLower();
			const auto file = files.constFind( key );
			if ( file == files.constEnd() ) {
				continue;
			}
			asset_t asset;
			asset.name = QString::fromUtf8( decl.name );
			asset.kind = ASSET_DECL;
			asset.type = typeName;
			asset.root = file->root;
			asset.file = file->file;
			asset.path = file->path;
			asset.line = decl.line;
			assets.append( asset );
			declFiles.insert( key );
		}
	}

	for ( auto file = files.constBegin(); file != files.constEnd(); ++file ) {
		const QString suffix = QFileInfo( file.key() ).suffix();
		if ( declFiles.contains( file.key() ) || IsHiddenFile( suffix ) ) {
			continue;
		}
		asset_t asset;
		asset.name = QFileInfo( file->file ).fileName();
		asset.kind = ASSET_OTHER;
		asset.type = "File";
		asset.root = file->root;
		asset.file = file->file;
		asset.path = file->path;
		asset.line = 0;
		for ( const fileKind_t &kind : fileKinds ) {
			if ( suffix == kind.extension ) {
				asset.kind = kind.kind;
				asset.type = kind.type;
				break;
			}
		}
		assets.append( asset );
	}

	std::sort( assets.begin(), assets.end(), []( const asset_t &a, const asset_t &b ) {
		const int order = QString::compare( a.name, b.name, Qt::CaseInsensitive );
		return order != 0 ? order < 0 : a.Key() < b.Key();
	} );
}

/*
================
idAssetList::Refresh
================
*/
bool idAssetList::Refresh() {
	fileTable_t				newFiles;
	const QSet<QString>		oldFolders[ NUM_ASSETROOTS ] = { folders[ 0 ], folders[ 1 ] };
	const bool				first = files.isEmpty();
	bool					changed = false;
	bool					scripts = false;

	FindFiles( newFiles );
	const auto compare = [&]( const fileTable_t &a, const fileTable_t &b ) {
		for ( auto file = a.constBegin(); file != a.constEnd(); ++file ) {
			const auto other = b.constFind( file.key() );
			if ( other == b.constEnd() || other->changed != file->changed || other->path != file->path ) {
				changed = true;
				scripts |= file.key().endsWith( ".as" );
			}
		}
	};
	compare( newFiles, files );
	compare( files, newFiles );
	if ( !changed && !first && oldFolders[ 0 ] == folders[ 0 ] && oldFolders[ 1 ] == folders[ 1 ] ) {
		return false;
	}

	files = newFiles;
	if ( changed && !first ) {
		editorEngine->Reload( scripts );
	}
	FindAssets();
	return true;
}

/*
================
idAssetList::Filter
================
*/
void idAssetList::Filter( const idAssetList &all, const std::function<bool( const asset_t &asset )> &fits ) {
	assets.clear();
	for ( QSet<QString> &set : folders ) {
		set.clear();
	}
	for ( const asset_t &asset : all.assets ) {
		if ( !fits( asset ) ) {
			continue;
		}
		assets.append( asset );
		for ( QString folder = asset.Folder(); !folder.isEmpty(); folder = folder.contains( '/' ) ? folder.section( '/', 0, -2 ) : QString() ) {
			folders[ asset.root ].insert( folder );
		}
	}
}

/*
================
idAssetList::Types
================
*/
QStringList idAssetList::Types() const {
	QSet<QString> types;

	for ( const asset_t &asset : assets ) {
		types.insert( asset.type );
	}
	QStringList list( types.begin(), types.end() );
	list.sort( Qt::CaseInsensitive );
	return list;
}
