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


#ifndef __LEVELENGINE_LOCAL_H__
#define __LEVELENGINE_LOCAL_H__

#include "idlib/DeclBlock.h"
#include "idlib/MapFile.h"
#include "renderer/ModelManager.h"
#include "renderer/RenderWorld.h"

#include "tools/editor/LevelEngine.h"
#include "tools/editor/MeshTools.h"

/*
===============================================================================

	The engine's side of an open level.

	Each file has a list of objects, which are the blocks in it. When its text
	changes, the file is parsed again, and blocks that are still the same keep their
	object with everything that was made from it.

	A prefab can be there several times, so everything that is drawn is an item: an
	object of a file in one of the places where that file is.

===============================================================================
*/

// the corners are counter-clockwise from the front
void						AddModelSurface( idRenderModel *model, const idMaterial *material, const idList<idDrawVert> &verts, const idList<int> &corners );

typedef enum {
	LEVELOBJECT_MESH,
	LEVELOBJECT_VOLUME,
	LEVELOBJECT_ENTITY,
	LEVELOBJECT_MODEL,
	LEVELOBJECT_PREFAB
} levelObjectType_t;

typedef struct levelTriangle_s {
	int						verts[3];			// counter-clockwise from the front
	int						face;
} levelTriangle_t;

typedef struct levelMeshEdge_s {
	int						v1;
	int						v2;
} levelMeshEdge_t;

class idLevelObject {
public:
							idLevelObject( levelObjectType_t objectType );
							~idLevelObject( void );

	levelObjectType_t		type;
	idLevelObject *			parent;				// the entity that a mesh or volume belongs to, or NULL
	const idDeclBlock *		block;				// in the block of the file
	idStr					key;				// finds it again in a new version of the file
	idStr					text;
	int						revision;			// a new number whenever something changes

	idMapMesh *				mesh;				// for a volume its sides
	idRenderModel *			model;				// of the mesh, or NULL if it isn't drawn
	idRenderModel *			specialModel;		// of the faces that aren't drawn, or NULL if they aren't shown
	idMapEntity *			entity;				// keys of an entity or model
	idStr					source;				// file of a prefab
	idVec3					origin;				// where a prefab is
	idMat3					axis;
	idMat3					turn;				// how it is turned and moved at the moment, in the file
	idVec3					drag;

							// what follows from the mesh, in the space of the entity
	const idList<levelTriangle_t> &	GetTriangles( void );
	const idList<levelMeshEdge_t> &	GetEdges( void );
	const idBounds &		GetMeshBounds( void );
							// only meshes with a face that is drawn, others are shown with lines
	bool					IsVisible( void );
	bool					IsFaceVisible( int face );
							// after the mesh has changed
	void					ClearMeshInfo( void );

private:
	bool					hasInfo;
	idList<levelTriangle_t>	triangles;
	idList<levelMeshEdge_t>	edges;
	idList<bool>			visibleFaces;
	idBounds				bounds;
	bool					visible;

	void					MakeMeshInfo( void );
};

typedef enum {
	LEVELLAYER_COLLISION,
	LEVELLAYER_NAVIGATION,
	NUM_LEVELLAYERS
} levelLayerType_t;

// what is drawn on top of the level, in the world
typedef struct levelLayer_s {
	bool					isValid;			// the level hasn't changed since
	idList<idVec3>			corners;			// three for each triangle
	idList<unsigned int>	colors;				// of the triangles
	idList<idVec3>			lines;
	idList<unsigned int>	lineColors;
	idRenderModel *			model;				// NULL before it is drawn
	qhandle_t				entity;				// -1 if it isn't shown
} levelLayer_t;

typedef struct levelFile_s {
	idStr					name;
	idStr					text;
	idDeclBlock *			block;				// NULL if it can't be read
	idList<idLevelObject *>	objects;			// the ones in an entity follow it
} levelFile_t;

// one of the places where a file is
typedef struct levelInstance_s {
	int						file;
	int						parent;				// index of the instance around it, or -1
	idLevelObject *			prefab;				// what places it there, or NULL
	idStr					path;
	int						revision;			// the highest one of the prefabs around it
	idVec3					origin;
	idMat3					axis;
	bool					isOpen;				// its objects can be selected
	idLevelObject *			selectable;			// the prefab in the open file that this one is in, or NULL
	bool					hidden;				// it, or a prefab around it
	bool					locked;
	int						switchable;			// the outermost instance around it that scripts can disable, or -1
} levelInstance_t;

