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
#include "idlib/Lexer.h"
#include "idlib/MapFile.h"
#include "idlib/hashing/CRC32.h"
#include "framework/Common.h"
#include "framework/DeclManager.h"
#include "framework/File.h"
#include "renderer/Material.h"
#include "renderer/RenderWorld.h"

#include "framework/LevelBuild.h"

/*
================
UpdateString

With the end of the string, so that "ab" "c" isn't the same as "a" "bc"
================
*/
static void UpdateString( unsigned int &crc, const char *string ) {
	CRC32_UpdateChecksum( crc, string, strlen( string ) + 1 );
}

/*
================
UpdateMaterial

Materials can change without a change to the level
================
*/
static void UpdateMaterial( unsigned int &crc, const char *name ) {
	const idMaterial *material = declManager->FindMaterial( name );
	const int info[] = {
		material->GetContentFlags(),
		material->IsDrawn(),
		material->IsDiscrete(),
		material->SurfaceCastsShadow(),
		material->Coverage()
	};

	UpdateString( crc, name );
	CRC32_UpdateChecksum( crc, info, sizeof( info ) );
}

/*
================
UpdatePrimitive
================
*/
static void UpdatePrimitive( unsigned int &crc, const idMapPrimitive *primitive ) {
	if ( primitive->GetType() == idMapPrimitive::TYPE_BRUSH ) {
		const idMapBrush *brush = static_cast<const idMapBrush *>( primitive );

		for ( int i = 0; i < brush->GetNumSides(); i++ ) {
			const idMapBrushSide *side = brush->GetSide( i );
			idVec4 texVec[2];

			side->GetTextureVectors( texVec );
			CRC32_UpdateChecksum( crc, side->GetPlane().ToFloatPtr(), 4 * sizeof( float ) );
			CRC32_UpdateChecksum( crc, texVec[0].ToFloatPtr(), 4 * sizeof( float ) );
			CRC32_UpdateChecksum( crc, texVec[1].ToFloatPtr(), 4 * sizeof( float ) );
			UpdateMaterial( crc, side->GetMaterial() );
		}
	} else if ( primitive->GetType() == idMapPrimitive::TYPE_PATCH ) {
		const idMapPatch *patch = static_cast<const idMapPatch *>( primitive );
		const int info[] = {
			patch->GetWidth(),
			patch->GetHeight(),
			patch->GetExplicitlySubdivided(),
			patch->GetHorzSubdivisions(),
			patch->GetVertSubdivisions()
		};

		CRC32_UpdateChecksum( crc, info, sizeof( info ) );
		for ( int i = 0; i < patch->GetWidth() * patch->GetHeight(); i++ ) {
			CRC32_UpdateChecksum( crc, ( *patch )[i].xyz.ToFloatPtr(), sizeof( idVec3 ) );
			CRC32_UpdateChecksum( crc, ( *patch )[i].st.ToFloatPtr(), sizeof( idVec2 ) );
		}
		UpdateMaterial( crc, patch->GetMaterial() );
	} else if ( primitive->GetType() == idMapPrimitive::TYPE_MESH ) {
		const idMapMesh *mesh = static_cast<const idMapMesh *>( primitive );
		const unsigned int meshCRC = mesh->GetDrawCRC();

		CRC32_UpdateChecksum( crc, &meshCRC, sizeof( meshCRC ) );
		for ( int i = 0; i < mesh->GetNumMaterials(); i++ ) {
			UpdateMaterial( crc, mesh->GetMaterial( i ) );
		}
	}
}

/*
================
UpdateKeys
================
*/
static void UpdateKeys( unsigned int &crc, const idDict &epairs ) {
	for ( int i = 0; i < epairs.GetNumKeyVals(); i++ ) {
		UpdateString( crc, epairs.GetKeyVal( i )->GetKey() );
		UpdateString( crc, epairs.GetKeyVal( i )->GetValue() );
	}
}

/*
================
LevelBuild_GetLightChecksum
================
*/
unsigned int LevelBuild_GetLightChecksum( const idMapEntity &light ) {
	unsigned int crc;

	CRC32_InitChecksum( crc );
	UpdateKeys( crc, light.epairs );
	CRC32_FinishChecksum( crc );

	return crc;
}

/*
================
LevelBuild_GetChecksums
================
*/
void LevelBuild_GetChecksums( const idMapFile &mapFile, levelChecksums_t &checksums ) {
	CRC32_InitChecksum( checksums.geometry );
	CRC32_InitChecksum( checksums.lights );
	CRC32_InitChecksum( checksums.entities );
	checksums.options.Clear();

	for ( int i = 0; i < mapFile.GetNumEntities(); i++ ) {
		const idMapEntity *mapEnt = mapFile.GetEntity( i );
		const char *className = mapEnt->epairs.GetString( "classname" );

		if ( !mapEnt->HasGeometry() ) {
			continue;
		}
		if ( mapEnt->GetNumPrimitives() > 0 ) {
			UpdateString( checksums.geometry, i ? mapEnt->epairs.GetString( "name" ) : "" );
			for ( int j = 0; j < mapEnt->GetNumPrimitives(); j++ ) {
				UpdatePrimitive( checksums.geometry, mapEnt->GetPrimitive( j ) );
			}
		}
		if ( idStr::Icmp( className, "light" ) == 0 ) {
			UpdateKeys( checksums.lights, mapEnt->epairs );
		}
		UpdateString( checksums.entities, className );
		UpdateString( checksums.entities, mapEnt->epairs.GetString( "origin" ) );
		UpdateString( checksums.entities, mapEnt->epairs.GetString( "noFlood" ) );
	}

	CRC32_FinishChecksum( checksums.geometry );
	CRC32_FinishChecksum( checksums.lights );
	CRC32_FinishChecksum( checksums.entities );
}

/*
================
LevelBuild_WriteProcHeader
================
*/
void LevelBuild_WriteProcHeader( idFile *file, const levelChecksums_t &checksums ) {
	file->WriteFloatString( "%s\n\n", PROC_FILE_ID );
	file->WriteFloatString( "checksums { /* geometry = */ %u /* lights = */ %u /* entities = */ %u /* options = */ \"%s\" }\n\n",
		checksums.geometry, checksums.lights, checksums.entities, checksums.options.c_str() );
}

/*
================
LevelBuild_ParseProcHeader
================
*/
bool LevelBuild_ParseProcHeader( idLexer &src, levelChecksums_t &checksums ) {
	idToken token;
	unsigned int *values[3] = { &checksums.geometry, &checksums.lights, &checksums.entities };

	if ( !src.ReadToken( &token ) || token.Icmp( PROC_FILE_ID ) != 0 ) {
		common->Warning( "%s has the id '%s' instead of '%s', so it has to be compiled again", src.GetFileName(), token.c_str(), PROC_FILE_ID );
		return false;
	}
	if ( !src.ExpectTokenString( "checksums" ) || !src.ExpectTokenString( "{" ) ) {
		return false;
	}
	for ( int i = 0; i < 3; i++ ) {
		if ( !src.ExpectTokenType( TT_NUMBER, TT_INTEGER, &token ) ) {
			return false;
		}
		*values[i] = token.GetUnsignedIntValue();
	}
	if ( !src.ExpectAnyToken( &token ) ) {
		return false;
	}
	checksums.options = token;

	return src.ExpectTokenString( "}" ) != 0;
}
