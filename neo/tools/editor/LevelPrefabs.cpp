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


#include <algorithm>
#include <vector>

#include "sys/platform.h"
#include "framework/Common.h"
#include "framework/DeclManager.h"
#include "framework/FileSystem.h"
#include "framework/Game.h"
#include "renderer/tr_local.h"

#include "tools/editor/LevelEngine_local.h"

/*
===============================================================================

	The tree of everything in a level, what is changed in one copy of a prefab, and
	prefabs that are made from a part of a level or become one again.

	A path is the keys of the prefabs around something and its own, see
	levelInstance_t and idLevelObject.

===============================================================================
*/

/*
================
idEngineLevelLocal::PrefabFile
================
*/
idStr idEngineLevelLocal::PrefabFile( const idDeclBlock &block ) {
	idStr source = block.GetString( "source" );

	if ( !source.CheckExtension( ".level" ) ) {
		source.SetFileExtension( ".prefab" );
	}
	return source;
}

/*
================
idEngineLevelLocal::PrefabName

The engine only reads prefabs with these letters in their name
================
*/
idStr idEngineLevelLocal::PrefabName( const char *name ) {
	idStr result = name;

	for ( int i = 0; i < result.Length(); i++ ) {
		if ( !idStr::CharIsAlpha( result[i] ) && !idStr::CharIsNumeric( result[i] ) && result[i] != '-' ) {
			result[i] = '_';
		}
	}
	return result;
}

/*
================
idEngineLevelLocal::ApplyEdits

A part of the text as it is after the edits in it
================
*/
idStr idEngineLevelLocal::ApplyEdits( const idStr &text, const idList<levelTextEdit_t> &edits, int start, int end ) {
	std::vector<int>	order;
	idStr				result;
	int					position = start;

	for ( int i = 0; i < edits.Num(); i++ ) {
		if ( edits[i].start >= start && edits[i].end <= end ) {
			order.push_back( i );
		}
	}
	std::stable_sort( order.begin(), order.end(), [&edits]( int a, int b ) { return edits[a].start < edits[b].start; } );
	for ( const int i : order ) {
		result.Append( text.c_str() + position, edits[i].start - position );
		result += edits[i].text;
		position = edits[i].end;
	}
	result.Append( text.c_str() + position, end - position );
	return result;
}

/*
================
idEngineLevelLocal::IsSwitchable
================
*/
bool idEngineLevelLocal::IsSwitchable( const idDeclBlock &prefab ) {
	return prefab.HasKey( "enabled" ) || idStr::Icmp( prefab.GetString( "load" ), "script" ) == 0;
}

/*
================
idEngineLevelLocal::FindNamed

Finds bulb, or post/bulb, which is in the prefab post
================
*/
const idLevelObject *idEngineLevelLocal::FindNamed( int fileNum, const char *name ) {
	idStr first = name;
	const char *slash = strchr( name, '/' );

	if ( slash ) {
		first.CapLength( (int)( slash - name ) );
	}
	const idList<idLevelObject *> &objects = files[ fileNum ]->objects;
	for ( int i = 0; i < objects.Num() && first.Length(); i++ ) {
		const idLevelObject *object = objects[i];
		if ( object->mesh || first.Icmp( object->block->GetName() ) != 0 ) {
			continue;
		}
		if ( !slash ) {
			return object;
		}
		if ( object->type == LEVELOBJECT_PREFAB ) {
			const int source = FindFile( object->source );
			return source != -1 ? FindNamed( source, slash + 1 ) : NULL;
		}
	}
	return NULL;
}

/*
===============================================================================

	Paths

===============================================================================
*/

/*
================
idEngineLevelLocal::ObjectPath
================
*/
idStr idEngineLevelLocal::ObjectPath( int instance, const idLevelObject &object ) const {
	return instances[ instance ].path + object.key;
}

/*
================
idEngineLevelLocal::FindPath
================
*/
bool idEngineLevelLocal::FindPath( const char *path, int &instance, idLevelObject *&object ) const {
	const char *last = strrchr( path, '|' );
	const char *key = last ? last + 1 : path;

	for ( int i = 0; i < instances.Num(); i++ ) {
		if ( instances[i].path.Length() != key - path || idStr::Cmpn( instances[i].path, path, (int)( key - path ) ) != 0 ) {
			continue;
		}
		const idList<idLevelObject *> &objects = files[ instances[i].file ]->objects;
		for ( int j = 0; j < objects.Num(); j++ ) {
			if ( objects[j]->key.Cmp( key ) == 0 ) {
				instance = i;
				object = objects[j];
				return true;
			}
		}
		return false;
	}
	return false;
}

/*
================
idEngineLevelLocal::HasState

A mesh also has the state of the entity that it's in
================
*/
bool idEngineLevelLocal::HasState( const idStrList &paths, int instance, const idLevelObject &object ) const {
	return paths.Num() && ( paths.FindIndex( ObjectPath( instance, object ) ) != -1 || ( object.parent && paths.FindIndex( ObjectPath( instance, *object.parent ) ) != -1 ) );
}

/*
================
idEngineLevelLocal::IsBlocked

If it can't be selected, because it's hidden or locked
================
*/
bool idEngineLevelLocal::IsBlocked( int instance, const idLevelObject &object ) const {
	return instances[ instance ].hidden || instances[ instance ].locked || HasState( hiddenPaths, instance, object ) || HasState( lockedPaths, instance, object );
}