typedef struct levelItem_s {
	idLevelObject *			object;
	int						instance;
	idStr					key;
	int						revision;
	idVec3					fileOrigin;			// of the entity in its file, with what the prefabs around it override
	idMat3					fileAxis;
	idVec3					origin;				// turns positions in the entity into those in the world
	idMat3					axis;

	renderEntity_t			renderEntity;		// relative to the file, like the light
	qhandle_t				entityHandle;
	qhandle_t				specialHandle;
	renderLight_t			renderLight;
	qhandle_t				lightHandle;
	bool					hasLight;			// also if it's off at the start
	bool					isLight;
	idJointMat *			joints;
	idBounds				bounds;				// of an entity
	idVec3					color;
	bool					isPreview;			// of the create tool
	bool					locked;
	idStr					name;				// of an entity, with the prefabs that it's in
	idStrList				targets;			// names of the entities that its keys are for
} levelItem_t;

// a corner, an edge, a face or something whole
typedef struct levelElement_s {
	selectMode_t			kind;
	idLevelObject *			object;
	int						a;					// number of a corner or a face
	int						b;					// second corner of an edge
} levelElement_t;

typedef struct levelHit_s {
	levelElement_t			element;
	float					distance;			// from the mouse
	float					depth;
} levelHit_t;

typedef struct levelDraggedMesh_s {
	idLevelObject *			object;
	idList<int>				verts;
	idList<idVec3>			positions;			// where they were, relative to the mesh
} levelDraggedMesh_t;

// a mesh with faces or edges that are extruded
typedef struct levelExtrudedMesh_s {
	idLevelObject *			object;
	idMapMesh *				mesh;				// what it was before
	idList<int>				elements;			// in the selection
	idList<int>				parts;				// indices of the faces, or of both corners of each edge
} levelExtrudedMesh_t;

// a part of a mesh that will be selected
typedef struct levelNewElement_s {
	idStr					id;					// of the mesh
	selectMode_t			kind;
	int						a;					// These are the numbers that a corner or face has in the file
	int						b;
} levelNewElement_t;

// a point p goes to p * matrix + offset
typedef struct levelAffine_s {
	idMat3					matrix;
	idVec3					offset;
} levelAffine_t;

// How a texture is on a face. A point p is at p * axis + offset in it
typedef struct faceTexture_s {
	double					axis[2][3];
	double					offset[2];
	double					normal[3];			// of the face
	double					point[3];			// on it
} faceTexture_t;

typedef struct levelFoundProblem_s {
	levelProblemKind_t		kind;
	idStr					path;
	idStr					name;
	idStr					text;
	selectMode_t			mode;				// what is in parts
	idList<int>				parts;				// numbers that they have in the file, two for each edge
} levelFoundProblem_t;

typedef struct levelTextEdit_s {
	int						start;
	int						end;
	idStr					text;
} levelTextEdit_t;

class idEngineLevelLocal : public idEngineLevel {
public:
							idEngineLevelLocal( void );
	virtual					~idEngineLevelLocal();

	bool					Open( const char *fileName );

