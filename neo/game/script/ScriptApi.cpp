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
#include <angelscript.h>
#include <scriptarray/scriptarray.h>

#include "framework/DeclManager.h"

#include "gamesys/SysCvar.h"
#include "Camera.h"
#include "Entity.h"
#include "Player.h"
#include "WorldSpawn.h"
#include "Game_local.h"
#include "DeclDamage.h"
#include "script/ScriptSystem.h"
#include "script/ScriptThread.h"
#include "script/ScriptVars.h"
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Types and functions that scripts can use, apart from the entity classes

	Most of these are the classes of the engine with the names that they have in
	C++. SCRIPT_FUNCTION and SCRIPT_METHOD in ScriptWrapper.h make them available.

===============================================================================
*/

/*
================
Script_CheckResult
================
*/
void Script_CheckResult( int result, const char *what ) {
	if ( result < 0 ) {
		common->Error( "Could not add '%s' to the script system: error %d", what, result );
	}
}

/*
================
Script_EntityForId
================
*/
idEntity *Script_EntityForId( int id ) {
	if ( !id ) {
		return NULL;
	}
	idEntity *ent = gameLocal.entities[ id & ( MAX_GENTITIES - 1 ) ];
	if ( !ent || gameLocal.GetSpawnId( ent ) != id ) {
		throw idScriptException( "the entity was removed. IsValid() tells if an entity still exists" );
	}
	return ent;
}

/*
================
Script_NeedSelf
================
*/
idEntity *Script_NeedSelf( int id ) {
	idEntity *ent = Script_EntityForId( id );
	if ( !ent ) {
		throw idScriptException( "the object has no entity yet. Use Spawn() instead of the constructor" );
	}
	return ent;
}

/*
================
Script_IdForEntity
================
*/
int Script_IdForEntity( const idEntity *ent ) {
	return ( ent && ent->entityNumber != ENTITYNUM_NONE ) ? gameLocal.GetSpawnId( ent ) : 0;
}

/*
===============================================================================

	idStr

===============================================================================
*/

// The strings that are written in scripts. AngelScript keeps pointers to them
class idScriptStrings : public asIStringFactory {
public:
	virtual const void *GetStringConstant( const char *data, asUINT length ) {
		int			i;
		const idStr	text( data, 0, length );
		const int	key = hash.GenerateKey( text, true );

		for( i = hash.First( key ); i != -1; i = hash.Next( i ) ) {
			if ( strings[ i ]->Cmp( text ) == 0 ) {
				return strings[ i ];
			}
		}
		i = strings.Append( new idStr( text ) );
		hash.Add( key, i );
		return strings[ i ];
	}

	virtual int ReleaseStringConstant( const void *text ) {
		// kept until the end, because most of them are used again after a reload
		return asSUCCESS;
	}

	virtual int GetRawStringData( const void *text, char *data, asUINT *length ) const {
		const idStr *string = static_cast<const idStr *>( text );
		if ( length ) {
			*length = string->Length();
		}
		if ( data ) {
			memcpy( data, string->c_str(), string->Length() );
		}
		return asSUCCESS;
	}

	void Clear( void ) {
		strings.DeleteContents( true );
		hash.Free();
	}

private:
	idList<idStr *>		strings;
	idHashIndex			hash;
};

static idScriptStrings scriptStrings;

