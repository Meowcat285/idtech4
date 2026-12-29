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
#include "framework/Common.h"
#include "framework/Console.h"
#include "framework/DeclEntityDef.h"
#include "framework/DeclManager.h"
#include "framework/DeclTable.h"
#include "framework/EventLoop.h"
#include "framework/FileSystem.h"
#include "framework/Game.h"
#include "framework/ParallelJobList.h"
#include "framework/Project.h"
#include "renderer/Material.h"
#include "renderer/RenderSystem.h"
#include "renderer/tr_local.h"
#include "sys/sys_sdl.h"
#include "tools/compilers/compiler_public.h"

#include "tools/editor/EditorEngine.h"
#include "tools/editor/EngineSystems.h"

// Common.cpp
extern void				( *editorPrint )( const char *text );
extern bool				editorFatalError;
extern void				Editor_LoadGame( void );
extern void				Editor_UnloadGame( void );

class idEditorEngineLocal : public idEditorEngine {
public:
							idEditorEngineLocal();

	virtual bool			Init( idEditorHost *host, const editorPaths_t &paths );
	virtual void			Shutdown();
	virtual const char *	GetError() const { return error; }
	virtual bool			HasFailed() const { return editorFatalError; }
	virtual const char *	GetProjectName() const { return projectName; }
	virtual void			Reload( bool scripts );
	virtual void			ExecuteCommand( const char *text );
	virtual void			ListCommands( idCommandVisitor &visitor );
	virtual void			ListArguments( const char *line, idArgumentVisitor &visitor );
	virtual int				NumDeclTypes() const { return declManager->GetNumDeclTypes(); }
	virtual const char *	GetDeclTypeName( int type ) const { return declManager->GetDeclNameFromType( (declType_t)type ); }
	virtual int				NextDecl( int type, int index, editorDecl_t &decl );
	virtual const char *	GetDeclText( const char *type, const char *name );
	virtual bool			CheckDeclText( const char *type, const char *name, const char *text );
	virtual bool			ParseDecl( const char *type, const char *text, idDeclVisitor &visitor );
	virtual bool			GetDeclFields( const char *type, const char *name, const char *text, const char *blockPath, idFieldVisitor &visitor );
	virtual bool			GetEntityClass( int index, editorClass_t &entityClass );
	virtual const char *	FormatWord( const char *word, bool isValue );
	virtual const char *	GetDeclTypeDescription( int type ) const;
	virtual bool			IsScriptDeclType( int type ) const { return gameEdit->GetScriptDeclDescription( GetDeclTypeName( type ) ) != NULL; }
	virtual const char *	GetDeclFolder( const char *type );
	virtual void			ReloadDeclFile( const char *fileName );
	virtual unsigned char *	ReadImage( const char *name, int &width, int &height );
	virtual void			FreeImage( unsigned char *pixels );
	virtual const char *	GetMaterialImage( const char *name );
	virtual void			SampleCurve( editorCurve_t &curve, const float *inputs, float *outputs, int num );

private:
	idStr					error;
	idStr					projectName;
	idStr					imageName;

	idStr					declText;
	idStr					word;

	static idEditorHost *	host;
	static idStr *			messages;			// collects the messages of a parser instead of showing them

	// the command system calls plain functions
	static idCommandVisitor *	commandVisitor;
	static idArgumentVisitor *	argumentVisitor;

	static void				Print( const char *text );
	static void				VisitCommand( const char *name );
	static void				VisitCVar( const char *name );
	static void				VisitArgument( const char *line ) { argumentVisitor->Argument( line ); }
	bool					ParseBlock( const char *text, idDeclBlock &block );
	bool					GetLevelFields( const char *type, const char *text, idFieldList &fields, idFieldVisitor &visitor );
	const idDeclEntityDef *	InheritedEntityDef( const idDeclBlock &block );
};

idEditorHost *				idEditorEngineLocal::host = NULL;
idStr *						idEditorEngineLocal::messages = NULL;
idCommandVisitor *			idEditorEngineLocal::commandVisitor = NULL;
idArgumentVisitor *			idEditorEngineLocal::argumentVisitor = NULL;

static_assert( (int)NUM_EDITFIELDS == (int)NUM_FIELD_TYPES, "editorFieldType_t has to be the same as fieldType_t" );

