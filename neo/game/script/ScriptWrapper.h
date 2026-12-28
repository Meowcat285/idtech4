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

#ifndef __SCRIPTWRAPPER_H__
#define __SCRIPTWRAPPER_H__

#include <angelscript.h>
#include <new>
#include <type_traits>

#include "Entity.h"
#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptTypes.h"

/*
===============================================================================

	Functions and methods that scripts can use

	A function is written once, and what scripts see is made from its parameters:

		SCRIPT_FUNCTION( void, Explode, ( idEntity &ent, float power DEFAULT( 1 ) ) ) {
			...
		}

	A method names the class, and the first parameter is the object. It can be one
	of the types with the mark SCRIPT_TYPE or an entity class:

		SCRIPT_METHOD( float, idBobber, GetHeight, ( const idBobber &self ) ) {
			...
		}

	A constructor returns the new object. SCRIPT_CONVERSION is a constructor that scripts
	have to write out, so that a number doesn't become a text by accident. A factory is
	the constructor of a reference type and returns a pointer:

		SCRIPT_CONSTRUCTOR( idVec3, ( float x, float y, float z ) ) { return idVec3( x, y, z ); }
		SCRIPT_CONVERSION( idStr, ( int value ) ) { return idStr( value ); }
		SCRIPT_FACTORY( idScriptCVar, ( const idStr &name ) ) { ... }

	SCRIPT_FUNCDEF( void, cmdFunction_t, ( const idCmdArgs &args ) ) is the type of a
	function in a script that C++ can call. A parameter for one is written like
	SCRIPT_CALLBACK( cmdFunction_t ) *function.

	const type &	an object that is only read, like const idStr &
	class &			an entity. The script gets an error if it is null
	class *			an entity that can be null
	threadFunc_t *	a function that can be started as a thread
	SCRIPT_ARRAY( type )	an array<type>, used like const SCRIPT_ARRAY( idStr ) &
	DEFAULT( x )	the value that scripts can leave out, written like in a script

	Functions can return the same types, objects by value and entities as pointers.
	The names of the parameters are shown to people who write scripts.

	Script classes for entities only exist in the scripts and not in the engine. So
	functions that use them are added in the namespace __native, with spawn ids in
	place of the entities, and scripts call a generated function that converts them.

===============================================================================
*/

#define DEFAULT( value )
#define SCRIPT_ARRAY( type )				CScriptArray
#define SCRIPT_CALLBACK( name )				asIScriptFunction

