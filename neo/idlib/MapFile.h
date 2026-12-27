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

#ifndef __MAPFILE_H__
#define __MAPFILE_H__

#include "idlib/geometry/Surface_Patch.h"
#include "idlib/math/Plane.h"
#include "idlib/Dict.h"

/*
===============================================================================

	Reads or writes levels into a standard internal format, which can then be
	moved into private formats for collision detection, map processing, or
	editor use.

	A level is a .level file with the settings and the list of sections. The
	brushes, patches and entities are in one .section file for each section, in
	a folder with the name of the level:

		maps/harbor.level
		maps/harbor/docks.section
		maps/harbor/warehouse.section

	A section can also be another level, which is placed at an offset. Both
	files are in the format of idDeclBlock, see docs/Levels.md.

	The world is made of the brushes and patches of all sections, and is always
	the first entity.

	No validation (duplicate planes, null area brushes, etc) is performed.
	There are no limits to the number of any of the elements in maps.
	The order of entities, brushes, and sides is maintained.

===============================================================================
*/

class idDeclBlock;

const int LEVEL_VERSION						= 1;
const int OLD_MAP_VERSION					= 1;		// for .map files, which can only be imported
const int CURRENT_MAP_VERSION				= 2;
const int DEFAULT_CURVE_SUBDIVISION			= 4;
const float DEFAULT_CURVE_MAX_ERROR			= 4.0f;
const float DEFAULT_CURVE_MAX_ERROR_CD		= 24.0f;
const float DEFAULT_CURVE_MAX_LENGTH		= -1.0f;
const float DEFAULT_CURVE_MAX_LENGTH_CD		= -1.0f;


class idMapPrimitive {
public:
	enum { TYPE_INVALID = -1, TYPE_BRUSH, TYPE_PATCH };

	idDict					epairs;
	idStr					id;				// stays the same for as long as the primitive exists
	int						section;		// index for idMapFile::GetSection(), -1 = a new primitive

							idMapPrimitive( void ) { type = TYPE_INVALID; section = -1; }
	virtual					~idMapPrimitive( void ) { }
	int						GetType( void ) const { return type; }

protected:
	int						type;
};


class idMapBrushSide {
	friend class idMapBrush;

public:
							idMapBrushSide( void );
							~idMapBrushSide( void ) { }
	const char *			GetMaterial( void ) const { return material; }
	void					SetMaterial( const char *p ) { material = p; }
	const idPlane &			GetPlane( void ) const { return plane; }
	void					SetPlane( const idPlane &p ) { plane = p; }
	void					SetTextureMatrix( const idVec3 mat[2] ) { texMat[0] = mat[0]; texMat[1] = mat[1]; }
	void					GetTextureMatrix( idVec3 &mat1, idVec3 &mat2 ) { mat1 = texMat[0]; mat2 = texMat[1]; }
	void					GetTextureVectors( idVec4 v[2] ) const;

protected:
	idStr					material;
	idPlane					plane;
	idVec3					texMat[2];
	idVec3					origin;
};

ID_INLINE idMapBrushSide::idMapBrushSide( void ) {
	plane.Zero();
	texMat[0].Zero();
	texMat[1].Zero();
	origin.Zero();
}


class idMapBrush : public idMapPrimitive {
public:
							idMapBrush( void ) { type = TYPE_BRUSH; sides.Resize( 8, 4 ); }
							~idMapBrush( void ) { sides.DeleteContents( true ); }
	static idMapBrush *		Parse( idLexer &src, const idVec3 &origin, bool newFormat = true, float version = CURRENT_MAP_VERSION );
	static idMapBrush *		ParseQ3( idLexer &src, const idVec3 &origin );
	static idMapBrush *		FromBlock( const idDeclBlock &block, const idVec3 &textureOrigin, const char *fileName );
	void					ToBlock( idDeclBlock &block ) const;
	void					Translate( const idVec3 &translation );
	int						GetNumSides( void ) const { return sides.Num(); }
	int						AddSide( idMapBrushSide *side ) { return sides.Append( side ); }
	idMapBrushSide *		GetSide( int i ) const { return sides[i]; }
	unsigned int			GetGeometryCRC( void ) const;

protected:
	int						numSides;
	idList<idMapBrushSide*> sides;
};


class idMapPatch : public idMapPrimitive, public idSurface_Patch {
public:
							idMapPatch( void );
							idMapPatch( int maxPatchWidth, int maxPatchHeight );
							~idMapPatch( void ) { }
	static idMapPatch *		Parse( idLexer &src, const idVec3 &origin, bool patchDef3 = true, float version = CURRENT_MAP_VERSION );
	static idMapPatch *		FromBlock( const idDeclBlock &block, const char *fileName );
	void					ToBlock( idDeclBlock &block ) const;
	void					Translate( const idVec3 &translation );
	const char *			GetMaterial( void ) const { return material; }
	void					SetMaterial( const char *p ) { material = p; }
	int						GetHorzSubdivisions( void ) const { return horzSubdivisions; }
	int						GetVertSubdivisions( void ) const { return vertSubdivisions; }
	bool					GetExplicitlySubdivided( void ) const { return explicitSubdivisions; }
	void					SetHorzSubdivisions( int n ) { horzSubdivisions = n; }
	void					SetVertSubdivisions( int n ) { vertSubdivisions = n; }
	void					SetExplicitlySubdivided( bool b ) { explicitSubdivisions = b; }
	unsigned int			GetGeometryCRC( void ) const;

protected:
	idStr					material;
	int						horzSubdivisions;
	int						vertSubdivisions;
	bool					explicitSubdivisions;
};