static idEditorEngineLocal	editorEngineLocal;
idEditorEngine *			editorEngine = &editorEngineLocal;

/*
================
Editor_InitSystems

The parts of idCommonLocal::Init() and InitGame() that every tool with Qt needs. Those can't be used
themselves, because they also start a session and open an SDL window.
================
*/
void Editor_InitSystems( const char *basePath, const char *savePath, const char *project ) {
	// SDL only provides threads and timers here. If its video part was started too, it would
	// compete with Qt for the application's events, especially on macOS.
	SDL_Init( 0 );
	Sys_InitThreads();

	idLib::sys			= sys;
	idLib::common		= common;
	idLib::cvarSystem	= cvarSystem;
	idLib::fileSystem	= fileSystem;
	idLib::Init();

	cmdSystem->Init();
	cvarSystem->Init();
	idCVar::RegisterStaticVars();
	statSystem->Init();

	cvarSystem->SetCVarString( "fs_basepath", basePath );
	cvarSystem->SetCVarString( "fs_savepath", savePath );
	cvarSystem->SetCVarString( "fs_configpath", savePath );
	cvarSystem->SetCVarString( "fs_project", project );
	cvarSystem->SetCVarBool( "s_noSound", true );
	cvarSystem->SetCVarBool( "r_fullscreen", false );
#ifdef _WIN32
	cvarSystem->SetCVarBool( "win_outputEditString", false );	// the early console window is never created
#endif

	idSIMD::InitProcessor( "doom", false );
	parallelJobManager->Init();

	console->Init();
	fileSystem->Init();
	declManager->Init();
	MapCompiler_Init();
	renderSystem->Init();
	eventLoop->Init();
}

/*
================
Editor_ShutdownSystems
================
*/
void Editor_ShutdownSystems( void ) {
	renderSystem->Shutdown();
	eventLoop->Shutdown();
	declManager->Shutdown();
	Editor_UnloadGame();
	fileSystem->Shutdown( false );
	console->Shutdown();
	parallelJobManager->Shutdown();
	cvarSystem->Shutdown();
	cmdSystem->Shutdown();
	idLib::ShutDown();
	Sys_ShutdownThreads();
	SDL_Quit();
}

/*
================
idEditorEngineLocal::idEditorEngineLocal
================
*/
idEditorEngineLocal::idEditorEngineLocal() {
}

/*
================
idEditorEngineLocal::Init
================
*/
bool idEditorEngineLocal::Init( idEditorHost *newHost, const editorPaths_t &paths ) {
	host = newHost;
	editorPrint = Print;

	try {
		Editor_InitSystems( paths.engine, paths.save, paths.project );
		cvarSystem->SetCVarString( "fs_gameDllPath", paths.gameLibrary );
		Editor_LoadGame();
		// these crash because there is no renderer and no sound
		cmdSystem->RemoveFlaggedCommands( CMD_FL_RENDERER | CMD_FL_SOUND );
		projectName = fileSystem->GetProject().GetName();
	}
	catch( idException &e ) {
		error = e.error;
		return false;
	}
	return true;
}

/*
================
idEditorEngineLocal::Shutdown
================
*/
void idEditorEngineLocal::Shutdown() {
	if ( editorFatalError ) {
		// it's unknown what still works
		return;
	}
	// these can't outlive the string memory of idLib
	error.Clear();
	projectName.Clear();
	imageName.Clear();
	declText.Clear();
	word.Clear();
	editorPrint = NULL;
	Editor_ShutdownSystems();
}

/*
================
idEditorEngineLocal::Reload
================
*/
void idEditorEngineLocal::Reload( bool scripts ) {
	try {
		// decls of a type that the scripts add need the scripts first
		if ( scripts ) {
			fileSystem->ClearDirCache();
			cmdSystem->BufferCommandText( CMD_EXEC_NOW, "reloadScripts\n" );
		}
		declManager->Reload( false );
	}
	catch( idException &e ) {
		error = e.error;
	}
}

/*
================
idEditorEngineLocal::ExecuteCommand
================
*/
void idEditorEngineLocal::ExecuteCommand( const char *text ) {
	try {
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "%s\n", text ) );
		cmdSystem->ExecuteCommandBuffer();
	}
	catch( idException &e ) {
		error = e.error;
	}
}

