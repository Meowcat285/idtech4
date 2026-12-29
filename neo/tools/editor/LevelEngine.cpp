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
#include "framework/Common.h"
#include "framework/Console.h"
#include "framework/DebugOverlay.h"
#include "framework/DeclEntityDef.h"
#include "framework/DeclEnvironment.h"
#include "framework/DeclManager.h"
#include "framework/DeclNavigation.h"
#include "framework/FileSystem.h"
#include "framework/FrameProfiler.h"
#include "framework/Game.h"
#include "framework/StatSystem.h"
#include "renderer/NVRHI/RenderBackend.h"
#include "renderer/RenderSystem.h"
#include "idlib/geometry/JointTransform.h"
#include "renderer/tr_local.h"

#include "tools/editor/LevelEngine_local.h"
#include "tools/editor/glimp_host.h"

extern bool				editorFatalError;		// Common.cpp


/*
===============================================================================

	idLevelObject

===============================================================================
*/

/*
================
idLevelObject::idLevelObject
================
*/
idLevelObject::idLevelObject( levelObjectType_t objectType ) {
	static int nextRevision = 0;

	type = objectType;
	parent = NULL;
	block = NULL;
	revision = ++nextRevision;
	mesh = NULL;
	model = NULL;
	specialModel = NULL;
	entity = NULL;
	origin.Zero();
	axis.Identity();
	turn.Identity();
	drag.Zero();
	hasInfo = false;
	visible = false;
}

/*
================
idLevelObject::~idLevelObject

The model can still be in use
================
*/
idLevelObject::~idLevelObject( void ) {
	delete mesh;
	delete entity;
}

/*
================
idLevelObject::ClearMeshInfo
================
*/
void idLevelObject::ClearMeshInfo( void ) {
	hasInfo = false;
}

/*
================
idLevelObject::MakeMeshInfo
================
*/
void idLevelObject::MakeMeshInfo( void ) {
	idList<int>		corners;
	idList<bool>	visibleMaterials;
	idHashIndex		hash;

	hasInfo = true;
	visible = false;
	triangles.SetNum( 0, false );
	edges.SetNum( 0, false );
	visibleFaces.SetNum( 0, false );
	bounds.Clear();
	if ( !mesh ) {
		return;
	}

	for ( int i = 0; i < mesh->GetNumMaterials(); i++ ) {
		visibleMaterials.Append( type == LEVELOBJECT_MESH && declManager->FindMaterial( mesh->GetMaterial( i ) )->IsDrawn() );
	}
	for ( int i = 0; i < mesh->GetNumVertices(); i++ ) {
		bounds.AddPoint( mesh->GetVertex( i ) );
	}
	for ( int i = 0; i < mesh->GetNumFaces(); i++ ) {
		const mapMeshFace_t &face = mesh->GetFace( i );

		visibleFaces.Append( visibleMaterials[ face.material ] );
		visible |= visibleFaces[i];

		corners.SetNum( 0, false );
		mesh->TriangulateFace( i, corners );
		for ( int j = 0; j + 2 < corners.Num(); j += 3 ) {
			levelTriangle_t &triangle = triangles.Alloc();
			for ( int k = 0; k < 3; k++ ) {
				triangle.verts[k] = face.verts[ corners[ j + k ] ];
			}
			triangle.face = i;
		}

		for ( int j = 0; j < face.verts.Num(); j++ ) {
			levelMeshEdge_t edge;
			const int a = face.verts[j];
			const int b = face.verts[ ( j + 1 ) % face.verts.Num() ];
			int k;

			edge.v1 = Min( a, b );
			edge.v2 = Max( a, b );
			const int key = edge.v1 * 1031 + edge.v2;
			for ( k = hash.First( key ); k != -1; k = hash.Next( k ) ) {
				if ( edges[k].v1 == edge.v1 && edges[k].v2 == edge.v2 ) {
					break;
				}
			}
			if ( k == -1 ) {
				hash.Add( key, edges.Append( edge ) );
			}
		}
	}
}

/*
================
idLevelObject::GetTriangles
================
*/
const idList<levelTriangle_t> &idLevelObject::GetTriangles( void ) {
	if ( !hasInfo ) {
		MakeMeshInfo();
	}
	return triangles;
}

/*
================
idLevelObject::GetEdges
================
*/
const idList<levelMeshEdge_t> &idLevelObject::GetEdges( void ) {
	if ( !hasInfo ) {
		MakeMeshInfo();
	}
	return edges;
}

/*
================
idLevelObject::GetMeshBounds
================
*/
const idBounds &idLevelObject::GetMeshBounds( void ) {
	if ( !hasInfo ) {
		MakeMeshInfo();
	}
	return bounds;
}

/*
================
idLevelObject::IsVisible
================
*/
bool idLevelObject::IsVisible( void ) {
	if ( !hasInfo ) {
		MakeMeshInfo();
	}
	return visible;
}

/*
================
idLevelObject::IsFaceVisible
================
*/
bool idLevelObject::IsFaceVisible( int face ) {
	if ( !hasInfo ) {
		MakeMeshInfo();
	}
	return visibleFaces[ face ];
}

/*
===============================================================================

	Files

===============================================================================
*/

/*
================
idEngineLevelLocal::idEngineLevelLocal
================
*/
idEngineLevelLocal::idEngineLevelLocal( void ) {
	openInstance = 0;
	mode = SELECT_OBJECTS;
	moving = false;
	moveAxes = 0;
	clip = CLIP_NONE;
	hasClipLine = hadClipLine = false;
	clipViewType = oldClipViewType = LEVELVIEW_TOP;
	transform = TRANSFORM_MOVE;
	turning = false;
	turnStart = 0.0f;
	turnAffine.matrix.Identity();
	turnAffine.offset.Zero();
	movingLight = false;
	lightStart = 0.0f;
	memset( &startLight, 0, sizeof( startLight ) );
	memset( &oldLight, 0, sizeof( oldLight ) );
	moveOrigin.Zero();
	moveStart.Zero();
	moveReference.Zero();
	moveDistance.Zero();
	moveBounds.Zero();
	resizedBounds.Zero();
	resized = NULL;
	resizedMesh = NULL;
	creating = false;
	insideInstance = 0;
	insideObject = NULL;
	overriding = true;
	createKind = CREATE_MESH;
	createEntityKind = ENTITY_POINT;
	hasCreateBox = false;
	hadCreateBox = false;
	createFailed = false;
	createBox.Zero();
	lastBox = idBounds( idVec3( -64.0f, -64.0f, 0.0f ), idVec3( 64.0f, 64.0f, 64.0f ) );
	createFile.name = "create";
	createFile.block = NULL;
	painting = false;
	memset( &paintTexture, 0, sizeof( paintTexture ) );
	world = NULL;
	lighting = true;
	showSpecial = false;
	cameraLight = -1;
	anchor = -1;
	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		layers[i].isValid = false;
		layers[i].model = NULL;
		layers[i].entity = -1;
	}
}

