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
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>

#include <algorithm>

#include "tools/editor/AssetReferences.h"
#include "tools/editor/DeclEditor.h"
#include "tools/editor/EditorEngine.h"

typedef enum {
	TEXT_PLAIN,
	TEXT_QUOTED,
	TEXT_COMMENT
} textState_t;

/*
================
ReadFile
================
*/
static bool ReadFile( const QString &path, QByteArray &text ) {
	QFile file( path );

	if ( !file.open( QIODevice::ReadOnly ) ) {
		return false;
	}
	text = file.readAll();
	return true;
}

/*
================
WriteFile

The old file stays until the new one is complete
================
*/
static bool WriteFile( const QString &path, const QByteArray &text, QString &error ) {
	QSaveFile file( path );

	if ( !file.open( QIODevice::WriteOnly ) || file.write( text ) != text.size() || !file.commit() ) {
		error = QString( "%1: %2" ).arg( QDir::toNativeSeparators( path ), file.errorString() );
		return false;
	}
	return true;
}

/*
================
FindStates

What each character of a text is a part of
================
*/
static QByteArray FindStates( const QByteArray &text ) {
	QByteArray	states( text.size(), TEXT_PLAIN );
	int			i = 0;

	while ( i < text.size() ) {
		int			end = i + 1;
		textState_t	state = TEXT_PLAIN;
		const char	next = end < text.size() ? text[ end ] : '\0';

		if ( text[ i ] == '"' ) {
			state = TEXT_QUOTED;
			while ( end < text.size() && text[ end ] != '"' && text[ end ] != '\n' ) {
				end += text[ end ] == '\\' ? 2 : 1;
			}
			end++;
		} else if ( text[ i ] == '/' && next == '/' ) {
			state = TEXT_COMMENT;
			end = text.indexOf( '\n', i );
		} else if ( text[ i ] == '/' && next == '*' ) {
			state = TEXT_COMMENT;
			end = text.indexOf( "*/", i + 2 );
			end = end < 0 ? end : end + 2;
		}
		if ( end < 0 || end > text.size() ) {
			end = text.size();
		}
		for ( ; i < end; i++ ) {
			states[ i ] = (char)state;
		}
	}
	return states;
}

/*
================
IsNameChar
================
*/
static bool IsNameChar( char c ) {
	return isalnum( (unsigned char)c ) || c == '_' || c == '/' || c == '\\' || c == '.' || c == '-';
}

/*
================
FindWord

Position of the next place with exactly this name, or -1. Both texts have to be in lower case
================
*/
static int FindWord( const QByteArray &lowerText, const QByteArray &lowerWord, int start ) {
	for ( int i = lowerText.indexOf( lowerWord, start ); i >= 0; i = lowerText.indexOf( lowerWord, i + 1 ) ) {
		const int end = i + lowerWord.size();
		if ( ( i == 0 || !IsNameChar( lowerText[ i - 1 ] ) ) && ( end == lowerText.size() || !IsNameChar( lowerText[ end ] ) ) ) {
			return i;
		}
	}
	return -1;
}

/*
================
IsLevelFile

Levels and prefabs have the same format
================
*/
static bool IsLevelFile( const QString &file ) {
	return file.endsWith( ".level", Qt::CaseInsensitive ) || file.endsWith( ".prefab", Qt::CaseInsensitive );
}

/*
================
WithoutExtension
================
*/
static QString WithoutExtension( const QString &file ) {
	const int dot = file.lastIndexOf( '.' );
	return dot > file.lastIndexOf( '/' ) ? file.left( dot ) : file;
}

/*
================
MapName

The engine leaves out the folder of maps
================
*/
static QString MapName( const QString &file ) {
	const QString name = WithoutExtension( file );
	return name.startsWith( "maps/", Qt::CaseInsensitive ) ? name.mid( 5 ) : name;
}

/*
================
idAssetReferences::idAssetReferences
================
*/
idAssetReferences::idAssetReferences( const idAssetList &assetList, const QString &projectContent, const QString &projectFile ) : assets( assetList ), content( projectContent ), project( projectFile ) {
	trash = []( const QString &path ) { return QFile::moveToTrash( path ); };
}

