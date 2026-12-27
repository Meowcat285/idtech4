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
#include "RenderBackend_local.h"

/*
===============================================================================

	Materials with a model, see docs/Materials.md

	Models can be read without a graphics system, because materials need to know their settings. What the
	graphics card needs is created when something is drawn with them.

===============================================================================
*/

// these are never deleted, because the compiler's library can be gone when the program ends
idShaderCompiler &		shaderCompiler = *new idShaderCompiler;
static std::map<int, shaderModel_t> &	shaderModels = *new std::map<int, shaderModel_t>;	// by the index of the model

/*
================
RB_StartCompiler
================
*/
bool RB_StartCompiler( bool d3d12, std::string &error ) {
	if ( shaderCompiler.IsStarted() && shaderCompiler.IsForD3D12() == d3d12 ) {
		return true;
	}
	return shaderCompiler.Init( d3d12, error );
}

/*
================
RB_CreateModelShader
================
*/
static nvrhi::ShaderHandle RB_CreateModelShader( const shaderModel_t &model, modelPass_t pass, std::string &error ) {
	const char *name = idShaderCompiler::GetPassName( pass );
	std::vector<uint8_t> code;
	if ( !shaderCompiler.CompileModel( model, pass, code, error ) ) {
		return nullptr;
	}
	const nvrhi::ShaderHandle shader = rb->device->createShader(
		nvrhi::ShaderDesc().setShaderType( nvrhi::ShaderType::Pixel ).setEntryName( name ).setDebugName( model.name + " " + name ), code.data(), code.size() );
	if ( !shader ) {
		error = "The graphics driver doesn't accept shaders/materials/" + model.name + ".slang";
	}
	return shader;
}

/*
================
RB_CreateModelLayout
================
*/
static nvrhi::BindingLayoutHandle RB_CreateModelLayout( const shaderModel_t &model ) {
	nvrhi::BindingLayoutDesc desc;
	desc.visibility = nvrhi::ShaderType::Pixel;
	desc.registerSpace = 2;
	desc.registerSpaceIsDescriptorSet = true;
	// the compiler has already numbered them
	desc.bindingOffsets = nvrhi::VulkanBindingOffsets().setShaderResourceOffset( 0 ).setSamplerOffset( 0 ).setConstantBufferOffset( 0 ).setUnorderedAccessViewOffset( 0 );
	if ( model.constantBytes > 0 ) {
		desc.bindings.push_back( nvrhi::BindingLayoutItem::ConstantBuffer( 0 ) );
	}
	for ( const shaderField_t &field : model.fields ) {
		if ( field.type == SHADERFIELD_IMAGE ) {
			desc.bindings.push_back( nvrhi::BindingLayoutItem::Texture_SRV( field.slot ) );
		}
	}
	desc.bindings.push_back( nvrhi::BindingLayoutItem::Sampler( model.samplerSlot ) );
	return rb->device->createBindingLayout( desc );
}

/*
================
RB_FindModel

NULL if it never worked
================
*/
static shaderModel_t *RB_FindModel( int index ) {
	const auto found = shaderModels.find( index );
	if ( found == shaderModels.end() ) {
		return NULL;
	}
	shaderModel_t &model = found->second;
	if ( model.d3d12 != rb->d3d12 && model.module != NULL ) {
		// it was read before r_graphicsApi changed
		shaderModel_t other;
		std::string error;
		if ( shaderCompiler.ReadModel( model.name.c_str(), other, error ) && other.fields.size() == model.fields.size() ) {
			model = other;
		} else {
			common->Warning( "%s", error.c_str() );
			model.module = NULL;
		}
	}
	return model.module != NULL ? &model : NULL;
}

/*
================
RB_GetModelLayout
================
*/
nvrhi::IBindingLayout *RB_GetModelLayout( int index ) {
	modelProgram_t &program = rb->models[index];
	if ( !program.layout ) {
		const shaderModel_t *model = RB_FindModel( index );
		if ( model != NULL ) {
			program.layout = RB_CreateModelLayout( *model );
		}
	}
	return program.layout;
}

/*
================
RB_GetModelShader
================
*/
nvrhi::IShader *RB_GetModelShader( int index, modelPass_t pass ) {
	modelProgram_t &program = rb->models[index];
	if ( !program.shaders[pass] && !program.isBroken[pass] ) {
		const shaderModel_t *model = RB_FindModel( index );
		std::string error;
		if ( model != NULL ) {
			program.shaders[pass] = RB_CreateModelShader( *model, pass, error );
		}
		if ( !program.shaders[pass] ) {
			program.isBroken[pass] = true;
			if ( !error.empty() ) {
				common->Warning( "%s", error.c_str() );
			}
		}
	}
	return program.shaders[pass];
}

