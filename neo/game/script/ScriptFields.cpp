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
#include <angelscript.h>
#include <scriptarray/scriptarray.h>

#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptFields.h"
#include "script/ScriptNetwork.h"
#include "script/ScriptDecl.h"

/*
===============================================================================

	idFieldReader

	Reads one file with the tokenizer of AngelScript

===============================================================================
*/

class idFieldReader {
public:
							idFieldReader( asIScriptEngine *engine, const char *fileName, idStr &text, idScriptNetwork &network, idList<scriptFrameCommand_t> &frameCommands );

	bool					Read( idList<scriptField_t> &fields, idList<scriptDeclType_t> &declTypes );

private:
	asIScriptEngine *		engine;
	const char *			fileName;
	idStr &					text;
	const int				length;
	idScriptNetwork &		network;
	idList<scriptFrameCommand_t> &frameCommands;
	idList<int>				remoteFunctions;	// offsets behind the opening braces of remote functions
	int						firstFunction;		// index of the first one of this file

	int						next;			// offset behind the token
	int						start;			// offset of the token
	idStr					token;			// strings don't have their quotes
	asETokenClass			tokenClass;
	bool					isString;
	bool					failed;

	bool					ReadToken( void );
	void					Position( int offset, int &line, int &column ) const;
	void					Error( const char *message );
	bool					ReadNumber( float &value );
	void					Blank( int first, int last );
	void					ReadAttribute( const char *className, idList<scriptField_t> &fields );
	void					ReadDeclType( idList<scriptDeclType_t> &declTypes );
	void					ReadField( scriptField_t &field, bool &replicated );
	bool					ReadMember( idStr &name );
	bool					ReadFunction( idStr &name );
	void					ReadFrameCommand( scriptFrameCommand_t &command );
};

/*
================
idFieldReader::idFieldReader
================
*/
idFieldReader::idFieldReader( asIScriptEngine *engine, const char *fileName, idStr &text, idScriptNetwork &network, idList<scriptFrameCommand_t> &frameCommands ) :
	text( text ), length( text.Length() ), network( network ), frameCommands( frameCommands ) {
	this->engine	= engine;
	this->fileName	= fileName;
	firstFunction	= network.NumFunctions();
	next			= 0;
	start			= 0;
	tokenClass		= asTC_UNKNOWN;
	isString		= false;
	failed			= false;
}

/*
================
idFieldReader::ReadToken

Returns false at the end of the file
================
*/
bool idFieldReader::ReadToken( void ) {
	asUINT	size;

	for( start = next; start < length; start = next ) {
		tokenClass = engine->ParseToken( text.c_str() + start, length - start, &size );
		next = start + Max( (int)size, 1 );
		if ( tokenClass != asTC_WHITESPACE && tokenClass != asTC_COMMENT ) {
			isString = ( tokenClass == asTC_VALUE && ( text[ start ] == '"' || text[ start ] == '\'' ) );
			if ( isString && next - start >= 2 ) {
				token = idStr( text, start + 1, next - 1 );
			} else {
				token = idStr( text, start, next );
			}
			return true;
		}
	}
	token = "";
	isString = false;
	return false;
}

/*
================
idFieldReader::Position
================
*/
void idFieldReader::Position( int offset, int &line, int &column ) const {
	int i;

	line = 1;
	column = 1;
	for( i = 0; i < offset; i++ ) {
		column++;
		if ( text[ i ] == '\n' ) {
			line++;
			column = 1;
		}
	}
}

/*
================
idFieldReader::Error
================
*/
void idFieldReader::Error( const char *message ) {
	int line, column;

	if ( !failed ) {
		Position( start, line, column );
		engine->WriteMessage( fileName, line, column, asMSGTYPE_ERROR, message );
		failed = true;
	}
}

/*
================
idFieldReader::ReadNumber
================
*/
bool idFieldReader::ReadNumber( float &value ) {
	float sign = 1.0f;

	ReadToken();
	if ( token == "-" ) {
		sign = -1.0f;
		ReadToken();
	}
	if ( tokenClass != asTC_VALUE || isString ) {
		Error( "expected a number" );
		return false;
	}
	value = sign * atof( token );
	return true;
}

/*
================
idFieldReader::Blank

Replaces what AngelScript doesn't know by spaces, and keeps the line and column of the rest
================
*/
void idFieldReader::Blank( int first, int last ) {
	int i;

	for( i = first; i < last; i++ ) {
		if ( text[ i ] != '\n' && text[ i ] != '\r' && text[ i ] != '\t' ) {
			text[ i ] = ' ';
		}
	}
}