/*
================
idEngineLevelLocal::~idEngineLevelLocal
================
*/
idEngineLevelLocal::~idEngineLevelLocal() {
	selection.Clear();
	hover.Clear();
	for ( int i = 0; i < items.Num(); i++ ) {
		FreeItem( items[i] );
	}
	for ( int i = 0; i < files.Num(); i++ ) {
		ClearFile( *files[i] );
		delete files[i];
	}
	ClearFile( createFile );
	delete resizedMesh;
	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		ClearLayer( layers[i] );
	}
	if ( world ) {
		renderSystem->FreeRenderWorld( world );
	}
	for ( int i = 0; i < oldModels.Num(); i++ ) {
		renderModelManager->FreeModel( oldModels[i] );
	}
}

/*
================
idEngineLevelLocal::ClearFile
================
*/
void idEngineLevelLocal::ClearFile( levelFile_t &file ) {
	while ( file.objects.Num() ) {
		FreeObject( file.objects[ file.objects.Num() - 1 ] );
		file.objects.SetNum( file.objects.Num() - 1, false );
	}
	delete file.block;
	file.block = NULL;
}

/*
================
idEngineLevelLocal::Open
================
*/
bool idEngineLevelLocal::Open( const char *fileName ) {
	if ( FindFile( fileName ) != 0 ) {
		return false;
	}
	Update();
	return true;
}

/*
================
idEngineLevelLocal::FindFile

Reads it if that hasn't been done yet. Returns -1 if that isn't possible
================
*/
int idEngineLevelLocal::FindFile( const char *name ) {
	char *buffer;

	for ( int i = 0; i < files.Num(); i++ ) {
		if ( files[i]->name.Icmp( name ) == 0 ) {
			return files[i]->block ? i : -1;
		}
	}

	// if it can't be read, it stays in the list without a text, so that this is only said once
	levelFile_t *file = new levelFile_t;
	file->name = name;
	file->block = NULL;
	const int fileNum = files.Append( file );
	const int length = fileSystem->ReadFile( name, (void **)&buffer );
	if ( length < 0 ) {
		error = va( "%s can't be read.", name );
		common->Warning( "couldn't read %s", name );
		return -1;
	}
	const bool valid = ParseFile( fileNum, buffer, length );
	fileSystem->FreeFile( buffer );
	return valid ? fileNum : -1;
}

/*
================
idEngineLevelLocal::GetFileText
================
*/
const char *idEngineLevelLocal::GetFileText( int file, int &length ) const {
	length = files[ file ]->text.Length();
	return files[ file ]->text;
}

/*
================
idEngineLevelLocal::ParseFile

Keeps the old text if the new one isn't valid
================
*/
bool idEngineLevelLocal::ParseFile( int fileNum, const char *text, int length ) {
	levelFile_t &				file = *files[ fileNum ];
	idDeclBlock *				block = new idDeclBlock;
	idList<idLevelObject *>		objects;
	const char *				type = idStr::CheckExtension( file.name, ".level" ) ? "level" : "prefab";

	if ( !block->ParseDecl( text, length, file.name, 1 ) || idStr::Icmp( block->GetType(), type ) != 0 || block->GetInt( "version" ) != LEVEL_VERSION ) {
		error = va( "%s isn't a valid %s, or one for another version of the engine. The console may have the reason.", file.name.c_str(), type );
		delete block;
		return false;
	}

	oldObjects = file.objects;
	oldKeys.Clear();
	for ( int i = 0; i < oldObjects.Num(); i++ ) {
		oldKeys.Add( oldKeys.GenerateKey( oldObjects[i]->key ), i );
	}

	file.text = "";
	file.text.Append( text, length );
	objects.SetGranularity( 64 );
	ParseObjects( *block, file, NULL, objects );

	// the ones in an entity come first, and still know it
	for ( int i = oldObjects.Num() - 1; i >= 0; i-- ) {
		if ( oldObjects[i] ) {
			FreeObject( oldObjects[i] );
		}
	}
	oldObjects.Clear();
	oldKeys.Clear();

	delete file.block;
	file.block = block;
	file.objects = objects;
	return true;
}

/*
================
idEngineLevelLocal::FindOldObject
================
*/
idLevelObject *idEngineLevelLocal::FindOldObject( const char *key, levelObjectType_t type, int index ) {
	int found = -1;

	for ( int i = oldKeys.First( oldKeys.GenerateKey( key ) ); i != -1 && found == -1; i = oldKeys.Next( i ) ) {
		if ( oldObjects[i] && oldObjects[i]->key == key ) {
			found = i;
		}
	}
	// it may only have got an id
	if ( found == -1 && index < oldObjects.Num() && oldObjects[ index ] && oldObjects[ index ]->type == type && oldObjects[ index ]->key.Find( '#' ) != -1 ) {
		found = index;
	}
	if ( found == -1 ) {
		return NULL;
	}
	idLevelObject *object = oldObjects[ found ];
	oldObjects[ found ] = NULL;
	return object;
}

/*
================
idEngineLevelLocal::ParseObjects
================
*/
void idEngineLevelLocal::ParseObjects( const idDeclBlock &parentBlock, const levelFile_t &file, idLevelObject *parent, idList<idLevelObject *> &objects ) {
	static const char *	typeNames[] = { "mesh", "volume", "entity", "model", "prefab" };
	static int			nextRevision = 1 << 24;

	for ( int i = 0; i < parentBlock.NumBlocks(); i++ ) {
		const idDeclBlock &block = parentBlock.GetBlock( i );
		idStr key, blockText;
		int type;

		for ( type = 0; type <= LEVELOBJECT_PREFAB && idStr::Icmp( block.GetType(), typeNames[ type ] ) != 0; type++ ) {
		}
		if ( type > LEVELOBJECT_PREFAB || ( parent && type > LEVELOBJECT_VOLUME ) ) {
			continue;
		}
		key = parent ? parent->key + "/" : idStr();
		key += va( "%s ", typeNames[ type ] );
		key += block.GetString( "id" )[0] ? block.GetString( "id" ) : va( "#%d", i );
		blockText.Append( file.text.c_str() + block.GetStart(), block.GetEnd() - block.GetStart() );

		idLevelObject *object = FindOldObject( key, (levelObjectType_t)type, objects.Num() );
		if ( !object ) {
			object = new idLevelObject( (levelObjectType_t)type );
		}
		object->parent = parent;
		object->block = &block;
		if ( object->key != key ) {
			RenamePaths( object->key, key );
			object->key = key;
		}
		if ( object->text != blockText ) {
			object->text = blockText;
			object->revision = ++nextRevision;
			// the text around it still says what is wrong
			if ( !ParseObject( *object, file.name ) ) {
				FreeObject( object );
				continue;
			}
		}
		objects.Append( object );
		if ( type == LEVELOBJECT_ENTITY ) {
			ParseObjects( block, file, object, objects );
		}
	}
}

