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

#include "sys/platform.h"
#include "idlib/Lib.h"
#include "framework/Common.h"
#include "idlib/Lexer.h"
#include "idlib/Token.h"
#include "idlib/DeclBlock.h"
#include "idlib/Reflection.h"

/*
================
idDeclBlock::idDeclBlock
================
*/
idDeclBlock::idDeclBlock( void ) {
	line = start = bodyStart = end = 0;
}

/*
================
idDeclBlock::~idDeclBlock
================
*/
idDeclBlock::~idDeclBlock( void ) {
	Clear();
}

/*
================
idDeclBlock::Clear
================
*/
void idDeclBlock::Clear( void ) {
	type.Clear();
	name.Clear();
	line = start = bodyStart = end = 0;
	values.Clear();
	blocks.DeleteContents( true );
}

/*
================
idDeclBlock::Parse
================
*/
bool idDeclBlock::Parse( idLexer &src ) {
	idToken		token;
	idStr		key, value;
	int			keyLine, keyStart, valueStart, valueEnd, numWords;
	bool		opened, closed, lastQuoted;

	while( 1 ) {
		if ( !src.ReadToken( &token ) ) {
			src.Warning( "missing } for the block that starts in line %d", line );
			return false;
		}
		if ( token.type != TT_STRING && token == "}" ) {
			end = src.GetFileOffset();
			return true;
		}
		if ( token.type != TT_STRING && token == "{" ) {
			src.Warning( "block without a type" );
			return false;
		}

		key = token;
		keyLine = src.GetLineNum();
		keyStart = src.GetLastWhiteSpaceEnd();
		valueStart = -1;
		valueEnd = src.GetFileOffset();
		value.Clear();
		numWords = 0;
		opened = closed = false;
		lastQuoted = ( token.type == TT_STRING );

		// everything up to the end of the line belongs to the key
		while( src.ReadToken( &token ) ) {
			const bool quoted = ( token.type == TT_STRING );

			if ( !quoted && token == "{" && numWords <= 1 ) {
				// the brace can also be on the line after the type and name
				opened = true;
				break;
			}
			if ( token.linesCrossed ) {
				src.UnreadToken( &token );
				break;
			}
			if ( !quoted && token == "}" ) {
				closed = true;
				break;
			}
			if ( !quoted && token == "{" ) {
				src.Warning( "a block has a type and one name, but '%s %s' has more", key.c_str(), value.c_str() );
				return false;
			}

			// the lexer splits texts like -4 or a:b, which have no space in between
			if ( !quoted && !lastQuoted && !token.WhiteSpaceBeforeToken() ) {
				if ( numWords ) {
					value += token;
				} else {
					key += token;
				}
			} else {
				if ( numWords ) {
					value += " ";
				}
				if ( !numWords ) {
					valueStart = src.GetLastWhiteSpaceEnd();
				}
				value += token;
				numWords++;
			}
			valueEnd = src.GetFileOffset();
			lastQuoted = quoted;
		}

		if ( opened ) {
			idDeclBlock &block = AddBlock( key, value );
			block.line = keyLine;
			block.start = keyStart;
			block.bodyStart = src.GetFileOffset();
			if ( !block.Parse( src ) ) {
				return false;
			}
			continue;
		}

		AddValue( key, value );
		declValue_t &newValue = values[ values.Num() - 1 ];
		newValue.line		= keyLine;
		newValue.start		= keyStart;
		newValue.valueStart	= ( valueStart == -1 ) ? valueEnd : valueStart;
		newValue.end		= valueEnd;

		if ( closed ) {
			end = src.GetFileOffset();
			return true;
		}
	}
}

/*
================
idDeclBlock::ParseDecl
================
*/
bool idDeclBlock::ParseDecl( const char *text, int textLength, const char *fileName, int lineNum ) {
	idLexer		src;
	idToken		token;

	Clear();

	src.LoadMemory( text, textLength, fileName, lineNum );
	src.SetFlags( LEXFL_NOSTRINGCONCAT | LEXFL_NOSTRINGESCAPECHARS | LEXFL_ALLOWPATHNAMES |
					LEXFL_ALLOWMULTICHARLITERALS | LEXFL_NOFATALERRORS );

	while( src.ReadToken( &token ) ) {
		if ( token.type != TT_STRING && token == "{" ) {
			line = src.GetLineNum();
			bodyStart = src.GetFileOffset();
			return Parse( src ) && !src.HadError();
		}
		if ( !type.Length() ) {
			type = token;
			start = src.GetLastWhiteSpaceEnd();
		} else {
			name = token;
		}
	}
	src.Warning( "missing {" );
	return false;
}