ID_INLINE idMapPatch::idMapPatch( void ) {
	type = TYPE_PATCH;
	horzSubdivisions = vertSubdivisions = 0;
	explicitSubdivisions = false;
	width = height = 0;
	maxWidth = maxHeight = 0;
	expanded = false;
}

ID_INLINE idMapPatch::idMapPatch( int maxPatchWidth, int maxPatchHeight ) {
	type = TYPE_PATCH;
	horzSubdivisions = vertSubdivisions = 0;
	explicitSubdivisions = false;
	width = height = 0;
	maxWidth = maxPatchWidth;
	maxHeight = maxPatchHeight;
	verts.SetNum( maxWidth * maxHeight );
	expanded = false;
}


class idMapEntity {
	friend class			idMapFile;

public:
	idDict					epairs;
	idStr					id;				// stays the same for as long as the entity exists
	int						section;		// index for idMapFile::GetSection(), -1 = a new entity

public:
							idMapEntity( void ) { epairs.SetHashSize( 64 ); section = -1; }
							~idMapEntity( void ) { primitives.DeleteContents( true ); }
	static idMapEntity *	Parse( idLexer &src, bool worldSpawn = false, float version = CURRENT_MAP_VERSION );
	static idMapEntity *	FromBlock( const idDeclBlock &block, const char *fileName );
	void					ToBlock( idDeclBlock &block ) const;
							// moves the entity, but not the brushes and patches, which are relative to it
	void					Translate( const idVec3 &translation );
	int						GetNumPrimitives( void ) const { return primitives.Num(); }
	idMapPrimitive *		GetPrimitive( int i ) const { return primitives[i]; }
	void					AddPrimitive( idMapPrimitive *p ) { primitives.Append( p ); }
	unsigned int			GetGeometryCRC( void ) const;
	void					RemovePrimitiveData();

protected:
	idList<idMapPrimitive*>	primitives;
};


typedef struct mapSection_s {
	idStr					name;			// also the name of the file
	idStr					id;
	idStr					level;			// a section is another level if this isn't empty, like "maps/harbor"
	idVec3					origin;
	bool					loadByScript;	// if the game decides when it is loaded, instead of loading it with the level
	idStrList				renamed;		// names that another section already had, with the name of this one in front
} mapSection_t;


class idMapFile {
public:
							idMapFile( void );
							~idMapFile( void ) { entities.DeleteContents( true ); }

							// filename does not require an extension
							// prints a warning and returns false if one of the files is missing or isn't valid
	bool					Parse( const char *filename );
							// reads a .map file of an older engine or of another editor
	bool					Import( const char *osPath );
							// writes the .level file and those of its own sections, but not the levels it contains
							// files that wouldn't change aren't touched
	bool					Write( const char *fileName );
							// get the number of entities in the map
	int						GetNumEntities( void ) const { return entities.Num(); }
							// get the specified entity
	idMapEntity *			GetEntity( int i ) const { return entities[i]; }
	int						GetNumSections( void ) const { return sections.Num(); }
	const mapSection_t &	GetSection( int i ) const { return sections[i]; }
							// get the name without file extension
	const char *			GetName( void ) const { return name; }
							// get the time of the newest file
	ID_TIME_T					GetFileTime( void ) const { return fileTime; }
							// get CRC for the map geometry
							// texture coordinates and entity key/value pairs are not taken into account
	unsigned int			GetGeometryCRC( void ) const { return geometryCRC; }
							// returns true if the file on disk changed
	bool					NeedsReload();

	int						AddEntity( idMapEntity *mapentity );
	idMapEntity *			FindEntity( const char *name );
	void					RemoveEntity( idMapEntity *mapEnt );
	void					RemoveEntities( const char *classname );
	void					RemoveAllEntities();
	void					RemovePrimitiveData();
	bool					HasPrimitiveData() { return hasPrimitiveData; }

protected:
	ID_TIME_T					fileTime;
	unsigned int			geometryCRC;
	idList<idMapEntity *>	entities;
	idList<mapSection_t>	sections;
	idStr					name;
	bool					hasPrimitiveData;

private:
	void					SetGeometryCRC( void );
	bool					ReadBlock( const char *fileName, const char *type, idDeclBlock &block );
	bool					WriteBlock( const char *fileName, const idDeclBlock &block ) const;
	bool					ParseLevel( const char *levelName, const idVec3 &origin, int parentSection, idStrList &openLevels );
	bool					ParseSection( const char *fileName, const idVec3 &origin, int section );
	void					ApplyWorldSettings( void );
	void					RenameEntities( int first, int last, const idStrList &names, const char *prefix );
	void					CompleteIds( void );
};

ID_INLINE idMapFile::idMapFile( void ) {
	fileTime = 0;
	geometryCRC = 0;
	entities.Resize( 1024, 256 );
	hasPrimitiveData = false;
}

#endif /* !__MAPFILE_H__ */