/*
================
idAssetReferences::EditableName
================
*/
QString idAssetReferences::EditableName( const asset_t &asset ) {
	return asset.kind == ASSET_DECL ? asset.name : WithoutExtension( asset.file );
}

/*
================
idAssetReferences::FindInFile
================
*/
void idAssetReferences::FindInFile( const asset_t &asset, const QString &file, const QString &path, const QList<asset_t> &inFile, QList<assetUse_t> &uses ) const {
	QByteArray	text;
	QStringList	names( asset.kind == ASSET_DECL ? asset.name : asset.file );
	const bool	isMap = IsLevelFile( file );
	const bool	isPrefab = asset.file.endsWith( ".prefab", Qt::CaseInsensitive );
	const bool	isScript = file.endsWith( ".as", Qt::CaseInsensitive );

	if ( !ReadFile( path, text ) ) {
		return;
	}
	if ( asset.kind == ASSET_IMAGE || asset.kind == ASSET_AUDIO || isPrefab ) {
		names.append( WithoutExtension( asset.file ) );
	} else if ( asset.kind == ASSET_MAP ) {
		names.append( MapName( asset.file ) );
	}

	const QByteArray	lowerText = text.toLower();
	QByteArray			states;
	QList<int>			lines;					// where they start

	for ( int n = 0; n < names.size(); n++ ) {
		const QByteArray name = names[ n ].toUtf8();
		for ( int i = FindWord( lowerText, name.toLower(), 0 ); i >= 0; i = FindWord( lowerText, name.toLower(), i + 1 ) ) {
			if ( states.isEmpty() ) {
				states = FindStates( text );
				lines.append( 0 );
				for ( int j = text.indexOf( '\n' ); j >= 0; j = text.indexOf( '\n', j + 1 ) ) {
					lines.append( j + 1 );
				}
			}
			if ( states[ i ] == TEXT_COMMENT || ( isScript && states[ i ] != TEXT_QUOTED ) ) {
				continue;
			}
			const int	line = std::upper_bound( lines.begin(), lines.end(), i ) - lines.begin();
			const int	lineStart = lines[ line - 1 ];
			const int	lineEnd = line < lines.size() ? lines[ line ] : text.size();

			// the last decl that starts before it
			const asset_t *owner = NULL;
			for ( const asset_t &other : inFile ) {
				if ( other.line <= line && ( !owner || other.line >= owner->line ) ) {
					owner = &other;
				}
			}
			if ( owner && owner->kind == ASSET_DECL ) {
				// its own type and name
				const int brace = text.indexOf( '{', lines[ qMax( 1, owner->line ) - 1 ] );
				if ( i < brace ) {
					continue;
				}
			}
			const bool inMaterial = owner && owner->type == "material";
			// a material usually has the same name as its image, so only materials use images without the extension
			if ( ( asset.type == "material" && inMaterial ) || ( asset.kind == ASSET_IMAGE && n > 0 && !inMaterial ) ) {
				continue;
			}
			const QByteArray lineText = text.mid( lineStart, lineEnd - lineStart ).trimmed();
			// the project can have the same name as its map, and in decls a short name is hardly ever a map
			if ( asset.kind == ASSET_MAP && n > 0 && ( path == project ? !lineText.startsWith( "\"startMap\"" ) : ( owner && owner->kind == ASSET_DECL ) || isMap ) ) {
				continue;
			}
			// levels place a prefab without the extension
			if ( isPrefab && n > 0 && !( isMap && lineText.startsWith( "source" ) ) ) {
				continue;
			}
			// names of entities in a level
			if ( isMap && ( lineText.endsWith( '{' ) || lineText.startsWith( "target" ) || lineText.startsWith( "bind" ) ) ) {
				continue;
			}

			assetUse_t use;
			use.asset = owner ? *owner : asset_t();
			use.file = file;
			use.path = path;
			use.line = line;
			use.text = QString::fromUtf8( lineText );
			use.position = i;
			use.word = text.mid( i, name.size() );
			use.hasExtension = ( n == 0 );
			// a path is hardly ever a part of a sentence
			use.isSure = states[ i ] != TEXT_QUOTED || name.contains( '/' ) || ( text[ i - 1 ] == '"' && i + name.size() < text.size() && text[ i + name.size() ] == '"' );
			uses.append( use );
		}
	}
}

