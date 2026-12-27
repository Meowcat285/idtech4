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

	A level is a .level file with the settings of the level, and mostly a list of
	prefabs. The brushes, patches, placed models and entities are in the prefabs,
	which can contain other prefabs:

		maps/harbor.level
		maps/harbor/docks.prefab
		maps/harbor/warehouse.prefab
		prefabs/crane.prefab

	All prefabs are the same, no matter which folder they are in, and each of them
	can be in any level as often as needed. The files are in the format of
	idDeclBlock, see docs/Levels.md.

	Loading puts everything together. The names of what is in a prefab get the name
	that the prefab has in the level in front, like "docks/gate". The world is made
	of the brushes and patches of all prefabs, and is always the first entity.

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

							idMapPrimitive( void ) { type = TYPE_INVALID; }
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
							// turns it around the origin of the map
	void					Rotate( const idMat3 &rotation );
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
	void					Rotate( const idMat3 &rotation );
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
	int						prefab;			// index for idMapFile::GetPrefab(), -1 = it is directly in the level

public:
							idMapEntity( void ) { epairs.SetHashSize( 64 ); prefab = -1; loaded = false; }
							~idMapEntity( void ) { primitives.DeleteContents( true ); }
	static idMapEntity *	Parse( idLexer &src, bool worldSpawn = false, float version = CURRENT_MAP_VERSION );
	static idMapEntity *	FromBlock( const idDeclBlock &block, const char *fileName );
	void					ToBlock( idDeclBlock &block ) const;
							// moves the entity, but not the brushes and patches, which are relative to it
	void					Translate( const idVec3 &translation );
							// turns it around the origin of the map
	void					Rotate( const idMat3 &rotation );
	int						GetNumPrimitives( void ) const { return primitives.Num(); }
							// false for rooms and doorways, whose brushes only mark a place
	bool					HasGeometry( void ) const;
	idMapPrimitive *		GetPrimitive( int i ) const { return primitives[i]; }
	void					AddPrimitive( idMapPrimitive *p ) { primitives.Append( p ); }
	unsigned int			GetGeometryCRC( void ) const;
	void					RemovePrimitiveData();

protected:
	idList<idMapPrimitive*>	primitives;
	bool					loaded;			// it is in a file, instead of a new one
	idDict					loadedKeys;		// what was in the files, to find out what changed
	idStrList				overriddenKeys;	// those that a prefab changes
};


// a prefab in the level, or in another prefab
typedef struct mapPrefab_s {
	idStr					name;			// "docks/crane" for the prefab crane in docks
	idStr					id;
	idStr					source;			// the file, which can also be a .level
	int						parent;			// index of the prefab that this one is in, or -1
	idVec3					origin;			// in the level
	idMat3					axis;
	bool					enabled;		// if it is there when the level starts
	bool					switchable;		// its brushes and patches aren't a part of the world, so they can be removed
	bool					fixedGeometry;	// it has some that are a part of the world, or of the prefab around it
	bool					loadByScript;	// if the game decides when it is loaded, instead of loading it with the level
} mapPrefab_t;


class idMapFile {
public:
							idMapFile( void );
							~idMapFile( void ) { Clear(); }

							// filename does not require an extension
							// prints a warning and returns false if one of the files is missing or isn't valid
	bool					Parse( const char *filename );
							// reads a .map file of an older engine or of another editor
	bool					Import( const char *osPath );
							// writes the changed keys of entities and the settings to the files that they come from
							// new entities are added to the .level file
							// prints a warning for changes to a prefab that is in the level more than once
	bool					Write( void );
							// writes everything to a new level with one prefab
	bool					WriteNew( const char *levelName );
							// get the number of entities in the map
	int						GetNumEntities( void ) const { return entities.Num(); }
							// get the specified entity
	idMapEntity *			GetEntity( int i ) const { return entities[i]; }
							// models that are placed without an entity, with the keys that a func_static has
	int						GetNumModels( void ) const { return models.Num(); }
	idMapEntity *			GetModel( int i ) const { return models[i]; }
							// all prefabs, each one is somewhere after the one that it is in
	int						GetNumPrefabs( void ) const { return prefabs.Num(); }
	const mapPrefab_t &		GetPrefab( int i ) const { return prefabs[i]; }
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
	void					RemovePrimitiveData();
	bool					HasPrimitiveData() { return hasPrimitiveData; }

protected:
	ID_TIME_T					fileTime;
	unsigned int			geometryCRC;
	idList<idMapEntity *>	entities;
	idList<idMapEntity *>	models;
	idList<mapPrefab_t>		prefabs;
	idStr					name;
	bool					hasPrimitiveData;

private:
	typedef struct objectRange_s {
		int					firstEntity;
		int					firstModel;
		int					firstPrimitive;	// of the world
		int					firstPrefab;
	} objectRange_t;

	typedef struct removedEntity_s {
		int					prefab;
		idStr				name;
	} removedEntity_t;

	typedef struct openFile_s {
		idStr				name;
		idDeclBlock *		block;
	} openFile_t;

	idList<removedEntity_t>	removed;		// entities that are still in the files

	void					Clear( void );
	void					SetGeometryCRC( void );
	bool					ReadBlock( const char *fileName, const char *type, idDeclBlock &block );
	bool					WriteBlock( const char *fileName, const idDeclBlock &block ) const;
	bool					ParseFile( const char *fileName, int prefab, idStrList &openFiles );
	bool					ParsePrefab( const idDeclBlock &block, const char *fileName, int parent, idStrList &openFiles );
	idDeclBlock *			FindInFile( idList<openFile_t> &files, int prefab, const char *entityName );
	bool					WriteChanges( idList<openFile_t> &files, idMapEntity *mapEnt );
	objectRange_t			GetEnd( void ) const;
	void					ApplyWorldSettings( void );
	void					RenameEntities( const objectRange_t &range, const idStrList &names, const char *prefix );
};

ID_INLINE idMapFile::idMapFile( void ) {
	fileTime = 0;
	geometryCRC = 0;
	entities.Resize( 1024, 256 );
	hasPrimitiveData = false;
}

#endif /* !__MAPFILE_H__ */
