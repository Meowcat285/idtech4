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

#include <random>	// before the macros in idlib/Str.h

#include "sys/platform.h"
#include "framework/File.h"
#include "framework/FileSystem.h"
#include "framework/Common.h"
#include "idlib/DeclBlock.h"
#include "idlib/containers/HashIndex.h"
#include "idlib/hashing/CRC32.h"

#include "idlib/MapFile.h"

/*
===============
MapFile_AppendFloats

Writes the shortest text that gives the same number again
===============
*/
void MapFile_AppendFloats( idStr &text, const float *values, int num ) {
	char	buffer[32];

	for ( int i = 0; i < num; i++ ) {
		// there is no reason to keep the sign of a zero
		const float value = ( values[i] == 0.0f ) ? 0.0f : values[i];

		for ( int precision = 6; precision <= 9; precision++ ) {
			idStr::snPrintf( buffer, sizeof( buffer ), "%.*g", precision, value );
			if ( (float)atof( buffer ) == value ) {
				break;
			}
		}
		if ( text.Length() ) {
			text += " ";
		}
		text += buffer;
	}
}

/*
===============
MapFile_ParseFloats

Returns the text after the numbers, or NULL if there aren't enough
===============
*/
const char *MapFile_ParseFloats( const char *text, float *values, int num ) {
	for ( int i = 0; i < num; i++ ) {
		char *end;

		values[i] = (float)strtod( text, &end );
		if ( end == text ) {
			return NULL;
		}
		text = end;
	}
	while ( *text == ' ' ) {
		text++;
	}
	return text;
}

/*
===============
MapFile_RotationToString
===============
*/
idStr MapFile_RotationToString( idMat3 rotation ) {
	idStr text;

	// 90 degrees shouldn't be a tiny bit off
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			const float rounded = idMath::Rint( rotation[i][j] );
			if ( idMath::Fabs( rotation[i][j] - rounded ) < 1e-6f ) {
				rotation[i][j] = rounded;
			}
		}
	}
	MapFile_AppendFloats( text, rotation.ToFloatPtr(), 9 );
	return text;
}

/*
===============
GetRotation

An entity has either a matrix or an angle
===============
*/
static idMat3 GetRotation( const idDict &epairs ) {
	idMat3 rotation;

	if ( !epairs.GetMatrix( "rotation", "1 0 0 0 1 0 0 0 1", rotation ) ) {
		// with doubles, because the last digit of a float sine isn't the same on every platform
		const double yaw = DEG2RAD( (double)epairs.GetFloat( "angle" ) );
		const float s = (float)sin( yaw );
		const float c = (float)cos( yaw );

		rotation = idMat3( c, s, 0.0f, -s, c, 0.0f, 0.0f, 0.0f, 1.0f );
		sscanf( MapFile_RotationToString( rotation ), "%f %f %f %f %f %f %f %f %f",
				&rotation[0][0], &rotation[0][1], &rotation[0][2],
				&rotation[1][0], &rotation[1][1], &rotation[1][2],
				&rotation[2][0], &rotation[2][1], &rotation[2][2] );
	}
	return rotation;
}

/*
===============
MapFile_BlockWarning
===============
*/
void MapFile_BlockWarning( const char *fileName, int line, const char *problem ) {
	idLib::common->Warning( "file %s, line %d: %s", fileName, line, problem );
}

/*
=================
ComputeAxisBase

Turns the texture axes (0,1,0) and (0,0,-1) of a side that faces along X to the given normal.
Uses no trigonometry, whose last digit isn't the same on every platform. A compiled level has to
match its map file on all of them.
=================
*/
static void ComputeAxisBase( const idVec3 &normal, idVec3 &texS, idVec3 &texT ) {
	double n[3];

	// do some cleaning
	for ( int i = 0; i < 3; i++ ) {
		n[i] = ( idMath::Fabs( normal[i] ) < 1e-6f ) ? 0.0 : normal[i];
	}

	const double lengthXY = sqrt( n[0] * n[0] + n[1] * n[1] );
	const double length = sqrt( lengthXY * lengthXY + n[2] * n[2] );
	const double cosZ = ( lengthXY > 0.0 ) ? n[0] / lengthXY : 1.0;
	const double sinZ = ( lengthXY > 0.0 ) ? n[1] / lengthXY : 0.0;
	const double cosY = ( length > 0.0 ) ? lengthXY / length : 1.0;
	const double sinY = ( length > 0.0 ) ? n[2] / length : 0.0;

	texS.Set( (float)-sinZ, (float)cosZ, 0.0f );
	// the texT vector is along -Z ( T texture coorinates axis )
	texT.Set( (float)( sinY * cosZ ), (float)( sinY * sinZ ), (float)-cosY );
}

/*
=================
idMapBrushSide::GetTextureVectors
=================
*/
void idMapBrushSide::GetTextureVectors( idVec4 v[2] ) const {
	int i;
	idVec3 texX, texY;

	ComputeAxisBase( plane.Normal(), texX, texY );
	for ( i = 0; i < 2; i++ ) {
		v[i][0] = texX[0] * texMat[i][0] + texY[0] * texMat[i][1];
		v[i][1] = texX[1] * texMat[i][0] + texY[1] * texMat[i][1];
		v[i][2] = texX[2] * texMat[i][0] + texY[2] * texMat[i][1];
		v[i][3] = texMat[i][2] + ( origin * v[i].ToVec3() );
	}
}

/*
=================
idMapPatch::Parse
=================
*/
idMapPatch *idMapPatch::Parse( idLexer &src, const idVec3 &origin, bool patchDef3, float version ) {
	float		info[7];
	idDrawVert *vert;
	idToken		token;
	int			i, j;

	if ( !src.ExpectTokenString( "{" ) ) {
		return NULL;
	}

	// read the material (we had an implicit 'textures/' in the old format...)
	if ( !src.ReadToken( &token ) ) {
		src.Error( "idMapPatch::Parse: unexpected EOF" );
		return NULL;
	}

	// Parse it
	if (patchDef3) {
		if ( !src.Parse1DMatrix( 7, info ) ) {
			src.Error( "idMapPatch::Parse: unable to Parse patchDef3 info" );
			return NULL;
		}
	} else {
		if ( !src.Parse1DMatrix( 5, info ) ) {
			src.Error( "idMapPatch::Parse: unable to parse patchDef2 info" );
			return NULL;
		}
	}

	idMapPatch *patch = new idMapPatch( info[0], info[1] );
	patch->SetSize( info[0], info[1] );
	if ( version < 2.0f ) {
		patch->SetMaterial( "textures/" + token );
	} else {
		patch->SetMaterial( token );
	}

	if ( patchDef3 ) {
		patch->SetHorzSubdivisions( info[2] );
		patch->SetVertSubdivisions( info[3] );
		patch->SetExplicitlySubdivided( true );
	}

	if ( patch->GetWidth() < 0 || patch->GetHeight() < 0 ) {
		src.Error( "idMapPatch::Parse: bad size" );
		delete patch;
		return NULL;
	}

	// these were written out in the wrong order, IMHO
	if ( !src.ExpectTokenString( "(" ) ) {
		src.Error( "idMapPatch::Parse: bad patch vertex data" );
		delete patch;
		return NULL;
	}
	for ( j = 0; j < patch->GetWidth(); j++ ) {
		if ( !src.ExpectTokenString( "(" ) ) {
			src.Error( "idMapPatch::Parse: bad vertex row data" );
			delete patch;
			return NULL;
		}
		for ( i = 0; i < patch->GetHeight(); i++ ) {
			float v[5];

			if ( !src.Parse1DMatrix( 5, v ) ) {
				src.Error( "idMapPatch::Parse: bad vertex column data" );
				delete patch;
				return NULL;
			}

			vert = &((*patch)[i * patch->GetWidth() + j]);
			vert->xyz[0] = v[0] - origin[0];
			vert->xyz[1] = v[1] - origin[1];
			vert->xyz[2] = v[2] - origin[2];
			vert->st[0] = v[3];
			vert->st[1] = v[4];
		}
		if ( !src.ExpectTokenString( ")" ) ) {
			delete patch;
			src.Error( "idMapPatch::Parse: unable to parse patch control points" );
			return NULL;
		}
	}
	if ( !src.ExpectTokenString( ")" ) ) {
		src.Error( "idMapPatch::Parse: unable to parse patch control points, no closure" );
		delete patch;
		return NULL;
	}

	// read any key/value pairs
	while( src.ReadToken( &token ) ) {
		if ( token == "}" ) {
			src.ExpectTokenString( "}" );
			break;
		}
		if ( token.type == TT_STRING ) {
			idStr key = token;
			src.ExpectTokenType( TT_STRING, 0, &token );
			patch->epairs.Set( key, token );
		}
	}

	return patch;
}

