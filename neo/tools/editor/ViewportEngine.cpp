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
#include "idlib/LangDict.h"
#include "framework/Common.h"
#include "framework/Console.h"
#include "framework/EventLoop.h"
#include "framework/FileSystem.h"
#include "framework/DeclManager.h"
#include "framework/ParallelJobList.h"
#include "renderer/ModelManager.h"
#include "renderer/RenderSystem.h"
#include "renderer/RenderWorld.h"
#include "renderer/tr_local.h"
#include "sys/sys_sdl.h"
#include "tools/compilers/compiler_public.h"

#include "tools/editor/ViewportEngine.h"
#include "tools/editor/glimp_host.h"

typedef struct sceneObject_s {
	const char *			name;
	qhandle_t				handle;
	renderEntity_t			entity;
} sceneObject_t;

class idViewportEngineLocal : public idViewportEngine {
public:
							idViewportEngineLocal();

	virtual bool			Init( idViewportHost *host, const char *basePath, const char *savePath );
	virtual void			Shutdown();
	virtual void			RenderView( const viewportCamera_t &camera, int width, int height, int time );
	virtual const char *	Select( const viewportCamera_t &camera, int width, int height, float x, float y );
	virtual void			SetLight( float red, float green, float blue, float radius );
	virtual void			SetShadows( bool enable );
	virtual const char *	GetVendor() const { return glConfig.vendor_string; }
	virtual const char *	GetRenderer() const { return glConfig.renderer_string; }
	virtual const char *	GetVersion() const { return glConfig.version_string; }

private:
	idRenderWorld *			world;
	idList<sceneObject_t>	objects;
	int						selected;			// index into objects or -1
	int						spinning;			// index into objects
	renderLight_t			light;
	qhandle_t				lightHandle;

	void					InitSystems( const char *basePath, const char *savePath );
	void					BuildScene();
	void					AddObject( const char *name, idRenderModel *model, const idVec3 &origin, float yaw );
	void					SetupView( const viewportCamera_t &camera, int width, int height, renderView_t &view ) const;
};

static idViewportEngineLocal	viewportEngineLocal;
idViewportEngine *				viewportEngine = &viewportEngineLocal;

/*
===============================================================================

	Procedural models

===============================================================================
*/

/*
================
FinishModel
================
*/
static idRenderModel *FinishModel( const char *name, const char *material, const idList<idDrawVert> &verts, const idList<int> &indexes ) {
	idRenderModel *	model = renderModelManager->AllocModel();
	modelSurface_t	surf;

	model->InitEmpty( name );

	surf.id = 0;
	surf.shader = declManager->FindMaterial( material );
	surf.geometry = model->AllocSurfaceTriangles( verts.Num(), indexes.Num() );
	surf.geometry->numVerts = verts.Num();
	surf.geometry->numIndexes = indexes.Num();
	surf.geometry->generateNormals = true;
	for ( int i = 0; i < verts.Num(); i++ ) {
		surf.geometry->verts[i] = verts[i];
	}
	for ( int i = 0; i < indexes.Num(); i++ ) {
		surf.geometry->indexes[i] = indexes[i];
	}

	model->AddSurface( surf );
	model->FinishSurfaces();
	renderModelManager->AddModel( model );
	return model;
}

/*
================
AddQuad

The corners must be clockwise when seen from the front
================
*/
static void AddQuad( idList<idDrawVert> &verts, idList<int> &indexes, const idVec3 corners[4], float textureScale ) {
	static const int	order[6] = { 0, 1, 2, 0, 2, 3 };
	const int			base = verts.Num();
	const float			width = ( corners[1] - corners[0] ).Length() * textureScale;
	const float			height = ( corners[3] - corners[0] ).Length() * textureScale;

	for ( int i = 0; i < 4; i++ ) {
		idDrawVert v;
		v.Clear();
		v.xyz = corners[i];
		v.st[0] = ( i == 1 || i == 2 ) ? width : 0.0f;
		v.st[1] = ( i >= 2 ) ? height : 0.0f;
		v.color[0] = v.color[1] = v.color[2] = v.color[3] = 255;
		verts.Append( v );
	}
	for ( int i = 0; i < 6; i++ ) {
		indexes.Append( base + order[i] );
	}
}