/*
================
FieldType
================
*/
static fieldType_t FieldType( const shaderField_t &field ) {
	switch ( field.type ) {
		case SHADERFIELD_IMAGE:	return FIELD_FILE;
		case SHADERFIELD_BOOL:	return FIELD_BOOL;
		case SHADERFIELD_INT:	return field.choices.empty() ? FIELD_INT : FIELD_CHOICE;
		default:				return field.isColor ? FIELD_COLOR : field.count == 1 ? FIELD_FLOAT : FIELD_NUMBERS;
	}
}

/*
================
idRenderBackend::ReadMaterialModel
================
*/
bool idRenderBackend::ReadMaterialModel( idMaterialModel &model ) {
	shaderModel_t		shader;
	std::string			error;
	modelProgram_t		program;
	const bool			d3d12 = rb != NULL ? rb->d3d12 : idStr::Icmp( cvarSystem->GetCVarString( "r_graphicsApi" ), "d3d12" ) == 0;

	bool works = RB_StartCompiler( d3d12, error ) && shaderCompiler.ReadModel( model.name, shader, error );

	// what is already used has to work before it replaces the old one
	if ( works && rb != NULL ) {
		const auto old = rb->models.find( model.index );
		if ( old != rb->models.end() ) {
			program.layout = RB_CreateModelLayout( shader );
			for ( int i = 0; i < NUM_MODEL_PASSES && works; i++ ) {
				if ( old->second.shaders[i] || old->second.isBroken[i] ) {
					program.shaders[i] = RB_CreateModelShader( shader, (modelPass_t)i, error );
					works = program.shaders[i] != nullptr;
				}
			}
		}
	}
	if ( !works ) {
		common->Warning( "%s", error.c_str() );
		// so that it's read again when the file changes, but not before
		shaderModel_t &old = shaderModels[model.index];
		old.name = model.name;
		for ( const auto &file : shader.files ) {
			old.files[file.first] = file.second;
		}
		return false;
	}

	model.isValid = true;
	model.isLit = shader.isLit;
	model.fields.Clear();
	model.values.Clear();
	for ( const shaderField_t &source : shader.fields ) {
		idField field;
		field.name = source.name.c_str();
		field.type = FieldType( source );
		field.description = source.help.c_str();
		field.label = source.label.c_str();
		field.group = source.group.c_str();
		field.source = model.name;
		field.valueMin = source.minimum;
		field.valueMax = source.maximum;

		materialModelValue_t value;
		value.type = source.type == SHADERFIELD_IMAGE ? MMV_IMAGE : source.type == SHADERFIELD_BOOL ? MMV_BOOL : source.type != SHADERFIELD_INT ? MMV_FLOAT : source.choices.empty() ? MMV_INT : MMV_CHOICE;
		value.count = source.type == SHADERFIELD_IMAGE ? 0 : source.count;
		memcpy( value.defaults, source.defaults, sizeof( value.defaults ) );
		value.isColor = source.isColor;
		value.imageType = source.imageType == SHADERIMAGE_COLOR ? MMI_COLOR : source.imageType == SHADERIMAGE_NORMAL ? MMI_NORMAL : MMI_DATA;
		value.defaultImage = source.defaultImage.c_str();
		if ( source.type == SHADERFIELD_IMAGE ) {
			field.defaultValue = value.defaultImage;
			field.options.Append( "tga" );
			field.options.Append( "png" );
			field.options.Append( "jpg" );
			field.options.Append( "dds" );
		} else if ( value.type == MMV_CHOICE ) {
			for ( const std::string &choice : source.choices ) {
				field.options.Append( choice.c_str() );
			}
			const int index = (int)source.defaults[0];
			field.defaultValue = index >= 0 && index < field.options.Num() ? field.options[index] : field.options[0];
		} else {
			for ( int i = 0; i < source.count; i++ ) {
				field.defaultValue += va( i > 0 ? " %g" : "%g", source.defaults[i] );
			}
		}
		model.fields.Add( field );
		model.values.Append( value );
	}

	shaderModels[model.index] = shader;
	if ( rb != NULL ) {
		rb->models[model.index] = program;
		rb->pipelines.clear();
		rb->materialSets.clear();		// they have the old layout
	}
	return true;
}

