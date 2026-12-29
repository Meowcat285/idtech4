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


#ifndef __LEVELENGINE_H__
#define __LEVELENGINE_H__

#include "tools/editor/ViewportEngine.h"

/*
===============================================================================

	Boundary between the engine and the Qt side of the map editor.

	Neither side includes the other's headers, see EditorEngine.h. So only plain
	types are allowed in here.

	A level is the text of its files. The engine reads them, draws what is in them,
	and finds out what is under the mouse. An action doesn't change anything itself,
	but tells which parts of the text have to be replaced. The Qt side keeps these for
	undo, and hands them back to ReplaceText.

	Only what is directly in one of the files can be selected. At first that's the
	file that was opened, and EnterPrefab goes to the one of a prefab in it.

===============================================================================
*/

typedef enum {
	SELECT_CORNERS,
	SELECT_EDGES,
	SELECT_FACES,
	SELECT_MESHES,				// and volumes
	SELECT_OBJECTS,				// entities, models, prefabs, and the meshes and volumes that are in none of them
	NUM_SELECTMODES
} selectMode_t;

typedef enum {
	CHANGE_SELECT,				// only what is under the mouse stays selected
	CHANGE_ADD,
	CHANGE_REMOVE
} selectChange_t;

typedef enum {
	LEVELVIEW_3D,
	LEVELVIEW_TOP,				// X goes to the right and Y up
	LEVELVIEW_FRONT,			// X goes to the right and Z up
	LEVELVIEW_SIDE,				// Y goes to the right and Z up
	NUM_LEVELVIEWS
} levelViewType_t;

typedef struct levelView_s {
	levelViewType_t			type;
	float					origin[3];			// the camera, or the middle of a flat view
	float					pitch;				// of the camera in degrees, positive looks down
	float					yaw;
	float					fov;				// horizontal, in degrees
	float					scale;				// size of a unit in a flat view
	float					width;				// mouse positions have the same units
	float					height;
	int						mode;				// of the 3D view, one of idLevelEngine::GetViewMode
	bool					showSpecial;		// Shows faces that aren't drawn in the game with the image their material has for editors,
												// like clips and triggers. They can be clicked then
	bool					showCollision;		// see idEngineLevel::UpdateLayers
	bool					showNavigation;
} levelView_t;

// what a flat view shows, in the coordinates of the view
typedef struct levelLine_s {
	float					x1, y1, x2, y2;
	unsigned int			color;				// 0xRRGGBB
	bool					thick;
} levelLine_t;

typedef struct levelPoint_s {
	float					x, y;
	unsigned int			color;
} levelPoint_t;

// a part of a face with a special material
typedef struct levelTriangleFill_s {
	float					x[3];
	float					y[3];
	unsigned int			color;				// 0xRRGGBB
} levelTriangleFill_t;

// Replaces a part of a file. Several ones are in the order of the text, and all positions are those before the change
typedef struct levelEdit_s {
	int						file;
	int						start;				// in bytes
	int						oldLength;
	const char *			newText;
	int						newLength;
} levelEdit_t;

class idLevelEditVisitor {
public:
	virtual					~idLevelEditVisitor() {}

	virtual void			Edit( const levelEdit_t &edit ) = 0;
};

typedef struct levelSelection_s {
	int						num;
	const char *			name;				// what it is, if it's only one
	float					mins[3];
	float					maxs[3];
} levelSelection_t;

// axes that something moves along
enum {
	MOVE_X					= 1,
	MOVE_Y					= 2,
	MOVE_Z					= 4,
	// the sides of a box, the ones for Y and Z follow
	RESIZE_MIN_X			= 8,
	RESIZE_MAX_X			= 64,
	RESIZE_SIDES			= 504,
	// drags a new box with the create tool
	MOVE_CREATE				= 512,
	// one of the handles of a light, which one is in the higher bits
	MOVE_LIGHT				= 1024,
	// new faces are made between the selection and where it was
	MOVE_EXTRUDE			= 1 << 24,
	// along the direction that the selected faces look in
	MOVE_NORMAL				= 1 << 25,
	// around the axis
	MOVE_ROTATE				= 1 << 26,
	MOVE_SCALE				= 1 << 27,
	// the line of the clip tool
	MOVE_CLIP				= 1 << 28
};

