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
	Compiles Slang shaders while the game runs, for Vulkan or for DirectX 12.

	The files are in the "shaders" directory of the project, or of the engine if the project doesn't
	have one with that name.
*/

#include <slang.h>
#include <slang-com-ptr.h>

#include <cstdint>
#include <string>
#include <vector>

class idShaderCompiler {
public:
									// loads the compiler, which is a library next to the program
	bool							Init( bool d3d12, std::string &error );
									// for example Compile( "surface", "SurfaceVertex", ... ) for shaders/surface.slang
	bool							Compile( const char *module, const char *entryPoint, std::vector<uint8_t> &code, std::string &error );
									// otherwise a file that was already used isn't read again
	void							ForgetFiles() { session = nullptr; }
	const char *					GetVersion() const { return global->getBuildTagString(); }

private:
	bool							StartSession( std::string &error );

	Slang::ComPtr<slang::IGlobalSession>	global;
	Slang::ComPtr<slang::ISession>	session;
	bool							d3d12 = false;
};

#endif /* !__SHADERCOMPILER_H__ */