/*
============
idMapPatch::FromBlock
============
*/
idMapPatch *idMapPatch::FromBlock( const idDeclBlock &block, const char *fileName ) {
	float	size[2], subdivisions[2], v[5];
	int		numVerts = 0;

	if ( block.GetFloats( "size", size, 2 ) != 2 || size[0] < 1.0f || size[1] < 1.0f || size[0] > 1024.0f || size[1] > 1024.0f ) {
		MapFile_BlockWarning( fileName, block.GetLine(), "a patch needs a valid size" );
		return NULL;
	}

	idMapPatch *patch = new idMapPatch( (int)size[0], (int)size[1] );
	patch->SetSize( (int)size[0], (int)size[1] );

	for ( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );

		if ( !value.key.Icmp( "vertex" ) ) {
			if ( numVerts >= patch->GetNumVertices() || !MapFile_ParseFloats( value.value, v, 5 ) ) {
				MapFile_BlockWarning( fileName, value.line, "too many vertices for the size of the patch, or not five numbers" );
				delete patch;
				return NULL;
			}
			idDrawVert &vert = (*patch)[ numVerts++ ];
			vert.xyz.Set( v[0], v[1], v[2] );
			vert.st.Set( v[3], v[4] );
		} else if ( !value.key.Icmp( "id" ) ) {
			patch->id = value.value;
		} else if ( !value.key.Icmp( "material" ) ) {
			patch->SetMaterial( value.value );
		} else if ( value.key.Icmp( "size" ) != 0 && value.key.Icmp( "subdivisions" ) != 0 ) {
			patch->epairs.Set( value.key, value.value );
		}
	}
	if ( numVerts != patch->GetNumVertices() ) {
		MapFile_BlockWarning( fileName, block.GetLine(), "not enough vertices for the size of the patch" );
		delete patch;
		return NULL;
	}
	if ( block.GetFloats( "subdivisions", subdivisions, 2 ) == 2 ) {
		patch->SetHorzSubdivisions( (int)subdivisions[0] );
		patch->SetVertSubdivisions( (int)subdivisions[1] );
		patch->SetExplicitlySubdivided( true );
	}
	return patch;
}

/*
============
idMapPatch::ToBlock
============
*/
void idMapPatch::ToBlock( idDeclBlock &block ) const {
	block.AddValue( "id", id );
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		block.AddValue( epairs.GetKeyVal( i )->GetKey(), epairs.GetKeyVal( i )->GetValue() );
	}
	block.AddValue( "material", GetMaterial() );
	block.AddValue( "size", va( "%d %d", GetWidth(), GetHeight() ) );
	if ( GetExplicitlySubdivided() ) {
		block.AddValue( "subdivisions", va( "%d %d", GetHorzSubdivisions(), GetVertSubdivisions() ) );
	}
	for ( int i = 0; i < verts.Num(); i++ ) {
		idStr text;
		MapFile_AppendFloats( text, verts[i].xyz.ToFloatPtr(), 3 );
		MapFile_AppendFloats( text, verts[i].st.ToFloatPtr(), 2 );
		block.AddValue( "vertex", text );
	}
}

/*
============
idMapPatch::Translate
============
*/
void idMapPatch::Translate( const idVec3 &translation ) {
	for ( int i = 0; i < verts.Num(); i++ ) {
		verts[i].xyz += translation;
	}
}

/*
============
idMapPatch::Rotate
============
*/
void idMapPatch::Rotate( const idMat3 &rotation ) {
	for ( int i = 0; i < verts.Num(); i++ ) {
		verts[i].xyz *= rotation;
	}
}

/*
===============
idMapPatch::GetGeometryCRC
===============
*/
unsigned int idMapPatch::GetGeometryCRC( void ) const {
	const int info[4] = { GetWidth(), GetHeight(), GetHorzSubdivisions(), GetVertSubdivisions() };
	unsigned int crc;

	CRC32_InitChecksum( crc );
	CRC32_UpdateChecksum( crc, info, sizeof( info ) );
	for ( int i = 0; i < verts.Num(); i++ ) {
		CRC32_UpdateChecksum( crc, verts[i].xyz.ToFloatPtr(), sizeof( idVec3 ) );
	}
	CRC32_UpdateChecksum( crc, GetMaterial(), strlen( GetMaterial() ) );
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
=================
idMapBrush::Parse
=================
*/
idMapBrush *idMapBrush::Parse( idLexer &src, const idVec3 &origin, bool newFormat, float version ) {
	int i;
	idVec3 planepts[3];
	idToken token;
	idList<idMapBrushSide*> sides;
	idMapBrushSide	*side;
	idDict epairs;

	if ( !src.ExpectTokenString( "{" ) ) {
		return NULL;
	}

	do {
		if ( !src.ReadToken( &token ) ) {
			src.Error( "idMapBrush::Parse: unexpected EOF" );
			sides.DeleteContents( true );
			return NULL;
		}
		if ( token == "}" ) {
			break;
		}

		// here we may have to jump over brush epairs ( only used in editor )
		do {
			// if token is a brace
			if ( token == "(" ) {
				break;
			}
			// the token should be a key string for a key/value pair
			if ( token.type != TT_STRING ) {
				src.Error( "idMapBrush::Parse: unexpected %s, expected ( or epair key string", token.c_str() );
				sides.DeleteContents( true );
				return NULL;
			}

			idStr key = token;

			if ( !src.ReadTokenOnLine( &token ) || token.type != TT_STRING ) {
				src.Error( "idMapBrush::Parse: expected epair value string not found" );
				sides.DeleteContents( true );
				return NULL;
			}

			epairs.Set( key, token );

			// try to read the next key
			if ( !src.ReadToken( &token ) ) {
				src.Error( "idMapBrush::Parse: unexpected EOF" );
				sides.DeleteContents( true );
				return NULL;
			}
		} while (1);

		src.UnreadToken( &token );

		side = new idMapBrushSide();
		sides.Append(side);

		if ( newFormat ) {
			if ( !src.Parse1DMatrix( 4, side->plane.ToFloatPtr() ) ) {
				src.Error( "idMapBrush::Parse: unable to read brush side plane definition" );
				sides.DeleteContents( true );
				return NULL;
			}
		} else {
			// read the three point plane definition
			if (!src.Parse1DMatrix( 3, planepts[0].ToFloatPtr() ) ||
				!src.Parse1DMatrix( 3, planepts[1].ToFloatPtr() ) ||
				!src.Parse1DMatrix( 3, planepts[2].ToFloatPtr() ) ) {
				src.Error( "idMapBrush::Parse: unable to read brush side plane definition" );
				sides.DeleteContents( true );
				return NULL;
			}

			planepts[0] -= origin;
			planepts[1] -= origin;
			planepts[2] -= origin;

			side->plane.FromPoints( planepts[0], planepts[1], planepts[2] );
		}

		// read the texture matrix
		// this is odd, because the texmat is 2D relative to default planar texture axis
		if ( !src.Parse2DMatrix( 2, 3, side->texMat[0].ToFloatPtr() ) ) {
			src.Error( "idMapBrush::Parse: unable to read brush side texture matrix" );
			sides.DeleteContents( true );
			return NULL;
		}
		side->origin = origin;

		// read the material
		if ( !src.ReadTokenOnLine( &token ) ) {
			src.Error( "idMapBrush::Parse: unable to read brush side material" );
			sides.DeleteContents( true );
			return NULL;
		}

		// we had an implicit 'textures/' in the old format...
		if ( version < 2.0f ) {
			side->material = "textures/" + token;
		} else {
			side->material = token;
		}

		// Q2 allowed override of default flags and values, but we don't any more
		if ( src.ReadTokenOnLine( &token ) ) {
			if ( src.ReadTokenOnLine( &token ) ) {
				if ( src.ReadTokenOnLine( &token ) ) {
				}
			}
		}
	} while( 1 );

	if ( !src.ExpectTokenString( "}" ) ) {
		sides.DeleteContents( true );
		return NULL;
	}

	idMapBrush *brush = new idMapBrush();
	for ( i = 0; i < sides.Num(); i++ ) {
		brush->AddSide( sides[i] );
	}

	brush->epairs = epairs;

	return brush;
}

/*
=================
idMapBrush::ParseQ3
=================
*/
idMapBrush *idMapBrush::ParseQ3( idLexer &src, const idVec3 &origin ) {
	int i;
	idVec3 planepts[3];
	idToken token;
	idList<idMapBrushSide*> sides;
	idMapBrushSide	*side;
	idDict epairs;

	do {
		if ( src.CheckTokenString( "}" ) ) {
			break;
		}

		side = new idMapBrushSide();
		sides.Append( side );

		// read the three point plane definition
		if (!src.Parse1DMatrix( 3, planepts[0].ToFloatPtr() ) ||
			!src.Parse1DMatrix( 3, planepts[1].ToFloatPtr() ) ||
			!src.Parse1DMatrix( 3, planepts[2].ToFloatPtr() ) ) {
			src.Error( "idMapBrush::ParseQ3: unable to read brush side plane definition" );
			sides.DeleteContents( true );
			return NULL;
		}

		planepts[0] -= origin;
		planepts[1] -= origin;
		planepts[2] -= origin;

		side->plane.FromPoints( planepts[0], planepts[1], planepts[2] );

		// read the material
		if ( !src.ReadTokenOnLine( &token ) ) {
			src.Error( "idMapBrush::ParseQ3: unable to read brush side material" );
			sides.DeleteContents( true );
			return NULL;
		}

		// we have an implicit 'textures/' in the old format
		side->material = "textures/" + token;

		// skip the texture shift, rotate and scale
		src.ParseInt();
		src.ParseInt();
		src.ParseInt();
		src.ParseFloat();
		src.ParseFloat();
		side->texMat[0] = idVec3( 0.03125f, 0.0f, 0.0f );
		side->texMat[1] = idVec3( 0.0f, 0.03125f, 0.0f );
		side->origin = origin;

		// Q2 allowed override of default flags and values, but we don't any more
		if ( src.ReadTokenOnLine( &token ) ) {
			if ( src.ReadTokenOnLine( &token ) ) {
				if ( src.ReadTokenOnLine( &token ) ) {
				}
			}
		}
	} while( 1 );

	idMapBrush *brush = new idMapBrush();
	for ( i = 0; i < sides.Num(); i++ ) {
		brush->AddSide( sides[i] );
	}

	brush->epairs = epairs;

	return brush;
}

/*
============
idMapBrush::FromBlock
============
*/
idMapBrush *idMapBrush::FromBlock( const idDeclBlock &block, const idVec3 &textureOrigin, const char *fileName ) {
	float v[10];

	idMapBrush *brush = new idMapBrush();

	for ( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );

		if ( !value.key.Icmp( "side" ) ) {
			const char *material = MapFile_ParseFloats( value.value, v, 10 );
			if ( !material || !material[0] ) {
				MapFile_BlockWarning( fileName, value.line, "the side of a brush needs ten numbers and a material" );
				delete brush;
				return NULL;
			}
			idMapBrushSide *side = new idMapBrushSide();
			side->plane.SetNormal( idVec3( v[0], v[1], v[2] ) );
			side->plane[3] = v[3];
			side->texMat[0].Set( v[4], v[5], v[6] );
			side->texMat[1].Set( v[7], v[8], v[9] );
			side->material = material;
			side->origin = textureOrigin;
			brush->AddSide( side );
		} else if ( !value.key.Icmp( "id" ) ) {
			brush->id = value.value;
		} else {
			brush->epairs.Set( value.key, value.value );
		}
	}
	return brush;
}

