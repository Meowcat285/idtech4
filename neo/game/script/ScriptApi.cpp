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
#include "script/ScriptWrapper.h"

/*
===============================================================================

	Types and functions that scripts can use, apart from the entity classes

	Most of these are the classes of the engine with the names that they have in
	C++. Functions in the namespace __native are only for the generated script
	code in ScriptClasses.cpp, because entities are script classes and unknown
	here.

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

static idStr &	Str_Assign( idStr &self, const idStr &text ) { self = text; return self; }
static idStr &	Str_AddAssign( idStr &self, const idStr &text ) { self += text; return self; }
static idStr	Str_Add( const idStr &self, const idStr &text ) { return self + text; }
static idStr	Str_AddInt( const idStr &self, int value ) { return self + value; }
static idStr	Str_AddIntReverse( const idStr &self, int value ) { return idStr( value ) + self; }
static idStr	Str_AddFloat( const idStr &self, float value ) { return self + value; }
static idStr	Str_AddFloatReverse( const idStr &self, float value ) { return idStr( value ) + self; }
static idStr	Str_AddBool( const idStr &self, bool value ) { return self + ( value ? "true" : "false" ); }
static idStr	Str_AddVec3( const idStr &self, const idVec3 &value ) { return self + value.ToString(); }
static bool		Str_Equals( const idStr &self, const idStr &text ) { return self.Cmp( text ) == 0; }
static int		Str_Compare( const idStr &self, const idStr &text ) { return self.Cmp( text ); }
static int		Str_Icmp( const idStr &self, const idStr &text ) { return self.Icmp( text ); }
static int		Str_Length( const idStr &self ) { return self.Length(); }
static int		Str_Find( const idStr &self, const idStr &text, bool caseSensitive, int start ) {
	return ( start < 0 || start > self.Length() ) ? -1 : self.Find( text.c_str(), caseSensitive, start );
}
static idStr	Str_Left( const idStr &self, int length ) { return idStr( self, 0, idMath::ClampInt( 0, self.Length(), length ) ); }
static idStr	Str_Right( const idStr &self, int length ) { return idStr( self, self.Length() - idMath::ClampInt( 0, self.Length(), length ), self.Length() ); }
static idStr	Str_Mid( const idStr &self, int start, int length ) {
	start = idMath::ClampInt( 0, self.Length(), start );
	return idStr( self, start, start + idMath::ClampInt( 0, self.Length() - start, length ) );
}
static idStr	Str_ToLower( const idStr &self ) { idStr result = self; result.ToLower(); return result; }
static idStr	Str_ToUpper( const idStr &self ) { idStr result = self; result.ToUpper(); return result; }
static idStr	Str_Replace( const idStr &self, const idStr &from, const idStr &to ) {
	idStr result = self;
	if ( from.Length() ) {
		result.Replace( from, to );
	}
	return result;
}
static int		Str_ToInt( const idStr &self ) { return atoi( self ); }
static float	Str_ToFloat( const idStr &self ) { return atof( self ); }

#define TYPE( name, flags )				Script_CheckResult( engine->RegisterObjectType( #name, sizeof( name ), asOBJ_VALUE | asGetTypeTraits<name>() | ( flags ) ), #name )
#define MEMBER( type, decl, member )	Script_CheckResult( engine->RegisterObjectProperty( #type, decl, asOFFSET( type, member ) ), decl )
#define CONSTRUCTOR( type, decl, ... )	Script_CheckResult( engine->RegisterObjectBehaviour( #type, asBEHAVE_CONSTRUCT, decl, SCRIPT_CONSTRUCTOR( type, __VA_ARGS__ ), asCALL_GENERIC ), decl )
#define DEFAULT_CONSTRUCTOR( type )		Script_CheckResult( engine->RegisterObjectBehaviour( #type, asBEHAVE_CONSTRUCT, "void f()", SCRIPT_CONSTRUCTOR( type ), asCALL_GENERIC ), #type )
#define DESTRUCTOR( type )				Script_CheckResult( engine->RegisterObjectBehaviour( #type, asBEHAVE_DESTRUCT, "void f()", SCRIPT_DESTRUCTOR( type ), asCALL_GENERIC ), #type )
#define METHOD( type, decl, function )	Script_CheckResult( engine->RegisterObjectMethod( #type, decl, SCRIPT_METHOD( function ), asCALL_GENERIC ), decl )
#define FUNCTION( decl, function )		Script_CheckResult( engine->RegisterGlobalFunction( decl, SCRIPT_FUNCTION( function ), asCALL_GENERIC ), decl )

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
	METHOD( idStr, "idStr &opAssign( const idStr &in )", Str_Assign );
	METHOD( idStr, "idStr &opAddAssign( const idStr &in )", Str_AddAssign );
	METHOD( idStr, "idStr opAdd( const idStr &in ) const", Str_Add );
	METHOD( idStr, "idStr opAdd( int ) const", Str_AddInt );
	METHOD( idStr, "idStr opAdd_r( int ) const", Str_AddIntReverse );
	METHOD( idStr, "idStr opAdd( float ) const", Str_AddFloat );
	METHOD( idStr, "idStr opAdd_r( float ) const", Str_AddFloatReverse );
	METHOD( idStr, "idStr opAdd( bool ) const", Str_AddBool );
	METHOD( idStr, "idStr opAdd( const idVec3 &in ) const", Str_AddVec3 );
	METHOD( idStr, "bool opEquals( const idStr &in ) const", Str_Equals );
	METHOD( idStr, "int opCmp( const idStr &in ) const", Str_Compare );
	METHOD( idStr, "int Icmp( const idStr &in text ) const", Str_Icmp );
	METHOD( idStr, "int Length() const", Str_Length );
	METHOD( idStr, "int Find( const idStr &in text, bool caseSensitive = true, int start = 0 ) const", Str_Find );
	METHOD( idStr, "idStr Left( int length ) const", Str_Left );
	METHOD( idStr, "idStr Right( int length ) const", Str_Right );
	METHOD( idStr, "idStr Mid( int start, int length ) const", Str_Mid );
	METHOD( idStr, "idStr ToLower() const", Str_ToLower );
	METHOD( idStr, "idStr ToUpper() const", Str_ToUpper );
	METHOD( idStr, "idStr Replace( const idStr &in from, const idStr &in to ) const", Str_Replace );
	METHOD( idStr, "int ToInt() const", Str_ToInt );
	METHOD( idStr, "float ToFloat() const", Str_ToFloat );
}

/*
===============================================================================

	idVec3, idAngles, trace_t

===============================================================================
*/