/*
================
idAssetReferences::Find
================
*/
QList<assetUse_t> idAssetReferences::Find( const asset_t &asset ) const {
	QMap<QString, QList<asset_t>>	files;			// sorted, so that the list is always the same
	QList<assetUse_t>				uses;

	for ( int i = 0; i < assets.Num(); i++ ) {
		switch ( assets[ i ].kind ) {
			case ASSET_DECL:
			case ASSET_MAP:
			case ASSET_SCRIPT:
			case ASSET_GUI:
			case ASSET_TEXT:
				files[ assets[ i ].path ].append( assets[ i ] );
				break;
			default:
				break;
		}
	}
	for ( auto file = files.constBegin(); file != files.constEnd(); ++file ) {
		FindInFile( asset, file.value().first().file, file.key(), file.value(), uses );
	}
	if ( asset.kind == ASSET_MAP ) {
		FindInFile( asset, QFileInfo( project ).fileName(), project, QList<asset_t>(), uses );
	}
	return uses;
}

/*
================
idAssetReferences::IsAlone
================
*/
bool idAssetReferences::IsAlone( const asset_t &asset ) const {
	int count = 0;

	for ( int i = 0; i < assets.Num(); i++ ) {
		count += assets[ i ].path == asset.path;
	}
	return count == 1;
}

/*
================
idAssetReferences::NewFile
================
*/
QString idAssetReferences::NewFile( const asset_t &asset, const QString &newName ) const {
	const QString extension = asset.file.mid( WithoutExtension( asset.file ).size() );

	if ( asset.kind != ASSET_DECL ) {
		return newName + extension;
	}
	if ( !IsAlone( asset ) ) {
		return asset.file;
	}
	if ( asset.file == idDeclPanel::FileForDecl( asset.type, asset.name ) ) {
		return idDeclPanel::FileForDecl( asset.type, newName );
	}
	if ( QFileInfo( asset.file ).completeBaseName().compare( asset.name.section( '/', -1 ), Qt::CaseInsensitive ) == 0 ) {
		const QString folder = asset.Folder();
		return ( folder.isEmpty() ? QString() : folder + '/' ) + newName.section( '/', -1 ) + extension;
	}
	return asset.file;
}

/*
================
idAssetReferences::CheckName
================
*/
bool idAssetReferences::CheckName( const asset_t &asset, const QString &newName, QString &error ) const {
	static const QRegularExpression allowed( "\\A[A-Za-z0-9_][A-Za-z0-9_.\\-]*(/[A-Za-z0-9_][A-Za-z0-9_.\\-]*)*\\z" );

	if ( !allowed.match( newName ).hasMatch() ) {
		error = "A name can have letters, digits, and the characters _ - . and /";
		return false;
	}
	if ( newName == EditableName( asset ) ) {
		error = "That's the name it already has.";
		return false;
	}
	const bool sameLetters = newName.compare( EditableName( asset ), Qt::CaseInsensitive ) == 0;
	if ( asset.kind == ASSET_DECL && !sameLetters && editorEngine->GetDeclText( asset.type.toUtf8(), newName.toUtf8() ) ) {
		error = QString( "There already is a %1 with the name %2." ).arg( asset.type, newName );
		return false;
	}
	const QString file = NewFile( asset, newName );
	if ( file.compare( asset.file, Qt::CaseInsensitive ) != 0 && QFile::exists( content + '/' + file ) ) {
		error = QString( "The file %1 already exists." ).arg( file );
		return false;
	}
	if ( asset.kind == ASSET_MAP && !sameLetters && QFile::exists( content + '/' + WithoutExtension( file ) ) ) {
		error = QString( "The folder %1 already exists." ).arg( WithoutExtension( file ) );
		return false;
	}
	if ( asset.kind != ASSET_DECL && file.section( '/', 0, 0 ).compare( asset.file.section( '/', 0, 0 ), Qt::CaseInsensitive ) != 0 ) {
		error = QString( "The engine only finds this kind of file in the folder %1." ).arg( asset.file.section( '/', 0, 0 ) );
		return false;
	}
	if ( asset.file.endsWith( ".gltf", Qt::CaseInsensitive ) && QFileInfo( file ).path() != QFileInfo( asset.file ).path() ) {
		error = "A .gltf file has to stay in its folder, because it uses other files beside it.";
		return false;
	}
	return true;
}