/*
============
idMapBrush::VolumeFromBlock
============
*/
idMapBrush *idMapBrush::VolumeFromBlock( const idDeclBlock &block, const char *fileName ) {
	const char *material = block.GetString( "material" );
	idMapBrush *brush = new idMapBrush();
	float v[4];

	for ( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );

		if ( !value.key.Icmp( "side" ) ) {
			const char *end = MapFile_ParseFloats( value.value, v, 4 );
			if ( !end || end[0] ) {
				MapFile_BlockWarning( fileName, value.line, "the side of a volume has four numbers" );
				delete brush;
				return NULL;
			}
			idMapBrushSide *side = new idMapBrushSide();
			side->plane.SetNormal( idVec3( v[0], v[1], v[2] ) );
			side->plane[3] = v[3];
			brush->AddSide( side );
		} else if ( !value.key.Icmp( "id" ) ) {
			brush->id = value.value;
		} else if ( value.key.Icmp( "material" ) != 0 ) {
			brush->epairs.Set( value.key, value.value );
		}
	}
	if ( !material[0] || brush->GetNumSides() < 4 ) {
		MapFile_BlockWarning( fileName, block.GetLine(), "a volume needs a material and at least four sides" );
		delete brush;
		return NULL;
	}
	brush->SetVolume( material );
	return brush;
}

/*
============
idMapBrush::SetVolume
============
*/
void idMapBrush::SetVolume( const char *material ) {
	volume = true;
	for ( int i = 0; i < GetNumSides(); i++ ) {
		idMapBrushSide *side = GetSide( i );

		side->material = material;
		side->texMat[0].Zero();
		side->texMat[1].Zero();
		side->origin.Zero();
	}
}

/*
============
idMapBrush::ToBlock
============
*/
void idMapBrush::ToBlock( idDeclBlock &block ) const {
	block.AddValue( "id", id );
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		block.AddValue( epairs.GetKeyVal( i )->GetKey(), epairs.GetKeyVal( i )->GetValue() );
	}
	if ( volume ) {
		block.AddValue( "material", GetNumSides() ? GetSide( 0 )->GetMaterial() : "" );
		for ( int i = 0; i < GetNumSides(); i++ ) {
			idStr text;

			MapFile_AppendFloats( text, GetSide( i )->plane.ToFloatPtr(), 4 );
			block.AddValue( "side", text );
		}
		return;
	}
	for ( int i = 0; i < GetNumSides(); i++ ) {
		const idMapBrushSide *side = GetSide( i );
		idStr text;

		MapFile_AppendFloats( text, side->plane.ToFloatPtr(), 4 );
		MapFile_AppendFloats( text, side->texMat[0].ToFloatPtr(), 3 );
		MapFile_AppendFloats( text, side->texMat[1].ToFloatPtr(), 3 );
		text += " ";
		text += side->material;
		block.AddValue( "side", text );
	}
}

/*
============
idMapBrush::Translate

The textures move with the brush
============
*/
void idMapBrush::Translate( const idVec3 &translation ) {
	for ( int i = 0; i < GetNumSides(); i++ ) {
		idMapBrushSide *side = GetSide( i );

		side->plane[3] -= side->plane.Normal() * translation;
		side->origin -= translation;
	}
}

/*
============
idMapBrush::Rotate

The textures turn with the brush
============
*/
void idMapBrush::Rotate( const idMat3 &rotation ) {
	for ( int i = 0; i < GetNumSides(); i++ ) {
		idMapBrushSide *side = GetSide( i );
		idVec3 texX, texY, vectors[2];

		ComputeAxisBase( side->plane.Normal(), texX, texY );
		for ( int j = 0; j < 2; j++ ) {
			vectors[j] = ( texX * side->texMat[j][0] + texY * side->texMat[j][1] ) * rotation;
		}

		// turning it around the origin doesn't change the distance
		side->plane.SetNormal( side->plane.Normal() * rotation );
		side->origin *= rotation;

		ComputeAxisBase( side->plane.Normal(), texX, texY );
		for ( int j = 0; j < 2; j++ ) {
			side->texMat[j][0] = vectors[j] * texX;
			side->texMat[j][1] = vectors[j] * texY;
		}
	}
}