/*
================
idFieldReader::ReadField

Reads the description and the options of a field
================
*/
void idFieldReader::ReadField( scriptField_t &field, bool &replicated ) {
	static const struct {
		const char *	name;
		fieldType_t		type;
		int				numOptions;		// -1 for any number of them
	} types[] = {
		{ "color",		FIELD_COLOR,	0 },
		{ "choice",		FIELD_CHOICE,	-1 },
		{ "flags",		FIELD_FLAGS,	-1 },
		{ "entity",		FIELD_ENTITY,	0 },
		{ "decl",		FIELD_DECL,		1 },
		{ "model",		FIELD_MODEL,	0 },
		{ "file",		FIELD_FILE,		-1 },
		{ "function",	FIELD_FUNCTION,	0 }
	};
	const int	numTypes = sizeof( types ) / sizeof( types[ 0 ] );
	int			i;
	bool		hasMin = false, hasMax = false;

	if ( ReadToken() && isString ) {
		field.field.description = token;
		ReadToken();
	}

	while( !failed && token != "]" ) {
		if ( token == "" ) {
			Error( "missing ']'" );
		} else if ( token == "replicated" && !isString ) {
			replicated = true;
			ReadToken();
		} else if ( token == "min" ) {
			hasMin = ReadNumber( field.field.valueMin );
			ReadToken();
		} else if ( token == "max" ) {
			hasMax = ReadNumber( field.field.valueMax );
			ReadToken();
		} else if ( token == "key" ) {
			ReadToken();
			if ( !isString ) {
				Error( "expected the name of the key in quotes" );
			}
			field.field.name = token;
			ReadToken();
		} else {
			for( i = 0; i < numTypes && token != types[ i ].name; i++ ) {
			}
			if ( i == numTypes ) {
				Error( va( "unknown option '%s' of a field", token.c_str() ) );
				break;
			}
			field.field.type = types[ i ].type;
			field.typeGiven = true;
			const int numOptions = types[ i ].numOptions;
			while( ReadToken() && isString ) {
				field.field.options.Append( token );
			}
			if ( numOptions >= 0 ? field.field.options.Num() != numOptions : field.field.options.Num() == 0 ) {
				Error( va( numOptions == 0 ? "'%s' has no options" : "'%s' needs its options in quotes", types[ i ].name ) );
			}
		}
	}

	if ( hasMin != hasMax ) {
		// only one side is limited
		if ( hasMin ) {
			field.field.valueMax = idMath::INFINITY;
		} else {
			field.field.valueMin = -idMath::INFINITY;
		}
	} else if ( hasMin && !field.field.HasRange() ) {
		Error( "max has to be greater than min" );
	}
}

/*
================
idFieldReader::ReadMember

Reads the declaration up to the name of the variable, and leaves the rest
================
*/
bool idFieldReader::ReadMember( idStr &name ) {
	name = "";
	while( ReadToken() ) {
		if ( token == "," ) {
			Error( "a variable with a description needs a declaration of its own" );
			return false;
		}
		if ( token == "=" || token == ";" || token == "(" || token == "{" || token == "}" || token == "[" ) {
			break;
		}
		if ( tokenClass == asTC_IDENTIFIER ) {
			name = token;
		}
	}
	if ( ( token != "=" && token != ";" ) || !name.Length() ) {
		Error( "expected a variable after its description" );
		return false;
	}
	next = start;
	return true;
}

/*
================
idFieldReader::ReadFunction

Reads the declaration up to the opening brace of the function, and leaves the rest
================
*/
bool idFieldReader::ReadFunction( idStr &name ) {
	int		depth = 0;
	bool	isVoid = false;

	name = "";
	while( ReadToken() ) {
		if ( depth == 0 && token == "void" ) {
			isVoid = true;
		} else if ( token == "(" ) {
			depth++;
		} else if ( token == ")" ) {
			depth--;
		} else if ( depth == 0 && ( token == "{" || token == "}" || token == ";" || token == "=" || token == "[" ) ) {
			break;
		} else if ( depth == 0 && tokenClass == asTC_IDENTIFIER && token != "override" && token != "final" ) {
			name = token;
		}
	}
	if ( token != "{" || text[ start ] != '{' || !name.Length() ) {
		Error( "expected a function with a body" );
		return false;
	}
	if ( !isVoid ) {
		Error( va( "'%s' runs on another computer, so it can't return anything", name.c_str() ) );
		return false;
	}
	remoteFunctions.Append( next );
	next = start;
	return true;
}

/*
================
idFieldReader::ReadFrameCommand

Reads the rest of the attribute and the name of the function
================
*/
void idFieldReader::ReadFrameCommand( scriptFrameCommand_t &command ) {
	const int first = start;

	if ( ReadToken() && isString ) {
		command.description = token;
		ReadToken();
	}
	if ( token != "]" ) {
		Error( "expected ']'" );
		return;
	}
	Blank( first, next );

	const int declaration = next;
	while( ReadToken() && ( tokenClass == asTC_IDENTIFIER || tokenClass == asTC_KEYWORD ) && token != "(" ) {
		command.name = token;
	}
	if ( token != "(" || !command.name.Length() ) {
		Error( "expected a function after [frameCommand]" );
		return;
	}
	next = declaration;
	frameCommands.Append( command );
}