	virtual void			Free() { delete this; }
	virtual const char *	GetError() const { return error; }
	virtual int				NumFiles() const { return files.Num(); }
	virtual const char *	GetFileName( int file ) const { return files[ file ]->name; }
	virtual const char *	GetFileText( int file, int &length ) const;
	virtual bool			ReplaceText( const levelEdit_t *edits, int num );
	virtual void			Refresh();
	virtual int				NumOpenPrefabs() const { return openPrefabs.Num() + 1; }
	virtual const char *	GetOpenPrefab( int index ) const;
	virtual int				GetOpenFile() const { return instances[ openInstance ].file; }
	virtual int				NumCopies() const;
	virtual bool			EnterPrefab( const levelView_t &view, float x, float y );
	virtual void			LeavePrefabs( int index );
	virtual selectMode_t	GetSelectMode() const { return mode; }
	virtual void			SetSelectMode( selectMode_t newMode );
	virtual bool			Select( const levelView_t &view, float x, float y, selectChange_t change, bool next );
	virtual void			SelectRect( const levelView_t &view, float x1, float y1, float x2, float y2, selectChange_t change );
	virtual void			SelectLoop();
	virtual void			SelectAll();
	virtual void			SelectNone();
	virtual void			GetSelection( levelSelection_t &info );
	virtual bool			SetHover( const levelView_t &view, float x, float y );
	virtual bool			ClearHover();
	virtual int				FindMove( const levelView_t &view, float x, float y );
	virtual int				FindExtrude( const levelView_t &view, float x, float y );
	virtual void			BeginMove( const levelView_t &view, float x, float y, int axes );
	virtual void			DragMove( const levelView_t &view, float x, float y, float grid );
	virtual void			CancelMove();
	virtual bool			EndMove( idLevelEditVisitor &visitor );
	virtual bool			Move( const float distance[3], idLevelEditVisitor &visitor );
	virtual const char *	GetMoveText() const { return moveText; }
	virtual bool			SetCreate( const levelCreate_t *create );
	virtual bool			IsCreating() const { return creating; }
	virtual bool			NeedsBox() const { return creating && createEntityKind != ENTITY_POINT; }
	virtual bool			GetCreateBox( float mins[3], float maxs[3] ) const;
	virtual void			SetCreateBox( const float *mins, const float *maxs );
	virtual bool			FinishCreate( idLevelEditVisitor &visitor );
	virtual bool			Place( const levelCreate_t &create, const levelView_t &view, float x, float y, float grid, idLevelEditVisitor &visitor );
	virtual bool			UseMeshTool( levelMeshTool_t tool, const levelMeshToolSettings_t &settings, idLevelEditVisitor &visitor );
	virtual bool			GetTexture( levelTexture_t &texture );
	virtual bool			SetMaterial( const char *material, idLevelEditVisitor &visitor );
	virtual bool			SetTextureValue( int which, float value, idLevelEditVisitor &visitor );
	virtual bool			UseTextureTool( levelTextureTool_t tool, idLevelEditVisitor &visitor );
	virtual void			SetPainting( bool enable );
	virtual bool			IsPainting() const { return painting; }
	virtual const char *	PickMaterial( const levelView_t &view, float x, float y );
	virtual bool			Paint( const levelView_t &view, float x, float y, levelPaint_t paint, const char *material, idLevelEditVisitor &visitor );
	virtual bool			Delete( idLevelEditVisitor &visitor );
	virtual bool			Duplicate( idLevelEditVisitor &visitor );
	virtual const char *	Copy();
	virtual bool			Paste( const char *text, idLevelEditVisitor &visitor );
	virtual bool			Flip( idLevelEditVisitor &visitor );
	virtual bool			Mirror( int axis, idLevelEditVisitor &visitor );
	virtual void			SetClip( levelClip_t newClip );
	virtual levelClip_t		GetClip() const;
	virtual bool			HasClipLine() const;
	virtual void			ClearClipLine();
	virtual bool			Clip( idLevelEditVisitor &visitor );
	virtual levelTransform_t	GetTransform() const;
	virtual void			SetTransform( levelTransform_t newTransform );
	virtual bool			Rename( const char *name, idLevelEditVisitor &visitor );
	virtual bool			GetSelectedBlock( levelBlock_t &block );
	virtual bool			ChangeShape( const char *shape, idLevelEditVisitor &visitor );
	virtual bool			RebuildShapes( idLevelEditVisitor &visitor );
	virtual const char *	GetEntityName( const levelView_t &view, float x, float y );
	virtual void			GetTree( idLevelTreeVisitor &visitor );
	virtual bool			SelectPaths( const char * const *paths, int num );
	virtual bool			OpenPath( const char *path );
	virtual void			SetTreeState( const char *path, int flag, bool enable );
	virtual bool			HideSelection();
	virtual void			ShowAll();
	virtual int				FindProblems();
	virtual bool			GetProblem( int index, levelProblem_t &problem ) const;
	virtual bool			SelectProblem( int index );
	virtual bool			GetInside( levelInside_t &info );
	virtual void			SetOverriding( bool enable );
	virtual bool			IsOverriding() const { return overriding && openInstance != 0; }
	virtual bool			GetCopy( levelInside_t &info );
	virtual bool			ChangeCopy( const char *text, idLevelEditVisitor &visitor );
	virtual bool			CanOverride() const;
	virtual bool			GetOverride( int index, levelOverride_t &override );
	virtual bool			ResetOverrides( const char *name, idLevelEditVisitor &visitor );
	virtual bool			MakePrefab( const char *fileName, float grid, idLevelEditVisitor &visitor );
	virtual bool			Collapse( idLevelEditVisitor &visitor );
	virtual void			GetBounds( float mins[3], float maxs[3] );
	virtual void			GetStart( levelView_t &view );
	virtual bool			HasLights() const;
	virtual void			SetLighting( bool enable );
	virtual bool			Render( int window, const levelView_t &view, int width, int height, int time, bool showGrid, float grid, const float *rect );
	virtual const levelLine_t *		GetLines( const levelView_t &view, int &num );
	virtual const levelPoint_t *	GetPoints( const levelView_t &view, int &num );
	virtual const levelTriangleFill_t *	GetFills( const levelView_t &view, int &num );
	virtual bool			UpdateLayers( bool showCollision, const char *navigation, const char *&problem );
	virtual bool			GetViewPosition( const levelView_t &view, const float position[3], float &x, float &y ) const;

private:
	idStr					error;
	idStr					infoName;
	idList<levelFile_t *>	files;
	idList<levelInstance_t>	instances;			// the first one is the file that was opened
	idList<levelItem_t *>	items;
	idList<idLevelObject *>	openPrefabs;		// each one is in the file of the one before it
	int						openInstance;
	bool					overriding;			// Changes are for one copy, if a prefab is open. Set again whenever another one is