/*
================
idEngineLevelLocal::UpdateStates

After the instances have changed
================
*/
void idEngineLevelLocal::UpdateStates( void ) {
	idList<bool> isAround;		// the open prefab is this one or in it

	for ( int i = 0; i < instances.Num(); i++ ) {
		isAround.Append( false );
	}
	for ( int i = openInstance; i != -1; i = instances[i].parent ) {
		isAround[i] = true;
	}
	for ( int i = 1; i < instances.Num(); i++ ) {
		levelInstance_t &		instance = instances[i];
		const levelInstance_t &	parent = instances[ instance.parent ];

		instance.hidden = parent.hidden || HasState( hiddenPaths, instance.parent, *instance.prefab );
		instance.locked = parent.locked || HasState( lockedPaths, instance.parent, *instance.prefab );
		instance.switchable = parent.switchable != -1 ? parent.switchable : !isAround[i] && IsSwitchable( *instance.prefab->block ) ? i : -1;
	}

	insideObject = NULL;
	if ( insidePath.Length() && ( !FindPath( insidePath, insideInstance, insideObject ) || !instances[ insideInstance ].selectable || IsBlocked( insideInstance, *insideObject ) ) ) {
		ClearInside();
	}
}

/*
================
idEngineLevelLocal::RenamePaths

What had no id before has another key now
================
*/
void idEngineLevelLocal::RenamePaths( const idStr &oldKey, const idStr &newKey ) {
	const auto rename = [&]( idStr &path ) {
		idStr	result;
		int		start = 0;

		while ( start <= path.Length() ) {
			int end = path.Find( '|', start );
			if ( end == -1 ) {
				end = path.Length();
			}
			const idStr key = path.Mid( start, end - start );
			result += start ? "|" : "";
			if ( key.Cmpn( oldKey, oldKey.Length() ) == 0 && ( key.Length() == oldKey.Length() || key[ oldKey.Length() ] == '/' ) ) {
				result += newKey + ( key.c_str() + oldKey.Length() );
			} else {
				result += key;
			}
			start = end + 1;
		}
		path = result;
	};

	if ( !oldKey.Length() ) {
		return;
	}
	for ( int i = 0; i < hiddenPaths.Num(); i++ ) {
		rename( hiddenPaths[i] );
	}
	for ( int i = 0; i < lockedPaths.Num(); i++ ) {
		rename( lockedPaths[i] );
	}
	if ( insidePath.Length() ) {
		rename( insidePath );
	}
}

/*
===============================================================================

	The tree

===============================================================================
*/

/*
================
idEngineLevelLocal::AddTreeItems

The instances are in the same order as the prefabs in the tree
================
*/
void idEngineLevelLocal::AddTreeItems( idLevelTreeVisitor &visitor, int instance, int parent, int &nextInstance, int &numItems ) {
	const idList<idLevelObject *> &	objects = files[ instances[ instance ].file ]->objects;
	const bool						isOpen = instances[ instance ].isOpen;
	int								entityItem = parent;

	for ( int i = 0; i < objects.Num(); i++ ) {
		const idLevelObject &	object = *objects[i];
		const idDeclBlock &		block = *object.block;
		const idStr				path = ObjectPath( instance, object );
		const bool				isPrefab = ( object.type == LEVELOBJECT_PREFAB );
		const int				content = isPrefab && nextInstance < instances.Num() && instances[ nextInstance ].parent == instance && instances[ nextInstance ].prefab == &object ? nextInstance : -1;
		levelTreeItem_t			item;
		idStr					info, name;

		item.flags = 0;
		if ( hiddenPaths.FindIndex( path ) != -1 ) {
			item.flags |= LEVELTREE_HIDDEN;
		}
		if ( lockedPaths.FindIndex( path ) != -1 ) {
			item.flags |= LEVELTREE_LOCKED;
		}
		for ( int j = 0; j < selection.Num() && isOpen; j++ ) {
			if ( selection[j].object == &object ) {
				item.flags |= LEVELTREE_SELECTED;
				break;
			}
		}
		if ( insideObject == &object && insideInstance == instance ) {
			item.flags |= LEVELTREE_SELECTED;
		}

		if ( isPrefab ) {
			info = block.GetString( "source" );
			if ( content == -1 ) {
				item.flags |= LEVELTREE_MISSING;
			} else {
				if ( instances[ content ].isOpen ) {
					item.flags |= LEVELTREE_OPEN | LEVELTREE_ACTIVE;
				} else if ( openPrefabs.FindIndex( objects[i] ) != -1 ) {
					for ( int j = openInstance; j != -1; j = instances[j].parent ) {
						item.flags |= ( j == content ) ? LEVELTREE_OPEN : 0;
					}
				}
				for ( int j = 0; j < block.NumBlocks(); j++ ) {
					const idLevelObject *target = FindNamed( instances[ content ].file, block.GetBlock( j ).GetName() );
					item.flags |= target && target->entity && target->type != LEVELOBJECT_PREFAB ? LEVELTREE_CHANGED : LEVELTREE_MISSING;
				}
			}
			if ( IsSwitchable( block ) ) {
				item.flags |= LEVELTREE_SWITCHABLE;
			}
			if ( !block.GetBool( "enabled", true ) ) {
				item.flags |= LEVELTREE_DISABLED;
			}
		} else if ( object.type == LEVELOBJECT_ENTITY || object.type == LEVELOBJECT_MODEL ) {
			info = block.GetString( object.type == LEVELOBJECT_ENTITY ? "classname" : "model" );
			if ( object.type == LEVELOBJECT_MODEL && block.GetBool( "merge" ) ) {
				item.flags |= LEVELTREE_MERGED;
			}
			name = block.GetName();
			for ( int j = instance; instances[j].prefab && name.Length(); j = instances[j].parent ) {
				const idDeclBlock &prefab = *instances[j].prefab->block;
				for ( int k = 0; k < prefab.NumBlocks(); k++ ) {
					item.flags |= name.Icmp( prefab.GetBlock( k ).GetName() ) == 0 ? LEVELTREE_CHANGED : 0;
				}
				name = idStr( prefab.GetName() ) + "/" + name;
			}
		} else {
			info = object.type == LEVELOBJECT_VOLUME ? block.GetString( "material" ) : object.mesh->GetNumMaterials() ? object.mesh->GetMaterial( 0 ) : "";
			for ( int j = 0; j < block.NumBlocks(); j++ ) {
				if ( idStr::Icmp( block.GetBlock( j ).GetType(), "shape" ) == 0 ) {
					info = block.GetBlock( j ).GetName();
				}
			}
		}

		item.path = path;
		item.parent = object.parent ? entityItem : parent;
		item.type = block.GetType();
		item.name = block.GetName();
		item.info = info;
		visitor.Item( item );
		const int number = numItems++;
		if ( !object.parent ) {
			entityItem = number;
		}
		if ( content != -1 ) {
			nextInstance++;
			AddTreeItems( visitor, content, number, nextInstance, numItems );
		}
	}
}