// C++ leaves vectors uninitialized, but scripts always start with zero
static void		Vec3_Construct( asIScriptGeneric *gen ) { new( gen->GetObject() ) idVec3( 0.0f, 0.0f, 0.0f ); }
static idVec3	Vec3_Add( const idVec3 &a, const idVec3 &b ) { return a + b; }
static idVec3	Vec3_Sub( const idVec3 &a, const idVec3 &b ) { return a - b; }
static idVec3	Vec3_Scale( const idVec3 &a, float b ) { return a * b; }
static idVec3	Vec3_Divide( const idVec3 &a, float b ) { return a / b; }
static float	Vec3_Dot( const idVec3 &a, const idVec3 &b ) { return a * b; }
static idVec3	Vec3_Negate( const idVec3 &a ) { return -a; }
static idVec3 &	Vec3_AddAssign( idVec3 &a, const idVec3 &b ) { a += b; return a; }
static idVec3 &	Vec3_SubAssign( idVec3 &a, const idVec3 &b ) { a -= b; return a; }
static idVec3 &	Vec3_ScaleAssign( idVec3 &a, float b ) { a *= b; return a; }
static bool		Vec3_Equals( const idVec3 &a, const idVec3 &b ) { return a == b; }
static idVec3	Vec3_Cross( const idVec3 &a, const idVec3 &b ) { return a.Cross( b ); }
static float	Vec3_Length( const idVec3 &a ) { return a.Length(); }
static float	Vec3_LengthSqr( const idVec3 &a ) { return a.LengthSqr(); }
static float	Vec3_Normalize( idVec3 &a ) { return a.Normalize(); }
static float	Vec3_ToYaw( const idVec3 &a ) { return a.ToYaw(); }
static float	Vec3_ToPitch( const idVec3 &a ) { return a.ToPitch(); }
static idAngles	Vec3_ToAngles( const idVec3 &a ) { return a.ToAngles(); }
static idStr	Vec3_ToString( const idVec3 &a ) { return a.ToString(); }