/*
================
CreateBox

The origin is in the middle of the bottom
================
*/
static idRenderModel *CreateBox( const char *name, const char *material, const idVec3 &size ) {
	idList<idDrawVert>	verts;
	idList<int>			indexes;
	const float			x = size.x * 0.5f;
	const float			y = size.y * 0.5f;
	const float			z = size.z;

	const idVec3 sides[6][4] = {
		{ idVec3( -x, -y, z ), idVec3( -x, y, z ), idVec3( x, y, z ), idVec3( x, -y, z ) },		// top
		{ idVec3( -x, -y, 0 ), idVec3( x, -y, 0 ), idVec3( x, y, 0 ), idVec3( -x, y, 0 ) },		// bottom
		{ idVec3( x, -y, 0 ), idVec3( x, -y, z ), idVec3( x, y, z ), idVec3( x, y, 0 ) },
		{ idVec3( -x, y, 0 ), idVec3( -x, y, z ), idVec3( -x, -y, z ), idVec3( -x, -y, 0 ) },
		{ idVec3( x, y, 0 ), idVec3( x, y, z ), idVec3( -x, y, z ), idVec3( -x, y, 0 ) },
		{ idVec3( -x, -y, 0 ), idVec3( -x, -y, z ), idVec3( x, -y, z ), idVec3( x, -y, 0 ) }
	};
	for ( int i = 0; i < 6; i++ ) {
		AddQuad( verts, indexes, sides[i], 1.0f / 64.0f );
	}
	return FinishModel( name, material, verts, indexes );
}

/*
================
CreateFloor

A flat box like CreateBox(), but made of tiles. The software renderer of macOS, which virtual machines
use, sometimes leaves out parts of very large triangles that pass the camera.
================
*/
static idRenderModel *CreateFloor( const char *name, const char *material, int tiles, float tileSize, float z ) {
	idList<idDrawVert>	verts;
	idList<int>			indexes;
	const float			start = tiles * tileSize * -0.5f;

	for ( int i = 0; i < tiles; i++ ) {
		// the position across the tiles is the same for all sides, so that their edges meet
		const float a = start + i * tileSize;
		const float b = a + tileSize;
		const idVec3 sides[4][4] = {
			{ idVec3( -start, a, 0 ), idVec3( -start, a, z ), idVec3( -start, b, z ), idVec3( -start, b, 0 ) },
			{ idVec3( start, b, 0 ), idVec3( start, b, z ), idVec3( start, a, z ), idVec3( start, a, 0 ) },
			{ idVec3( b, -start, 0 ), idVec3( b, -start, z ), idVec3( a, -start, z ), idVec3( a, -start, 0 ) },
			{ idVec3( a, start, 0 ), idVec3( a, start, z ), idVec3( b, start, z ), idVec3( b, start, 0 ) }
		};
		for ( int j = 0; j < 4; j++ ) {
			AddQuad( verts, indexes, sides[j], 1.0f / 64.0f );
		}
		for ( int j = 0; j < tiles; j++ ) {
			const float c = start + j * tileSize;
			const float d = c + tileSize;
			const idVec3 top[4] = { idVec3( a, c, z ), idVec3( a, d, z ), idVec3( b, d, z ), idVec3( b, c, z ) };
			const idVec3 bottom[4] = { idVec3( a, c, 0 ), idVec3( b, c, 0 ), idVec3( b, d, 0 ), idVec3( a, d, 0 ) };
			AddQuad( verts, indexes, top, 1.0f / 64.0f );
			AddQuad( verts, indexes, bottom, 1.0f / 64.0f );
		}
	}
	return FinishModel( name, material, verts, indexes );
}