/*
================
idEngineLevelLocal::GetTree
================
*/
void idEngineLevelLocal::GetTree( idLevelTreeVisitor &visitor ) {
	int nextInstance = 1;
	int numItems = 0;

	AddTreeItems( visitor, 0, -1, nextInstance, numItems );
}

/*
================
idEngineLevelLocal::OpenInstance
================
*/
void idEngineLevelLocal::OpenInstance( int instance ) {
	CancelMove();
	ClearInside();
	selection.SetNum( 0, false );
	if ( instance != openInstance ) {
		StartOverriding( instance != 0 );
	}
	openPrefabs.SetNum( 0, false );
	for ( int i = instance; instances[i].prefab; i = instances[i].parent ) {
		openPrefabs.Insert( instances[i].prefab, 0 );
	}
	Update();
}

/*
================
idEngineLevelLocal::SelectPaths
================
*/
bool idEngineLevelLocal::SelectPaths( const char * const *paths, int num ) {
	idList<levelElement_t>	elements;
	idLevelObject *			object;
	int						instance;
	bool					onlyMeshes = true;
	bool					hasParts = false;

	if ( num == 0 ) {
		SelectNone();
		return true;
	}
	if ( !FindPath( paths[ num - 1 ], instance, object ) ) {
		error = "It isn't in the level anymore.";
		return false;
	}
	if ( IsBlocked( instance, *object ) ) {
		error = "It's hidden or locked. The buttons beside it in the tree change that.";
		return false;
	}

	// out of the open prefabs that it isn't in. The instances stay the same
	int common = openInstance;
	for ( bool isAround = false; !isAround; ) {
		for ( int i = instance; i != -1 && !isAround; i = instances[i].parent ) {
			isAround = ( i == common );
		}
		if ( !isAround ) {
			common = instances[ common ].parent;
		}
	}
	if ( common != openInstance ) {
		OpenInstance( common );
	}

	CancelMove();
	selection.SetNum( 0, false );
	hover.SetNum( 0, false );
	ClearInside();
	if ( instance != openInstance ) {
		mode = SELECT_OBJECTS;
		insidePath = ObjectPath( instance, *object );
		insideInstance = instance;
		insideObject = object;
		return true;
	}

	for ( int i = 0; i < num; i++ ) {
		int place;
		if ( FindPath( paths[i], place, object ) && place == openInstance && !IsBlocked( place, *object ) ) {
			levelElement_t &element = elements.Alloc();
			element.kind = SELECT_OBJECTS;
			element.object = object;
			element.a = element.b = -1;
			onlyMeshes &= ( object->mesh != NULL );
			hasParts |= ( object->parent != NULL );
		}
	}
	// the parts of an entity can only be selected as meshes
	mode = onlyMeshes && ( hasParts || mode == SELECT_MESHES ) ? SELECT_MESHES : SELECT_OBJECTS;
	for ( int i = 0; i < elements.Num(); i++ ) {
		elements[i].kind = mode;
		if ( mode == SELECT_MESHES || !elements[i].object->parent ) {
			selection.Append( elements[i] );
		}
	}
	return true;
}

/*
================
idEngineLevelLocal::OpenPath
================
*/
bool idEngineLevelLocal::OpenPath( const char *path ) {
	const idStr		copy = path;
	const char *	paths[] = { copy };
	idLevelObject *	object;
	int				instance;

	if ( !FindPath( copy, instance, object ) || IsBlocked( instance, *object ) ) {
		return SelectPaths( paths, 1 );
	}
	if ( object->type != LEVELOBJECT_PREFAB ) {
		OpenInstance( instance );
		return SelectPaths( paths, 1 );
	}
	for ( int i = instance + 1; i < instances.Num(); i++ ) {
		if ( instances[i].parent == instance && instances[i].prefab == object ) {
			OpenInstance( i );
			return true;
		}
	}
	error = va( "%s can't be read.", object->source.c_str() );
	return false;
}