SCRIPT_METHOD( idStr &, idStr, opAssign, ( idStr &self, const idStr &text ) ) { self = text; return self; }
SCRIPT_METHOD( idStr &, idStr, opAddAssign, ( idStr &self, const idStr &text ) ) { self += text; return self; }
SCRIPT_METHOD( idStr, idStr, opAdd, ( const idStr &self, const idStr &text ) ) { return self + text; }
SCRIPT_METHOD( idStr, idStr, opAdd, ( const idStr &self, int value ) ) { return self + value; }
SCRIPT_METHOD( idStr, idStr, opAdd_r, ( const idStr &self, int value ) ) { return idStr( value ) + self; }
SCRIPT_METHOD( idStr, idStr, opAdd, ( const idStr &self, float value ) ) { return self + value; }
SCRIPT_METHOD( idStr, idStr, opAdd_r, ( const idStr &self, float value ) ) { return idStr( value ) + self; }
SCRIPT_METHOD( idStr, idStr, opAdd, ( const idStr &self, bool value ) ) { return self + ( value ? "true" : "false" ); }
SCRIPT_METHOD( idStr, idStr, opAdd, ( const idStr &self, const idVec3 &value ) ) { return self + value.ToString(); }
SCRIPT_METHOD( bool, idStr, opEquals, ( const idStr &self, const idStr &text ) ) { return self.Cmp( text ) == 0; }
SCRIPT_METHOD( int, idStr, opCmp, ( const idStr &self, const idStr &text ) ) { return self.Cmp( text ); }
SCRIPT_METHOD( int, idStr, Icmp, ( const idStr &self, const idStr &text ) ) { return self.Icmp( text ); }
SCRIPT_METHOD( int, idStr, Length, ( const idStr &self ) ) { return self.Length(); }
SCRIPT_METHOD( int, idStr, Find, ( const idStr &self, const idStr &text, bool caseSensitive DEFAULT( true ), int start DEFAULT( 0 ) ) ) {
	return ( start < 0 || start > self.Length() ) ? -1 : self.Find( text.c_str(), caseSensitive, start );
}
SCRIPT_METHOD( idStr, idStr, Left, ( const idStr &self, int length ) ) { return idStr( self, 0, idMath::ClampInt( 0, self.Length(), length ) ); }
SCRIPT_METHOD( idStr, idStr, Right, ( const idStr &self, int length ) ) { return idStr( self, self.Length() - idMath::ClampInt( 0, self.Length(), length ), self.Length() ); }
SCRIPT_METHOD( idStr, idStr, Mid, ( const idStr &self, int start, int length ) ) {
	start = idMath::ClampInt( 0, self.Length(), start );
	return idStr( self, start, start + idMath::ClampInt( 0, self.Length() - start, length ) );
}
SCRIPT_METHOD( idStr, idStr, ToLower, ( const idStr &self ) ) { idStr result = self; result.ToLower(); return result; }
SCRIPT_METHOD( idStr, idStr, ToUpper, ( const idStr &self ) ) { idStr result = self; result.ToUpper(); return result; }
SCRIPT_METHOD( idStr, idStr, Replace, ( const idStr &self, const idStr &from, const idStr &to ) ) {
	idStr result = self;
	if ( from.Length() ) {
		result.Replace( from, to );
	}
	return result;
}
SCRIPT_METHOD( int, idStr, ToInt, ( const idStr &self ) ) { return atoi( self ); }
SCRIPT_METHOD( float, idStr, ToFloat, ( const idStr &self ) ) { return atof( self ); }

#define TYPE( name, flags )				Script_CheckResult( engine->RegisterObjectType( #name, sizeof( name ), asOBJ_VALUE | asGetTypeTraits<name>() | ( flags ) ), #name )
#define MEMBER( type, name, member )	RegisterMember( engine, #type, Script_VarTypeName( idScriptVarType< decltype( static_cast<type *>( NULL )->member ) >::TYPE ), #name, asOFFSET( type, member ) )
#define CONSTRUCTOR( type, decl, ... )	Script_CheckResult( engine->RegisterObjectBehaviour( #type, asBEHAVE_CONSTRUCT, decl, SCRIPT_CONSTRUCTOR( type, __VA_ARGS__ ), asCALL_GENERIC ), decl )
#define DEFAULT_CONSTRUCTOR( type )		Script_CheckResult( engine->RegisterObjectBehaviour( #type, asBEHAVE_CONSTRUCT, "void f()", SCRIPT_CONSTRUCTOR( type ), asCALL_GENERIC ), #type )
#define DESTRUCTOR( type )				Script_CheckResult( engine->RegisterObjectBehaviour( #type, asBEHAVE_DESTRUCT, "void f()", SCRIPT_DESTRUCTOR( type ), asCALL_GENERIC ), #type )

/*
================
RegisterMember
================
*/
static void RegisterMember( asIScriptEngine *engine, const char *className, const char *type, const char *name, int offset ) {
	const idStr decl = va( "%s %s", type, name );
	Script_CheckResult( engine->RegisterObjectProperty( className, decl, offset ), decl );
}

/*
================
RegisterStr
================
*/
static void RegisterStr( asIScriptEngine *engine ) {
	DEFAULT_CONSTRUCTOR( idStr );
	CONSTRUCTOR( idStr, "void f( const idStr &in )", const idStr & );
	CONSTRUCTOR( idStr, "void f( int ) explicit", int );
	CONSTRUCTOR( idStr, "void f( float ) explicit", float );
	DESTRUCTOR( idStr );
}

/*
===============================================================================

	idVec3, idAngles, trace_t

===============================================================================
*/

