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
#include "framework/DeclEntityDef.h"
#include "framework/DeclManager.h"
#include "cm/CollisionModel.h"
#include "navigation/NavMesh.h"
#include "renderer/tr_local.h"

#include "tools/editor/LevelEngine_local.h"

/*
===============================================================================

	The engine's side of an open level: showing its collision and navigation.

	Both are made by the same code as in the game, from the text with all changes that
	aren't saved. Nothing is written to the project. In the 3D view a layer is a
	model that can be seen through.

===============================================================================
*/

static const unsigned int	COLOR_COLLISION			= 0x3f8fe0;
static const unsigned int	COLOR_PLAYER_CLIP		= 0xb050e8;
static const unsigned int	COLOR_MONSTER_CLIP		= 0xf08030;		// players can go through it
static const unsigned int	COLOR_OTHER_CLIP		= 0xe0d050;		// only for moving objects, for example
static const unsigned int	COLOR_NAVIGATION		= 0x30c868;

static const int	LAYER_CONTENTS		= CONTENTS_SOLID | CONTENTS_PLAYERCLIP | CONTENTS_MONSTERCLIP | CONTENTS_MOVEABLECLIP | CONTENTS_PROJECTILE;
static const int	MAX_LAYER_AREAS		= 65536;
static const float	NAVIGATION_HEIGHT	= 2.0f;		// over the floor, because the mesh isn't exact
static const float	LAYER_LINE_DISTANCE	= 2048.0f;	// there is a limit for lines

/*
================
idLevelText

The files that are open in the editor. A prefab becomes a level that contains only it
================
*/
class idLevelText : public idMapTextSource {
public:
							idLevelText( const idList<levelFile_t *> &levelFiles ) : files( levelFiles ) {}

	virtual bool GetText( const char *fileName, idStr &text ) {
		idStr levelName = files[0]->name;

		if ( !levelName.CheckExtension( ".level" ) && levelName.SetFileExtension( ".level" ).Icmp( fileName ) == 0 ) {
			text = va( "level {\n\tversion 1\n\tprefab open {\n\t\tsource \"%s\"\n\t}\n}\n", files[0]->name.c_str() );
			return true;
		}
		for ( int i = 0; i < files.Num(); i++ ) {
			if ( files[i]->name.Icmp( fileName ) == 0 ) {
				text = files[i]->text;
				return true;
			}
		}
		return false;
	}

private:
	const idList<levelFile_t *> &	files;
};

/*
================
FindLayerMaterial

One color that can be seen through, and that doesn't need light
================
*/
static const idMaterial *FindLayerMaterial( unsigned int color ) {
	const idStr		name = va( "_editor/layer/%06x", color );
	idMaterial *	material = const_cast<idMaterial *>( static_cast<const idMaterial *>( declManager->FindDeclWithoutParsing( idMaterial::DeclType(), name ) ) );

	if ( material->IsImplicit() || !material->GetTextLength() ) {
		material->SetText( va( "material %s {\n\tnoshadows\n\ttranslucent\n\tpolygonOffset\t2\n\t{\n\t\tblend\tblend\n\t\tmap\t_white\n\t\tcolor\t%f, %f, %f, 0.4\n\t}\n}\n", name.c_str(),
									( ( color >> 16 ) & 255 ) / 255.0f, ( ( color >> 8 ) & 255 ) / 255.0f, ( color & 255 ) / 255.0f ) );
		material->Invalidate();
	}
	return declManager->FindMaterial( name );
}

/*
================
FindKey

The keys of an entity in a level come before those of its entityDef
================
*/
static const char *FindKey( const idDict &args, const idDict *def, const char *key ) {
	const idKeyValue *kv = args.FindKey( key );

	if ( !kv && def ) {
		kv = def->FindKey( key );
	}
	return kv ? kv->GetValue().c_str() : "";
}

/*
================
idEngineLevelLocal::ClearLayer
================
*/
void idEngineLevelLocal::ClearLayer( levelLayer_t &layer ) {
	if ( layer.entity != -1 ) {
		world->FreeEntityDef( layer.entity );
		layer.entity = -1;
	}
	if ( layer.model ) {
		renderModelManager->FreeModel( layer.model );
		layer.model = NULL;
	}
	layer.corners.SetNum( 0, false );
	layer.colors.SetNum( 0, false );
	layer.lines.SetNum( 0, false );
	layer.lineColors.SetNum( 0, false );
}