	selectMode_t			mode;
	idList<levelElement_t>	selection;
	idList<levelElement_t>	hover;
	idStr					insidePath;			// something in a prefab that isn't open, if nothing else is selected
	int						insideInstance;
	idLevelObject *			insideObject;		// NULL if there is none
	idStr					insideName;
	idStr					insidePrefab;
	idStr					insideText;
	idStrList				hiddenPaths;
	idStrList				lockedPaths;

	bool					moving;
	int						moveAxes;
	idVec3					moveOrigin;			// of the handles
	idVec3					moveStart;			// under the mouse
	idVec3					moveReference;		// ends up on the grid
	idVec3					moveDistance;
	idVec3					moveNormal;			// if it goes along the selected faces
	levelClip_t				clip;
	bool					hasClipLine;
	int						clipViewType;		// the view it was made in
	idVec3					clipPoints[2];		// in the world
	bool					hadClipLine;		// before the mouse was pressed
	int						oldClipViewType;
	idVec3					oldClipPoints[2];
	idVec2					clipStart;
	levelTransform_t		transform;
	bool					turning;			// or scaling
	float					turnStart;			// what was under the mouse
	levelAffine_t			turnAffine;			// in the world
	idList<levelExtrudedMesh_t>	extrudedMeshes;
	idList<levelDraggedMesh_t>	draggedMeshes;
	idBounds				moveBounds;			// the box when its sides started to move
	idBounds				resizedBounds;
	idLevelObject *			resized;			// the mesh or volume that gets another size, or NULL
	idMapMesh *				resizedMesh;		// what it was before, if it's made from a shape

	bool					movingLight;		// a handle of a light, not the selection
	float					lightStart;			// what was under the mouse
	renderLight_t			startLight;			// in the world
	renderLight_t			oldLight;			// in the file
	idDict					lightKeys;			// that are different now
	idStr					moveText;

	bool					creating;
	levelCreateKind_t		createKind;
	levelEntityKind_t		createEntityKind;	// what is in the box
	idStr					createName;
	idStr					createShape;
	idStr					createMaterial;
	bool					hasCreateBox;
	bool					hadCreateBox;		// when the mouse was pressed
	bool					createFailed;		// don't run the script again until something changes
	idBounds				createBox;
	idBounds				lastBox;			// new boxes are as deep as this one, and in flat views at the same place
	levelFile_t				createFile;			// what will be added, only for drawing it
	idStrList				newIds;				// of what is selected after the text has changed
	idList<levelNewElement_t>	newElements;	// the same for parts of meshes