/*
================
idEngineLevelLocal::ParseObject
================
*/
bool idEngineLevelLocal::ParseObject( idLevelObject &object, const char *fileName ) {
	const idDeclBlock &block = *object.block;

	if ( object.type == LEVELOBJECT_MESH || object.type == LEVELOBJECT_VOLUME ) {
		delete object.mesh;
		object.mesh = NULL;
		if ( object.type == LEVELOBJECT_MESH ) {
			object.mesh = idMapMesh::FromBlock( block, fileName );
		} else if ( idMapBrush *brush = idMapBrush::FromBlock( block, fileName ) ) {
			object.mesh = idMapMesh::FromBrush( *brush );
			delete brush;
		}
		object.ClearMeshInfo();
		UpdateModel( &object );
		return object.mesh != NULL;
	}

	if ( !object.entity ) {
		object.entity = new idMapEntity;
	}
	object.entity->epairs.Clear();
	if ( block.GetName()[0] ) {
		object.entity->epairs.Set( "name", block.GetName() );
	}
	for ( int i = 0; i < block.NumValues(); i++ ) {
		object.entity->epairs.Set( block.GetValue( i ).key, block.GetValue( i ).value );
	}
	if ( object.type == LEVELOBJECT_PREFAB ) {
		object.source = PrefabFile( block );
		object.origin = object.entity->epairs.GetVector( "origin" );
		object.axis = object.entity->GetAxis();
	}
	return true;
}

/*
================
idEngineLevelLocal::FreeObject
================
*/
void idEngineLevelLocal::FreeObject( idLevelObject *object ) {
	for ( int i = selection.Num() - 1; i >= 0; i-- ) {
		if ( selection[i].object == object ) {
			selection.RemoveIndex( i );
		}
	}
	for ( int i = hover.Num() - 1; i >= 0; i-- ) {
		if ( hover[i].object == object ) {
			hover.RemoveIndex( i );
		}
	}
	if ( insideObject == object ) {
		insideObject = NULL;		// the next Update finds it again
	}
	const int open = openPrefabs.FindIndex( object );
	if ( open != -1 ) {
		openPrefabs.SetNum( open, false );
		overriding = true;
	}
	if ( object->model ) {
		oldModels.Append( object->model );
	}
	if ( object->specialModel ) {
		oldModels.Append( object->specialModel );
	}
	delete object;
}

/*
================
idEngineLevelLocal::ReplaceText
================
*/
bool idEngineLevelLocal::ReplaceText( const levelEdit_t *edits, int num ) {
	idList<int>	changedFiles;
	idStrList	oldTexts;
	int			parsed;

	try {
		CancelMove();
		for ( int i = 0; i < num; i++ ) {
			changedFiles.AddUnique( edits[i].file );
		}
		for ( int i = 0; i < changedFiles.Num(); i++ ) {
			oldTexts.Append( files[ changedFiles[i] ]->text );
		}
		// corners and faces can get other indices
		SelectionToNumbers();
		for ( parsed = 0; parsed < changedFiles.Num(); parsed++ ) {
			const idStr &	oldText = oldTexts[ parsed ];
			idStr			text;
			int				position = 0;

			for ( int i = 0; i < num; i++ ) {
				if ( edits[i].file == changedFiles[ parsed ] ) {
					text.Append( oldText.c_str() + position, edits[i].start - position );
					text.Append( edits[i].newText, edits[i].newLength );
					position = edits[i].start + edits[i].oldLength;
				}
			}
			text.Append( oldText.c_str() + position, oldText.Length() - position );
			if ( !ParseFile( changedFiles[ parsed ], text, text.Length() ) ) {
				break;
			}
		}
		const bool valid = ( parsed == changedFiles.Num() );
		if ( !valid ) {
			newIds.Clear();
			newElements.Clear();
		}
		for ( int i = 0; i < parsed && !valid; i++ ) {
			ParseFile( changedFiles[i], oldTexts[i], oldTexts[i].Length() );
		}
		SelectionFromNumbers();
		Update();
		SelectNew();
		SelectNewElements();
		return valid;
	}
	catch( idException &e ) {
		error = e.error;
		selection.SetNum( 0, false );
	}
	return false;
}

/*
================
idEngineLevelLocal::AddInstance
================
*/
void idEngineLevelLocal::AddInstance( int fileNum, int parent, idLevelObject *prefab ) {
	levelInstance_t instance;

	// a prefab can't contain itself
	for ( int i = parent; i != -1; i = instances[i].parent ) {
		if ( instances[i].file == fileNum ) {
			common->Warning( "%s contains itself", files[ fileNum ]->name.c_str() );
			return;
		}
	}

	instance.file = fileNum;
	instance.parent = parent;
	instance.prefab = prefab;
	instance.revision = 0;
	if ( prefab ) {
		instance.path = instances[ parent ].path + prefab->key + "|";
		instance.revision = Max( instances[ parent ].revision, prefab->revision );
	}
	instance.origin.Zero();
	instance.axis.Identity();
	instance.isOpen = false;
	instance.selectable = NULL;
	instance.hidden = false;
	instance.locked = false;
	instance.switchable = -1;
	const int number = instances.Append( instance );

	// FindFile adds files, but doesn't move them
	const idList<idLevelObject *> &objects = files[ fileNum ]->objects;
	for ( int i = 0; i < objects.Num(); i++ ) {
		if ( objects[i]->type == LEVELOBJECT_PREFAB ) {
			const int source = FindFile( objects[i]->source );
			if ( source != -1 ) {
				AddInstance( source, number, objects[i] );
			}
		}
	}
}

/*
================
idEngineLevelLocal::AddDrag

All copies move while something in a prefab is dragged, but not if only one of them will change
================
*/
void idEngineLevelLocal::AddDrag( int instance, const idLevelObject &object, idVec3 &origin, idMat3 &axis ) const {
	if ( !IsOverriding() || instance == openInstance ) {
		origin = origin * object.turn + object.drag;
		axis = axis * object.turn;
	}
}

/*
================
idEngineLevelLocal::PlaceInstances
================
*/
void idEngineLevelLocal::PlaceInstances( void ) {
	// each one comes after the one around it
	for ( int i = 1; i < instances.Num(); i++ ) {
		levelInstance_t &		instance = instances[i];
		const levelInstance_t &	parent = instances[ instance.parent ];

		idVec3					origin = instance.prefab->origin;
		idMat3					axis = instance.prefab->axis;

		AddDrag( instance.parent, *instance.prefab, origin, axis );
		instance.origin = origin * parent.axis + parent.origin;
		instance.axis = axis * parent.axis;
	}
}

/*
================
idEngineLevelLocal::Update

After the text of a file has changed, or another prefab was entered
================
*/
void idEngineLevelLocal::Update( void ) {
	instances.SetNum( 0, false );
	AddInstance( 0, -1, NULL );

	openInstance = 0;
	for ( int i = 0; i < openPrefabs.Num(); i++ ) {
		int j;
		for ( j = 1; j < instances.Num() && ( instances[j].parent != openInstance || instances[j].prefab != openPrefabs[i] ); j++ ) {
		}
		if ( j == instances.Num() ) {
			openPrefabs.SetNum( i, false );
			overriding = true;
			break;
		}
		openInstance = j;
	}
	instances[ openInstance ].isOpen = true;
	for ( int i = openInstance + 1; i < instances.Num(); i++ ) {
		instances[i].selectable = ( instances[i].parent == openInstance ) ? instances[i].prefab : instances[ instances[i].parent ].selectable;
	}

	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		layers[i].isValid = false;
	}
	UpdateStates();
	PlaceInstances();
	CheckElements( selection );
	hover.SetNum( 0, false );
	UpdateItems();
}