/*
================
idEditorEngineLocal::VisitCommand
================
*/
void idEditorEngineLocal::VisitCommand( const char *name ) {
	editorCommand_t command;

	memset( &command, 0, sizeof( command ) );
	command.name			= name;
	command.description		= cmdSystem->GetDescription( name );
	command.value			= "";
	command.defaultValue	= "";
	command.options			= "";
	commandVisitor->Command( command );
}

/*
================
idEditorEngineLocal::VisitCVar
================
*/
void idEditorEngineLocal::VisitCVar( const char *name ) {
	const idCVar *	cvar = cvarSystem->Find( name );
	const char **	strings = cvar->GetValueStrings();
	const bool		hasRange = cvar->GetMinValue() < cvar->GetMaxValue();
	idStr			options;
	editorCommand_t	command;

	for ( int i = 0; strings && strings[ i ]; i++ ) {
		options += i ? ";" : "";
		options += strings[ i ];
	}
	command.name			= name;
	command.description		= cvar->GetDescription();
	command.isCVar			= true;
	command.type			= ( cvar->GetFlags() & CVAR_BOOL ) ? EDITFIELD_BOOL : ( cvar->GetFlags() & CVAR_INTEGER ) ? EDITFIELD_INT
								: ( cvar->GetFlags() & CVAR_FLOAT ) ? EDITFIELD_FLOAT : EDITFIELD_STRING;
	command.isReadOnly		= ( cvar->GetFlags() & ( CVAR_ROM | CVAR_INIT ) ) != 0;
	command.value			= cvar->GetString();
	command.defaultValue	= cvarSystem->GetCVarDefault( name );
	command.options			= options;
	command.valueMin		= hasRange ? cvar->GetMinValue() : 0.0f;
	command.valueMax		= hasRange ? cvar->GetMaxValue() : 0.0f;
	commandVisitor->Command( command );
}

/*
================
idEditorEngineLocal::ListCommands
================
*/
void idEditorEngineLocal::ListCommands( idCommandVisitor &visitor ) {
	commandVisitor = &visitor;
	cmdSystem->CommandCompletion( VisitCommand );
	cvarSystem->CommandCompletion( VisitCVar );
	commandVisitor = NULL;
}

/*
================
idEditorEngineLocal::ListArguments
================
*/
void idEditorEngineLocal::ListArguments( const char *line, idArgumentVisitor &visitor ) {
	argumentVisitor = &visitor;
	try {
		cmdSystem->ArgCompletion( line, VisitArgument );
		cvarSystem->ArgCompletion( line, VisitArgument );
	}
	catch( idException &e ) {
		error = e.error;
	}
	argumentVisitor = NULL;
}

/*
================
DeclLine

The text of a decl starts right after the one before it, so there can be comments first
================
*/
static int DeclLine( const idDecl *decl ) {
	idLexer			src( DECL_LEXER_FLAGS | LEXFL_NOERRORS | LEXFL_NOWARNINGS );
	idToken			token;
	idList<char>	text;

	text.SetNum( decl->GetTextLength() + 1 );
	decl->GetText( text.Ptr() );
	if ( !src.LoadMemory( text.Ptr(), decl->GetTextLength(), decl->GetFileName(), decl->GetLineNum() ) || !src.ReadToken( &token ) ) {
		return decl->GetLineNum();
	}
	return token.line;
}

/*
================
idEditorEngineLocal::NextDecl
================
*/
int idEditorEngineLocal::NextDecl( int type, int index, editorDecl_t &out ) {
	const declType_t declType = (declType_t)type;

	try {
		while( ++index < declManager->GetNumDecls( declType ) ) {
			const idDecl *decl = declManager->DeclByIndex( declType, index, false );
			if ( decl->IsImplicit() ) {
				continue;
			}
			out.type		= type;
			out.name		= decl->GetName();
			out.fileName	= decl->GetFileName();
			out.line		= DeclLine( decl );
			return index;
		}
	}
	catch( idException &e ) {
		error = e.error;
	}
	return -1;
}

/*
================
idEditorEngineLocal::Print
================
*/
void idEditorEngineLocal::Print( const char *text ) {
	if ( messages ) {
		messages->Append( text );
	} else {
		host->Print( text );
	}
}