/*
================
idEngineLevelLocal::AddLayerPolygon

It is convex, and counter-clockwise from the front
================
*/
void idEngineLevelLocal::AddLayerPolygon( levelLayer_t &layer, const idVec3 *points, int num, unsigned int color ) {
	for ( int i = 2; i < num; i++ ) {
		layer.corners.Append( points[0] );
		layer.corners.Append( points[ i - 1 ] );
		layer.corners.Append( points[i] );
		layer.colors.Append( color );
	}
	for ( int i = 0; i < num; i++ ) {
		layer.lines.Append( points[i] );
		layer.lines.Append( points[ ( i + 1 ) % num ] );
		layer.lineColors.Append( color );
	}
}

/*
================
idEngineLevelLocal::AddCollisionModel
================
*/
void idEngineLevelLocal::AddCollisionModel( levelLayer_t &layer, const char *name, const idVec3 &origin, const idMat3 &axis ) {
	idList<cmPolygonInfo_t>	polygons;
	idList<idVec3>			verts, points;

	const cmHandle_t model = collisionModelManager->LoadModel( name, false );
	if ( model < 0 || ( model == 0 && idStr::Icmp( collisionModelManager->GetModelName( 0 ), name ) != 0 ) ) {
		return;
	}
	if ( !collisionModelManager->GetModelPolygons( model, LAYER_CONTENTS, polygons, verts ) ) {
		return;
	}
	for ( int i = 0; i < polygons.Num(); i++ ) {
		const cmPolygonInfo_t &polygon = polygons[i];
		points.SetNum( 0, false );
		for ( int j = 0; j < polygon.numVerts; j++ ) {
			points.Append( verts[ polygon.firstVert + j ] * axis + origin );
		}
		if ( points.Num() < 3 ) {
			continue;
		}
		idVec3 normal( 0.0f, 0.0f, 0.0f );
		for ( int j = 2; j < points.Num(); j++ ) {
			normal += ( points[ j - 1 ] - points[0] ).Cross( points[j] - points[0] );
		}
		if ( normal * ( polygon.normal * axis ) < 0.0f ) {
			for ( int j = 0; j < points.Num() / 2; j++ ) {
				idSwap( points[j], points[ points.Num() - 1 - j ] );
			}
		}
		AddLayerPolygon( layer, points.Ptr(), points.Num(), polygon.contents & CONTENTS_SOLID ? COLOR_COLLISION :
							polygon.contents & CONTENTS_PLAYERCLIP ? COLOR_PLAYER_CLIP :
							polygon.contents & CONTENTS_MONSTERCLIP ? COLOR_MONSTER_CLIP : COLOR_OTHER_CLIP );
	}
}

/*
================
idEngineLevelLocal::MakeCollisionLayer

Everything has the place where it is when the level starts
================
*/
void idEngineLevelLocal::MakeCollisionLayer( const idMapFile &mapFile ) {
	levelLayer_t &layer = layers[ LEVELLAYER_COLLISION ];

	AddCollisionModel( layer, "worldMap", vec3_origin, mat3_identity );
	for ( int i = 1; i < mapFile.GetNumEntities() + mapFile.GetNumModels(); i++ ) {
		const bool			isEntity = ( i < mapFile.GetNumEntities() );
		const idMapEntity *	mapEnt = isEntity ? mapFile.GetEntity( i ) : mapFile.GetModel( i - mapFile.GetNumEntities() );
		const idDict &		args = mapEnt->epairs;
		idStr				model;
		idVec3				origin;
		idMat3				axis;

		if ( isEntity ) {
			const idDeclEntityDef *	decl = static_cast<const idDeclEntityDef *>( declManager->FindType( idDeclEntityDef::DeclType(), args.GetString( "classname" ), false ) );
			const idDict *			def = decl ? &decl->dict : NULL;
			const bool				isStatic = ( idStr::Icmp( FindKey( args, def, "spawnclass" ), "idStaticEntity" ) == 0 );

			if ( !mapEnt->HasGeometry() ) {
				continue;
			}
			if ( isStatic && ( !atoi( FindKey( args, def, "solid" ) ) || atoi( FindKey( args, def, "hide" ) ) || atoi( FindKey( args, def, "noclipmodel" ) ) ) ) {
				continue;
			}
			model = FindKey( args, def, "clipmodel" );
			if ( !model.Length() && mapEnt->GetNumPrimitives() ) {
				model = args.GetString( "name" );
			} else if ( !model.Length() && isStatic ) {
				model = FindKey( args, def, "model" );
			}
		} else if ( args.GetBool( "solid", "1" ) ) {
			model = args.GetString( "clipmodel", args.GetString( "model" ) );
		}
		if ( !model.Length() ) {
			continue;
		}
		args.GetVector( "origin", "0 0 0", origin );
		if ( !args.GetMatrix( "rotation", "1 0 0 0 1 0 0 0 1", axis ) ) {
			axis = idAngles( 0.0f, args.GetFloat( "angle" ), 0.0f ).ToMat3();
		}
		if ( isEntity && mapEnt->GetNumPrimitives() && args.FindKey( "angle" ) && !args.FindKey( "rotation" ) ) {
			// for a door or a platform this is the direction that it moves to
			args.GetMatrix( "prefab_rotation", "1 0 0 0 1 0 0 0 1", axis );
		}
		AddCollisionModel( layer, model, origin, axis );
	}
}