/*
===============
idMapBrush::GetGeometryCRC
===============
*/
unsigned int idMapBrush::GetGeometryCRC( void ) const {
	unsigned int crc;

	CRC32_InitChecksum( crc );
	for ( int i = 0; i < GetNumSides(); i++ ) {
		const idMapBrushSide *mapSide = GetSide( i );
		CRC32_UpdateChecksum( crc, mapSide->GetPlane().ToFloatPtr(), 4 * sizeof( float ) );
		CRC32_UpdateChecksum( crc, mapSide->GetMaterial(), strlen( mapSide->GetMaterial() ) );
	}
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
================
idMapEntity::Parse
================
*/
idMapEntity *idMapEntity::Parse( idLexer &src, bool worldSpawn, float version ) {
	idToken	token;
	idMapEntity *mapEnt;
	idMapPatch *mapPatch;
	idMapBrush *mapBrush;
	bool worldent;
	idVec3 origin;
	double v1, v2, v3;

	if ( !src.ReadToken(&token) ) {
		return NULL;
	}

	if ( token != "{" ) {
		src.Error( "idMapEntity::Parse: { not found, found %s", token.c_str() );
		return NULL;
	}

	mapEnt = new idMapEntity();

	if ( worldSpawn ) {
		mapEnt->primitives.Resize( 1024, 256 );
	}

	origin.Zero();
	worldent = false;
	do {
		if ( !src.ReadToken(&token) ) {
			src.Error( "idMapEntity::Parse: EOF without closing brace" );
			return NULL;
		}
		if ( token == "}" ) {
			break;
		}

		if ( token == "{" ) {
			// parse a brush or patch
			if ( !src.ReadToken( &token ) ) {
				src.Error( "idMapEntity::Parse: unexpected EOF" );
				return NULL;
			}

			if ( worldent ) {
				origin.Zero();
			}

			// if is it a brush: brush, brushDef, brushDef2, brushDef3
			if ( token.Icmpn( "brush", 5 ) == 0 ) {
				mapBrush = idMapBrush::Parse( src, origin, ( !token.Icmp( "brushDef2" ) || !token.Icmp( "brushDef3" ) ), version );
				if ( !mapBrush ) {
					return NULL;
				}
				mapEnt->AddPrimitive( mapBrush );
			}
			// if is it a patch: patchDef2, patchDef3
			else if ( token.Icmpn( "patch", 5 ) == 0 ) {
				mapPatch = idMapPatch::Parse( src, origin, !token.Icmp( "patchDef3" ), version );
				if ( !mapPatch ) {
					return NULL;
				}
				mapEnt->AddPrimitive( mapPatch );
			}
			// assume it's a brush in Q3 or older style
			else {
				src.UnreadToken( &token );
				mapBrush = idMapBrush::ParseQ3( src, origin );
				if ( !mapBrush ) {
					return NULL;
				}
				mapEnt->AddPrimitive( mapBrush );
			}
		} else {
			idStr key, value;

			// parse a key / value pair
			key = token;
			src.ReadTokenOnLine( &token );
			value = token;

			// strip trailing spaces that sometimes get accidentally
			// added in the editor
			value.StripTrailingWhitespace();
			key.StripTrailingWhitespace();

			mapEnt->epairs.Set( key, value );

			if ( !idStr::Icmp( key, "origin" ) ) {
				// scanf into doubles, then assign, so it is idVec size independent
				v1 = v2 = v3 = 0;
				sscanf( value, "%lf %lf %lf", &v1, &v2, &v3 );
				origin.x = v1;
				origin.y = v2;
				origin.z = v3;
			}
			else if ( !idStr::Icmp( key, "classname" ) && !idStr::Icmp( value, "worldspawn" ) ) {
				worldent = true;
			}
		}
	} while( 1 );

	return mapEnt;
}

/*
============
PrimitiveFromBlock

Returns false if the block is something else. The primitive is NULL if it isn't valid
============
*/
static bool PrimitiveFromBlock( const idDeclBlock &block, const idVec3 &textureOrigin, const char *fileName, idMapPrimitive *&primitive ) {
	if ( !idStr::Icmp( block.GetType(), "mesh" ) ) {
		primitive = idMapMesh::FromBlock( block, fileName );
	} else if ( !idStr::Icmp( block.GetType(), "volume" ) ) {
		primitive = idMapBrush::VolumeFromBlock( block, fileName );
	} else if ( !idStr::Icmp( block.GetType(), "brush" ) ) {
		primitive = idMapBrush::FromBlock( block, textureOrigin, fileName );
	} else if ( !idStr::Icmp( block.GetType(), "patch" ) ) {
		primitive = idMapPatch::FromBlock( block, fileName );
	} else {
		return false;
	}
	return true;
}

/*
============
idMapEntity::FromBlock
============
*/
idMapEntity *idMapEntity::FromBlock( const idDeclBlock &block, const char *fileName ) {
	idMapEntity *mapEnt = new idMapEntity();

	if ( block.GetName()[0] ) {
		mapEnt->epairs.Set( "name", block.GetName() );
	}
	for ( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );

		if ( !value.key.Icmp( "id" ) ) {
			mapEnt->id = value.value;
		} else {
			mapEnt->epairs.Set( value.key, value.value );
		}
	}

	const idVec3 origin = mapEnt->epairs.GetVector( "origin" );

	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );
		idMapPrimitive *primitive = NULL;

		if ( !PrimitiveFromBlock( child, origin, fileName, primitive ) ) {
			MapFile_BlockWarning( fileName, child.GetLine(), va( "an entity can't have a block '%s'", child.GetType() ) );
		}
		if ( !primitive ) {
			delete mapEnt;
			return NULL;
		}
		mapEnt->AddPrimitive( primitive );
	}
	return mapEnt;
}

/*
============
PrimitiveToBlock
============
*/
static void PrimitiveToBlock( const idMapPrimitive *primitive, idDeclBlock &parent ) {
	switch( primitive->GetType() ) {
		case idMapPrimitive::TYPE_BRUSH:
			static_cast<const idMapBrush *>( primitive )->ToBlock( parent.AddBlock( static_cast<const idMapBrush *>( primitive )->IsVolume() ? "volume" : "brush", "" ) );
			break;
		case idMapPrimitive::TYPE_MESH:
			static_cast<const idMapMesh *>( primitive )->ToBlock( parent.AddBlock( "mesh", "" ) );
			break;
		case idMapPrimitive::TYPE_PATCH:
			static_cast<const idMapPatch *>( primitive )->ToBlock( parent.AddBlock( "patch", "" ) );
			break;
	}
}

/*
============
idMapEntity::ToBlock
============
*/
void idMapEntity::ToBlock( idDeclBlock &block ) const {
	block.SetName( epairs.GetString( "name" ) );
	block.AddValue( "id", id );
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = epairs.GetKeyVal( i );
		if ( kv->GetKey().Icmp( "name" ) != 0 && kv->GetKey().Icmp( "id" ) != 0 ) {
			block.AddValue( kv->GetKey(), kv->GetValue() );
		}
	}
	for ( int i = 0; i < GetNumPrimitives(); i++ ) {
		PrimitiveToBlock( GetPrimitive( i ), block );
	}
}

/*
============
MovePositions

Turns and then moves the positions in the keys of an entity
============
*/
static void MovePositions( idDict &epairs, const idMat3 &rotation, const idVec3 &translation ) {
	idVec3 v;

	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		const idStr key = epairs.GetKeyVal( i )->GetKey();
		const idStr value = epairs.GetKeyVal( i )->GetValue();
		idStr moved;

		if ( !key.Icmp( "origin" ) || !key.Icmp( "light_origin" ) || !key.Icmpn( "floorPos_", 9 ) ) {
			if ( MapFile_ParseFloats( value, v.ToFloatPtr(), 3 ) ) {
				v = v * rotation + translation;
				MapFile_AppendFloats( moved, v.ToFloatPtr(), 3 );
				epairs.Set( key, moved );
			}
		} else if ( !key.Icmpn( "curve_", 6 ) ) {
			// the points of a curve aren't relative to the entity: "3 ( x y z x y z x y z )"
			const int numPoints = atoi( value );
			const char *text = strchr( value, '(' );

			for ( int j = 0; j < numPoints && text; j++ ) {
				text = MapFile_ParseFloats( text + ( j == 0 ), v.ToFloatPtr(), 3 );
				v = v * rotation + translation;
				MapFile_AppendFloats( moved, v.ToFloatPtr(), 3 );
			}
			if ( text ) {
				epairs.Set( key, va( "%d ( %s )", numPoints, moved.c_str() ) );
			}
		}
	}
}

/*
============
idMapEntity::Translate
============
*/
void idMapEntity::Translate( const idVec3 &translation ) {
	if ( translation == vec3_origin ) {
		return;
	}
	if ( !epairs.FindKey( "origin" ) ) {
		epairs.Set( "origin", "0 0 0" );
	}
	MovePositions( epairs, mat3_identity, translation );
}

/*
============
idMapEntity::Rotate

The brushes and patches turn with the entity while the game runs. "angle" keeps its value, because it
is the direction that a door without a "movedir" opens to. Doors turn that with "prefab_rotation".
============
*/
void idMapEntity::Rotate( const idMat3 &rotation ) {
	idMat3 oldRotation;

	if ( rotation == mat3_identity ) {
		return;
	}
	MovePositions( epairs, rotation, vec3_origin );

	epairs.Set( "rotation", MapFile_RotationToString( GetRotation( epairs ) * rotation ) );
	if ( epairs.GetMatrix( "light_rotation", "", oldRotation ) ) {
		epairs.Set( "light_rotation", MapFile_RotationToString( oldRotation * rotation ) );
	}
	epairs.GetMatrix( "prefab_rotation", "1 0 0 0 1 0 0 0 1", oldRotation );
	epairs.Set( "prefab_rotation", MapFile_RotationToString( oldRotation * rotation ) );
}

