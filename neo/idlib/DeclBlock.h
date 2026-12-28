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

#ifndef __DECLBLOCK_H__
#define __DECLBLOCK_H__

#include "idlib/Fields.h"

class idLexer;

/*
===============================================================================

	Decl blocks

	The text format that the decl types share. A block holds keys with values
	and other blocks, and both keep their order:

		particle sparks {
			depthHack		0.5
			stage "smoke" {
				material	textures/particles/smoke
				offset		0 0 8
			}
		}

	There is one key on each line and the rest of the line is its value. A key
	that is there more than once is a list. A block has a type and can have a
	name. The values are text like in an idDict, and the field list for the type
	of a block describes its keys.

===============================================================================
*/

typedef struct declValue_s {
	idStr					key;
	idStr					value;
	int						line;

							// where it is in the text of the decl, for tools that change only a part of it
	int						start;
	int						valueStart;		// the same as the end if there is no value
	int						end;
} declValue_t;

// describes which keys and blocks a decl type has
class idDeclFormat {
public:
	virtual					~idDeclFormat( void ) {}

							// adds the fields of a type of block, "" is the decl itself. Blocks inside of other ones
							// have the types of all of them, like "column/text"
							// returns false if there is no such block
	virtual bool			GetBlockFields( const char *blockType, idFieldList &fields ) const { return false; }
							// adds the types of the blocks that can be inside this one
	virtual void			GetBlockTypes( const char *blockType, idStrList &types ) const {}
};

class idDeclBlock {
public:
							idDeclBlock( void );
							~idDeclBlock( void );

	void					Clear( void );

							// parses what follows the opening brace, up to and with the closing one
							// returns false after a warning if the text isn't valid
	bool					Parse( idLexer &src );
							// parses the text of a decl, which starts with its type and name or with the opening brace
	bool					ParseDecl( const char *text, int textLength, const char *fileName, int lineNum );
							// prints a warning for every key and block that the format doesn't have
							// returns false if there were any
	bool					Check( const idDeclFormat &format, const char *fileName ) const;
							// appends the text of the block
	void					Write( idStr &text, int indent = 0 ) const;
							// appends a key, a name or a value, with quotes if it needs them
	static void				AppendWord( idStr &text, const char *word, bool isValue );

	const char *			GetType( void ) const { return type; }
	const char *			GetName( void ) const { return name; }
	int						GetLine( void ) const { return line; }
							// Where it is in the text of the decl: the type, what follows the opening brace, and
							// what follows the closing one
	int						GetStart( void ) const { return start; }
	int						GetBodyStart( void ) const { return bodyStart; }
	int						GetEnd( void ) const { return end; }
	void					SetType( const char *newType ) { type = newType; }
	void					SetName( const char *newName ) { name = newName; }

	int						NumValues( void ) const { return values.Num(); }
	const declValue_t &		GetValue( int index ) const { return values[ index ]; }
							// returns the index of the next value with this key after start, or -1
	int						FindValue( const char *key, int start = -1 ) const;
	void					AddValue( const char *key, const char *value );
							// changes the first value with this key or adds one
	void					SetValue( const char *key, const char *value );
	void					RemoveValue( int index ) { values.RemoveIndex( index ); }

	bool					HasKey( const char *key ) const { return FindValue( key ) != -1; }
	const char *			GetString( const char *key, const char *defaultValue = "" ) const;
	float					GetFloat( const char *key, float defaultValue = 0.0f ) const;
	int						GetInt( const char *key, int defaultValue = 0 ) const;
							// a key without a value is true
	bool					GetBool( const char *key, bool defaultValue = false ) const;
							// returns the number of values that are there, the others are left alone
	int						GetFloats( const char *key, float *floats, int maxFloats ) const;
							// sets the variables of a class that have a KEY, see idlib/ReflectionMarks.h
	void					SetMembers( const char *className, void *object, const char *fileName = NULL ) const;

	int						NumBlocks( void ) const { return blocks.Num(); }
	const idDeclBlock &		GetBlock( int index ) const { return *blocks[ index ]; }
	idDeclBlock &			GetBlock( int index ) { return *blocks[ index ]; }
	idDeclBlock &			AddBlock( const char *type, const char *name );
	void					RemoveBlock( int index );

private:
	idStr					type;
	idStr					name;
	int						line;
	int						start;
	int						bodyStart;
	int						end;
	idList<declValue_t>		values;
	idList<idDeclBlock *>	blocks;

							// blocks own the ones inside them
							idDeclBlock( const idDeclBlock & );
	void					operator=( const idDeclBlock & );

	bool					CheckBlock( const idDeclFormat &format, const char *path, const char *fileName ) const;
	static bool				NeedsQuotes( const char *text );
};

#endif /* !__DECLBLOCK_H__ */
