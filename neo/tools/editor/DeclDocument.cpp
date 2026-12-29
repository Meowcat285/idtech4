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
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QStringDecoder>

#include "tools/editor/DeclDocument.h"
#include "tools/editor/EditorEngine.h"

// typing after a longer pause is another step
static const int TYPING_PAUSE	= 1500;
static const int TAB_WIDTH		= 4;

/*
===============================================================================

	idDeclCommand

===============================================================================
*/

class idDeclCommand : public QUndoCommand {
public:
							idDeclCommand( idDeclDocument &doc, const QByteArray &newText, const QString &action, bool isTyping ) :
								QUndoCommand( action ), document( doc ), before( doc.text ), after( newText ), typing( isTyping ) { time.start(); }

	virtual void			undo() override { document.ChangeText( before ); }
	virtual void			redo() override { document.ChangeText( after ); }
	virtual int				id() const override { return typing ? 1 : -1; }

	virtual bool			mergeWith( const QUndoCommand *other ) override {
								const idDeclCommand *next = static_cast<const idDeclCommand *>( other );
								if ( time.elapsed() > TYPING_PAUSE ) {
									return false;
								}
								after = next->after;
								time.restart();
								return true;
							}

private:
	idDeclDocument &		document;
	QByteArray				before;
	QByteArray				after;
	bool					typing;
	QElapsedTimer			time;
};

/*
===============================================================================

	idBlockBuilder

===============================================================================
*/

class idBlockBuilder : public idDeclVisitor {
public:
	docBlock_t				root;

	virtual void			BeginBlock( const char *type, const char *name, int start, int bodyStart, int end ) override {
								docBlock_t block;
								block.type = QString::fromUtf8( type );
								block.name = QString::fromUtf8( name );
								block.start = start;
								block.bodyStart = bodyStart;
								block.end = end;
								stack.push_back( block );
							}
	virtual void			EndBlock() override {
								const docBlock_t block = stack.back();
								stack.pop_back();
								if ( stack.empty() ) {
									root = block;
								} else {
									stack.back().blocks.push_back( block );
								}
							}
	virtual void			Value( const char *key, const char *value, int start, int valueStart, int end ) override {
								stack.back().values.append( { QString::fromUtf8( key ), QString::fromUtf8( value ), start, valueStart, end } );
							}

private:
	std::vector<docBlock_t>	stack;
};