// C++ leaves vectors uninitialized, but scripts always start with zero
static void		Vec3_Construct( asIScriptGeneric *gen ) { new( gen->GetObject() ) idVec3( 0.0f, 0.0f, 0.0f ); }
SCRIPT_METHOD( idVec3, idVec3, opAdd, ( const idVec3 &a, const idVec3 &b ) ) { return a + b; }
SCRIPT_METHOD( idVec3, idVec3, opSub, ( const idVec3 &a, const idVec3 &b ) ) { return a - b; }
SCRIPT_METHOD( idVec3, idVec3, opMul, ( const idVec3 &a, float b ) ) { return a * b; }
SCRIPT_METHOD( idVec3, idVec3, opMul_r, ( const idVec3 &a, float b ) ) { return a * b; }
SCRIPT_METHOD( idVec3, idVec3, opDiv, ( const idVec3 &a, float b ) ) { return a / b; }
SCRIPT_METHOD( float, idVec3, opMul, ( const idVec3 &a, const idVec3 &b ) ) { return a * b; }
SCRIPT_METHOD( idVec3, idVec3, opNeg, ( const idVec3 &a ) ) { return -a; }
SCRIPT_METHOD( idVec3 &, idVec3, opAddAssign, ( idVec3 &a, const idVec3 &b ) ) { a += b; return a; }
SCRIPT_METHOD( idVec3 &, idVec3, opSubAssign, ( idVec3 &a, const idVec3 &b ) ) { a -= b; return a; }
SCRIPT_METHOD( idVec3 &, idVec3, opMulAssign, ( idVec3 &a, float b ) ) { a *= b; return a; }
SCRIPT_METHOD( bool, idVec3, opEquals, ( const idVec3 &a, const idVec3 &b ) ) { return a == b; }
SCRIPT_METHOD( idVec3, idVec3, Cross, ( const idVec3 &a, const idVec3 &b ) ) { return a.Cross( b ); }
SCRIPT_METHOD( float, idVec3, Length, ( const idVec3 &a ) ) { return a.Length(); }
SCRIPT_METHOD( float, idVec3, LengthSqr, ( const idVec3 &a ) ) { return a.LengthSqr(); }
SCRIPT_METHOD( float, idVec3, Normalize, ( idVec3 &a ) ) { return a.Normalize(); }
SCRIPT_METHOD( float, idVec3, ToYaw, ( const idVec3 &a ) ) { return a.ToYaw(); }
SCRIPT_METHOD( float, idVec3, ToPitch, ( const idVec3 &a ) ) { return a.ToPitch(); }
SCRIPT_METHOD( idAngles, idVec3, ToAngles, ( const idVec3 &a ) ) { return a.ToAngles(); }
SCRIPT_METHOD( idStr, idVec3, ToString, ( const idVec3 &a ) ) { return a.ToString(); }

static void		Angles_Construct( asIScriptGeneric *gen ) { new( gen->GetObject() ) idAngles( 0.0f, 0.0f, 0.0f ); }
SCRIPT_METHOD( idAngles, idAngles, opAdd, ( const idAngles &a, const idAngles &b ) ) { return a + b; }
SCRIPT_METHOD( idAngles, idAngles, opSub, ( const idAngles &a, const idAngles &b ) ) { return a - b; }
SCRIPT_METHOD( idAngles, idAngles, opMul, ( const idAngles &a, float b ) ) { return a * b; }
SCRIPT_METHOD( bool, idAngles, opEquals, ( const idAngles &a, const idAngles &b ) ) { return a == b; }
SCRIPT_METHOD( idAngles, idAngles, Normalize180, ( const idAngles &a ) ) { idAngles result = a; return result.Normalize180(); }
SCRIPT_METHOD( idAngles, idAngles, Normalize360, ( const idAngles &a ) ) { idAngles result = a; return result.Normalize360(); }
SCRIPT_METHOD( idVec3, idAngles, ToForward, ( const idAngles &a ) ) { return a.ToForward(); }
SCRIPT_METHOD( idVec3, idAngles, ToRight, ( const idAngles &a ) ) { idVec3 right; a.ToVectors( NULL, &right ); return right; }
SCRIPT_METHOD( idVec3, idAngles, ToUp, ( const idAngles &a ) ) { idVec3 up; a.ToVectors( NULL, NULL, &up ); return up; }
SCRIPT_METHOD( idVec3, idAngles, opImplConv, ( const idAngles &a ) ) { return idVec3( a.pitch, a.yaw, a.roll ); }

static void Trace_Construct( asIScriptGeneric *gen ) {
	trace_t *trace = new( gen->GetObject() ) trace_t;
	memset( trace, 0, sizeof( *trace ) );
	trace->fraction = 1.0f;
	trace->c.entityNum = ENTITYNUM_NONE;
}