/*
================
idAssetReferences::CompiledFiles

What the map compiler has made from a map
================
*/
QStringList idAssetReferences::CompiledFiles( const asset_t &asset ) {
	QStringList files;

	if ( asset.kind == ASSET_MAP ) {
		const QFileInfo info( asset.path );
		const QString	base = info.completeBaseName() + '.';
		for ( const QFileInfo &other : info.dir().entryInfoList( QDir::Files ) ) {
			const QString suffix = other.fileName().mid( base.size() ).toLower();
			if ( other.fileName().startsWith( base ) && ( suffix == "proc" || suffix == "cm" || suffix.startsWith( "nav_" ) ) ) {
				files.append( other.filePath() );
			}
		}
	}
	return files;
}

/*
================
idAssetReferences::Rename
================
*/
bool idAssetReferences::Rename( const asset_t &asset, const QString &newName, const QList<assetUse_t> &uses, QString &error ) {
	typedef struct change_s {
		int			position;
		QByteArray	before;
		QByteArray	after;
	} change_t;
	QMap<QString, QList<change_t>>	changes;
	QMap<QString, QByteArray>		texts;
	const QString					newFile = NewFile( asset, newName );
	const QString					newPath = content + '/' + newFile;

	if ( !CanChange( asset ) || !CheckName( asset, newName, error ) ) {
		return false;
	}
	for ( const assetUse_t &use : uses ) {
		QString after = asset.kind == ASSET_DECL ? newName : newFile;
		if ( !use.hasExtension ) {
			after = asset.kind == ASSET_MAP ? MapName( newFile ) : newName;
		}
		if ( use.asset.root != ROOT_PROJECT && use.path != project ) {
			error = QString( "%1 belongs to the engine." ).arg( use.file );
			return false;
		}
		changes[ use.path ].append( { use.position, use.word, after.toUtf8() } );
	}

	if ( asset.kind == ASSET_DECL ) {
		// the name behind the type, which comes before the first brace
		QByteArray text;
		if ( !ReadFile( asset.path, text ) ) {
			error = QString( "%1 can't be read." ).arg( asset.file );
			return false;
		}
		const QByteArray	states = FindStates( text );
		const QByteArray	word = asset.name.toUtf8();
		int					start = 0;
		for ( int line = 1; line < asset.line && start >= 0; line++ ) {
			start = text.indexOf( '\n', start ) + 1;
		}
		const int	brace = text.indexOf( '{', start );
		int			position = -1;
		// the last one, because the type can have the same name
		for ( int i = FindWord( text.toLower(), word.toLower(), start ); i >= 0 && i < brace; i = FindWord( text.toLower(), word.toLower(), i + 1 ) ) {
			if ( states[ i ] != TEXT_COMMENT ) {
				position = i;
			}
		}
		if ( position < 0 ) {
			error = QString( "%1 has changed in the meantime." ).arg( asset.file );
			return false;
		}
		changes[ asset.path ].append( { position, text.mid( position, word.size() ), newName.toUtf8() } );
	}

	const QString	oldFolder = WithoutExtension( asset.file ) + '/';
	const bool		movesFolder = asset.kind == ASSET_MAP && newFile != asset.file && QFileInfo( content + '/' + oldFolder ).isDir();
	if ( movesFolder ) {
		// the prefabs of the level move with it, and other files can have them too
		const QByteArray word = oldFolder.toLower().toUtf8();
		for ( int i = 0; i < assets.Num(); i++ ) {
			QByteArray text;
			if ( !IsLevelFile( assets[ i ].file ) || !ReadFile( assets[ i ].path, text ) ) {
				continue;
			}
			const QByteArray lowerText = text.toLower();
			const QByteArray states = FindStates( text );
			for ( int j = lowerText.indexOf( word ); j >= 0; j = lowerText.indexOf( word, j + 1 ) ) {
				if ( states[ j ] != TEXT_COMMENT && ( j == 0 || !IsNameChar( text[ j - 1 ] ) ) ) {
					if ( !CanChange( assets[ i ] ) ) {
						error = QString( "%1 belongs to the engine." ).arg( assets[ i ].file );
						return false;
					}
					changes[ assets[ i ].path ].append( { j, text.mid( j, word.size() ), ( WithoutExtension( newFile ) + '/' ).toUtf8() } );
				}
			}
		}
	}

	// everything is prepared before the first file is written
	for ( auto file = changes.begin(); file != changes.end(); ++file ) {
		QByteArray text;
		if ( !ReadFile( file.key(), text ) || !QFileInfo( file.key() ).isWritable() ) {
			error = QString( "%1 can't be changed." ).arg( QDir::toNativeSeparators( file.key() ) );
			return false;
		}
		std::sort( file->begin(), file->end(), []( const change_t &a, const change_t &b ) { return a.position > b.position; } );
		for ( const change_t &change : *file ) {
			if ( text.mid( change.position, change.before.size() ) != change.before ) {
				error = QString( "%1 has changed in the meantime." ).arg( QDir::toNativeSeparators( file.key() ) );
				return false;
			}
			text.replace( change.position, change.before.size(), change.after );
		}
		texts[ file.key() ] = text;
	}

	// a file that can't be moved is the most likely problem, so that comes first
	const QStringList compiled = CompiledFiles( asset );
	if ( newFile != asset.file ) {
		QDir().mkpath( QFileInfo( newPath ).path() );
		if ( !QFile::rename( asset.path, newPath ) ) {
			error = QString( "%1 can't be renamed to %2." ).arg( asset.file, newFile );
			return false;
		}
		const int base = WithoutExtension( asset.path ).size();
		for ( const QString &file : compiled ) {
			const QString target = WithoutExtension( newPath ) + file.mid( base );
			QFile::remove( target );
			QFile::rename( file, target );
		}
		if ( movesFolder && !QDir().rename( WithoutExtension( asset.path ), WithoutExtension( newPath ) ) ) {
			error = QString( "The folder with the prefabs of %1 can't be renamed." ).arg( asset.file );
			return false;
		}
	}
	for ( auto file = texts.constBegin(); file != texts.constEnd(); ++file ) {
		QString path = file.key() == asset.path ? newPath : file.key();
		if ( movesFolder && path.startsWith( WithoutExtension( asset.path ) + '/' ) ) {
			// a prefab of the level, which has moved with it
			path = WithoutExtension( newPath ) + path.mid( WithoutExtension( asset.path ).size() );
		}
		if ( !WriteFile( path, file.value(), error ) ) {
			return false;
		}
	}

	const QDir contentDir( content );
	for ( auto file = texts.constBegin(); file != texts.constEnd(); ++file ) {
		if ( file.key() != project ) {
			editorEngine->ReloadDeclFile( contentDir.relativeFilePath( file.key() == asset.path ? newPath : file.key() ).toUtf8() );
		}
	}
	return true;
}