/*
================
idDeclBlock::Check
================
*/
bool idDeclBlock::Check( const idDeclFormat &format, const char *fileName ) const {
	return CheckBlock( format, "", fileName );
}

/*
================
idDeclBlock::CheckBlock
================
*/
bool idDeclBlock::CheckBlock( const idDeclFormat &format, const char *path, const char *fileName ) const {
	idFieldList	fields;
	idStrList	types;
	int			i, j;
	bool		valid = true;

	format.GetBlockFields( path, fields );
	format.GetBlockTypes( path, types );

	for( i = 0; i < values.Num(); i++ ) {
		const declValue_t &value = values[ i ];

		const int index = fields.Find( value.key );
		if ( index == -1 ) {
			idLib::common->Warning( "file %s, line %d: unknown key '%s'", fileName, value.line, value.key.c_str() );
			valid = false;
		} else if ( !fields[ index ].isList && FindValue( value.key ) != i ) {
			idLib::common->Warning( "file %s, line %d: '%s' is already set", fileName, value.line, value.key.c_str() );
			valid = false;
		}
	}

	for( i = 0; i < blocks.Num(); i++ ) {
		const idDeclBlock &block = *blocks[ i ];

		for( j = 0; j < types.Num(); j++ ) {
			if ( types[ j ].Icmp( block.type ) == 0 ) {
				break;
			}
		}
		const idStr blockPath = path[0] ? idStr( path ) + "/" + block.type : block.type;
		if ( j == types.Num() ) {
			idLib::common->Warning( "file %s, line %d: unknown block '%s'", fileName, block.line, block.type.c_str() );
			valid = false;
		} else if ( !block.CheckBlock( format, blockPath, fileName ) ) {
			valid = false;
		}
	}
	return valid;
}