/*
================
idEngineLevelLocal::Refresh
================
*/
void idEngineLevelLocal::Refresh() {
	try {
		CancelMove();
		knownDefs.Clear();
		knownKeys.Clear();
		specialNames.Clear();
		specialColors.Clear();
		for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
			layers[i].isValid = false;
		}
		for ( int i = 0; i < items.Num(); i++ ) {
			FreeItem( items[i] );
		}
		items.Clear();
		for ( int i = 0; i < files.Num(); i++ ) {
			for ( int j = 0; j < files[i]->objects.Num(); j++ ) {
				files[i]->objects[j]->ClearMeshInfo();
				UpdateModel( files[i]->objects[j] );
			}
		}
		UpdateItems();
	}
	catch( idException &e ) {
		error = e.error;
	}
}

/*
================
idEngineLevelLocal::GetOpenPrefab
================
*/
const char *idEngineLevelLocal::GetOpenPrefab( int index ) const {
	return index == 0 ? files[0]->name.c_str() : openPrefabs[ index - 1 ]->block->GetName();
}

/*
================
idEngineLevelLocal::NumCopies
================
*/
int idEngineLevelLocal::NumCopies() const {
	int num = 0;

	for ( int i = 0; i < instances.Num(); i++ ) {
		num += ( instances[i].file == instances[ openInstance ].file );
	}
	return num;
}

/*
===============================================================================

	What is drawn

===============================================================================
*/

/*
================
AddModelSurface

The corners are counter-clockwise from the front
================
*/
void AddModelSurface( idRenderModel *model, const idMaterial *material, const idList<idDrawVert> &verts, const idList<int> &corners ) {
	modelSurface_t surface;

	surface.id = model->NumSurfaces();
	surface.shader = material;
	surface.geometry = model->AllocSurfaceTriangles( verts.Num(), corners.Num() );
	surface.geometry->numVerts = verts.Num();
	surface.geometry->numIndexes = corners.Num();
	for ( int i = 0; i < verts.Num(); i++ ) {
		surface.geometry->verts[i] = verts[i];
	}
	for ( int i = 0; i < corners.Num(); i++ ) {
		// the front is clockwise in the renderer
		surface.geometry->indexes[i] = corners[ corners.Num() - 1 - i ];
	}
	model->AddSurface( surface );
}

/*
================
idEngineLevelLocal::UpdateModel

After the mesh has changed
================
*/
void idEngineLevelLocal::UpdateModel( idLevelObject *object ) {
	idList<idDrawVert>	verts, faceVerts;
	idList<int>			corners, faceCorners;

	UpdateSpecialModel( object );
	if ( object->model ) {
		oldModels.Append( object->model );
		object->model = NULL;
	}
	if ( object->type != LEVELOBJECT_MESH || !object->mesh || !object->IsVisible() ) {
		return;
	}

	const idMapMesh &mesh = *object->mesh;
	object->model = renderModelManager->AllocModel();
	object->model->InitEmpty( "_editor_mesh" );
	for ( int i = 0; i < mesh.GetNumMaterials(); i++ ) {
		verts.SetNum( 0, false );
		corners.SetNum( 0, false );
		for ( int j = 0; j < mesh.GetNumFaces(); j++ ) {
			if ( mesh.GetFace( j ).material != i || !object->IsFaceVisible( j ) ) {
				continue;
			}
			faceCorners.SetNum( 0, false );
			mesh.TriangulateFace( j, faceCorners );
			if ( faceCorners.Num() == 0 ) {
				continue;
			}
			mesh.GetFaceVerts( j, faceVerts );
			for ( int k = 0; k < faceCorners.Num(); k++ ) {
				corners.Append( verts.Num() + faceCorners[k] );
			}
			verts.Append( faceVerts );
		}
		if ( corners.Num() ) {
			AddModelSurface( object->model, declManager->FindMaterial( mesh.GetMaterial( i ) ), verts, corners );
		}
	}
	object->model->FinishSurfaces();
}

/*
================
FindSpecialMaterial

A material with the image that another one has for editors. It can be seen through, and doesn't need light
================
*/
static const idMaterial *FindSpecialMaterial( const char *name ) {
	const idStr		specialName = idStr( "_editor/special/" ) + name;
	idMaterial *	material = const_cast<idMaterial *>( static_cast<const idMaterial *>( declManager->FindDeclWithoutParsing( idMaterial::DeclType(), specialName ) ) );
	const idStr		text = va( "material %s {\n\tnoshadows\n\ttranslucent\n\tpolygonOffset\n\t{\n\t\tblend\tblend\n\t\tmap\t%s\n\t\talpha\t0.6\n\t}\n}\n",
								specialName.c_str(), declManager->FindMaterial( name )->GetEditorImage()->imgName.c_str() );
	idList<char>	oldText;

	oldText.SetNum( material->GetTextLength() + 1 );
	oldText[0] = '\0';
	if ( material->GetTextLength() ) {
		material->GetText( oldText.Ptr() );
	}
	if ( text != oldText.Ptr() ) {
		material->SetText( text );
		material->Invalidate();
	}
	return declManager->FindMaterial( specialName );
}

/*
================
idEngineLevelLocal::UpdateSpecialModel

The images have the same size and direction everywhere, so that the words in them can be read
================
*/
void idEngineLevelLocal::UpdateSpecialModel( idLevelObject *object ) {
	const float			SPECIAL_IMAGE_SIZE = 64.0f;
	idList<idDrawVert>	verts;
	idList<int>			corners;

	if ( object->specialModel ) {
		oldModels.Append( object->specialModel );
		object->specialModel = NULL;
	}
	if ( !showSpecial || !object->mesh ) {
		return;
	}

	const idMapMesh &				mesh = *object->mesh;
	const idList<levelTriangle_t> &	triangles = object->GetTriangles();
	for ( int i = 0; i < mesh.GetNumMaterials(); i++ ) {
		verts.SetNum( 0, false );
		corners.SetNum( 0, false );
		for ( int j = 0; j < triangles.Num(); j++ ) {
			const levelTriangle_t &triangle = triangles[j];
			if ( mesh.GetFace( triangle.face ).material != i || object->IsFaceVisible( triangle.face ) ) {
				continue;
			}
			const idVec3 a = mesh.GetVertex( triangle.verts[0] );
			idVec3 normal = ( mesh.GetVertex( triangle.verts[1] ) - a ).Cross( mesh.GetVertex( triangle.verts[2] ) - a );
			if ( normal.Normalize() == 0.0f ) {
				continue;
			}
			// seen from the front, up is Z on walls and Y on floors
			const bool		isWall = idMath::Fabs( normal.z ) <= Max( idMath::Fabs( normal.x ), idMath::Fabs( normal.y ) );
			const idVec3	up = isWall ? idVec3( 0.0f, 0.0f, 1.0f ) : idVec3( 0.0f, 1.0f, 0.0f );
			idVec3			right = up.Cross( normal );

			// only along an axis, so that it continues on the next face
			int axis = 0;
			for ( int k = 1; k < 3; k++ ) {
				if ( idMath::Fabs( right[k] ) > idMath::Fabs( right[ axis ] ) ) {
					axis = k;
				}
			}
			const float direction = right[ axis ] < 0.0f ? -1.0f : 1.0f;
			right.Zero();
			right[ axis ] = direction;
			for ( int k = 0; k < 3; k++ ) {
				idDrawVert vert;
				vert.Clear();
				vert.xyz = mesh.GetVertex( triangle.verts[k] );
				vert.normal = normal;
				vert.st.Set( vert.xyz * right / SPECIAL_IMAGE_SIZE, -( vert.xyz * up ) / SPECIAL_IMAGE_SIZE );
				corners.Append( verts.Append( vert ) );
			}
		}
		if ( corners.Num() ) {
			if ( !object->specialModel ) {
				object->specialModel = renderModelManager->AllocModel();
				object->specialModel->InitEmpty( "_editor_special" );
			}
			AddModelSurface( object->specialModel, FindSpecialMaterial( mesh.GetMaterial( i ) ), verts, corners );
		}
	}
	if ( object->specialModel ) {
		object->specialModel->FinishSurfaces();
	}
}