/*
================
idEditorEngineLocal::GetDeclText
================
*/
const char *idEditorEngineLocal::GetDeclText( const char *type, const char *name ) {
	try {
		const declType_t declType = declManager->GetDeclTypeFromName( type );
		const idDecl *decl = ( declType == DECL_MAX_TYPES ) ? NULL : declManager->FindDeclWithoutParsing( declType, name, false );
		if ( !decl || decl->IsImplicit() ) {
			return NULL;
		}
		idList<char> text;
		text.SetNum( decl->GetTextLength() + 1 );
		decl->GetText( text.Ptr() );
		declText = text.Ptr();
		return declText;
	}
	catch( idException &e ) {
		error = e.error;
	}
	return NULL;
}

/*
================
idEditorEngineLocal::CheckDeclText
================
*/
bool idEditorEngineLocal::CheckDeclText( const char *type, const char *name, const char *text ) {
	idLexer		src( DECL_LEXER_FLAGS | LEXFL_NOERRORS | LEXFL_NOWARNINGS );
	idToken		token;
	idStr		words[ 2 ];
	int			numWords = 0;
	int			depth = 0;

	src.LoadMemory( text, idStr::Length( text ), name );
	while( src.ReadToken( &token ) ) {
		const bool isPunctuation = ( token.type != TT_STRING );
		if ( isPunctuation && token == "{" ) {
			depth++;
		} else if ( isPunctuation && token == "}" ) {
			if ( --depth <= 0 ) {
				break;
			}
		} else if ( depth == 0 ) {
			if ( numWords < 2 ) {
				words[ numWords ] = token;
			}
			numWords++;
		}
	}
	idStr wanted = name;
	idStr found = words[ numWords > 1 ? 1 : 0 ];
	wanted.BackSlashesToSlashes();
	found.BackSlashesToSlashes();

	if ( depth < 0 || numWords == 0 || numWords > 2 || ( numWords == 2 && words[ 0 ].Icmp( type ) != 0 ) || found.Icmp( wanted ) != 0 ) {
		error = va( "The text has to start with: %s %s {", type, name );
	} else if ( depth > 0 || src.HadError() ) {
		error = "A closing } or a quote is missing.";
	} else if ( src.ReadToken( &token ) ) {
		error = va( "There is more text after the closing }, in line %d.", token.line );
	} else {
		return true;
	}
	return false;
}

/*
================
idEditorEngineLocal::ParseBlock
================
*/
bool idEditorEngineLocal::ParseBlock( const char *text, idDeclBlock &block ) {
	idStr	collected;
	bool	valid = false;

	messages = &collected;
	try {
		valid = block.ParseDecl( text, idStr::Length( text ), "decl", 1 );
	}
	catch( idException &e ) {
		collected = e.error;
	}
	messages = NULL;
	if ( !valid ) {
		collected.RemoveColors();
		collected.StripTrailingWhitespace();
		error = collected;
	}
	return valid;
}

/*
================
VisitBlock
================
*/
static void VisitBlock( const idDeclBlock &block, idDeclVisitor &visitor ) {
	int value = 0;

	visitor.BeginBlock( block.GetType(), block.GetName(), block.GetStart(), block.GetBodyStart(), block.GetEnd() );
	for( int i = 0; i <= block.NumBlocks(); i++ ) {
		// the values before this block, and after the last one the rest
		for( ; value < block.NumValues(); value++ ) {
			const declValue_t &v = block.GetValue( value );
			if ( i < block.NumBlocks() && v.start > block.GetBlock( i ).GetStart() ) {
				break;
			}
			visitor.Value( v.key, v.value, v.start, v.valueStart, v.end );
		}
		if ( i < block.NumBlocks() ) {
			VisitBlock( block.GetBlock( i ), visitor );
		}
	}
	visitor.EndBlock();
}

/*
================
idEditorEngineLocal::ParseDecl
================
*/
bool idEditorEngineLocal::ParseDecl( const char *type, const char *text, idDeclVisitor &visitor ) {
	idDeclBlock block;

	if ( declManager->GetDeclTypeFromName( type ) == idMaterial::DeclType() ) {
		error = "Materials have a format of their own.";
		return false;
	}
	if ( !ParseBlock( text, block ) ) {
		return false;
	}
	VisitBlock( block, visitor );
	return true;
}

