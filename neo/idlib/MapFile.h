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

							// appends the shortest text that gives the same numbers again
void						MapFile_AppendFloats( idStr &text, const float *values, int num );
							// returns the text after the numbers, or NULL if there aren't enough
const char *				MapFile_ParseFloats( const char *text, float *values, int num );
void						MapFile_BlockWarning( const char *fileName, int line, const char *problem );
idStr						MapFile_RotationToString( idMat3 rotation );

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
	enum { TYPE_INVALID = -1, TYPE_BRUSH, TYPE_PATCH, TYPE_MESH };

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


// A volume, such as a trigger or a room. It is never drawn, and all sides have the same material.
// Imported maps also have brushes with textures, which idMapMesh::FromBrush converts
class idMapBrush : public idMapPrimitive {
public:
							idMapBrush( void ) { type = TYPE_BRUSH; sides.Resize( 8, 4 ); }
							~idMapBrush( void ) { sides.DeleteContents( true ); }
	static idMapBrush *		Parse( idLexer &src, const idVec3 &origin, bool newFormat = true, float version = CURRENT_MAP_VERSION );
	static idMapBrush *		ParseQ3( idLexer &src, const idVec3 &origin );
	static idMapBrush *		FromBlock( const idDeclBlock &block, const char *fileName );
	void					ToBlock( idDeclBlock &block ) const;
	void					Translate( const idVec3 &translation );
							// turns it around the origin of the map
	void					Rotate( const idMat3 &rotation );
	void					SetVolume( const char *material );
	int						GetNumSides( void ) const { return sides.Num(); }
	int						AddSide( idMapBrushSide *side ) { return sides.Append( side ); }
	idMapBrushSide *		GetSide( int i ) const { return sides[i]; }
	unsigned int			GetGeometryCRC( void ) const;

protected:
	int						numSides;
	idList<idMapBrushSide*> sides;
};


// Only in imported maps, idMapMesh::FromPatch converts it
class idMapPatch : public idMapPrimitive, public idSurface_Patch {
public:
							idMapPatch( void );
							idMapPatch( int maxPatchWidth, int maxPatchHeight );
							~idMapPatch( void ) { }
	static idMapPatch *		Parse( idLexer &src, const idVec3 &origin, bool patchDef3 = true, float version = CURRENT_MAP_VERSION );
	const char *			GetMaterial( void ) const { return material; }
	void					SetMaterial( const char *p ) { material = p; }
	int						GetHorzSubdivisions( void ) const { return horzSubdivisions; }
	int						GetVertSubdivisions( void ) const { return vertSubdivisions; }
	bool					GetExplicitlySubdivided( void ) const { return explicitSubdivisions; }
	void					SetHorzSubdivisions( int n ) { horzSubdivisions = n; }
	void					SetVertSubdivisions( int n ) { vertSubdivisions = n; }
	void					SetExplicitlySubdivided( bool b ) { explicitSubdivisions = b; }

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


typedef struct mapMeshFace_s {
	int						number;			// stays the same for as long as the face exists
	int						material;
	bool					unwrapped;		// has texture coordinates for each corner instead of axes
	idVec4					texVec[2];		// relative to the mesh
	idList<int>				verts;			// counter-clockwise from the front
	idList<idVec2>			st;				// for each corner, if it is unwrapped
	idList<dword>			colors;			// for each corner, or empty
} mapMeshFace_t;

typedef enum {
	MESH_COLLISION_AUTO,					// solid if it is closed and convex, otherwise its triangles
	MESH_COLLISION_MESH,					// its triangles
	MESH_COLLISION_HULL,					// the convex hull
	MESH_COLLISION_NONE
} mapMeshCollision_t;

const int MAX_MESH_HULL_VERTS				= 256;

// A polygon mesh. Its faces can be concave, and it doesn't have to be closed
class idMapMesh : public idMapPrimitive {
public:
							idMapMesh( void );
							~idMapMesh( void ) { }

