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

#include "ShaderCompiler.h"

#include <SDL3/SDL.h>

#include "sys/platform.h"
#include "framework/FileSystem.h"

using Slang::ComPtr;

typedef SlangResult ( *createGlobalSession_t )( const SlangGlobalSessionDesc *desc, slang::IGlobalSession **session );
typedef ISlangBlob *( *createBlob_t )( const void *data, size_t size );

static createBlob_t createBlob = NULL;

#if defined( _WIN32 )
static const char *slangLibraries[] = { "slang-compiler.dll" };
#elif defined( __APPLE__ )
// SDL's base path is the Resources directory of the app
static const char *slangLibraries[] = { "../Frameworks/libslang-compiler.dylib", "libslang-compiler.dylib" };
#else
static const char *slangLibraries[] = { "libslang-compiler.so" };
#endif

/*
================
SetError
================
*/
static bool SetError( std::string &error, const std::string &what, slang::IBlob *diagnostics ) {
	error = what;
	if ( diagnostics != NULL && diagnostics->getBufferSize() > 0 ) {
		error += "\n";
		error += (const char *)diagnostics->getBufferPointer();
	}
	return false;
}

/*
================
idShaderCompiler::Init

The program isn't linked with the library, so that it still starts with OpenGL if it's missing
================
*/
bool idShaderCompiler::Init( bool useD3D12, std::string &error ) {
	// stays loaded until the program ends, because it can't be unloaded safely
	static createGlobalSession_t createGlobalSession = NULL;
	static std::string libraryDirectory;

	d3d12 = useD3D12;

	const std::string directory = SDL_GetBasePath() != NULL ? SDL_GetBasePath() : "";
	for ( const char *name : slangLibraries ) {
		if ( createGlobalSession != NULL ) {
			break;
		}
		if ( SDL_SharedObject *library = SDL_LoadObject( ( directory + name ).c_str() ) ) {
			createGlobalSession = (createGlobalSession_t)SDL_LoadFunction( library, "slang_createGlobalSession2" );
			createBlob = (createBlob_t)SDL_LoadFunction( library, "slang_createBlob" );
			const std::string path = directory + name;
			libraryDirectory = path.substr( 0, path.find_last_of( "/\\" ) );
		}
	}
	if ( createGlobalSession == NULL || createBlob == NULL ) {
		return SetError( error, std::string( "Can't load the shader compiler: " ) + SDL_GetError(), NULL );
	}

	const SlangGlobalSessionDesc desc = {};
	if ( SLANG_FAILED( createGlobalSession( &desc, global.writeRef() ) ) ) {
		return SetError( error, "The shader compiler doesn't start", NULL );
	}
	// slang-glslang optimizes shaders for Vulkan, DXC makes the ones for DirectX 12
	for ( const SlangPassThrough helper : { SLANG_PASS_THROUGH_GLSLANG, SLANG_PASS_THROUGH_SPIRV_OPT, SLANG_PASS_THROUGH_DXC } ) {
		global->setDownstreamCompilerPath( helper, libraryDirectory.c_str() );
	}
	return true;
}

/*
================
idShaderFiles

Lets the compiler read the files of modules through the engine's file system
================
*/
class idShaderFiles : public ISlangFileSystem {
public:
	SLANG_NO_THROW SlangResult SLANG_MCALL queryInterface( const SlangUUID &uuid, void **object ) override {
		*object = castAs( uuid );
		return *object != NULL ? SLANG_OK : SLANG_E_NO_INTERFACE;
	}
	// there is only one, which is never deleted
	SLANG_NO_THROW uint32_t SLANG_MCALL addRef() override { return 1; }
	SLANG_NO_THROW uint32_t SLANG_MCALL release() override { return 1; }

	SLANG_NO_THROW void *SLANG_MCALL castAs( const SlangUUID &uuid ) override {
		if ( uuid == ISlangUnknown::getTypeGuid() || uuid == ISlangCastable::getTypeGuid() || uuid == ISlangFileSystem::getTypeGuid() ) {
			return static_cast<ISlangFileSystem *>( this );
		}
		return NULL;
	}

	SLANG_NO_THROW SlangResult SLANG_MCALL loadFile( const char *path, ISlangBlob **blob ) override {
		void *file = NULL;
		const int length = fileSystem->ReadFile( path, &file );
		if ( file == NULL ) {
			return SLANG_E_NOT_FOUND;
		}
		*blob = createBlob( file, length );
		fileSystem->FreeFile( file );
		return *blob != NULL ? SLANG_OK : SLANG_FAIL;
	}

};

static idShaderFiles shaderFiles;

/*
================
idShaderCompiler::StartSession
================
*/
bool idShaderCompiler::StartSession( std::string &error ) {
	slang::TargetDesc target;
	target.format = d3d12 ? SLANG_DXIL : SLANG_SPIRV;
	target.profile = global->findProfile( d3d12 ? "sm_6_2" : "spirv_1_5" );

	// otherwise every entry point is called "main" in Vulkan
	slang::CompilerOptionEntry option;
	option.name = slang::CompilerOptionName::VulkanUseEntryPointName;
	option.value.intValue0 = 1;
	target.compilerOptionEntries = &option;
	target.compilerOptionEntryCount = 1;

	const char *searchPath = "shaders";

	slang::SessionDesc desc;
	desc.targets = &target;
	desc.targetCount = 1;
	desc.searchPaths = &searchPath;
	desc.searchPathCount = 1;
	desc.fileSystem = &shaderFiles;
	// how the engine and RBDOOM-3-BFG store matrices
	desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_ROW_MAJOR;

	if ( SLANG_FAILED( global->createSession( desc, session.writeRef() ) ) ) {
		return SetError( error, "The shader compiler doesn't support this graphics system", NULL );
	}
	return true;
}

/*
================
idShaderCompiler::Compile
================
*/
bool idShaderCompiler::Compile( const char *moduleName, const char *entryPoint, std::vector<uint8_t> &code, std::string &error ) {
	const std::string				fileName = std::string( "shaders/" ) + moduleName + ".slang";
	ComPtr<slang::IBlob>			diagnostics;
	ComPtr<slang::IEntryPoint>		entry;
	ComPtr<slang::IComponentType>	composite;
	ComPtr<slang::IComponentType>	program;
	ComPtr<slang::IBlob>			blob;

	if ( !session && !StartSession( error ) ) {
		return false;
	}

	slang::IModule *module = session->loadModule( moduleName, diagnostics.writeRef() );
	if ( module == NULL ) {
		return SetError( error, "Can't compile " + fileName, diagnostics );
	}
	if ( SLANG_FAILED( module->findEntryPointByName( entryPoint, entry.writeRef() ) ) ) {
		return SetError( error, fileName + " has no shader with the name " + entryPoint, NULL );
	}
	slang::IComponentType *parts[] = { module, entry };
	if ( SLANG_FAILED( session->createCompositeComponentType( parts, 2, composite.writeRef(), diagnostics.writeRef() ) )
		|| SLANG_FAILED( composite->link( program.writeRef(), diagnostics.writeRef() ) )
		|| SLANG_FAILED( program->getEntryPointCode( 0, 0, blob.writeRef(), diagnostics.writeRef() ) ) ) {
		return SetError( error, std::string( "Can't compile " ) + entryPoint + " in " + fileName, diagnostics );
	}
	const uint8_t *bytes = (const uint8_t *)blob->getBufferPointer();
	code.assign( bytes, bytes + blob->getBufferSize() );
	return true;
}