// what stays when the clip tool is used. The sides are those of the line, from where it starts
typedef enum {
	CLIP_NONE,					// the tool isn't used
	CLIP_BOTH,
	CLIP_LEFT,
	CLIP_RIGHT,
	NUM_CLIPS
} levelClip_t;

// what the handles of the selection do
typedef enum {
	TRANSFORM_MOVE,
	TRANSFORM_ROTATE,
	TRANSFORM_SCALE,
	NUM_TRANSFORMS
} levelTransform_t;

// for the corners, edges and faces of meshes
typedef enum {
	MESHTOOL_BEVEL,
	MESHTOOL_BRIDGE,
	MESHTOOL_FILL,
	MESHTOOL_CONNECT,
	MESHTOOL_MERGE,
	MESHTOOL_DISSOLVE,
	MESHTOOL_SMOOTH,
	NUM_MESHTOOLS
} levelMeshTool_t;

typedef struct levelMeshToolSettings_s {
	float					bevelWidth;
	int						bevelSteps;
	float					smoothAngle;		// Edges between faces with at most this angle get soft. In degrees
} levelMeshToolSettings_t;

// how a material lies on a face
enum {
	TEXTURE_WIDTH,								// how much of the face it covers before it repeats
	TEXTURE_HEIGHT,
	TEXTURE_ROTATION,							// in degrees, counter-clockwise from the front
	TEXTURE_OFFSET_X,							// how far it is moved to its right and its bottom
	TEXTURE_OFFSET_Y,
	NUM_TEXTUREVALUES
};

typedef struct levelTexture_s {
	const char *			material;
	float					values[NUM_TEXTUREVALUES];
} levelTexture_t;

typedef enum {
	TEXTURETOOL_WORLD,							// like new faces, so that it goes on in the ones next to them
	TEXTURETOOL_FACE,							// straight on the face, from its upper left corner
	TEXTURETOOL_FIT,							// once onto each face
	TEXTURETOOL_CONTINUE,						// from the first selected face over the edges to the others
	NUM_TEXTURETOOLS
} levelTextureTool_t;

typedef enum {
	PAINT_FACE,
	PAINT_MESH,
	PAINT_CONTINUE								// also continues the texture of the last face that was painted or picked
} levelPaint_t;

typedef enum {
	CREATE_MESH,
	CREATE_VOLUME,
	CREATE_ENTITY,
	CREATE_MODEL,
	CREATE_PREFAB
} levelCreateKind_t;

// Something new. Meshes, volumes and entities that have one of them fill a box, the others only have a place
typedef struct levelCreate_s {
	levelCreateKind_t		kind;
	const char *			name;				// the entityDef, or the file of a model or prefab
	const char *			shape;				// the block of a shape for what fills a box, like: shape BoxShape { }
	const char *			material;			// for a mesh or a volume
} levelCreate_t;

typedef enum {
	ENTITY_POINT,
	ENTITY_MESH,
	ENTITY_VOLUME
} levelEntityKind_t;

typedef struct levelEntityDef_s {
	const char *			name;
	const char *			description;
	levelEntityKind_t		kind;
} levelEntityDef_t;

typedef struct levelShape_s {
	const char *			name;
	const char *			description;
} levelShape_t;

// what the 3D view can show
typedef struct levelViewMode_s {
	const char *			name;				// for settings and the console
	const char *			label;
	const char *			group;				// a heading for this one and those after it that have the same, or empty
	const char *			description;
} levelViewMode_t;

// the text of something that is selected
typedef struct levelBlock_s {
	const char *			type;				// mesh, volume, entity, model or prefab
	int						file;
	int						start;				// in bytes
	int						length;
} levelBlock_t;