	bool					painting;
	idStr					paintMaterial;		// of the last face that was picked
	faceTexture_t			paintTexture;		// of the last face that was picked or painted, in the world
	idList<idVec3>			paintVerts;			// of the same face, empty if there is none

	idList<levelFoundProblem_t>	problems;
	idList<int>				problemOrder;		// indices in the list

	levelLayer_t			layers[NUM_LEVELLAYERS];
	idStr					layerNavigation;	// the size of characters

	idStr					copiedText;
	idStr					entityName;
	idStrList				knownDefs;			// for GetEntityKeys
	idList<idStrList>		knownKeys;

	idRenderWorld *			world;
	bool					lighting;
	bool					showSpecial;		// in the 3D view
	idStrList				specialNames;		// for GetSpecialColor
	idList<unsigned int>	specialColors;
	qhandle_t				cameraLight;
	qhandle_t				anchor;				// nothing is drawn if there isn't at least one entity
	idList<idRenderModel *>	oldModels;			// can be freed after the next update
	idList<idLevelObject *>	oldObjects;			// of a file that is parsed again, without those that were found
	idHashIndex				oldKeys;
	idList<levelLine_t>		lines;
	idList<levelPoint_t>	points;
	idList<levelTriangleFill_t>	fills;

	// the files, in LevelEngine.cpp
	int						FindFile( const char *name );
	void					ClearFile( levelFile_t &file );
	bool					ParseFile( int fileNum, const char *text, int length );
	void					ParseObjects( const idDeclBlock &parentBlock, const levelFile_t &file, idLevelObject *parent, idList<idLevelObject *> &objects );
	bool					ParseObject( idLevelObject &object, const char *fileName );
	idLevelObject *			FindOldObject( const char *key, levelObjectType_t type, int index );
	void					FreeObject( idLevelObject *object );
	void					UpdateSpecialModel( idLevelObject *object );
	void					SetShowSpecial( bool enable );
	unsigned int			GetSpecialColor( const char *material );
	void					AddInstance( int fileNum, int parent, idLevelObject *prefab );
	void					PlaceInstances( void );
	void					AddDrag( int instance, const idLevelObject &object, idVec3 &origin, idMat3 &axis ) const;
	void					Update( void );

	// what is drawn, in LevelEngine.cpp
	void					UpdateItems( void );
	void					GetItemName( levelItem_t &item, const idDict &args );
	const idStrList &		GetEntityKeys( const char *classname );
	static bool				IsEntityKey( const idStrList &keys, const char *key );
	void					MakeItem( levelItem_t &item );
	void					GetOwnKeys( int instance, const idLevelObject &object, idDict &args, int outermost ) const;
	void					GetKeys( const levelItem_t &item, const idLevelObject &object, idDict &args ) const;
	void					PlaceItem( levelItem_t &item );
	void					FreeLight( levelItem_t &item );
	void					FreeItem( levelItem_t *item );
	void					UpdateModel( idLevelObject *object );
	void					StartWorld( void );

	// collision and navigation, in LevelLayers.cpp
	void					ClearLayer( levelLayer_t &layer );
	static void				AddLayerPolygon( levelLayer_t &layer, const idVec3 *points, int num, unsigned int color );
	static void				AddCollisionModel( levelLayer_t &layer, const char *name, const idVec3 &origin, const idMat3 &axis );
	void					MakeCollisionLayer( const idMapFile &mapFile );
	bool					MakeNavigationLayer( const idMapFile &mapFile, const char *type );
	void					PlaceLayer( levelLayer_t &layer, bool show );
	void					DrawLayers( const levelView_t &view );
	void					GetLayerFills( const levelView_t &view );

	// selecting and moving, in LevelSelect.cpp
	static void				ViewAxis( const levelView_t &view, idVec3 &forward, idVec3 &right, idVec3 &up );
	static void				MouseRay( const levelView_t &view, float x, float y, idVec3 &start, idVec3 &dir );
	static bool				ToView( const levelView_t &view, const idVec3 &position, idVec2 &result, float &depth );
	static bool				LineToView( const levelView_t &view, const idVec3 &start, const idVec3 &end, idVec2 &a, idVec2 &b, float &depthA, float &depthB );
	static float			LineDistance( const levelView_t &view, float x, float y, const idVec3 &start, const idVec3 &end, idVec3 &closest, float &depth );
	static float			UnitsPerPixel( const levelView_t &view, const idVec3 &position );