/*
================
idEngineLevelLocal::MakeNavigationLayer
================
*/
bool idEngineLevelLocal::MakeNavigationLayer( const idMapFile &mapFile, const char *type ) {
	levelLayer_t &	layer = layers[ LEVELLAYER_NAVIGATION ];
	idNavMesh *		navMesh = navMeshManager->AllocNavMesh();
	idList<int>		areas;
	idBounds		bounds;

	if ( !navMesh->Init( &mapFile, type, true ) ) {
		navMeshManager->FreeNavMesh( navMesh );
		return false;
	}
	bounds.Clear();
	for ( int i = 0; i < items.Num(); i++ ) {
		idList<idVec3> list;
		GetItemLines( *items[i], list );
		for ( int j = 0; j < list.Num(); j++ ) {
			bounds.AddPoint( list[j] );
		}
	}
	areas.SetNum( MAX_LAYER_AREAS );
	const int num = bounds.IsCleared() ? 0 : navMesh->GetAreas( bounds.Expand( 64.0f ), areas.Ptr(), areas.Num() );
	for ( int i = 0; i < num; i++ ) {
		idVec3		corners[ MAX_NAV_AREA_VERTS ];
		const int	numCorners = navMesh->GetAreaVertices( areas[i], corners );

		if ( numCorners < 3 ) {
			continue;
		}
		for ( int j = 0; j < numCorners; j++ ) {
			corners[j].z += NAVIGATION_HEIGHT;
		}
		if ( ( corners[1] - corners[0] ).Cross( corners[2] - corners[0] ).z < 0.0f ) {
			for ( int j = 0; j < numCorners / 2; j++ ) {
				idSwap( corners[j], corners[ numCorners - 1 - j ] );
			}
		}
		AddLayerPolygon( layer, corners, numCorners, COLOR_NAVIGATION );
	}
	navMeshManager->FreeNavMesh( navMesh );
	return true;
}

/*
================
idEngineLevelLocal::UpdateLayers
================
*/
bool idEngineLevelLocal::UpdateLayers( bool showCollision, const char *navigation, const char *&problem ) {
	const bool	wanted[NUM_LEVELLAYERS] = { showCollision, navigation[0] != '\0' };
	bool		old[NUM_LEVELLAYERS];
	bool		anyOld = false;

	problem = "";
	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		old[i] = wanted[i] && ( !layers[i].isValid || ( i == LEVELLAYER_NAVIGATION && layerNavigation.Icmp( navigation ) != 0 ) );
		anyOld |= old[i];
	}
	if ( !anyOld ) {
		return false;
	}
	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		if ( old[i] ) {
			ClearLayer( layers[i] );
			// not again before the next change, also if it can't be made
			layers[i].isValid = true;
		}
	}
	layerNavigation = navigation;

	try {
		idMapFile	mapFile;
		idLevelText	text( files );

		if ( !mapFile.Parse( files[0]->name, &text ) ) {
			problem = "The level can't be loaded. The console says why.";
			return true;
		}
		collisionModelManager->FreeMap();
		collisionModelManager->LoadMap( &mapFile );
		if ( old[ LEVELLAYER_COLLISION ] ) {
			MakeCollisionLayer( mapFile );
		}
		if ( old[ LEVELLAYER_NAVIGATION ] && !MakeNavigationLayer( mapFile, navigation ) ) {
			problem = "The level has no floor for characters of this size.";
		}
		collisionModelManager->FreeMap();
	}
	catch( idException &e ) {
		error = e.error;
		problem = error.c_str();
	}
	return true;
}