enum {
	LEVELTREE_OPEN			= 1,				// a prefab that was entered
	LEVELTREE_ACTIVE		= 2,				// the last one of them, where new things go
	LEVELTREE_SELECTED		= 4,
	LEVELTREE_HIDDEN		= 8,
	LEVELTREE_LOCKED		= 16,				// can't be selected
	LEVELTREE_SWITCHABLE	= 32,				// a prefab that scripts can enable and disable
	LEVELTREE_DISABLED		= 64,				// it isn't there at the start
	LEVELTREE_MERGED		= 128,				// a model that is drawn with the meshes of the level
	LEVELTREE_CHANGED		= 256,				// something in a prefab with other values in this copy
	LEVELTREE_MISSING		= 512				// a prefab whose file can't be read, or that changes something it doesn't have
};

typedef struct levelTreeItem_s {
	const char *			path;				// stays the same while the level changes
	int						parent;				// number of the item that it's in, or -1. The first item has the number 0
	const char *			type;				// mesh, volume, entity, model or prefab
	const char *			name;				// empty if it has none
	const char *			info;				// class of an entity, source of a prefab, file of a model, or shape or material
	int						flags;
} levelTreeItem_t;

class idLevelTreeVisitor {
public:
	virtual					~idLevelTreeVisitor() {}

	virtual void			Item( const levelTreeItem_t &item ) = 0;
};

// the worst ones first
typedef enum {
	PROBLEM_START,				// nowhere for the player
	PROBLEM_NO_AREA,			// a face with nothing in it
	PROBLEM_TURNED,				// faces beside each other that look to opposite sides
	PROBLEM_SHARED,				// more than two faces at an edge
	PROBLEM_TWISTED,			// a face that isn't flat
	PROBLEM_MATERIAL,			// one that isn't there
	PROBLEM_GAP,				// two meshes that nearly meet
	PROBLEM_TOUCH,				// a corner in the middle of an edge
	PROBLEM_OPEN				// an open edge, which is often on purpose
} levelProblemKind_t;

typedef struct levelProblem_s {
	levelProblemKind_t		kind;
	const char *			path;				// like in the tree. Empty if it's about the whole level
	const char *			name;				// of the mesh, with the prefabs it's in
	const char *			text;
} levelProblem_t;

// something in a placed prefab, as it is in this copy
typedef struct levelInside_s {
	const char *			type;
	const char *			name;				// what the prefab in the open file calls it, like post/bulb
	const char *			prefab;				// name of that prefab
	const char *			text;				// What this copy changes, as the text of a block. Another block in it has the values
												// from the prefab. Empty if it can't be different in one copy
	bool					changed;
} levelInside_t;

typedef struct levelOverride_s {
	const char *			name;
	bool					missing;			// the prefab has nothing with this name
} levelOverride_t;

class idEngineLevel {
public:
							// the texts and visitors are only valid during the call
	virtual void			Free() = 0;

	virtual const char *	GetError() const = 0;

							// All files that are needed, the first one is the level or prefab that was opened. Those that
							// aren't in use anymore stay in the list, and one that can't be read has no text
	virtual int				NumFiles() const = 0;
	virtual const char *	GetFileName( int file ) const = 0;
	virtual const char *	GetFileText( int file, int &length ) const = 0;
							// returns false and changes nothing if the new text can't be read
	virtual bool			ReplaceText( const levelEdit_t *edits, int num ) = 0;

							// makes everything that is drawn again, because decls or models have changed
	virtual void			Refresh() = 0;

							// The prefabs that were entered, the first one is the file that was opened. What is in the last
							// one can be selected
	virtual int				NumOpenPrefabs() const = 0;
	virtual const char *	GetOpenPrefab( int index ) const = 0;
							// the file of the last one, see GetFileName
	virtual int				GetOpenFile() const = 0;
							// how often the file of the last one is in the level
	virtual int				NumCopies() const = 0;
							// goes into the prefab under the mouse. Returns false if there is none
	virtual bool			EnterPrefab( const levelView_t &view, float x, float y ) = 0;
							// goes back to one that is open
	virtual void			LeavePrefabs( int index ) = 0;

