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
	Compiles Slang shaders while the game runs, for Vulkan or for DirectX 12. The results are kept on disk, see
	ShaderCache.cpp, and the compiler only starts when a shader is new or has changed.

	The files are in the "shaders" directory of the project, or of the engine if the project doesn't
	have one with that name.
*/

#include <slang.h>
#include <slang-com-ptr.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

// a file as it was when it was read last
struct shaderFile_t {
	long long						time = 0;
	int								length = -1;			// -1 if there was none
	unsigned int					checksum = 0;
};
typedef std::map<std::string, shaderFile_t>	shaderFiles_t;

// by the name of the entry point
typedef std::map<std::string, std::vector<uint8_t>>	compiledShaders_t;

// what is drawn with a material model
enum modelPass_t {
	MODEL_DEPTH,					// only if it has holes
	MODEL_SHADOW,					// only if it has holes
	MODEL_GLOW,						// everything but lights
	MODEL_LIGHT,
	NUM_MODEL_PASSES
};

enum shaderFieldType_t {
	SHADERFIELD_FLOAT,
	SHADERFIELD_INT,
	SHADERFIELD_BOOL,
	SHADERFIELD_IMAGE
};

enum shaderImageType_t {
	SHADERIMAGE_COLOR,
	SHADERIMAGE_DATA,
	SHADERIMAGE_NORMAL
};

struct shaderField_t {
	std::string						name;
	std::string						help;
	std::string						label;					// empty for a readable form of the name
	std::string						group;
	std::vector<std::string>		choices;				// names of the values from 0 on, only for SHADERFIELD_INT
	shaderFieldType_t				type = SHADERFIELD_FLOAT;
	int								count = 1;				// numbers
	float							defaults[4] = {};
	float							minimum = 0.0f;			// there is no range if both are the same
	float							maximum = 0.0f;
	bool							isColor = false;		// materials have it as the screen shows it
	shaderImageType_t				imageType = SHADERIMAGE_DATA;
	std::string						defaultImage;
	int								slot = 0;				// where numbers start in the constants, in bytes, or the texture's slot
};

// a file in shaders/materials
struct shaderModel_t {
	std::string						name;
	bool							isValid = false;
	bool							isLit = true;
	std::vector<shaderField_t>		fields;
	int								constantBytes = 0;		// 0 if there are no constants
	int								samplerSlot = 0;
	bool							d3d12 = false;			// the slots are only for this graphics system
	shaderFiles_t					files;					// also if there was an error
	compiledShaders_t				shaders;				// those that were needed so far
	std::vector<Slang::ComPtr<slang::IBlob>>	engineModules;	// that the session was made with

	// For compiling more of it, also after the file has changed. NULL if it comes from the disk
	Slang::ComPtr<slang::ISession>	session;
	slang::IModule *				module = nullptr;		// belongs to the session
};

class idShaderCompiler {
public:
	void							Init( bool d3d12 );
									// for example Compile( "surface", "SurfaceVertex", ... ) for shaders/surface.slang
	bool							Compile( const char *module, const char *entryPoint, std::vector<uint8_t> &code, std::string &error );
									// Reads shaders/materials/<name>.slang. Model has the files that were read even if it returns false
	bool							ReadModel( const char *name, shaderModel_t &model, std::string &error );
	bool							CompileModel( shaderModel_t &model, modelPass_t pass, std::vector<uint8_t> &code, std::string &error );
	static const char *				GetPassName( modelPass_t pass );
									// otherwise a file that was already used isn't read again
	void							ForgetFiles();
									// What Compile returns, from the disk if none of the files has changed
	void							ReadCache();
	void							WriteCache();
									// those that Compile has used
	const shaderFiles_t &			GetFiles() const { return files; }
									// Contents can be NULL. FreeFile frees them
	static shaderFile_t				ReadShaderFile( const char *name, void **contents );
									// true if one of them isn't what it was when it was read
	static bool						HaveChanged( const shaderFiles_t &files );
	bool							IsForD3D12() const { return d3d12; }
	static std::string				GetVersion();
									// how many shaders it had to compile since the program started
	int								GetNumCompiled() const { return numCompiled; }

private:
									// loads the compiler, which is a library next to the program
	bool							Start( std::string &error );
									// what the engine puts around every model
	static std::string				GetModelSource( const std::string &name );
	bool							BuildModel( const char *name, shaderModel_t &model, std::string &error );
	bool							ReadModelCache( const char *name, shaderModel_t &model ) const;
	void							WriteModelCache( const shaderModel_t &model ) const;
	bool							CreateSession( Slang::ComPtr<slang::ISession> &session, std::string &error );
	bool							CompileEngineModules( std::string &error );
	bool							GetCode( slang::ISession *session, slang::IModule *module, const char *entryPoint, const std::string &fileName,
											std::vector<uint8_t> &code, std::string &error );
	bool							ReadFields( slang::ProgramLayout *layout, shaderModel_t &model, std::string &error );

	Slang::ComPtr<slang::IGlobalSession>	global;
	Slang::ComPtr<slang::ISession>	session;				// for the engine's shaders
	shaderFiles_t					files;
	compiledShaders_t				shaders;				// by the names of the module and the entry point
	bool							hasNewShaders = false;	// that aren't on the disk yet
	std::map<std::string, Slang::ComPtr<slang::IBlob>>	compiledModules;	// what every material model imports
	shaderFiles_t					moduleFiles;
	int								numCompiled = 0;
	bool							d3d12 = false;
};

#endif /* !__SHADERCOMPILER_H__ */