static void		Angles_Construct( asIScriptGeneric *gen ) { new( gen->GetObject() ) idAngles( 0.0f, 0.0f, 0.0f ); }
static idAngles	Angles_Add( const idAngles &a, const idAngles &b ) { return a + b; }
static idAngles	Angles_Sub( const idAngles &a, const idAngles &b ) { return a - b; }
static idAngles	Angles_Scale( const idAngles &a, float b ) { return a * b; }
static bool		Angles_Equals( const idAngles &a, const idAngles &b ) { return a == b; }
static idAngles	Angles_Normalize180( const idAngles &a ) { idAngles result = a; return result.Normalize180(); }
static idAngles	Angles_Normalize360( const idAngles &a ) { idAngles result = a; return result.Normalize360(); }
static idVec3	Angles_ToForward( const idAngles &a ) { return a.ToForward(); }
static idVec3	Angles_ToRight( const idAngles &a ) { idVec3 right; a.ToVectors( NULL, &right ); return right; }
static idVec3	Angles_ToUp( const idAngles &a ) { idVec3 up; a.ToVectors( NULL, NULL, &up ); return up; }
static idVec3	Angles_ToVec3( const idAngles &a ) { return idVec3( a.pitch, a.yaw, a.roll ); }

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
	MEMBER( idVec3, "float x", x );
	MEMBER( idVec3, "float y", y );
	MEMBER( idVec3, "float z", z );
	METHOD( idVec3, "idVec3 opAdd( const idVec3 &in ) const", Vec3_Add );
	METHOD( idVec3, "idVec3 opSub( const idVec3 &in ) const", Vec3_Sub );
	METHOD( idVec3, "idVec3 opMul( float ) const", Vec3_Scale );
	METHOD( idVec3, "idVec3 opMul_r( float ) const", Vec3_Scale );
	METHOD( idVec3, "idVec3 opDiv( float ) const", Vec3_Divide );
	METHOD( idVec3, "float opMul( const idVec3 &in ) const", Vec3_Dot );
	METHOD( idVec3, "idVec3 opNeg() const", Vec3_Negate );
	METHOD( idVec3, "idVec3 &opAddAssign( const idVec3 &in )", Vec3_AddAssign );
	METHOD( idVec3, "idVec3 &opSubAssign( const idVec3 &in )", Vec3_SubAssign );
	METHOD( idVec3, "idVec3 &opMulAssign( float )", Vec3_ScaleAssign );
	METHOD( idVec3, "bool opEquals( const idVec3 &in ) const", Vec3_Equals );
	METHOD( idVec3, "idVec3 Cross( const idVec3 &in ) const", Vec3_Cross );
	METHOD( idVec3, "float Length() const", Vec3_Length );
	METHOD( idVec3, "float LengthSqr() const", Vec3_LengthSqr );
	METHOD( idVec3, "float Normalize()", Vec3_Normalize );
	METHOD( idVec3, "float ToYaw() const", Vec3_ToYaw );
	METHOD( idVec3, "float ToPitch() const", Vec3_ToPitch );
	METHOD( idVec3, "idAngles ToAngles() const", Vec3_ToAngles );
	METHOD( idVec3, "idStr ToString() const", Vec3_ToString );

	Script_CheckResult( engine->RegisterObjectBehaviour( "idAngles", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( Angles_Construct ), asCALL_GENERIC ), "idAngles" );
	CONSTRUCTOR( idAngles, "void f( float pitch, float yaw, float roll )", float, float, float );
	// events have no type for angles, they use vectors
	CONSTRUCTOR( idAngles, "void f( const idVec3 &in )", const idVec3 & );
	METHOD( idAngles, "idVec3 opImplConv() const", Angles_ToVec3 );
	MEMBER( idAngles, "float pitch", pitch );
	MEMBER( idAngles, "float yaw", yaw );
	MEMBER( idAngles, "float roll", roll );
	METHOD( idAngles, "idAngles opAdd( const idAngles &in ) const", Angles_Add );
	METHOD( idAngles, "idAngles opSub( const idAngles &in ) const", Angles_Sub );
	METHOD( idAngles, "idAngles opMul( float ) const", Angles_Scale );
	METHOD( idAngles, "bool opEquals( const idAngles &in ) const", Angles_Equals );
	METHOD( idAngles, "idAngles Normalize180() const", Angles_Normalize180 );
	METHOD( idAngles, "idAngles Normalize360() const", Angles_Normalize360 );
	METHOD( idAngles, "idVec3 ToForward() const", Angles_ToForward );
	METHOD( idAngles, "idVec3 ToRight() const", Angles_ToRight );
	METHOD( idAngles, "idVec3 ToUp() const", Angles_ToUp );

	Script_CheckResult( engine->RegisterObjectBehaviour( "trace_t", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION( Trace_Construct ), asCALL_GENERIC ), "trace_t" );
	MEMBER( trace_t, "float fraction", fraction );
	MEMBER( trace_t, "idVec3 endpos", endpos );
	MEMBER( trace_t, "idVec3 point", c.point );
	MEMBER( trace_t, "idVec3 normal", c.normal );
	MEMBER( trace_t, "int contents", c.contents );
}

/*
===============================================================================

	idDict

===============================================================================
*/

static idDict &	Dict_Assign( idDict &self, const idDict &other ) { self = other; return self; }
static void		Dict_Set( idDict &self, const idStr &key, const idStr &value ) { self.Set( key, value ); }
static void		Dict_SetInt( idDict &self, const idStr &key, int value ) { self.SetInt( key, value ); }
static void		Dict_SetFloat( idDict &self, const idStr &key, float value ) { self.SetFloat( key, value ); }
static void		Dict_SetBool( idDict &self, const idStr &key, bool value ) { self.SetBool( key, value ); }
static void		Dict_SetVector( idDict &self, const idStr &key, const idVec3 &value ) { self.SetVector( key, value ); }
static idStr	Dict_GetString( const idDict &self, const idStr &key, const idStr &defaultValue ) { return self.GetString( key, defaultValue ); }
static int		Dict_GetInt( const idDict &self, const idStr &key, int defaultValue ) { return self.FindKey( key ) ? self.GetInt( key ) : defaultValue; }
static float	Dict_GetFloat( const idDict &self, const idStr &key, float defaultValue ) { return self.FindKey( key ) ? self.GetFloat( key ) : defaultValue; }
static bool		Dict_GetBool( const idDict &self, const idStr &key, bool defaultValue ) { return self.FindKey( key ) ? self.GetBool( key ) : defaultValue; }
static idVec3	Dict_GetVector( const idDict &self, const idStr &key, const idVec3 &defaultValue ) { return self.FindKey( key ) ? self.GetVector( key ) : defaultValue; }
static bool		Dict_HasKey( const idDict &self, const idStr &key ) { return self.FindKey( key ) != NULL; }
static void		Dict_Delete( idDict &self, const idStr &key ) { self.Delete( key ); }

