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

#include <slang-tag-version.h>

#include "sys/platform.h"
#include "idlib/hashing/MD5.h"
#include "framework/FileSystem.h"

using Slang::ComPtr;

typedef SlangResult ( *createGlobalSession_t )( const SlangGlobalSessionDesc *desc, slang::IGlobalSession **session );
typedef ISlangBlob *( *createBlob_t )( const void *data, size_t size );

static createBlob_t createBlob = NULL;

// The functions that tell what is in a shader. slang.h would call them directly, which needs a program that is
// linked with the library
#define SLANG_FUNCTIONS( function )								\
	function( spReflection_GetParameterCount )					\
	function( spReflection_GetParameterByIndex )				\
	function( spReflectionVariableLayout_GetVariable )			\
	function( spReflectionVariableLayout_GetTypeLayout )		\
	function( spReflectionVariableLayout_GetOffset )			\
	function( spReflectionVariable_GetName )					\
	function( spReflectionVariable_GetType )					\
	function( spReflectionVariable_FindUserAttributeByName )	\
	function( spReflectionTypeLayout_GetElementVarLayout )		\
	function( spReflectionTypeLayout_GetType )					\
	function( spReflectionTypeLayout_getKind )					\
	function( spReflectionTypeLayout_GetSize )					\
	function( spReflectionTypeLayout_GetFieldCount )			\
	function( spReflectionTypeLayout_GetFieldByIndex )			\
	function( spReflectionType_FindUserAttributeByName )		\
	function( spReflectionType_GetScalarType )					\
	function( spReflectionType_GetResourceShape )				\
	function( spReflectionType_GetElementCount )				\
	function( spReflectionUserAttribute_GetArgumentValueFloat )	\
	function( spReflectionUserAttribute_GetArgumentValueString )

static struct {
#define DECLARE_FUNCTION( name ) decltype( &::name ) name;
	SLANG_FUNCTIONS( DECLARE_FUNCTION )
#undef DECLARE_FUNCTION
	// a method of slang::VariableReflection, and there is no C function that also works for vectors
	SlangResult ( *getDefaultValueBlob )( SlangReflectionVariable *variable, ISlangBlob **blob );
} reflection;

#if defined( _MSC_VER )
static const char *getDefaultValueBlobName = "?getDefaultValueBlob@VariableReflection@slang@@QEAAHPEAPEAUISlangBlob@@@Z";
#else
static const char *getDefaultValueBlobName = "_ZN5slang18VariableReflection19getDefaultValueBlobEPP10ISlangBlob";
#endif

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
================
*/
void idShaderCompiler::Init( bool useD3D12 ) {
	d3d12 = useD3D12;
	ForgetFiles();
	compiledModules.clear();
}

/*
================
idShaderCompiler::GetVersion
================
*/
std::string idShaderCompiler::GetVersion() {
	return SLANG_TAG_VERSION;
}