/*
================
CreateTorus

Stands upright, the origin is in the middle
================
*/
static idRenderModel *CreateTorus( const char *name, const char *material, float radius, float thickness ) {
	const int			RING = 48;
	const int			TUBE = 24;
	idList<idDrawVert>	verts;
	idList<int>			indexes;

	for ( int i = 0; i <= RING; i++ ) {
		const float a = idMath::TWO_PI * ( i % RING ) / RING;
		const idVec3 outward( idMath::Cos( a ), 0.0f, idMath::Sin( a ) );
		for ( int j = 0; j <= TUBE; j++ ) {
			const float b = idMath::TWO_PI * ( j % TUBE ) / TUBE;
			idDrawVert v;
			v.Clear();
			v.xyz = outward * ( radius + thickness * idMath::Cos( b ) );
			v.xyz.y = thickness * idMath::Sin( b );
			v.st.Set( (float)i / RING * 8.0f, (float)j / TUBE * 2.0f );
			v.color[0] = v.color[1] = v.color[2] = v.color[3] = 255;
			verts.Append( v );
		}
	}
	for ( int i = 0; i < RING; i++ ) {
		for ( int j = 0; j < TUBE; j++ ) {
			const int a = i * ( TUBE + 1 ) + j;
			const int b = a + TUBE + 1;
			indexes.Append( a );
			indexes.Append( a + 1 );
			indexes.Append( b );
			indexes.Append( b );
			indexes.Append( a + 1 );
			indexes.Append( b + 1 );
		}
	}
	return FinishModel( name, material, verts, indexes );
}

/*
===============================================================================

	idViewportEngineLocal

===============================================================================
*/

/*
================
idViewportEngineLocal::idViewportEngineLocal
================
*/
idViewportEngineLocal::idViewportEngineLocal() {
	world = NULL;
	selected = -1;
	spinning = -1;
	lightHandle = -1;
	memset( &light, 0, sizeof( light ) );
}

/*
================
idViewportEngineLocal::InitSystems

The parts of idCommonLocal::Init() and InitGame() that rendering needs. Those can't be used
themselves, because they also load the game library, start a session and open an SDL window.
================
*/
void idViewportEngineLocal::InitSystems( const char *basePath, const char *savePath ) {
	// SDL only provides threads and timers here. If its video part was started too, it would
	// compete with Qt for the application's events, especially on macOS.
	SDL_Init( 0 );
	Sys_InitThreads();

	idLib::sys			= sys;
	idLib::common		= common;
	idLib::cvarSystem	= cvarSystem;
	idLib::fileSystem	= fileSystem;
	idLib::Init();

	cmdSystem->Init();
	cvarSystem->Init();
	idCVar::RegisterStaticVars();

	cvarSystem->SetCVarString( "fs_basepath", basePath );
	cvarSystem->SetCVarString( "fs_savepath", savePath );
	cvarSystem->SetCVarString( "fs_configpath", savePath );
	cvarSystem->SetCVarBool( "s_noSound", true );
	cvarSystem->SetCVarBool( "r_fullscreen", false );
	cvarSystem->SetCVarBool( "r_gammaInShader", true );
	cvarSystem->SetCVarInteger( "r_multiSamples", 0 );
	cvarSystem->SetCVarString( "r_clear", "0.13 0.14 0.16" );
#ifdef _WIN32
	cvarSystem->SetCVarBool( "win_outputEditString", false );	// the early console window is never created
#endif

	idSIMD::InitProcessor( "doom", false );
	parallelJobManager->Init();

	console->Init();
	fileSystem->Init();
	declManager->Init();
	MapCompiler_Init();
	renderSystem->Init();
	eventLoop->Init();
	renderSystem->InitOpenGL();
}