/*
================
RegisterDict
================
*/
static void RegisterDict( asIScriptEngine *engine ) {
	DEFAULT_CONSTRUCTOR( idDict );
	CONSTRUCTOR( idDict, "void f( const idDict &in )", const idDict & );
	DESTRUCTOR( idDict );
	METHOD( idDict, "idDict &opAssign( const idDict &in )", Dict_Assign );
	METHOD( idDict, "void Set( const idStr &in key, const idStr &in value )", Dict_Set );
	METHOD( idDict, "void SetInt( const idStr &in key, int value )", Dict_SetInt );
	METHOD( idDict, "void SetFloat( const idStr &in key, float value )", Dict_SetFloat );
	METHOD( idDict, "void SetBool( const idStr &in key, bool value )", Dict_SetBool );
	METHOD( idDict, "void SetVector( const idStr &in key, const idVec3 &in value )", Dict_SetVector );
	METHOD( idDict, "idStr GetString( const idStr &in key, const idStr &in defaultValue = \"\" ) const", Dict_GetString );
	METHOD( idDict, "int GetInt( const idStr &in key, int defaultValue = 0 ) const", Dict_GetInt );
	METHOD( idDict, "float GetFloat( const idStr &in key, float defaultValue = 0 ) const", Dict_GetFloat );
	METHOD( idDict, "bool GetBool( const idStr &in key, bool defaultValue = false ) const", Dict_GetBool );
	METHOD( idDict, "idVec3 GetVector( const idStr &in key, const idVec3 &in defaultValue = idVec3() ) const", Dict_GetVector );
	METHOD( idDict, "bool HasKey( const idStr &in key ) const", Dict_HasKey );
	METHOD( idDict, "void Delete( const idStr &in key )", Dict_Delete );
}

/*
===============================================================================

	Functions

===============================================================================
*/

static void		Api_Print( const idStr &text ) { gameLocal.Printf( "%s\n", text.c_str() ); }
static void		Api_Warning( const idStr &text ) { common->Warning( "%s", text.c_str() ); }
static void		Api_Error( const idStr &text ) { throw idScriptException( text ); }
static float	Api_GetTime( void ) { return MS2SEC( gameLocal.time ); }
static float	Api_GetFrameTime( void ) { return MS2SEC( gameLocal.msec ); }

static int		Api_RandomInt( int max ) { return max > 0 ? gameLocal.random.RandomInt( max ) : 0; }
static float	Api_RandomFloat( void ) { return gameLocal.random.RandomFloat(); }
static float	Api_CRandomFloat( void ) { return gameLocal.random.CRandomFloat(); }
static float	Api_Sin( float a ) { return idMath::Sin( DEG2RAD( a ) ); }
static float	Api_Cos( float a ) { return idMath::Cos( DEG2RAD( a ) ); }
static float	Api_ATan( float y, float x ) { return RAD2DEG( idMath::ATan( y, x ) ); }
static float	Api_Sqrt( float a ) { return a > 0.0f ? idMath::Sqrt( a ) : 0.0f; }
static float	Api_Pow( float a, float b ) { return idMath::Pow( a, b ); }
static float	Api_Fabs( float a ) { return idMath::Fabs( a ); }
static float	Api_Floor( float a ) { return idMath::Floor( a ); }
static float	Api_Ceil( float a ) { return idMath::Ceil( a ); }
static int		Api_MinInt( int a, int b ) { return a < b ? a : b; }
static int		Api_MaxInt( int a, int b ) { return a > b ? a : b; }
static float	Api_MinFloat( float a, float b ) { return a < b ? a : b; }
static float	Api_MaxFloat( float a, float b ) { return a > b ? a : b; }
static float	Api_Clamp( float value, float min, float max ) { return idMath::ClampFloat( min, max, value ); }
static float	Api_TableLookup( const idStr &table, float input ) {
	const idDeclTable *decl = static_cast<const idDeclTable *>( declManager->FindType( DECL_TABLE, table, false ) );
	if ( !decl ) {
		throw idScriptException( va( "there is no table '%s'", table.c_str() ) );
	}
	return decl->TableLookup( input );
}
static float	Api_AngleNormalize180( float a ) { return idMath::AngleNormalize180( a ); }

static idStr	Api_GetCVarString( const idStr &name ) { return cvarSystem->GetCVarString( name ); }
static float	Api_GetCVarFloat( const idStr &name ) { return cvarSystem->GetCVarFloat( name ); }
static void		Api_SetCVar( const idStr &name, const idStr &value ) { cvarSystem->SetCVarString( name, value ); }

static void		Api_FirstPerson( void ) { gameLocal.SetCamera( NULL ); }
static void		Api_StartMusic( const idStr &shader ) { gameSoundWorld->PlayShaderDirectly( shader ); }
static void		Api_CacheSoundShader( const idStr &shader ) { declManager->FindSound( shader ); }
static void		Api_SetGlobalShaderParm( int parm, float value ) {
	if ( parm < 0 || parm >= MAX_GLOBAL_SHADER_PARMS ) {
		throw idScriptException( va( "shader parm %d is out of range", parm ) );
	}
	gameLocal.globalShaderParms[ parm ] = value;
}