/*
================
RegisterMath
================
*/
static void RegisterMath( asIScriptEngine *engine ) {
	Script_CheckResult( engine->RegisterObjectBehaviour( "idVec3", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( Vec3_Construct ), asCALL_GENERIC ), "idVec3" );
	CONSTRUCTOR( idVec3, "void f( float x, float y, float z )", float, float, float );
	MEMBER( idVec3, x, x );
	MEMBER( idVec3, y, y );
	MEMBER( idVec3, z, z );

	Script_CheckResult( engine->RegisterObjectBehaviour( "idAngles", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( Angles_Construct ), asCALL_GENERIC ), "idAngles" );
	CONSTRUCTOR( idAngles, "void f( float pitch, float yaw, float roll )", float, float, float );
	// events have no type for angles, they use vectors
	CONSTRUCTOR( idAngles, "void f( const idVec3 &in )", const idVec3 & );
	MEMBER( idAngles, pitch, pitch );
	MEMBER( idAngles, yaw, yaw );
	MEMBER( idAngles, roll, roll );

	Script_CheckResult( engine->RegisterObjectBehaviour( "trace_t", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( Trace_Construct ), asCALL_GENERIC ), "trace_t" );
	MEMBER( trace_t, fraction, fraction );
	MEMBER( trace_t, endpos, endpos );
	MEMBER( trace_t, point, c.point );
	MEMBER( trace_t, normal, c.normal );
	MEMBER( trace_t, contents, c.contents );
}

/*
===============================================================================

	idDict

===============================================================================
*/

SCRIPT_METHOD( idDict &, idDict, opAssign, ( idDict &self, const idDict &other ) ) { self = other; return self; }
SCRIPT_METHOD( void, idDict, Set, ( idDict &self, const idStr &key, const idStr &value ) ) { self.Set( key, value ); }
SCRIPT_METHOD( void, idDict, SetInt, ( idDict &self, const idStr &key, int value ) ) { self.SetInt( key, value ); }
SCRIPT_METHOD( void, idDict, SetFloat, ( idDict &self, const idStr &key, float value ) ) { self.SetFloat( key, value ); }
SCRIPT_METHOD( void, idDict, SetBool, ( idDict &self, const idStr &key, bool value ) ) { self.SetBool( key, value ); }
SCRIPT_METHOD( void, idDict, SetVector, ( idDict &self, const idStr &key, const idVec3 &value ) ) { self.SetVector( key, value ); }
SCRIPT_METHOD( idStr, idDict, GetString, ( const idDict &self, const idStr &key, const idStr &defaultValue DEFAULT( "" ) ) ) { return self.GetString( key, defaultValue ); }
SCRIPT_METHOD( int, idDict, GetInt, ( const idDict &self, const idStr &key, int defaultValue DEFAULT( 0 ) ) ) { return self.FindKey( key ) ? self.GetInt( key ) : defaultValue; }
SCRIPT_METHOD( float, idDict, GetFloat, ( const idDict &self, const idStr &key, float defaultValue DEFAULT( 0 ) ) ) { return self.FindKey( key ) ? self.GetFloat( key ) : defaultValue; }
SCRIPT_METHOD( bool, idDict, GetBool, ( const idDict &self, const idStr &key, bool defaultValue DEFAULT( false ) ) ) { return self.FindKey( key ) ? self.GetBool( key ) : defaultValue; }
SCRIPT_METHOD( idVec3, idDict, GetVector, ( const idDict &self, const idStr &key, const idVec3 &defaultValue DEFAULT( idVec3() ) ) ) { return self.FindKey( key ) ? self.GetVector( key ) : defaultValue; }
SCRIPT_METHOD( bool, idDict, HasKey, ( const idDict &self, const idStr &key ) ) { return self.FindKey( key ) != NULL; }
SCRIPT_METHOD( void, idDict, Delete, ( idDict &self, const idStr &key ) ) { self.Delete( key ); }

/*
================
RegisterDict
================
*/
static void RegisterDict( asIScriptEngine *engine ) {
	DEFAULT_CONSTRUCTOR( idDict );
	CONSTRUCTOR( idDict, "void f( const idDict &in )", const idDict & );
	DESTRUCTOR( idDict );
}

/*
===============================================================================

	Functions

===============================================================================
*/

SCRIPT_FUNCTION( void, Print, ( const idStr &text ) ) { gameLocal.Printf( "%s\n", text.c_str() ); }
SCRIPT_FUNCTION( void, Warning, ( const idStr &text ) ) { common->Warning( "%s", text.c_str() ); }
SCRIPT_FUNCTION( void, Error, ( const idStr &text ) ) { throw idScriptException( text ); }
SCRIPT_FUNCTION( float, GetTime, ( void ) ) { return MS2SEC( gameLocal.time ); }
SCRIPT_FUNCTION( float, GetFrameTime, ( void ) ) { return MS2SEC( gameLocal.msec ); }