/*
================
idEngineLevelLocal::SetTreeState
================
*/
void idEngineLevelLocal::SetTreeState( const char *path, int flag, bool enable ) {
	idStrList &		paths = ( flag == LEVELTREE_HIDDEN ) ? hiddenPaths : lockedPaths;
	const int		index = paths.FindIndex( path );

	CancelMove();
	if ( !enable && index != -1 ) {
		paths.RemoveIndex( index );
	} else if ( enable && index == -1 ) {
		paths.Append( path );
	}
	Update();
	// nothing could be selected in it
	int visible = openInstance;
	for ( int i = openInstance; i != -1; i = instances[i].parent ) {
		if ( instances[i].hidden || instances[i].locked ) {
			visible = instances[i].parent;
		}
	}
	if ( visible != openInstance ) {
		OpenInstance( visible );
	}
}

/*
================
idEngineLevelLocal::HideSelection
================
*/
bool idEngineLevelLocal::HideSelection() {
	idStrList paths;

	if ( insideObject ) {
		paths.Append( insidePath );
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		paths.AddUnique( ObjectPath( openInstance, *selection[i].object ) );
	}
	for ( int i = 0; i < paths.Num(); i++ ) {
		hiddenPaths.AddUnique( paths[i] );
	}
	CancelMove();
	Update();
	return paths.Num() > 0;
}

/*
================
idEngineLevelLocal::ShowAll
================
*/
void idEngineLevelLocal::ShowAll() {
	CancelMove();
	hiddenPaths.Clear();
	Update();
}

/*
===============================================================================

	Something in a prefab that isn't open

===============================================================================
*/

/*
================
idEngineLevelLocal::ClearInside
================
*/
void idEngineLevelLocal::ClearInside( void ) {
	insidePath = "";
	insideInstance = 0;
	insideObject = NULL;
}