/*
===============
idMapEntity::RemovePrimitiveData
===============
*/
void idMapEntity::RemovePrimitiveData() {
	primitives.DeleteContents(true);
}

/*
===============
idMapEntity::HasGeometry
===============
*/
bool idMapEntity::HasGeometry( void ) const {
	const char *className = epairs.GetString( "classname" );
	return idStr::Icmp( className, "room" ) != 0 && idStr::Icmp( className, "doorway" ) != 0;
}

/*
===============
idMapEntity::GetGeometryCRC
===============
*/
unsigned int idMapEntity::GetGeometryCRC( void ) const {
	unsigned int crc;

	CRC32_InitChecksum( crc );
	for ( int i = 0; i < GetNumPrimitives(); i++ ) {
		const idMapPrimitive *mapPrim = GetPrimitive( i );
		unsigned int primitiveCRC = 0;

		switch( mapPrim->GetType() ) {
			case idMapPrimitive::TYPE_BRUSH:
				primitiveCRC = static_cast<const idMapBrush *>( mapPrim )->GetGeometryCRC();
				break;
			case idMapPrimitive::TYPE_PATCH:
				primitiveCRC = static_cast<const idMapPatch *>( mapPrim )->GetGeometryCRC();
				break;
			case idMapPrimitive::TYPE_MESH:
				primitiveCRC = static_cast<const idMapMesh *>( mapPrim )->GetGeometryCRC();
				break;
		}
		CRC32_UpdateChecksum( crc, &primitiveCRC, sizeof( primitiveCRC ) );
	}
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
===============
idMapFile::ReadBlock
===============
*/
bool idMapFile::ReadBlock( const char *fileName, const char *type, idDeclBlock &block ) {
	char *		buffer;
	ID_TIME_T	time;

	const int length = idLib::fileSystem->ReadFile( fileName, (void **)&buffer, &time );
	if ( length < 0 ) {
		idLib::common->Warning( "couldn't read %s", fileName );
		return false;
	}
	const bool valid = block.ParseDecl( buffer, length, fileName, 1 );
	idLib::fileSystem->FreeFile( buffer );

	if ( !valid ) {
		return false;
	}
	if ( idStr::Icmp( block.GetType(), type ) != 0 ) {
		MapFile_BlockWarning( fileName, block.GetLine(), va( "expected '%s' and found '%s'", type, block.GetType() ) );
		return false;
	}
	if ( block.GetInt( "version" ) != LEVEL_VERSION ) {
		idLib::common->Warning( "%s has version %d, but this engine reads version %d", fileName, block.GetInt( "version" ), LEVEL_VERSION );
		return false;
	}
	if ( time > fileTime ) {
		fileTime = time;
	}
	return true;
}

/*
===============
IsPrefabName

It is in front of the names of entities
===============
*/
static bool IsPrefabName( const char *name ) {
	for ( int i = 0; name[i]; i++ ) {
		if ( !idStr::CharIsAlpha( name[i] ) && !idStr::CharIsNumeric( name[i] ) && name[i] != '_' && name[i] != '-' ) {
			return false;
		}
	}
	return name[0] != '\0';
}

/*
===============
FindName
===============
*/
static int FindName( const idHashIndex &hash, const idStrList &names, const char *name ) {
	for ( int i = hash.First( hash.GenerateKey( name, false ) ); i != -1; i = hash.Next( i ) ) {
		if ( names[i].Icmp( name ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
===============
idMapFile::Clear
===============
*/
void idMapFile::Clear( void ) {
	entities.DeleteContents( true );
	models.DeleteContents( true );
	prefabs.Clear();
	removed.Clear();
	hasPrimitiveData = false;
}

/*
===============
idMapFile::GetEnd

What is loaded after this is a range that starts here
===============
*/
idMapFile::objectRange_t idMapFile::GetEnd( void ) const {
	objectRange_t end;

	end.firstEntity = entities.Num();
	end.firstModel = models.Num();
	end.firstPrimitive = entities[0]->GetNumPrimitives();
	end.firstPrefab = prefabs.Num();
	return end;
}

/*
===============
RenameValues
===============
*/
static void RenameValues( idDict &epairs, const idHashIndex &hash, const idStrList &names, const char *prefix ) {
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = epairs.GetKeyVal( i );

		// a light can have the name "light"
		if ( kv->GetKey().Icmp( "classname" ) == 0 || FindName( hash, names, kv->GetValue() ) == -1 ) {
			continue;
		}
		const idStr key = kv->GetKey();
		const idStr value = idStr( prefix ) + kv->GetValue();
		epairs.Set( key, value );
	}
}

/*
===============
idMapFile::RenameEntities

Puts the prefix in front of these names, and changes everything in the range that refers to them
===============
*/
void idMapFile::RenameEntities( const objectRange_t &range, const idStrList &names, const char *prefix ) {
	idHashIndex hash;

	for ( int i = 0; i < names.Num(); i++ ) {
		hash.Add( hash.GenerateKey( names[i], false ), i );
	}
	for ( int i = range.firstEntity; i < entities.Num(); i++ ) {
		RenameValues( entities[i]->epairs, hash, names, prefix );
	}
	for ( int i = range.firstModel; i < models.Num(); i++ ) {
		RenameValues( models[i]->epairs, hash, names, prefix );
	}
}

/*
===============
idMapFile::ParsePrefab

block is the entry of the prefab in the file of the level or of another prefab
===============
*/
bool idMapFile::ParsePrefab( const idDeclBlock &block, const char *fileName, int parent, idStrList &openFiles ) {
	idStrList		names;
	mapPrefab_t		prefab;
	idDict			placement;

	prefab.name = block.GetName();
	prefab.parent = parent;
	prefab.enabled = true;
	prefab.switchable = false;
	prefab.fixedGeometry = false;
	prefab.loadByScript = false;
	if ( !IsPrefabName( prefab.name ) ) {
		MapFile_BlockWarning( fileName, block.GetLine(), "a prefab needs a name of letters, numbers, _ and -" );
		return false;
	}
	for ( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );

		if ( !value.key.Icmp( "id" ) ) {
			prefab.id = value.value;
		} else if ( !value.key.Icmp( "source" ) ) {
			prefab.source = value.value;
		} else if ( !value.key.Icmp( "enabled" ) ) {
			prefab.enabled = ( atoi( value.value ) != 0 );
			prefab.switchable = true;
		} else if ( !value.key.Icmp( "load" ) && ( !value.value.Icmp( "always" ) || !value.value.Icmp( "script" ) ) ) {
			prefab.loadByScript = ( value.value.Icmp( "script" ) == 0 );
		} else if ( !value.key.Icmp( "origin" ) || !value.key.Icmp( "angle" ) || !value.key.Icmp( "rotation" ) ) {
			placement.Set( value.key, value.value );
		} else {
			MapFile_BlockWarning( fileName, value.line, va( "unknown key or value '%s %s'", value.key.c_str(), value.value.c_str() ) );
		}
	}
	prefab.origin.Zero();
	if ( placement.FindKey( "origin" ) && !MapFile_ParseFloats( placement.GetString( "origin" ), prefab.origin.ToFloatPtr(), 3 ) ) {
		MapFile_BlockWarning( fileName, block.GetLine(), "an origin has three numbers" );
		return false;
	}
	prefab.axis = GetRotation( placement );

	if ( ( prefab.source.Icmpn( "maps/", 5 ) != 0 && prefab.source.Icmpn( "prefabs/", 8 ) != 0 ) || prefab.source.Find( ".." ) != -1 ) {
		MapFile_BlockWarning( fileName, block.GetLine(), va( "the prefab '%s' needs a source in the folder maps/ or prefabs/", prefab.name.c_str() ) );
		return false;
	}
	if ( !prefab.source.CheckExtension( ".level" ) ) {
		prefab.source.SetFileExtension( ".prefab" );
	}
	for ( int i = 0; i < openFiles.Num(); i++ ) {
		if ( openFiles[i].Icmp( prefab.source ) == 0 ) {
			MapFile_BlockWarning( fileName, block.GetLine(), va( "%s contains itself", prefab.source.c_str() ) );
			return false;
		}
	}

	const objectRange_t	range = GetEnd();
	const int			prefabNum = prefabs.Append( prefab );
	const idStr &		name = prefab.name;

	if ( !ParseFile( prefab.source, prefabNum, openFiles ) ) {
		return false;
	}

	// the same prefab can be there several times
	for ( int i = range.firstEntity; i < entities.Num(); i++ ) {
		if ( entities[i]->epairs.GetString( "name" )[0] ) {
			names.Append( entities[i]->epairs.GetString( "name" ) );
		}
	}
	for ( int i = range.firstModel; i < models.Num(); i++ ) {
		if ( models[i]->epairs.GetString( "name" )[0] ) {
			names.Append( models[i]->epairs.GetString( "name" ) );
		}
	}
	RenameEntities( range, names, name + "/" );

	// The values that differ. They are set after renaming, because they refer to what is outside of the prefab
	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );
		idMapEntity *target = NULL;

		if ( idStr::Icmp( child.GetType(), "override" ) != 0 || !child.GetName()[0] || child.NumBlocks() ) {
			MapFile_BlockWarning( fileName, child.GetLine(), "a prefab can only have blocks like: override <name> { <key> <value> }" );
			return false;
		}
		const idStr targetName = name + "/" + child.GetName();
		for ( int j = range.firstEntity; j < entities.Num() && !target; j++ ) {
			if ( targetName.Icmp( entities[j]->epairs.GetString( "name" ) ) == 0 ) {
				target = entities[j];
			}
		}
		for ( int j = range.firstModel; j < models.Num() && !target; j++ ) {
			if ( targetName.Icmp( models[j]->epairs.GetString( "name" ) ) == 0 ) {
				target = models[j];
			}
		}
		if ( !target ) {
			MapFile_BlockWarning( fileName, child.GetLine(), va( "%s has nothing with the name '%s'", prefab.source.c_str(), child.GetName() ) );
			continue;
		}
		for ( int j = 0; j < child.NumValues(); j++ ) {
			const declValue_t &value = child.GetValue( j );

			if ( !value.key.Icmp( "name" ) || !value.key.Icmp( "id" ) ) {
				MapFile_BlockWarning( fileName, value.line, va( "a prefab can't change the %s of something in it", value.key.c_str() ) );
				continue;
			}
			target->epairs.Set( value.key, value.value );
			target->overriddenKeys.AddUnique( value.key );
		}
	}

	// the brushes and patches of the world are always there, so those that can be removed get an entity
	if ( prefab.switchable && range.firstPrimitive < entities[0]->GetNumPrimitives() ) {
		idMapEntity *geometry = new idMapEntity();
		idStr geometryName = name + "/geometry";

		while( names.FindIndex( geometryName.c_str() + name.Length() + 1 ) != -1 ) {
			geometryName += "_";
		}
		geometry->epairs.Set( "classname", "func_static" );
		geometry->epairs.Set( "name", geometryName );
		geometry->epairs.Set( "model", geometryName );
		geometry->prefab = prefabNum;
		for ( int i = range.firstPrimitive; i < entities[0]->GetNumPrimitives(); i++ ) {
			geometry->AddPrimitive( entities[0]->GetPrimitive( i ) );
		}
		entities[0]->primitives.SetNum( range.firstPrimitive, false );
		entities.Append( geometry );
	}

	prefabs[ prefabNum ].fixedGeometry = ( !prefab.switchable && range.firstPrimitive < entities[0]->GetNumPrimitives() );

	// everything in the prefab is relative to it
	for ( int i = range.firstPrimitive; i < entities[0]->GetNumPrimitives(); i++ ) {
		idMapPrimitive *primitive = entities[0]->GetPrimitive( i );
		if ( primitive->GetType() == idMapPrimitive::TYPE_BRUSH ) {
			if ( prefab.axis != mat3_identity ) {
				static_cast<idMapBrush *>( primitive )->Rotate( prefab.axis );
			}
			static_cast<idMapBrush *>( primitive )->Translate( prefab.origin );
		} else if ( primitive->GetType() == idMapPrimitive::TYPE_MESH ) {
			static_cast<idMapMesh *>( primitive )->Rotate( prefab.axis );
			static_cast<idMapMesh *>( primitive )->Translate( prefab.origin );
		} else {
			static_cast<idMapPatch *>( primitive )->Rotate( prefab.axis );
			static_cast<idMapPatch *>( primitive )->Translate( prefab.origin );
		}
	}
	for ( int i = range.firstEntity; i < entities.Num(); i++ ) {
		entities[i]->Rotate( prefab.axis );
		entities[i]->Translate( prefab.origin );
	}
	for ( int i = range.firstModel; i < models.Num(); i++ ) {
		models[i]->Rotate( prefab.axis );
		models[i]->Translate( prefab.origin );
	}
	for ( int i = prefabNum + 1; i < prefabs.Num(); i++ ) {
		prefabs[i].name = name + "/" + prefabs[i].name;
		prefabs[i].origin = prefabs[i].origin * prefab.axis + prefab.origin;
		prefabs[i].axis = prefabs[i].axis * prefab.axis;
	}
	return true;
}

/*
===============
idMapFile::ParseFile

Loads a level or a prefab. prefab is -1 for the level itself
===============
*/
bool idMapFile::ParseFile( const char *fileName, int prefab, idStrList &openFiles ) {
	idDeclBlock	block;
	idStrList	prefabNames;
	const bool	isLevel = idStr::CheckExtension( fileName, ".level" );

	if ( !ReadBlock( fileName, isLevel ? "level" : "prefab", block ) ) {
		return false;
	}
	openFiles.Append( fileName );

	for ( int i = 0; i < block.NumValues(); i++ ) {
		if ( block.GetValue( i ).key.Icmp( "version" ) != 0 ) {
			MapFile_BlockWarning( fileName, block.GetValue( i ).line, va( "unknown key '%s'", block.GetValue( i ).key.c_str() ) );
		}
	}
	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );
		idMapPrimitive *primitive = NULL;

		if ( isLevel && !idStr::Icmp( child.GetType(), "settings" ) ) {
			// those of a level inside of this one don't count
			for ( int j = 0; j < child.NumValues() && prefab == -1; j++ ) {
				entities[0]->epairs.Set( child.GetValue( j ).key, child.GetValue( j ).value );
			}
		} else if ( PrimitiveFromBlock( child, vec3_origin, fileName, primitive ) ) {
			if ( !primitive ) {
				return false;
			}
			entities[0]->AddPrimitive( primitive );
		} else if ( !idStr::Icmp( child.GetType(), "entity" ) || !idStr::Icmp( child.GetType(), "model" ) ) {
			const bool isModel = ( idStr::Icmp( child.GetType(), "model" ) == 0 );

			idMapEntity *mapEnt = idMapEntity::FromBlock( child, fileName );
			if ( !mapEnt ) {
				return false;
			}
			mapEnt->prefab = prefab;
			if ( isModel ) {
				models.Append( mapEnt );
				if ( !mapEnt->epairs.GetString( "model" )[0] || mapEnt->GetNumPrimitives() ) {
					MapFile_BlockWarning( fileName, child.GetLine(), "a placed model needs a model file, and can't have brushes or patches" );
					return false;
				}
			} else {
				entities.Append( mapEnt );
				if ( !idStr::Icmp( mapEnt->epairs.GetString( "classname" ), "worldspawn" ) ) {
					MapFile_BlockWarning( fileName, child.GetLine(), "the keys of the world belong into the settings of the level" );
					return false;
				}
			}
		} else if ( !idStr::Icmp( child.GetType(), "prefab" ) ) {
			if ( prefabNames.FindIndex( child.GetName() ) != -1 ) {
				MapFile_BlockWarning( fileName, child.GetLine(), va( "there are two prefabs with the name '%s'", child.GetName() ) );
				return false;
			}
			prefabNames.Append( child.GetName() );
			if ( !ParsePrefab( child, fileName, prefab, openFiles ) ) {
				return false;
			}
		} else {
			MapFile_BlockWarning( fileName, child.GetLine(), va( "unknown block '%s'", child.GetType() ) );
			return false;
		}
	}

	openFiles.RemoveIndex( openFiles.Num() - 1 );
	return true;
}