/*
================
idFieldReader::ReadAttribute

Reads what is between brackets, and the declaration that follows
================
*/
void idFieldReader::ReadAttribute( const char *className, idList<scriptField_t> &fields ) {
	const int			first = start;
	bool				isField, replicated;
	remoteTarget_t		target = REMOTE_SERVER;
	scriptField_t		field;
	idStr				name;

	field.className = className;
	field.fileName = fileName;
	field.typeGiven = false;
	field.field.source = className;
	Position( start, field.line, field.column );

	ReadToken();
	if ( token == "frameCommand" ) {
		scriptFrameCommand_t command;
		command.className = className;
		command.fileName = fileName;
		command.line = field.line;
		command.column = field.column;
		Blank( first, start );
		ReadFrameCommand( command );
		return;
	}
	isField = ( token == "field" );
	replicated = ( token == "replicated" );
	if ( isField ) {
		ReadField( field, replicated );
	} else {
		if ( token == "client" ) {
			target = REMOTE_OWNER;
		} else if ( token == "clients" ) {
			target = REMOTE_CLIENTS;
		} else if ( token != "server" && !replicated ) {
			Error( "expected 'field', 'frameCommand', 'replicated', 'server', 'client' or 'clients'" );
		}
		ReadToken();
		if ( token != "]" ) {
			Error( "expected ']'" );
		}
	}
	if ( failed ) {
		return;
	}
	Blank( first, next );

	if ( !isField && !replicated ) {
		if ( ReadFunction( name ) ) {
			network.AddFunction( target, className, name, fileName, field.line, field.column );
		}
		return;
	}
	if ( !ReadMember( name ) ) {
		return;
	}
	if ( replicated ) {
		network.AddVariable( className, name, fileName, field.line, field.column );
	}
	if ( isField ) {
		field.member = name;
		if ( !field.field.name.Length() ) {
			field.field.name = name;
		}
		fields.Append( field );
	}
}

/*
================
idFieldReader::ReadDeclType

Reads the description of a decl type or a mesh shape, and leaves the class that follows
================
*/
void idFieldReader::ReadDeclType( idList<scriptDeclType_t> &declTypes ) {
	const int			first = start;
	scriptDeclType_t	declType;

	declType.fileName = fileName;
	Position( start, declType.line, declType.column );

	ReadToken();
	if ( ( token != "decl" && token != "shape" ) || isString ) {
		Error( "expected 'decl' or 'shape'" );
		return;
	}
	declType.isShape = ( token == "shape" );
	ReadToken();
	if ( !isString ) {
		Error( "expected a description in quotes" );
		return;
	}
	declType.description = token;
	ReadToken();
	if ( token != "]" || isString ) {
		Error( "expected ']'" );
		return;
	}
	Blank( first, next );

	const int declaration = next;
	do {
		ReadToken();
	} while( token == "shared" || token == "abstract" || token == "final" );
	if ( token != "class" || isString ) {
		Error( "expected a class after its description" );
		return;
	}
	ReadToken();
	declType.className = token;
	declTypes.Append( declType );
	next = declaration;
}

/*
================
idFieldReader::Read
================
*/
bool idFieldReader::Read( idList<scriptField_t> &fields, idList<scriptDeclType_t> &declTypes ) {
	int		i;
	int		depth = 0;
	int		classDepth = -1;		// depth of the members of the class
	bool	inHeader = false;		// between the name of a class and its opening brace
	bool	newStatement = true;
	idStr	className;

	while( !failed && ReadToken() ) {
		if ( tokenClass == asTC_KEYWORD && token == "class" ) {
			ReadToken();
			className = token;
			inHeader = true;
			continue;
		}
		if ( token == "[" && !isString && newStatement && depth == classDepth ) {
			ReadAttribute( className, fields );
			newStatement = false;
			continue;
		}
		if ( token == "[" && !isString && newStatement && depth == 0 ) {
			ReadDeclType( declTypes );
			continue;
		}

		newStatement = false;
		if ( isString ) {
			continue;
		}
		if ( token == "{" ) {
			depth++;
			if ( inHeader ) {
				classDepth = depth;
				inHeader = false;
			}
			newStatement = true;
		} else if ( token == "}" ) {
			if ( depth == classDepth ) {
				classDepth = -1;
			}
			depth--;
			newStatement = true;
		} else if ( token == ";" ) {
			// 'class' without a body is only possible for shared classes
			inHeader = false;
			newStatement = true;
		}
	}

	// this doesn't start a new line, so errors still have the right one
	for( i = remoteFunctions.Num() - 1; i >= 0; i-- ) {
		text.Insert( va( " if ( ::__native::CallRemote( this.__id, %d ) ) { return; }", firstFunction + i ), remoteFunctions[ i ] );
	}
	return !failed;
}