/*
================
idShaderCompiler::Start

The program isn't linked with the library, so that it can print an error if it's missing
================
*/
bool idShaderCompiler::Start( std::string &error ) {
	// stays loaded until the program ends, because it can't be unloaded safely
	static createGlobalSession_t createGlobalSession = NULL;
	static std::string libraryDirectory;

	if ( global != nullptr ) {
		return true;
	}

	const std::string directory = SDL_GetBasePath() != NULL ? SDL_GetBasePath() : "";
	for ( const char *name : slangLibraries ) {
		if ( createGlobalSession != NULL ) {
			break;
		}
		if ( SDL_SharedObject *library = SDL_LoadObject( ( directory + name ).c_str() ) ) {
			createGlobalSession = (createGlobalSession_t)SDL_LoadFunction( library, "slang_createGlobalSession2" );
			createBlob = (createBlob_t)SDL_LoadFunction( library, "slang_createBlob" );
			const char *missing = NULL;
#define LOAD_FUNCTION( name )																	\
			reflection.name = (decltype( reflection.name ))SDL_LoadFunction( library, #name );	\
			if ( reflection.name == NULL ) {													\
				missing = #name;																\
			}
			SLANG_FUNCTIONS( LOAD_FUNCTION )
#undef LOAD_FUNCTION
			reflection.getDefaultValueBlob = (decltype( reflection.getDefaultValueBlob ))SDL_LoadFunction( library, getDefaultValueBlobName );
			if ( reflection.getDefaultValueBlob == NULL ) {
				missing = "getDefaultValueBlob";
			}
			if ( missing != NULL ) {
				createGlobalSession = NULL;
				return SetError( error, directory + name + " is another version than the engine needs. It has no " + missing, NULL );
			}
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
		void *contents = NULL;
		const shaderFile_t file = idShaderCompiler::ReadShaderFile( path, &contents );
		if ( files != NULL ) {
			( *files )[path] = file;
		}
		if ( contents == NULL ) {
			return SLANG_E_NOT_FOUND;
		}
		*blob = createBlob( contents, file.length );
		fileSystem->FreeFile( contents );
		return *blob != NULL ? SLANG_OK : SLANG_FAIL;
	}

	shaderFiles_t *			files = NULL;		// where to remember what is read
};

static idShaderFiles shaderFiles;

/*
================
idShaderCompiler::ForgetFiles
================
*/
void idShaderCompiler::ForgetFiles() {
	session = nullptr;
	files.clear();
	shaders.clear();
	hasNewShaders = false;
}

/*
================
idShaderCompiler::ReadShaderFile
================
*/
shaderFile_t idShaderCompiler::ReadShaderFile( const char *name, void **contents ) {
	shaderFile_t	file;
	void *			buffer = NULL;
	ID_TIME_T		time = 0;
	const int		length = fileSystem->ReadFile( name, &buffer, &time );

	if ( buffer != NULL ) {
		file.time = (long long)time;
		file.length = length;
		file.checksum = MD5_BlockChecksum( buffer, length );
		if ( contents == NULL ) {
			fileSystem->FreeFile( buffer );
		}
	}
	if ( contents != NULL ) {
		*contents = buffer;
	}
	return file;
}

/*
================
idShaderCompiler::HaveChanged
================
*/
bool idShaderCompiler::HaveChanged( const shaderFiles_t &files ) {
	for ( const auto &file : files ) {
		ID_TIME_T time = 0;
		const int length = fileSystem->ReadFile( file.first.c_str(), NULL, &time );
		// Some editors delete a file before they write it again
		if ( length > 0 && ( length != file.second.length || (long long)time != file.second.time ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idShaderCompiler::CreateSession
================
*/
bool idShaderCompiler::CreateSession( ComPtr<slang::ISession> &newSession, std::string &error ) {
	if ( !Start( error ) ) {
		return false;
	}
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

	if ( SLANG_FAILED( global->createSession( desc, newSession.writeRef() ) ) ) {
		return SetError( error, "The shader compiler doesn't support this graphics system", NULL );
	}
	return true;
}

/*
================
idShaderCompiler::GetCode
================
*/
bool idShaderCompiler::GetCode( slang::ISession *session, slang::IModule *module, const char *entryPoint, const std::string &fileName,
								std::vector<uint8_t> &code, std::string &error ) {
	ComPtr<slang::IBlob>			diagnostics;
	ComPtr<slang::IEntryPoint>		entry;
	ComPtr<slang::IComponentType>	composite;
	ComPtr<slang::IComponentType>	program;
	ComPtr<slang::IBlob>			blob;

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
	numCompiled++;
	return true;
}

/*
================
idShaderCompiler::Compile
================
*/
bool idShaderCompiler::Compile( const char *moduleName, const char *entryPoint, std::vector<uint8_t> &code, std::string &error ) {
	const std::string		fileName = std::string( "shaders/" ) + moduleName + ".slang";
	const std::string		shaderName = std::string( moduleName ) + " " + entryPoint;
	ComPtr<slang::IBlob>	diagnostics;

	const auto cached = shaders.find( shaderName );
	if ( cached != shaders.end() ) {
		code = cached->second;
		return true;
	}
	if ( !session && !CreateSession( session, error ) ) {
		return false;
	}
	shaderFiles.files = &files;
	slang::IModule *module = session->loadModule( moduleName, diagnostics.writeRef() );
	shaderFiles.files = NULL;
	if ( module == NULL ) {
		return SetError( error, "Can't compile " + fileName, diagnostics );
	}
	if ( !GetCode( session, module, entryPoint, fileName, code, error ) ) {
		return false;
	}
	shaders[shaderName] = code;
	hasNewShaders = true;
	return true;
}

/*
===============================================================================

	Material models

===============================================================================
*/

/*
================
idShaderCompiler::CompileEngineModules

Every model gets a session of its own, because those never read a file again. This keeps them from compiling the
engine's modules each time
================
*/
bool idShaderCompiler::CompileEngineModules( std::string &error ) {
	// in this order, because each one can import those before it
	static const char *names[] = { "common", "shadow", "probe", "material", "materialpass" };

	if ( !compiledModules.empty() && !HaveChanged( moduleFiles ) ) {
		return true;
	}
	compiledModules.clear();
	moduleFiles.clear();

	ComPtr<slang::ISession> moduleSession;
	if ( !CreateSession( moduleSession, error ) ) {
		return false;
	}
	for ( const char *name : names ) {
		ComPtr<slang::IBlob> diagnostics;
		shaderFiles.files = &moduleFiles;
		slang::IModule *module = moduleSession->loadModule( name, diagnostics.writeRef() );
		shaderFiles.files = NULL;
		if ( module == NULL || SLANG_FAILED( module->serialize( compiledModules[name].writeRef() ) ) ) {
			compiledModules.clear();
			return SetError( error, std::string( "Can't compile shaders/" ) + name + ".slang", diagnostics );
		}
	}
	return true;
}

/*
================
idShaderCompiler::GetPassName
================
*/
const char *idShaderCompiler::GetPassName( modelPass_t pass ) {
	static const char *names[NUM_MODEL_PASSES] = { "MaterialDepthPixel", "MaterialShadowPixel", "MaterialGlowPixel", "MaterialLightPixel" };

	return names[pass];
}

/*
================
idShaderCompiler::CompileModel
================
*/
bool idShaderCompiler::CompileModel( shaderModel_t &model, modelPass_t pass, std::vector<uint8_t> &code, std::string &error ) {
	const std::string fileName = "shaders/materials/" + model.name + ".slang";

	const auto cached = model.shaders.find( GetPassName( pass ) );
	if ( cached != model.shaders.end() ) {
		code = cached->second;
		return true;
	}
	if ( model.module == NULL ) {
		// the one on the disk didn't need this pass
		shaderModel_t source;
		if ( !BuildModel( model.name.c_str(), source, error ) ) {
			return false;
		}
		for ( const auto &file : model.files ) {
			if ( source.files[file.first].checksum != file.second.checksum ) {
				// it's about to be loaded again
				return SetError( error, fileName + " has changed", NULL );
			}
		}
		source.shaders = model.shaders;
		model = source;
	}
	if ( !GetCode( model.session, model.module, GetPassName( pass ), fileName, code, error ) ) {
		return false;
	}
	model.shaders[GetPassName( pass )] = code;
	WriteModelCache( model );
	return true;
}

/*
================
idShaderCompiler::GetModelSource
================
*/
std::string idShaderCompiler::GetModelSource( const std::string &name ) {
	return "import materialpass;\nimport \"materials/" + name + "\";\n"
		"[[vk::binding( 0, 2 )]]\n"
		"ParameterBlock<materialParms_t<Model>> material : register( space2 );\n"
		"[shader( \"fragment\" )]\n"
		"float4 MaterialDepthPixel( interpolated_t input ) : SV_Target { return DepthPixel( material, input ); }\n"
		"[shader( \"fragment\" )]\n"
		"void MaterialShadowPixel( interpolated_t input ) { ShadowPixel( material, input ); }\n"
		"[shader( \"fragment\" )]\n"
		"float4 MaterialGlowPixel( interpolated_t input ) : SV_Target { return GlowPixel( material, input ); }\n"
		"[shader( \"fragment\" )]\n"
		"float4 MaterialLightPixel( interpolated_t input ) : SV_Target { return LightPixel( material, input ); }\n";
}

/*
================
idShaderCompiler::ReadModel
================
*/
bool idShaderCompiler::ReadModel( const char *name, shaderModel_t &model, std::string &error ) {
	model = shaderModel_t();
	model.name = name;
	// the name also gets into the source
	if ( !name[0] || model.name.find_first_not_of( "abcdefghijklmnopqrstuvwxyz0123456789_/" ) != std::string::npos ) {
		return SetError( error, "'" + model.name + "' can't be the name of a material model", NULL );
	}
	return ReadModelCache( name, model ) || BuildModel( name, model, error );
}

/*
================
idShaderCompiler::BuildModel
================
*/
bool idShaderCompiler::BuildModel( const char *name, shaderModel_t &model, std::string &error ) {
	const std::string		fileName = std::string( "shaders/materials/" ) + name + ".slang";
	ComPtr<slang::IBlob>	diagnostics;

	model = shaderModel_t();
	model.name = name;
	model.d3d12 = d3d12;

	const bool hasModules = CompileEngineModules( error );
	model.files = moduleFiles;
	if ( !hasModules || !CreateSession( model.session, error ) ) {
		return false;
	}
	for ( const auto &module : compiledModules ) {
		if ( model.session->loadModuleFromIRBlob( module.first.c_str(), ( "shaders/" + module.first + ".slang" ).c_str(), module.second, diagnostics.writeRef() ) == NULL ) {
			return SetError( error, "Can't use the compiled shaders/" + module.first + ".slang", diagnostics );
		}
		model.engineModules.push_back( module.second );
	}

	// separate from the source below, so that a missing file or a mistake in it is reported as such
	shaderFiles.files = &model.files;
	slang::IModule *own = model.session->loadModule( ( "materials/" + model.name ).c_str(), diagnostics.writeRef() );
	shaderFiles.files = NULL;
	if ( own == NULL ) {
		const auto file = model.files.find( fileName );
		if ( file == model.files.end() || file->second.length < 0 ) {
			return SetError( error, "There is no " + fileName, NULL );
		}
		return SetError( error, "Can't compile " + fileName, diagnostics );
	}

	const std::string source = GetModelSource( model.name );
	model.module = model.session->loadModuleFromSourceString( "generated", "generated.slang", source.c_str(), diagnostics.writeRef() );
	if ( model.module == NULL ) {
		return SetError( error, fileName + " needs a public struct Model : IMaterialModel", diagnostics );
	}
	slang::ProgramLayout *layout = model.module->getLayout( 0, diagnostics.writeRef() );
	if ( layout == NULL ) {
		return SetError( error, "Can't read the fields of " + fileName, diagnostics );
	}
	std::string problem;
	if ( !ReadFields( layout, model, problem ) ) {
		return SetError( error, fileName + ": " + problem, NULL );
	}
	model.isValid = true;
	return true;
}

/*
================
StringArgument
================
*/
static std::string StringArgument( SlangReflectionUserAttribute *attribute ) {
	size_t length = 0;
	const char *text = reflection.spReflectionUserAttribute_GetArgumentValueString( attribute, 0, &length );
	std::string result = text != NULL ? std::string( text, length ) : "";
	// the compiler keeps the quotes of the source
	if ( result.size() >= 2 && result.front() == '"' ) {
		result = result.substr( 1, result.size() - 2 );
	}
	return result;
}

/*
================
idShaderCompiler::ReadFields
================
*/
bool idShaderCompiler::ReadFields( slang::ProgramLayout *layout, shaderModel_t &model, std::string &error ) {
	SlangReflection *program = (SlangReflection *)layout;
	SlangReflectionVariableLayout *element = NULL;
	for ( unsigned int i = 0; i < reflection.spReflection_GetParameterCount( program ); i++ ) {
		SlangReflectionVariableLayout *parameter = (SlangReflectionVariableLayout *)reflection.spReflection_GetParameterByIndex( program, i );
		if ( strcmp( reflection.spReflectionVariable_GetName( reflection.spReflectionVariableLayout_GetVariable( parameter ) ), "material" ) == 0 ) {
			element = reflection.spReflectionTypeLayout_GetElementVarLayout( reflection.spReflectionVariableLayout_GetTypeLayout( parameter ) );
		}
	}
	if ( element == NULL ) {
		return SetError( error, "the settings can't be found", NULL );
	}

	SlangReflectionTypeLayout *		parms = reflection.spReflectionVariableLayout_GetTypeLayout( element );
	SlangReflectionVariableLayout *	own = reflection.spReflectionTypeLayout_GetFieldByIndex( parms, 0 );
	SlangReflectionVariableLayout *	sampler = reflection.spReflectionTypeLayout_GetFieldByIndex( parms, 1 );
	SlangReflectionTypeLayout *		type = reflection.spReflectionVariableLayout_GetTypeLayout( own );
	const auto GetOffset = reflection.spReflectionVariableLayout_GetOffset;
	// DirectX counts textures and samplers separately, Vulkan counts everything together
	const SlangParameterCategory textureSlots = d3d12 ? SLANG_PARAMETER_CATEGORY_SHADER_RESOURCE : SLANG_PARAMETER_CATEGORY_DESCRIPTOR_TABLE_SLOT;
	const SlangParameterCategory samplerSlots = d3d12 ? SLANG_PARAMETER_CATEGORY_SAMPLER_STATE : SLANG_PARAMETER_CATEGORY_DESCRIPTOR_TABLE_SLOT;

	model.isLit = reflection.spReflectionType_FindUserAttributeByName( reflection.spReflectionTypeLayout_GetType( type ), "Unlit" ) == NULL;
	model.constantBytes = (int)( ( reflection.spReflectionTypeLayout_GetSize( parms, SLANG_PARAMETER_CATEGORY_UNIFORM ) + 15 ) & ~(size_t)15 );
	model.samplerSlot = (int)( GetOffset( element, samplerSlots ) + GetOffset( sampler, samplerSlots ) );

	std::string group;
	for ( unsigned int i = 0; i < reflection.spReflectionTypeLayout_GetFieldCount( type ); i++ ) {
		SlangReflectionVariableLayout *	fieldLayout = reflection.spReflectionTypeLayout_GetFieldByIndex( type, i );
		SlangReflectionVariable *		variable = reflection.spReflectionVariableLayout_GetVariable( fieldLayout );
		SlangReflectionType *			fieldType = reflection.spReflectionVariable_GetType( variable );
		const auto FindAttribute = [&]( const char *name ) {
			return reflection.spReflectionVariable_FindUserAttributeByName( variable, global, name );
		};
		shaderField_t					field;

		field.name = reflection.spReflectionVariable_GetName( variable );
		if ( SlangReflectionUserAttribute *help = FindAttribute( "Help" ) ) {
			field.help = StringArgument( help );
		}
		if ( SlangReflectionUserAttribute *label = FindAttribute( "Label" ) ) {
			field.label = StringArgument( label );
		}
		// also for the fields after this one
		if ( SlangReflectionUserAttribute *newGroup = FindAttribute( "Group" ) ) {
			group = StringArgument( newGroup );
		}
		field.group = group;
		if ( SlangReflectionUserAttribute *range = FindAttribute( "Range" ) ) {
			reflection.spReflectionUserAttribute_GetArgumentValueFloat( range, 0, &field.minimum );
			reflection.spReflectionUserAttribute_GetArgumentValueFloat( range, 1, &field.maximum );
		}

		const SlangTypeKind kind = reflection.spReflectionTypeLayout_getKind( reflection.spReflectionVariableLayout_GetTypeLayout( fieldLayout ) );
		if ( kind == SLANG_TYPE_KIND_RESOURCE ) {
			if ( reflection.spReflectionType_GetResourceShape( fieldType ) != SLANG_TEXTURE_2D ) {
				return SetError( error, field.name + " has to be a Texture2D", NULL );
			}
			static const struct { const char *name; shaderImageType_t type; const char *defaultImage; } imageTypes[] = {
				{ "ColorImage", SHADERIMAGE_COLOR, "_white" },
				{ "NormalImage", SHADERIMAGE_NORMAL, "_flat" },
				{ "DataImage", SHADERIMAGE_DATA, "_white" },
			};
			SlangReflectionUserAttribute *image = NULL;
			for ( const auto &imageType : imageTypes ) {
				image = FindAttribute( imageType.name );
				if ( image != NULL ) {
					field.imageType = imageType.type;
					field.defaultImage = StringArgument( image );
					if ( field.defaultImage.empty() ) {
						field.defaultImage = imageType.defaultImage;
					}
					break;
				}
			}
			if ( image == NULL ) {
				return SetError( error, field.name + " needs [ColorImage], [NormalImage] or [DataImage]", NULL );
			}
			field.type = SHADERFIELD_IMAGE;
			field.slot = (int)( GetOffset( element, textureSlots ) + GetOffset( own, textureSlots ) + GetOffset( fieldLayout, textureSlots ) );
			model.fields.push_back( field );
			continue;
		}
		if ( kind != SLANG_TYPE_KIND_SCALAR && kind != SLANG_TYPE_KIND_VECTOR ) {
			return SetError( error, field.name + " has a type that settings can't have. Use float, float2, float3, float4, int, bool or Texture2D", NULL );
		}

		field.count = kind == SLANG_TYPE_KIND_VECTOR ? (int)reflection.spReflectionType_GetElementCount( fieldType ) : 1;
		field.slot = (int)( GetOffset( own, SLANG_PARAMETER_CATEGORY_UNIFORM ) + GetOffset( fieldLayout, SLANG_PARAMETER_CATEGORY_UNIFORM ) );
		field.isColor = FindAttribute( "Color" ) != NULL;
		// the one of the layout, because an enum is an integer there
		const SlangScalarType scalar = reflection.spReflectionType_GetScalarType( reflection.spReflectionTypeLayout_GetType( reflection.spReflectionVariableLayout_GetTypeLayout( fieldLayout ) ) );
		if ( scalar == SLANG_SCALAR_TYPE_FLOAT32 ) {
			field.type = SHADERFIELD_FLOAT;
		} else if ( scalar == SLANG_SCALAR_TYPE_INT32 && field.count == 1 ) {
			field.type = SHADERFIELD_INT;
		} else if ( scalar == SLANG_SCALAR_TYPE_BOOL && field.count == 1 ) {
			field.type = SHADERFIELD_BOOL;
		} else {
			return SetError( error, field.name + " has a type that settings can't have. Use float, float2, float3, float4, int, bool or Texture2D", NULL );
		}
		if ( SlangReflectionUserAttribute *choices = FindAttribute( "Choices" ) ) {
			std::string names = StringArgument( choices ) + ";";
			for ( size_t end = names.find( ';' ); end != std::string::npos; end = names.find( ';' ) ) {
				if ( end > 0 ) {
					field.choices.push_back( names.substr( 0, end ) );
				}
				names.erase( 0, end + 1 );
			}
			if ( field.type != SHADERFIELD_INT || field.choices.empty() ) {
				return SetError( error, field.name + " needs to be an int or an enum for [Choices], which has names with semicolons between them", NULL );
			}
		}
		if ( field.isColor && ( field.type != SHADERFIELD_FLOAT || field.count < 3 ) ) {
			return SetError( error, field.name + " has to be a float3 or float4 for [Color]", NULL );
		}

		ComPtr<slang::IBlob> value;
		if ( SLANG_SUCCEEDED( reflection.getDefaultValueBlob( variable, value.writeRef() ) ) && value != nullptr ) {
			const uint8_t *bytes = (const uint8_t *)value->getBufferPointer();
			const size_t size = value->getBufferSize();
			if ( field.type == SHADERFIELD_FLOAT && size == field.count * sizeof( float ) ) {
				memcpy( field.defaults, bytes, size );
			} else if ( field.type == SHADERFIELD_INT && size == sizeof( int32_t ) ) {
				int32_t number;
				memcpy( &number, bytes, sizeof( number ) );
				field.defaults[0] = (float)number;
			} else if ( field.type == SHADERFIELD_BOOL && size > 0 ) {
				field.defaults[0] = bytes[0] != 0 ? 1.0f : 0.0f;
			}
		}
		model.fields.push_back( field );
	}
	return true;
}
