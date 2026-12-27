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

#include "sys/platform.h"
#include "idlib/hashing/MD5.h"
#include "framework/FileSystem.h"

/*
===============================================================================

	Compiled shaders on disk

	The files are in shadercache/vulkan and shadercache/d3d12. The game writes them where it saves everything
	else, and exported games also bring their own. Each one says which files it was made from, with their
	checksums, so it's only used as long as those are the same.

===============================================================================
*/

// has to change when the format changes, or what the engine tells the compiler
static const int SHADERCACHE_VERSION = 1;

/*
================
idCacheWriter
================
*/
class idCacheWriter {
public:
	void				WriteInt( int value ) { Write( &value, sizeof( value ) ); }
	void				WriteFloat( float value ) { Write( &value, sizeof( value ) ); }
	void				WriteString( const std::string &text ) { WriteInt( (int)text.size() ); Write( text.data(), text.size() ); }
	void				WriteCode( const std::vector<uint8_t> &code ) { WriteInt( (int)code.size() ); Write( code.data(), code.size() ); }

	std::vector<uint8_t>	data;

private:
	void				Write( const void *bytes, size_t size ) { data.insert( data.end(), (const uint8_t *)bytes, (const uint8_t *)bytes + size ); }
};

/*
================
idCacheReader

Everything is 0 or empty after the first thing that isn't there
================
*/
class idCacheReader {
public:
						idCacheReader( const uint8_t *data, size_t size ) : next( data ), left( size ) {}

	int					ReadInt() { int value = 0; Read( &value, sizeof( value ) ); return value; }
	float				ReadFloat() { float value = 0.0f; Read( &value, sizeof( value ) ); return value; }
	std::string			ReadString() { std::string text( ReadSize(), '\0' ); Read( &text[0], text.size() ); return text; }
	std::vector<uint8_t>	ReadCode() { std::vector<uint8_t> code( ReadSize() ); Read( code.data(), code.size() ); return code; }
	bool				HasFailed() const { return failed; }

private:
	// never more than there is
	size_t				ReadSize() {
							const int size = ReadInt();
							if ( size < 0 || (size_t)size > left ) {
								failed = true;
								return 0;
							}
							return size;
						}
	void				Read( void *bytes, size_t size ) {
							if ( failed || size > left ) {
								failed = true;
								return;
							}
							if ( size > 0 ) {
								memcpy( bytes, next, size );
							}
							next += size;
							left -= size;
						}

	const uint8_t *		next;
	size_t				left;
	bool				failed = false;
};

/*
================
CacheFileName
================
*/
static std::string CacheFileName( bool d3d12, const std::string &name ) {
	return std::string( "shadercache/" ) + ( d3d12 ? "d3d12/" : "vulkan/" ) + name + ".bin";
}

/*
================
SaveCacheFile
================
*/
static void SaveCacheFile( const std::string &fileName, const std::vector<uint8_t> &data ) {
	// it's only a cache, so it doesn't matter if this isn't possible
	idFile *file = fileSystem->OpenFileWrite( fileName.c_str() );
	if ( file == NULL ) {
		return;
	}
	const unsigned int checksum = MD5_BlockChecksum( data.data(), (int)data.size() );
	file->Write( &checksum, sizeof( checksum ) );
	file->Write( data.data(), (int)data.size() );
	fileSystem->CloseFile( file );
}

/*
================
LoadCacheFile
================
*/
static bool LoadCacheFile( const std::string &fileName, std::vector<uint8_t> &data ) {
	void *		buffer = NULL;
	unsigned int	checksum = 0;
	const int	length = fileSystem->ReadFile( fileName.c_str(), &buffer );

	if ( buffer == NULL ) {
		return false;
	}
	if ( length > (int)sizeof( checksum ) ) {
		memcpy( &checksum, buffer, sizeof( checksum ) );
		data.assign( (const uint8_t *)buffer + sizeof( checksum ), (const uint8_t *)buffer + length );
	}
	fileSystem->FreeFile( buffer );
	// it can be incomplete, if the game was closed while it was written
	return !data.empty() && MD5_BlockChecksum( data.data(), (int)data.size() ) == checksum;
}

/*
================
WriteHeader
================
*/
static void WriteHeader( idCacheWriter &writer, const std::string &compiler, const shaderFiles_t &files ) {
	writer.WriteInt( SHADERCACHE_VERSION );
	writer.WriteString( compiler );
	writer.WriteInt( (int)files.size() );
	for ( const auto &file : files ) {
		writer.WriteString( file.first );
		writer.WriteInt( file.second.length );
		writer.WriteInt( (int)file.second.checksum );
	}
}

/*
================
ReadHeader

Returns false if the shaders have changed. Files that are in both the project and the engine don't need to be handled
here, because the engine's file system already chooses one of them
================
*/
static bool ReadHeader( idCacheReader &reader, const std::string &compiler, shaderFiles_t &files ) {
	if ( reader.ReadInt() != SHADERCACHE_VERSION || reader.ReadString() != compiler ) {
		return false;
	}
	const int numFiles = reader.ReadInt();
	for ( int i = 0; i < numFiles && !reader.HasFailed(); i++ ) {
		const std::string name = reader.ReadString();
		const int length = reader.ReadInt();
		const unsigned int checksum = (unsigned int)reader.ReadInt();
		const shaderFile_t file = idShaderCompiler::ReadShaderFile( name.c_str(), NULL );
		if ( file.length != length || file.checksum != checksum ) {
			return false;
		}
		files[name] = file;
	}
	return !reader.HasFailed();
}