	static idMapMesh *		FromBlock( const idDeclBlock &block, const char *fileName );
							// the polygons that a brush or patch has, with the same textures
	static idMapMesh *		FromBrush( const idMapBrush &brush );
	static idMapMesh *		FromPatch( const idMapPatch &patch );
	void					ToBlock( idDeclBlock &block ) const;

	void					Translate( const idVec3 &translation ) { origin += translation; }
							// turns it around the origin of the map
	void					Rotate( const idMat3 &rotation );

	const idVec3 &			GetOrigin( void ) const { return origin; }
	const idMat3 &			GetAxis( void ) const { return axis; }
	mapMeshCollision_t		GetCollision( void ) const { return collision; }
	void					SetCollision( mapMeshCollision_t c ) { collision = c; }

	int						GetNumMaterials( void ) const { return materials.Num(); }
	const char *			GetMaterial( int i ) const { return materials[i]; }
	void					SetMaterial( int i, const char *name ) { materials[i] = name; }
							// adds it if the mesh doesn't have it yet
	int						FindMaterial( const char *name );
							// the others keep their numbers in the file, but the indices change
	void					RemoveUnusedMaterials( void );
	int						GetNumVertices( void ) const { return verts.Num(); }
							// in the space of the entity that the mesh belongs to
	idVec3					GetVertex( int i ) const { return verts[i] * axis + origin; }
							// relative to the mesh, like in the file
	const idVec3 &			GetLocalVertex( int i ) const { return verts[i]; }
	void					SetLocalVertex( int i, const idVec3 &v );
	int						GetNumFaces( void ) const { return faces.Num(); }
	const mapMeshFace_t &	GetFace( int i ) const { return faces[i]; }
							// returns false if the face has no area
	bool					GetFacePlane( int faceNum, idPlane &plane ) const;
	bool					IsFaceConvex( int faceNum ) const;
							// appends three corners of the face for each triangle, counter-clockwise from the front
	void					TriangulateFace( int faceNum, idList<int> &corners ) const;
							// all corners of a face, with normals that follow the soft edges
	void					GetFaceVerts( int faceNum, idList<idDrawVert> &drawVerts ) const;

							// if every edge connects two faces and it is convex. Returns the planes of its sides
	bool					IsSolid( idList<idPlane> &planes ) const;
							// returns false if everything is in one plane, or if there are too many corners
	bool					GetHull( idList<idPlane> &planes ) const;
							// a brush with the same shape if the mesh is solid, otherwise NULL. The caller has to delete it
	idMapBrush *			GetSolid( void ) const;
							// prints a warning for everything that isn't valid
	void					Check( const char *fileName, int line ) const;

							// For making a mesh. The corners are relative to the origin, and those in the same place are
							// one vertex. The texture is aligned to the world. A face that isn't flat becomes triangles,
							// and one without an area is left out
	void					AddFace( const idVec3 *points, int numPoints, const char *material );
							// the edges between faces with a smaller angle than this get soft, all others hard
	void					SmoothEdges( float angle );
	void					FlipFaces( void );

							// For changing one. Corners and faces keep their numbers, and new ones get numbers that aren't in
							// use. The indices stay the same until Clean is called
	int						GetVertexNumber( int i ) const { return vertNumbers[i]; }
							// relative to the mesh, also if there is already one in the same place
	int						AddVertex( const idVec3 &v );
							// A face with the material of another one, and the texture aligned to the world. If it isn't flat it
							// becomes triangles. Returns how many faces were added, which is 0 if it has no area
	int						AddFace( const idList<int> &faceVerts, int material );
							// returns the index of a new face that is the same
	int						CopyFace( int faceNum );
							// one without corners is removed by Clean
	mapMeshFace_t &			EditFace( int faceNum );
	bool					IsEdgeSoft( int v1, int v2 ) const;
	void					SetEdgeSoft( int v1, int v2, bool soft );
							// Removes corners that a face has twice in a row or goes back from, faces with less than three
							// corners, vertices that no face uses, and soft edges that aren't there
	void					Clean( void );