	virtual selectMode_t	GetSelectMode() const = 0;
							// what is selected changes to the corners of a face, the mesh of a corner and so on
	virtual void			SetSelectMode( selectMode_t mode ) = 0;
							// Returns false if there is something under the mouse that can't be selected, because it's in a
							// prefab. With next, it's what is behind the thing that is selected
	virtual bool			Select( const levelView_t &view, float x, float y, selectChange_t change, bool next ) = 0;
	virtual void			SelectRect( const levelView_t &view, float x1, float y1, float x2, float y2, selectChange_t change ) = 0;
							// adds the edges that continue those that are selected
	virtual void			SelectLoop() = 0;
	virtual void			SelectAll() = 0;
	virtual void			SelectNone() = 0;
	virtual void			GetSelection( levelSelection_t &selection ) = 0;
							// shows what a click would select. Returns true if that changed
	virtual bool			SetHover( const levelView_t &view, float x, float y ) = 0;
	virtual bool			ClearHover() = 0;

							// The axes that dragging from here would move the selection along, or 0 if it wouldn't. In the
							// 3D view that's one of the handles
	virtual int				FindMove( const levelView_t &view, float x, float y ) = 0;
							// the same for extruding the selected faces or edges
	virtual int				FindExtrude( const levelView_t &view, float x, float y ) = 0;
							// moves the selection only on the screen. A grid of 0 moves freely
	virtual void			BeginMove( const levelView_t &view, float x, float y, int axes ) = 0;
	virtual void			DragMove( const levelView_t &view, float x, float y, float grid ) = 0;
	virtual void			CancelMove() = 0;
							// ends the move, or moves by a distance. Returns false if nothing has to change
	virtual bool			EndMove( idLevelEditVisitor &visitor ) = 0;
	virtual bool			Move( const float distance[3], idLevelEditVisitor &visitor ) = 0;
							// what the mouse is changing right now, like: radius 300. Empty if the selection only moves
	virtual const char *	GetMoveText() const = 0;

							// Starts or changes what the create tool makes, or ends it with NULL. If it fills a box, FindMove and
							// the functions for moving work on the box. Returns false if the shape can't be made
	virtual bool			SetCreate( const levelCreate_t *create ) = 0;
	virtual bool			IsCreating() const = 0;
							// if the new thing fills a box
	virtual bool			NeedsBox() const = 0;
							// returns false if there is no box yet
	virtual bool			GetCreateBox( float mins[3], float maxs[3] ) const = 0;
							// NULL removes it
	virtual void			SetCreateBox( const float *mins, const float *maxs ) = 0;
							// These return false after an error. What is new is selected after its text has been replaced.
							// FinishCreate makes what fills the box, and Place puts something under the mouse
	virtual bool			FinishCreate( idLevelEditVisitor &visitor ) = 0;
	virtual bool			Place( const levelCreate_t &create, const levelView_t &view, float x, float y, float grid, idLevelEditVisitor &visitor ) = 0;

							// Changes the selected parts of meshes. Smoothing also works for whole ones. What is new is selected
							// after the text has been replaced. Returns false after an error
	virtual bool			UseMeshTool( levelMeshTool_t tool, const levelMeshToolSettings_t &settings, idLevelEditVisitor &visitor ) = 0;

							// How the material is on the first selected face. Returns false if none is selected
	virtual bool			GetTexture( levelTexture_t &texture ) = 0;
							// These are for the selected faces, and SetMaterial also for whole meshes. They return false after an
							// error
	virtual bool			SetMaterial( const char *material, idLevelEditVisitor &visitor ) = 0;
	virtual bool			SetTextureValue( int which, float value, idLevelEditVisitor &visitor ) = 0;
	virtual bool			UseTextureTool( levelTextureTool_t tool, idLevelEditVisitor &visitor ) = 0;
							// SetHover shows the face that would be painted while this is on
	virtual void			SetPainting( bool enable ) = 0;
	virtual bool			IsPainting() const = 0;
							// These are for the face under the mouse, whatever is selected. PickMaterial returns an empty text if
							// there is none
	virtual const char *	PickMaterial( const levelView_t &view, float x, float y ) = 0;
	virtual bool			Paint( const levelView_t &view, float x, float y, levelPaint_t paint, const char *material, idLevelEditVisitor &visitor ) = 0;

