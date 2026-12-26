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
#include "idlib/Lexer.h"
#include "idlib/Token.h"

#include "framework/Project.h"

/*
===============
idProject::Clear
===============
*/
void idProject::Clear( void ) {
	settings.Clear();
	rootPath.Clear();
	folder.Clear();
	error.Clear();
}

/*
===============
idProject::Load
===============
*/
bool idProject::Load( const char *osPath ) {
	Clear();

	FILE *f = fopen( osPath, "rb" );
	if ( !f ) {
		error = va( "couldn't open '%s'", osPath );
		return false;
	}

	idStr text;
	char buffer[ 1024 ];
	size_t num;
	while ( ( num = fread( buffer, 1, sizeof( buffer ), f ) ) > 0 ) {
		text.Append( buffer, num );
	}
	bool readError = ( ferror( f ) != 0 );
	fclose( f );

	if ( readError ) {
		error = va( "couldn't read '%s'", osPath );
		return false;
	}

	if ( !Parse( text.c_str(), text.Length(), osPath ) ) {
		return false;
	}

	rootPath = osPath;
	rootPath.BackSlashesToSlashes();
	if ( rootPath.Last( '/' ) >= 0 ) {
		rootPath.StripFilename();
	} else {
		rootPath = ".";
	}
	return true;
}

/*
===============
idProject::Save
===============
*/
bool idProject::Save( const char *osPath ) const {
	idStr text;

	Write( text );

	FILE *f = fopen( osPath, "wb" );
	if ( !f ) {
		error = va( "couldn't open '%s' for writing", osPath );
		return false;
	}
	bool ok = ( fwrite( text.c_str(), 1, text.Length(), f ) == (size_t)text.Length() );
	if ( fclose( f ) != 0 ) {
		ok = false;
	}
	if ( !ok ) {
		error = va( "couldn't write '%s'", osPath );
	}
	return ok;
}

/*
===============
idProject::Parse
===============
*/
bool idProject::Parse( const char *text, int length, const char *name ) {
	idLexer src( LEXFL_NOERRORS | LEXFL_NOWARNINGS | LEXFL_NOFATALERRORS | LEXFL_NOSTRINGCONCAT | LEXFL_NOSTRINGESCAPECHARS );
	idToken token, value;

	Clear();

	if ( !src.LoadMemory( text, length, name ) ) {
		error = va( "couldn't parse '%s'", name );
		return false;
	}

	if ( !src.ReadToken( &token ) || token.Icmp( "project" ) || !src.ReadToken( &token ) || token.type != TT_NUMBER ) {
		error = va( "'%s' is not a project file", name );
		return false;
	}
	if ( token.GetIntValue() != PROJECT_VERSION ) {
		error = va( "'%s' has version %d, but this engine reads version %d", name, token.GetIntValue(), PROJECT_VERSION );
		return false;
	}
	if ( !src.ReadToken( &token ) || token != "{" ) {
		error = va( "%s(%d): expected {", name, src.GetLineNum() );
		return false;
	}

	while ( 1 ) {
		if ( !src.ReadToken( &token ) ) {
			error = va( "%s(%d): missing }", name, src.GetLineNum() );
			settings.Clear();
			return false;
		}
		if ( token.type != TT_STRING ) {
			if ( token == "}" ) {
				break;
			}
			error = va( "%s(%d): expected a quoted key, found '%s'", name, src.GetLineNum(), token.c_str() );
			settings.Clear();
			return false;
		}
		if ( !src.ReadToken( &value ) || value.type != TT_STRING ) {
			error = va( "%s(%d): expected a quoted value for '%s'", name, src.GetLineNum(), token.c_str() );
			settings.Clear();
			return false;
		}
		settings.Set( token, value );
	}

	if ( !Validate() ) {
		error = va( "%s: %s", name, idStr( error ).c_str() );
		settings.Clear();
		return false;
	}
	return true;
}

/*
===============
idProject::Write
===============
*/
void idProject::Write( idStr &text ) const {
	text = va( "project %d {\n", PROJECT_VERSION );
	for ( int i = 0; i < settings.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = settings.GetKeyVal( i );
		text += "\t\"";
		text += kv->GetKey();
		text += "\" \"";
		text += kv->GetValue();
		text += "\"\n";
	}
	text += "}\n";
}

/*
===============
idProject::GetShippingExclude
===============
*/
void idProject::GetShippingExclude( idStrList &names ) const {
	idStr name;

	names.Clear();
	for ( const char *s = settings.GetString( "shippingExclude" ); ; s++ ) {
		if ( s[ 0 ] > ' ' ) {
			name += s[ 0 ];
		} else {
			if ( name.Length() ) {
				names.Append( name );
				name.Clear();
			}
			if ( !s[ 0 ] ) {
				break;
			}
		}
	}
}

/*
===============
idProject::Validate

Checks the settings and works out the save folder
===============
*/
bool idProject::Validate( void ) {
	int i;

	error.Clear();

	for ( i = 0; i < settings.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = settings.GetKeyVal( i );
		if ( strpbrk( kv->GetKey().c_str(), "\"\r\n" ) || strpbrk( kv->GetValue().c_str(), "\"\r\n" ) ) {
			error = va( "'%s' contains a quote or a line break", kv->GetKey().c_str() );
			return false;
		}
	}

	if ( !GetName()[ 0 ] ) {
		error = "the project has no name";
		return false;
	}

	// the file system wants lowercase folders without special characters
	const char *source = settings.GetString( "folder" );
	if ( !source[ 0 ] ) {
		source = GetName();
	}
	folder.Clear();
	for ( i = 0; source[ i ]; i++ ) {
		char c = idStr::ToLower( source[ i ] );
		if ( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '-' ) {
			folder += c;
		} else if ( folder.Length() && folder[ folder.Length() - 1 ] != '_' ) {
			folder += '_';
		}
	}
	folder.StripTrailing( '_' );
	if ( !folder.Length() ) {
		error = "the project needs a \"folder\", because none can be made from its name";
		return false;
	}
	// this one belongs to the engine
	if ( !folder.Icmp( "base" ) ) {
		error = "a project can't use the folder \"base\"";
		return false;
	}

	const char *library = GetGameLibrary();
	if ( strpbrk( library, "/\\:" ) || strstr( library, ".." ) ) {
		error = "\"gameLibrary\" has to be a plain name without a path";
		return false;
	}
	return true;
}