/*
===============
idMapFile::ApplyWorldSettings

Handles the keys of the world that change the other entities
===============
*/
void idMapFile::ApplyWorldSettings( void ) {
	idMapEntity *mapEnt;
	int i, j, k;

	if ( entities.Num() ) {

		// "removeEntities" "classname" can be set in the worldspawn to remove all entities with the given classname
		const idKeyValue *removeEntities = entities[0]->epairs.MatchPrefix( "removeEntities", NULL );
		while ( removeEntities ) {
			RemoveEntities( removeEntities->GetValue() );
			removeEntities = entities[0]->epairs.MatchPrefix( "removeEntities", removeEntities );
		}

		// "overrideMaterial" "material" can be set in the worldspawn to reset all materials
		idStr material;
		if ( entities[0]->epairs.GetString( "overrideMaterial", "", material ) ) {
			for ( i = 0; i < entities.Num(); i++ ) {
				mapEnt = entities[i];
				for ( j = 0; j < mapEnt->GetNumPrimitives(); j++ ) {
					idMapPrimitive *mapPrimitive = mapEnt->GetPrimitive( j );
					switch( mapPrimitive->GetType() ) {
						case idMapPrimitive::TYPE_BRUSH: {
							idMapBrush *mapBrush = static_cast<idMapBrush *>(mapPrimitive);
							for ( k = 0; k < mapBrush->GetNumSides(); k++ ) {
								mapBrush->GetSide( k )->SetMaterial( material );
							}
							break;
						}
						case idMapPrimitive::TYPE_PATCH: {
							static_cast<idMapPatch *>(mapPrimitive)->SetMaterial( material );
							break;
						}
						case idMapPrimitive::TYPE_MESH: {
							idMapMesh *mapMesh = static_cast<idMapMesh *>(mapPrimitive);
							for ( k = 0; k < mapMesh->GetNumMaterials(); k++ ) {
								mapMesh->SetMaterial( k, material );
							}
							break;
						}
					}
				}
			}
		}

		// force all entities to have a name key/value pair
		if ( entities[0]->epairs.GetBool( "forceEntityNames" ) ) {
			for ( i = 1; i < entities.Num(); i++ ) {
				mapEnt = entities[i];
				if ( !mapEnt->epairs.FindKey( "name" ) ) {
					mapEnt->epairs.Set( "name", va( "%s%d", mapEnt->epairs.GetString( "classname", "forcedName" ), i ) );
				}
			}
		}

		// move the primitives of any func_group entities to the worldspawn
		if ( entities[0]->epairs.GetBool( "moveFuncGroups" ) ) {
			for ( i = 1; i < entities.Num(); i++ ) {
				mapEnt = entities[i];
				if ( idStr::Icmp( mapEnt->epairs.GetString( "classname" ), "func_group" ) == 0 ) {
					entities[0]->primitives.Append( mapEnt->primitives );
					mapEnt->primitives.Clear();
				}
			}
		}
	}
}

