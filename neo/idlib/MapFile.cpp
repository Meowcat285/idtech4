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
AppendFloats

Writes the shortest text that gives the same number again
===============
*/
static void AppendFloats( idStr &text, const float *values, int num ) {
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
ParseFloats

Returns the text after the numbers, or NULL if there aren't enough
===============
*/
static const char *ParseFloats( const char *text, float *values, int num ) {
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
BlockWarning
===============
*/
static void BlockWarning( const char *fileName, int line, const char *problem ) {
	idLib::common->Warning( "file %s, line %d: %s", fileName, line, problem );
}

/*
=================
ComputeAxisBase

WARNING : special case behaviour of atan2(y,x) <-> atan(y/x) might not be the same everywhere when x == 0
rotation by (0,RotY,RotZ) assigns X to normal
=================
*/
static void ComputeAxisBase( const idVec3 &normal, idVec3 &texS, idVec3 &texT ) {
	float RotY, RotZ;
	idVec3 n;

	// do some cleaning
	n[0] = ( idMath::Fabs( normal[0] ) < 1e-6f ) ? 0.0f : normal[0];
	n[1] = ( idMath::Fabs( normal[1] ) < 1e-6f ) ? 0.0f : normal[1];
	n[2] = ( idMath::Fabs( normal[2] ) < 1e-6f ) ? 0.0f : normal[2];

	RotY = -atan2( n[2], idMath::Sqrt( n[1] * n[1] + n[0] * n[0]) );
	RotZ = atan2( n[1], n[0] );
	// rotate (0,1,0) and (0,0,1) to compute texS and texT
	texS[0] = -sin(RotZ);
	texS[1] = cos(RotZ);
	texS[2] = 0;
	// the texT vector is along -Z ( T texture coorinates axis )
	texT[0] = -sin(RotY) * cos(RotZ);
	texT[1] = -sin(RotY) * sin(RotZ);
	texT[2] = -cos(RotY);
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
		BlockWarning( fileName, block.GetLine(), "a patch needs a valid size" );
		return NULL;
	}

	idMapPatch *patch = new idMapPatch( (int)size[0], (int)size[1] );
	patch->SetSize( (int)size[0], (int)size[1] );

	for ( int i = 0; i < block.NumValues(); i++ ) {
		const declValue_t &value = block.GetValue( i );

		if ( !value.key.Icmp( "vertex" ) ) {
			if ( numVerts >= patch->GetNumVertices() || !ParseFloats( value.value, v, 5 ) ) {
				BlockWarning( fileName, value.line, "too many vertices for the size of the patch, or not five numbers" );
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
		BlockWarning( fileName, block.GetLine(), "not enough vertices for the size of the patch" );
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
		AppendFloats( text, verts[i].xyz.ToFloatPtr(), 3 );
		AppendFloats( text, verts[i].st.ToFloatPtr(), 2 );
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
			const char *material = ParseFloats( value.value, v, 10 );
			if ( !material || !material[0] ) {
				BlockWarning( fileName, value.line, "the side of a brush needs ten numbers and a material" );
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
idMapBrush::ToBlock
============
*/
void idMapBrush::ToBlock( idDeclBlock &block ) const {
	block.AddValue( "id", id );
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		block.AddValue( epairs.GetKeyVal( i )->GetKey(), epairs.GetKeyVal( i )->GetValue() );
	}
	for ( int i = 0; i < GetNumSides(); i++ ) {
		const idMapBrushSide *side = GetSide( i );
		idStr text;

		AppendFloats( text, side->plane.ToFloatPtr(), 4 );
		AppendFloats( text, side->texMat[0].ToFloatPtr(), 3 );
		AppendFloats( text, side->texMat[1].ToFloatPtr(), 3 );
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

		if ( !idStr::Icmp( child.GetType(), "brush" ) ) {
			primitive = idMapBrush::FromBlock( child, origin, fileName );
		} else if ( !idStr::Icmp( child.GetType(), "patch" ) ) {
			primitive = idMapPatch::FromBlock( child, fileName );
		} else {
			BlockWarning( fileName, child.GetLine(), va( "an entity can't have a block '%s'", child.GetType() ) );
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
			static_cast<const idMapBrush *>( primitive )->ToBlock( parent.AddBlock( "brush", "" ) );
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
idMapEntity::Translate
============
*/
void idMapEntity::Translate( const idVec3 &translation ) {
	idVec3 v;

	if ( translation == vec3_origin ) {
		return;
	}

	idStr origin;
	v = epairs.GetVector( "origin" ) + translation;
	AppendFloats( origin, v.ToFloatPtr(), 3 );
	epairs.Set( "origin", origin );

	if ( epairs.GetVector( "light_origin", "", v ) ) {
		idStr lightOrigin;
		v += translation;
		AppendFloats( lightOrigin, v.ToFloatPtr(), 3 );
		epairs.Set( "light_origin", lightOrigin );
	}

	// the points of a curve aren't relative to the entity: "3 ( x y z x y z x y z )"
	const idKeyValue *kv = epairs.MatchPrefix( "curve_" );
	if ( kv ) {
		const idStr key = kv->GetKey();
		const idStr oldCurve = kv->GetValue();
		idStr curve;
		const int numPoints = atoi( oldCurve );
		const char *text = strchr( oldCurve, '(' );

		for ( int i = 0; i < numPoints && text; i++ ) {
			text = ParseFloats( text + ( i == 0 ), v.ToFloatPtr(), 3 );
			v += translation;
			AppendFloats( curve, v.ToFloatPtr(), 3 );
		}
		if ( text ) {
			epairs.Set( key, va( "%d ( %s )", numPoints, curve.c_str() ) );
		}
	}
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
		BlockWarning( fileName, block.GetLine(), va( "expected '%s' and found '%s'", type, block.GetType() ) );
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
IsSectionName

They are the names of files and in front of the names of entities
===============
*/
static bool IsSectionName( const char *name ) {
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
idMapFile::RenameEntities

Puts the prefix in front of these names, and changes everything in the entities that refers to them
===============
*/
void idMapFile::RenameEntities( int first, int last, const idStrList &names, const char *prefix ) {
	idHashIndex hash;

	for ( int i = 0; i < names.Num(); i++ ) {
		hash.Add( hash.GenerateKey( names[i], false ), i );
	}
	for ( int i = first; i < last; i++ ) {
		idDict &epairs = entities[i]->epairs;

		for ( int j = 0; j < epairs.GetNumKeyVals(); j++ ) {
			const idKeyValue *kv = epairs.GetKeyVal( j );

			// a light can have the name "light"
			if ( kv->GetKey().Icmp( "classname" ) == 0 || FindName( hash, names, kv->GetValue() ) == -1 ) {
				continue;
			}
			const idStr key = kv->GetKey();
			const idStr value = idStr( prefix ) + kv->GetValue();
			epairs.Set( key, value );
		}
	}
}

/*
===============
idMapFile::ParseSection
===============
*/
bool idMapFile::ParseSection( const char *fileName, const idVec3 &origin, int section ) {
	idDeclBlock block;

	if ( !ReadBlock( fileName, "section", block ) ) {
		return false;
	}
	for ( int i = 0; i < block.NumValues(); i++ ) {
		if ( block.GetValue( i ).key.Icmp( "version" ) != 0 ) {
			BlockWarning( fileName, block.GetValue( i ).line, va( "unknown key '%s'", block.GetValue( i ).key.c_str() ) );
		}
	}
	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );

		if ( !idStr::Icmp( child.GetType(), "brush" ) ) {
			idMapBrush *brush = idMapBrush::FromBlock( child, vec3_origin, fileName );
			if ( !brush ) {
				return false;
			}
			brush->Translate( origin );
			brush->section = section;
			entities[0]->AddPrimitive( brush );
		} else if ( !idStr::Icmp( child.GetType(), "patch" ) ) {
			idMapPatch *patch = idMapPatch::FromBlock( child, fileName );
			if ( !patch ) {
				return false;
			}
			patch->Translate( origin );
			patch->section = section;
			entities[0]->AddPrimitive( patch );
		} else if ( !idStr::Icmp( child.GetType(), "entity" ) ) {
			idMapEntity *mapEnt = idMapEntity::FromBlock( child, fileName );
			if ( !mapEnt ) {
				return false;
			}
			if ( !idStr::Icmp( mapEnt->epairs.GetString( "classname" ), "worldspawn" ) ) {
				BlockWarning( fileName, child.GetLine(), "the keys of the world belong into the settings of the level" );
				delete mapEnt;
				return false;
			}
			mapEnt->Translate( origin );
			mapEnt->section = section;
			entities.Append( mapEnt );
		} else {
			BlockWarning( fileName, child.GetLine(), va( "unknown block '%s'", child.GetType() ) );
			return false;
		}
	}
	return true;
}

/*
===============
idMapFile::ParseLevel

parentSection is the section that this level is in, or -1 for the main level
===============
*/
bool idMapFile::ParseLevel( const char *levelName, const idVec3 &origin, int parentSection, idStrList &openLevels ) {
	idDeclBlock	block;
	idStrList	sectionNames;
	idStrList	names;				// of all entities so far
	idHashIndex	hash;
	const idStr	fileName = idStr( levelName ) + ".level";

	for ( int i = 0; i < openLevels.Num(); i++ ) {
		if ( openLevels[i].Icmp( levelName ) == 0 ) {
			idLib::common->Warning( "%s contains itself", fileName.c_str() );
			return false;
		}
	}
	openLevels.Append( levelName );

	if ( !ReadBlock( fileName, "level", block ) ) {
		return false;
	}
	for ( int i = 0; i < block.NumValues(); i++ ) {
		if ( block.GetValue( i ).key.Icmp( "version" ) != 0 ) {
			BlockWarning( fileName, block.GetValue( i ).line, va( "unknown key '%s'", block.GetValue( i ).key.c_str() ) );
		}
	}

	for ( int i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );

		if ( !idStr::Icmp( child.GetType(), "settings" ) ) {
			// only the settings of the main level count
			for ( int j = 0; j < child.NumValues() && parentSection == -1; j++ ) {
				entities[0]->epairs.Set( child.GetValue( j ).key, child.GetValue( j ).value );
			}
			continue;
		}
		if ( idStr::Icmp( child.GetType(), "section" ) != 0 ) {
			BlockWarning( fileName, child.GetLine(), va( "unknown block '%s'", child.GetType() ) );
			return false;
		}

		mapSection_t section;
		section.name = child.GetName();
		section.origin.Zero();
		section.loadByScript = false;

		if ( !IsSectionName( section.name ) ) {
			BlockWarning( fileName, child.GetLine(), "a section needs a name of letters, numbers, _ and -" );
			return false;
		}
		if ( sectionNames.FindIndex( section.name ) != -1 ) {
			BlockWarning( fileName, child.GetLine(), va( "there are two sections with the name '%s'", section.name.c_str() ) );
			return false;
		}
		sectionNames.Append( section.name );

		for ( int j = 0; j < child.NumValues(); j++ ) {
			const declValue_t &value = child.GetValue( j );

			if ( !value.key.Icmp( "id" ) ) {
				section.id = value.value;
			} else if ( !value.key.Icmp( "level" ) ) {
				section.level = value.value;
				section.level.StripFileExtension();
			} else if ( !value.key.Icmp( "origin" ) ) {
				if ( !ParseFloats( value.value, section.origin.ToFloatPtr(), 3 ) ) {
					BlockWarning( fileName, value.line, "an origin has three numbers" );
					return false;
				}
			} else if ( !value.key.Icmp( "load" ) && ( !value.value.Icmp( "always" ) || !value.value.Icmp( "script" ) ) ) {
				section.loadByScript = ( value.value.Icmp( "script" ) == 0 );
			} else {
				BlockWarning( fileName, value.line, va( "unknown key or value '%s %s'", value.key.c_str(), value.value.c_str() ) );
			}
		}

		int sectionNum = parentSection;
		if ( parentSection == -1 ) {
			sectionNum = sections.Append( section );
		}
		const int firstEntity = entities.Num();
		const idVec3 sectionOrigin = origin + section.origin;

		if ( section.level.Length() ) {
			idStrList levelNames;

			if ( !ParseLevel( section.level, sectionOrigin, sectionNum, openLevels ) ) {
				return false;
			}
			// the same level can be there several times, so its entities get the name of the section in front
			for ( int j = firstEntity; j < entities.Num(); j++ ) {
				if ( entities[j]->epairs.GetString( "name" )[0] ) {
					levelNames.Append( entities[j]->epairs.GetString( "name" ) );
				}
			}
			RenameEntities( firstEntity, entities.Num(), levelNames, section.name + "/" );
		} else {
			idStrList duplicates;

			if ( !ParseSection( idStr( levelName ) + "/" + section.name + ".section", sectionOrigin, sectionNum ) ) {
				return false;
			}
			// two people can give the same name to something in their sections
			for ( int j = firstEntity; j < entities.Num(); j++ ) {
				const char *entityName = entities[j]->epairs.GetString( "name" );
				if ( entityName[0] && FindName( hash, names, entityName ) != -1 ) {
					idLib::common->Warning( "%s: '%s' is also in another section, the one in '%s' is now '%s/%s'",
							fileName.c_str(), entityName, section.name.c_str(), section.name.c_str(), entityName );
					duplicates.AddUnique( entityName );
				}
			}
			if ( duplicates.Num() ) {
				RenameEntities( firstEntity, entities.Num(), duplicates, section.name + "/" );
				if ( parentSection == -1 ) {
					for ( int j = 0; j < duplicates.Num(); j++ ) {
						sections[ sectionNum ].renamed.Append( section.name + "/" + duplicates[j] );
					}
				}
			}
		}

		for ( int j = firstEntity; j < entities.Num(); j++ ) {
			const char *entityName = entities[j]->epairs.GetString( "name" );
			if ( entityName[0] ) {
				hash.Add( hash.GenerateKey( entityName, false ), names.Append( entityName ) );
			}
		}
	}

	openLevels.RemoveIndex( openLevels.Num() - 1 );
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
	idStrList openLevels;

	name = filename;
	name.StripFileExtension();
	hasPrimitiveData = false;
	fileTime = 0;
	entities.DeleteContents( true );
	sections.Clear();

	idMapEntity *world = new idMapEntity();
	world->primitives.Resize( 1024, 256 );
	world->epairs.Set( "classname", "worldspawn" );
	entities.Append( world );

	if ( !ParseLevel( name, vec3_origin, -1, openLevels ) ) {
		entities.DeleteContents( true );
		sections.Clear();
		return false;
	}

	SetGeometryCRC();
	ApplyWorldSettings();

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
	hasPrimitiveData = false;
	entities.DeleteContents( true );
	sections.Clear();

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
idMapFile::CompleteIds

Gives an id to everything that has none, or the same as something else because it was copied.
They start with a letter, so they are never read as a number.
===============
*/
void idMapFile::CompleteIds( void ) {
	std::random_device	random;
	idStrList			ids;
	idHashIndex			hash;
	idList<idStr *>		all;

	for ( int i = 0; i < sections.Num(); i++ ) {
		all.Append( &sections[i].id );
	}
	for ( int i = 0; i < entities.Num(); i++ ) {
		if ( entities[i]->section != -1 && sections[ entities[i]->section ].level.Length() ) {
			// the other level can be there twice
			continue;
		}
		if ( i > 0 ) {
			all.Append( &entities[i]->id );
		}
		for ( int j = 0; j < entities[i]->GetNumPrimitives(); j++ ) {
			idMapPrimitive *primitive = entities[i]->GetPrimitive( j );
			if ( primitive->section == -1 || !sections[ primitive->section ].level.Length() ) {
				all.Append( &primitive->id );
			}
		}
	}
	for ( int i = 0; i < all.Num(); i++ ) {
		while( all[i]->Length() == 0 || FindName( hash, ids, *all[i] ) != -1 ) {
			*all[i] = va( "%08x%08x", (unsigned int)random() | 0xa0000000, (unsigned int)random() );
		}
		hash.Add( hash.GenerateKey( *all[i], false ), ids.Append( *all[i] ) );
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
idMapFile::Write
============
*/
bool idMapFile::Write( const char *fileName ) {
	idStr	levelName = fileName;
	int		i, j, defaultSection;

	levelName.StripFileExtension();
	if ( !entities.Num() ) {
		return false;
	}

	// what the game or an importer added goes to the first section that isn't another level
	for ( defaultSection = 0; defaultSection < sections.Num(); defaultSection++ ) {
		if ( !sections[ defaultSection ].level.Length() ) {
			break;
		}
	}
	if ( defaultSection == sections.Num() ) {
		mapSection_t section;
		section.name = "main";
		section.origin.Zero();
		section.loadByScript = false;
		sections.Append( section );
	}

	for ( i = 0; i < entities.Num(); i++ ) {
		if ( i > 0 && entities[i]->section == -1 ) {
			entities[i]->section = defaultSection;
		}
		for ( j = 0; j < entities[i]->GetNumPrimitives(); j++ ) {
			idMapPrimitive *primitive = entities[i]->GetPrimitive( j );
			if ( primitive->section == -1 ) {
				primitive->section = ( i > 0 ) ? entities[i]->section : defaultSection;
			}
		}
	}
	CompleteIds();

	idDeclBlock level;
	level.SetType( "level" );
	level.AddValue( "version", va( "%d", LEVEL_VERSION ) );

	const idDict &settings = entities[0]->epairs;
	idDeclBlock &settingsBlock = level.AddBlock( "settings", "" );
	for ( i = 0; i < settings.GetNumKeyVals(); i++ ) {
		if ( settings.GetKeyVal( i )->GetKey().Icmp( "classname" ) != 0 ) {
			settingsBlock.AddValue( settings.GetKeyVal( i )->GetKey(), settings.GetKeyVal( i )->GetValue() );
		}
	}

	for ( i = 0; i < sections.Num(); i++ ) {
		const mapSection_t &section = sections[i];

		idDeclBlock &block = level.AddBlock( "section", section.name );
		block.AddValue( "id", section.id );
		if ( section.level.Length() ) {
			block.AddValue( "level", section.level );
		}
		if ( section.origin != vec3_origin ) {
			idStr origin;
			AppendFloats( origin, section.origin.ToFloatPtr(), 3 );
			block.AddValue( "origin", origin );
		}
		if ( section.loadByScript ) {
			block.AddValue( "load", "script" );
		}
		if ( section.level.Length() ) {
			continue;
		}

		idDeclBlock file;
		file.SetType( "section" );
		file.SetName( section.name );
		file.AddValue( "version", va( "%d", LEVEL_VERSION ) );

		for ( j = 0; j < entities[0]->GetNumPrimitives(); j++ ) {
			idMapPrimitive *primitive = entities[0]->GetPrimitive( j );

			if ( primitive->section != i ) {
				continue;
			}
			if ( primitive->GetType() == idMapPrimitive::TYPE_BRUSH ) {
				static_cast<idMapBrush *>( primitive )->Translate( -section.origin );
				PrimitiveToBlock( primitive, file );
				static_cast<idMapBrush *>( primitive )->Translate( section.origin );
			} else if ( primitive->GetType() == idMapPrimitive::TYPE_PATCH ) {
				static_cast<idMapPatch *>( primitive )->Translate( -section.origin );
				PrimitiveToBlock( primitive, file );
				static_cast<idMapPatch *>( primitive )->Translate( section.origin );
			}
		}
		for ( j = 1; j < entities.Num(); j++ ) {
			if ( entities[j]->section != i ) {
				continue;
			}
			const idDict epairs = entities[j]->epairs;

			for ( int k = 0; k < section.renamed.Num(); k++ ) {
				for ( int n = 0; n < epairs.GetNumKeyVals(); n++ ) {
					if ( epairs.GetKeyVal( n )->GetValue().Icmp( section.renamed[k] ) == 0 ) {
						entities[j]->epairs.Set( epairs.GetKeyVal( n )->GetKey(), section.renamed[k].c_str() + section.name.Length() + 1 );
					}
				}
			}
			entities[j]->Translate( -section.origin );
			entities[j]->ToBlock( file.AddBlock( "entity", "" ) );
			entities[j]->epairs = epairs;
		}
		if ( !WriteBlock( levelName + "/" + section.name + ".section", file ) ) {
			return false;
		}
	}
	return WriteBlock( levelName + ".level", level );
}

/*
===============
idMapFile::SetGeometryCRC
===============
*/
void idMapFile::SetGeometryCRC( void ) {
	CRC32_InitChecksum( geometryCRC );
	for ( int i = 0; i < entities.Num(); i++ ) {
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
idMapFile::RemoveAllEntities
===============
*/
void idMapFile::RemoveAllEntities() {
	entities.DeleteContents( true );
	hasPrimitiveData = false;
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