/*
================
idEditorEngineLocal::InheritedEntityDef

An entityDef with everything that the one in the text gets from others, and what its fields depend on
================
*/
const idDeclEntityDef *idEditorEngineLocal::InheritedEntityDef( const idDeclBlock &block ) {
	idDeclBlock	inherited;
	idStr		text;

	inherited.SetType( "entityDef" );
	inherited.SetName( "_editor" );
	for( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );
		if ( value.key.Icmpn( "inherit", 7 ) == 0 || value.key.Icmp( "spawnclass" ) == 0 || value.key.Icmpn( "editor_", 7 ) == 0 ) {
			inherited.AddValue( value.key, value.value );
		}
	}
	inherited.Write( text );

	// it isn't in any file, so no list shows it
	idDecl *decl = const_cast<idDecl *>( declManager->FindType( idDeclEntityDef::DeclType(), "_editor", true ) );
	decl->FreeData();
	decl->Parse( text, text.Length() );
	return static_cast<const idDeclEntityDef *>( decl );
}

/*
===============================================================================

	What is in a level can be edited like a decl, with the types levelEntity,
	levelModel, levelPrefab, levelVolume and levelShape. levelInside is something in
	a prefab, see levelInside_t

===============================================================================
*/

FIELD_TABLE( levelModel )
	FIELD(			"model",		FIELD_MODEL,	"",			"file of the model" )
	FIELD(			"origin",		FIELD_VECTOR,	"0 0 0",	"position" )
	FIELD_RANGE(	"angle",		FIELD_FLOAT,	"0",		"turns it around the Z axis, in degrees", 0.0f, 360.0f )
	FIELD_OPTIONS(	"skin",			FIELD_DECL,		"",			"replaces its materials", "skin" )
	FIELD(			"merge",		FIELD_BOOL,		"0",		"drawn together with the meshes of the level. For models that are only there once or twice" )
	FIELD(			"noshadows",	FIELD_BOOL,		"0",		"casts no shadow" )
	FIELD(			"solid",		FIELD_BOOL,		"1",		"things collide with it" )
	FIELD(			"clipmodel",	FIELD_MODEL,	"",			"another model for collisions, such as one with fewer triangles" )
END_FIELD_TABLE

FIELD_TABLE( levelPrefab )
	FIELD_OPTIONS(	"source",		FIELD_FILE,		"",			"file of the prefab", "prefab;level" )
	FIELD(			"origin",		FIELD_VECTOR,	"0 0 0",	"position" )
	FIELD_RANGE(	"angle",		FIELD_FLOAT,	"0",		"turns it around the Z axis, in degrees", 0.0f, 360.0f )
	FIELD_OPTIONS(	"load",			FIELD_CHOICE,	"always",	"when it's loaded: together with the level, or when a script needs it", "always;script" )
END_FIELD_TABLE

FIELD_TABLE( levelVolume )
	FIELD_OPTIONS(	"material",		FIELD_DECL,		"",			"decides what the volume does, like a trigger or something that only stops players", "material" )
END_FIELD_TABLE

// leaves out what a block has another value for
class idOtherKeysVisitor : public idFieldVisitor {
public:
							idOtherKeysVisitor( idFieldVisitor &fieldVisitor, const idDeclBlock &otherValues ) : visitor( fieldVisitor ), values( otherValues ) {}

	virtual void			Field( const editorField_t &field ) { visitor.Field( field ); }
	virtual void			BlockType( const char *type ) { visitor.BlockType( type ); }
	virtual void			Inherited( const char *key, const char *value ) {
								if ( !values.HasKey( key ) ) {
									visitor.Inherited( key, value );
								}
							}

private:
	idFieldVisitor &		visitor;
	const idDeclBlock &		values;
};

