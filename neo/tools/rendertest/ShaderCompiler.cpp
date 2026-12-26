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

#include <chrono>
#include <cstring>

using Slang::ComPtr;

// in this order, because each one can import those before it
static const char *engineModules[] = { "material", "scene", "post" };

/*
================
Milliseconds
================
*/
static double Milliseconds() {
	return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now().time_since_epoch() ).count();
}

/*
================
SetError
================
*/
static bool SetError( std::string &error, const char *what, slang::IBlob *diagnostics ) {
	error = what;
	if ( diagnostics != NULL && diagnostics->getBufferSize() > 0 ) {
		error += "\n";
		error += (const char *)diagnostics->getBufferPointer();
	}
	return false;
}

/*
================
materialModel_t::Describe
================
*/
std::string materialModel_t::Describe() const {
	std::string text;
	char line[256];

	for ( const materialField_t &field : fields ) {
		if ( field.type == FIELD_NUMBERS ) {
			snprintf( line, sizeof( line ), "%s \"%s\" from %g to %g:", field.name.c_str(), field.label.c_str(), field.minimum, field.maximum );
			text += line;
			for ( int i = 0; i < field.count; i++ ) {
				snprintf( line, sizeof( line ), " %g", constants[field.offset + i] );
				text += line;
			}
		} else {
			snprintf( line, sizeof( line ), "%s \"%s\" %s", field.name.c_str(), field.label.c_str(), field.type == FIELD_TEXTURE ? "texture" : "sampler" );
			text += line;
		}
		text += "\n";
	}
	return text;
}

/*
================
idShaderCompiler::Init
================
*/
bool idShaderCompiler::Init( const std::string &engine, const std::string &project, bool useD3D12, std::string &error ) {
	const double start = Milliseconds();

	engineDirectory = engine;
	projectDirectory = project;
	d3d12 = useD3D12;

	if ( SLANG_FAILED( slang::createGlobalSession( global.writeRef() ) ) ) {
		return SetError( error, "The Slang compiler doesn't start.", NULL );
	}
	if ( !CreateSession( engineSession, error ) ) {
		return false;
	}
	for ( const char *name : engineModules ) {
		ComPtr<slang::IBlob> diagnostics;
		slang::IModule *module = engineSession->loadModule( name, diagnostics.writeRef() );
		if ( module == NULL ) {
			return SetError( error, ( std::string( "Can't compile " ) + name + ".slang" ).c_str(), diagnostics );
		}
		if ( SLANG_FAILED( module->serialize( compiledModules[name].writeRef() ) ) ) {
			return SetError( error, ( std::string( "Can't store the compiled " ) + name + ".slang" ).c_str(), NULL );
		}
	}
	initMilliseconds = Milliseconds() - start;
	return true;
}

/*
================
idShaderCompiler::CreateSession
================
*/
bool idShaderCompiler::CreateSession( ComPtr<slang::ISession> &session, std::string &error ) {
	slang::TargetDesc target;
	target.format = d3d12 ? SLANG_DXIL : SLANG_SPIRV;
	target.profile = global->findProfile( d3d12 ? "sm_6_2" : "spirv_1_5" );

	// otherwise every entry point is called "main" in Vulkan
	slang::CompilerOptionEntry option;
	option.name = slang::CompilerOptionName::VulkanUseEntryPointName;
	option.value.intValue0 = 1;
	target.compilerOptionEntries = &option;
	target.compilerOptionEntryCount = 1;

	const char *paths[] = { projectDirectory.c_str(), engineDirectory.c_str() };
	slang::SessionDesc desc;
	desc.targets = &target;
	desc.targetCount = 1;
	desc.searchPaths = paths;
	desc.searchPathCount = 2;
	// how the engine and RBDOOM-3-BFG store matrices
	desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_ROW_MAJOR;

	if ( SLANG_FAILED( global->createSession( desc, session.writeRef() ) ) ) {
		return SetError( error, "Slang can't make shaders for this graphics system.", NULL );
	}
	return true;
}