	bool					TraceItem( const levelItem_t &item, const idVec3 &start, const idVec3 &dir, bool special, float &distance, int &face ) const;
	bool					IsHidden( const levelView_t &view, const idVec3 &position ) const;
	static bool				IsBox( const levelItem_t &item );
	static bool				IsWire( const levelItem_t &item );
	static void				GetItemLines( const levelItem_t &item, idList<idVec3> &list );
	const levelItem_t *		FindItem( const idLevelObject *object ) const;
	idLevelObject *			SelectableObject( const levelItem_t &item ) const;
	void					Pick( const levelView_t &view, float x, float y, idList<levelHit_t> &hits, bool &inPrefab ) const;
	void					AddStacked( const levelView_t &view, idList<levelElement_t> &elements ) const;
	void					ChangeSelection( const idList<levelElement_t> &elements, selectChange_t change );
	void					CheckElements( idList<levelElement_t> &list ) const;
	void					GetAllElements( idList<levelElement_t> &elements ) const;
	void					GetElementPoints( const levelElement_t &element, idList<idVec3> &list ) const;
	idBounds				GetElementBounds( const idList<levelElement_t> &list ) const;
	void					GetActiveMeshes( idList<idLevelObject *> &list ) const;

	bool					GetHandles( const levelView_t &view, idVec3 &origin, float &size ) const;
	bool					GetMovePoint( const levelView_t &view, float x, float y, idVec3 &point ) const;
	void					StartMove( void );
	void					SetMoveDistance( const idVec3 &distance );
	idVec3					ToEntity( const idLevelObject &object, const idVec3 &distance ) const;