/*
================
Api_FadeTo
================
*/
static void Api_FadeTo( const idVec3 &color, float alpha, float time ) {
	idPlayer *player = gameLocal.GetLocalPlayer();
	if ( player ) {
		player->playerView.Fade( idVec4( color.x, color.y, color.z, alpha ), SEC2MS( time ) );
	}
}

static idStr	Api_GetPersistentArg( const idStr &key ) { return gameLocal.persistentLevelInfo.GetString( key ); }
static void	Api_SetPrefabEnabled( const idStr &name, bool enabled ) { gameLocal.levelPrefabs.SetEnabled( name, enabled ); }
static bool	Api_IsPrefabEnabled( const idStr &name ) { return gameLocal.levelPrefabs.IsEnabled( name ); }
static int		Api_GetNumDecls( const idStr &type ) { return gameLocal.scriptSystem.GetNumDecls( type ); }
static void		Api_SetPersistentArg( const idStr &key, const idStr &value ) { gameLocal.persistentLevelInfo.Set( key, value ); }

static idVec4	DebugColor( const idVec3 &color ) { return idVec4( color.x, color.y, color.z, 0.0f ); }
static void		Api_DebugLine( const idVec3 &color, const idVec3 &start, const idVec3 &end, float time ) {
	gameRenderWorld->DebugLine( DebugColor( color ), start, end, SEC2MS( time ) );
}
static void		Api_DebugArrow( const idVec3 &color, const idVec3 &start, const idVec3 &end, int size, float time ) {
	gameRenderWorld->DebugArrow( DebugColor( color ), start, end, size, SEC2MS( time ) );
}
static void		Api_DebugBounds( const idVec3 &color, const idVec3 &mins, const idVec3 &maxs, float time ) {
	gameRenderWorld->DebugBounds( DebugColor( color ), idBounds( mins, maxs ), vec3_origin, SEC2MS( time ) );
}
static void		Api_DebugText( const idStr &text, const idVec3 &origin, float scale, const idVec3 &color, float time ) {
	idPlayer *player = gameLocal.GetLocalPlayer();
	if ( player ) {
		gameRenderWorld->DrawText( text, origin, scale, DebugColor( color ), player->viewAngles.ToMat3(), 1, SEC2MS( time ) );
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

static void		Api_Wait( float time ) { NeedThread()->WaitMS( SEC2MS( time ) ); }
static void		Api_WaitFrame( void ) { NeedThread()->WaitMS( 1 ); }
static void		Api_WaitForThread( int num ) { NeedThread()->WaitForThread( num ); }
static void		Api_KillThread( int num ) { gameLocal.scriptSystem.KillThread( num ); }

/*
================
GetThreadFunction

Returns the function that was passed as a threadFunc_t
================
*/
static asIScriptFunction *GetThreadFunction( asIScriptGeneric *gen, int parm ) {
	asIScriptFunction *function = static_cast<asIScriptFunction *>( gen->GetArgAddress( parm ) );
	if ( !function ) {
		throw idScriptException( "needs a function, but got null" );
	}
	if ( function->GetFuncType() == asFUNC_DELEGATE && !( function->GetDelegateObjectType()->GetFlags() & asOBJ_SCRIPT_OBJECT ) ) {
		throw idScriptException( "only functions of script classes can be threads" );
	}
	return function;
}

/*
================
Api_StartThread
================
*/
static void Api_StartThread( asIScriptGeneric *gen ) {
	gen->SetReturnDWord( gameLocal.scriptSystem.StartThread( GetThreadFunction( gen, 0 ) ) );
}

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

/*
================
Native_FindDecl
================
*/
static void Native_FindDecl( asIScriptGeneric *gen ) {
	asIScriptObject *instance = gameLocal.scriptSystem.FindDecl( *static_cast<idStr *>( gen->GetArgAddress( 0 ) ), *static_cast<idStr *>( gen->GetArgAddress( 1 ) ) );

	if ( instance ) {
		instance->AddRef();
	}
	*static_cast<asIScriptObject **>( gen->GetArgAddress( 2 ) ) = instance;
}

/*
================
Native_GetDecl
================
*/
static void Native_GetDecl( asIScriptGeneric *gen ) {
	asIScriptObject *instance = gameLocal.scriptSystem.GetDecl( *static_cast<idStr *>( gen->GetArgAddress( 0 ) ), gen->GetArgDWord( 1 ) );

	if ( instance ) {
		instance->AddRef();
	}
	*static_cast<asIScriptObject **>( gen->GetArgAddress( 2 ) ) = instance;
}

/*
================
Native_GetDamageValue
================
*/
static void Native_GetDamageValue( asIScriptGeneric *gen ) {
	const char *name = *static_cast<idStr *>( gen->GetArgAddress( 0 ) );
	const idDeclDamage *decl = static_cast<const idDeclDamage *>( name[ 0 ] ? declManager->FindType( DECL_DAMAGE, name, false ) : NULL );

	if ( !decl ) {
		throw idScriptException( "this damage isn't from a file" );
	}
	decl->GetScriptValue( gen->GetArgDWord( 1 ), gen->GetArgAddress( 2 ) );
}

/*
================
NeedEntity
================
*/
static idEntity *NeedEntity( int id ) {
	idEntity *ent = Script_EntityForId( id );
	if ( !ent ) {
		throw idScriptException( "needs an entity, but got null" );
	}
	return ent;
}

static bool		Native_IsValid( int id ) {
	const idEntity *ent = gameLocal.entities[ id & ( MAX_GENTITIES - 1 ) ];
	return id && ent && gameLocal.GetSpawnId( ent ) == id;
}
static int		Native_GetHealth( int id ) { return NeedEntity( id )->health; }
static void		Native_SetHealth( int id, int value ) { NeedEntity( id )->health = value; }
static int		Native_FindEntity( const idStr &name ) { return Script_IdForEntity( gameLocal.FindEntity( name ) ); }
static int		Native_GetLocalPlayer( void ) { return Script_IdForEntity( gameLocal.GetLocalPlayer() ); }
static int		Native_GetPlayer( int num ) {
	return Script_IdForEntity( num >= 0 && num < MAX_CLIENTS ? gameLocal.entities[ num ] : NULL );
}
static int		Native_GetWorld( void ) { return Script_IdForEntity( gameLocal.world ); }

static bool		Api_IsServer( void ) { return !gameLocal.isClient; }
static bool		Api_IsClient( void ) { return gameLocal.isClient; }
static bool		Api_IsMultiplayer( void ) { return gameLocal.isMultiplayer; }
static int		Native_GetOwningPlayer( int id ) { return Script_IdForEntity( NeedEntity( id )->GetOwningPlayer() ); }

/*
================
Native_SetOwningPlayer
================
*/
static void Native_SetOwningPlayer( int id, int player ) {
	idEntity *ent = NeedEntity( id );
	if ( gameLocal.isClient ) {
		throw idScriptException( "only the server can say who owns an entity" );
	}
	if ( ent->IsType( idPlayer::Type ) ) {
		throw idScriptException( "a player always owns itself" );
	}
	ent->SetOwningPlayer( Script_IdForEntity( Script_EntityForId( player ) ) );
}

/*
================
Native_CallRemote
================
*/
static bool Native_CallRemote( int id, int index ) {
	return gameLocal.scriptSystem.GetNetwork().CallRemote( NeedEntity( id ), index );
}

/*
================
Native_SpawnEntity
================
*/
static int Native_SpawnEntity( const idStr &classname, const idDict &args ) {
	idEntity *	ent;
	idDict		spawnArgs = args;

	if ( gameLocal.isClient && gameLocal.GameState() == GAMESTATE_ACTIVE ) {
		// it would take the number of an entity that the server spawns
		throw idScriptException( "a client can't spawn entities, only the server can" );
	}
	spawnArgs.Set( "classname", classname );
	gameLocal.SpawnEntityDef( spawnArgs, &ent );
	return Script_IdForEntity( ent );
}

/*
================
Native_Trigger
================
*/
static void Native_Trigger( int id ) {
	idEntity *ent = NeedEntity( id );

	ent->Signal( SIG_TRIGGER );
	ent->ProcessEvent( &EV_Activate, gameLocal.GetLocalPlayer() );
	ent->TriggerGuis();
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

/*
================
Native_SetSignal
================
*/
static void Native_SetSignal( asIScriptGeneric *gen ) {
	const signalNum_t signalnum = NeedSignal( gen->GetArgDWord( 1 ) );
	gameLocal.scriptSystem.SetSignal( NeedEntity( gen->GetArgDWord( 0 ) ), signalnum, GetThreadFunction( gen, 2 ) );
}

static void		Native_ClearSignal( int id, int signalnum ) { gameLocal.scriptSystem.ClearSignal( NeedEntity( id ), NeedSignal( signalnum ) ); }

/*
================
GetBool
================
*/
static bool &GetBool( int id, int index ) {
	idEntity *ent = NeedEntity( id );
	return ent->*( Script_GetBools( ent->GetType() )[ index ].member );
}

static bool		Native_GetBool( int id, int index ) { return GetBool( id, index ); }
static void		Native_SetBool( int id, int index, bool value ) { GetBool( id, index ) = value; }

/*
================
Native_WaitFor

Entities that are moving or playing something call ObjectMoveDone when they are done
================
*/
static void Native_WaitFor( int id ) {
	idScriptThread *thread = NeedThread();
	idEntity *ent = NeedEntity( id );

	idScriptEventReturn result;
	if ( ent->RespondsTo( EV_SetCallback ) ) {
		ent->ProcessEvent( &EV_SetCallback );
	}
	if ( result.intValue ) {
		thread->WaitForEntity( ent );
	}
}

/*
================
Native_SetCamera
================
*/
static void Native_SetCamera( int id ) {
	idEntity *ent = NeedEntity( id );
	if ( !ent->IsType( idCamera::Type ) ) {
		throw idScriptException( va( "'%s' isn't a camera", ent->GetName() ) );
	}
	gameLocal.SetCamera( static_cast<idCamera *>( ent ) );
}

/*
================
Native_TracePoint
================
*/
static trace_t Native_TracePoint( const idVec3 &start, const idVec3 &end, int contentMask, int passEntity ) {
	trace_t trace;
	gameLocal.clip.TracePoint( trace, start, end, contentMask, Script_EntityForId( passEntity ) );
	return trace;
}

/*
================
Native_TraceBounds
================
*/
static trace_t Native_TraceBounds( const idVec3 &start, const idVec3 &end, const idVec3 &mins, const idVec3 &maxs, int contentMask, int passEntity ) {
	trace_t trace;
	gameLocal.clip.TraceBounds( trace, start, end, idBounds( mins, maxs ), contentMask, Script_EntityForId( passEntity ) );
	return trace;
}

/*
================
Native_GetTraceEntity
================
*/
static int Native_GetTraceEntity( const trace_t &trace ) {
	return trace.fraction < 1.0f || trace.c.entityNum != ENTITYNUM_NONE ? Script_IdForEntity( gameLocal.GetTraceEntity( trace ) ) : 0;
}

/*
================
Native_Damage
================
*/
static void Native_Damage( int target, int inflictor, int attacker, const idVec3 &dir, const idStr &damageDef, float scale ) {
	NeedEntity( target )->Damage( Script_EntityForId( inflictor ), Script_EntityForId( attacker ), dir, damageDef, scale, INVALID_JOINT );
}

/*
================
Native_RadiusDamage
================
*/
static void Native_RadiusDamage( const idVec3 &origin, int inflictor, int attacker, int ignore, const idStr &damageDef, float power ) {
	idEntity *ignoreEnt = Script_EntityForId( ignore );
	gameLocal.RadiusDamage( origin, Script_EntityForId( inflictor ), Script_EntityForId( attacker ), ignoreEnt, ignoreEnt, damageDef, power );
}

/*
================
RegisterFunctions
================
*/
static void RegisterFunctions( asIScriptEngine *engine ) {
	FUNCTION( "void Print( const idStr &in text )", Api_Print );
	FUNCTION( "void Warning( const idStr &in text )", Api_Warning );
	FUNCTION( "void Error( const idStr &in text )", Api_Error );
	FUNCTION( "float GetTime()", Api_GetTime );
	FUNCTION( "float GetFrameTime()", Api_GetFrameTime );

	// where the script runs
	FUNCTION( "bool IsServer()", Api_IsServer );
	FUNCTION( "bool IsClient()", Api_IsClient );
	FUNCTION( "bool IsMultiplayer()", Api_IsMultiplayer );

	// threads
	Script_CheckResult( engine->RegisterFuncdef( "void threadFunc_t()" ), "threadFunc_t" );
	Script_CheckResult( engine->RegisterGlobalFunction( "int StartThread( threadFunc_t @+function )", asFUNCTION( Api_StartThread ), asCALL_GENERIC ), "StartThread" );
	FUNCTION( "void KillThread( int thread )", Api_KillThread );
	FUNCTION( "void Wait( float seconds )", Api_Wait );
	FUNCTION( "void WaitFrame()", Api_WaitFrame );
	FUNCTION( "void WaitForThread( int thread )", Api_WaitForThread );

	// math, angles are in degrees
	FUNCTION( "int RandomInt( int max )", Api_RandomInt );
	FUNCTION( "float RandomFloat()", Api_RandomFloat );
	FUNCTION( "float CRandomFloat()", Api_CRandomFloat );
	FUNCTION( "float Sin( float angle )", Api_Sin );
	FUNCTION( "float Cos( float angle )", Api_Cos );
	FUNCTION( "float ATan( float y, float x )", Api_ATan );
	FUNCTION( "float Sqrt( float a )", Api_Sqrt );
	FUNCTION( "float Pow( float a, float b )", Api_Pow );
	FUNCTION( "float Fabs( float a )", Api_Fabs );
	FUNCTION( "float Floor( float a )", Api_Floor );
	FUNCTION( "float Ceil( float a )", Api_Ceil );
	FUNCTION( "int Min( int a, int b )", Api_MinInt );
	FUNCTION( "int Max( int a, int b )", Api_MaxInt );
	FUNCTION( "float Min( float a, float b )", Api_MinFloat );
	FUNCTION( "float Max( float a, float b )", Api_MaxFloat );
	FUNCTION( "float Clamp( float value, float min, float max )", Api_Clamp );
	FUNCTION( "float AngleNormalize180( float angle )", Api_AngleNormalize180 );
	FUNCTION( "float TableLookup( const idStr &in table, float input )", Api_TableLookup );

	FUNCTION( "idStr GetCVarString( const idStr &in name )", Api_GetCVarString );
	FUNCTION( "float GetCVarFloat( const idStr &in name )", Api_GetCVarFloat );
	FUNCTION( "void SetCVar( const idStr &in name, const idStr &in value )", Api_SetCVar );

	FUNCTION( "void FirstPerson()", Api_FirstPerson );
	FUNCTION( "void FadeTo( const idVec3 &in color, float alpha, float seconds )", Api_FadeTo );
	FUNCTION( "void StartMusic( const idStr &in soundShader )", Api_StartMusic );
	FUNCTION( "void CacheSoundShader( const idStr &in soundShader )", Api_CacheSoundShader );
	FUNCTION( "void SetGlobalShaderParm( int parm, float value )", Api_SetGlobalShaderParm );

	// kept from one map to the next
	FUNCTION( "idStr GetPersistentArg( const idStr &in key )", Api_GetPersistentArg );
	FUNCTION( "void SetPrefabEnabled( const idStr &in name, bool enabled )", Api_SetPrefabEnabled );
	FUNCTION( "bool IsPrefabEnabled( const idStr &in name )", Api_IsPrefabEnabled );
	FUNCTION( "int GetNumDecls( const idStr &in type )", Api_GetNumDecls );
	FUNCTION( "void SetPersistentArg( const idStr &in key, const idStr &in value )", Api_SetPersistentArg );

	FUNCTION( "void DebugLine( const idVec3 &in color, const idVec3 &in start, const idVec3 &in end, float seconds = 0 )", Api_DebugLine );
	FUNCTION( "void DebugArrow( const idVec3 &in color, const idVec3 &in start, const idVec3 &in end, int size, float seconds = 0 )", Api_DebugArrow );
	FUNCTION( "void DebugBounds( const idVec3 &in color, const idVec3 &in mins, const idVec3 &in maxs, float seconds = 0 )", Api_DebugBounds );
	FUNCTION( "void DebugText( const idStr &in text, const idVec3 &in origin, float scale, const idVec3 &in color, float seconds = 0 )", Api_DebugText );

	engine->SetDefaultNamespace( "__native" );
	Script_CheckResult( engine->RegisterGlobalFunction( "void SetSignal( int id, int signal, threadFunc_t @+function )", asFUNCTION( Native_SetSignal ), asCALL_GENERIC ), "SetSignal" );
	FUNCTION( "void ClearSignal( int id, int signal )", Native_ClearSignal );
	FUNCTION( "bool GetBool( int id, int index )", Native_GetBool );
	FUNCTION( "void SetBool( int id, int index, bool value )", Native_SetBool );
	Script_CheckResult( engine->RegisterGlobalFunction( "void GetInstance( int id, ?&out instance )", asFUNCTION( Native_GetInstance ), asCALL_GENERIC ), "GetInstance" );
	Script_CheckResult( engine->RegisterGlobalFunction( "void FindDecl( const idStr &in type, const idStr &in name, ?&out instance )", asFUNCTION( Native_FindDecl ), asCALL_GENERIC ), "FindDecl" );
	Script_CheckResult( engine->RegisterGlobalFunction( "void GetDecl( const idStr &in type, int index, ?&out instance )", asFUNCTION( Native_GetDecl ), asCALL_GENERIC ), "GetDecl" );
	Script_CheckResult( engine->RegisterGlobalFunction( "void GetDamageValue( const idStr &in name, int index, ?&out value )", asFUNCTION( Native_GetDamageValue ), asCALL_GENERIC ), "GetDamageValue" );
	FUNCTION( "bool IsValid( int id )", Native_IsValid );
	FUNCTION( "int GetHealth( int id )", Native_GetHealth );
	FUNCTION( "void SetHealth( int id, int value )", Native_SetHealth );
	FUNCTION( "int FindEntity( const idStr &in name )", Native_FindEntity );
	FUNCTION( "int SpawnEntity( const idStr &in classname, const idDict &in args )", Native_SpawnEntity );
	FUNCTION( "int GetLocalPlayer()", Native_GetLocalPlayer );
	FUNCTION( "int GetPlayer( int num )", Native_GetPlayer );
	FUNCTION( "int GetWorld()", Native_GetWorld );
	FUNCTION( "int GetOwningPlayer( int id )", Native_GetOwningPlayer );
	FUNCTION( "void SetOwningPlayer( int id, int player )", Native_SetOwningPlayer );
	FUNCTION( "bool CallRemote( int id, int index )", Native_CallRemote );
	FUNCTION( "void Trigger( int id )", Native_Trigger );
	FUNCTION( "void WaitFor( int id )", Native_WaitFor );
	FUNCTION( "void SetCamera( int id )", Native_SetCamera );
	FUNCTION( "trace_t TracePoint( const idVec3 &in start, const idVec3 &in end, int contentMask, int passEntity )", Native_TracePoint );
	FUNCTION( "trace_t TraceBounds( const idVec3 &in start, const idVec3 &in end, const idVec3 &in mins, const idVec3 &in maxs, int contentMask, int passEntity )", Native_TraceBounds );
	FUNCTION( "int GetTraceEntity( const trace_t &in trace )", Native_GetTraceEntity );
	FUNCTION( "void Damage( int target, int inflictor, int attacker, const idVec3 &in dir, const idStr &in damageDef, float scale )", Native_Damage );
	FUNCTION( "void RadiusDamage( const idVec3 &in origin, int inflictor, int attacker, int ignore, const idStr &in damageDef, float power )", Native_RadiusDamage );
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
	RegisterFunctions( engine );
	Script_RegisterConsoleApi( engine );
	Script_RegisterServerApi( engine );
}

/*
================
Script_ShutdownApi
================
*/
void Script_ShutdownApi( void ) {
	scriptStrings.Clear();
}