/*
================
idDeclBlock::NeedsQuotes

Numbers, lists of numbers and names can be written as they are.
================
*/
bool idDeclBlock::NeedsQuotes( const char *text ) {
	int		i;
	bool	inName = false;

	if ( !text[0] ) {
		return true;
	}
	for( i = 0; text[i]; i++ ) {
		// the lexer drops the letter from numbers like 1.5f or 3u
		if ( !inName && i > 0 && strchr( "fFlLuU", text[i] ) && ( idStr::CharIsNumeric( text[i - 1] ) || text[i - 1] == '.' ) ) {
			return true;
		}
		if ( text[i] == ' ' || text[i] == '-' ) {
			inName = false;
		} else if ( ( i == 0 || text[i - 1] == ' ' || text[i - 1] == '-' ) && ( idStr::CharIsAlpha( text[i] ) || text[i] == '_' ) ) {
			inName = true;
		}
		if ( text[i] == '/' && ( text[i + 1] == '/' || text[i + 1] == '*' ) ) {
			return true;
		}
		if ( text[i] == ' ' ) {
			// spaces at the ends or more than one would get lost
			if ( i == 0 || text[i + 1] == ' ' || text[i + 1] == '\0' ) {
				return true;
			}
			continue;
		}
		if ( !idStr::CharIsAlpha( text[i] ) && !idStr::CharIsNumeric( text[i] ) && !strchr( "_-./", text[i] ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idDeclBlock::AppendWord
================
*/
void idDeclBlock::AppendWord( idStr &text, const char *word, bool isValue ) {
	// a key has to be a single word, and a space would end it
	if ( NeedsQuotes( word ) || ( !isValue && strchr( word, ' ' ) ) ) {
		idStr quoted = word;
		quoted.Replace( "\"", "'" );
		text += "\"";
		text += quoted;
		text += "\"";
	} else {
		text += word;
	}
}

/*
================
idDeclBlock::Write
================
*/
void idDeclBlock::Write( idStr &text, int indent ) const {
	int i, j;

	for( j = 0; j < indent; j++ ) {
		text += "\t";
	}
	AppendWord( text, type, false );
	if ( name.Length() ) {
		text += " ";
		AppendWord( text, name, false );
	}
	text += " {\n";

	for( i = 0; i < values.Num(); i++ ) {
		for( j = 0; j <= indent; j++ ) {
			text += "\t";
		}
		AppendWord( text, values[ i ].key, false );
		if ( values[ i ].value.Length() ) {
			text += "\t";
			AppendWord( text, values[ i ].value, true );
		}
		text += "\n";
	}
	for( i = 0; i < blocks.Num(); i++ ) {
		blocks[ i ]->Write( text, indent + 1 );
	}

	for( j = 0; j < indent; j++ ) {
		text += "\t";
	}
	text += "}\n";
}

/*
================
idDeclBlock::FindValue
================
*/
int idDeclBlock::FindValue( const char *key, int start ) const {
	int i;

	for( i = start + 1; i < values.Num(); i++ ) {
		if ( values[ i ].key.Icmp( key ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
idDeclBlock::AddValue
================
*/
void idDeclBlock::AddValue( const char *key, const char *value ) {
	declValue_t &newValue = values.Alloc();

	newValue.key		= key;
	newValue.value		= value;
	newValue.line		= 0;
	newValue.start		= 0;
	newValue.valueStart	= 0;
	newValue.end		= 0;
}

/*
================
idDeclBlock::SetValue
================
*/
void idDeclBlock::SetValue( const char *key, const char *value ) {
	const int index = FindValue( key );

	if ( index == -1 ) {
		AddValue( key, value );
	} else {
		values[ index ].value = value;
	}
}

/*
================
idDeclBlock::GetString
================
*/
const char *idDeclBlock::GetString( const char *key, const char *defaultValue ) const {
	const int index = FindValue( key );

	return ( index == -1 ) ? defaultValue : values[ index ].value.c_str();
}

/*
================
idDeclBlock::GetFloat
================
*/
float idDeclBlock::GetFloat( const char *key, float defaultValue ) const {
	const int index = FindValue( key );

	return ( index == -1 ) ? defaultValue : atof( values[ index ].value );
}

/*
================
idDeclBlock::GetInt
================
*/
int idDeclBlock::GetInt( const char *key, int defaultValue ) const {
	const int index = FindValue( key );

	return ( index == -1 ) ? defaultValue : atoi( values[ index ].value );
}

/*
================
idDeclBlock::GetBool
================
*/
bool idDeclBlock::GetBool( const char *key, bool defaultValue ) const {
	const int index = FindValue( key );

	if ( index == -1 ) {
		return defaultValue;
	}
	const idStr &value = values[ index ].value;
	return !value.Length() || value.Icmp( "true" ) == 0 || atoi( value ) != 0;
}

/*
================
idDeclBlock::GetFloats
================
*/
int idDeclBlock::GetFloats( const char *key, float *floats, int maxFloats ) const {
	const char	*text;
	char		*end;
	int			num;

	text = GetString( key );
	for( num = 0; num < maxFloats; num++ ) {
		const float value = strtod( text, &end );
		if ( end == text ) {
			break;
		}
		floats[ num ] = value;

		// the numbers can also be separated by commas
		for( text = end; *text == ' ' || *text == ','; text++ ) {
		}
	}
	return num;
}

/*
================
idDeclBlock::SetMembers

What isn't in the block gets its default. With the name of the file, it warns about unknown values
================
*/
void idDeclBlock::SetMembers( const char *className, void *object, const char *fileName ) const {
	const idTypeDescription *type = idTypeDescription::Find( className );
	if ( !type || !type->members ) {
		return;
	}
	for( const typeMember_t *member = type->members; member->name; member++ ) {
		if ( !member->key ) {
			continue;
		}
		if ( member->type == MEMBER_STRING_LIST ) {
			static_cast<idStrList *>( Type_GetMember( object, *member ) )->Clear();
			for( int i = FindValue( member->key->name ); i != -1; i = FindValue( member->key->name, i ) ) {
				Type_SetMember( object, *member, values[ i ].value );
			}
			continue;
		}
		const char *text = GetString( member->key->name, member->key->defaultValue );
		// a key without a value switches something on
		if ( !Type_SetMember( object, *member, ( member->type == MEMBER_BOOL && !text[ 0 ] ) ? "1" : text ) ) {
			Type_SetMember( object, *member, member->key->defaultValue );
			if ( fileName ) {
				idLib::common->Warning( "file %s, line %d: '%s' can't be '%s', only one of %s", fileName,
					values[ FindValue( member->key->name ) ].line, member->key->name, text, member->key->options );
			}
		}
	}
}

/*
================
idDeclBlock::AddBlock
================
*/
idDeclBlock &idDeclBlock::AddBlock( const char *type, const char *name ) {
	idDeclBlock *block = new idDeclBlock;

	block->type	= type;
	block->name	= name;
	blocks.Append( block );
	return *block;
}

/*
================
idDeclBlock::RemoveBlock
================
*/
void idDeclBlock::RemoveBlock( int index ) {
	delete blocks[ index ];
	blocks.RemoveIndex( index );
}