SCRIPT_FUNCTION( int, RandomInt, ( int max ) ) { return max > 0 ? gameLocal.random.RandomInt( max ) : 0; }
SCRIPT_FUNCTION( float, RandomFloat, ( void ) ) { return gameLocal.random.RandomFloat(); }
SCRIPT_FUNCTION( float, CRandomFloat, ( void ) ) { return gameLocal.random.CRandomFloat(); }
SCRIPT_FUNCTION( float, Sin, ( float angle ) ) { return idMath::Sin( DEG2RAD( angle ) ); }
SCRIPT_FUNCTION( float, Cos, ( float angle ) ) { return idMath::Cos( DEG2RAD( angle ) ); }
SCRIPT_FUNCTION( float, ATan, ( float y, float x ) ) { return RAD2DEG( idMath::ATan( y, x ) ); }
SCRIPT_FUNCTION( float, Sqrt, ( float a ) ) { return a > 0.0f ? idMath::Sqrt( a ) : 0.0f; }
SCRIPT_FUNCTION( float, Pow, ( float a, float b ) ) { return idMath::Pow( a, b ); }
SCRIPT_FUNCTION( float, Fabs, ( float a ) ) { return idMath::Fabs( a ); }
SCRIPT_FUNCTION( float, Floor, ( float a ) ) { return idMath::Floor( a ); }
SCRIPT_FUNCTION( float, Ceil, ( float a ) ) { return idMath::Ceil( a ); }
SCRIPT_FUNCTION( int, Min, ( int a, int b ) ) { return a < b ? a : b; }
SCRIPT_FUNCTION( int, Max, ( int a, int b ) ) { return a > b ? a : b; }
SCRIPT_FUNCTION( float, Min, ( float a, float b ) ) { return a < b ? a : b; }
SCRIPT_FUNCTION( float, Max, ( float a, float b ) ) { return a > b ? a : b; }
SCRIPT_FUNCTION( float, Clamp, ( float value, float min, float max ) ) { return idMath::ClampFloat( min, max, value ); }
SCRIPT_FUNCTION( float, TableLookup, ( const idStr &table, float input ) ) {
	const idDeclTable *decl = static_cast<const idDeclTable *>( declManager->FindType( idDeclTable::DeclType(), table, false ) );
	if ( !decl ) {
		throw idScriptException( va( "there is no table '%s'", table.c_str() ) );
	}
	return decl->TableLookup( input );
}
SCRIPT_FUNCTION( float, AngleNormalize180, ( float angle ) ) { return idMath::AngleNormalize180( angle ); }

SCRIPT_FUNCTION( idStr, GetCVarString, ( const idStr &name ) ) { return cvarSystem->GetCVarString( name ); }
SCRIPT_FUNCTION( float, GetCVarFloat, ( const idStr &name ) ) { return cvarSystem->GetCVarFloat( name ); }
SCRIPT_FUNCTION( void, SetCVar, ( const idStr &name, const idStr &value ) ) { cvarSystem->SetCVarString( name, value ); }

SCRIPT_FUNCTION( void, FirstPerson, ( void ) ) { gameLocal.SetCamera( NULL ); }
SCRIPT_FUNCTION( void, StartMusic, ( const idStr &soundShader ) ) { gameSoundWorld->PlayShaderDirectly( soundShader ); }
SCRIPT_FUNCTION( void, CacheSoundShader, ( const idStr &soundShader ) ) { declManager->FindSound( soundShader ); }
SCRIPT_FUNCTION( void, SetGlobalShaderParm, ( int parm, float value ) ) {
	if ( parm < 0 || parm >= MAX_GLOBAL_SHADER_PARMS ) {
		throw idScriptException( va( "shader parm %d is out of range", parm ) );
	}
	gameLocal.globalShaderParms[ parm ] = value;
}

/*
================
FadeTo
================
*/
SCRIPT_FUNCTION( void, FadeTo, ( const idVec3 &color, float alpha, float seconds ) ) {
	idPlayer *player = gameLocal.GetLocalPlayer();
	if ( player ) {
		player->playerView.Fade( idVec4( color.x, color.y, color.z, alpha ), SEC2MS( seconds ) );
	}
}

SCRIPT_FUNCTION( idStr, GetPersistentArg, ( const idStr &key ) ) { return gameLocal.persistentLevelInfo.GetString( key ); }
SCRIPT_FUNCTION( void, SetPrefabEnabled, ( const idStr &name, bool enabled ) ) { gameLocal.levelPrefabs.SetEnabled( name, enabled ); }
SCRIPT_FUNCTION( bool, IsPrefabEnabled, ( const idStr &name ) ) { return gameLocal.levelPrefabs.IsEnabled( name ); }
SCRIPT_FUNCTION( int, GetNumDecls, ( const idStr &type ) ) { return gameLocal.scriptSystem.GetNumDecls( type ); }
SCRIPT_FUNCTION( void, SetPersistentArg, ( const idStr &key, const idStr &value ) ) { gameLocal.persistentLevelInfo.Set( key, value ); }