/*
================
idViewportEngineLocal::Init
================
*/
bool idViewportEngineLocal::Init( idViewportHost *host, const char *basePath, const char *savePath ) {
	GLimp_SetHost( host );

	try {
		InitSystems( basePath, savePath );
		if ( !renderSystem->IsOpenGLRunning() || !glConfig.allowARB2Path ) {
			common->Printf( "The renderer can't use this OpenGL context\n" );
			return false;
		}
		BuildScene();
	}
	catch( idException &e ) {
		common->Printf( "Couldn't start the engine: %s\n", e.error );
		return false;
	}
	return true;
}

/*
================
idViewportEngineLocal::Shutdown
================
*/
void idViewportEngineLocal::Shutdown() {
	if ( world ) {
		renderSystem->FreeRenderWorld( world );
		world = NULL;
	}
	objects.Clear();

	renderSystem->Shutdown();
	eventLoop->Shutdown();
	declManager->Shutdown();
	fileSystem->Shutdown( false );
	console->Shutdown();
	parallelJobManager->Shutdown();
	cvarSystem->Shutdown();
	cmdSystem->Shutdown();
	idLib::ShutDown();
	Sys_ShutdownThreads();
	SDL_Quit();
	GLimp_SetHost( NULL );
}

/*
================
idViewportEngineLocal::AddObject
================
*/
void idViewportEngineLocal::AddObject( const char *name, idRenderModel *model, const idVec3 &origin, float yaw ) {
	sceneObject_t object;

	memset( &object.entity, 0, sizeof( object.entity ) );
	object.name = name;
	object.entity.hModel = model;
	object.entity.bounds = model->Bounds( NULL );
	object.entity.origin = origin;
	object.entity.axis = idAngles( 0.0f, yaw, 0.0f ).ToMat3();
	object.entity.entityNum = objects.Num();
	object.entity.shaderParms[SHADERPARM_RED] = 1.0f;
	object.entity.shaderParms[SHADERPARM_GREEN] = 1.0f;
	object.entity.shaderParms[SHADERPARM_BLUE] = 1.0f;
	object.entity.shaderParms[SHADERPARM_ALPHA] = 1.0f;
	object.handle = world->AddEntityDef( &object.entity );
	objects.Append( object );
}

/*
================
idViewportEngineLocal::BuildScene
================
*/
void idViewportEngineLocal::BuildScene() {
	world = renderSystem->AllocRenderWorld();
	world->InitFromMap( NULL );

	idRenderModel *crate = CreateBox( "_viewport_crate", "viewport/orange", idVec3( 64, 64, 64 ) );

	AddObject( "floor", CreateFloor( "_viewport_floor", "viewport/grid", 8, 128.0f, 8.0f ), idVec3( 0, 0, -8 ), 0.0f );
	AddObject( "crate 1", crate, idVec3( 130, -120, 0 ), 20.0f );
	AddObject( "crate 2", crate, idVec3( 170, -40, 0 ), -10.0f );
	AddObject( "crate 3", crate, idVec3( 148, -84, 64 ), 35.0f );
	AddObject( "pillar 1", CreateBox( "_viewport_pillar1", "viewport/blue", idVec3( 40, 40, 200 ) ), idVec3( -160, 150, 0 ), 0.0f );
	AddObject( "pillar 2", CreateBox( "_viewport_pillar2", "viewport/blue", idVec3( 40, 40, 130 ) ), idVec3( -190, -110, 0 ), 0.0f );
	AddObject( "ring", CreateTorus( "_viewport_ring", "viewport/green", 56.0f, 18.0f ), idVec3( 0, 0, 90 ), 0.0f );
	spinning = objects.Num() - 1;

	light.axis = mat3_identity;
	light.origin.Set( -60.0f, -150.0f, 260.0f );
	light.pointLight = true;
	light.lightRadius.Set( 600.0f, 600.0f, 600.0f );
	light.shader = declManager->FindMaterial( "lights/defaultPointLight" );
	light.shaderParms[SHADERPARM_RED] = 1.0f;
	light.shaderParms[SHADERPARM_GREEN] = 1.0f;
	light.shaderParms[SHADERPARM_BLUE] = 1.0f;
	light.shaderParms[SHADERPARM_ALPHA] = 1.0f;
	lightHandle = world->AddLightDef( &light );
}