/*
===============================================================================

	idScriptFields

===============================================================================
*/

/*
================
Fields_FindProperty
================
*/
int Fields_FindProperty( const asITypeInfo *type, const char *name ) {
	asUINT			i;
	const char *	propertyName;

	for( i = 0; i < type->GetPropertyCount(); i++ ) {
		type->GetProperty( i, &propertyName );
		if ( idStr::Cmp( propertyName, name ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
Fields_InheritsFrom
================
*/
static bool Fields_InheritsFrom( const asITypeInfo *type, const char *name ) {
	for( ; type; type = type->GetBaseType() ) {
		if ( idStr::Cmp( type->GetName(), name ) == 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
Fields_HandleClass

Returns NULL if it isn't a handle to a class that inherits from this one
================
*/
static asITypeInfo *Fields_HandleClass( asIScriptEngine *engine, int typeId, const char *baseClass ) {
	if ( !( typeId & asTYPEID_OBJHANDLE ) || !( typeId & asTYPEID_SCRIPTOBJECT ) ) {
		return NULL;
	}
	asITypeInfo *type = engine->GetTypeInfoById( typeId );
	return Fields_InheritsFrom( type, baseClass ) ? type : NULL;
}

/*
================
Fields_EntityClass
================
*/
asITypeInfo *Fields_EntityClass( asIScriptEngine *engine, int typeId ) {
	return Fields_HandleClass( engine, typeId, "idEntity" );
}

/*
================
Fields_DeclClass
================
*/
asITypeInfo *Fields_DeclClass( asIScriptEngine *engine, int typeId ) {
	return Fields_HandleClass( engine, typeId, "idDecl" );
}

/*
================
Fields_DeclTypeName
================
*/
const char *Fields_DeclTypeName( const asITypeInfo *type ) {
	return Fields_InheritsFrom( type, "idDeclDamage" ) ? "damage" : type->GetName();
}

/*
================
Fields_ElementType

Returns the type of the elements of an array, or 0 if it isn't one
================
*/
static int Fields_ElementType( asIScriptEngine *engine, int typeId ) {
	const asITypeInfo *type = engine->GetTypeInfoById( typeId );

	if ( !type || ( typeId & asTYPEID_OBJHANDLE ) || !( type->GetFlags() & asOBJ_TEMPLATE ) || idStr::Cmp( type->GetName(), "array" ) != 0 ) {
		return 0;
	}
	return type->GetSubTypeId();
}

/*
================
Fields_IsType
================
*/
bool Fields_IsType( asIScriptEngine *engine, int typeId, const char *name ) {
	return typeId == engine->GetTypeIdByDecl( name );
}

/*
================
Fields_IsEnum
================
*/
bool Fields_IsEnum( const asITypeInfo *type ) {
	return type && ( type->GetFlags() & asOBJ_ENUM );
}

/*
================
Fields_FindNative

Finds the field with exactly this name in the C++ classes that a script class inherits from
================
*/
static const idField *Fields_FindNative( const asITypeInfo *type, const char *name, idFieldList &list ) {
	const idTypeInfo *nativeType = NULL;

	for( ; type && !nativeType; type = type->GetBaseType() ) {
		nativeType = idClass::GetClass( type->GetName() );
	}
	list.Clear();
	for( ; nativeType; nativeType = nativeType->super ) {
		list.AddTable( nativeType->classname );
	}
	const int index = list.Find( name );
	return ( index >= 0 && list[ index ].name.Icmp( name ) == 0 ) ? &list[ index ] : NULL;
}

/*
================
Fields_GetText

The value of a variable like it would be in an entityDef
================
*/
static idStr Fields_GetText( asIScriptEngine *engine, const void *address, int typeId ) {
	asUINT i;

	if ( typeId == asTYPEID_BOOL ) {
		return *static_cast<const bool *>( address ) ? "1" : "0";
	}
	if ( typeId == asTYPEID_INT32 ) {
		return va( "%d", *static_cast<const int *>( address ) );
	}
	if ( typeId == asTYPEID_FLOAT ) {
		return idStr( *static_cast<const float *>( address ) );
	}
	if ( Fields_IsType( engine, typeId, "idStr" ) ) {
		return *static_cast<const idStr *>( address );
	}
	if ( Fields_IsType( engine, typeId, "idVec3" ) ) {
		return static_cast<const idVec3 *>( address )->ToString();
	}
	if ( Fields_IsType( engine, typeId, "idAngles" ) ) {
		return static_cast<const idAngles *>( address )->ToString();
	}

	if ( Fields_DeclClass( engine, typeId ) ) {
		asIScriptObject *decl = *static_cast<asIScriptObject * const *>( address );
		return decl ? idDeclScript::GetInstanceName( decl ) : "";
	}

	const asITypeInfo *type = engine->GetTypeInfoById( typeId );
	if ( Fields_IsEnum( type ) ) {
		for( i = 0; i < type->GetEnumValueCount(); i++ ) {
			asINT64 value;
			const char *name = type->GetEnumValueByIndex( i, &value );
			if ( value == *static_cast<const int *>( address ) ) {
				return name;
			}
		}
	}
	return "";
}

/*
================
idScriptFields::ReadFile
================
*/
bool idScriptFields::ReadFile( asIScriptEngine *engine, const char *fileName, idStr &text, idScriptNetwork &network ) {
	idFieldReader reader( engine, fileName, text, network, frameCommands );

	return reader.Read( fields, declTypes );
}

/*
================
idScriptFields::GetDeclDescription
================
*/
const char *idScriptFields::GetDeclDescription( const char *className ) const {
	int i;

	for( i = 0; i < declTypes.Num(); i++ ) {
		if ( declTypes[ i ].className == className ) {
			return declTypes[ i ].description;
		}
	}
	return "";
}

/*
================
idScriptFields::FindTypes
================
*/
bool idScriptFields::FindTypes( asIScriptModule *module ) {
	asIScriptEngine *engine = module->GetEngine();
	idFieldList		nativeFields;
	bool	ok = true;
	int		i, j, typeId;
	asUINT	k;

	for( i = 0; i < declTypes.Num(); i++ ) {
		const scriptDeclType_t &declType = declTypes[ i ];
		const asITypeInfo *type = module->GetTypeInfoByName( declType.className );
		if ( !type || !Fields_InheritsFrom( type, declType.isShape ? "idMeshShape" : "idDecl" ) ) {
			engine->WriteMessage( declType.fileName, declType.line, declType.column, asMSGTYPE_ERROR, va( "'%s' isn't a %s, because it doesn't inherit from %s", declType.className.c_str(),
									declType.isShape ? "shape" : "decl type", declType.isShape ? "idMeshShape" : "idDecl" ) );
			ok = false;
		}
	}

	for( i = 0; i < fields.Num(); i++ ) {
		scriptField_t &field = fields[ i ];
		idStr error;

		const asITypeInfo *type = module->GetTypeInfoByName( field.className );
		const int property = type ? Fields_FindProperty( type, field.member ) : -1;
		if ( property < 0 ) {
			// it could only be in a namespace
			error = va( "fields don't work in class '%s'", field.className.c_str() );
		} else {
			type->GetProperty( property, NULL, &typeId );

			const bool isEntity = Fields_InheritsFrom( type, "idEntity" );
			const int elementType = Fields_ElementType( engine, typeId );
			if ( elementType ) {
				if ( isEntity ) {
					error = "only decls can have lists as fields";
				}
				typeId = elementType;
				field.field.isList = true;
			}
			const asITypeInfo *valueType = engine->GetTypeInfoById( typeId );
			const asITypeInfo *entityClass = Fields_EntityClass( engine, typeId );
			fieldType_t fieldType = FIELD_STRING;
			bool match = false;

			if ( typeId == asTYPEID_BOOL ) {
				fieldType = FIELD_BOOL;
			} else if ( typeId == asTYPEID_INT32 ) {
				fieldType = FIELD_INT;
			} else if ( typeId == asTYPEID_FLOAT ) {
				fieldType = FIELD_FLOAT;
			} else if ( entityClass ) {
				if ( !isEntity ) {
					error = "a decl can't hold an entity, because it exists without a map";
				}
				fieldType = FIELD_ENTITY;
				field.field.options.Clear();
				field.field.options.Append( entityClass->GetName() );
				match = ( field.field.type == FIELD_ENTITY );
			} else if ( Fields_DeclClass( engine, typeId ) ) {
				fieldType = FIELD_DECL;
				field.field.options.Clear();
				field.field.options.Append( Fields_DeclTypeName( valueType ) );
			} else if ( elementType && Fields_HandleClass( engine, typeId, valueType ? valueType->GetName() : "" ) ) {
				field.blockClass = valueType->GetName();
			} else if ( Fields_IsType( engine, typeId, "idStr" ) ) {
				match = ( field.field.type != FIELD_COLOR );
			} else if ( Fields_IsType( engine, typeId, "idVec3" ) ) {
				fieldType = FIELD_VECTOR;
				match = ( field.field.type == FIELD_COLOR );
			} else if ( Fields_IsType( engine, typeId, "idAngles" ) ) {
				fieldType = FIELD_ANGLES;
			} else if ( Fields_IsEnum( valueType ) ) {
				fieldType = FIELD_CHOICE;
				for( k = 0; k < valueType->GetEnumValueCount(); k++ ) {
					field.field.options.Append( valueType->GetEnumValueByIndex( k, NULL ) );
				}
			} else {
				error = va( "'%s' can't be a field, because of its type %s", field.member.c_str(), engine->GetTypeDeclaration( typeId ) );
			}

			if ( !field.typeGiven ) {
				field.field.type = fieldType;
			} else if ( !match && !error.Length() ) {
				error = va( "a variable of type %s can't be a field of type '%s'", engine->GetTypeDeclaration( typeId ), idField::TypeName( field.field.type ) );
			}
			if ( field.field.HasRange() && fieldType != FIELD_INT && fieldType != FIELD_FLOAT ) {
				error = "only numbers can have min and max";
			}

			// the C++ code reads the same key
			const idField *nativeField = Fields_FindNative( type, field.field.name, nativeFields );
			if ( nativeField && nativeField->type != field.field.type && !error.Length() ) {
				error = va( "the key '%s' is a %s in class '%s'", field.field.name.c_str(), idField::TypeName( nativeField->type ), nativeField->source.c_str() );
			}
			if ( Fields_InheritsFrom( type, "idDeclDamage" ) && !error.Length() ) {
				idFieldList engineFields;
				engineFields.AddTable( "idDeclDamage" );
				if ( engineFields.Find( field.field.name ) >= 0 || field.field.name.Icmp( "surface" ) == 0 ) {
					error = va( "damage decls already have the key '%s'", field.field.name.c_str() );
				}
			}
			for( j = 0; j < i && !error.Length(); j++ ) {
				if ( fields[ j ].className == field.className && fields[ j ].field.name.Icmp( field.field.name ) == 0 ) {
					error = va( "class '%s' has two fields for the key '%s'", field.className.c_str(), field.field.name.c_str() );
				}
			}
		}

		if ( error.Length() ) {
			engine->WriteMessage( field.fileName, field.line, field.column, asMSGTYPE_ERROR, error );
			ok = false;
		}
	}
	return CheckFrameCommands( module ) && ok;
}

/*
================
idScriptFields::CheckFrameCommands
================
*/
bool idScriptFields::CheckFrameCommands( asIScriptModule *module ) const {
	asIScriptEngine *engine = module->GetEngine();
	bool	ok = true;
	int		i, typeId;
	asUINT	j;
	asDWORD	flags;

	for( i = 0; i < frameCommands.Num(); i++ ) {
		const scriptFrameCommand_t &command = frameCommands[ i ];
		const char *name = command.name.c_str();
		idStr error;

		const asITypeInfo *type = module->GetTypeInfoByName( command.className );
		const asIScriptFunction *function = type ? type->GetMethodByName( name ) : NULL;
		if ( !Fields_InheritsFrom( type, "idEntity" ) ) {
			error = va( "'%s' can't be a frame command, because '%s' isn't an entity class", name, command.className.c_str() );
		} else if ( !function ) {
			error = va( "'%s' can't be a frame command, because there are several functions with this name", name );
		} else if ( idFrameCommand::Find( name ) ) {
			error = va( "the engine already has a frame command '%s'", name );
		} else {
			for( j = 0; j < function->GetParamCount(); j++ ) {
				function->GetParam( j, &typeId, &flags );
				// the function can wait, but a reference would not stay valid
				if ( ( flags & ( asTM_INREF | asTM_OUTREF ) ) || ( typeId != asTYPEID_BOOL && typeId != asTYPEID_INT32 && typeId != asTYPEID_FLOAT && !Fields_IsType( engine, typeId, "idStr" ) ) ) {
					error = va( "the parameters of the frame command '%s' can only be bool, int, float or idStr, without &", name );
				}
			}
		}
		if ( error.Length() ) {
			engine->WriteMessage( command.fileName, command.line, command.column, asMSGTYPE_ERROR, error );
			ok = false;
		}
	}
	return ok;
}

/*
================
idScriptFields::GetFields
================
*/
void idScriptFields::GetFields( const asITypeInfo *type, asIScriptObject *instance, idFieldList &list ) const {
	int i;

	for( i = 0; i < fields.Num(); i++ ) {
		if ( fields[ i ].className != type->GetName() || fields[ i ].blockClass.Length() ) {
			continue;
		}
		idField field = fields[ i ].field;
		const int property = instance ? Fields_FindProperty( instance->GetObjectType(), fields[ i ].member ) : -1;
		if ( property >= 0 ) {
			field.defaultValue = Fields_GetText( instance->GetEngine(), instance->GetAddressOfProperty( property ), instance->GetPropertyTypeId( property ) );
		}
		list.Add( field );
	}
}

/*
================
idScriptFields::SetValues
================
*/
bool idScriptFields::SetValues( asIScriptObject *instance, const idDict &args, bool entities ) const {
	int		i;
	bool	left = false;

	// this includes the variables of the classes that it inherits from
	for( i = 0; i < (int)instance->GetPropertyCount(); i++ ) {
		if ( SetValue( instance, instance->GetPropertyName( i ), args, entities ) ) {
			left = true;
		}
	}
	return left;
}

/*
================
idScriptFields::FindField

Returns the field of a variable, which can also belong to a class that this one inherits from
================
*/
const scriptField_t *idScriptFields::FindField( const asITypeInfo *type, const char *member ) const {
	int i;

	for( ; type; type = type->GetBaseType() ) {
		for( i = 0; i < fields.Num(); i++ ) {
			if ( fields[ i ].member == member && fields[ i ].className == type->GetName() ) {
				return &fields[ i ];
			}
		}
	}
	return NULL;
}

/*
================
idScriptFields::SetValue
================
*/
bool idScriptFields::SetValue( asIScriptObject *instance, const char *member, const idDict &args, bool entities ) const {
	const scriptField_t *field = FindField( instance->GetObjectType(), member );

	return field && SetFieldValue( instance, Fields_FindProperty( instance->GetObjectType(), member ), *field, args, entities );
}

/*
================
Fields_SetText

Sets a variable to a value from an entityDef, a map or a decl. Entities are not set here
================
*/
static void Fields_SetText( asIScriptEngine *engine, void *address, int typeId, const char *key, const char *text, const char *owner ) {
	asUINT i;

	if ( typeId == asTYPEID_BOOL ) {
		*static_cast<bool *>( address ) = ( idStr::Icmp( text, "true" ) == 0 || atoi( text ) != 0 );
	} else if ( typeId == asTYPEID_INT32 ) {
		*static_cast<int *>( address ) = atoi( text );
	} else if ( typeId == asTYPEID_FLOAT ) {
		*static_cast<float *>( address ) = atof( text );
	} else if ( Fields_IsType( engine, typeId, "idStr" ) ) {
		*static_cast<idStr *>( address ) = text;
	} else if ( Fields_IsType( engine, typeId, "idVec3" ) ) {
		idVec3 &vec = *static_cast<idVec3 *>( address );
		vec.Zero();
		sscanf( text, "%f %f %f", &vec.x, &vec.y, &vec.z );
	} else if ( Fields_IsType( engine, typeId, "idAngles" ) ) {
		idAngles &angles = *static_cast<idAngles *>( address );
		angles.Zero();
		sscanf( text, "%f %f %f", &angles.pitch, &angles.yaw, &angles.roll );
	} else if ( asITypeInfo *declClass = Fields_DeclClass( engine, typeId ) ) {
		void **handle = static_cast<void **>( address );
		if ( *handle ) {
			engine->ReleaseScriptObject( *handle, declClass );
			*handle = NULL;
		}
		if ( !text[ 0 ] ) {
			return;
		}
		asIScriptObject *decl = gameLocal.scriptSystem.FindDecl( Fields_DeclTypeName( declClass ), text );
		if ( decl ) {
			engine->RefCastObject( decl, decl->GetObjectType(), declClass, handle );
		} else {
			gameLocal.Warning( "key '%s' of %s: there is no %s '%s'", key, owner, Fields_DeclTypeName( declClass ), text );
		}
	} else {
		const asITypeInfo *type = engine->GetTypeInfoById( typeId );
		for( i = 0; i < type->GetEnumValueCount(); i++ ) {
			asINT64 value;
			const char *name = type->GetEnumValueByIndex( i, &value );
			if ( idStr::Icmp( name, text ) == 0 ) {
				*static_cast<int *>( address ) = (int)value;
				return;
			}
		}
		gameLocal.Warning( "key '%s' of %s: '%s' is no %s", key, owner, text, type->GetName() );
	}
}

/*
================
idScriptFields::SetFieldValue
================
*/
bool idScriptFields::SetFieldValue( asIScriptObject *instance, int property, const scriptField_t &field, const idDict &args, bool entities ) const {
	const char *text;

	const idKeyValue *kv = args.FindKey( field.field.name );
	if ( !kv ) {
		return false;
	}
	text = kv->GetValue();

	asIScriptEngine *engine = instance->GetEngine();
	void *address = instance->GetAddressOfProperty( property );
	const int typeId = instance->GetPropertyTypeId( property );

	asITypeInfo *entityClass = Fields_EntityClass( engine, typeId );
	if ( entityClass ) {
		if ( !entities ) {
			return text[ 0 ] != '\0';
		}
		void **handle = static_cast<void **>( address );
		if ( *handle || !text[ 0 ] ) {
			// a script was faster
			return false;
		}
		idEntity *ent = gameLocal.FindEntity( text );
		asIScriptObject *target = ent ? gameLocal.scriptSystem.GetInstance( ent ) : NULL;
		if ( target ) {
			engine->RefCastObject( target, target->GetObjectType(), entityClass, handle );
		}
		if ( !*handle ) {
			gameLocal.Warning( ent ? "key '%s' of entity '%s': '%s' is no %s" : "key '%s' of entity '%s': there is no entity '%s'",
									field.field.name.c_str(), args.GetString( "name" ), text, entityClass->GetName() );
		}
		return false;
	}
	if ( entities ) {
		return false;
	}

	Fields_SetText( engine, address, typeId, field.field.name, text, va( "entity '%s'", args.GetString( "name" ) ) );
	return false;
}

/*
================
idScriptFields::SetBlockValues
================
*/
void idScriptFields::SetBlockValues( asIScriptObject *instance, const idDeclBlock &block, const char *owner ) const {
	asIScriptEngine *engine = instance->GetEngine();
	int i, j;

	for( i = 0; i < (int)instance->GetPropertyCount(); i++ ) {
		const scriptField_t *field = FindField( instance->GetObjectType(), instance->GetPropertyName( i ) );
		if ( !field ) {
			continue;
		}
		void *address = instance->GetAddressOfProperty( i );
		const char *key = field->field.name;

		if ( !field->field.isList ) {
			j = block.FindValue( key );
			if ( j != -1 ) {
				// a key without a value turns a bool on
				const int typeId = instance->GetPropertyTypeId( i );
				const idStr &text = block.GetValue( j ).value;
				Fields_SetText( engine, address, typeId, key, ( typeId == asTYPEID_BOOL && !text.Length() ) ? "1" : text.c_str(), owner );
			}
			continue;
		}

		// what is in the decl replaces the list that the class has
		CScriptArray *array = static_cast<CScriptArray *>( address );
		if ( !field->blockClass.Length() ) {
			for( j = block.FindValue( key ); j != -1; j = block.FindValue( key, j ) ) {
				if ( j == block.FindValue( key ) ) {
					array->Resize( 0 );
				}
				array->Resize( array->GetSize() + 1 );
				Fields_SetText( engine, array->At( array->GetSize() - 1 ), array->GetElementTypeId(), key, block.GetValue( j ).value, owner );
			}
			continue;
		}

		bool first = true;
		asITypeInfo *type = engine->GetTypeInfoById( array->GetElementTypeId() );
		for( j = 0; j < block.NumBlocks(); j++ ) {
			const idDeclBlock &child = block.GetBlock( j );
			if ( idStr::Icmp( child.GetType(), key ) != 0 ) {
				continue;
			}
			if ( first ) {
				array->Resize( 0 );
				first = false;
			}
			asIScriptObject *object = static_cast<asIScriptObject *>( engine->CreateScriptObject( type ) );
			if ( !object ) {
				gameLocal.Warning( "%s: couldn't create a %s, it needs a constructor without parameters", owner, type->GetName() );
				break;
			}
			const int nameProperty = Fields_FindProperty( type, "name" );
			if ( nameProperty >= 0 && Fields_IsType( engine, object->GetPropertyTypeId( nameProperty ), "idStr" ) ) {
				*static_cast<idStr *>( object->GetAddressOfProperty( nameProperty ) ) = child.GetName();
			}
			SetBlockValues( object, child, owner );
			array->InsertLast( &object );
			object->Release();
		}
	}
}

/*
================
idScriptFields::FindBlockClass
================
*/
const asITypeInfo *idScriptFields::FindBlockClass( const asITypeInfo *type, const char *path ) const {
	idStr	name;
	int		i;

	while( type && path[ 0 ] ) {
		const char *end = strchr( path, '/' );
		name = end ? idStr( path, 0, end - path ) : idStr( path );
		path = end ? end + 1 : "";

		const asITypeInfo *blockType = NULL;
		for( const asITypeInfo *base = type; base && !blockType; base = base->GetBaseType() ) {
			for( i = 0; i < fields.Num(); i++ ) {
				if ( fields[ i ].blockClass.Length() && fields[ i ].className == base->GetName() && fields[ i ].field.name.Icmp( name ) == 0 ) {
					blockType = type->GetModule()->GetTypeInfoByName( fields[ i ].blockClass );
					break;
				}
			}
		}
		type = blockType;
	}
	return type;
}

/*
================
idScriptFields::GetBlockTypes
================
*/
void idScriptFields::GetBlockTypes( const asITypeInfo *type, idStrList &types ) const {
	int i;

	for( ; type; type = type->GetBaseType() ) {
		for( i = 0; i < fields.Num(); i++ ) {
			if ( fields[ i ].blockClass.Length() && fields[ i ].className == type->GetName() ) {
				types.Append( fields[ i ].field.name );
			}
		}
	}
}
