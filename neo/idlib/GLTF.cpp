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
#include "idlib/Lib.h"
#include "framework/FileSystem.h"

#include "idlib/GLTF.h"

// limits that keep broken files from overflowing the stack
const int GLTF_MAX_JSON_DEPTH		= 64;
const int GLTF_MAX_NODE_DEPTH		= 1024;

// for accessors that aren't backed by a buffer
const int GLTF_MAX_ZERO_ELEMENTS	= 1 << 24;

const unsigned int GLB_MAGIC		= 0x46546C67;	// "glTF"
const unsigned int GLB_CHUNK_JSON	= 0x4E4F534A;	// "JSON"
const unsigned int GLB_CHUNK_BIN	= 0x004E4942;	// "BIN\0"
const int GLB_HEADER_SIZE			= 12;
const int GLB_CHUNK_HEADER_SIZE		= 8;

enum {
	GLTF_BYTE						= 5120,
	GLTF_UNSIGNED_BYTE				= 5121,
	GLTF_SHORT						= 5122,
	GLTF_UNSIGNED_SHORT				= 5123,
	GLTF_UNSIGNED_INT				= 5125,
	GLTF_FLOAT						= 5126
};

enum {
	GLTF_TRIANGLES					= 4,
	GLTF_TRIANGLE_STRIP				= 5,
	GLTF_TRIANGLE_FAN				= 6
};

/*
===============================================================================

	Conversions

===============================================================================
*/

/*
================
ReadUnsigned

glTF is always little endian and the data isn't necessarily aligned
================
*/
static unsigned int ReadUnsigned( const byte *data, int numBytes ) {
	unsigned int value = 0;

	for ( int i = numBytes - 1; i >= 0; i-- ) {
		value = ( value << 8 ) | data[ i ];
	}
	return value;
}

/*
================
ComponentSize

Returns 0 for unknown types
================
*/
static int ComponentSize( int componentType ) {
	switch( componentType ) {
		case GLTF_BYTE:
		case GLTF_UNSIGNED_BYTE:
			return 1;
		case GLTF_SHORT:
		case GLTF_UNSIGNED_SHORT:
			return 2;
		case GLTF_UNSIGNED_INT:
		case GLTF_FLOAT:
			return 4;
	}
	return 0;
}

/*
================
ReadComponent
================
*/
static double ReadComponent( const byte *data, int componentType, bool normalized ) {
	double value;

	switch( componentType ) {
		case GLTF_BYTE:
			value = (signed char)data[ 0 ];
			return normalized ? Max( value / 127.0, -1.0 ) : value;
		case GLTF_UNSIGNED_BYTE:
			value = data[ 0 ];
			return normalized ? value / 255.0 : value;
		case GLTF_SHORT:
			value = (short)ReadUnsigned( data, 2 );
			return normalized ? Max( value / 32767.0, -1.0 ) : value;
		case GLTF_UNSIGNED_SHORT:
			value = ReadUnsigned( data, 2 );
			return normalized ? value / 65535.0 : value;
		case GLTF_UNSIGNED_INT:
			return ReadUnsigned( data, 4 );
		case GLTF_FLOAT: {
			unsigned int bits = ReadUnsigned( data, 4 );
			float f;
			memcpy( &f, &bits, sizeof( f ) );
			return f;
		}
	}
	return 0.0;
}

/*
================
VectorToEngine

Only changes the axes, not the scale
================
*/
static idVec3 VectorToEngine( const idVec3 &v ) {
	return idVec3( v.z, v.x, v.y );
}

/*
================
MatrixToEngine

Changes the axes on both sides, so that nodes without any rotation also have none in the engine
================
*/
static idMat4 MatrixToEngine( const idMat4 &m ) {
	static const int axis[ 3 ] = { 2, 0, 1 };
	idMat4 result;

	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			result[ i ][ j ] = m[ axis[ i ] ][ axis[ j ] ];
		}
		result[ i ][ 3 ] = m[ axis[ i ] ][ 3 ] * GLTF_UNITS_PER_METER;
	}
	result[ 3 ].Set( 0.0f, 0.0f, 0.0f, 1.0f );
	return result;
}

/*
================
TransformToMatrix

The matrix is for column vectors, like all matrices here
================
*/
static idMat4 TransformToMatrix( const gltfTransform_t &transform ) {
	const idQuat &q = transform.rotation;
	const idVec3 &s = transform.scale;
	const idVec3 &t = transform.translation;

	return idMat4(
		( 1.0f - 2.0f * ( q.y * q.y + q.z * q.z ) ) * s.x,	2.0f * ( q.x * q.y - q.w * q.z ) * s.y,				2.0f * ( q.x * q.z + q.w * q.y ) * s.z,				t.x,
		2.0f * ( q.x * q.y + q.w * q.z ) * s.x,				( 1.0f - 2.0f * ( q.x * q.x + q.z * q.z ) ) * s.y,	2.0f * ( q.y * q.z - q.w * q.x ) * s.z,				t.y,
		2.0f * ( q.x * q.z - q.w * q.y ) * s.x,				2.0f * ( q.y * q.z + q.w * q.x ) * s.y,				( 1.0f - 2.0f * ( q.x * q.x + q.y * q.y ) ) * s.z,	t.z,
		0.0f, 0.0f, 0.0f, 1.0f );
}

/*
================
MatrixAxis

Returns the axes of the matrix as rows, the way idMat3 is used for rotations
================
*/
static idMat3 MatrixAxis( const idMat4 &m ) {
	return idMat3(	m[ 0 ][ 0 ], m[ 1 ][ 0 ], m[ 2 ][ 0 ],
					m[ 0 ][ 1 ], m[ 1 ][ 1 ], m[ 2 ][ 1 ],
					m[ 0 ][ 2 ], m[ 1 ][ 2 ], m[ 2 ][ 2 ] );
}

/*
================
MatrixToRotation

Joints can only rotate and move, so this removes any scale
================
*/
static idMat3 MatrixToRotation( const idMat4 &m ) {
	idMat3 axis = MatrixAxis( m );

	for ( int i = 0; i < 3; i++ ) {
		if ( axis[ i ].Normalize() < 1e-10f ) {
			return mat3_identity;
		}
	}
	if ( axis.Determinant() < 0.0f ) {
		axis = -axis;
	}
	return axis.OrthoNormalizeSelf();
}

/*
================
DecodeBase64

Returns the number of bytes, dest needs room for three bytes for every four characters
================
*/
static int DecodeBase64( const char *src, byte *dest ) {
	unsigned int bits = 0;
	int numBits = 0;
	int length = 0;

	for ( ; *src && *src != '='; src++ ) {
		int value;

		if ( *src >= 'A' && *src <= 'Z' ) {
			value = *src - 'A';
		} else if ( *src >= 'a' && *src <= 'z' ) {
			value = *src - 'a' + 26;
		} else if ( *src >= '0' && *src <= '9' ) {
			value = *src - '0' + 52;
		} else if ( *src == '+' || *src == '-' ) {
			value = 62;
		} else if ( *src == '/' || *src == '_' ) {
			value = 63;
		} else {
			continue;
		}
		bits = ( bits << 6 ) | value;
		numBits += 6;
		if ( numBits >= 8 ) {
			numBits -= 8;
			dest[ length++ ] = ( bits >> numBits ) & 255;
		}
	}
	return length;
}

/*
================
HexDigit

Returns -1 if this is no hexadecimal digit
================
*/
static int HexDigit( char c ) {
	if ( c >= '0' && c <= '9' ) {
		return c - '0';
	} else if ( c >= 'a' && c <= 'f' ) {
		return c - 'a' + 10;
	} else if ( c >= 'A' && c <= 'F' ) {
		return c - 'A' + 10;
	}
	return -1;
}

/*
================
DecodeURI
================
*/
static idStr DecodeURI( const char *uri ) {
	idStr result;

	for ( ; *uri; uri++ ) {
		if ( uri[ 0 ] == '%' && HexDigit( uri[ 1 ] ) >= 0 && HexDigit( uri[ 2 ] ) >= 0 ) {
			result.Append( (char)( HexDigit( uri[ 1 ] ) * 16 + HexDigit( uri[ 2 ] ) ) );
			uri += 2;
		} else {
			result.Append( *uri );
		}
	}
	return result;
}

/*
===============================================================================

	idGLTF

===============================================================================
*/

/*
================
idGLTFNode::idGLTFNode
================
*/
idGLTFNode::idGLTFNode() {
	parent = -1;
	mesh = -1;
	skin = -1;
	camera = -1;
	inScene = false;
	hasMatrix = false;
	matrix.Identity();
	transform.translation.Zero();
	transform.rotation.Set( 0.0f, 0.0f, 0.0f, 1.0f );
	transform.scale.Set( 1.0f, 1.0f, 1.0f );
}

/*
================
idGLTFPrimitive::idGLTFPrimitive
================
*/
idGLTFPrimitive::idGLTFPrimitive() {
	mode = GLTF_TRIANGLES;
	material = -1;
	indices = position = normal = texCoord = color = -1;
	joints[ 0 ] = joints[ 1 ] = -1;
	weights[ 0 ] = weights[ 1 ] = -1;
}