static idVec4	DebugColor( const idVec3 &color ) { return idVec4( color.x, color.y, color.z, 0.0f ); }
SCRIPT_FUNCTION( void, DebugLine, ( const idVec3 &color, const idVec3 &start, const idVec3 &end, float seconds DEFAULT( 0 ) ) ) {
	gameRenderWorld->DebugLine( DebugColor( color ), start, end, SEC2MS( seconds ) );
}
SCRIPT_FUNCTION( void, DebugArrow, ( const idVec3 &color, const idVec3 &start, const idVec3 &end, int size, float seconds DEFAULT( 0 ) ) ) {
	gameRenderWorld->DebugArrow( DebugColor( color ), start, end, size, SEC2MS( seconds ) );
}
SCRIPT_FUNCTION( void, DebugBounds, ( const idVec3 &color, const idVec3 &mins, const idVec3 &maxs, float seconds DEFAULT( 0 ) ) ) {
	gameRenderWorld->DebugBounds( DebugColor( color ), idBounds( mins, maxs ), vec3_origin, SEC2MS( seconds ) );
}
SCRIPT_FUNCTION( void, DebugText, ( const idStr &text, const idVec3 &origin, float scale, const idVec3 &color, float seconds DEFAULT( 0 ) ) ) {
	idPlayer *player = gameLocal.GetLocalPlayer();
	if ( player ) {
		gameRenderWorld->DrawText( text, origin, scale, DebugColor( color ), player->viewAngles.ToMat3(), 1, SEC2MS( seconds ) );
	}
}

/*
================
NeedThread
================
*/
static idScriptThread *NeedThread( void ) {
	idScriptThread *thread = gameLocal.scriptSystem.GetWaitingThread();
	if ( !thread ) {
		throw idScriptException( "this function can't wait. Only Main(), states and functions that are started with StartThread() can" );
	}
	return thread;
}

SCRIPT_FUNCTION( void, Wait, ( float seconds ) ) { NeedThread()->WaitMS( SEC2MS( seconds ) ); }
SCRIPT_FUNCTION( void, WaitFrame, ( void ) ) { NeedThread()->WaitMS( 1 ); }
SCRIPT_FUNCTION( void, WaitForThread, ( int thread ) ) { NeedThread()->WaitForThread( thread ); }
SCRIPT_FUNCTION( void, KillThread, ( int thread ) ) { gameLocal.scriptSystem.KillThread( thread ); }

/*
================
Script_NeedThreadFunction
================
*/
asIScriptFunction *Script_NeedThreadFunction( asIScriptGeneric *gen, int parm ) {
	asIScriptFunction *function = static_cast<asIScriptFunction *>( gen->GetArgAddress( parm ) );
	if ( !function ) {
		throw idScriptException( "needs a function, but got null" );
	}
	if ( function->GetFuncType() == asFUNC_DELEGATE && !( function->GetDelegateObjectType()->GetFlags() & asOBJ_SCRIPT_OBJECT ) ) {
		throw idScriptException( "only functions of script classes can be threads" );
	}
	return function;
}

SCRIPT_FUNCTION( int, StartThread, ( threadFunc_t *function ) ) { return gameLocal.scriptSystem.StartThread( function ); }

/*
================
Native_GetInstance
================
*/
static void Native_GetInstance( asIScriptGeneric *gen ) {
	idEntity *ent = Script_EntityForId( gen->GetArgDWord( 0 ) );
	asIScriptObject *instance = ent ? gameLocal.scriptSystem.GetInstance( ent ) : NULL;

	if ( instance ) {
		instance->AddRef();
	}
	*static_cast<asIScriptObject **>( gen->GetArgAddress( 1 ) ) = instance;
}

SCRIPT_FUNCTION( scriptDecl_t *, FindDecl, ( const idStr &type, const idStr &name ) ) { return gameLocal.scriptSystem.FindDecl( type, name ); }
SCRIPT_FUNCTION( scriptDecl_t *, GetDecl, ( const idStr &type, int index ) ) { return gameLocal.scriptSystem.GetDecl( type, index ); }

