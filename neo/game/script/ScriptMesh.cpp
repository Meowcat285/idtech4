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
#include "idlib/DeclBlock.h"
#include "idlib/MapFile.h"

#include <angelscript.h>
#include <scriptarray/scriptarray.h>

#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Shapes for the map editor

	A script class that inherits from idMeshShape makes the mesh of a shape. The
	editor lists these classes in its create tool, and the fields are the settings:

		[shape "a pyramid with four sides"]
		class PyramidShape : idMeshShape {
			[field "how much of the top is cut off" min 0 max 1]
			float	cut = 0;

			void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {

	The shape fills a box from 0 0 0 to the size. If the class has the variables up
	and turn, the box that the function sees is turned by them, so that it can always
	build upwards. See base/script/MeshShapes.as.

	The object with the mesh is only valid during the call.

===============================================================================
*/

const int	MAX_SHAPE_FACES			= 4096;
const int	MAX_SHAPE_SIDES			= 256;

class idScriptMeshBuilder {
public:
	idMapMesh *				mesh;				// NULL if no shape is built at the moment
	idStr					defaultMaterial;
	idStr					material;
	idVec3					size;				// of the box in the space of the function
	int						up;					// the axis of the mesh that is Z for the function
	bool					down;
	int						turns;				// quarters around it

							idScriptMeshBuilder( void ) { mesh = NULL; }

	void					Begin( idMapMesh &newMesh, const idVec3 &meshSize, const char *newMaterial, const char *upName, int angle );
	void					End( void ) { mesh = NULL; }
	void					AddFace( const idList<idVec3> &points );

private:
	idVec3					ToMesh( const idVec3 &point ) const;
};

static idScriptMeshBuilder	meshBuilder;

/*
================
idScriptMeshBuilder::Begin
================
*/
void idScriptMeshBuilder::Begin( idMapMesh &newMesh, const idVec3 &meshSize, const char *newMaterial, const char *upName, int angle ) {
	mesh = &newMesh;
	defaultMaterial = newMaterial;
	material = newMaterial;
	down = ( upName[0] == '-' );
	up = tolower( upName[ down ? 1 : 0 ] ) == 'x' ? 0 : tolower( upName[ down ? 1 : 0 ] ) == 'y' ? 1 : 2;
	turns = ( angle / 90 ) & 3;
	size.Set( meshSize[( up + 1 ) % 3], meshSize[( up + 2 ) % 3], meshSize[up] );
	if ( turns & 1 ) {
		idSwap( size.x, size.y );
	}
}

/*
================
idScriptMeshBuilder::ToMesh

Only turns it, so the faces keep their front
================
*/
idVec3 idScriptMeshBuilder::ToMesh( const idVec3 &point ) const {
	idVec3 box = size;
	idVec3 p = point;
	idVec3 result;

	for ( int i = 0; i < turns; i++ ) {
		p.Set( box.y - p.y, p.x, p.z );
		idSwap( box.x, box.y );
	}
	if ( down ) {
		p.y = box.y - p.y;
		p.z = box.z - p.z;
	}
	result[( up + 1 ) % 3] = p.x;
	result[( up + 2 ) % 3] = p.y;
	result[up] = p.z;
	return result;
}

/*
================
idScriptMeshBuilder::AddFace
================
*/
void idScriptMeshBuilder::AddFace( const idList<idVec3> &points ) {
	idList<idVec3> turned;

	if ( mesh->GetNumFaces() >= MAX_SHAPE_FACES ) {
		throw idScriptException( va( "the shape has more than %d faces", MAX_SHAPE_FACES ) );
	}
	for ( int i = 0; i < points.Num(); i++ ) {
		if ( !( idMath::Fabs( points[i].x ) < 65536.0f && idMath::Fabs( points[i].y ) < 65536.0f && idMath::Fabs( points[i].z ) < 65536.0f ) ) {
			throw idScriptException( "a corner is too far away" );
		}
		turned.Append( ToMesh( points[i] ) );
	}
	mesh->AddFace( turned.Ptr(), turned.Num(), material );
}

/*
================
NeedMesh
================
*/
static idMapMesh &NeedMesh( const idScriptMeshBuilder &self ) {
	if ( !self.mesh ) {
		throw idScriptException( "an idMeshBuilder can only be used while the Build function of a shape runs" );
	}
	return *self.mesh;
}

/*
================
GetPoints
================
*/
static void GetPoints( const SCRIPT_ARRAY( idVec3 ) &points, idList<idVec3> &list ) {
	for ( asUINT i = 0; i < points.GetSize(); i++ ) {
		list.Append( *static_cast<const idVec3 *>( points.At( i ) ) );
	}
	if ( list.Num() < 3 ) {
		throw idScriptException( "at least three points are needed" );
	}
}

SCRIPT_REFERENCE_TYPE( idScriptMeshBuilder, idMeshBuilder )

/*
================
SetMaterial

For the faces that follow. An empty name is the one that is chosen in the editor
================
*/
SCRIPT_METHOD( void, idMeshBuilder, SetMaterial, ( idScriptMeshBuilder &self, const idStr &name ) ) {
	NeedMesh( self );
	self.material = name.Length() ? name : self.defaultMaterial;
}

/*
================
AddFace

The points are counter-clockwise from the front
================
*/
SCRIPT_METHOD( void, idMeshBuilder, AddFace, ( idScriptMeshBuilder &self, const SCRIPT_ARRAY( idVec3 ) &points ) ) {
	idList<idVec3> list;

	NeedMesh( self );
	GetPoints( points, list );
	self.AddFace( list );
}

/*
================
Extrude

Makes something solid from a flat outline. It doesn't matter in which direction the outline goes around
================
*/
SCRIPT_METHOD( void, idMeshBuilder, Extrude, ( idScriptMeshBuilder &self, const SCRIPT_ARRAY( idVec3 ) &outline, const idVec3 &direction ) ) {
	idList<idVec3>	bottom, top, side;
	idVec3			normal = vec3_origin;

	NeedMesh( self );
	GetPoints( outline, bottom );
	const int num = bottom.Num();
	for ( int i = 1; i < num - 1; i++ ) {
		normal += ( bottom[i] - bottom[0] ).Cross( bottom[i + 1] - bottom[0] );
	}
	if ( normal * direction > 0.0f ) {
		// the front of the bottom is on the other side
		for ( int i = 0; i < num / 2; i++ ) {
			idSwap( bottom[i], bottom[num - 1 - i] );
		}
	}
	for ( int i = 0; i < num; i++ ) {
		top.Append( bottom[num - 1 - i] + direction );
	}
	self.AddFace( bottom );
	self.AddFace( top );
	side.SetNum( 4 );
	for ( int i = 0; i < num; i++ ) {
		side[0] = bottom[( i + 1 ) % num];
		side[1] = bottom[i];
		side[2] = side[1] + direction;
		side[3] = side[0] + direction;
		self.AddFace( side );
	}
}

/*
================
Revolve

Turns an outline around a vertical axis. The X of its points is the distance from the axis and Z is the height, both are
multiplied by the scale. It goes around counter-clockwise if X points to the right and Z up
================
*/
SCRIPT_METHOD( void, idMeshBuilder, Revolve, ( idScriptMeshBuilder &self, const SCRIPT_ARRAY( idVec3 ) &outline, const idVec3 &center, const idVec3 &scale, int sides,
				float startAngle DEFAULT( 0 ), float arc DEFAULT( 360 ) ) ) {
	idList<idVec3>	profile, face;
	idList<idVec2>	directions;

	NeedMesh( self );
	GetPoints( outline, profile );
	if ( sides < ( arc < 360.0f ? 1 : 3 ) || sides > MAX_SHAPE_SIDES ) {
		throw idScriptException( va( "%d sides aren't possible, the most are %d", sides, MAX_SHAPE_SIDES ) );
	}
	if ( arc <= 0.0f || arc > 360.0f ) {
		throw idScriptException( "the arc has to be between 0 and 360 degrees" );
	}
	const bool closed = ( arc == 360.0f );
	for ( int i = 0; i <= sides; i++ ) {
		// with doubles, so that quarters are exact and the end meets the start
		const double angle = DEG2RAD( (double)startAngle + (double)arc * ( closed ? i % sides : i ) / sides );
		directions.Append( idVec2( (float)cos( angle ), (float)sin( angle ) ) );
	}

	const auto position = [&]( const idVec3 &point, int side ) {
		return center + idVec3( point.x * scale.x * directions[side].x, point.x * scale.y * directions[side].y, point.z * scale.z );
	};
	for ( int i = 0; i < profile.Num(); i++ ) {
		const idVec3 &a = profile[i];
		const idVec3 &b = profile[( i + 1 ) % profile.Num()];

		if ( a.z == b.z && ( a.x == 0.0f || b.x == 0.0f ) ) {
			// one round face
			face.SetNum( 0, false );
			for ( int j = 0; j < sides + ( closed ? 0 : 1 ); j++ ) {
				face.Append( a.x == 0.0f ? position( b, sides - j ) : position( a, j ) );
			}
			if ( !closed ) {
				face.Append( position( a.x == 0.0f ? a : b, 0 ) );
			}
			self.AddFace( face );
			continue;
		}
		face.SetNum( 4, false );
		for ( int j = 0; j < sides; j++ ) {
			face[0] = position( a, j );
			face[1] = position( a, j + 1 );
			face[2] = position( b, j + 1 );
			face[3] = position( b, j );
			self.AddFace( face );
		}
	}
	if ( !closed ) {
		face.SetNum( profile.Num(), false );
		for ( int i = 0; i < profile.Num(); i++ ) {
			face[i] = position( profile[i], 0 );
		}
		self.AddFace( face );
		for ( int i = 0; i < profile.Num(); i++ ) {
			face[i] = position( profile[profile.Num() - 1 - i], sides );
		}
		self.AddFace( face );
	}
}

/*
================
SmoothEdges

Shades the edges softly where two faces have a smaller angle than this between them
================
*/
SCRIPT_METHOD( void, idMeshBuilder, SmoothEdges, ( idScriptMeshBuilder &self, float angle DEFAULT( 45 ) ) ) {
	NeedMesh( self ).SmoothEdges( angle );
}

/*
================
Flip

Turns all faces around, so that the shape is seen from inside
================
*/
SCRIPT_METHOD( void, idMeshBuilder, Flip, ( idScriptMeshBuilder &self ) ) {
	NeedMesh( self ).FlipFaces();
}

/*
================
FindProperty
================
*/
static const void *FindProperty( const asIScriptObject *object, const char *name, int typeId ) {
	for ( asUINT i = 0; i < object->GetPropertyCount(); i++ ) {
		if ( idStr::Cmp( object->GetPropertyName( i ), name ) == 0 && object->GetPropertyTypeId( i ) == typeId ) {
			return const_cast<asIScriptObject *>( object )->GetAddressOfProperty( i );
		}
	}
	return NULL;
}

/*
================
idScriptSystem::GetMeshShape
================
*/
asITypeInfo *idScriptSystem::GetMeshShape( int index ) const {
	if ( !module ) {
		return NULL;
	}
	const asITypeInfo *baseType = module->GetTypeInfoByName( "idMeshShape" );
	for ( asUINT i = 0; baseType && i < module->GetObjectTypeCount(); i++ ) {
		asITypeInfo *type = module->GetObjectTypeByIndex( i );
		if ( type != baseType && type->DerivesFrom( baseType ) && !( type->GetFlags() & asOBJ_ABSTRACT ) && index-- == 0 ) {
			return type;
		}
	}
	return NULL;
}

/*
================
idScriptSystem::BuildMeshShape
================
*/
bool idScriptSystem::BuildMeshShape( const idDeclBlock &shape, const idVec3 &size, const char *material, idMapMesh &mesh ) {
	asITypeInfo *type;

	for ( int i = 0; ( type = GetMeshShape( i ) ) != NULL && idStr::Icmp( type->GetName(), shape.GetName() ) != 0; i++ ) {
	}
	if ( !type ) {
		gameLocal.Warning( "there is no shape '%s' in the scripts", shape.GetName() );
		return false;
	}
	asIScriptFunction *function = type->GetMethodByDecl( "void Build( idMeshBuilder@, const idVec3 &in )" );
	asIScriptObject *instance = function ? static_cast<asIScriptObject *>( engine->CreateScriptObject( type ) ) : NULL;
	if ( !instance ) {
		gameLocal.Warning( "the shape '%s' can't be made, it needs a constructor without parameters", shape.GetName() );
		return false;
	}
	fields.SetBlockValues( instance, shape, va( "shape '%s'", shape.GetName() ) );

	const idStr *	up = static_cast<const idStr *>( FindProperty( instance, "up", engine->GetTypeIdByDecl( "idStr" ) ) );
	const idStr *	turn = static_cast<const idStr *>( FindProperty( instance, "turn", engine->GetTypeIdByDecl( "idStr" ) ) );
	int				result;

	meshBuilder.Begin( mesh, size, material, up ? up->c_str() : "z", turn ? atoi( turn->c_str() ) : 0 );
	try {
		idScriptCall call( function, instance );
		call.context->SetArgObject( 0, &meshBuilder );
		call.context->SetArgObject( 1, &meshBuilder.size );
		result = Execute( call.context );
	}
	catch( ... ) {
		meshBuilder.End();
		instance->Release();
		throw;
	}
	meshBuilder.End();
	instance->Release();
	if ( result != asEXECUTION_FINISHED ) {
		return false;
	}
	if ( mesh.GetNumFaces() == 0 ) {
		gameLocal.Warning( "the shape '%s' has no faces", shape.GetName() );
		return false;
	}
	return true;
}