/*
================
idAssetReferences::Delete
================
*/
bool idAssetReferences::Delete( const asset_t &asset, QString &error ) {
	if ( !CanChange( asset ) ) {
		error = QString( "%1 belongs to the engine." ).arg( asset.file );
		return false;
	}
	if ( asset.kind == ASSET_DECL && !IsAlone( asset ) ) {
		const char *	source = editorEngine->GetDeclText( asset.type.toUtf8(), asset.name.toUtf8() );
		const QByteArray old = source ? source : "";
		QByteArray		text;
		const int		position = ReadFile( asset.path, text ) && !old.isEmpty() ? text.indexOf( old ) : -1;
		if ( position < 0 ) {
			error = QString( "%1 has changed in the meantime." ).arg( asset.file );
			return false;
		}
		text.remove( position, old.size() );
		// the first one in a file has no empty line before it
		while ( position == 0 && !text.isEmpty() && isspace( (unsigned char)text[ 0 ] ) ) {
			text.remove( 0, 1 );
		}
		if ( !WriteFile( asset.path, text, error ) ) {
			return false;
		}
		editorEngine->ReloadDeclFile( asset.file.toUtf8() );
		return true;
	}
	const QStringList compiled = CompiledFiles( asset );
	if ( !trash( asset.path ) ) {
		error = QString( "%1 can't be moved to the trash." ).arg( asset.file );
		return false;
	}
	for ( const QString &file : compiled ) {
		trash( file );
	}
	return true;
}