/*
================
Native_GetDamageValue
================
*/
static void Native_GetDamageValue( asIScriptGeneric *gen ) {
	const char *name = *static_cast<idStr *>( gen->GetArgAddress( 0 ) );
	const idDeclDamage *decl = static_cast<const idDeclDamage *>( name[ 0 ] ? declManager->FindType( idDeclDamage::DeclType(), name, false ) : NULL );

	if ( !decl ) {
		throw idScriptException( "this damage isn't from a file" );
	}
	decl->GetScriptValue( gen->GetArgDWord( 1 ), gen->GetArgAddress( 2 ) );
}

static bool		Native_IsValid( int id ) {
	const idEntity *ent = gameLocal.entities[ id & ( MAX_GENTITIES - 1 ) ];
	return id && ent && gameLocal.GetSpawnId( ent ) == id;
}

/*
================
Native_CallRemote
================
*/
static bool Native_CallRemote( int id, int index ) {
	return gameLocal.scriptSystem.GetNetwork().CallRemote( Script_NeedSelf( id ), index );
}

SCRIPT_FUNCTION( bool, IsServer, ( void ) ) { return !gameLocal.isClient; }
SCRIPT_FUNCTION( bool, IsClient, ( void ) ) { return gameLocal.isClient; }
SCRIPT_FUNCTION( bool, IsMultiplayer, ( void ) ) { return gameLocal.isMultiplayer; }

SCRIPT_FUNCTION( idEntity *, FindEntity, ( const idStr &name ) ) { return gameLocal.FindEntity( name ); }
SCRIPT_FUNCTION( idPlayer *, GetLocalPlayer, ( void ) ) { return gameLocal.GetLocalPlayer(); }
SCRIPT_FUNCTION( idPlayer *, GetPlayer, ( int num ) ) {
	return ( num >= 0 && num < MAX_CLIENTS ) ? static_cast<idPlayer *>( gameLocal.entities[ num ] ) : NULL;
}
SCRIPT_FUNCTION( idWorldspawn *, GetWorld, ( void ) ) { return gameLocal.world; }

SCRIPT_METHOD( idPlayer *, idEntity, GetOwningPlayer, ( const idEntity &self ) ) { return self.GetOwningPlayer(); }
SCRIPT_METHOD( void, idEntity, SetOwningPlayer, ( idEntity &self, idPlayer *player ) ) {
	if ( gameLocal.isClient ) {
		throw idScriptException( "only the server can say who owns an entity" );
	}
	if ( self.IsType( idPlayer::Type ) ) {
		throw idScriptException( "a player always owns itself" );
	}
	self.SetOwningPlayer( Script_IdForEntity( player ) );
}

/*
================
SpawnEntity
================
*/
SCRIPT_FUNCTION( idEntity *, SpawnEntity, ( const idStr &classname, const idDict &args DEFAULT( idDict() ) ) ) {
	idEntity *	ent;
	idDict		spawnArgs = args;

	if ( gameLocal.isClient && gameLocal.GameState() == GAMESTATE_ACTIVE ) {
		// it would take the number of an entity that the server spawns
		throw idScriptException( "a client can't spawn entities, only the server can" );
	}
	spawnArgs.Set( "classname", classname );
	gameLocal.SpawnEntityDef( spawnArgs, &ent );
	return ent;
}

/*
================
Trigger
================
*/
SCRIPT_FUNCTION( void, Trigger, ( idEntity &ent ) ) {
	ent.Signal( SIG_TRIGGER );
	ent.ProcessEvent( &EV_Activate, gameLocal.GetLocalPlayer() );
	ent.TriggerGuis();
}

/*
================
NeedSignal
================
*/
static signalNum_t NeedSignal( int signalnum ) {
	if ( signalnum < 0 || signalnum >= NUM_SIGNALS ) {
		throw idScriptException( va( "signal %d is out of range", signalnum ) );
	}
	return static_cast<signalNum_t>( signalnum );
}

SCRIPT_FUNCTION( void, SetSignal, ( idEntity &ent, int signal, threadFunc_t *function ) ) {
	gameLocal.scriptSystem.SetSignal( &ent, NeedSignal( signal ), function );
}
SCRIPT_FUNCTION( void, ClearSignal, ( idEntity &ent, int signal ) ) { gameLocal.scriptSystem.ClearSignal( &ent, NeedSignal( signal ) ); }

/*
================
WaitFor

Entities that are moving or playing something call ObjectMoveDone when they are done
================
*/
SCRIPT_FUNCTION( void, WaitFor, ( idEntity &ent ) ) {
	idScriptThread *thread = NeedThread();

	idScriptEventReturn result;
	if ( ent.RespondsTo( EV_SetCallback ) ) {
		ent.ProcessEvent( &EV_SetCallback );
	}
	if ( result.intValue ) {
		thread->WaitForEntity( &ent );
	}
}