/*
================
idViewportEngineLocal::SetLight
================
*/
void idViewportEngineLocal::SetLight( float red, float green, float blue, float radius ) {
	light.shaderParms[SHADERPARM_RED] = red;
	light.shaderParms[SHADERPARM_GREEN] = green;
	light.shaderParms[SHADERPARM_BLUE] = blue;
	light.lightRadius.Set( radius, radius, radius );
	world->UpdateLightDef( lightHandle, &light );
}

/*
================
idViewportEngineLocal::SetShadows
================
*/
void idViewportEngineLocal::SetShadows( bool enable ) {
	cvarSystem->SetCVarBool( "r_shadows", enable );
}

/*
================
idViewportEngineLocal::SetupView
================
*/
void idViewportEngineLocal::SetupView( const viewportCamera_t &camera, int width, int height, renderView_t &view ) const {
	memset( &view, 0, sizeof( view ) );

	// these are in virtual 640x480 coordinates, so this always covers the whole window
	view.width = SCREEN_WIDTH;
	view.height = SCREEN_HEIGHT;
	view.fov_x = camera.fov;
	view.fov_y = RAD2DEG( 2.0f * idMath::ATan( idMath::Tan( DEG2RAD( camera.fov ) * 0.5f ) * height / width ) );
	view.viewaxis = idAngles( camera.pitch, camera.yaw, 0.0f ).ToMat3();
	view.vieworg = idVec3( camera.target[0], camera.target[1], camera.target[2] ) - view.viewaxis[0] * camera.distance;
	for ( int i = 0; i < 4; i++ ) {
		view.shaderParms[i] = 1.0f;
	}
}

/*
================
idViewportEngineLocal::RenderView
================
*/
void idViewportEngineLocal::RenderView( const viewportCamera_t &camera, int width, int height, int time ) {
	renderView_t view;

	if ( !world || width <= 0 || height <= 0 ) {
		return;
	}

	try {
		sceneObject_t &ring = objects[spinning];
		ring.entity.axis = idAngles( 0.0f, time * 0.03f, 0.0f ).ToMat3();
		world->UpdateEntityDef( ring.handle, &ring.entity );

		SetupView( camera, width, height, view );
		view.time = time;

		if ( selected >= 0 ) {
			const sceneObject_t &object = objects[selected];
			world->DebugBox( colorYellow, idBox( object.entity.bounds.Expand( 1.0f ), object.entity.origin, object.entity.axis ) );
		}

		renderSystem->BeginFrame( width, height );
		world->RenderScene( &view );
		renderSystem->EndFrame( NULL, NULL );

		world->DebugClearLines( time );
	}
	catch( idException &e ) {
		common->Printf( "RenderView: %s\n", e.error );
	}
}

/*
================
idViewportEngineLocal::Select
================
*/
const char *idViewportEngineLocal::Select( const viewportCamera_t &camera, int width, int height, float x, float y ) {
	renderView_t	view;
	modelTrace_t	trace;
	float			nearest = 1.0f;

	SetupView( camera, width, height, view );

	const float right = ( x * 2.0f - 1.0f ) * idMath::Tan( DEG2RAD( view.fov_x ) * 0.5f );
	const float down = ( y * 2.0f - 1.0f ) * idMath::Tan( DEG2RAD( view.fov_y ) * 0.5f );
	const idVec3 dir = view.viewaxis[0] - view.viewaxis[1] * right - view.viewaxis[2] * down;
	const idVec3 end = view.vieworg + dir * 8192.0f;

	selected = -1;
	for ( int i = 0; i < objects.Num(); i++ ) {
		if ( world->ModelTrace( trace, objects[i].handle, view.vieworg, end, 0.0f ) && trace.fraction < nearest ) {
			nearest = trace.fraction;
			selected = i;
		}
	}
	return selected >= 0 ? objects[selected].name : NULL;
}