/*
================
idEditorEngineLocal::GetLevelFields

Returns false if it isn't the type of something in a level
================
*/
bool idEditorEngineLocal::GetLevelFields( const char *type, const char *text, idFieldList &fields, idFieldVisitor &visitor ) {
	const char *	className;
	idDeclBlock		block;

	if ( idStr::Icmpn( type, "level", 5 ) != 0 || declManager->GetDeclTypeFromName( type ) != DECL_MAX_TYPES || !ParseBlock( text, block ) ) {
		return false;
	}
	if ( idStr::Icmp( type, "levelShape" ) == 0 ) {
		idFieldList	settings;
		idField		size;
		size.name = "size";
		size.type = FIELD_VECTOR;
		size.description = "size of the box that it fills";
		fields.Add( size );
		gameEdit->GetMeshShapeFields( block.GetName(), settings );
		for( int i = 0; i < settings.Num(); i++ ) {
			fields.Add( settings[ i ] );
		}
		return true;
	}
	if ( idStr::Icmp( type, "levelInside" ) == 0 && block.NumBlocks() ) {
		// the values from the prefab are what the other keys have otherwise
		const idDeclBlock &	values = block.GetBlock( 0 );
		const bool			isModel = ( idStr::Icmp( values.GetType(), "model" ) == 0 );
		idStr				valuesText;
		idOtherKeysVisitor	others( visitor, values );

		values.Write( valuesText );
		if ( !GetLevelFields( isModel ? "levelModel" : "levelEntity", valuesText, fields, others ) ) {
			return false;
		}
		for( int i = 0; i < values.NumValues(); i++ ) {
			const declValue_t &	value = values.GetValue( i );
			const int			index = fields.Find( value.key );
			if ( index != -1 ) {
				fields[ index ].defaultValue = value.value;
			} else if ( value.key.Icmp( "classname" ) != 0 ) {
				visitor.Inherited( value.key, value.value );
			}
		}
		return true;
	}
	if ( idStr::Icmp( type, "levelEntity" ) != 0 ) {
		return fields.AddTable( type );
	}

	className = block.GetString( "classname" );
	const idDict *dict = gameEdit->FindEntityDefDict( className, false );
	if ( !dict ) {
		return true;
	}
	gameEdit->GetEntityFields( className, fields );
	for( int i = 0; i < fields.Num(); i++ ) {
		if ( fields[ i ].source.Length() == 0 ) {
			fields[ i ].source = "Entity";
		}
	}
	for( int i = 0; i < dict->GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = dict->GetKeyVal( i );
		const idStr &key = kv->GetKey();
		if ( fields.Find( key ) == -1 && key.Icmpn( "editor_", 7 ) != 0 && key.Icmp( "classname" ) != 0 && key.Icmp( "spawnclass" ) != 0 && key.Icmp( "inherit" ) != 0 ) {
			visitor.Inherited( key, kv->GetValue() );
		}
	}
	return true;
}

/*
================
idEditorEngineLocal::GetDeclFields
================
*/
bool idEditorEngineLocal::GetDeclFields( const char *type, const char *name, const char *text, const char *blockPath, idFieldVisitor &visitor ) {
	idFieldList		fields;
	idStrList		types;
	idDeclBlock		block;
	bool			found = false;
	int				i, j;

	const declType_t declType = declManager->GetDeclTypeFromName( type );
	if ( declType == idMaterial::DeclType() ) {
		return false;
	}
	try {
		if ( declType == DECL_MAX_TYPES ) {
			if ( !GetLevelFields( type, text, fields, visitor ) ) {
				return false;
			}
			found = true;
		} else if ( declType == idDeclEntityDef::DeclType() ) {
			if ( blockPath[0] || !ParseBlock( text, block ) ) {
				return false;
			}
			const idDict &dict = InheritedEntityDef( block )->dict;
			gameEdit->GetEntityFields( "_editor", fields );
			for( i = 0; i < dict.GetNumKeyVals(); i++ ) {
				const idKeyValue *kv = dict.GetKeyVal( i );
				const int own = block.FindValue( kv->GetKey() );
				const bool isOwn = own != -1 && block.GetValue( own ).value.Cmp( kv->GetValue() ) == 0;
				if ( kv->GetKey().Icmp( "classname" ) != 0 && !isOwn && fields.Find( kv->GetKey() ) == -1 ) {
					visitor.Inherited( kv->GetKey(), kv->GetValue() );
				}
			}
			found = true;
		} else {
			const idDecl *decl = declManager->FindDeclWithoutParsing( declType, name, true );
			found = decl->GetBlockFields( blockPath, fields );
			decl->GetBlockTypes( blockPath, types );
		}
	}
	catch( idException &e ) {
		error = e.error;
		return false;
	}

	for( i = 0; i < fields.Num(); i++ ) {
		const idField &	field = fields[ i ];
		editorField_t	out;
		idStr			options;

		for( j = 0; j < field.options.Num(); j++ ) {
			options += j ? ";" : "";
			options += field.options[ j ];
		}
		out.name			= field.name;
		out.type			= (editorFieldType_t)field.type;
		out.defaultValue	= field.defaultValue;
		out.description		= field.description;
		out.options			= options;
		out.valueMin		= field.valueMin;
		out.valueMax		= field.valueMax;
		out.isList			= field.isList;
		out.source			= field.source;
		visitor.Field( out );
	}
	for( i = 0; i < types.Num(); i++ ) {
		visitor.BlockType( types[ i ] );
	}
	return found || types.Num() > 0;
}