							// Meshes, volumes and objects, and also faces with everything that belongs to the selected corners,
							// edges and faces. Returns false if there is nothing to delete
	virtual bool			Delete( idLevelEditVisitor &visitor ) = 0;
							// These are only for meshes, volumes and objects. They return false if there is nothing that this is
							// possible for
	virtual bool			Duplicate( idLevelEditVisitor &visitor ) = 0;
							// the selection as text, which can be pasted into any level. Empty if there is nothing to copy
	virtual const char *	Copy() = 0;
	virtual bool			Paste( const char *text, idLevelEditVisitor &visitor ) = 0;
							// the front of the selected meshes is on the other side then
	virtual bool			Flip( idLevelEditVisitor &visitor ) = 0;
							// turns meshes and volumes into their mirror image along an axis from 0 to 2
	virtual bool			Mirror( int axis, idLevelEditVisitor &visitor ) = 0;
							// The clip tool, whose line is dragged like everything else. Faces are only cut, so both
							// sides always stay then
	virtual void			SetClip( levelClip_t newClip ) = 0;
	virtual levelClip_t		GetClip() const = 0;
	virtual bool			HasClipLine() const = 0;
	virtual void			ClearClipLine() = 0;
	virtual bool			Clip( idLevelEditVisitor &visitor ) = 0;
							// What the handles do. Only corners, edges and faces can be scaled, others move then
	virtual levelTransform_t	GetTransform() const = 0;
	virtual void			SetTransform( levelTransform_t newTransform ) = 0;

							// Names the selected entity, model or prefab. Keys of entities in the same file that have its name change too
	virtual bool			Rename( const char *name, idLevelEditVisitor &visitor ) = 0;

							// the text of the selection. Returns false if it isn't exactly one mesh, volume or object, or if
							// changes are for one copy
	virtual bool			GetSelectedBlock( levelBlock_t &block ) = 0;
							// makes the selected mesh again with other settings, which are the text of its shape block
	virtual bool			ChangeShape( const char *shape, idLevelEditVisitor &visitor ) = 0;
							// makes all meshes in all files again whose shape has another result now, because its script changed
	virtual bool			RebuildShapes( idLevelEditVisitor &visitor ) = 0;
							// what the key of another entity in the open file calls the entity under the mouse, or an empty text
	virtual const char *	GetEntityName( const levelView_t &view, float x, float y ) = 0;

							// everything in the level in the order of the files, also what is in prefabs
	virtual void			GetTree( idLevelTreeVisitor &visitor ) = 0;
							// Selects these if they are in the same place as the last one. They can be in the open prefab or in
							// one around it, which is open afterwards. In another prefab only the last one is selected, from
							// outside. Returns false if it's hidden or locked
	virtual bool			SelectPaths( const char * const *paths, int num ) = 0;
							// enters a prefab, or the one that something is in, and selects that
	virtual bool			OpenPath( const char *path ) = 0;
							// With LEVELTREE_HIDDEN or LEVELTREE_LOCKED. This isn't saved, and only for the editor
	virtual void			SetTreeState( const char *path, int flag, bool enable ) = 0;
	virtual bool			HideSelection() = 0;
	virtual void			ShowAll() = 0;

							// Looks for problems in everything that is in the level, and returns how many there are. What they are
							// stays the same until this is called again
	virtual int				FindProblems() = 0;
	virtual bool			GetProblem( int index, levelProblem_t &problem ) const = 0;
							// enters the prefab that it's in, and selects these parts. Returns false if they are gone
	virtual bool			SelectProblem( int index ) = 0;

							// what was selected from outside of its prefab. It can't be changed there. Returns false if there is none
	virtual bool			GetInside( levelInside_t &info ) = 0;