/*
================
idEngineLevelLocal::SetShowSpecial
================
*/
void idEngineLevelLocal::SetShowSpecial( bool enable ) {
	if ( showSpecial == enable ) {
		return;
	}
	showSpecial = enable;
	for ( int i = 0; i < files.Num(); i++ ) {
		for ( int j = 0; j < files[i]->objects.Num(); j++ ) {
			UpdateSpecialModel( files[i]->objects[j] );
		}
	}
	for ( int i = 0; i < createFile.objects.Num(); i++ ) {
		UpdateSpecialModel( createFile.objects[i] );
	}
	for ( int i = 0; i < items.Num(); i++ ) {
		PlaceItem( *items[i] );
	}
	// the old ones are freed with the next change, when nothing uses them anymore
}

/*
================
idEngineLevelLocal::GetSpecialColor

The average of the image that a material has for editors
================
*/
unsigned int idEngineLevelLocal::GetSpecialColor( const char *material ) {
	int index = specialNames.FindIndex( material );

	if ( index == -1 ) {
		byte *		pic = NULL;
		int			width = 0;
		int			height = 0;
		unsigned int color = 0x808080;

		R_LoadImageProgram( declManager->FindMaterial( material )->GetEditorImage()->imgName, &pic, &width, &height, NULL );
		if ( pic && width > 0 && height > 0 ) {
			double sum[3] = { 0.0, 0.0, 0.0 };
			for ( int i = 0; i < width * height; i++ ) {
				for ( int j = 0; j < 3; j++ ) {
					sum[j] += pic[ i * 4 + j ];
				}
			}
			color = 0;
			for ( int j = 0; j < 3; j++ ) {
				color = ( color << 8 ) | (unsigned int)( sum[j] / ( (double)width * height ) );
			}
		}
		if ( pic ) {
			R_StaticFree( pic );
		}
		index = specialNames.Append( material );
		specialColors.Append( color );
	}
	return specialColors[ index ];
}

/*
================
idEngineLevelLocal::GetOwnKeys

The keys of an entity with those that the prefabs around it override, from the inner one to the one before outermost
================
*/
void idEngineLevelLocal::GetOwnKeys( int instance, const idLevelObject &object, idDict &args, int outermost ) const {
	idStr name = object.block->GetName();

	args = object.entity->epairs;
	for ( int i = instance; i != outermost && instances[i].prefab && name.Length(); i = instances[i].parent ) {
		const idDeclBlock &prefab = *instances[i].prefab->block;

		for ( int j = 0; j < prefab.NumBlocks(); j++ ) {
			const idDeclBlock &override = prefab.GetBlock( j );
			if ( idStr::Icmp( override.GetType(), "override" ) != 0 || name.Icmp( override.GetName() ) != 0 ) {
				continue;
			}
			for ( int k = 0; k < override.NumValues(); k++ ) {
				args.Set( override.GetValue( k ).key, override.GetValue( k ).value );
			}
		}
		name = idStr( prefab.GetName() ) + "/" + name;
	}
}

/*
================
idEngineLevelLocal::GetKeys

With the defaults of the entityDef
================
*/
void idEngineLevelLocal::GetKeys( const levelItem_t &item, const idLevelObject &object, idDict &args ) const {
	GetOwnKeys( item.instance, object, args, -1 );
	if ( object.type == LEVELOBJECT_ENTITY ) {
		const idDeclEntityDef *def = static_cast<const idDeclEntityDef *>( declManager->FindType( idDeclEntityDef::DeclType(), args.GetString( "classname" ), false ) );
		if ( def ) {
			args.SetDefaults( &def->dict );
		}
	}
}

/*
================
idEngineLevelLocal::GetEntityKeys

The keys that name another entity. They can end with a *
================
*/
const idStrList &idEngineLevelLocal::GetEntityKeys( const char *classname ) {
	int index;

	for ( index = 0; index < knownDefs.Num() && knownDefs[ index ].Icmp( classname ) != 0; index++ ) {
	}
	if ( index == knownDefs.Num() ) {
		idFieldList		fields;
		idStrList &		keys = knownKeys.Alloc();

		knownDefs.Append( classname );
		if ( !gameEdit->GetEntityFields( classname, fields ) ) {
			// without a definition, these are still most likely
			keys.Append( "target*" );
			keys.Append( "bind" );
		}
		for ( int i = 0; i < fields.Num(); i++ ) {
			if ( fields[i].type == FIELD_ENTITY ) {
				keys.Append( fields[i].name );
			}
		}
	}
	return knownKeys[ index ];
}