/*
================
idEditorEngineLocal::GetEntityClass
================
*/
bool idEditorEngineLocal::GetEntityClass( int index, editorClass_t &entityClass ) {
	entityClass_t found;

	if ( !gameEdit->GetEntityClass( index, found ) ) {
		return false;
	}
	entityClass.name		= found.name;
	entityClass.baseName	= found.baseName;
	entityClass.isScript	= found.isScript;
	return true;
}

/*
================
idEditorEngineLocal::FormatWord
================
*/
const char *idEditorEngineLocal::FormatWord( const char *text, bool isValue ) {
	word.Clear();
	idDeclBlock::AppendWord( word, text, isValue );
	return word;
}

/*
================
idEditorEngineLocal::GetDeclTypeDescription
================
*/
const char *idEditorEngineLocal::GetDeclTypeDescription( int type ) const {
	const char *description = gameEdit->GetScriptDeclDescription( GetDeclTypeName( type ) );

	return description ? description : declManager->GetDeclTypeDescription( (declType_t)type );
}

/*
================
idEditorEngineLocal::GetDeclFolder
================
*/
const char *idEditorEngineLocal::GetDeclFolder( const char *type ) {
	const declType_t declType = declManager->GetDeclTypeFromName( type );

	return ( declType == DECL_MAX_TYPES ) ? NULL : declManager->GetDeclFolder( declType );
}

/*
================
idEditorEngineLocal::ReloadDeclFile
================
*/
void idEditorEngineLocal::ReloadDeclFile( const char *fileName ) {
	try {
		// finds it if it's new
		declManager->Reload( false );
		declManager->ReloadFile( fileName, true );
	}
	catch( idException &e ) {
		error = e.error;
	}
}

/*
================
idEditorEngineLocal::ReadImage
================
*/
unsigned char *idEditorEngineLocal::ReadImage( const char *name, int &width, int &height ) {
	byte *			pixels = NULL;
	ID_TIME_T		timestamp;

	width = height = 0;
	try {
		R_LoadImageProgram( name, &pixels, &width, &height, &timestamp );
	}
	catch( idException &e ) {
		error = e.error;
		return NULL;
	}
	return pixels;
}

/*
================
idEditorEngineLocal::FreeImage
================
*/
void idEditorEngineLocal::FreeImage( unsigned char *pixels ) {
	if ( pixels ) {
		R_StaticFree( pixels );
	}
}

/*
================
idEditorEngineLocal::GetMaterialImage
================
*/
const char *idEditorEngineLocal::GetMaterialImage( const char *name ) {
	imageName.Clear();
	try {
		const idMaterial *material = declManager->FindMaterial( name, false );
		idImage *image = material ? material->GetEditorImage() : NULL;
		// names with an underscore are images that the engine makes itself
		if ( image && image->imgName[0] != '_' ) {
			imageName = image->imgName;
		}
	}
	catch( idException &e ) {
		error = e.error;
	}
	return imageName;
}

/*
================
idEditorEngineLocal::SampleCurve
================
*/
void idEditorEngineLocal::SampleCurve( editorCurve_t &curve, const float *inputs, float *outputs, int num ) {
	idTableCurve	table;
	idDeclBlock		block;

	block.SetValue( "type", curve.type );
	block.SetMembers( "idTableCurve", &table );
	table.clamp = curve.clamp;
	table.xMin = curve.xMin;
	table.xMax = curve.xMax;
	table.yMin = curve.yMin;
	table.yMax = curve.yMax;
	for( int i = 0; i < curve.numPoints; i++ ) {
		table.AddPoint( curve.points[ i * 2 ], curve.points[ i * 2 + 1 ] );
	}
	table.Finish();
	curve.xMin = table.xMin;
	curve.xMax = table.xMax;
	for( int i = 0; i < num; i++ ) {
		outputs[ i ] = table.Evaluate( inputs[ i ] );
	}
}
