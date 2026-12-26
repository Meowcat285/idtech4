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

/*
===============================================================================

	Makes AngelScript's generic functions from C++ functions

	SCRIPT_FUNCTION( function )			for a global function
	SCRIPT_METHOD( function )			for a method, the first parameter is the object
	SCRIPT_CONSTRUCTOR( type, ... )		with the types of the parameters
	SCRIPT_DESTRUCTOR( type )

	Objects have to be passed as references, but can be returned by value.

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

template< class type >
struct idScriptArg {
	static type Get( asIScriptGeneric *gen, int i ) { return *static_cast<type *>( gen->GetAddressOfArg( i ) ); }
};

template< class type >
struct idScriptArg< type & > {
	static type &Get( asIScriptGeneric *gen, int i ) { return **static_cast<type **>( gen->GetAddressOfArg( i ) ); }
};

template< class functionType, functionType function >
struct idScriptWrapper;

template< class returnType, class... args, returnType ( *function )( args... ) >
struct idScriptWrapper< returnType ( * )( args... ), function > {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		new( gen->GetAddressOfReturnLocation() ) returnType( function( idScriptArg< args >::Get( gen, i )... ) );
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
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		new( gen->GetAddressOfReturnLocation() ) returnType( function( *static_cast<self *>( gen->GetObject() ), idScriptArg< args >::Get( gen, i )... ) );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

// functions like operator+= that return a reference
template< class returnType, class self, class... args, returnType &( *function )( self &, args... ) >
struct idScriptMethodWrapper< returnType &( * )( self &, args... ), function > {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		gen->SetReturnAddress( &function( *static_cast<self *>( gen->GetObject() ), idScriptArg< args >::Get( gen, i )... ) );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class self, class... args, void ( *function )( self &, args... ) >
struct idScriptMethodWrapper< void ( * )( self &, args... ), function > {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		function( *static_cast<self *>( gen->GetObject() ), idScriptArg< args >::Get( gen, i )... );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class type, class... args >
struct idScriptConstructor {
	template< int... i >
	static void Call( asIScriptGeneric *gen, idScriptIndices< i... > ) {
		new( gen->GetObject() ) type( idScriptArg< args >::Get( gen, i )... );
	}
	static void Function( asIScriptGeneric *gen ) {
		Call( gen, typename idScriptMakeIndices< sizeof...( args ) >::type() );
	}
};

template< class type >
struct idScriptDestructor {
	static void Function( asIScriptGeneric *gen ) {
		static_cast<type *>( gen->GetObject() )->~type();
	}
};

#define SCRIPT_FUNCTION( function )		asFUNCTION( ( idScriptWrapper< decltype( &function ), &function >::Function ) )
#define SCRIPT_METHOD( function )		asFUNCTION( ( idScriptMethodWrapper< decltype( &function ), &function >::Function ) )
#define SCRIPT_CONSTRUCTOR( ... )		asFUNCTION( ( idScriptConstructor< __VA_ARGS__ >::Function ) )
#define SCRIPT_DESTRUCTOR( type )		asFUNCTION( ( idScriptDestructor< type >::Function ) )

#endif /* !__SCRIPTWRAPPER_H__ */
