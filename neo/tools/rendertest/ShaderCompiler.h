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

#ifndef __SHADERCOMPILER_H__
#define __SHADERCOMPILER_H__

/*
	Compiles Slang shaders while the program runs, for Vulkan or for DirectX 12.

	The engine's modules are compiled once. After that a material model only costs its own file.
*/

#include <slang.h>
#include <slang-com-ptr.h>

#include <map>
#include <string>
#include <vector>

typedef std::vector<uint8_t> shaderCode_t;

typedef enum {
	FIELD_NUMBERS,
	FIELD_TEXTURE,
	FIELD_SAMPLER
} fieldType_t;

// one thing that a material can set, read from the source of its model
struct materialField_t {
	std::string						name;
	std::string						label;
	fieldType_t						type = FIELD_NUMBERS;
	float							minimum = 0.0f;
	float							maximum = 0.0f;
	int								offset = 0;			// numbers: in floats
	int								count = 0;			// numbers: how many floats
	int								slot = 0;			// textures and samplers: for NVRHI's binding layout
};

struct materialModel_t {
	shaderCode_t					pixelShader;
	std::vector<materialField_t>	fields;
	std::vector<float>				constants;			// with the default values
	double							milliseconds = 0.0;	// how long it took to compile

									// the same text on every system if the reflection is the same
	std::string						Describe() const;
};

/*
===============================================================================

	idShaderCompiler

===============================================================================
*/

class idShaderCompiler {
public:
									// loads and compiles the engine's modules
	bool							Init( const std::string &engineDirectory, const std::string &projectDirectory, bool d3d12, std::string &error );
									// a shader that is completely in one of the engine's modules
	bool							CompileEngineShader( const char *module, const char *entryPoint, shaderCode_t &code, std::string &error );
									// the project's directory is searched first. The model isn't changed if there is an error
	bool							CompileModel( const char *name, materialModel_t &model, std::string &error );
	const char *					GetVersion() const { return global->getBuildTagString(); }
	double							GetInitTime() const { return initMilliseconds; }

private:
	Slang::ComPtr<slang::IGlobalSession>		global;
	Slang::ComPtr<slang::ISession>				engineSession;
	std::map<std::string, Slang::ComPtr<slang::IBlob>>	compiledModules;
	std::string									engineDirectory;
	std::string									projectDirectory;
	bool										d3d12 = false;
	double										initMilliseconds = 0.0;

	bool							CreateSession( Slang::ComPtr<slang::ISession> &session, std::string &error );
	bool							Link( slang::ISession *session, slang::IModule *module, const char *entryPoint,
											Slang::ComPtr<slang::IComponentType> &program, shaderCode_t &code, std::string &error );
	bool							ReadFields( slang::ProgramLayout *layout, materialModel_t &model, std::string &error );
};

#endif /* !__SHADERCOMPILER_H__ */