/*
================
idGLTF::idGLTF
================
*/
idGLTF::idGLTF() {
	fileBuffer = NULL;
	timeStamp = 0;
	silent = false;
}

/*
================
idGLTF::~idGLTF
================
*/
idGLTF::~idGLTF() {
	Clear();
}

/*
================
idGLTF::Clear
================
*/
void idGLTF::Clear( void ) {
	for ( int i = 0; i < buffers.Num(); i++ ) {
		if ( buffers[ i ].file ) {
			idLib::fileSystem->FreeFile( buffers[ i ].file );
		}
		Mem_Free( buffers[ i ].decoded );
	}
	if ( fileBuffer ) {
		idLib::fileSystem->FreeFile( fileBuffer );
		fileBuffer = NULL;
	}
	name.Clear();
	timeStamp = 0;
	json.Clear();
	buffers.Clear();
	bufferViews.Clear();
	accessors.Clear();
	nodes.Clear();
	meshes.Clear();
	skins.Clear();
	animations.Clear();
	cameras.Clear();
	materials.Clear();
}

/*
================
idGLTF::Fail
================
*/
bool idGLTF::Fail( const char *fmt, ... ) const {
	va_list argptr;
	char text[ MAX_STRING_CHARS ];

	if ( silent ) {
		return false;
	}

	va_start( argptr, fmt );
	idStr::vsnPrintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );

	idLib::common->Warning( "%s: %s", name.c_str(), text );
	return false;
}

/*
================
idGLTF::IsGLTFName
================
*/
bool idGLTF::IsGLTFName( const char *fileName ) {
	idStr extension;

	idStr( fileName ).ExtractFileExtension( extension );
	return ( extension.Icmp( GLTF_EXT ) == 0 || extension.Icmp( GLTF_BINARY_EXT ) == 0 );
}