							// What is changed in an open prefab can also stay in this one copy of it. Only the keys of entities
							// and models with a name can be different, so nothing can be added or removed then. This is on again
							// whenever another prefab is opened
	virtual void			SetOverriding( bool enable ) = 0;
	virtual bool			IsOverriding() const = 0;
							// The selected thing in the open prefab, as it is in this copy. Without a text, it can't be different.
							// Returns false if it isn't exactly one, or if no prefab is open
	virtual bool			GetCopy( levelInside_t &info ) = 0;
							// the values that are different in this copy, as a block. Without any, it's like in the prefab again
	virtual bool			ChangeCopy( const char *text, idLevelEditVisitor &visitor ) = 0;
							// if all that is selected can be different in one copy
	virtual bool			CanOverride() const = 0;
							// What the selected prefab changes in it. Start with 0. Returns false after the last one
	virtual bool			GetOverride( int index, levelOverride_t &override ) = 0;
							// removes one of them, or all with NULL
	virtual bool			ResetOverrides( const char *name, idLevelEditVisitor &visitor ) = 0;

							// Moves the selected objects into a new file, and puts a prefab with it in their place. There is one
							// more file afterwards, with nothing in it before its text is replaced
	virtual bool			MakePrefab( const char *fileName, float grid, idLevelEditVisitor &visitor ) = 0;
							// replaces the selected prefab with what is in it
	virtual bool			Collapse( idLevelEditVisitor &visitor ) = 0;

							// the selection, or everything if there is none
	virtual void			GetBounds( float mins[3], float maxs[3] ) = 0;
							// where the 3D view starts
	virtual void			GetStart( levelView_t &view ) = 0;

							// without its own lights, a level has one at the camera
	virtual bool			HasLights() const = 0;
	virtual void			SetLighting( bool enable ) = 0;
							// The size is in real pixels. The rectangle is the one for SelectRect with the left, top, right and
							// bottom side, or NULL. Returns false after an error
	virtual bool			Render( int window, const levelView_t &view, int width, int height, int time, bool showGrid, float grid, const float *rect ) = 0;
							// for the flat views
	virtual const levelLine_t *		GetLines( const levelView_t &view, int &num ) = 0;
	virtual const levelPoint_t *	GetPoints( const levelView_t &view, int &num ) = 0;
							// under the lines, for showSpecial, showCollision and showNavigation
	virtual const levelTriangleFill_t *	GetFills( const levelView_t &view, int &num ) = 0;
							// Makes what showCollision and showNavigation draw, if the level has changed since the last time.
							// That can take a moment. The navigation is the name of one of the sizes, or empty. Returns
							// false if nothing is different. The problem is for the user, or empty
	virtual bool			UpdateLayers( bool showCollision, const char *navigation, const char *&problem ) = 0;
							// where a place in the world is in the view. Returns false if it's behind the camera
	virtual bool			GetViewPosition( const levelView_t &view, const float position[3], float &x, float &y ) const = 0;

protected:
	virtual					~idEngineLevel() {}
};

class idLevelEngine {
public:
	virtual					~idLevelEngine() {}

							// Everything except for Render works without this. Returns false if there is no graphics card for it
	virtual bool			StartGraphics( const viewportGraphics_t &graphics ) = 0;
	virtual const char *	GetGraphicsError() const = 0;

							// Reads a .level or .prefab file, relative to the content folder. Returns NULL if that isn't possible
	virtual idEngineLevel *	Open( const char *fileName ) = 0;
	virtual const char *	GetError() const = 0;
							// true while something like "stat fps" shows numbers in the 3D view
	virtual bool			ShowsStats() const = 0;
							// Start with 0, which is the normal picture. Returns false after the last one
	virtual bool			GetViewMode( int index, levelViewMode_t &mode ) const = 0;

							// The sizes of characters that have their own navigation. Start with 0. Returns NULL after the last one
	virtual const char *	GetNavigation( int index ) const = 0;
							// The shapes of the create tool. Start with 0. Returns false after the last one
	virtual bool			GetShape( int index, levelShape_t &shape ) = 0;
							// what an entity gets from the create tool. Returns false if there is no such entityDef
	virtual bool			GetEntityKind( const char *entityDef, levelEntityKind_t &kind ) = 0;
							// The entityDefs that can be in a level. Start with 0, and go on with what it returns. That's -1
							// after the last one
	virtual int				NextEntityDef( int index, levelEntityDef_t &def ) = 0;
};

extern idLevelEngine *		levelEngine;

#endif /* !__LEVELENGINE_H__ */