/*
================
idRenderBackend::ReloadChangedShaders
================
*/
void idRenderBackend::ReloadChangedShaders() {
	static const int CHECK_MSEC = 100;		// one model each time
	static int lastTime = 0;
	static int lastModel = -1;

	const int time = Sys_Milliseconds();
	if ( rb == NULL || rb->graphics->HasFailed() || time - lastTime < CHECK_MSEC ) {
		return;
	}
	lastTime = time;

	auto model = shaderModels.upper_bound( lastModel );
	if ( model != shaderModels.end() ) {
		lastModel = model->first;
		if ( idShaderCompiler::HaveChanged( model->second.files ) ) {
			idStrList names;
			names.Append( model->second.name.c_str() );
			R_ReloadMaterialModels( &names );
		}
		return;
	}
	lastModel = -1;
	if ( idShaderCompiler::HaveChanged( shaderCompiler.GetFiles() ) ) {
		std::string error;
		if ( RB_LoadShaders( error ) ) {
			common->Printf( "Loaded the engine's shaders\n" );
			R_ReloadMaterialModels( NULL );
		} else {
			common->Warning( "%s", error.c_str() );
		}
	}
}

/*
===============================================================================

	Settings and images

===============================================================================
*/

/*
================
RB_GetConstants

The numbers of a material as the shader has them. Returns false if the material doesn't fit the model
================
*/
static bool RB_GetConstants( const shaderModel_t &model, const idMaterial *material, const float *regs, std::vector<byte> &constants ) {
	const idList<int> &registers = material->GetModelRegisters();
	int next = 0;

	constants.assign( model.constantBytes, 0 );
	for ( const shaderField_t &field : model.fields ) {
		if ( field.type == SHADERFIELD_IMAGE ) {
			continue;
		}
		if ( next + field.count > registers.Num() ) {
			return false;
		}
		for ( int i = 0; i < field.count; i++ ) {
			const float number = regs[registers[next++]];
			byte *out = constants.data() + field.slot + i * 4;
			if ( field.type == SHADERFIELD_FLOAT ) {
				const float value = field.isColor && i < 3 ? R_LinearColor( number ) : number;
				memcpy( out, &value, sizeof( value ) );
			} else {
				const int value = field.type == SHADERFIELD_BOOL ? number != 0.0f : idMath::Ftoi( number );
				memcpy( out, &value, sizeof( value ) );
			}
		}
	}
	return next == registers.Num();
}

/*
================
RB_GetMaterialBindings

NULL if the material can't be drawn
================
*/
static nvrhi::IBindingSet *RB_GetMaterialBindings( const drawSurf_t *surf ) {
	const idMaterial *material = surf->material;
	const int index = material->GetModel()->index;

	// the same surface is drawn for its depth, its shadows and each light
	const auto inFrame = rb->materialsInFrame.emplace( std::make_pair( material, surf->shaderRegisters ), nullptr );
	if ( !inFrame.second ) {
		return inFrame.first->second;
	}

	const shaderModel_t *model = RB_FindModel( index );
	std::vector<byte> constants;
	if ( model == NULL || !RB_GetConstants( *model, material, surf->shaderRegisters, constants ) ) {
		return NULL;
	}

	const idList<idImage *> &materialImages = material->GetModelImages();
	std::vector<backendImage_t *> images;
	std::vector<void *> textures;
	nvrhi::ISampler *sampler = NULL;
	for ( int i = 0; i < materialImages.Num(); i++ ) {
		backendImage_t *image = RB_FindImage( materialImages[i] );
		if ( image == NULL || image->isCube ) {
			image = RB_FindImage( globalImages->defaultImage );
			if ( image == NULL ) {
				return NULL;
			}
		} else if ( sampler == NULL && materialImages[i]->imgName[0] != '_' ) {
			sampler = RB_GetSampler( *image );		// all images of the material have the same one
		}
		images.push_back( image );
		textures.push_back( image->texture );
	}
	if ( sampler == NULL ) {
		backendImage_t *image = RB_FindImage( globalImages->whiteImage );
		if ( image == NULL ) {
			return NULL;
		}
		sampler = RB_GetSampler( *image );
	}
	textures.push_back( sampler );

	std::vector<materialSet_t> &sets = rb->materialSets[material];
	materialSet_t *set = NULL;
	for ( materialSet_t &old : sets ) {
		if ( old.model == index && old.bindings && old.images == textures && old.constants == constants ) {
			old.frameUsed = rb->frameNum;
			return inFrame.first->second = old.bindings;
		}
		// one that nothing in this frame needs can get other settings
		if ( old.frameUsed != rb->frameNum && ( set == NULL || old.frameUsed < set->frameUsed ) ) {
			set = &old;
		}
	}
	if ( set == NULL ) {
		sets.emplace_back();
		set = &sets.back();
	}

	if ( set->model != index || !set->bindings || set->images != textures || set->constants.size() != constants.size() ) {
		nvrhi::IBindingLayout *layout = RB_GetModelLayout( index );
		nvrhi::BindingSetDesc desc;
		if ( layout == NULL ) {
			return NULL;
		}
		if ( model->constantBytes > 0 ) {
			if ( !set->buffer || set->constants.size() != constants.size() ) {
				nvrhi::BufferDesc bufferDesc;
				bufferDesc.byteSize = model->constantBytes;
				bufferDesc.isConstantBuffer = true;
				bufferDesc.debugName = material->GetName();
				bufferDesc.initialState = nvrhi::ResourceStates::ConstantBuffer;
				bufferDesc.keepInitialState = true;
				set->buffer = rb->device->createBuffer( bufferDesc );
			}
			desc.bindings.push_back( nvrhi::BindingSetItem::ConstantBuffer( 0, set->buffer ) );
		}
		size_t next = 0;
		for ( const shaderField_t &field : model->fields ) {
			if ( field.type == SHADERFIELD_IMAGE ) {
				if ( next == images.size() ) {
					return NULL;
				}
				desc.bindings.push_back( RB_TextureItem( field.slot, *images[next++], field.imageType == SHADERIMAGE_COLOR ) );
			}
		}
		desc.bindings.push_back( nvrhi::BindingSetItem::Sampler( model->samplerSlot, sampler ) );
		set->bindings = rb->device->createBindingSet( desc, layout );
		set->model = index;
		set->images = textures;
	}
	set->constants = constants;
	set->frameUsed = rb->frameNum;
	if ( !constants.empty() ) {
		rb->constantUploads.push_back( { set->buffer, constants } );
	}
	return inFrame.first->second = set->bindings;
}