/*
===============
idMapFile::Parse
===============
*/
bool idMapFile::Parse( const char *filename ) {
	idStrList openFiles;

	name = filename;
	name.StripFileExtension();
	fileTime = 0;
	Clear();

	idMapEntity *world = new idMapEntity();
	world->primitives.Resize( 1024, 256 );
	world->epairs.Set( "classname", "worldspawn" );
	entities.Append( world );

	if ( !ParseFile( name + ".level", -1, openFiles ) ) {
		Clear();
		return false;
	}

	SetGeometryCRC();
	ApplyWorldSettings();

	for ( int i = 0; i < entities.Num(); i++ ) {
		entities[i]->loaded = true;
		entities[i]->loadedKeys = entities[i]->epairs;
	}

	hasPrimitiveData = true;
	return true;
}

/*
===============
idMapFile::Import
===============
*/
bool idMapFile::Import( const char *osPath ) {
	// no string concatenation for epairs and allow path names for materials
	idLexer src( LEXFL_NOSTRINGCONCAT | LEXFL_NOSTRINGESCAPECHARS | LEXFL_ALLOWPATHNAMES );
	idToken token;
	idMapEntity *mapEnt;

	name = osPath;
	name.StripFileExtension();
	Clear();

	if ( !src.LoadFile( osPath, true ) ) {
		return false;
	}
	fileTime = src.GetFileTime();

	float version = OLD_MAP_VERSION;
	if ( src.CheckTokenString( "Version" ) ) {
		src.ReadTokenOnLine( &token );
		version = token.GetFloatValue();
	}
	while( 1 ) {
		mapEnt = idMapEntity::Parse( src, ( entities.Num() == 0 ), version );
		if ( !mapEnt ) {
			break;
		}
		entities.Append( mapEnt );
	}
	if ( !entities.Num() || idStr::Icmp( entities[0]->epairs.GetString( "classname" ), "worldspawn" ) != 0 ) {
		idLib::common->Warning( "%s doesn't start with the worldspawn", osPath );
		entities.DeleteContents( true );
		return false;
	}

	SetGeometryCRC();
	hasPrimitiveData = true;
	return true;
}

/*
===============
CompleteIds

Gives an id to everything that has none, or the same as something else in the file because it was copied.
They start with a letter, so they are never read as a number.
===============
*/
static void CompleteIds( idDeclBlock &block, idHashIndex &hash, idStrList &ids ) {
	static std::random_device random;

	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		idDeclBlock &child = block.GetBlock( i );

		if ( !idStr::Icmp( child.GetType(), "settings" ) || !idStr::Icmp( child.GetType(), "override" ) || !idStr::Icmp( child.GetType(), "shape" ) ) {
			continue;
		}
		idStr id = child.GetString( "id" );
		while( id.Length() == 0 || FindName( hash, ids, id ) != -1 ) {
			id = va( "%08x%08x", (unsigned int)random() | 0xa0000000, (unsigned int)random() );
		}
		hash.Add( hash.GenerateKey( id, false ), ids.Append( id ) );
		child.SetValue( "id", id );
		CompleteIds( child, hash, ids );
	}
}

/*
===============
idMapFile::WriteBlock
===============
*/
bool idMapFile::WriteBlock( const char *fileName, const idDeclBlock &block ) const {
	idStr	text;
	char *	buffer;

	block.Write( text );

	const int length = idLib::fileSystem->ReadFile( fileName, (void **)&buffer, NULL );
	if ( length >= 0 ) {
		const bool same = ( length == text.Length() && memcmp( buffer, text.c_str(), length ) == 0 );
		idLib::fileSystem->FreeFile( buffer );
		if ( same ) {
			return true;
		}
	}

	idLib::common->Printf( "writing %s...\n", fileName );

	idFile *file = idLib::fileSystem->OpenFileWrite( fileName, "fs_devpath" );
	if ( !file ) {
		idLib::common->Warning( "Couldn't open %s\n", fileName );
		return false;
	}
	const bool written = ( file->Write( text.c_str(), text.Length() ) == text.Length() );
	idLib::fileSystem->CloseFile( file );

	if ( !written ) {
		idLib::common->Warning( "Couldn't write %s\n", fileName );
	}
	return written;
}

/*
============
WriteSettings
============
*/
static void WriteSettings( const idDict &epairs, idDeclBlock &level ) {
	int num;

	for ( num = 0; num < level.NumBlocks(); num++ ) {
		if ( !idStr::Icmp( level.GetBlock( num ).GetType(), "settings" ) ) {
			break;
		}
	}
	idDeclBlock &settings = ( num < level.NumBlocks() ) ? level.GetBlock( num ) : level.AddBlock( "settings", "" );
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		if ( epairs.GetKeyVal( i )->GetKey().Icmp( "classname" ) != 0 ) {
			settings.SetValue( epairs.GetKeyVal( i )->GetKey(), epairs.GetKeyVal( i )->GetValue() );
		}
	}
	for ( int i = settings.NumValues() - 1; i >= 0; i-- ) {
		if ( !epairs.FindKey( settings.GetValue( i ).key ) ) {
			settings.RemoveValue( i );
		}
	}
}

/*
============
idMapFile::FindInFile

Returns the block of an entity, or the one of the whole file if entityName is NULL.
Returns NULL after a warning if it can't be changed.
============
*/
idDeclBlock *idMapFile::FindInFile( idList<openFile_t> &files, int prefab, const char *entityName ) {
	const idStr		fileName = ( prefab == -1 ) ? name + ".level" : prefabs[ prefab ].source;
	idDeclBlock *	block = NULL;
	int				num = 0;

	if ( prefab != -1 ) {
		for ( int i = 0; i < prefabs.Num(); i++ ) {
			num += ( prefabs[i].source.Icmp( fileName ) == 0 );
		}
		if ( num > 1 ) {
			idLib::common->Warning( "the changes to '%s' aren't written, because %s is in the level %d times", entityName, fileName.c_str(), num );
			return NULL;
		}
		if ( entityName ) {
			entityName += prefabs[ prefab ].name.Length() + 1;
		}
	}

	for ( int i = 0; i < files.Num() && !block; i++ ) {
		if ( files[i].name.Icmp( fileName ) == 0 ) {
			block = files[i].block;
		}
	}
	if ( !block ) {
		block = new idDeclBlock();
		if ( !ReadBlock( fileName, idStr::CheckExtension( fileName, ".level" ) ? "level" : "prefab", *block ) ) {
			delete block;
			return NULL;
		}
		openFile_t &file = files.Alloc();
		file.name = fileName;
		file.block = block;
	}
	if ( !entityName ) {
		return block;
	}

	for ( int i = 0; i < block->NumBlocks(); i++ ) {
		idDeclBlock &child = block->GetBlock( i );
		if ( !idStr::Icmp( child.GetType(), "entity" ) && !idStr::Icmp( child.GetName(), entityName ) ) {
			return &child;
		}
	}
	idLib::common->Warning( "the changes to '%s' aren't written, because it isn't in %s", entityName, fileName.c_str() );
	return NULL;
}