#define SCRIPT_FUNCTION( returnType, name, parms )												\
	static returnType Api_##name parms;															\
	static idScriptFunctionDef SCRIPT_UNIQUE_NAME( scriptFunction_, __LINE__ )( SCRIPT_DEF_FUNCTION, NULL, #returnType, #name, #parms,	\
		idScriptWrapper< returnType ( * )parms, &Api_##name >::Function );						\
	static returnType Api_##name parms

#define SCRIPT_METHOD( returnType, nameofclass, name, parms )									\
	static returnType nameofclass##_##name parms;												\
	static idScriptFunctionDef SCRIPT_UNIQUE_NAME( scriptFunction_, __LINE__ )( SCRIPT_DEF_FUNCTION, #nameofclass, #returnType, #name, #parms,	\
		idScriptMethodWrapper< returnType ( * )parms, &nameofclass##_##name >::Function );		\
	static returnType nameofclass##_##name parms

// parmText is made from parms before DEFAULT and the others are gone
#define SCRIPT_CONSTRUCTOR_DEF( kind, nameofclass, parms, parmText )							\
	static nameofclass nameofclass##_Construct parms;											\
	static idScriptFunctionDef SCRIPT_UNIQUE_NAME( scriptFunction_, __LINE__ )( kind, #nameofclass, "void", "", parmText,	\
		idScriptConstructorWrapper< nameofclass ( * )parms, &nameofclass##_Construct >::Function );	\
	static nameofclass nameofclass##_Construct parms

#define SCRIPT_CONSTRUCTOR( nameofclass, parms )	SCRIPT_CONSTRUCTOR_DEF( SCRIPT_DEF_CONSTRUCTOR, nameofclass, parms, #parms )
#define SCRIPT_CONVERSION( nameofclass, parms )		SCRIPT_CONSTRUCTOR_DEF( SCRIPT_DEF_CONVERSION, nameofclass, parms, #parms )

#define SCRIPT_FACTORY( nameofclass, parms )													\
	static nameofclass *nameofclass##_Create parms;												\
	static idScriptFunctionDef SCRIPT_UNIQUE_NAME( scriptFunction_, __LINE__ )( SCRIPT_DEF_FACTORY, #nameofclass, #nameofclass " *", "", #parms,	\
		idScriptWrapper< nameofclass *( * )parms, &nameofclass##_Create >::Function );			\
	static nameofclass *nameofclass##_Create parms

#define SCRIPT_FUNCDEF( returnType, name, parms )												\
	static idScriptFunctionDef name##_scriptFuncdef( SCRIPT_DEF_FUNCDEF, NULL, #returnType, #name, #parms, NULL );

typedef asIScriptFunction	threadFunc_t;
typedef asIScriptObject		scriptDecl_t;		// a function that returns a pointer to one returns an idDecl to the script

typedef enum {
	SCRIPT_DEF_FUNCTION,						// or a method, if there is a class
	SCRIPT_DEF_CONSTRUCTOR,
	SCRIPT_DEF_CONVERSION,						// a constructor that scripts have to write out
	SCRIPT_DEF_FACTORY,
	SCRIPT_DEF_FUNCDEF
} scriptDefKind_t;

typedef struct {
	idStr					type;				// name of the type in scripts
	idStr					name;
	idStr					defaultValue;
	bool					isConst;
	bool					isReference;
	bool					isPointer;
	bool					isEntity;
} scriptParm_t;

// registers a function while the program starts
class idScriptFunctionDef {
public:
							idScriptFunctionDef( scriptDefKind_t kind, const char *className, const char *returnType, const char *name, const char *parms, void ( *function )( asIScriptGeneric *gen ) );

	static void				RegisterFuncdefs( asIScriptEngine *engine );
	static void				Register( asIScriptEngine *engine );
	static bool				HasDefaultConstructor( const char *className );
							// adds the functions that need to convert entities or decls to the source of the script classes
	static void				GenerateFunctions( idStr &source );
	static void				GenerateMethods( const char *className, idStr &source );

private:
	scriptDefKind_t			kind;
	const char *			className;			// NULL for a function
	const char *			returnType;
	const char *			name;
	const char *			parms;
	void					( *function )( asIScriptGeneric *gen );
	idScriptFunctionDef *	next;

	static idScriptFunctionDef *functions;

	static void				GetSorted( idList<const idScriptFunctionDef *> &list );
	static int				Compare( const idScriptFunctionDef * const *a, const idScriptFunctionDef * const *b );
							// splits up the text of the parameters
	void					GetParms( idList<scriptParm_t> &list, scriptParm_t &result ) const;
							// true if scripts can't call it directly
	bool					IsNative( const idList<scriptParm_t> &list, const scriptParm_t &result ) const;
	idStr					GetNativeName( void ) const;
	idStr					GetDecl( void ) const;
	void					Generate( idStr &source ) const;
};

/*
===============================================================================

	Makes AngelScript's generic functions from C++ functions

	SCRIPT_WRAP( function )				for a global function

===============================================================================
*/

template< int... numbers >
struct idScriptIndices {};

template< int count, int... numbers >
struct idScriptMakeIndices : idScriptMakeIndices< count - 1, count - 1, numbers... > {};

template< int... numbers >
struct idScriptMakeIndices< 0, numbers... > {
	typedef idScriptIndices< numbers... > type;
};

// true for idEntity and everything that inherits from it
template< class type >
struct idScriptIsEntity {
	static const bool value = std::is_base_of< idEntity, type >::value;
};

// returns NULL for id 0
template< class type >
type *Script_EntityOfClass( int id ) {
	idEntity *ent = Script_EntityForId( id );
	if ( ent && !ent->IsType( type::Type ) ) {
		throw idScriptException( va( "'%s' isn't an entity of the class %s", ent->GetName(), type::Type.classname ) );
	}
	return static_cast<type *>( ent );
}

template< class type >
struct idScriptArg {
	static type Get( asIScriptGeneric *gen, int i ) { return *static_cast<type *>( gen->GetAddressOfArg( i ) ); }
};

template< class type, bool isEntity >
struct idScriptReferenceArg {
	static type &Get( asIScriptGeneric *gen, int i ) { return **static_cast<type **>( gen->GetAddressOfArg( i ) ); }
};

template< class type >
struct idScriptReferenceArg< type, true > {
	static type &Get( asIScriptGeneric *gen, int i ) {
		type *ent = Script_EntityOfClass< typename std::remove_const< type >::type >( gen->GetArgDWord( i ) );
		if ( !ent ) {
			throw idScriptException( "needs an entity, but got null" );
		}
		return *ent;
	}
};

template< class type >
struct idScriptArg< type & > : idScriptReferenceArg< type, idScriptIsEntity< type >::value > {};

template< class type >
struct idScriptArg< type * > {
	static_assert( idScriptIsEntity< type >::value, "script functions can only have pointers to entities and to functions" );
	static type *Get( asIScriptGeneric *gen, int i ) { return Script_EntityOfClass< typename std::remove_const< type >::type >( gen->GetArgDWord( i ) ); }
};

template<>
struct idScriptArg< threadFunc_t * > {
	static threadFunc_t *Get( asIScriptGeneric *gen, int i ) { return Script_NeedThreadFunction( gen, i ); }
};

template< class type >
struct idScriptReturn {
	static void Set( asIScriptGeneric *gen, const type &value ) { new( gen->GetAddressOfReturnLocation() ) type( value ); }
};

// functions like operator+= that return a reference
template< class type >
struct idScriptReturn< type & > {
	static void Set( asIScriptGeneric *gen, type &value ) { gen->SetReturnAddress( const_cast<typename std::remove_const< type >::type *>( &value ) ); }
};

template< class type, bool isEntity >
struct idScriptPointerReturn {
	static void Set( asIScriptGeneric *gen, type *value ) { gen->SetReturnAddress( value ); }
};

template< class type >
struct idScriptPointerReturn< type, true > {
	static void Set( asIScriptGeneric *gen, type *value ) { gen->SetReturnDWord( Script_IdForEntity( value ) ); }
};

template< class type >
struct idScriptReturn< type * > : idScriptPointerReturn< type, idScriptIsEntity< type >::value > {};

// objects of script classes are returned with a parameter after the others, because the engine doesn't know the class
template<>
struct idScriptReturn< asIScriptObject * > {
	static void Set( asIScriptGeneric *gen, asIScriptObject *value ) {
		if ( value ) {
			value->AddRef();
		}
		*static_cast<asIScriptObject **>( gen->GetArgAddress( gen->GetArgCount() - 1 ) ) = value;
	}
};

// the object that a method is called for. Methods of entities are functions with the spawn id as the first parameter
template< class type, bool isEntity >
struct idScriptSelf {
	static const int NUM_ARGS = 0;
	static type &Get( asIScriptGeneric *gen ) { return *static_cast<type *>( gen->GetObject() ); }
};

template< class type >
struct idScriptSelf< type, true > {
	static const int NUM_ARGS = 1;
	static type &Get( asIScriptGeneric *gen ) { return *static_cast<type *>( Script_NeedSelf( gen->GetArgDWord( 0 ) ) ); }
};

template< class functionType, functionType function >
struct idScriptWrapper;

template< class returnType, class... args, returnType ( *function )( args... ) >
struct idScriptWrapper< returnType ( * )( args... ), function > {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		idScriptReturn< returnType >::Set( gen, function( idScriptArg< args >::Get( gen, i )... ) );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class... args, void ( *function )( args... ) >
struct idScriptWrapper< void ( * )( args... ), function > {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		function( idScriptArg< args >::Get( gen, i )... );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class functionType, functionType function >
struct idScriptMethodWrapper;

template< class returnType, class self, class... args, returnType ( *function )( self &, args... ) >
struct idScriptMethodWrapper< returnType ( * )( self &, args... ), function > {
	typedef idScriptSelf< self, idScriptIsEntity< self >::value > selfArg;

	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		idScriptReturn< returnType >::Set( gen, function( selfArg::Get( gen ), idScriptArg< args >::Get( gen, i + selfArg::NUM_ARGS )... ) );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class self, class... args, void ( *function )( self &, args... ) >
struct idScriptMethodWrapper< void ( * )( self &, args... ), function > {
	typedef idScriptSelf< self, idScriptIsEntity< self >::value > selfArg;

	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		function( selfArg::Get( gen ), idScriptArg< args >::Get( gen, i + selfArg::NUM_ARGS )... );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class functionType, functionType function >
struct idScriptConstructorWrapper;

template< class type, class... args, type ( *function )( args... ) >
struct idScriptConstructorWrapper< type ( * )( args... ), function > {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		new( gen->GetObject() ) type( function( idScriptArg< args >::Get( gen, i )... ) );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

#define SCRIPT_WRAP( function )			asFUNCTION( ( idScriptWrapper< decltype( &function ), &function >::Function ) )

#endif /* !__SCRIPTWRAPPER_H__ */