/*
================
SetCamera
================
*/
SCRIPT_FUNCTION( void, SetCamera, ( idEntity &camera ) ) {
	if ( !camera.IsType( idCamera::Type ) ) {
		throw idScriptException( va( "'%s' isn't a camera", camera.GetName() ) );
	}
	gameLocal.SetCamera( static_cast<idCamera *>( &camera ) );
}

/*
================
TracePoint
================
*/
SCRIPT_FUNCTION( trace_t, TracePoint, ( const idVec3 &start, const idVec3 &end, int contentMask, idEntity *passEntity DEFAULT( null ) ) ) {
	trace_t trace;
	gameLocal.clip.TracePoint( trace, start, end, contentMask, passEntity );
	return trace;
}

/*
================
TraceBounds
================
*/
SCRIPT_FUNCTION( trace_t, TraceBounds, ( const idVec3 &start, const idVec3 &end, const idVec3 &mins, const idVec3 &maxs, int contentMask, idEntity *passEntity DEFAULT( null ) ) ) {
	trace_t trace;
	gameLocal.clip.TraceBounds( trace, start, end, idBounds( mins, maxs ), contentMask, passEntity );
	return trace;
}

/*
================
GetTraceEntity
================
*/
SCRIPT_FUNCTION( idEntity *, GetTraceEntity, ( const trace_t &trace ) ) {
	return ( trace.fraction < 1.0f || trace.c.entityNum != ENTITYNUM_NONE ) ? gameLocal.GetTraceEntity( trace ) : NULL;
}

/*
================
Damage
================
*/
SCRIPT_FUNCTION( void, Damage, ( idEntity &target, idEntity *inflictor, idEntity *attacker, const idVec3 &dir, const idStr &damageDef, float scale DEFAULT( 1 ) ) ) {
	target.Damage( inflictor, attacker, dir, damageDef, scale, INVALID_JOINT );
}

/*
================
RadiusDamage
================
*/
SCRIPT_FUNCTION( void, RadiusDamage, ( const idVec3 &origin, idEntity *inflictor, idEntity *attacker, idEntity *ignore, const idStr &damageDef, float power DEFAULT( 1 ) ) ) {
	gameLocal.RadiusDamage( origin, inflictor, attacker, ignore, ignore, damageDef, power );
}

/*
================
RegisterFunctions
================
*/
static void RegisterFunctions( asIScriptEngine *engine ) {
	Script_CheckResult( engine->RegisterFuncdef( "void threadFunc_t()" ), "threadFunc_t" );
	idScriptFunctionDef::Register( engine );
	idScriptVarTable::Register( engine );

	// for the generated script code and script/EngineClasses.as
	engine->SetDefaultNamespace( "__native" );
	Script_CheckResult( engine->RegisterGlobalFunction( "void GetInstance( int id, ?&out instance )", asFUNCTION( Native_GetInstance ), asCALL_GENERIC ), "GetInstance" );
	Script_CheckResult( engine->RegisterGlobalFunction( "void GetDamageValue( const idStr &in name, int index, ?&out value )", asFUNCTION( Native_GetDamageValue ), asCALL_GENERIC ), "GetDamageValue" );
	Script_CheckResult( engine->RegisterGlobalFunction( "bool IsValid( int id )", SCRIPT_WRAP( Native_IsValid ), asCALL_GENERIC ), "IsValid" );
	Script_CheckResult( engine->RegisterGlobalFunction( "bool CallRemote( int id, int index )", SCRIPT_WRAP( Native_CallRemote ), asCALL_GENERIC ), "CallRemote" );
	engine->SetDefaultNamespace( "" );
}

/*
================
Script_RegisterApi
================
*/
void Script_RegisterApi( asIScriptEngine *engine ) {
	// all types first, because their functions use each other
	TYPE( idStr, 0 );
	TYPE( idVec3, asOBJ_POD | asOBJ_APP_CLASS_ALLFLOATS );
	TYPE( idAngles, asOBJ_POD | asOBJ_APP_CLASS_ALLFLOATS );
	TYPE( trace_t, asOBJ_POD );
	TYPE( idDict, 0 );
	Script_CheckResult( engine->RegisterStringFactory( "idStr", &scriptStrings ), "string factory" );
	RegisterScriptArray( engine, true );
	Script_RegisterConsoleTypes( engine );

	RegisterStr( engine );
	RegisterMath( engine );
	RegisterDict( engine );
	Script_RegisterConsoleApi( engine );
	Script_RegisterServerTypes( engine );
	RegisterFunctions( engine );
}

/*
================
Script_ShutdownApi
================
*/
void Script_ShutdownApi( void ) {
	scriptStrings.Clear();
}