/*
================
idEngineLevelLocal::IsInside

If an item is what was selected from outside, or a part of it
================
*/
bool idEngineLevelLocal::IsInside( const levelItem_t &item ) const {
	if ( !insideObject || item.isPreview ) {
		return false;
	}
	if ( insideObject->type != LEVELOBJECT_PREFAB ) {
		return item.instance == insideInstance && ( item.object == insideObject || item.object->parent == insideObject );
	}
	for ( int i = item.instance; i > insideInstance; i = instances[i].parent ) {
		if ( instances[i].prefab == insideObject && instances[i].parent == insideInstance ) {
			return true;
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::OverrideName

What the outermost prefab calls it, or an empty text if it has no name. outermost is the instance of that prefab
================
*/
idStr idEngineLevelLocal::OverrideName( int instance, const idLevelObject &object, int &outermost ) const {
	idStr name = object.block->GetName();

	for ( outermost = instance; instances[ outermost ].parent > 0; outermost = instances[ outermost ].parent ) {
		const char *prefab = instances[ outermost ].prefab->block->GetName();
		name = name.Length() && prefab[0] ? idStr( prefab ) + "/" + name : idStr();
	}
	return name;
}

/*
================
idEngineLevelLocal::GetInside
================
*/
bool idEngineLevelLocal::GetInside( levelInside_t &info ) {
	if ( !insideObject ) {
		return false;
	}
	insideName = insideObject->block->GetName();
	insidePrefab = instances[ insideInstance ].prefab->block->GetName();
	info.type = insideObject->block->GetType();
	info.name = insideName.Length() ? insideName.c_str() : info.type;
	info.prefab = insidePrefab;
	info.text = "";
	info.changed = false;
	return true;
}

/*
===============================================================================

	Changes in one copy

	They are in the file that was opened, so exactly the copy on the screen changes,
	also if it's in several prefabs.

===============================================================================
*/

/*
================
idEngineLevelLocal::StartOverriding

Before another prefab is opened, or all are left, so that nobody changes all of its copies by accident
================
*/
void idEngineLevelLocal::StartOverriding( bool isInside ) {
	overriding = true;
	if ( isInside ) {
		// corners, edges and faces can't be different
		mode = SELECT_OBJECTS;
	}
}

/*
================
idEngineLevelLocal::SetOverriding
================
*/
void idEngineLevelLocal::SetOverriding( bool enable ) {
	CancelMove();
	if ( openInstance == 0 ) {
		return;
	}
	if ( enable ) {
		SetSelectMode( SELECT_OBJECTS );
	}
	overriding = enable;
}

/*
================
idEngineLevelLocal::CanOverride

Also true if the changes aren't for one copy
================
*/
bool idEngineLevelLocal::CanOverride() const {
	int outermost;

	for ( int i = 0; i < selection.Num() && IsOverriding(); i++ ) {
		const idLevelObject &object = *selection[i].object;
		if ( ( object.type != LEVELOBJECT_ENTITY && object.type != LEVELOBJECT_MODEL ) || !OverrideName( openInstance, object, outermost ).Length() ) {
			return false;
		}
	}
	return true;
}

/*
================
idEngineLevelLocal::GetCopy
================
*/
bool idEngineLevelLocal::GetCopy( levelInside_t &info ) {
	idDeclBlock	block;
	idDict		args;
	int			outermost;

	if ( openInstance == 0 || selection.Num() != 1 || selection[0].kind < SELECT_MESHES ) {
		return false;
	}
	const idLevelObject &	object = *selection[0].object;
	const idStr				name = OverrideName( openInstance, object, outermost );
	const idDeclBlock &		prefab = *instances[ outermost ].prefab->block;

	insideName = object.block->GetName();
	insidePrefab = instances[ openInstance ].prefab->block->GetName();
	insideText = "";
	info.changed = false;
	if ( name.Length() && ( object.type == LEVELOBJECT_ENTITY || object.type == LEVELOBJECT_MODEL ) ) {
		block.SetType( "override" );
		block.SetName( name );
		for ( int i = 0; i < prefab.NumBlocks(); i++ ) {
			const idDeclBlock &override = prefab.GetBlock( i );
			for ( int j = 0; j < override.NumValues() && name.Icmp( override.GetName() ) == 0; j++ ) {
				block.SetValue( override.GetValue( j ).key, override.GetValue( j ).value );
				info.changed = true;
			}
		}
		GetOwnKeys( openInstance, object, args, outermost );
		idDeclBlock &values = block.AddBlock( object.block->GetType(), "" );
		for ( int i = 0; i < args.GetNumKeyVals(); i++ ) {
			const idKeyValue *kv = args.GetKeyVal( i );
			if ( kv->GetKey().Icmp( "name" ) != 0 && kv->GetKey().Icmp( "id" ) != 0 ) {
				values.AddValue( kv->GetKey(), kv->GetValue() );
			}
		}
		block.Write( insideText );
	}
	info.type = object.block->GetType();
	info.name = insideName.Length() ? insideName.c_str() : info.type;
	info.prefab = insidePrefab;
	info.text = insideText;
	return true;
}

/*
================
idEngineLevelLocal::ChangeCopy
================
*/
bool idEngineLevelLocal::ChangeCopy( const char *text, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[0];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idDeclBlock				values, block;
	idStr					indent;
	int						outermost;
	bool					found = false;

	CancelMove();
	if ( !IsOverriding() || selection.Num() != 1 || !values.ParseDecl( text, idStr::Length( text ), "override", 1 ) ) {
		return false;
	}
	if ( !CanOverride() ) {
		error = "Only entities and models with a name can be different in one copy.";
		return false;
	}
	const idStr			name = OverrideName( openInstance, *selection[0].object, outermost );
	const idDeclBlock &	prefab = *instances[ outermost ].prefab->block;
	block.SetType( "override" );
	block.SetName( name );
	for ( int i = 0; i < values.NumValues(); i++ ) {
		block.AddValue( values.GetValue( i ).key, values.GetValue( i ).value );
	}

	AddIdEdits( edits, file.text, *file.block, hash, ids );
	LineIndent( file.text, prefab.GetStart(), indent );
	for ( int i = 0; i < prefab.NumBlocks(); i++ ) {
		const idDeclBlock &	old = prefab.GetBlock( i );
		levelTextEdit_t		edit;

		if ( name.Icmp( old.GetName() ) != 0 ) {
			continue;
		}
		if ( found || block.NumValues() == 0 ) {
			AddRemoveEdit( edits, file.text, old.GetStart(), old.GetEnd() );
		} else {
			LineIndent( file.text, old.GetStart(), indent );
			block.Write( edit.text );
			edit.text.StripTrailing( "\n" );
			edit.text.Replace( "\n", "\n" + indent );
			UseLineEnds( edit.text, file.text );
			edit.start = old.GetStart();
			edit.end = old.GetEnd();
			edits.Append( edit );
		}
		found = true;
	}
	if ( !found ) {
		if ( block.NumValues() == 0 ) {
			return false;
		}
		idStr added;
		block.Write( added );
		added.StripTrailing( "\n" );
		added.Replace( "\n", "\n" + indent + "\t" );
		// the closing brace stays in its own line
		AddBlocksEdit( edits, file.text, prefab, indent + "\t" + added + "\n" );
	}
	return VisitEdits( edits, 0, visitor );
}

/*
================
idEngineLevelLocal::AddOverrideEdits

Gives an object other keys in one copy. What needs a new block is added to the text of blocks, which has to be put
into the prefab
================
*/
void idEngineLevelLocal::AddOverrideEdits( idList<levelTextEdit_t> &edits, const idLevelObject &object, const idDict &keys, const idDeclBlock *&prefab, idStr &blocks ) const {
	const levelFile_t &	file = *files[0];
	const idDeclBlock *	existing = NULL;
	idDeclBlock			added;
	idStr				text, indent;
	int					outermost;
	const idStr			name = OverrideName( openInstance, object, outermost );

	prefab = instances[ outermost ].prefab->block;
	for ( int i = 0; i < prefab->NumBlocks(); i++ ) {
		if ( name.Icmp( prefab->GetBlock( i ).GetName() ) == 0 ) {
			existing = &prefab->GetBlock( i );		// the last one counts
		}
	}
	added.SetType( "override" );
	added.SetName( name );
	for ( int i = 0; i < keys.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = keys.GetKeyVal( i );
		if ( existing ) {
			AddValueEdit( edits, file.text, *existing, kv->GetKey(), kv->GetValue() );
		} else {
			added.AddValue( kv->GetKey(), kv->GetValue() );
		}
	}
	if ( added.NumValues() ) {
		LineIndent( file.text, prefab->GetStart(), indent );
		added.Write( text );
		text.StripTrailing( "\n" );
		text.Replace( "\n", "\n" + indent + "\t" );
		blocks += indent + "\t" + text + "\n";
	}
}

/*
================
idEngineLevelLocal::MakeOverrideEdits

After entities and models were moved in one copy. The keys are still relative to the prefab
================
*/
void idEngineLevelLocal::MakeOverrideEdits( idList<levelTextEdit_t> &edits ) const {
	const levelFile_t &	file = *files[0];
	idHashIndex			hash;
	idStrList			ids;
	idStr				blocks;
	const idDeclBlock *	prefab = NULL;

	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < selection.Num(); i++ ) {
		const idLevelObject &	object = *selection[i].object;
		idMapEntity				moved;
		idDict					oldKeys, newKeys;
		idStr					text;

		GetOwnKeys( openInstance, object, oldKeys, -1 );
		const idVec3 oldOrigin = oldKeys.GetVector( "origin" );
		const idVec3 origin = SnapWhole( oldOrigin + ToEntity( object, moveDistance ) );
		moved.epairs = oldKeys;
		moved.Translate( origin - oldOrigin );
		MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
		moved.epairs.Set( "origin", text );

		for ( int j = 0; j < moved.epairs.GetNumKeyVals(); j++ ) {
			const idKeyValue *	kv = moved.epairs.GetKeyVal( j );
			const idKeyValue *	old = oldKeys.FindKey( kv->GetKey() );
			if ( !old || old->GetValue() != kv->GetValue() ) {
				newKeys.Set( kv->GetKey(), kv->GetValue() );
			}
		}
		AddOverrideEdits( edits, object, newKeys, prefab, blocks );
	}
	if ( blocks.Length() ) {
		AddBlocksEdit( edits, file.text, *prefab, blocks );
	}
}

/*
================
idEngineLevelLocal::GetOverride
================
*/
bool idEngineLevelLocal::GetOverride( int index, levelOverride_t &override ) {
	if ( selection.Num() != 1 || selection[0].object->type != LEVELOBJECT_PREFAB || index >= selection[0].object->block->NumBlocks() ) {
		return false;
	}
	const int				source = FindFile( selection[0].object->source );
	const char *			name = selection[0].object->block->GetBlock( index ).GetName();
	const idLevelObject *	object = source != -1 ? FindNamed( source, name ) : NULL;
	override.name = name;
	override.missing = !object || object->type == LEVELOBJECT_PREFAB;
	return true;
}

/*
================
idEngineLevelLocal::ResetOverrides
================
*/
bool idEngineLevelLocal::ResetOverrides( const char *name, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	bool					found = false;

	CancelMove();
	if ( selection.Num() != 1 || selection[0].object->type != LEVELOBJECT_PREFAB ) {
		return false;
	}
	const idDeclBlock &prefab = *selection[0].object->block;
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < prefab.NumBlocks(); i++ ) {
		if ( !name || idStr::Icmp( name, prefab.GetBlock( i ).GetName() ) == 0 ) {
			AddRemoveEdit( edits, file.text, prefab.GetBlock( i ).GetStart(), prefab.GetBlock( i ).GetEnd() );
			found = true;
		}
	}
	return found && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::GetSwitchableBoxes

Around the prefabs that scripts can disable, except for those that are selected
================
*/
void idEngineLevelLocal::GetSwitchableBoxes( idList<idBounds> &boxes ) const {
	idList<int>		found;
	idList<idVec3>	list;

	for ( int i = 0; i < items.Num(); i++ ) {
		const int	switchable = instances[ items[i]->instance ].switchable;
		bool		isSelected = false;

		if ( switchable == -1 ) {
			continue;
		}
		for ( int j = 0; j < selection.Num() && !isSelected; j++ ) {
			isSelected = ( selection[j].object == instances[ switchable ].prefab );
		}
		if ( isSelected ) {
			continue;
		}
		int index = found.FindIndex( switchable );
		if ( index == -1 ) {
			index = found.Append( switchable );
			boxes.Alloc().Clear();
		}
		GetItemLines( *items[i], list );
		for ( int j = 0; j < list.Num(); j++ ) {
			boxes[ index ].AddPoint( list[j] );
		}
	}
	for ( int i = 0; i < boxes.Num(); i++ ) {
		// not in the same place as the surfaces
		boxes[i].ExpandSelf( 1.0f );
	}
}

/*
===============================================================================

	Prefabs from a part of the level, and back

===============================================================================
*/

/*
================
idEngineLevelLocal::MakePrefab
================
*/
bool idEngineLevelLocal::MakePrefab( const char *fileName, float grid, idLevelEditVisitor &visitor ) {
	const int				openFile = instances[ openInstance ].file;
	const levelFile_t &		file = *files[ openFile ];
	std::vector<int>		order;
	idList<levelTextEdit_t>	edits, movedEdits;
	idStrList				names, oldNames, newNames;
	idDeclBlock				parent;
	idStr					source = fileName, base, contents, text, skeleton;
	int						fileNum;

	CancelMove();
	source.BackSlashesToSlashes();
	source.SetFileExtension( ".prefab" );
	if ( ( source.Icmpn( "maps/", 5 ) != 0 && source.Icmpn( "prefabs/", 8 ) != 0 ) || source.Find( ".." ) != -1 ) {
		error = "Prefabs have to be in the folder maps or prefabs of the project.";
		return false;
	}
	for ( int i = 0; i < selection.Num(); i++ ) {
		if ( selection[i].kind < SELECT_MESHES || selection[i].object->parent ) {
			error = "Select whole objects (5) first. Parts of an entity can't be in a prefab without it.";
			return false;
		}
		order.push_back( i );
	}
	if ( selection.Num() == 0 ) {
		error = "Select the objects for the prefab first.";
		return false;
	}
	for ( fileNum = 0; fileNum < files.Num() && files[ fileNum ]->name.Icmp( source ) != 0; fileNum++ ) {
	}
	// after undo there is one without anything in it
	if ( ( fileNum < files.Num() && files[ fileNum ]->objects.Num() ) || fileSystem->ReadFile( source, NULL ) >= 0 ) {
		error = va( "%s already exists.", source.c_str() );
		return false;
	}

	// its origin is on the ground in the middle
	const levelInstance_t &	instance = instances[ openInstance ];
	const idBounds			bounds = GetElementBounds( selection );
	idVec3					origin = vec3_origin;
	if ( !bounds.IsCleared() ) {
		origin = ToFile( idVec3( bounds.GetCenter().x, bounds.GetCenter().y, bounds[0].z ) );
		for ( int i = 0; i < 3; i++ ) {
			origin[i] = grid > 0.0f ? idMath::Rint( origin[i] / grid ) * grid : SnapWhole( origin[i] );
		}
	}

	std::sort( order.begin(), order.end(), [this]( int a, int b ) { return selection[a].object->block->GetStart() < selection[b].object->block->GetStart(); } );
	draggedMeshes.Clear();
	moveDistance = origin * instance.axis * -1.0f;
	MakeMoveEdits( movedEdits );
	moveDistance.Zero();
	for ( const int i : order ) {
		const idDeclBlock &block = *selection[i].object->block;
		contents += "\t" + ApplyEdits( file.text, movedEdits, block.GetStart(), block.GetEnd() ) + "\n";
	}

	source.ExtractFileBase( base );
	base = PrefabName( base );
	skeleton = va( "prefab %s {\n\tversion\t%d\n}\n", base.c_str(), LEVEL_VERSION );
	if ( fileNum == files.Num() ) {
		levelFile_t *added = new levelFile_t;
		added->name = source;
		added->block = NULL;
		files.Append( added );
	}
	if ( !ParseFile( fileNum, skeleton, skeleton.Length() ) ) {
		return false;
	}

	AddNames( *file.block, names );
	const idStr		name = UniqueName( base, names );
	idDeclBlock &	placed = parent.AddBlock( "prefab", name );
	const idStr		id = NewId();
	placed.AddValue( "id", id );
	placed.AddValue( "source", idStr( source ).StripFileExtension() );
	MapFile_AppendFloats( text, origin.ToFloatPtr(), 3 );
	placed.AddValue( "origin", text );
	text = "";
	placed.Write( text, 1 );

	for ( int i = 0; i < selection.Num(); i++ ) {
		const idLevelObject &object = *selection[i].object;
		if ( !object.mesh && object.block->GetName()[0] ) {
			oldNames.Append( object.block->GetName() );
			newNames.Append( name + "/" + object.block->GetName() );
		}
	}
	idHashIndex	hash;
	idStrList	ids;
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	AddReferenceEdits( edits, file.text, *file.block, openFile, oldNames, newNames );
	for ( int i = 0; i < selection.Num(); i++ ) {
		AddRemoveEdit( edits, file.text, selection[i].object->block->GetStart(), selection[i].object->block->GetEnd() );
	}
	AddBlocksEdit( edits, file.text, *file.block, text );
	VisitEdits( edits, openFile, visitor );
	VisitRenames( oldNames, newNames, visitor );

	contents.Replace( "\r\n", "\n" );
	edits.Clear();
	AddBlocksEdit( edits, files[ fileNum ]->text, *files[ fileNum ]->block, contents );
	VisitEdits( edits, fileNum, visitor );

	newIds.Clear();
	newIds.Append( id );
	return true;
}

/*
================
idEngineLevelLocal::AddPlaceEdits

What changes in the text of something in a prefab when it's placed directly instead, with what the prefab overrides
================
*/
void idEngineLevelLocal::AddPlaceEdits( idList<levelTextEdit_t> &edits, const idStr &text, const idLevelObject &object, const idDeclBlock &prefab, const idMat3 &rotation, const idVec3 &translation ) {
	const idDeclBlock &	block = *object.block;
	idStr				value;

	if ( object.type == LEVELOBJECT_MESH ) {
		idMapMesh mesh( *object.mesh );
		mesh.Rotate( rotation );
		mesh.Translate( translation );
		if ( rotation != mat3_identity ) {
			AddValueEdit( edits, text, block, "rotation", MapFile_RotationToString( mesh.GetAxis() ) );
		}
		MapFile_AppendFloats( value, SnapWhole( mesh.GetOrigin() ).ToFloatPtr(), 3 );
		AddValueEdit( edits, text, block, "origin", value );
		return;
	}
	if ( object.type == LEVELOBJECT_VOLUME ) {
		for ( int i = block.FindValue( "side" ); i != -1; i = block.FindValue( "side", i ) ) {
			const declValue_t &	side = block.GetValue( i );
			float				plane[4];
			levelTextEdit_t		edit;

			if ( !MapFile_ParseFloats( side.value, plane, 4 ) ) {
				continue;
			}
			idVec3 normal = idVec3( plane[0], plane[1], plane[2] ) * rotation;
			for ( int j = 0; j < 3; j++ ) {
				const float rounded = idMath::Rint( normal[j] );
				plane[j] = normal[j] = idMath::Fabs( normal[j] - rounded ) < 1e-6f ? rounded : normal[j];
			}
			plane[3] = SnapWhole( plane[3] - normal * translation );
			edit.start = side.valueStart;
			edit.end = side.end;
			MapFile_AppendFloats( edit.text, plane, 4 );
			edits.Append( edit );
		}
		return;
	}

	const idDict &	oldKeys = object.entity->epairs;
	const idStr		name = block.GetName();
	idMapEntity		moved;
	bool			isDoor = false;

	moved.epairs = oldKeys;
	if ( object.type != LEVELOBJECT_PREFAB ) {
		for ( int i = 0; i < prefab.NumBlocks() && name.Length(); i++ ) {
			const idDeclBlock &override = prefab.GetBlock( i );
			for ( int j = 0; j < override.NumValues() && name.Icmp( override.GetName() ) == 0; j++ ) {
				moved.epairs.Set( override.GetValue( j ).key, override.GetValue( j ).value );
			}
		}
		const idDict *def = gameEdit->FindEntityDefDict( moved.epairs.GetString( "classname" ), false );
		isDoor = def && idStr::Icmp( def->GetString( "spawnclass" ), "idDoor" ) == 0;
	}
	moved.Rotate( rotation );
	moved.Translate( translation );
	if ( !isDoor && rotation != mat3_identity ) {
		// only doors still need to know how their direction was turned
		moved.epairs.Delete( "prefab_rotation" );
		moved.epairs.Delete( "angle" );
	}
	if ( moved.epairs.FindKey( "origin" ) ) {
		MapFile_AppendFloats( value, SnapWhole( moved.epairs.GetVector( "origin" ) ).ToFloatPtr(), 3 );
		moved.epairs.Set( "origin", value );
	}
	for ( int i = 0; i < moved.epairs.GetNumKeyVals(); i++ ) {
		const idKeyValue *	kv = moved.epairs.GetKeyVal( i );
		const idKeyValue *	old = oldKeys.FindKey( kv->GetKey() );
		if ( !old || old->GetValue() != kv->GetValue() ) {
			AddValueEdit( edits, text, block, kv->GetKey(), kv->GetValue() );
		}
	}
	const int angle = block.FindValue( "angle" );
	if ( angle != -1 && !moved.epairs.FindKey( "angle" ) ) {
		AddRemoveEdit( edits, text, block.GetValue( angle ).start, block.GetValue( angle ).end );
	}

	// what it changes in this prefab is changed by this one itself now
	for ( int i = 0; i < prefab.NumBlocks() && object.type == LEVELOBJECT_PREFAB; i++ ) {
		const idDeclBlock &	override = prefab.GetBlock( i );
		const idDeclBlock *	existing = NULL;
		const char *		inner = override.GetName() + name.Length() + 1;

		if ( idStr::Icmpn( override.GetName(), name + "/", name.Length() + 1 ) != 0 ) {
			continue;
		}
		for ( int j = 0; j < block.NumBlocks(); j++ ) {
			if ( idStr::Icmp( block.GetBlock( j ).GetName(), inner ) == 0 ) {
				existing = &block.GetBlock( j );
			}
		}
		if ( existing ) {
			for ( int j = 0; j < override.NumValues(); j++ ) {
				AddValueEdit( edits, text, *existing, override.GetValue( j ).key, override.GetValue( j ).value );
			}
			continue;
		}
		idDeclBlock added;
		idStr		addedText;
		added.SetType( "override" );
		added.SetName( inner );
		for ( int j = 0; j < override.NumValues(); j++ ) {
			added.AddValue( override.GetValue( j ).key, override.GetValue( j ).value );
		}
		added.Write( addedText, 2 );
		AddBlocksEdit( edits, text, block, addedText );
	}
}

/*
================
idEngineLevelLocal::Collapse
================
*/
bool idEngineLevelLocal::Collapse( idLevelEditVisitor &visitor ) {
	const int				openFile = instances[ openInstance ].file;
	const levelFile_t &		file = *files[ openFile ];
	idList<levelTextEdit_t>	edits, placeEdits;
	idHashIndex				hash;
	idStrList				ids, results, oldNames, newNames, names;
	idStr					blocks, indent;
	levelTextEdit_t			edit;

	CancelMove();
	if ( selection.Num() != 1 || selection[0].object->type != LEVELOBJECT_PREFAB ) {
		error = "Select one prefab first.";
		return false;
	}
	const idLevelObject &	object = *selection[0].object;
	const idDeclBlock &		prefab = *object.block;
	const int				source = FindFile( object.source );
	if ( source == -1 ) {
		error = va( "%s can't be read.", object.source.c_str() );
		return false;
	}
	const levelFile_t &from = *files[ source ];
	for ( int i = 0; i < from.objects.Num(); i++ ) {
		const idLevelObject &part = *from.objects[i];
		if ( !part.parent ) {
			AddPlaceEdits( placeEdits, from.text, part, prefab, object.axis, object.origin );
			blocks += "\t" + ApplyEdits( from.text, placeEdits, part.block->GetStart(), part.block->GetEnd() ) + "\n";
			names.Append( part.mesh || part.type == LEVELOBJECT_MODEL ? "" : part.block->GetName() );
		}
	}
	if ( names.Num() == 0 ) {
		error = "The prefab is empty.";
		return false;
	}
	if ( !RenewBlocks( blocks, results ) || results.Num() != names.Num() ) {
		error = va( "%s has something in it that can't be copied.", object.source.c_str() );
		return false;
	}

	LineIndent( file.text, prefab.GetStart(), indent );
	for ( int i = 0; i < results.Num(); i++ ) {
		edit.text += ( i ? "\n" + indent : idStr() ) + results[i];
		if ( names[i].Length() ) {
			idDeclBlock block;
			block.ParseDecl( results[i], results[i].Length(), "copy", 1 );
			oldNames.Append( idStr( prefab.GetName() ) + "/" + names[i] );
			newNames.Append( block.GetName() );
		}
	}
	UseLineEnds( edit.text, file.text );
	edit.start = prefab.GetStart();
	edit.end = prefab.GetEnd();
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	AddReferenceEdits( edits, file.text, *file.block, openFile, oldNames, newNames );
	RemoveEditsInside( edits, edit.start, edit.end );
	edits.Append( edit );
	VisitEdits( edits, openFile, visitor );
	VisitRenames( oldNames, newNames, visitor );
	return true;
}