/*
================
WriteShaders
================
*/
static void WriteShaders( idCacheWriter &writer, const compiledShaders_t &shaders ) {
	writer.WriteInt( (int)shaders.size() );
	for ( const auto &shader : shaders ) {
		writer.WriteString( shader.first );
		writer.WriteCode( shader.second );
	}
}

/*
================
ReadShaders
================
*/
static bool ReadShaders( idCacheReader &reader, compiledShaders_t &shaders ) {
	const int numShaders = reader.ReadInt();
	for ( int i = 0; i < numShaders && !reader.HasFailed(); i++ ) {
		const std::string name = reader.ReadString();
		shaders[name] = reader.ReadCode();
	}
	return !reader.HasFailed();
}

/*
================
idShaderCompiler::ReadCache
================
*/
void idShaderCompiler::ReadCache() {
	std::vector<uint8_t>	data;
	shaderFiles_t			cachedFiles;
	compiledShaders_t		cachedShaders;

	if ( !LoadCacheFile( CacheFileName( d3d12, "engine" ), data ) ) {
		return;
	}
	idCacheReader reader( data.data(), data.size() );
	if ( ReadHeader( reader, GetVersion(), cachedFiles ) && ReadShaders( reader, cachedShaders ) ) {
		files = cachedFiles;
		shaders = cachedShaders;
	}
}

/*
================
idShaderCompiler::WriteCache
================
*/
void idShaderCompiler::WriteCache() {
	if ( !hasNewShaders ) {
		return;
	}
	idCacheWriter writer;
	WriteHeader( writer, GetVersion(), files );
	WriteShaders( writer, shaders );
	SaveCacheFile( CacheFileName( d3d12, "engine" ), writer.data );
	hasNewShaders = false;
}

/*
================
idShaderCompiler::ReadModelCache
================
*/
bool idShaderCompiler::ReadModelCache( const char *name, shaderModel_t &model ) const {
	std::vector<uint8_t> data;

	if ( !LoadCacheFile( CacheFileName( d3d12, std::string( "materials/" ) + name ), data ) ) {
		return false;
	}
	shaderModel_t cached;
	cached.name = name;
	cached.d3d12 = d3d12;

	idCacheReader reader( data.data(), data.size() );
	if ( !ReadHeader( reader, GetVersion() + " " + GetModelSource( name ), cached.files ) ) {
		return false;
	}
	cached.isLit = reader.ReadInt() != 0;
	cached.constantBytes = reader.ReadInt();
	cached.samplerSlot = reader.ReadInt();
	const int numFields = reader.ReadInt();
	for ( int i = 0; i < numFields && !reader.HasFailed(); i++ ) {
		shaderField_t field;
		field.name = reader.ReadString();
		field.help = reader.ReadString();
		field.label = reader.ReadString();
		field.group = reader.ReadString();
		const int numChoices = reader.ReadInt();
		for ( int j = 0; j < numChoices && !reader.HasFailed(); j++ ) {
			field.choices.push_back( reader.ReadString() );
		}
		field.type = (shaderFieldType_t)reader.ReadInt();
		field.count = reader.ReadInt();
		for ( float &number : field.defaults ) {
			number = reader.ReadFloat();
		}
		field.minimum = reader.ReadFloat();
		field.maximum = reader.ReadFloat();
		field.isColor = reader.ReadInt() != 0;
		field.imageType = (shaderImageType_t)reader.ReadInt();
		field.defaultImage = reader.ReadString();
		field.slot = reader.ReadInt();
		cached.fields.push_back( field );
	}
	if ( !ReadShaders( reader, cached.shaders ) ) {
		return false;
	}
	cached.isValid = true;
	model = cached;
	return true;
}

/*
================
idShaderCompiler::WriteModelCache
================
*/
void idShaderCompiler::WriteModelCache( const shaderModel_t &model ) const {
	idCacheWriter writer;

	WriteHeader( writer, GetVersion() + " " + GetModelSource( model.name ), model.files );
	writer.WriteInt( model.isLit );
	writer.WriteInt( model.constantBytes );
	writer.WriteInt( model.samplerSlot );
	writer.WriteInt( (int)model.fields.size() );
	for ( const shaderField_t &field : model.fields ) {
		writer.WriteString( field.name );
		writer.WriteString( field.help );
		writer.WriteString( field.label );
		writer.WriteString( field.group );
		writer.WriteInt( (int)field.choices.size() );
		for ( const std::string &choice : field.choices ) {
			writer.WriteString( choice );
		}
		writer.WriteInt( field.type );
		writer.WriteInt( field.count );
		for ( const float number : field.defaults ) {
			writer.WriteFloat( number );
		}
		writer.WriteFloat( field.minimum );
		writer.WriteFloat( field.maximum );
		writer.WriteInt( field.isColor );
		writer.WriteInt( field.imageType );
		writer.WriteString( field.defaultImage );
		writer.WriteInt( field.slot );
	}
	WriteShaders( writer, model.shaders );
	SaveCacheFile( CacheFileName( d3d12, "materials/" + model.name ), writer.data );
}