	// text, in LevelSelect.cpp
	void					AddValueEdit( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block, const char *key, const char *value ) const;
	void					AddIdEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block, idHashIndex &hash, idStrList &ids ) const;
	bool					VisitEdits( idList<levelTextEdit_t> &edits, int file, idLevelEditVisitor &visitor ) const;
	void					MakeMoveEdits( idList<levelTextEdit_t> &edits ) const;

	// lines over the picture, in LevelSelect.cpp
	void					DrawOverlay( const levelView_t &view, bool showGrid, float grid );
	void					DrawOnTop( const levelView_t &view, const idVec4 &color, const idVec3 &start, const idVec3 &end );
	void					DrawElement( const levelView_t &view, const levelElement_t &element, const idVec4 &color );
	void					DrawCorner( const levelView_t &view, const idVec3 &position, const idVec4 &color );
	void					DrawGrid( const levelView_t &view, float grid );
	void					DrawRect( const levelView_t &view, const float *rect );
	void					DrawBox( const levelView_t &view, const idBounds &box, const idVec4 &color );
	void					GetTargetLines( const levelView_t &view, bool selected, idList<idVec3> &list ) const;

	// turning, scaling and mirroring, in LevelTransform.cpp
	static levelAffine_t	ToLocal( const levelAffine_t &affine, const idVec3 &origin, const idMat3 &axis );
	levelAffine_t			ToObject( const levelAffine_t &affine, const idLevelObject &object ) const;
	static idMat3			TurnMatrix( int axis, float degrees );
	static int				GetViewAxes( const levelView_t &view, bool turn );
	static void				GetCircle( const idVec3 &origin, float radius, int axis, idList<idVec3> &list );
	idVec3					GetPivot( void ) const;
	int						FindTurnHandle( const levelView_t &view, float x, float y ) const;
	void					GetTurnLines( const levelView_t &view, idList<idVec3> &list, idList<unsigned int> &colors ) const;
	bool					GetTurnValue( const levelView_t &view, float x, float y, float &value ) const;
	bool					BeginTurn( const levelView_t &view, float x, float y, int axes );
	void					DragTurn( const levelView_t &view, float x, float y, float grid );
	bool					IsTurned( void ) const;
	void					SetTurn( const levelAffine_t &affine );
	void					EndTurn( void );
	static bool				IsDoor( const idDict &keys );
	void					TurnKeys( const idLevelObject &object, idDict &keys ) const;
	void					AddSideEdits( idList<levelTextEdit_t> &edits, const idDeclBlock &block, const levelAffine_t &local ) const;
	void					AddTurnEdits( idList<levelTextEdit_t> &edits, const levelFile_t &file, const idLevelObject &object ) const;

	// the clip tool, in LevelClip.cpp
	int						FindClip( const levelView_t &view, float x, float y ) const;
	idVec3					GetClipPoint( const levelView_t &view, float x, float y, float grid ) const;
	void					BeginClip( const levelView_t &view, float x, float y, int axes );
	void					DragClip( const levelView_t &view, float x, float y, float grid );
	void					CancelClip( void );
	idVec3					GetClipNormal( void ) const;
	void					GetClipLines( const levelView_t &view, idList<idVec3> &list ) const;
	bool					ClipVolume( const idStr &text, const idList<levelTextEdit_t> &oldEdits, const idLevelObject &object, const double plane[4], int side, idStr &result ) const;

	// lights, in LevelLights.cpp
	renderLight_t			GetWorldLight( const levelItem_t &item ) const;
	void					GetLightLines( const levelView_t &view, idList<idVec3> &list ) const;
	bool					GetLightHandles( const levelView_t &view, idList<int> &handles, idList<idVec3> &positions ) const;
	void					GetAimLines( const levelView_t &view, const idList<int> &handles, const idList<idVec3> &positions, idList<idVec3> &list ) const;
	int						FindLightHandle( const levelView_t &view, float x, float y ) const;
	bool					GetLightPoint( const levelView_t &view, float x, float y, float &value ) const;
	bool					BeginLightMove( const levelView_t &view, float x, float y, int handle );
	bool					AimLight( const levelView_t &view, float x, float y, float grid, idMat3 &axis ) const;
	void					DragLightMove( const levelView_t &view, float x, float y, float grid );
	void					EndLightMove( void );
	void					MakeLightEdits( idList<levelTextEdit_t> &edits ) const;

	// what changes the corners, edges and faces of meshes, in LevelMesh.cpp
	static bool				FindPart( idLevelObject &object, selectMode_t kind, int &a, int &b );
	bool					GetSelectedParts( int first, idLevelObject *&object, idList<int> &parts, idList<int> *elements = NULL ) const;
	bool					GetExtrudeNormal( idVec3 &normal ) const;
	bool					BeginExtrude( const levelView_t &view, float x, float y, int axes );
	void					SetExtrude( const idVec3 &distance );
	void					EndExtrude( void );
	void					MakeExtrudeEdits( idList<levelTextEdit_t> &edits );
	void					AddNewElement( const idMapMesh &mesh, selectMode_t kind, int a, int b = -1 );
	void					SelectNewElements( void );
	void					SelectionToNumbers( void );
	void					SelectionFromNumbers( void );
	bool					DeleteParts( idList<levelTextEdit_t> &edits );

	// finding problems, in LevelCheck.cpp
	void					AddProblem( levelProblemKind_t kind, const levelItem_t *item, selectMode_t parts, const idList<int> &list, const char *text );
	void					CheckMesh( const levelItem_t &item );
	void					CheckGaps( const idList<int> &checkedIn );

	// materials on faces, in LevelTexture.cpp
	bool					FindFace( const levelView_t &view, float x, float y, levelElement_t &element );
	faceTexture_t			WorldTexture( const levelElement_t &element ) const;
	void					SetPaintSource( const levelElement_t &element, const faceTexture_t &texture );
	static bool				HasMaterial( const char *material );
	bool					CheckMaterial( const char *material );
	void					AlignToWorld( const idLevelObject &object, idMapMesh &mesh, int faceNum ) const;

	// boxes and what the create tool makes, in LevelCreate.cpp
	static int				MoveAxes( int axes );
	static idBounds			DragSides( const idBounds &box, int axes, const idVec3 &distance, float grid );
	bool					GetResizeBox( idBounds &box, idLevelObject **object = NULL ) const;
	static void				GetSideHandles( const levelView_t &view, const idBounds &box, idList<int> &axes, idList<idVec3> &positions );
	static int				FindSideHandle( const levelView_t &view, const idBounds &box, float x, float y );
	bool					BeginBoxMove( const levelView_t &view, float x, float y, int axes );
	void					DragBoxMove( const idVec3 &point, float grid );
	void					StartResize( void );
	void					SetResize( const idBounds &box );
	void					EndResize( void );
	void					MakeResizeEdits( idList<levelTextEdit_t> &edits );
	bool					TraceSurface( const levelView_t &view, float x, float y, idVec3 &point, int &axis, float &side ) const;
	idVec3					ToFile( const idVec3 &position ) const;
	bool					BuildShape( const char *shape, const idVec3 &origin, const idMat3 &axis, const idVec3 &size, const char *material, idDeclBlock &mesh );
	bool					MakeNewBlock( const levelCreate_t &create, levelEntityKind_t kind, const idBounds &box, idDeclBlock &parent );
	bool					UpdatePreview( void );
	static void				UseLineEnds( idStr &text, const idStr &file );
	static void				AddNames( const idDeclBlock &file, idStrList &names );
	static idStr			UniqueName( const char *name, const idStrList &names );
	static bool				LineIndent( const idStr &text, int position, idStr &indent );
	static void				RemoveEditsInside( idList<levelTextEdit_t> &edits, int start, int end );
	static void				AddBlocksEdit( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &into, const idStr &blocks );
	static void				AddRemoveEdit( idList<levelTextEdit_t> &edits, const idStr &text, int start, int end );
	static void				AddWordEdit( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block, const char *name );
	void					AddNameEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &block );
	bool					RenameInFile( int fileNum, const idStr &name, const idStrList &oldNames, const idStrList &newNames, idStr &result );
	void					AddReferenceEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idDeclBlock &blocks, int fileNum, const idStrList &oldNames, const idStrList &newNames );
	void					VisitRenames( const idStrList &oldNames, const idStrList &newNames, idLevelEditVisitor &visitor );
	bool					RenewBlocks( const idStr &blocks, idStrList &results );
	bool					AddMeshEdit( idList<levelTextEdit_t> &edits, const levelFile_t &file, const idLevelObject &object, idMapMesh &mesh ) const;
	void					SelectNew( void );
	static idStr			NewId( void );

	// prefabs and the tree, in LevelPrefabs.cpp
	static idStr			PrefabFile( const idDeclBlock &block );
	static idStr			PrefabName( const char *name );
	static idStr			ApplyEdits( const idStr &text, const idList<levelTextEdit_t> &edits, int start, int end );
	static bool				IsSwitchable( const idDeclBlock &prefab );
	const idLevelObject *	FindNamed( int fileNum, const char *name );
	idStr					ObjectPath( int instance, const idLevelObject &object ) const;
	bool					FindPath( const char *path, int &instance, idLevelObject *&object ) const;
	bool					HasState( const idStrList &paths, int instance, const idLevelObject &object ) const;
	bool					IsBlocked( int instance, const idLevelObject &object ) const;
	void					UpdateStates( void );
	void					RenamePaths( const idStr &oldKey, const idStr &newKey );
	void					AddTreeItems( idLevelTreeVisitor &visitor, int instance, int parent, int &nextInstance, int &numItems );
	void					OpenInstance( int instance );
	void					StartOverriding( bool isInside );
	void					ClearInside( void );
	bool					IsInside( const levelItem_t &item ) const;
	idStr					OverrideName( int instance, const idLevelObject &object, int &outermost ) const;
	void					AddOverrideEdits( idList<levelTextEdit_t> &edits, const idLevelObject &object, const idDict &keys, const idDeclBlock *&prefab, idStr &blocks ) const;
	void					MakeOverrideEdits( idList<levelTextEdit_t> &edits ) const;
	void					AddPlaceEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idLevelObject &object, const idDeclBlock &prefab, const idMat3 &rotation, const idVec3 &translation );
	void					GetSwitchableBoxes( idList<idBounds> &boxes ) const;

	friend class idLevelEngineLocal;
};

#endif /* !__LEVELENGINE_LOCAL_H__ */