	void					SetOrigin( const idVec3 &newOrigin ) { origin = newOrigin; }
	void					SetAxis( const idMat3 &newAxis ) { axis = newAxis; cornerNormals.Clear(); }
							// The text of the block that says how it was made, only for the editor. Empty if there is none
	const char *			GetShape( void ) const { return shape; }
	void					SetShape( const char *text ) { shape = text; }

	unsigned int			GetGeometryCRC( void ) const;
							// also depends on the textures, colors and soft edges
	unsigned int			GetDrawCRC( void ) const;

private:
	typedef struct softEdge_s {
		int					verts[2];
	} softEdge_t;

	idVec3					origin;
	idMat3					axis;
	mapMeshCollision_t		collision;
	idStrList				materials;
	idList<int>				materialNumbers;
	idList<idVec3>			verts;			// relative to the origin
	idList<int>				vertNumbers;
	idList<mapMeshFace_t>	faces;
	idList<softEdge_t>		softEdges;
	idStr					shape;			// how it was made, only for the editor
							// of all faces, calculated when needed
	mutable idList<idVec3>	cornerNormals;
	mutable idList<int>		firstCorners;

	int						FindVertex( const idVec3 &v );
	void					FindOrigin( void );
	void					AlignFace( mapMeshFace_t &face ) const;
	void					ClearNormals( void ) { cornerNormals.Clear(); firstCorners.Clear(); }
	idVec3					GetFaceNormal( int faceNum ) const;
	void					CalculateNormals( void ) const;
};

ID_INLINE void idMapMesh::SetLocalVertex( int i, const idVec3 &v ) {
	verts[i] = v;
	// these are calculated again when they are needed
	cornerNormals.Clear();
	firstCorners.Clear();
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
							// moves the entity, but not its meshes and volumes, which are relative to it
	void					Translate( const idVec3 &translation );
							// turns it around the origin of the map
	void					Rotate( const idMat3 &rotation );
	int						GetNumPrimitives( void ) const { return primitives.Num(); }
							// from "rotation" or "angle"
	idMat3					GetAxis( void ) const;
							// false for sound and location volumes, whose volumes only mark a place
	bool					HasGeometry( void ) const;
	idMapPrimitive *		GetPrimitive( int i ) const { return primitives[i]; }
	void					AddPrimitive( idMapPrimitive *p ) { primitives.Append( p ); }
							// both delete the old one
	void					RemovePrimitive( int i ) { delete primitives[i]; primitives.RemoveIndex( i ); }
	void					ReplacePrimitive( int i, idMapPrimitive *p ) { delete primitives[i]; primitives[i] = p; }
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
	bool					switchable;		// scripts can enable and disable it. Others are collapsed into what is around them
	bool					loadByScript;	// if the game decides when it is loaded, instead of loading it with the level
} mapPrefab_t;


// for a level that isn't completely saved
class idMapTextSource {
public:
	virtual					~idMapTextSource( void ) {}
							// returns false if the file has to be read
	virtual bool			GetText( const char *fileName, idStr &text ) = 0;
};

class idMapFile {
public:
							idMapFile( void );
							~idMapFile( void ) { Clear(); }

							// filename does not require an extension
							// prints a warning and returns false if one of the files is missing or isn't valid
	bool					Parse( const char *filename, idMapTextSource *textSource = NULL );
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
							// the one that decides if something in this prefab is there, which can be the prefab itself.
							// -1 if it's always there
	int						GetSwitchablePrefab( int prefab ) const;
							// if a placed model becomes a part of the world's geometry, when it is static
	bool					IsMerged( const idMapEntity *model ) const;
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

	idMapTextSource *		source;			// only while the files are read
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
	source = NULL;
	entities.Resize( 1024, 256 );
	hasPrimitiveData = false;
}

#endif /* !__MAPFILE_H__ */