/*
============
idMapFile::WriteChanges
============
*/
bool idMapFile::WriteChanges( idList<openFile_t> &files, idMapEntity *mapEnt ) {
	const idStr	entityName = mapEnt->loadedKeys.GetString( "name" );
	idMapEntity	local;
	idStr		prefix;

	idDeclBlock *block = FindInFile( files, mapEnt->prefab, entityName );
	if ( !block ) {
		return false;
	}

	// back to what it is inside of the prefab
	local.epairs = mapEnt->epairs;
	if ( mapEnt->prefab != -1 ) {
		const mapPrefab_t &prefab = prefabs[ mapEnt->prefab ];
		local.Translate( -prefab.origin );
		local.Rotate( prefab.axis.Transpose() );
		prefix = prefab.name + "/";
	}

	for ( int i = 0; i < mapEnt->epairs.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = mapEnt->epairs.GetKeyVal( i );
		const idKeyValue *loaded = mapEnt->loadedKeys.FindKey( kv->GetKey() );

		if ( ( loaded && loaded->GetValue().Cmp( kv->GetValue() ) == 0 ) || kv->GetKey().Icmp( "prefab_rotation" ) == 0 ) {
			continue;
		}
		if ( mapEnt->overriddenKeys.FindIndex( kv->GetKey() ) != -1 ) {
			idLib::common->Warning( "the new value of '%s' in '%s' isn't written, because a prefab overrides it", kv->GetKey().c_str(), entityName.c_str() );
			continue;
		}
		const char *value = local.epairs.GetString( kv->GetKey() );
		if ( prefix.Length() && idStr::Icmpn( value, prefix, prefix.Length() ) == 0 && FindEntity( value ) ) {
			value += prefix.Length();
		}
		if ( kv->GetKey().Icmp( "name" ) == 0 ) {
			block->SetName( value );
		} else {
			block->SetValue( kv->GetKey(), value );
		}
	}
	for ( int i = 0; i < mapEnt->loadedKeys.GetNumKeyVals(); i++ ) {
		const char *key = mapEnt->loadedKeys.GetKeyVal( i )->GetKey();
		if ( !mapEnt->epairs.FindKey( key ) && block->HasKey( key ) ) {
			block->RemoveValue( block->FindValue( key ) );
		}
	}
	return true;
}

/*
============
idMapFile::Write
============
*/
bool idMapFile::Write( void ) {
	idList<openFile_t>	files;
	idDeclBlock *		block;
	bool				written = true;

	if ( !entities.Num() ) {
		return false;
	}

	for ( int i = 0; i < removed.Num(); i++ ) {
		block = FindInFile( files, removed[i].prefab, removed[i].name );
		if ( !block ) {
			continue;
		}
		idDeclBlock *file = FindInFile( files, removed[i].prefab, NULL );
		for ( int j = 0; j < file->NumBlocks(); j++ ) {
			if ( &file->GetBlock( j ) == block ) {
				file->RemoveBlock( j );
				break;
			}
		}
	}
	removed.Clear();

	for ( int i = 0; i < entities.Num(); i++ ) {
		idMapEntity *mapEnt = entities[i];

		if ( mapEnt->loaded && mapEnt->epairs.Checksum() == mapEnt->loadedKeys.Checksum() ) {
			continue;
		}
		if ( i > 0 && mapEnt->loaded ) {
			if ( !WriteChanges( files, mapEnt ) ) {
				continue;
			}
		} else {
			block = FindInFile( files, -1, NULL );
			if ( !block ) {
				written = false;
				break;
			}
			if ( i > 0 ) {
				mapEnt->ToBlock( block->AddBlock( "entity", "" ) );
			} else {
				WriteSettings( mapEnt->epairs, *block );
			}
		}
		mapEnt->loaded = true;
		mapEnt->loadedKeys = mapEnt->epairs;
	}

	for ( int i = 0; i < files.Num(); i++ ) {
		idHashIndex	hash;
		idStrList	ids;

		CompleteIds( *files[i].block, hash, ids );
		written &= WriteBlock( files[i].name, *files[i].block );
		delete files[i].block;
	}
	return written;
}

/*
============
idMapFile::WriteNew
============
*/
bool idMapFile::WriteNew( const char *levelName ) {
	idDeclBlock	level, prefab;
	idHashIndex	hash;
	idStrList	ids;

	if ( !entities.Num() ) {
		return false;
	}
	const idStr source = idStr( levelName ) + "/main";

	level.SetType( "level" );
	level.AddValue( "version", va( "%d", LEVEL_VERSION ) );
	WriteSettings( entities[0]->epairs, level );
	level.AddBlock( "prefab", "main" ).AddValue( "id", "" );
	CompleteIds( level, hash, ids );
	level.GetBlock( level.NumBlocks() - 1 ).AddValue( "source", source );

	prefab.SetType( "prefab" );
	prefab.SetName( "main" );
	prefab.AddValue( "version", va( "%d", LEVEL_VERSION ) );
	for ( int i = 0; i < entities[0]->GetNumPrimitives(); i++ ) {
		PrimitiveToBlock( entities[0]->GetPrimitive( i ), prefab );
	}
	for ( int i = 1; i < entities.Num(); i++ ) {
		entities[i]->ToBlock( prefab.AddBlock( "entity", "" ) );
	}
	CompleteIds( prefab, hash, ids );

	return WriteBlock( source + ".prefab", prefab ) && WriteBlock( idStr( levelName ) + ".level", level );
}

/*
===============
idMapFile::SetGeometryCRC
===============
*/
void idMapFile::SetGeometryCRC( void ) {
	CRC32_InitChecksum( geometryCRC );
	for ( int i = 0; i < entities.Num(); i++ ) {
		if ( !entities[i]->HasGeometry() ) {
			continue;
		}
		const unsigned int entityCRC = entities[i]->GetGeometryCRC();
		CRC32_UpdateChecksum( geometryCRC, &entityCRC, sizeof( entityCRC ) );
	}
	CRC32_FinishChecksum( geometryCRC );
}

/*
===============
idMapFile::AddEntity
===============
*/
int idMapFile::AddEntity( idMapEntity *mapEnt ) {
	int ret = entities.Append( mapEnt );
	return ret;
}

/*
===============
idMapFile::FindEntity
===============
*/
idMapEntity *idMapFile::FindEntity( const char *name ) {
	for ( int i = 0; i < entities.Num(); i++ ) {
		idMapEntity *ent = entities[i];
		if ( idStr::Icmp( ent->epairs.GetString( "name" ), name ) == 0 ) {
			return ent;
		}
	}
	return NULL;
}

/*
===============
idMapFile::RemoveEntity
===============
*/
void idMapFile::RemoveEntity( idMapEntity *mapEnt ) {
	if ( mapEnt->loaded ) {
		removedEntity_t &removedEntity = removed.Alloc();
		removedEntity.prefab = mapEnt->prefab;
		removedEntity.name = mapEnt->loadedKeys.GetString( "name" );
	}
	entities.Remove( mapEnt );
	delete mapEnt;
}

/*
===============
idMapFile::RemoveEntity
===============
*/
void idMapFile::RemoveEntities( const char *classname ) {
	for ( int i = 0; i < entities.Num(); i++ ) {
		idMapEntity *ent = entities[i];
		if ( idStr::Icmp( ent->epairs.GetString( "classname" ), classname ) == 0 ) {
			delete entities[i];
			entities.RemoveIndex( i );
			i--;
		}
	}
}

/*
===============
idMapFile::RemovePrimitiveData
===============
*/
void idMapFile::RemovePrimitiveData() {
	for ( int i = 0; i < entities.Num(); i++ ) {
		idMapEntity *ent = entities[i];
		ent->RemovePrimitiveData();
	}
	hasPrimitiveData = false;
}

/*
===============
idMapFile::NeedsReload
===============
*/
bool idMapFile::NeedsReload() {
	if ( name.Length() ) {
		ID_TIME_T time = (ID_TIME_T)-1;
		if ( idLib::fileSystem->ReadFile( name, NULL, &time ) > 0 ) {
			return ( time > fileTime );
		}
	}
	return true;
}
