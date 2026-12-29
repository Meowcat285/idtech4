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

#ifndef __DECLDOCUMENT_H__
#define __DECLDOCUMENT_H__

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtGui/QUndoStack>

#include <functional>
#include <vector>

#include "tools/editor/AssetList.h"

/*
===============================================================================

	A decl that is open in the editor.

	The document is its text. Changing a value only replaces that part of the
	text, so comments, the order of the keys and keys that no type describes stay
	as they are, and every step can be undone by going back to the text before.

===============================================================================
*/

typedef struct docValue_s {
	QString					key;
	QString					value;
	int						start;				// positions in the text, in bytes
	int						valueStart;			// the same as the end if there is no value
	int						end;
} docValue_t;

typedef struct docBlock_s {
	QString					type;
	QString					name;
	int						start;
	int						bodyStart;			// after the opening brace
	int						end;				// after the closing one
	QList<docValue_t>		values;
	std::vector<docBlock_s>	blocks;

							// index of the next value with this key after a start, or -1
	int						Find( const QString &key, int after = -1 ) const;
} docBlock_t;

// the way from the decl to a block inside it, by the index in each one
typedef QList<int> blockPath_t;

typedef enum {
	SAVE_OK,
	SAVE_FAILED,
	SAVE_CONFLICT				// the decl isn't what it was when it was opened
} saveResult_t;

class idDeclDocument {
public:
	explicit				idDeclDocument( const asset_t &declAsset );

							// returns false if the decl doesn't exist anymore
	bool					Load();
							// for a text that isn't in a file of its own, together with onEdit
	void					LoadText( const QByteArray &newText ) { ChangeText( newText ); }
							// Loads it again if another program changed it. Changes that aren't saved stay
	void					CheckFile( const asset_t *newAsset );
							// Writes it into the project, also if it comes from the engine. After a conflict, force
							// replaces what is in the file now
	saveResult_t			Save( const QString &projectContent, bool force, QString &error );
							// see idAssetEditor::SaveCopy
	bool					SaveCopy( const QString &folder, QString &error ) const;
	bool					IsModified() const { return !undo.isClean(); }

	const asset_t &			Asset() const { return asset; }
	const QByteArray &		Text() const { return text; }
							// typing in the text merges into one step
	void					SetText( const QByteArray &newText, const QString &action, bool typing = false );

							// The blocks are only valid if there is no error
	const QString &			Error() const { return error; }
	const docBlock_t &		Root() const { return root; }
	const docBlock_t *		Block( const blockPath_t &path ) const;
							// the types of the blocks on the way, like "column/text"
	QString					TypePath( const blockPath_t &path ) const;

	void					SetValue( const blockPath_t &path, int index, const QString &value );
							// comes after the last one with this key, or after the last value
	void					AddValue( const blockPath_t &path, const QString &key, const QString &value );
	void					RemoveValue( const blockPath_t &path, int index );
	void					AddBlock( const blockPath_t &path, const QString &type, const QString &name );
							// a block as text, which gets a place after everything else
	QByteArray				BlockText( const blockPath_t &path ) const;
	void					PasteBlock( const blockPath_t &path, const QByteArray &blockText );
	void					RemoveBlock( const blockPath_t &path );
	void					DuplicateBlock( const blockPath_t &path );
	void					RenameBlock( const blockPath_t &path, const QString &name );
							// changes places with the block before or after it. Returns false if there is none
	bool					MoveBlock( const blockPath_t &path, int direction );
							// Some blocks or values of a block change places: what is at places[ order[ i ] ] goes to places[ i ].
							// Blocks take the comments above them along, and values only leave their key
	void					ReorderBlocks( const blockPath_t &path, const QList<int> &places, const QList<int> &order );
	void					ReorderValues( const blockPath_t &path, const QList<int> &places, const QList<int> &order );

	QUndoStack				undo;
	QUndoStack *			steps;				// what groups several changes. This is another one if onEdit puts them there
							// the text has changed
	std::function<void()>	onChanged;
							// Changes go here instead of into the text and its undo, for one that belongs to something else
	std::function<void( const QByteArray &newText, const QString &action )>	onEdit;

private:
	friend class idDeclCommand;

	asset_t					asset;
	QByteArray				fileText;			// what is in the file, with the empty lines before the decl
	QByteArray				text;
	QString					error;
	docBlock_t				root;

	void					ChangeText( const QByteArray &newText );
	QByteArray				ToFileText() const;
	static QByteArray		FromFileText( const QByteArray &source );

	int						LineStart( int position ) const;
	int						LineEnd( int position ) const;
	bool					IsLineEmpty( int from, int to ) const;
	QByteArray				Indent( int position ) const;
	int						WordEnd( int start ) const;
	int						Column( int position ) const;
	QByteArray				RemoveRange( int start, int end ) const;
	QByteArray				InsertLine( const docBlock_t &block, int after, const QByteArray &line ) const;
	QByteArray				ItemIndent( const docBlock_t &block ) const;
	int						WithComments( int start ) const;
	void					AppendBlock( const docBlock_t &block, QByteArray line, const QString &action );
};

#endif /* !__DECLDOCUMENT_H__ */