/*
================
docBlock_t::Find
================
*/
int docBlock_t::Find( const QString &key, int after ) const {
	for ( int i = after + 1; i < values.size(); i++ ) {
		if ( values[ i ].key.compare( key, Qt::CaseInsensitive ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
===============================================================================

	idDeclDocument

===============================================================================
*/

/*
================
idDeclDocument::idDeclDocument
================
*/
idDeclDocument::idDeclDocument( const asset_t &declAsset ) : steps( &undo ), asset( declAsset ) {
}

/*
================
idDeclDocument::FromFileText
================
*/
QByteArray idDeclDocument::FromFileText( const QByteArray &source ) {
	QByteArray		result = source;
	QStringDecoder	decoder( QStringDecoder::Utf8 );

	// old files can have another encoding, but everything in the editor is UTF-8
	const QString decoded = decoder( source );
	if ( decoder.hasError() ) {
		result = QString::fromLatin1( source ).toUtf8();
	}
	result.replace( "\r\n", "\n" );
	int start = 0;
	while ( start < result.size() && isspace( (unsigned char)result[ start ] ) ) {
		start++;
	}
	return result.mid( start );
}

/*
================
idDeclDocument::ToFileText
================
*/
QByteArray idDeclDocument::ToFileText() const {
	QByteArray	result = text.trimmed();
	int			start = 0;

	if ( fileText.contains( "\r\n" ) ) {
		result.replace( "\n", "\r\n" );
	}
	while ( start < fileText.size() && isspace( (unsigned char)fileText[ start ] ) ) {
		start++;
	}
	return fileText.left( start ) + result;
}

/*
================
idDeclDocument::Load
================
*/
bool idDeclDocument::Load() {
	const char *source = editorEngine->GetDeclText( asset.type.toUtf8(), asset.name.toUtf8() );
	if ( !source ) {
		return false;
	}
	fileText = source;
	undo.clear();
	ChangeText( FromFileText( fileText ) );
	return true;
}

/*
================
idDeclDocument::CheckFile
================
*/
void idDeclDocument::CheckFile( const asset_t *newAsset ) {
	if ( !newAsset ) {
		return;
	}
	asset = *newAsset;
	const char *source = editorEngine->GetDeclText( asset.type.toUtf8(), asset.name.toUtf8() );
	if ( source && fileText != source && !IsModified() ) {
		Load();
	}
}

/*
================
idDeclDocument::Save
================
*/
saveResult_t idDeclDocument::Save( const QString &projectContent, bool force, QString &saveError ) {
	const QByteArray	type = asset.type.toUtf8();
	const QByteArray	name = asset.name.toUtf8();
	const QString		target = projectContent + '/' + asset.file;
	QByteArray			content;
	QByteArray			old = fileText;

	// a missing brace would also break the other decls in the file
	if ( !editorEngine->CheckDeclText( type, name, text ) ) {
		saveError = QString::fromUtf8( editorEngine->GetError() );
		return SAVE_FAILED;
	}

	QFile source( asset.path );
	const bool exists = source.exists();
	if ( exists && !source.open( QIODevice::ReadOnly ) ) {
		saveError = source.errorString();
		return SAVE_FAILED;
	}
	content = source.isOpen() ? source.readAll() : QByteArray();
	source.close();

	int position = content.indexOf( old );
	if ( position < 0 ) {
		if ( !force ) {
			return SAVE_CONFLICT;
		}
		// the engine has read the new version by now
		const char *now = editorEngine->GetDeclText( type, name );
		old = now ? now : "";
		position = old.isEmpty() ? -1 : content.indexOf( old );
		if ( position < 0 ) {
			// it's gone from the file
			old.clear();
			position = content.size();
			if ( position > 0 && !content.endsWith( '\n' ) ) {
				content += '\n';
				position++;
			}
		}
	}

	const QByteArray newText = ToFileText();
	content.replace( position, old.size(), newText );
	if ( !content.endsWith( '\n' ) ) {
		content += '\n';
	}

	// the old file stays until the new one is complete
	QDir().mkpath( QFileInfo( target ).path() );
	QSaveFile file( target );
	if ( !file.open( QIODevice::WriteOnly ) || file.write( content ) != content.size() || !file.commit() ) {
		saveError = QString( "%1: %2" ).arg( QDir::toNativeSeparators( target ), file.errorString() );
		return SAVE_FAILED;
	}
	fileText = newText;
	asset.path = target;
	asset.root = ROOT_PROJECT;
	undo.setClean();
	editorEngine->ReloadDeclFile( asset.file.toUtf8() );
	return SAVE_OK;
}

/*
================
idDeclDocument::SaveCopy
================
*/
bool idDeclDocument::SaveCopy( const QString &folder, QString &saveError ) const {
	const QString target = folder + '/' + asset.file;

	// a missing brace would also break the other decls in the file
	if ( !editorEngine->CheckDeclText( asset.type.toUtf8(), asset.name.toUtf8(), text ) ) {
		saveError = QString::fromUtf8( editorEngine->GetError() );
		return false;
	}
	// another decl of the same file can be there already
	QFile source( QFile::exists( target ) ? target : asset.path );
	if ( !source.open( QIODevice::ReadOnly ) ) {
		saveError = source.errorString();
		return false;
	}
	QByteArray content = source.readAll();
	source.close();

	const int position = content.indexOf( fileText );
	if ( position < 0 ) {
		saveError = "It was changed by another program since it was opened here.";
		return false;
	}
	content.replace( position, fileText.size(), ToFileText() );

	QDir().mkpath( QFileInfo( target ).path() );
	QFile file( target );
	if ( !file.open( QIODevice::WriteOnly ) || file.write( content ) != content.size() ) {
		saveError = QString( "%1: %2" ).arg( QDir::toNativeSeparators( target ), file.errorString() );
		return false;
	}
	return true;
}

/*
================
idDeclDocument::SetText
================
*/
void idDeclDocument::SetText( const QByteArray &newText, const QString &action, bool typing ) {
	if ( newText == text ) {
		return;
	}
	if ( onEdit ) {
		onEdit( newText, action );
	} else {
		undo.push( new idDeclCommand( *this, newText, action, typing ) );
	}
}

/*
================
idDeclDocument::ChangeText
================
*/
void idDeclDocument::ChangeText( const QByteArray &newText ) {
	idBlockBuilder builder;

	text = newText;
	error.clear();
	if ( editorEngine->ParseDecl( asset.type.toUtf8(), text, builder ) ) {
		root = builder.root;
	} else {
		error = QString::fromUtf8( editorEngine->GetError() );
		root = docBlock_t();
	}
	if ( onChanged ) {
		onChanged();
	}
}

/*
================
idDeclDocument::Block
================
*/
const docBlock_t *idDeclDocument::Block( const blockPath_t &path ) const {
	const docBlock_t *block = &root;

	for ( const int index : path ) {
		if ( index < 0 || index >= (int)block->blocks.size() ) {
			return NULL;
		}
		block = &block->blocks[ index ];
	}
	return block;
}

/*
================
idDeclDocument::TypePath
================
*/
QString idDeclDocument::TypePath( const blockPath_t &path ) const {
	QStringList types;

	for ( int i = 1; i <= path.size(); i++ ) {
		const docBlock_t *block = Block( path.mid( 0, i ) );
		if ( block ) {
			types.append( block->type );
		}
	}
	return types.join( '/' );
}

/*
================
idDeclDocument::LineStart
================
*/
int idDeclDocument::LineStart( int position ) const {
	return position > 0 ? text.lastIndexOf( '\n', position - 1 ) + 1 : 0;
}

/*
================
idDeclDocument::LineEnd

The position of the line break
================
*/
int idDeclDocument::LineEnd( int position ) const {
	const int end = text.indexOf( '\n', position );
	return end < 0 ? text.size() : end;
}

/*
================
idDeclDocument::IsLineEmpty

True if there is nothing but spaces, or a comment up to the end of the line
================
*/
bool idDeclDocument::IsLineEmpty( int from, int to ) const {
	const QByteArray part = text.mid( from, to - from ).trimmed();
	return part.isEmpty() || part.startsWith( "//" ) || ( part.startsWith( "/*" ) && part.indexOf( "*/" ) == part.size() - 2 );
}

/*
================
idDeclDocument::Indent
================
*/
QByteArray idDeclDocument::Indent( int position ) const {
	const int start = LineStart( position );
	int end = start;

	while ( end < text.size() && ( text[ end ] == ' ' || text[ end ] == '\t' ) ) {
		end++;
	}
	return text.mid( start, end - start );
}

/*
================
idDeclDocument::WordEnd
================
*/
int idDeclDocument::WordEnd( int start ) const {
	if ( start < text.size() && text[ start ] == '"' ) {
		const int end = text.indexOf( '"', start + 1 );
		return end < 0 ? text.size() : end + 1;
	}
	int end = start;
	while ( end < text.size() && !isspace( (unsigned char)text[ end ] ) && text[ end ] != '{' ) {
		end++;
	}
	return end;
}

/*
================
idDeclDocument::Column
================
*/
int idDeclDocument::Column( int position ) const {
	int column = 0;

	for ( int i = LineStart( position ); i < position; i++ ) {
		column = ( text[ i ] == '\t' ) ? ( column / TAB_WIDTH + 1 ) * TAB_WIDTH : column + 1;
	}
	return column;
}

/*
================
idDeclDocument::RemoveRange

Removes the whole lines if nothing else is in them
================
*/
QByteArray idDeclDocument::RemoveRange( int start, int end ) const {
	const int lineStart = LineStart( start );
	const int lineEnd = LineEnd( end );
	QByteArray result = text;

	if ( text.mid( lineStart, start - lineStart ).trimmed().isEmpty() && IsLineEmpty( end, lineEnd ) ) {
		return result.remove( lineStart, lineEnd + 1 - lineStart );
	}
	return result.remove( start, end - start );
}

/*
================
idDeclDocument::ItemIndent
================
*/
QByteArray idDeclDocument::ItemIndent( const docBlock_t &block ) const {
	const int first = !block.values.isEmpty() ? block.values.first().start : !block.blocks.empty() ? block.blocks.front().start : -1;

	// if it isn't on the same line as the brace
	if ( first >= 0 && LineStart( first ) >= block.bodyStart ) {
		return Indent( first );
	}
	return Indent( block.start ) + '\t';
}

/*
================
idDeclDocument::InsertLine

Adds lines to a block after a position in it, which is the end of a value or a block, or where the body starts
================
*/
QByteArray idDeclDocument::InsertLine( const docBlock_t &block, int after, const QByteArray &line ) const {
	const int	lineEnd = LineEnd( after );
	QByteArray	result = text;

	// a comment behind it stays there
	if ( lineEnd < block.end && IsLineEmpty( after, lineEnd ) ) {
		return result.insert( lineEnd, '\n' + line );
	}
	// something follows in the same line, like the closing brace
	int next = after;
	while ( next < text.size() && ( text[ next ] == ' ' || text[ next ] == '\t' ) ) {
		next++;
	}
	const bool closing = ( next == block.end - 1 );
	return result.replace( after, next - after, '\n' + line + '\n' + ( closing ? Indent( block.start ) : ItemIndent( block ) ) );
}

/*
================
idDeclDocument::SetValue
================
*/
void idDeclDocument::SetValue( const blockPath_t &path, int index, const QString &value ) {
	const docBlock_t *block = Block( path );
	if ( !block || index < 0 || index >= block->values.size() || block->values[ index ].value == value ) {
		return;
	}
	const docValue_t &	old = block->values[ index ];
	// an empty value needs quotes in any case, so there the key tells more
	const bool			quoted = old.valueStart < old.end && text[ old.value.isEmpty() ? old.start : old.valueStart ] == '"';
	QByteArray			word = editorEngine->FormatWord( value.toUtf8(), true );
	QByteArray			result = text;

	if ( quoted && !word.startsWith( '"' ) ) {
		word = '"' + word + '"';
	}
	if ( old.valueStart == old.end ) {
		word.prepend( '\t' );
	}
	SetText( result.replace( old.valueStart, old.end - old.valueStart, word ), QString( "Change %1" ).arg( old.key ) );
}

/*
================
idDeclDocument::AddValue
================
*/
void idDeclDocument::AddValue( const blockPath_t &path, const QString &key, const QString &value ) {
	const docBlock_t *block = Block( path );
	if ( !block ) {
		return;
	}
	QByteArray	line = editorEngine->FormatWord( key.toUtf8(), false );
	QByteArray	word = editorEngine->FormatWord( value.toUtf8(), true );
	int			previous = block->values.size() - 1;
	int			after = block->bodyStart;

	for ( int i = block->Find( key ); i >= 0; i = block->Find( key, i ) ) {
		previous = i;
	}
	const QByteArray indent = ItemIndent( *block );
	if ( previous >= 0 ) {
		// it looks like the line before it
		const docValue_t &	sibling = block->values[ previous ];
		const int			keyEnd = WordEnd( sibling.start );

		after = sibling.end;
		if ( text[ sibling.start ] == '"' && !line.startsWith( '"' ) ) {
			line = '"' + line + '"';
		}
		if ( sibling.valueStart < sibling.end && text[ sibling.valueStart ] == '"' && !word.startsWith( '"' ) ) {
			word = '"' + word + '"';
		}
		if ( text.mid( keyEnd, sibling.valueStart - keyEnd ) == " " ) {
			line += ' ';
		} else {
			const int	target = Column( sibling.valueStart );
			int			column = Column( sibling.start ) + QString::fromUtf8( line ).size();
			do {
				line += '\t';
				column = ( column / TAB_WIDTH + 1 ) * TAB_WIDTH;
			} while ( column < target );
		}
	} else {
		line += '\t';
	}
	SetText( InsertLine( *block, after, indent + line + word ), QString( "Set %1" ).arg( key ) );
}

/*
================
idDeclDocument::RemoveValue
================
*/
void idDeclDocument::RemoveValue( const blockPath_t &path, int index ) {
	const docBlock_t *block = Block( path );
	if ( block && index >= 0 && index < block->values.size() ) {
		const docValue_t &value = block->values[ index ];
		SetText( RemoveRange( value.start, value.end ), QString( "Remove %1" ).arg( value.key ) );
	}
}

/*
================
idDeclDocument::AddBlock
================
*/
void idDeclDocument::AddBlock( const blockPath_t &path, const QString &type, const QString &name ) {
	const docBlock_t *block = Block( path );
	if ( !block ) {
		return;
	}
	const QByteArray	indent = ItemIndent( *block );
	QByteArray			line = indent + editorEngine->FormatWord( type.toUtf8(), false );

	if ( !name.isEmpty() ) {
		line += " \"" + QString( name ).replace( '"', '\'' ).toUtf8() + '"';
	}
	line += " {\n" + indent + '}';
	AppendBlock( *block, line, QString( "Add %1" ).arg( type ) );
}

/*
================
idDeclDocument::AppendBlock
================
*/
void idDeclDocument::AppendBlock( const docBlock_t &block, QByteArray line, const QString &action ) {
	int after = block.bodyStart;

	if ( !block.values.isEmpty() ) {
		after = block.values.last().end;
	}
	if ( !block.blocks.empty() ) {
		after = qMax( after, block.blocks.back().end );
	}
	if ( after != block.bodyStart ) {
		line.prepend( '\n' );
	}
	SetText( InsertLine( block, after, line ), action );
}

/*
================
idDeclDocument::BlockText
================
*/
QByteArray idDeclDocument::BlockText( const blockPath_t &path ) const {
	const docBlock_t *block = Block( path );
	return block ? text.mid( block->start, block->end - block->start ) : QByteArray();
}

/*
================
idDeclDocument::PasteBlock
================
*/
void idDeclDocument::PasteBlock( const blockPath_t &path, const QByteArray &blockText ) {
	const docBlock_t *block = Block( path );
	if ( block && !blockText.isEmpty() ) {
		AppendBlock( *block, ItemIndent( *block ) + blockText, "Paste" );
	}
}

/*
================
idDeclDocument::WithComments

Where the comments right above a line start, or the line itself
================
*/
int idDeclDocument::WithComments( int start ) const {
	int position = LineStart( start );

	while ( position > 0 ) {
		const int before = LineStart( position - 1 );
		if ( !text.mid( before, position - before ).trimmed().startsWith( "//" ) ) {
			break;
		}
		position = before;
	}
	return position;
}

/*
================
idDeclDocument::RemoveBlock
================
*/
void idDeclDocument::RemoveBlock( const blockPath_t &path ) {
	const docBlock_t *block = Block( path );
	if ( !block || path.isEmpty() ) {
		return;
	}
	int			start = block->start;
	const int	lineStart = LineStart( start );

	if ( text.mid( lineStart, start - lineStart ).trimmed().isEmpty() ) {
		start = WithComments( start );
		// and the empty line that separates it from what comes before
		if ( start > 0 && text.mid( LineStart( start - 1 ), start - LineStart( start - 1 ) ).trimmed().isEmpty() ) {
			start = LineStart( start - 1 );
		}
	}
	SetText( RemoveRange( start, block->end ), QString( "Remove %1" ).arg( block->type ) );
}

/*
================
idDeclDocument::DuplicateBlock
================
*/
void idDeclDocument::DuplicateBlock( const blockPath_t &path ) {
	const docBlock_t *block = Block( path );
	const docBlock_t *parent = path.isEmpty() ? NULL : Block( path.mid( 0, path.size() - 1 ) );
	if ( block && parent ) {
		const QByteArray copy = '\n' + Indent( block->start ) + text.mid( block->start, block->end - block->start );
		SetText( InsertLine( *parent, block->end, copy ), QString( "Duplicate %1" ).arg( block->type ) );
	}
}

/*
================
idDeclDocument::RenameBlock
================
*/
void idDeclDocument::RenameBlock( const blockPath_t &path, const QString &name ) {
	const docBlock_t *block = Block( path );
	if ( !block || path.isEmpty() || block->name == name ) {
		return;
	}
	const int	typeEnd = WordEnd( block->start );
	int			start = typeEnd;
	QByteArray	result = text;
	QByteArray	word;

	if ( !name.isEmpty() ) {
		word = " \"" + QString( name ).replace( '"', '\'' ).toUtf8() + '"';
	}
	while ( start < block->bodyStart && isspace( (unsigned char)text[ start ] ) ) {
		start++;
	}
	const int end = block->name.isEmpty() ? typeEnd : WordEnd( start );
	SetText( result.replace( typeEnd, end - typeEnd, word ), QString( "Rename %1" ).arg( block->type ) );
}

/*
================
idDeclDocument::MoveBlock
================
*/
bool idDeclDocument::MoveBlock( const blockPath_t &path, int direction ) {
	if ( path.isEmpty() ) {
		return false;
	}
	blockPath_t otherPath = path;
	otherPath.last() += direction;
	const docBlock_t *block = Block( path );
	const docBlock_t *other = Block( otherPath );
	if ( !block || !other ) {
		return false;
	}
	const docBlock_t *	first = direction < 0 ? other : block;
	const docBlock_t *	second = direction < 0 ? block : other;
	int					firstStart = first->start;
	int					secondStart = second->start;

	// comments above a block move with it, if the blocks have lines of their own
	if ( LineStart( second->start ) > first->end ) {
		firstStart = qMax( WithComments( first->start ), LineStart( first->start ) == LineStart( Block( path.mid( 0, path.size() - 1 ) )->bodyStart ) ? first->start : 0 );
		secondStart = WithComments( second->start );
	}
	const QByteArray a = text.mid( firstStart, first->end - firstStart );
	const QByteArray between = text.mid( first->end, secondStart - first->end );
	const QByteArray b = text.mid( secondStart, second->end - secondStart );
	QByteArray result = text;
	SetText( result.replace( firstStart, second->end - firstStart, b + between + a ), QString( "Move %1" ).arg( block->type ) );
	return true;
}

/*
================
idDeclDocument::ReorderBlocks
================
*/
void idDeclDocument::ReorderBlocks( const blockPath_t &path, const QList<int> &places, const QList<int> &order ) {
	const docBlock_t *	parent = Block( path );
	bool				ownLines = true;
	QList<int>			starts;
	QList<QByteArray>	pieces;

	if ( !parent || places.isEmpty() || places.size() != order.size() ) {
		return;
	}
	for ( const int place : places ) {
		const int start = parent->blocks[ place ].start;
		ownLines &= text.mid( LineStart( start ), start - LineStart( start ) ).trimmed().isEmpty();
	}
	for ( const int place : places ) {
		const docBlock_t &block = parent->blocks[ place ];
		starts.append( ownLines ? WithComments( block.start ) : block.start );
		pieces.append( text.mid( starts.last(), block.end - starts.last() ) );
	}
	// from the end, so that the places before stay where they are
	QByteArray result = text;
	for ( int i = places.size() - 1; i >= 0; i-- ) {
		result.replace( starts[ i ], pieces[ i ].size(), pieces[ order[ i ] ] );
	}
	SetText( result, QString( "Move %1" ).arg( parent->blocks[ places.first() ].type ) );
}

/*
================
idDeclDocument::ReorderValues
================
*/
void idDeclDocument::ReorderValues( const blockPath_t &path, const QList<int> &places, const QList<int> &order ) {
	const docBlock_t *parent = Block( path );

	if ( !parent || places.isEmpty() || places.size() != order.size() ) {
		return;
	}
	QByteArray result = text;
	for ( int i = places.size() - 1; i >= 0; i-- ) {
		const docValue_t &	to = parent->values[ places[ i ] ];
		const docValue_t &	from = parent->values[ places[ order[ i ] ] ];
		QByteArray			word = text.mid( from.valueStart, from.end - from.valueStart );

		if ( word.isEmpty() ) {
			word = "\"\"";
		}
		if ( to.valueStart == to.end ) {
			word.prepend( ' ' );
		}
		if ( order[ i ] != i ) {
			result.replace( to.valueStart, to.end - to.valueStart, word );
		}
	}
	SetText( result, QString( "Move %1" ).arg( parent->values[ places.first() ].key ) );
}
