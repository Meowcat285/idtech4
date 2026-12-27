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
#include "framework/DeclManager.h"
#include "framework/EventLoop.h"
#include "framework/FileSystem.h"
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
	virtual int				NumDeclTypes() const { return declManager->GetNumDeclTypes(); }
	virtual const char *	GetDeclTypeName( int type ) const { return declManager->GetDeclNameFromType( (declType_t)type ); }
	virtual int				NextDecl( int type, int index, editorDecl_t &decl );
	virtual unsigned char *	ReadImage( const char *name, int &width, int &height );
	virtual void			FreeImage( unsigned char *pixels );
	virtual const char *	GetMaterialImage( const char *name );

private:
	idStr					error;
	idStr					projectName;
	idStr					imageName;

	static idEditorHost *	host;

	static void				Print( const char *text ) { host->Print( text ); }
};

idEditorHost *				idEditorEngineLocal::host = NULL;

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
		// these crash because there is no OpenGL and no sound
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