/*
================
idShaderCompiler::Link
================
*/
bool idShaderCompiler::Link( slang::ISession *session, slang::IModule *module, const char *entryPoint,
								ComPtr<slang::IComponentType> &program, shaderCode_t &code, std::string &error ) {
	ComPtr<slang::IBlob>			diagnostics;
	ComPtr<slang::IEntryPoint>		entry;
	ComPtr<slang::IComponentType>	composite;
	ComPtr<slang::IBlob>			blob;

	if ( SLANG_FAILED( module->findEntryPointByName( entryPoint, entry.writeRef() ) ) ) {
		return SetError( error, ( std::string( "There is no shader with the name " ) + entryPoint ).c_str(), NULL );
	}
	slang::IComponentType *parts[] = { module, entry };
	if ( SLANG_FAILED( session->createCompositeComponentType( parts, 2, composite.writeRef(), diagnostics.writeRef() ) )
		|| SLANG_FAILED( composite->link( program.writeRef(), diagnostics.writeRef() ) )
		|| SLANG_FAILED( program->getEntryPointCode( 0, 0, blob.writeRef(), diagnostics.writeRef() ) ) ) {
		return SetError( error, ( std::string( "Can't compile " ) + entryPoint ).c_str(), diagnostics );
	}
	const uint8_t *bytes = (const uint8_t *)blob->getBufferPointer();
	code.assign( bytes, bytes + blob->getBufferSize() );
	return true;
}

/*
================
idShaderCompiler::CompileEngineShader
================
*/
bool idShaderCompiler::CompileEngineShader( const char *moduleName, const char *entryPoint, shaderCode_t &code, std::string &error ) {
	ComPtr<slang::IBlob>			diagnostics;
	ComPtr<slang::IComponentType>	program;
	slang::IModule *module = engineSession->loadModule( moduleName, diagnostics.writeRef() );
	if ( module == NULL ) {
		return SetError( error, moduleName, diagnostics );
	}
	return Link( engineSession, module, entryPoint, program, code, error );
}

/*
================
idShaderCompiler::CompileModel
================
*/
bool idShaderCompiler::CompileModel( const char *name, materialModel_t &model, std::string &error ) {
	const double					start = Milliseconds();
	ComPtr<slang::ISession>			session;
	ComPtr<slang::IBlob>			diagnostics;
	ComPtr<slang::IComponentType>	program;
	materialModel_t					result;

	// a session never loads a module again, so changed files need a new one
	if ( !CreateSession( session, error ) ) {
		return false;
	}
	for ( const char *module : engineModules ) {
		if ( session->loadModuleFromIRBlob( module, ( engineDirectory + "/" + module + ".slang" ).c_str(), compiledModules[module], diagnostics.writeRef() ) == NULL ) {
			return SetError( error, module, diagnostics );
		}
	}

	// separate from the shader below, so that a missing file or a mistake in it is reported as such
	if ( session->loadModule( name, diagnostics.writeRef() ) == NULL ) {
		return SetError( error, ( std::string( "Can't compile " ) + name + ".slang" ).c_str(), diagnostics );
	}

	// what the engine puts around every model
	const std::string source = std::string( "import scene;\nimport " ) + name + ";\n"
		"ParameterBlock<Model> materialParms;\n"
		"[shader( \"fragment\" )]\n"
		"float4 ScenePixel( interpolated_t input ) : SV_Target {\n"
		"	return ShadePixel( materialParms, input );\n"
		"}\n";
	slang::IModule *module = session->loadModuleFromSourceString( "generated", "generated.slang", source.c_str(), diagnostics.writeRef() );
	if ( module == NULL ) {
		return SetError( error, ( std::string( name ) + ".slang doesn't have a usable Model" ).c_str(), diagnostics );
	}
	if ( !Link( session, module, "ScenePixel", program, result.pixelShader, error ) || !ReadFields( program->getLayout(), result, error ) ) {
		return false;
	}
	result.milliseconds = Milliseconds() - start;
	model = result;
	return true;
}