/*
================
RB_FreeUnusedMaterials
================
*/
void RB_FreeUnusedMaterials() {
	static const int MAX_UNUSED_FRAMES = 300;

	if ( rb->frameNum % MAX_UNUSED_FRAMES != 0 ) {
		return;
	}
	for ( auto material = rb->materialSets.begin(); material != rb->materialSets.end(); ) {
		std::vector<materialSet_t> &sets = material->second;
		sets.erase( std::remove_if( sets.begin(), sets.end(), []( const materialSet_t &set ) {
			return rb->frameNum - set.frameUsed > MAX_UNUSED_FRAMES;
		} ), sets.end() );
		if ( sets.empty() ) {
			material = rb->materialSets.erase( material );
		} else {
			++material;
		}
	}
}

/*
================
RB_SetMaterial
================
*/
bool RB_SetMaterial( const drawSurf_t *surf, modelPass_t pass, drawCall_t &draw ) {
	const int index = surf->material->GetModel()->index;
	backendImage_t *image = RB_FindImage( globalImages->whiteImage );
	nvrhi::IBindingSet *material = RB_GetMaterialBindings( surf );

	if ( image == NULL || material == NULL || RB_GetModelShader( index, pass ) == NULL ) {
		return false;
	}
	draw.shader = (shader_t)( SHADER_MATERIAL_DEPTH + pass );
	draw.model = index;
	draw.material = material;
	draw.images = RB_GetImageBindings( *image );		// lights have others
	return true;
}

/*
================
RB_SetMaterialParms
================
*/
void RB_SetMaterialParms( const drawSurf_t *surf, drawParms_t &parms ) {
	const shaderStage_t *	stage = surf->material->GetStage( 0 );
	const float *			regs = surf->shaderRegisters;

	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			parms.modelMatrix[i][j] = surf->space->modelMatrix[j * 4 + i];
		}
	}
	memcpy( parms.viewOrigin, backEnd.viewDef->renderView.vieworg.ToFloatPtr(), sizeof( idVec3 ) );
	parms.viewOrigin[3] = backEnd.viewDef->floatTime;
	parms.alphaReference = regs[stage->alphaTestRegister];
	parms.vertexColor = stage->vertexColor == SVC_IGNORE ? VERTEXCOLOR_IGNORE : VERTEXCOLOR_MODULATE;
	if ( stage->texture.hasMatrix ) {
		float matrix[16];
		RB_GetShaderTextureMatrix( regs, &stage->texture, matrix );
		for ( int i = 0; i < 4; i++ ) {
			parms.texMatrixS[i] = matrix[i * 4 + 0];
			parms.texMatrixT[i] = matrix[i * 4 + 1];
		}
	}
}