/*
================
idEngineLevelLocal::PlaceLayer

Makes the model when it's drawn for the first time, because that needs the graphics card
================
*/
void idEngineLevelLocal::PlaceLayer( levelLayer_t &layer, bool show ) {
	renderEntity_t		renderEntity;
	idList<idDrawVert>	verts;
	idList<int>			corners;
	idList<unsigned int>	done;

	if ( !show ) {
		if ( layer.entity != -1 ) {
			world->FreeEntityDef( layer.entity );
			layer.entity = -1;
		}
		return;
	}
	if ( layer.entity != -1 || !layer.colors.Num() ) {
		return;
	}
	if ( !layer.model ) {
		layer.model = renderModelManager->AllocModel();
		layer.model->InitEmpty( "_editor_layer" );
		for ( int i = 0; i < layer.colors.Num(); i++ ) {
			const unsigned int color = layer.colors[i];
			if ( done.FindIndex( color ) != -1 ) {
				continue;
			}
			done.Append( color );
			verts.SetNum( 0, false );
			corners.SetNum( 0, false );
			for ( int j = i; j < layer.colors.Num(); j++ ) {
				for ( int k = 0; k < 3 && layer.colors[j] == color; k++ ) {
					idDrawVert vert;
					vert.Clear();
					vert.xyz = layer.corners[ j * 3 + k ];
					vert.normal.Set( 0.0f, 0.0f, 1.0f );
					corners.Append( verts.Append( vert ) );
				}
			}
			AddModelSurface( layer.model, FindLayerMaterial( color ), verts, corners );
		}
		layer.model->FinishSurfaces();
	}
	memset( &renderEntity, 0, sizeof( renderEntity ) );
	renderEntity.hModel = layer.model;
	renderEntity.bounds = layer.model->Bounds( NULL );
	renderEntity.axis.Identity();
	renderEntity.noShadow = true;
	for ( int i = 0; i < 4; i++ ) {
		renderEntity.shaderParms[i] = 1.0f;
	}
	layer.entity = world->AddEntityDef( &renderEntity );
}

/*
================
idEngineLevelLocal::DrawLayers
================
*/
void idEngineLevelLocal::DrawLayers( const levelView_t &view ) {
	const idVec3	eye( view.origin[0], view.origin[1], view.origin[2] );
	const bool		show[NUM_LEVELLAYERS] = { view.showCollision, view.showNavigation };

	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		const levelLayer_t &layer = layers[i];

		PlaceLayer( layers[i], show[i] );
		for ( int j = 0; j < layer.lineColors.Num() && show[i]; j++ ) {
			const idVec3 &start = layer.lines[ j * 2 ];
			const idVec3 &end = layer.lines[ j * 2 + 1 ];
			const unsigned int color = layer.lineColors[j];

			if ( ( start - eye ).LengthSqr() > Square( LAYER_LINE_DISTANCE ) && ( end - eye ).LengthSqr() > Square( LAYER_LINE_DISTANCE ) ) {
				continue;
			}
			world->DebugLine( idVec4( ( ( color >> 16 ) & 255 ) / 255.0f, ( ( color >> 8 ) & 255 ) / 255.0f, ( color & 255 ) / 255.0f, 1.0f ),
								start + ( eye - start ) * 0.004f, end + ( eye - end ) * 0.004f, 0, true );
		}
	}
}

/*
================
idEngineLevelLocal::GetLayerFills

For the flat views
================
*/
void idEngineLevelLocal::GetLayerFills( const levelView_t &view ) {
	const bool	show[NUM_LEVELLAYERS] = { view.showCollision, view.showNavigation };
	idVec3		forward, right, up;
	float		depth;

	ViewAxis( view, forward, right, up );
	for ( int i = 0; i < NUM_LEVELLAYERS; i++ ) {
		const levelLayer_t &layer = layers[i];

		for ( int j = 0; j < layer.colors.Num() && show[i]; j++ ) {
			const idVec3 *corners = &layer.corners[ j * 3 ];

			// only from the front, so everything is there once
			if ( ( corners[1] - corners[0] ).Cross( corners[2] - corners[0] ) * forward >= 0.0f ) {
				continue;
			}
			levelTriangleFill_t &fill = fills.Alloc();
			for ( int k = 0; k < 3; k++ ) {
				idVec2 position;
				ToView( view, corners[k], position, depth );
				fill.x[k] = position.x;
				fill.y[k] = position.y;
			}
			fill.color = layer.colors[j];
		}
	}
}