/*
================
idEngineLevelLocal::IsEntityKey
================
*/
bool idEngineLevelLocal::IsEntityKey( const idStrList &keys, const char *key ) {
	for ( int i = 0; i < keys.Num(); i++ ) {
		const int length = keys[i].Length() - 1;
		if ( length >= 0 && keys[i][ length ] == '*' ? idStr::Icmpn( key, keys[i], length ) == 0 : keys[i].Icmp( key ) == 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::GetItemName
================
*/
void idEngineLevelLocal::GetItemName( levelItem_t &item, const idDict &args ) {
	const idStrList &	keys = GetEntityKeys( args.GetString( "classname" ) );
	idStr				prefix;

	for ( int i = item.instance; instances[i].prefab; i = instances[i].parent ) {
		prefix = idStr( instances[i].prefab->block->GetName() ) + "/" + prefix;
	}
	if ( args.GetString( "name" )[0] ) {
		item.name = prefix + args.GetString( "name" );
	}
	for ( int i = 0; i < args.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = args.GetKeyVal( i );
		if ( kv->GetValue().Length() && IsEntityKey( keys, kv->GetKey() ) ) {
			item.targets.Append( prefix + kv->GetValue() );
		}
	}
}

/*
================
MakeDefaultPose
================
*/
static idJointMat *MakeDefaultPose( const idRenderModel &model ) {
	const int			numJoints = model.NumJoints();
	const idMD5Joint *	modelJoints = model.GetJoints();
	idJointMat *		joints;
	idList<int>			parents;

	if ( numJoints <= 0 || !model.GetDefaultPose() ) {
		return NULL;
	}
	for ( int i = 0; i < numJoints; i++ ) {
		parents.Append( modelJoints[i].parent ? (int)( modelJoints[i].parent - modelJoints ) : -1 );
	}
	joints = (idJointMat *)Mem_Alloc16( numJoints * sizeof( joints[0] ) );
	SIMDProcessor->ConvertJointQuatsToJointMats( joints, model.GetDefaultPose(), numJoints );
	SIMDProcessor->TransformJoints( joints, parents.Ptr(), 1, numJoints - 1 );
	return joints;
}

/*
================
idEngineLevelLocal::MakeItem
================
*/
void idEngineLevelLocal::MakeItem( levelItem_t &item ) {
	const idLevelObject &	object = *item.object;
	const idLevelObject *	owner = object.entity ? &object : object.parent;
	idDict					args;

	item.entityHandle = -1;
	item.specialHandle = -1;
	item.lightHandle = -1;
	item.hasLight = false;
	item.isLight = false;
	item.joints = NULL;
	item.fileOrigin.Zero();
	item.fileAxis.Identity();
	item.color.Set( 0.7f, 0.7f, 0.7f );
	item.bounds = idBounds( vec3_origin ).Expand( 8.0f );
	memset( &item.renderEntity, 0, sizeof( item.renderEntity ) );
	memset( &item.renderLight, 0, sizeof( item.renderLight ) );
	for ( int i = 0; i < 4; i++ ) {
		item.renderEntity.shaderParms[i] = 1.0f;
	}

	if ( owner ) {
		idMapEntity	keys;

		GetKeys( item, *owner, args );
		keys.epairs = args;
		item.fileOrigin = args.GetVector( "origin" );
		item.fileAxis = keys.GetAxis();
		args.GetVector( "editor_color", "0.7 0.7 0.7", item.color );
		if ( object.type == LEVELOBJECT_ENTITY && !item.isPreview ) {
			GetItemName( item, args );
		}

		// a model with the entity's own name means its meshes, and there are no GUIs in the editor
		if ( object.type == LEVELOBJECT_MESH || object.type == LEVELOBJECT_VOLUME || owner->block->NumBlocks() || idStr::Icmp( args.GetString( "model" ), args.GetString( "name" ) ) == 0 ) {
			args.Delete( "model" );
		}
		for ( int i = args.GetNumKeyVals() - 1; i >= 0; i-- ) {
			if ( args.GetKeyVal( i )->GetKey().Icmpn( "gui", 3 ) == 0 ) {
				args.Delete( args.GetKeyVal( i )->GetKey() );
			}
		}
		gameEdit->ParseSpawnArgsToRenderEntity( &args, &item.renderEntity );
	}

	if ( object.type == LEVELOBJECT_MESH ) {
		item.renderEntity.hModel = object.model;
	} else if ( object.type == LEVELOBJECT_VOLUME ) {
		item.renderEntity.hModel = NULL;
	} else {
		idVec3 mins, maxs;

		if ( args.GetVector( "editor_mins", "", mins ) && args.GetVector( "editor_maxs", "", maxs ) && mins.x < maxs.x && mins.y < maxs.y && mins.z < maxs.z ) {
			item.bounds = idBounds( mins, maxs );
		}
		if ( args.FindKey( "light_type" ) ) {
			R_ParseSpawnArgsToRenderLight( &args, &item.renderLight, 0 );
			item.hasLight = true;
			item.isLight = item.renderLight.shader != NULL && !args.GetBool( "start_off" );
			args.GetVector( "_color", "1 1 1", item.color );
		}
		if ( idRenderModel *model = item.renderEntity.hModel ) {
			item.joints = MakeDefaultPose( *model );
			item.renderEntity.joints = item.joints;
			item.renderEntity.numJoints = item.joints ? model->NumJoints() : 0;
		}
	}
	if ( item.renderEntity.hModel ) {
		item.renderEntity.bounds = item.renderEntity.hModel->Bounds( &item.renderEntity );
		if ( object.entity && !item.renderEntity.bounds.IsCleared() ) {
			item.bounds = item.renderEntity.bounds;
		}
	}
}

/*
================
idEngineLevelLocal::FreeLight
================
*/
void idEngineLevelLocal::FreeLight( levelItem_t &item ) {
	if ( item.lightHandle != -1 ) {
		world->FreeLightDef( item.lightHandle );
		item.lightHandle = -1;
	}
}

/*
================
idEngineLevelLocal::FreeItem
================
*/
void idEngineLevelLocal::FreeItem( levelItem_t *item ) {
	if ( item->entityHandle != -1 ) {
		world->FreeEntityDef( item->entityHandle );
	}
	if ( item->specialHandle != -1 ) {
		world->FreeEntityDef( item->specialHandle );
	}
	FreeLight( *item );
	if ( item->joints ) {
		Mem_Free16( item->joints );
	}
	delete item;
}

/*
================
idEngineLevelLocal::PlaceItem

Puts it where it is in the level, and into the render world
================
*/
void idEngineLevelLocal::PlaceItem( levelItem_t &item ) {
	const levelInstance_t &	instance = instances[ item.instance ];
	const idLevelObject &	object = *item.object;
	const auto				place = [this, &item, &instance, &object]( idVec3 &origin, idMat3 &axis ) {
		AddDrag( item.instance, object, origin, axis );
		if ( object.parent ) {
			AddDrag( item.instance, *object.parent, origin, axis );
		}
		origin = origin * instance.axis + instance.origin;
		axis = axis * instance.axis;
	};

	item.origin = item.fileOrigin;
	item.axis = item.fileAxis;
	place( item.origin, item.axis );
	if ( !world ) {
		return;
	}

	if ( item.renderEntity.hModel ) {
		renderEntity_t renderEntity = item.renderEntity;

		renderEntity.origin = item.origin;
		renderEntity.axis = item.axis;
		if ( item.entityHandle == -1 ) {
			item.entityHandle = world->AddEntityDef( &renderEntity );
		} else {
			world->UpdateEntityDef( item.entityHandle, &renderEntity );
		}
	}
	if ( object.specialModel ) {
		renderEntity_t renderEntity;

		memset( &renderEntity, 0, sizeof( renderEntity ) );
		renderEntity.hModel = object.specialModel;
		renderEntity.bounds = object.specialModel->Bounds( NULL );
		renderEntity.origin = item.origin;
		renderEntity.axis = item.axis;
		renderEntity.noShadow = true;
		for ( int i = 0; i < 4; i++ ) {
			renderEntity.shaderParms[i] = 1.0f;
		}
		if ( item.specialHandle == -1 ) {
			item.specialHandle = world->AddEntityDef( &renderEntity );
		} else {
			world->UpdateEntityDef( item.specialHandle, &renderEntity );
		}
	} else if ( item.specialHandle != -1 ) {
		world->FreeEntityDef( item.specialHandle );
		item.specialHandle = -1;
	}
	if ( item.isLight && lighting ) {
		renderLight_t renderLight = item.renderLight;

		place( renderLight.origin, renderLight.axis );
		if ( item.lightHandle == -1 ) {
			item.lightHandle = world->AddLightDef( &renderLight );
		} else {
			world->UpdateLightDef( item.lightHandle, &renderLight );
		}
	}
}

/*
================
idEngineLevelLocal::UpdateItems

Keeps the ones that are still the same
================
*/
void idEngineLevelLocal::UpdateItems( void ) {
	idList<levelItem_t *>	oldItems = items;
	idHashIndex				hash;

	for ( int i = 0; i < oldItems.Num(); i++ ) {
		hash.Add( hash.GenerateKey( oldItems[i]->key ), i );
	}
	items.SetGranularity( 256 );
	items.SetNum( 0, false );
	for ( int i = 0; i < instances.Num(); i++ ) {
		const idList<idLevelObject *> &	objects = files[ instances[i].file ]->objects;
		const int						numNew = ( i == openInstance ) ? createFile.objects.Num() : 0;

		for ( int j = 0; j < objects.Num() + numNew; j++ ) {
			const bool isPreview = ( j >= objects.Num() );
			idLevelObject *object = isPreview ? createFile.objects[ j - objects.Num() ] : objects[j];
			levelItem_t *item = NULL;

			if ( object->type == LEVELOBJECT_PREFAB || ( !isPreview && ( instances[i].hidden || HasState( hiddenPaths, i, *object ) ) ) ) {
				continue;
			}
			const idStr key = ( isPreview ? idStr( "create|" ) : instances[i].path ) + object->key;
			const int revision = Max( Max( object->revision, object->parent ? object->parent->revision : 0 ), instances[i].revision );
			for ( int k = hash.First( hash.GenerateKey( key ) ); k != -1; k = hash.Next( k ) ) {
				if ( oldItems[k] && oldItems[k]->key == key ) {
					item = oldItems[k];
					oldItems[k] = NULL;
					break;
				}
			}
			if ( item && item->revision != revision ) {
				FreeItem( item );
				item = NULL;
			}
			const bool isNew = ( item == NULL );
			if ( isNew ) {
				item = new levelItem_t;
				item->key = key;
				item->revision = revision;
			}
			item->object = object;
			item->instance = i;
			item->isPreview = isPreview;
			item->locked = instances[i].locked || ( !isPreview && HasState( lockedPaths, i, *object ) );
			if ( isNew ) {
				MakeItem( *item );
			} else if ( object->type == LEVELOBJECT_MESH ) {
				// it's a new one while corners are moved
				item->renderEntity.hModel = object->model;
				if ( object->model ) {
					item->renderEntity.bounds = object->model->Bounds( NULL );
				} else if ( item->entityHandle != -1 ) {
					world->FreeEntityDef( item->entityHandle );
					item->entityHandle = -1;
				}
			}
			PlaceItem( *item );
			items.Append( item );
		}
	}
	for ( int i = 0; i < oldItems.Num(); i++ ) {
		if ( oldItems[i] ) {
			FreeItem( oldItems[i] );
		}
	}
	for ( int i = 0; i < oldModels.Num(); i++ ) {
		renderModelManager->FreeModel( oldModels[i] );
	}
	oldModels.SetNum( 0, false );
}

/*
================
idEngineLevelLocal::HasLights
================
*/
bool idEngineLevelLocal::HasLights() const {
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( items[i]->isLight ) {
			return true;
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::SetLighting
================
*/
void idEngineLevelLocal::SetLighting( bool enable ) {
	if ( lighting == enable ) {
		return;
	}
	lighting = enable;
	for ( int i = 0; i < items.Num(); i++ ) {
		if ( !lighting ) {
			FreeLight( *items[i] );
		} else {
			PlaceItem( *items[i] );
		}
	}
}

/*
================
idEngineLevelLocal::StartWorld
================
*/
void idEngineLevelLocal::StartWorld( void ) {
	idList<idDrawVert>	verts;
	idList<int>			corners;
	renderEntity_t		renderEntity;

	world = renderSystem->AllocRenderWorld();
	world->InitFromMap( NULL );

	// The tools for lines and polygons need a view with an entity, and a new level may have none. This triangle is
	// too small to be seen
	idRenderModel *model = renderModelManager->AllocModel();
	model->InitEmpty( "_editor_anchor" );
	for ( int i = 0; i < 3; i++ ) {
		idDrawVert vert;
		vert.Clear();
		vert.xyz.Set( 0.0f, i == 1 ? 0.0001f : 0.0f, i == 2 ? 0.0001f : 0.0f );
		vert.normal.Set( 1.0f, 0.0f, 0.0f );
		verts.Append( vert );
		corners.Append( i );
	}
	AddModelSurface( model, declManager->FindMaterial( "_default" ), verts, corners );
	model->FinishSurfaces();
	renderModelManager->AddModel( model );
	memset( &renderEntity, 0, sizeof( renderEntity ) );
	renderEntity.hModel = model;
	renderEntity.bounds = model->Bounds( NULL );
	renderEntity.axis.Identity();
	renderEntity.noShadow = true;
	anchor = world->AddEntityDef( &renderEntity );

	for ( int i = 0; i < items.Num(); i++ ) {
		PlaceItem( *items[i] );
	}
}

/*
================
idEngineLevelLocal::Render
================
*/
bool idEngineLevelLocal::Render( int window, const levelView_t &view, int width, int height, int time, bool showGrid, float grid, const float *rect ) {
	static double	lastEnd;
	renderView_t	renderView;
	renderEntity_t	renderEntity;

	if ( !glConfig.isInitialized || editorFatalError || width <= 0 || height <= 0 ) {
		return false;
	}

	// the view waits for the display between two frames, and the rest of the editor also gets its time there
	frameProfiler.AddTime( "Until the next frame", PROFILE_WAIT_DISPLAY, Sys_MillisecondsPrecise() - lastEnd );
	statSystem->BeginFrame();
	frameProfiler.BeginFrame();

	try {
		if ( !world ) {
			StartWorld();
		}
		SetShowSpecial( view.showSpecial );
		memset( &renderView, 0, sizeof( renderView ) );
		// these are in virtual 640x480 coordinates, so this always covers the whole window
		renderView.width = SCREEN_WIDTH;
		renderView.height = SCREEN_HEIGHT;
		renderView.fov_x = view.fov;
		renderView.fov_y = RAD2DEG( 2.0f * idMath::ATan( idMath::Tan( DEG2RAD( view.fov ) * 0.5f ) * height / width ) );
		renderView.viewaxis = idAngles( view.pitch, view.yaw, 0.0f ).ToMat3();
		renderView.vieworg.Set( view.origin[0], view.origin[1], view.origin[2] );
		renderView.time = time;
		renderView.viewMode = (viewMode_t)view.mode;
		const bool countsLights = R_FindViewMode( renderView ) == VIEWMODE_LIGHT_COMPLEXITY;
		for ( int i = 0; i < 4; i++ ) {
			renderView.shaderParms[i] = 1.0f;
		}

		renderEntity = *world->GetRenderEntity( anchor );
		renderEntity.origin = renderView.vieworg + renderView.viewaxis[0] * 64.0f;
		world->UpdateEntityDef( anchor, &renderEntity );

		if ( countsLights || ( lighting && HasLights() ) ) {
			if ( cameraLight != -1 ) {
				world->FreeLightDef( cameraLight );
				cameraLight = -1;
			}
		} else {
			renderLight_t light;

			// from the camera, and as bright everywhere, because the level can have any size
			R_InitRenderLight( &light, LIGHT_DIRECTIONAL );
			light.axis = renderView.viewaxis;
			light.noShadows = true;
			light.noSpecular = true;
			if ( cameraLight == -1 ) {
				cameraLight = world->AddLightDef( &light );
			} else {
				world->UpdateLightDef( cameraLight, &light );
			}
		}

		const idDeclEnvironment *environment = NULL;
		for ( int i = 0; i < files[0]->block->NumBlocks(); i++ ) {
			const idDeclBlock &block = files[0]->block->GetBlock( i );
			if ( idStr::Icmp( block.GetType(), "settings" ) == 0 && block.GetString( "environment" )[0] ) {
				environment = static_cast<const idDeclEnvironment *>( declManager->FindType( idDeclEnvironment::DeclType(), block.GetString( "environment" ), false ) );
			}
		}
		world->SetEnvironment( environment );

		// what another level has left, because these are the same for all worlds
		world->DebugClearLines( 0 );
		world->DebugClearPolygons( 0 );
		DrawOverlay( view, showGrid, grid );
		DrawLayers( view );
		if ( rect ) {
			DrawRect( view, rect );
		}

		renderBackend.UseWindow( window );
		glConfig.winWidth = view.width;
		glConfig.winHeight = view.height;
		renderSystem->BeginFrame( width, height );
		world->RenderScene( &renderView );
		statSystem->ShowStats();
		renderSystem->EndFrame( NULL, NULL );
	}
	catch( idException &e ) {
		error = e.error;
		return false;
	}
	lastEnd = Sys_MillisecondsPrecise();
	return true;
}

/*
===============================================================================

	idLevelEngineLocal

===============================================================================
*/

class idLevelEngineLocal : public idLevelEngine {
public:
							idLevelEngineLocal() { error[0] = '\0'; graphicsError[0] = '\0'; }

	virtual bool			StartGraphics( const viewportGraphics_t &graphics );
	virtual const char *	GetGraphicsError() const { return graphicsError; }
	virtual idEngineLevel *	Open( const char *fileName );
	virtual const char *	GetError() const { return error; }
	virtual bool			ShowsStats() const { return !debugOverlay.IsEmpty() || frameProfiler.IsEnabled(); }
	virtual bool			GetViewMode( int index, levelViewMode_t &mode ) const;
	virtual const char *	GetNavigation( int index ) const;
	virtual bool			GetShape( int index, levelShape_t &shape );
	virtual bool			GetEntityKind( const char *entityDef, levelEntityKind_t &kind );
	virtual int				NextEntityDef( int index, levelEntityDef_t &def );

private:
	// an idStr can't outlive the string memory of idLib
	char					error[ MAX_STRING_CHARS ];
	char					graphicsError[ MAX_STRING_CHARS ];
	char					shapeName[ MAX_STRING_CHARS ];
	char					shapeDescription[ MAX_STRING_CHARS ];
};

static idLevelEngineLocal	levelEngineLocal;
idLevelEngine *				levelEngine = &levelEngineLocal;

/*
================
idLevelEngineLocal::StartGraphics
================
*/
bool idLevelEngineLocal::StartGraphics( const viewportGraphics_t &graphics ) {
	// it won't work the second time either
	if ( glConfig.isInitialized || graphicsError[0] != '\0' ) {
		return glConfig.isInitialized;
	}
	GLimp_SetGraphics( graphics );
	try {
		cvarSystem->SetCVarBool( "r_graphicsValidation", graphics.validation );
		cvarSystem->SetCVarString( "r_clear", "0.13 0.14 0.16" );
		renderSystem->InitGraphics();
	}
	catch( idException &e ) {
		idStr::Copynz( graphicsError, e.error, sizeof( graphicsError ) );
		// nothing else depends on it
		editorFatalError = false;
	}
	return glConfig.isInitialized;
}

/*
================
idLevelEngineLocal::Open
================
*/
idEngineLevel *idLevelEngineLocal::Open( const char *fileName ) {
	idEngineLevelLocal *level = new idEngineLevelLocal;

	try {
		if ( level->Open( fileName ) ) {
			return level;
		}
		idStr::Copynz( error, level->GetError(), sizeof( error ) );
		level->Free();
	}
	catch( idException &e ) {
		idStr::Copynz( error, e.error, sizeof( error ) );
	}
	return NULL;
}

/*
================
idLevelEngineLocal::GetViewMode
================
*/
bool idLevelEngineLocal::GetViewMode( int index, levelViewMode_t &mode ) const {
	if ( index < 0 || index >= NUM_VIEWMODES ) {
		return false;
	}
	const viewModeInfo_t &info = R_GetViewModeInfo( (viewMode_t)index );
	mode.name = info.name;
	mode.label = info.label;
	mode.group = info.group;
	mode.description = info.help;
	return true;
}

/*
================
idLevelEngineLocal::GetNavigation
================
*/
const char *idLevelEngineLocal::GetNavigation( int index ) const {
	if ( index < 0 || index >= declManager->GetNumDecls( idDeclNavigation::DeclType() ) ) {
		return NULL;
	}
	return declManager->DeclByIndex( idDeclNavigation::DeclType(), index, false )->GetName();
}

/*
================
idLevelEngineLocal::GetShape
================
*/
bool idLevelEngineLocal::GetShape( int index, levelShape_t &shape ) {
	meshShape_t found;

	if ( !gameEdit->GetMeshShape( index, found ) ) {
		return false;
	}
	idStr::Copynz( shapeName, found.name, sizeof( shapeName ) );
	idStr::Copynz( shapeDescription, found.description, sizeof( shapeDescription ) );
	shape.name = shapeName;
	shape.description = shapeDescription;
	return true;
}

/*
================
idLevelEngineLocal::GetEntityKind
================
*/
bool idLevelEngineLocal::GetEntityKind( const char *entityDef, levelEntityKind_t &kind ) {
	const idDict *dict = gameEdit->FindEntityDefDict( entityDef, false );

	if ( !dict ) {
		return false;
	}
	if ( dict->GetString( "editor_volume" )[0] ) {
		kind = ENTITY_VOLUME;
	} else if ( idStr::Cmp( dict->GetString( "editor_mins" ), "?" ) == 0 && !dict->GetString( "model" )[0] ) {
		kind = ENTITY_MESH;
	} else {
		kind = ENTITY_POINT;
	}
	return true;
}

/*
================
idLevelEngineLocal::NextEntityDef
================
*/
int idLevelEngineLocal::NextEntityDef( int index, levelEntityDef_t &def ) {
	for ( ; index >= 0 && index < declManager->GetNumDecls( idDeclEntityDef::DeclType() ); index++ ) {
		const idDecl *decl = declManager->DeclByIndex( idDeclEntityDef::DeclType(), index, false );
		// others are only values for something, and the world is there already
		if ( decl->IsImplicit() || idStr::Icmp( decl->GetName(), "worldspawn" ) == 0 ) {
			continue;
		}
		const idDict *dict = gameEdit->FindEntityDefDict( decl->GetName(), false );
		if ( !dict || !dict->GetString( "spawnclass" )[0] || !GetEntityKind( decl->GetName(), def.kind ) ) {
			continue;
		}
		def.name = decl->GetName();
		def.description = dict->GetString( "editor_usage" );
		return index + 1;
	}
	return -1;
}