/*
================
idGLTF::HasSkeleton
================
*/
bool idGLTF::HasSkeleton( const char *fileName ) {
	idGLTF gltf;

	// if there is anything wrong it shows up again when the model is loaded
	gltf.silent = true;
	if ( !gltf.LoadFile( fileName, false ) ) {
		return false;
	}
	for ( int i = 0; i < gltf.nodes.Num(); i++ ) {
		if ( gltf.nodes[ i ].inScene && gltf.nodes[ i ].mesh >= 0 && gltf.nodes[ i ].skin >= 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
idGLTF::LoadFile
================
*/
bool idGLTF::LoadFile( const char *fileName, bool loadBuffers ) {
	const byte *	binaryChunk = NULL;
	int				binaryLength = 0;
	char *			text;
	bool			ok;

	Clear();
	name = fileName;

	const int length = idLib::fileSystem->ReadFile( fileName, &fileBuffer, &timeStamp );
	if ( length <= 0 || fileBuffer == NULL ) {
		return Fail( "couldn't read the file" );
	}

	byte *data = (byte *)fileBuffer;

	if ( length >= 4 && ReadUnsigned( data, 4 ) == GLB_MAGIC ) {
		if ( length < GLB_HEADER_SIZE + GLB_CHUNK_HEADER_SIZE ) {
			return Fail( "the file is truncated" );
		}
		if ( ReadUnsigned( data + 4, 4 ) != 2 ) {
			return Fail( "only glTF 2.0 is supported" );
		}

		int available = length - GLB_HEADER_SIZE - GLB_CHUNK_HEADER_SIZE;
		const unsigned int jsonLength = ReadUnsigned( data + GLB_HEADER_SIZE, 4 );
		if ( ReadUnsigned( data + GLB_HEADER_SIZE + 4, 4 ) != GLB_CHUNK_JSON || jsonLength > (unsigned int)available ) {
			return Fail( "the file is truncated or damaged" );
		}
		text = (char *)data + GLB_HEADER_SIZE + GLB_CHUNK_HEADER_SIZE;
		available -= jsonLength;

		if ( available >= GLB_CHUNK_HEADER_SIZE ) {
			const byte *chunk = (const byte *)text + jsonLength;
			if ( ReadUnsigned( chunk + 4, 4 ) == GLB_CHUNK_BIN ) {
				const unsigned int chunkLength = ReadUnsigned( chunk, 4 );
				if ( chunkLength > (unsigned int)( available - GLB_CHUNK_HEADER_SIZE ) ) {
					return Fail( "the file is truncated" );
				}
				binaryChunk = chunk + GLB_CHUNK_HEADER_SIZE;
				binaryLength = chunkLength;
			}
		}
		// the header of the next chunk isn't needed any more, and the file system always adds a zero to the end of the file
		text[ jsonLength ] = '\0';
	} else {
		text = (char *)data;
		if ( length >= 3 && data[ 0 ] == 0xEF && data[ 1 ] == 0xBB && data[ 2 ] == 0xBF ) {
			text += 3;		// byte order mark
		}
	}

	ok = ParseJSON( text ) && ParseDocument( binaryChunk, binaryLength, loadBuffers );

	// all the names were copied
	json.Clear();
	if ( !binaryChunk ) {
		idLib::fileSystem->FreeFile( fileBuffer );
		fileBuffer = NULL;
	}
	return ok;
}

/*
===============================================================================

	JSON

	Strings are terminated and unescaped in the file buffer itself.

===============================================================================
*/

/*
================
SkipWhiteSpace
================
*/
static void SkipWhiteSpace( char *&p ) {
	while ( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ) {
		p++;
	}
}

/*
================
idGLTF::ParseJSON
================
*/
bool idGLTF::ParseJSON( char *text ) {
	char *p = text;

	if ( ParseJSONValue( p, 0 ) != 0 || json[ 0 ].type != JSON_OBJECT ) {
		return Fail( "invalid JSON at character %d", (int)( p - text ) );
	}
	return true;
}

/*
================
idGLTF::AllocJSONValue
================
*/
int idGLTF::AllocJSONValue( jsonType_t type ) {
	jsonValue_t value;

	memset( &value, 0, sizeof( value ) );
	value.type = type;
	value.firstChild = -1;
	value.next = -1;

	// there can be a lot of them, so don't grow in small steps
	if ( json.Num() == json.NumAllocated() ) {
		json.Resize( Max( 256, json.Num() * 2 ) );
	}
	return json.Append( value );
}

/*
================
idGLTF::ParseJSONString

Returns NULL if this is no valid string
================
*/
char *idGLTF::ParseJSONString( char *&p ) {
	if ( *p != '"' ) {
		return NULL;
	}
	p++;

	char *start = p;
	char *out = p;

	while ( *p != '"' ) {
		if ( *p == '\0' ) {
			return NULL;
		}
		if ( *p != '\\' ) {
			*out++ = *p++;
			continue;
		}
		p++;
		switch( *p ) {
			case '"':
			case '\\':
			case '/':	*out++ = *p; break;
			case 'b':	*out++ = '\b'; break;
			case 'f':	*out++ = '\f'; break;
			case 'n':	*out++ = '\n'; break;
			case 'r':	*out++ = '\r'; break;
			case 't':	*out++ = '\t'; break;
			case 'u': {
				// write it as UTF-8, which is never longer than the escape sequence
				int code = 0;
				for ( int i = 0; i < 4; i++ ) {
					int digit = HexDigit( p[ 1 ] );
					if ( digit < 0 ) {
						return NULL;
					}
					code = code * 16 + digit;
					p++;
				}
				if ( code < 0x80 ) {
					*out++ = (char)code;
				} else if ( code < 0x800 ) {
					*out++ = (char)( 0xC0 | ( code >> 6 ) );
					*out++ = (char)( 0x80 | ( code & 0x3F ) );
				} else {
					*out++ = (char)( 0xE0 | ( code >> 12 ) );
					*out++ = (char)( 0x80 | ( ( code >> 6 ) & 0x3F ) );
					*out++ = (char)( 0x80 | ( code & 0x3F ) );
				}
				break;
			}
			default:
				return NULL;
		}
		p++;
	}
	p++;
	*out = '\0';
	return start;
}

/*
================
idGLTF::ParseJSONValue

Returns the index of the value, or -1 if there is an error
================
*/
int idGLTF::ParseJSONValue( char *&p, int depth ) {
	int index;

	if ( depth > GLTF_MAX_JSON_DEPTH ) {
		return -1;
	}

	SkipWhiteSpace( p );

	if ( *p == '{' || *p == '[' ) {
		const bool isObject = ( *p == '{' );
		const char end = isObject ? '}' : ']';
		int last = -1;

		index = AllocJSONValue( isObject ? JSON_OBJECT : JSON_ARRAY );
		p++;
		SkipWhiteSpace( p );
		if ( *p == end ) {
			p++;
			return index;
		}
		while ( 1 ) {
			const char *key = NULL;

			if ( isObject ) {
				SkipWhiteSpace( p );
				key = ParseJSONString( p );
				if ( key == NULL ) {
					return -1;
				}
				SkipWhiteSpace( p );
				if ( *p != ':' ) {
					return -1;
				}
				p++;
			}

			int child = ParseJSONValue( p, depth + 1 );
			if ( child < 0 ) {
				return -1;
			}
			json[ child ].key = key;
			if ( last < 0 ) {
				json[ index ].firstChild = child;
			} else {
				json[ last ].next = child;
			}
			json[ index ].numChildren++;
			last = child;

			SkipWhiteSpace( p );
			if ( *p == end ) {
				p++;
				return index;
			}
			if ( *p != ',' ) {
				return -1;
			}
			p++;
		}
	}

	if ( *p == '"' ) {
		const char *string = ParseJSONString( p );
		if ( string == NULL ) {
			return -1;
		}
		index = AllocJSONValue( JSON_STRING );
		json[ index ].string = string;
		return index;
	}

	if ( idStr::Cmpn( p, "true", 4 ) == 0 ) {
		p += 4;
		index = AllocJSONValue( JSON_BOOL );
		json[ index ].number = 1.0;
		return index;
	}
	if ( idStr::Cmpn( p, "false", 5 ) == 0 ) {
		p += 5;
		return AllocJSONValue( JSON_BOOL );
	}
	if ( idStr::Cmpn( p, "null", 4 ) == 0 ) {
		p += 4;
		return AllocJSONValue( JSON_NULL );
	}

	if ( *p == '-' || ( *p >= '0' && *p <= '9' ) ) {
		char *end;
		double number = strtod( p, &end );
		if ( end == p ) {
			return -1;
		}
		p = end;
		index = AllocJSONValue( JSON_NUMBER );
		json[ index ].number = number;
		return index;
	}

	return -1;
}

/*
================
idGLTF::FindMember

Returns -1 if the object has no such member, or if this isn't an object
================
*/
int idGLTF::FindMember( int object, const char *key ) const {
	if ( object < 0 || json[ object ].type != JSON_OBJECT ) {
		return -1;
	}
	for ( int i = json[ object ].firstChild; i >= 0; i = json[ i ].next ) {
		if ( idStr::Cmp( json[ i ].key, key ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
idGLTF::FirstElement

Returns the first value of an array that is a member of the object, or -1
================
*/
int idGLTF::FirstElement( int object, const char *key ) const {
	int array = FindMember( object, key );
	return ( array >= 0 && json[ array ].type == JSON_ARRAY ) ? json[ array ].firstChild : -1;
}

/*
================
idGLTF::NumElements
================
*/
int idGLTF::NumElements( int object, const char *key ) const {
	int array = FindMember( object, key );
	return ( array >= 0 && json[ array ].type == JSON_ARRAY ) ? json[ array ].numChildren : 0;
}

/*
================
idGLTF::GetInt

All integers in glTF are indexes, sizes or constants, so anything
that is negative or doesn't fit is replaced with the default too
================
*/
int idGLTF::GetInt( int object, const char *key, int defaultValue ) const {
	int value = FindMember( object, key );
	if ( value < 0 || json[ value ].type != JSON_NUMBER || !( json[ value ].number >= 0.0 && json[ value ].number <= 2147483647.0 ) ) {
		return defaultValue;
	}
	return (int)json[ value ].number;
}

/*
================
idGLTF::GetFloat
================
*/
float idGLTF::GetFloat( int value ) const {
	return ( value >= 0 && json[ value ].type == JSON_NUMBER ) ? (float)json[ value ].number : 0.0f;
}

/*
================
idGLTF::GetString
================
*/
const char *idGLTF::GetString( int object, const char *key, const char *defaultValue ) const {
	int value = FindMember( object, key );
	return ( value >= 0 && json[ value ].type == JSON_STRING ) ? json[ value ].string : defaultValue;
}

/*
===============================================================================

	Document

===============================================================================
*/

/*
================
idGLTF::ParseDocument
================
*/
bool idGLTF::ParseDocument( const byte *binaryChunk, int binaryLength, bool loadBuffers ) {
	int i, value;

	const char *version = GetString( FindMember( 0, "asset" ), "version", "" );
	if ( version[ 0 ] != '2' ) {
		return Fail( "only glTF 2.0 is supported, not version '%s'", version );
	}

	for ( value = FirstElement( 0, "extensionsRequired" ); value >= 0; value = json[ value ].next ) {
		const char *extension = json[ value ].type == JSON_STRING ? json[ value ].string : "";

		// Quantized vertexes need no special handling. Materials and textures
		// come from material declarations, so their extensions don't matter.
		// Animation pointers are only used for the field of view of cameras.
		if ( idStr::Cmp( extension, "KHR_mesh_quantization" ) != 0
				&& idStr::Cmp( extension, "KHR_animation_pointer" ) != 0
				&& idStr::Cmpn( extension, "KHR_materials_", 14 ) != 0
				&& idStr::Cmpn( extension, "KHR_texture_", 12 ) != 0
				&& idStr::Cmpn( extension, "EXT_texture_", 12 ) != 0 ) {
			return Fail( "needs the glTF extension '%s', which isn't supported", extension );
		}
	}

	materials.SetNum( NumElements( 0, "materials" ) );
	for ( i = 0, value = FirstElement( 0, "materials" ); value >= 0; i++, value = json[ value ].next ) {
		materials[ i ] = GetString( value, "name", "" );
	}

	if ( loadBuffers && !ParseBuffers( binaryChunk, binaryLength ) ) {
		return false;
	}
	ParseCameras();
	return ParseAccessors() && ParseMeshes() && ParseSkins() && ParseNodes() && LinkNodes() && ParseAnimations();
}

/*
================
idGLTF::ParseBuffers
================
*/
bool idGLTF::ParseBuffers( const byte *binaryChunk, int binaryLength ) {
	int i, value;

	buffers.SetNum( NumElements( 0, "buffers" ) );
	if ( buffers.Num() ) {
		memset( buffers.Ptr(), 0, buffers.Num() * sizeof( buffers[ 0 ] ) );
	}

	for ( i = 0, value = FirstElement( 0, "buffers" ); value >= 0; i++, value = json[ value ].next ) {
		buffer_t &buffer = buffers[ i ];
		const char *uri = GetString( value, "uri", NULL );
		const int byteLength = GetInt( value, "byteLength", 0 );

		if ( uri == NULL ) {
			if ( i != 0 || binaryChunk == NULL ) {
				return Fail( "buffer %d has no data", i );
			}
			buffer.data = binaryChunk;
			buffer.length = binaryLength;
		} else if ( idStr::Cmpn( uri, "data:", 5 ) == 0 ) {
			const char *data = strstr( uri, ";base64," );
			if ( data == NULL ) {
				return Fail( "buffer %d has an unknown encoding", i );
			}
			data += 8;
			buffer.decoded = (byte *)Mem_Alloc( ( idStr::Length( data ) / 4 + 1 ) * 3 );
			buffer.data = buffer.decoded;
			buffer.length = DecodeBase64( data, buffer.decoded );
		} else {
			idStr path;

			name.ExtractFilePath( path );
			path += DecodeURI( uri );
			buffer.length = idLib::fileSystem->ReadFile( path, &buffer.file );
			buffer.data = (const byte *)buffer.file;
			if ( buffer.data == NULL ) {
				return Fail( "couldn't read '%s'", path.c_str() );
			}
		}

		if ( buffer.length < byteLength ) {
			return Fail( "buffer %d has %d bytes instead of %d", i, buffer.length, byteLength );
		}
	}
	return true;
}

/*
================
idGLTF::ParseAccessors
================
*/
bool idGLTF::ParseAccessors( void ) {
	static const struct {
		const char *	name;
		int				numComponents;
	} types[] = {
		{ "SCALAR", 1 }, { "VEC2", 2 }, { "VEC3", 3 }, { "VEC4", 4 }, { "MAT2", 4 }, { "MAT3", 9 }, { "MAT4", 16 }
	};
	int i, value;

	bufferViews.SetNum( NumElements( 0, "bufferViews" ) );
	for ( i = 0, value = FirstElement( 0, "bufferViews" ); value >= 0; i++, value = json[ value ].next ) {
		bufferViews[ i ].buffer		= GetInt( value, "buffer", -1 );
		bufferViews[ i ].byteOffset	= GetInt( value, "byteOffset", 0 );
		bufferViews[ i ].byteLength	= GetInt( value, "byteLength", 0 );
		bufferViews[ i ].byteStride	= GetInt( value, "byteStride", 0 );
	}

	accessors.SetNum( NumElements( 0, "accessors" ) );
	for ( i = 0, value = FirstElement( 0, "accessors" ); value >= 0; i++, value = json[ value ].next ) {
		accessor_t &accessor = accessors[ i ];
		const char *type = GetString( value, "type", "" );
		int normalized = FindMember( value, "normalized" );
		int sparse = FindMember( value, "sparse" );

		accessor.bufferView		= GetInt( value, "bufferView", -1 );
		accessor.byteOffset		= GetInt( value, "byteOffset", 0 );
		accessor.componentType	= GetInt( value, "componentType", 0 );
		accessor.count			= GetInt( value, "count", 0 );
		accessor.normalized		= ( normalized >= 0 && json[ normalized ].number != 0.0 );
		accessor.numComponents	= 0;
		for ( int j = 0; j < (int)( sizeof( types ) / sizeof( types[ 0 ] ) ); j++ ) {
			if ( idStr::Cmp( type, types[ j ].name ) == 0 ) {
				accessor.numComponents = types[ j ].numComponents;
			}
		}
		if ( accessor.numComponents == 0 || ComponentSize( accessor.componentType ) == 0 ) {
			return Fail( "accessor %d has an unknown type", i );
		}

		accessor.sparseCount = GetInt( sparse, "count", 0 );
		if ( accessor.sparseCount > 0 ) {
			int indices = FindMember( sparse, "indices" );
			int values = FindMember( sparse, "values" );

			accessor.sparseIndicesView		= GetInt( indices, "bufferView", -1 );
			accessor.sparseIndicesOffset	= GetInt( indices, "byteOffset", 0 );
			accessor.sparseIndicesType		= GetInt( indices, "componentType", 0 );
			accessor.sparseValuesView		= GetInt( values, "bufferView", -1 );
			accessor.sparseValuesOffset		= GetInt( values, "byteOffset", 0 );
			if ( ComponentSize( accessor.sparseIndicesType ) == 0 ) {
				return Fail( "accessor %d has an unknown type", i );
			}
		}
	}
	return true;
}

/*
================
idGLTF::ParseMeshes
================
*/
bool idGLTF::ParseMeshes( void ) {
	bool hasTargets = false;
	int i, j, value, prim;

	meshes.SetNum( NumElements( 0, "meshes" ) );
	for ( i = 0, value = FirstElement( 0, "meshes" ); value >= 0; i++, value = json[ value ].next ) {
		idGLTFMesh &mesh = meshes[ i ];

		mesh.name = GetString( value, "name", "" );
		mesh.primitives.SetNum( NumElements( value, "primitives" ) );
		for ( j = 0, prim = FirstElement( value, "primitives" ); prim >= 0; j++, prim = json[ prim ].next ) {
			idGLTFPrimitive &primitive = mesh.primitives[ j ];
			int attributes = FindMember( prim, "attributes" );

			primitive.mode			= GetInt( prim, "mode", GLTF_TRIANGLES );
			primitive.material		= GetInt( prim, "material", -1 );
			primitive.indices		= GetInt( prim, "indices", -1 );
			primitive.position		= GetInt( attributes, "POSITION", -1 );
			primitive.normal		= GetInt( attributes, "NORMAL", -1 );
			primitive.texCoord		= GetInt( attributes, "TEXCOORD_0", -1 );
			primitive.color			= GetInt( attributes, "COLOR_0", -1 );
			primitive.joints[ 0 ]	= GetInt( attributes, "JOINTS_0", -1 );
			primitive.joints[ 1 ]	= GetInt( attributes, "JOINTS_1", -1 );
			primitive.weights[ 0 ]	= GetInt( attributes, "WEIGHTS_0", -1 );
			primitive.weights[ 1 ]	= GetInt( attributes, "WEIGHTS_1", -1 );
			if ( NumElements( prim, "targets" ) > 0 ) {
				hasTargets = true;
			}
		}
	}
	if ( hasTargets && !silent ) {
		idLib::common->DWarning( "%s: morph targets aren't supported and are ignored", name.c_str() );
	}
	return true;
}

/*
================
idGLTF::ParseSkins
================
*/
bool idGLTF::ParseSkins( void ) {
	const int numNodes = NumElements( 0, "nodes" );
	int i, value, joint;

	skins.SetNum( NumElements( 0, "skins" ) );
	for ( i = 0, value = FirstElement( 0, "skins" ); value >= 0; i++, value = json[ value ].next ) {
		skins[ i ].inverseBindMatrices = GetInt( value, "inverseBindMatrices", -1 );
		for ( joint = FirstElement( value, "joints" ); joint >= 0; joint = json[ joint ].next ) {
			const double node = json[ joint ].type == JSON_NUMBER ? json[ joint ].number : -1.0;
			if ( !( node >= 0.0 && node < numNodes ) ) {
				return Fail( "skin %d has an invalid joint", i );
			}
			skins[ i ].joints.Append( (int)node );
		}
		if ( skins[ i ].joints.Num() == 0 ) {
			return Fail( "skin %d has no joints", i );
		}
	}
	return true;
}

/*
================
idGLTF::ParseCameras
================
*/
void idGLTF::ParseCameras( void ) {
	int i, value;

	cameras.SetNum( NumElements( 0, "cameras" ) );
	for ( i = 0, value = FirstElement( 0, "cameras" ); value >= 0; i++, value = json[ value ].next ) {
		cameras[ i ] = GetFloat( FindMember( FindMember( value, "perspective" ), "yfov" ) );
	}
}

/*
================
idGLTF::ParseNodes
================
*/
bool idGLTF::ParseNodes( void ) {
	int i, j, value, child;

	nodes.SetNum( NumElements( 0, "nodes" ) );
	for ( i = 0, value = FirstElement( 0, "nodes" ); value >= 0; i++, value = json[ value ].next ) {
		idGLTFNode &node = nodes[ i ];

		node.name = GetString( value, "name", "" );
		if ( node.name.Length() == 0 ) {
			node.name = va( "node%d", i );
		}
		node.mesh = GetInt( value, "mesh", -1 );
		node.skin = GetInt( value, "skin", -1 );
		if ( node.mesh >= meshes.Num() || node.skin >= skins.Num() ) {
			return Fail( "node '%s' has an invalid mesh or skin", node.name.c_str() );
		}
		node.camera = GetInt( value, "camera", -1 );
		if ( node.camera >= cameras.Num() ) {
			return Fail( "node '%s' has an invalid camera", node.name.c_str() );
		}
		for ( child = FirstElement( FindMember( value, "extras" ), "cuts" ); child >= 0; child = json[ child ].next ) {
			const double number = json[ child ].type == JSON_NUMBER ? json[ child ].number : 0.0;
			if ( number >= 1.0 && number <= 2147483647.0 ) {
				node.cuts.Append( (int)number );
			}
		}

		for ( child = FirstElement( value, "children" ); child >= 0; child = json[ child ].next ) {
			const double number = json[ child ].type == JSON_NUMBER ? json[ child ].number : -1.0;
			if ( !( number >= 0.0 && number < nodes.Num() ) || nodes[ (int)number ].parent >= 0 ) {
				return Fail( "node '%s' has an invalid child", node.name.c_str() );
			}
			nodes[ (int)number ].parent = i;
			node.children.Append( (int)number );
		}

		if ( NumElements( value, "matrix" ) == 16 ) {
			// these are stored by column
			node.hasMatrix = true;
			for ( j = 0, child = FirstElement( value, "matrix" ); child >= 0; j++, child = json[ child ].next ) {
				node.matrix[ j & 3 ][ j >> 2 ] = GetFloat( child );
			}
		}
		if ( NumElements( value, "translation" ) == 3 ) {
			for ( j = 0, child = FirstElement( value, "translation" ); child >= 0; j++, child = json[ child ].next ) {
				node.transform.translation[ j ] = GetFloat( child );
			}
		}
		if ( NumElements( value, "rotation" ) == 4 ) {
			for ( j = 0, child = FirstElement( value, "rotation" ); child >= 0; j++, child = json[ child ].next ) {
				node.transform.rotation[ j ] = GetFloat( child );
			}
			node.transform.rotation.Normalize();
		}
		if ( NumElements( value, "scale" ) == 3 ) {
			for ( j = 0, child = FirstElement( value, "scale" ); child >= 0; j++, child = json[ child ].next ) {
				node.transform.scale[ j ] = GetFloat( child );
			}
		}
	}
	return true;
}

/*
================
idGLTF::LinkNodes

Checks the hierarchy and finds the nodes that are part of the default scene
================
*/
bool idGLTF::LinkNodes( void ) {
	idList<bool> sceneRoot;
	int i, j, depth, value;

	sceneRoot.SetNum( nodes.Num() );
	for ( i = 0; i < nodes.Num(); i++ ) {
		sceneRoot[ i ] = false;
	}

	if ( NumElements( 0, "scenes" ) > 0 ) {
		int scene = FirstElement( 0, "scenes" );
		for ( i = GetInt( 0, "scene", 0 ); i > 0 && json[ scene ].next >= 0; i-- ) {
			scene = json[ scene ].next;
		}
		for ( value = FirstElement( scene, "nodes" ); value >= 0; value = json[ value ].next ) {
			const double number = json[ value ].type == JSON_NUMBER ? json[ value ].number : -1.0;
			if ( !( number >= 0.0 && number < nodes.Num() ) ) {
				return Fail( "the scene has an invalid node" );
			}
			sceneRoot[ (int)number ] = true;
		}
	} else {
		for ( i = 0; i < nodes.Num(); i++ ) {
			sceneRoot[ i ] = ( nodes[ i ].parent < 0 );
		}
	}

	for ( i = 0; i < nodes.Num(); i++ ) {
		for ( j = i, depth = 0; j >= 0; j = nodes[ j ].parent, depth++ ) {
			if ( depth > GLTF_MAX_NODE_DEPTH ) {
				return Fail( "node '%s' is nested too deeply or is its own parent", nodes[ i ].name.c_str() );
			}
			if ( sceneRoot[ j ] ) {
				nodes[ i ].inScene = true;
			}
		}
	}
	return true;
}

/*
================
idGLTF::ParseAnimations
================
*/
bool idGLTF::ParseAnimations( void ) {
	int i, value, element;

	animations.SetNum( NumElements( 0, "animations" ) );
	for ( i = 0, value = FirstElement( 0, "animations" ); value >= 0; i++, value = json[ value ].next ) {
		idGLTFAnimation &anim = animations[ i ];
		idList<int> samplers;

		anim.name = GetString( value, "name", "" );
		if ( anim.name.Length() == 0 ) {
			anim.name = va( "anim%d", i );
		}

		for ( element = FirstElement( value, "samplers" ); element >= 0; element = json[ element ].next ) {
			samplers.Append( element );
		}

		for ( element = FirstElement( value, "channels" ); element >= 0; element = json[ element ].next ) {
			const int target = FindMember( element, "target" );
			const int sampler = GetInt( element, "sampler", -1 );
			const char *path = GetString( target, "path", "" );
			idGLTFChannel channel;

			channel.node = GetInt( target, "node", -1 );
			if ( idStr::Cmp( path, "pointer" ) == 0 ) {
				const int extension = FindMember( FindMember( target, "extensions" ), "KHR_animation_pointer" );
				const char *pointer = GetString( extension, "pointer", "" );
				int length = 0;

				if ( sscanf( pointer, "/cameras/%d/perspective/yfov%n", &channel.node, &length ) != 1
						|| length == 0 || pointer[ length ] != '\0' ) {
					continue;		// anything else that is animated isn't used
				}
				channel.path = GLTF_PATH_FOV;
			} else if ( channel.node < 0 ) {
				continue;		// the target is defined by an extension
			} else if ( idStr::Cmp( path, "translation" ) == 0 ) {
				channel.path = GLTF_PATH_TRANSLATION;
			} else if ( idStr::Cmp( path, "rotation" ) == 0 ) {
				channel.path = GLTF_PATH_ROTATION;
			} else if ( idStr::Cmp( path, "scale" ) == 0 ) {
				channel.path = GLTF_PATH_SCALE;
			} else {
				continue;		// morph target weights
			}
			if ( channel.node < 0 || channel.node >= ( channel.path == GLTF_PATH_FOV ? cameras.Num() : nodes.Num() ) || sampler < 0 || sampler >= samplers.Num() ) {
				return Fail( "animation '%s' has an invalid channel", anim.name.c_str() );
			}

			const char *lerp = GetString( samplers[ sampler ], "interpolation", "LINEAR" );
			if ( idStr::Cmp( lerp, "STEP" ) == 0 ) {
				channel.lerp = GLTF_LERP_STEP;
			} else if ( idStr::Cmp( lerp, "CUBICSPLINE" ) == 0 ) {
				channel.lerp = GLTF_LERP_CUBICSPLINE;
			} else {
				channel.lerp = GLTF_LERP_LINEAR;
			}
			channel.input = GetInt( samplers[ sampler ], "input", -1 );
			channel.output = GetInt( samplers[ sampler ], "output", -1 );
			anim.channels.Append( channel );
		}
	}
	return true;
}

/*
===============================================================================

	Accessors

===============================================================================
*/

/*
================
idGLTF::GetElements

Returns NULL if any of the elements is outside of the buffer
================
*/
const byte *idGLTF::GetElements( int view, int byteOffset, int elementSize, int count, int &stride ) const {
	if ( view < 0 || view >= bufferViews.Num() || count <= 0 ) {
		return NULL;
	}

	const bufferView_t &bufferView = bufferViews[ view ];
	if ( bufferView.buffer < 0 || bufferView.buffer >= buffers.Num() ) {
		return NULL;
	}

	const buffer_t &buffer = buffers[ bufferView.buffer ];
	stride = bufferView.byteStride ? bufferView.byteStride : elementSize;

	// the sum can be larger than an integer
	const double end = (double)byteOffset + (double)stride * ( count - 1 ) + elementSize;
	if ( end > bufferView.byteLength || (double)bufferView.byteOffset + end > buffer.length ) {
		return NULL;
	}
	return buffer.data + bufferView.byteOffset + byteOffset;
}

/*
================
idGLTF::ReadAccessor
================
*/
bool idGLTF::ReadAccessor( int index, idList<double> &values, int &numComponents ) const {
	int i, j, stride;

	if ( index < 0 || index >= accessors.Num() ) {
		return Fail( "invalid accessor %d", index );
	}

	const accessor_t &accessor = accessors[ index ];
	const int componentSize = ComponentSize( accessor.componentType );
	const int elementSize = componentSize * accessor.numComponents;

	numComponents = accessor.numComponents;

	if ( accessor.bufferView >= 0 ) {
		const byte *data = GetElements( accessor.bufferView, accessor.byteOffset, elementSize, accessor.count, stride );
		if ( data == NULL ) {
			return Fail( "accessor %d is outside of its buffer", index );
		}
		values.SetNum( accessor.count * numComponents );
		for ( i = 0; i < accessor.count; i++, data += stride ) {
			for ( j = 0; j < numComponents; j++ ) {
				values[ i * numComponents + j ] = ReadComponent( data + j * componentSize, accessor.componentType, accessor.normalized );
			}
		}
	} else {
		if ( accessor.count <= 0 || accessor.count > GLTF_MAX_ZERO_ELEMENTS ) {
			return Fail( "accessor %d has an invalid size", index );
		}
		values.SetNum( accessor.count * numComponents );
		for ( i = 0; i < values.Num(); i++ ) {
			values[ i ] = 0.0;
		}
	}

	if ( accessor.sparseCount > 0 ) {
		int indexStride;
		const byte *indexes = GetElements( accessor.sparseIndicesView, accessor.sparseIndicesOffset, ComponentSize( accessor.sparseIndicesType ), accessor.sparseCount, indexStride );
		const byte *data = GetElements( accessor.sparseValuesView, accessor.sparseValuesOffset, elementSize, accessor.sparseCount, stride );
		if ( indexes == NULL || data == NULL ) {
			return Fail( "accessor %d is outside of its buffer", index );
		}
		for ( i = 0; i < accessor.sparseCount; i++, indexes += indexStride, data += stride ) {
			const double element = ReadComponent( indexes, accessor.sparseIndicesType, false );
			if ( !( element >= 0.0 && element < accessor.count ) ) {
				return Fail( "accessor %d has an invalid index", index );
			}
			for ( j = 0; j < numComponents; j++ ) {
				values[ (int)element * numComponents + j ] = ReadComponent( data + j * componentSize, accessor.componentType, accessor.normalized );
			}
		}
	}
	return true;
}

/*
================
idGLTF::ReadFloats
================
*/
bool idGLTF::ReadFloats( int index, int numComponents, idList<float> &values ) const {
	idList<double> data;
	int actualComponents;

	if ( !ReadAccessor( index, data, actualComponents ) ) {
		return false;
	}
	if ( actualComponents != numComponents ) {
		return Fail( "accessor %d has %d components instead of %d", index, actualComponents, numComponents );
	}
	values.SetNum( data.Num() );
	for ( int i = 0; i < data.Num(); i++ ) {
		values[ i ] = (float)data[ i ];
		if ( FLOAT_IS_NAN( values[ i ] ) || FLOAT_IS_INF( values[ i ] ) ) {
			return Fail( "accessor %d has invalid numbers", index );
		}
	}
	return true;
}

/*
================
idGLTF::ReadInts
================
*/
bool idGLTF::ReadInts( int index, int numComponents, idList<int> &values ) const {
	idList<double> data;
	int actualComponents;

	if ( !ReadAccessor( index, data, actualComponents ) ) {
		return false;
	}
	if ( actualComponents != numComponents ) {
		return Fail( "accessor %d has %d components instead of %d", index, actualComponents, numComponents );
	}
	values.SetNum( data.Num() );
	for ( int i = 0; i < data.Num(); i++ ) {
		// the caller checks the range, so this only has to be something invalid
		values[ i ] = ( data[ i ] >= 0.0 && data[ i ] < 2147483647.0 ) ? (int)data[ i ] : -1;
	}
	return true;
}

/*
===============================================================================

	Meshes

===============================================================================
*/

/*
================
idGLTF::MaterialName
================
*/
const char *idGLTF::MaterialName( int material ) const {
	return ( material >= 0 && material < materials.Num() ) ? materials[ material ].c_str() : "";
}

/*
================
idGLTF::ReadGeometry
================
*/
bool idGLTF::ReadGeometry( const idGLTFPrimitive &primitive, idGLTFGeometry &geometry ) const {
	idList<float>	values;
	idList<int>		indexes;
	int				i, j;

	geometry.normals.Clear();
	geometry.st.Clear();
	geometry.colors.Clear();
	geometry.joints.Clear();
	geometry.weights.Clear();
	geometry.indexes.Clear();
	geometry.numInfluences = 0;

	if ( primitive.mode != GLTF_TRIANGLES && primitive.mode != GLTF_TRIANGLE_STRIP && primitive.mode != GLTF_TRIANGLE_FAN ) {
		return Fail( "points and lines aren't supported and are ignored" );
	}

	// vertexes
	if ( !ReadFloats( primitive.position, 3, values ) ) {
		return false;
	}
	const int numVerts = values.Num() / 3;
	geometry.xyz.SetNum( numVerts );
	for ( i = 0; i < numVerts; i++ ) {
		geometry.xyz[ i ] = VectorToEngine( idVec3( values[ i * 3 + 0 ], values[ i * 3 + 1 ], values[ i * 3 + 2 ] ) ) * GLTF_UNITS_PER_METER;
	}

	if ( primitive.normal >= 0 ) {
		if ( !ReadFloats( primitive.normal, 3, values ) || values.Num() != numVerts * 3 ) {
			return Fail( "a mesh has invalid normals" );
		}
		geometry.normals.SetNum( numVerts );
		for ( i = 0; i < numVerts; i++ ) {
			geometry.normals[ i ] = VectorToEngine( idVec3( values[ i * 3 + 0 ], values[ i * 3 + 1 ], values[ i * 3 + 2 ] ) );
		}
	}

	if ( primitive.texCoord >= 0 ) {
		if ( !ReadFloats( primitive.texCoord, 2, values ) || values.Num() != numVerts * 2 ) {
			return Fail( "a mesh has invalid texture coordinates" );
		}
		geometry.st.SetNum( numVerts );
		for ( i = 0; i < numVerts; i++ ) {
			geometry.st[ i ].Set( values[ i * 2 + 0 ], values[ i * 2 + 1 ] );
		}
	}

	if ( primitive.color >= 0 ) {
		// these can be with or without alpha
		idList<double> colors;
		int numComponents;
		if ( !ReadAccessor( primitive.color, colors, numComponents ) || numComponents < 3 || numComponents > 4 || colors.Num() != numVerts * numComponents ) {
			return Fail( "a mesh has invalid colors" );
		}
		geometry.colors.SetNum( numVerts * 4 );
		for ( i = 0; i < numVerts; i++ ) {
			geometry.colors[ i * 4 + 3 ] = 255;
			for ( j = 0; j < numComponents; j++ ) {
				geometry.colors[ i * 4 + j ] = idMath::Ftoi( idMath::ClampFloat( 0.0f, 1.0f, (float)colors[ i * numComponents + j ] ) * 255.0f + 0.5f );
			}
		}
	}

	if ( primitive.joints[ 0 ] >= 0 && primitive.weights[ 0 ] >= 0 ) {
		const int numSets = ( primitive.joints[ 1 ] >= 0 && primitive.weights[ 1 ] >= 0 ) ? 2 : 1;

		geometry.numInfluences = numSets * 4;
		geometry.joints.SetNum( numVerts * geometry.numInfluences );
		geometry.weights.SetNum( numVerts * geometry.numInfluences );
		for ( int set = 0; set < numSets; set++ ) {
			if ( !ReadInts( primitive.joints[ set ], 4, indexes ) || indexes.Num() != numVerts * 4
					|| !ReadFloats( primitive.weights[ set ], 4, values ) || values.Num() != numVerts * 4 ) {
				return Fail( "a mesh has invalid joint weights" );
			}
			for ( i = 0; i < numVerts; i++ ) {
				for ( j = 0; j < 4; j++ ) {
					geometry.joints[ i * geometry.numInfluences + set * 4 + j ] = indexes[ i * 4 + j ];
					geometry.weights[ i * geometry.numInfluences + set * 4 + j ] = values[ i * 4 + j ];
				}
			}
		}
	}

	// triangles
	if ( primitive.indices >= 0 ) {
		if ( !ReadInts( primitive.indices, 1, indexes ) ) {
			return false;
		}
		for ( i = 0; i < indexes.Num(); i++ ) {
			if ( indexes[ i ] < 0 || indexes[ i ] >= numVerts ) {
				return Fail( "a mesh has invalid indexes" );
			}
		}
	} else {
		indexes.SetNum( numVerts );
		for ( i = 0; i < numVerts; i++ ) {
			indexes[ i ] = i;
		}
	}

	const bool separate = ( primitive.mode == GLTF_TRIANGLES );
	const int numTris = separate ? indexes.Num() / 3 : indexes.Num() - 2;
	if ( numTris <= 0 ) {
		return Fail( "a mesh has no triangles" );
	}

	geometry.indexes.SetNum( numTris * 3 );
	for ( i = 0; i < numTris; i++ ) {
		int a, b, c;

		if ( separate ) {
			a = i * 3;
			b = i * 3 + 1;
			c = i * 3 + 2;
		} else if ( primitive.mode == GLTF_TRIANGLE_FAN ) {
			a = 0;
			b = i + 1;
			c = i + 2;
		} else {
			// every other triangle of a strip is the other way around
			a = i;
			b = i + 1 + ( i & 1 );
			c = i + 2 - ( i & 1 );
		}
		geometry.indexes[ i * 3 + 0 ] = indexes[ a ];
		geometry.indexes[ i * 3 + 1 ] = indexes[ c ];
		geometry.indexes[ i * 3 + 2 ] = indexes[ b ];
	}
	return true;
}

/*
================
idGLTF::ReadInverseBindMatrices
================
*/
bool idGLTF::ReadInverseBindMatrices( const idGLTFSkin &skin, idList<idMat4> &matrices ) const {
	idList<float> values;
	idMat4 matrix;
	int i, j;

	matrices.SetNum( skin.joints.Num() );
	if ( skin.inverseBindMatrices < 0 ) {
		for ( i = 0; i < matrices.Num(); i++ ) {
			matrices[ i ].Identity();
		}
		return true;
	}

	if ( !ReadFloats( skin.inverseBindMatrices, 16, values ) || values.Num() < matrices.Num() * 16 ) {
		return Fail( "a skin has invalid bind matrices" );
	}
	for ( i = 0; i < matrices.Num(); i++ ) {
		for ( j = 0; j < 16; j++ ) {
			matrix[ j & 3 ][ j >> 2 ] = values[ i * 16 + j ];
		}
		matrices[ i ] = MatrixToEngine( matrix );
	}
	return true;
}

/*
================
idGLTF::GetNodeMatrices
================
*/
void idGLTF::GetNodeMatrices( idList<idMat4> &matrices ) const {
	idList<gltfTransform_t> transforms;

	transforms.SetNum( nodes.Num() );
	for ( int i = 0; i < nodes.Num(); i++ ) {
		transforms[ i ] = nodes[ i ].transform;
	}
	GetNodeMatrices( transforms, matrices );
}

/*
================
idGLTF::GetNodeMatrices
================
*/
void idGLTF::GetNodeMatrices( const idList<gltfTransform_t> &transforms, idList<idMat4> &matrices ) const {
	idList<int> order;
	int i, j;

	matrices.SetNum( nodes.Num() );

	// nodes can be in any order in the file, but parents have to be done first
	order.Resize( nodes.Num() );
	for ( i = 0; i < nodes.Num(); i++ ) {
		if ( nodes[ i ].parent < 0 ) {
			order.Append( i );
		}
	}
	for ( i = 0; i < order.Num(); i++ ) {
		const idGLTFNode &node = nodes[ order[ i ] ];
		const idMat4 local = MatrixToEngine( node.hasMatrix ? node.matrix : TransformToMatrix( transforms[ order[ i ] ] ) );

		matrices[ order[ i ] ] = ( node.parent < 0 ) ? local : matrices[ node.parent ] * local;
		for ( j = 0; j < node.children.Num(); j++ ) {
			order.Append( node.children[ j ] );
		}
	}
}

/*
===============================================================================

	Animations

===============================================================================
*/

/*
================
idGLTF::FindAnimation
================
*/
int idGLTF::FindAnimation( const char *animName ) const {
	for ( int i = 0; i < animations.Num(); i++ ) {
		if ( animations[ i ].name.Icmp( animName ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
NumChannelComponents
================
*/
static int NumChannelComponents( const idGLTFChannel &channel ) {
	switch( channel.path ) {
		case GLTF_PATH_ROTATION:
			return 4;
		case GLTF_PATH_FOV:
			return 1;
		default:
			return 3;
	}
}

/*
================
idGLTF::AffectsNode

Returns true if the channel moves the node or one of its parents, or if it
changes the camera of the node
================
*/
bool idGLTF::AffectsNode( const idGLTFChannel &channel, int node ) const {
	if ( channel.path == GLTF_PATH_FOV ) {
		return channel.node == nodes[ node ].camera;
	}
	for ( ; node >= 0; node = nodes[ node ].parent ) {
		if ( channel.node == node ) {
			return true;
		}
	}
	return false;
}

/*
================
idGLTF::FindCamera
================
*/
int idGLTF::FindCamera( int anim ) const {
	int first = -1;

	for ( int i = 0; i < nodes.Num(); i++ ) {
		// orthographic cameras have no field of view
		if ( !nodes[ i ].inScene || nodes[ i ].camera < 0 || cameras[ nodes[ i ].camera ] <= 0.0f ) {
			continue;
		}
		if ( first < 0 ) {
			first = i;
		}
		if ( anim < 0 ) {
			break;
		}
		for ( int j = 0; j < animations[ anim ].channels.Num(); j++ ) {
			if ( AffectsNode( animations[ anim ].channels[ j ], i ) ) {
				return i;
			}
		}
	}
	return first;
}

/*
================
idGLTF::LoadAnimation
================
*/
bool idGLTF::LoadAnimation( int anim ) {
	idGLTFAnimation &animation = animations[ anim ];

	if ( animation.loaded ) {
		return true;
	}
	for ( int i = 0; i < animation.channels.Num(); i++ ) {
		idGLTFChannel &channel = animation.channels[ i ];
		const int numComponents = NumChannelComponents( channel );
		const int valuesPerKey = ( channel.lerp == GLTF_LERP_CUBICSPLINE ) ? 3 : 1;

		if ( !ReadFloats( channel.input, 1, channel.times ) || !ReadFloats( channel.output, numComponents, channel.values )
				|| channel.values.Num() != channel.times.Num() * numComponents * valuesPerKey ) {
			return Fail( "animation '%s' has invalid keys", animation.name.c_str() );
		}
		for ( int j = 1; j < channel.times.Num(); j++ ) {
			if ( channel.times[ j ] < channel.times[ j - 1 ] ) {
				return Fail( "animation '%s' has keys in the wrong order", animation.name.c_str() );
			}
		}
	}
	animation.loaded = true;
	return true;
}

/*
================
idGLTF::GetAnimationRange
================
*/
void idGLTF::GetAnimationRange( int anim, float &start, float &end ) const {
	const idGLTFAnimation &animation = animations[ anim ];

	start = end = 0.0f;
	for ( int i = 0; i < animation.channels.Num(); i++ ) {
		const idList<float> &times = animation.channels[ i ].times;

		if ( i == 0 || times[ 0 ] < start ) {
			start = times[ 0 ];
		}
		if ( i == 0 || times[ times.Num() - 1 ] > end ) {
			end = times[ times.Num() - 1 ];
		}
	}
}

/*
================
idGLTF::GetAnimationFrameRate

glTF only stores the time of the keys, but frame commands and the animation
code work with frames, so find the rate that was used in the modeling program.
================
*/
int idGLTF::GetAnimationFrameRate( int anim ) const {
	static const int frameRates[] = { 24, 25, 30, 48, 50, 60, 120 };
	const int numFrameRates = sizeof( frameRates ) / sizeof( frameRates[ 0 ] );
	const idGLTFAnimation &animation = animations[ anim ];
	float start, end;

	GetAnimationRange( anim, start, end );

	for ( int i = 0; i < numFrameRates; i++ ) {
		bool fits = true;
		for ( int j = 0; j < animation.channels.Num() && fits; j++ ) {
			const idList<float> &times = animation.channels[ j ].times;
			for ( int k = 0; k < times.Num(); k++ ) {
				const float frame = ( times[ k ] - start ) * frameRates[ i ];
				if ( idMath::Fabs( frame - idMath::Rint( frame ) ) > 0.02f ) {
					fits = false;
					break;
				}
			}
		}
		if ( fits ) {
			return frameRates[ i ];
		}
	}
	return 60;
}

/*
================
idGLTF::AnimatesScale
================
*/
bool idGLTF::AnimatesScale( int anim ) const {
	const idGLTFAnimation &animation = animations[ anim ];

	for ( int i = 0; i < animation.channels.Num(); i++ ) {
		const idGLTFChannel &channel = animation.channels[ i ];
		if ( channel.path != GLTF_PATH_SCALE || channel.lerp == GLTF_LERP_CUBICSPLINE ) {
			continue;
		}
		for ( int j = 3; j < channel.values.Num(); j++ ) {
			if ( idMath::Fabs( channel.values[ j ] - channel.values[ j % 3 ] ) > 0.01f * idMath::Fabs( channel.values[ j % 3 ] ) ) {
				return true;
			}
		}
	}
	return false;
}

/*
================
SampleChannel
================
*/
static void SampleChannel( const idGLTFChannel &channel, float time, float *result ) {
	const int	numComponents = NumChannelComponents( channel );
	const int	valuesPerKey = ( channel.lerp == GLTF_LERP_CUBICSPLINE ) ? 3 : 1;
	const int	stride = numComponents * valuesPerKey;
	const float *values = channel.values.Ptr() + ( valuesPerKey == 3 ? numComponents : 0 );	// skip the first in tangent
	const int	numKeys = channel.times.Num();
	int			i, low, high;

	// find the last key that isn't after the given time
	low = 0;
	high = numKeys - 1;
	while ( low < high ) {
		int mid = ( low + high + 1 ) >> 1;
		if ( channel.times[ mid ] <= time ) {
			low = mid;
		} else {
			high = mid - 1;
		}
	}

	const float *from = values + low * stride;
	const float length = ( low + 1 < numKeys ) ? channel.times[ low + 1 ] - channel.times[ low ] : 0.0f;

	if ( channel.lerp == GLTF_LERP_STEP || length <= 0.0f || time <= channel.times[ low ] ) {
		for ( i = 0; i < numComponents; i++ ) {
			result[ i ] = from[ i ];
		}
		return;
	}

	const float *to = from + stride;
	const float f = ( time - channel.times[ low ] ) / length;

	if ( channel.lerp == GLTF_LERP_CUBICSPLINE ) {
		const float f2 = f * f;
		const float f3 = f2 * f;
		const float *outTangent = from + numComponents;
		const float *inTangent = to - numComponents;

		for ( i = 0; i < numComponents; i++ ) {
			result[ i ] =	( 2.0f * f3 - 3.0f * f2 + 1.0f ) * from[ i ] + ( f3 - 2.0f * f2 + f ) * length * outTangent[ i ] +
							( 3.0f * f2 - 2.0f * f3 ) * to[ i ] + ( f3 - f2 ) * length * inTangent[ i ];
		}
	} else if ( channel.path == GLTF_PATH_ROTATION ) {
		idQuat q;
		q.Slerp( idQuat( from[ 0 ], from[ 1 ], from[ 2 ], from[ 3 ] ), idQuat( to[ 0 ], to[ 1 ], to[ 2 ], to[ 3 ] ), f );
		for ( i = 0; i < 4; i++ ) {
			result[ i ] = q[ i ];
		}
	} else {
		for ( i = 0; i < numComponents; i++ ) {
			result[ i ] = from[ i ] + f * ( to[ i ] - from[ i ] );
		}
	}
}

/*
================
idGLTF::SampleAnimation
================
*/
void idGLTF::SampleAnimation( int anim, float time, idList<gltfTransform_t> &transforms ) const {
	const idGLTFAnimation &animation = animations[ anim ];
	float value[ 4 ];
	int i;

	transforms.SetNum( nodes.Num(), false );
	for ( i = 0; i < nodes.Num(); i++ ) {
		transforms[ i ] = nodes[ i ].transform;
	}
	for ( i = 0; i < animation.channels.Num(); i++ ) {
		const idGLTFChannel &channel = animation.channels[ i ];
		if ( channel.path == GLTF_PATH_FOV ) {
			continue;
		}
		gltfTransform_t &transform = transforms[ channel.node ];

		SampleChannel( channel, time, value );
		switch( channel.path ) {
			case GLTF_PATH_TRANSLATION:
				transform.translation.Set( value[ 0 ], value[ 1 ], value[ 2 ] );
				break;
			case GLTF_PATH_ROTATION:
				transform.rotation.Set( value[ 0 ], value[ 1 ], value[ 2 ], value[ 3 ] );
				transform.rotation.Normalize();
				break;
			case GLTF_PATH_SCALE:
				transform.scale.Set( value[ 0 ], value[ 1 ], value[ 2 ] );
				break;
			default:
				break;
		}
	}
}

/*
================
idGLTF::GetCameraFov
================
*/
float idGLTF::GetCameraFov( int node, int anim, float time ) const {
	const int camera = nodes[ node ].camera;
	float value[ 4 ];

	if ( anim >= 0 ) {
		const idGLTFAnimation &animation = animations[ anim ];
		for ( int i = 0; i < animation.channels.Num(); i++ ) {
			if ( animation.channels[ i ].path == GLTF_PATH_FOV && animation.channels[ i ].node == camera ) {
				SampleChannel( animation.channels[ i ], time, value );
				return value[ 0 ];
			}
		}
	}
	return cameras[ camera ];
}

/*
================
idGLTF::IsCameraCut
================
*/
bool idGLTF::IsCameraCut( int node, int anim, float from, float to ) const {
	const idGLTFAnimation &animation = animations[ anim ];
	float a[ 4 ], b[ 4 ];

	for ( int i = 0; i < animation.channels.Num(); i++ ) {
		const idGLTFChannel &channel = animation.channels[ i ];
		if ( channel.lerp != GLTF_LERP_STEP || !AffectsNode( channel, node ) ) {
			continue;
		}
		SampleChannel( channel, from, a );
		SampleChannel( channel, to, b );
		for ( int j = 0; j < NumChannelComponents( channel ); j++ ) {
			if ( a[ j ] != b[ j ] ) {
				return true;
			}
		}
	}
	return false;
}

/*
===============================================================================

	idGLTFSkeleton

===============================================================================
*/

/*
================
idGLTFSkeleton::AddJoints_r
================
*/
void idGLTFSkeleton::AddJoints_r( const idGLTF &gltf, const idList<bool> &isJoint, int node, int parentJoint ) {
	const idGLTFNode &gltfNode = gltf.Nodes()[ node ];
	idList<int> children;
	int i, j;

	if ( isJoint[ node ] ) {
		gltfJoint_t joint;

		joint.name = gltfNode.name;
		joint.node = node;
		joint.parent = parentJoint;
		parentJoint = joints.Append( joint );
		nodeJoints[ node ] = parentJoint;
	}

	for ( i = 0; i < gltfNode.children.Num(); i++ ) {
		for ( j = 0; j < children.Num(); j++ ) {
			if ( gltf.Nodes()[ gltfNode.children[ i ] ].name.Cmp( gltf.Nodes()[ children[ j ] ].name ) < 0 ) {
				break;
			}
		}
		children.Insert( gltfNode.children[ i ], j );
	}
	for ( i = 0; i < children.Num(); i++ ) {
		AddJoints_r( gltf, isJoint, children[ i ], parentJoint );
	}
}

/*
================
idGLTFSkeleton::Init
================
*/
bool idGLTFSkeleton::Init( const idGLTF &gltf ) {
	const idList<idGLTFNode> &nodes = gltf.Nodes();
	idList<bool> usedSkins;
	idList<bool> isJoint;
	bool anyUsed = false;
	int i, j, root, numRoots;

	joints.Clear();
	nodeJoints.SetNum( nodes.Num() );
	isJoint.SetNum( nodes.Num() );
	for ( i = 0; i < nodes.Num(); i++ ) {
		nodeJoints[ i ] = -1;
		isJoint[ i ] = false;
	}

	// files with nothing but animations can have a skin that isn't used by any mesh
	usedSkins.SetNum( gltf.Skins().Num() );
	for ( i = 0; i < usedSkins.Num(); i++ ) {
		usedSkins[ i ] = false;
	}
	for ( i = 0; i < nodes.Num(); i++ ) {
		if ( nodes[ i ].inScene && nodes[ i ].skin >= 0 ) {
			usedSkins[ nodes[ i ].skin ] = true;
			anyUsed = true;
		}
	}
	for ( i = 0; i < usedSkins.Num(); i++ ) {
		if ( usedSkins[ i ] || !anyUsed ) {
			for ( j = 0; j < gltf.Skins()[ i ].joints.Num(); j++ ) {
				isJoint[ gltf.Skins()[ i ].joints[ j ] ] = true;
			}
		}
	}

	// find the joints that have no other joint above them
	root = -1;
	numRoots = 0;
	for ( i = 0; i < nodes.Num(); i++ ) {
		if ( !isJoint[ i ] ) {
			continue;
		}
		for ( j = nodes[ i ].parent; j >= 0 && !isJoint[ j ]; j = nodes[ j ].parent ) {
		}
		if ( j < 0 ) {
			root = i;
			numRoots++;
		}
	}
	if ( numRoots == 0 ) {
		return false;
	}

	if ( numRoots == 1 && ( nodes[ root ].name.Icmp( "origin" ) == 0 || nodes[ root ].name.Icmp( "root" ) == 0 ) ) {
		AddJoints_r( gltf, isJoint, root, -1 );
	} else {
		gltfJoint_t origin;

		origin.name = "origin";
		origin.node = -1;
		origin.parent = -1;
		joints.Append( origin );
		for ( i = 0; i < nodes.Num(); i++ ) {
			if ( nodes[ i ].parent < 0 ) {
				AddJoints_r( gltf, isJoint, i, 0 );
			}
		}
	}
	return true;
}

/*
================
idGLTFSkeleton::GetPose
================
*/
void idGLTFSkeleton::GetPose( const idList<idMat4> &nodeMatrices, idList<idMat3> &axis, idList<idVec3> &origin ) const {
	axis.SetNum( joints.Num(), false );
	origin.SetNum( joints.Num(), false );
	for ( int i = 0; i < joints.Num(); i++ ) {
		if ( joints[ i ].node < 0 ) {
			axis[ i ].Identity();
			origin[ i ].Zero();
		} else {
			const idMat4 &matrix = nodeMatrices[ joints[ i ].node ];
			axis[ i ] = MatrixToRotation( matrix );
			origin[ i ].Set( matrix[ 0 ][ 3 ], matrix[ 1 ][ 3 ], matrix[ 2 ][ 3 ] );
		}
	}
}

/*
================
idGLTFSkeleton::BuildMeshes
================
*/
bool idGLTFSkeleton::BuildMeshes( const idGLTF &gltf, idList<idGLTFSkinnedMesh> &skinnedMeshes ) const {
	const idList<idGLTFNode> &nodes = gltf.Nodes();
	idList<idMat4>	nodeMatrices;
	idList<idMat3>	axis;
	idList<idVec3>	origin;
	idList<idMat4>	matrices;		// from the mesh to the model for every joint of the skin
	idList<int>		skinJoints;
	idGLTFGeometry	geometry;
	int				i, j, k, numMeshes;

	gltf.GetNodeMatrices( nodeMatrices );
	GetPose( nodeMatrices, axis, origin );

	numMeshes = 0;
	for ( i = 0; i < nodes.Num(); i++ ) {
		if ( nodes[ i ].inScene && nodes[ i ].mesh >= 0 ) {
			numMeshes += gltf.Meshes()[ nodes[ i ].mesh ].primitives.Num();
		}
	}
	skinnedMeshes.Clear();
	skinnedMeshes.Resize( Max( numMeshes, 1 ), 1 );

	for ( int nodeNum = 0; nodeNum < nodes.Num(); nodeNum++ ) {
		const idGLTFNode &node = nodes[ nodeNum ];

		if ( !node.inScene || node.mesh < 0 ) {
			continue;
		}

		const idGLTFMesh &mesh = gltf.Meshes()[ node.mesh ];
		for ( int primNum = 0; primNum < mesh.primitives.Num(); primNum++ ) {
			if ( !gltf.ReadGeometry( mesh.primitives[ primNum ], geometry ) ) {
				continue;
			}

			const int numVerts = geometry.xyz.Num();
			const bool skinned = ( node.skin >= 0 && geometry.numInfluences > 0 );

			if ( skinned ) {
				const idGLTFSkin &skin = gltf.Skins()[ node.skin ];

				if ( !gltf.ReadInverseBindMatrices( skin, matrices ) ) {
					return false;
				}
				skinJoints.SetNum( skin.joints.Num() );
				for ( i = 0; i < skin.joints.Num(); i++ ) {
					matrices[ i ] = nodeMatrices[ skin.joints[ i ] ] * matrices[ i ];
					skinJoints[ i ] = nodeJoints[ skin.joints[ i ] ];
				}
			} else {
				// attach all of it to the closest joint
				for ( i = nodeNum; i >= 0 && nodeJoints[ i ] < 0; i = nodes[ i ].parent ) {
				}
				matrices.SetNum( 1 );
				skinJoints.SetNum( 1 );
				matrices[ 0 ] = nodeMatrices[ nodeNum ];
				skinJoints[ 0 ] = ( i >= 0 ) ? nodeJoints[ i ] : 0;
			}

			idGLTFSkinnedMesh &out = skinnedMeshes.Alloc();

			out.material = gltf.MaterialName( mesh.primitives[ primNum ].material );
			out.st = geometry.st;
			if ( out.st.Num() == 0 ) {
				out.st.SetNum( numVerts );
				for ( i = 0; i < numVerts; i++ ) {
					out.st[ i ].Zero();
				}
			}

			out.firstWeight.SetNum( numVerts + 1 );
			out.weights.Resize( numVerts * ( skinned ? geometry.numInfluences : 1 ), 1024 );
			for ( i = 0; i < numVerts; i++ ) {
				float total = 0.0f;

				out.firstWeight[ i ] = out.weights.Num();
				if ( skinned ) {
					for ( j = 0; j < geometry.numInfluences; j++ ) {
						total += Max( geometry.weights[ i * geometry.numInfluences + j ], 0.0f );
					}
				}
				for ( j = 0; j < ( skinned ? geometry.numInfluences : 1 ); j++ ) {
					gltfWeight_t weight;
					int joint = 0;

					// vertexes without any weights follow the first joint
					weight.weight = ( j == 0 ) ? 1.0f : 0.0f;
					if ( total > 0.0f ) {
						joint = geometry.joints[ i * geometry.numInfluences + j ];
						weight.weight = geometry.weights[ i * geometry.numInfluences + j ] / total;
					}
					if ( weight.weight <= 0.0f ) {
						continue;
					}
					if ( joint < 0 || joint >= skinJoints.Num() ) {
						idLib::common->Warning( "%s: mesh '%s' has an invalid joint index", gltf.Name(), mesh.name.c_str() );
						return false;
					}

					weight.joint = skinJoints[ joint ];
					const idVec3 local = matrices[ joint ] * geometry.xyz[ i ] - origin[ weight.joint ];
					for ( k = 0; k < 3; k++ ) {
						weight.offset[ k ] = local * axis[ weight.joint ][ k ];
					}
					out.weights.Append( weight );
				}
			}
			out.firstWeight[ numVerts ] = out.weights.Num();

			out.indexes = geometry.indexes;
			if ( MatrixAxis( matrices[ 0 ] ).Determinant() < 0.0f ) {
				// mirrored, so the triangles have to be turned around
				for ( i = 0; i < out.indexes.Num(); i += 3 ) {
					idSwap( out.indexes[ i + 1 ], out.indexes[ i + 2 ] );
				}
			}
		}
	}
	return ( skinnedMeshes.Num() > 0 );
}