/*
================
idShaderCompiler::ReadFields
================
*/
bool idShaderCompiler::ReadFields( slang::ProgramLayout *layout, materialModel_t &model, std::string &error ) {
	slang::TypeLayoutReflection *block = NULL;
	for ( unsigned int i = 0; i < layout->getParameterCount(); i++ ) {
		if ( strcmp( layout->getParameterByIndex( i )->getName(), "materialParms" ) == 0 ) {
			block = layout->getParameterByIndex( i )->getTypeLayout();
		}
	}
	if ( block == NULL ) {
		return SetError( error, "The material's fields can't be found.", NULL );
	}

	slang::VariableLayoutReflection *	element = block->getElementVarLayout();
	slang::TypeLayoutReflection *		type = element->getTypeLayout();
	// DirectX counts textures and samplers separately, Vulkan counts everything together
	const int firstBinding = d3d12 ? 0 : (int)element->getOffset( slang::ParameterCategory::DescriptorTableSlot );

	model.constants.resize( ( type->getSize() + 15 ) / 16 * 4 );
	for ( unsigned int i = 0; i < type->getFieldCount(); i++ ) {
		slang::VariableLayoutReflection *	variable = type->getFieldByIndex( i );
		materialField_t						field;

		field.name = variable->getName();
		field.label = field.name;
		if ( slang::Attribute *attribute = variable->getVariable()->findAttributeByName( global, "Field" ) ) {
			size_t length = 0;
			const char *label = attribute->getArgumentValueString( 0, &length );
			field.label = label != NULL ? std::string( label, length ) : field.name;
			// the compiler keeps the quotes of the source
			if ( field.label.size() >= 2 && field.label.front() == '"' ) {
				field.label = field.label.substr( 1, field.label.size() - 2 );
			}
			attribute->getArgumentValueFloat( 1, &field.minimum );
			attribute->getArgumentValueFloat( 2, &field.maximum );
		}

		switch ( variable->getTypeLayout()->getKind() ) {
			case slang::TypeReflection::Kind::Resource:
				field.type = FIELD_TEXTURE;
				field.slot = d3d12 ? (int)variable->getOffset( slang::ParameterCategory::ShaderResource )
									: firstBinding + (int)variable->getOffset( slang::ParameterCategory::DescriptorTableSlot );
				break;
			case slang::TypeReflection::Kind::SamplerState:
				field.type = FIELD_SAMPLER;
				field.slot = d3d12 ? (int)variable->getOffset( slang::ParameterCategory::SamplerState )
									: firstBinding + (int)variable->getOffset( slang::ParameterCategory::DescriptorTableSlot );
				break;
			case slang::TypeReflection::Kind::Scalar:
			case slang::TypeReflection::Kind::Vector: {
				if ( variable->getType()->getScalarType() != slang::TypeReflection::ScalarType::Float32 ) {
					return SetError( error, ( field.name + ": only float numbers are supported so far" ).c_str(), NULL );
				}
				field.offset = (int)variable->getOffset() / 4;
				field.count = (int)variable->getTypeLayout()->getSize() / 4;
				ComPtr<slang::IBlob> value;
				if ( SLANG_SUCCEEDED( variable->getVariable()->getDefaultValueBlob( value.writeRef() ) ) && value != NULL
					&& value->getBufferSize() == field.count * sizeof( float ) ) {
					memcpy( &model.constants[field.offset], value->getBufferPointer(), value->getBufferSize() );
				}
				break;
			}
			default:
				return SetError( error, ( field.name + ": fields of this type aren't supported so far" ).c_str(), NULL );
		}
		model.fields.push_back( field );
	}
	return true;
}
