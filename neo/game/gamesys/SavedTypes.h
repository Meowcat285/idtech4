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

#ifndef __SAVEDTYPES_H__
#define __SAVEDTYPES_H__

#include <type_traits>

#include "idlib/math/Interpolate.h"
#include "idlib/Reflection.h"
#include "framework/DeclFX.h"
#include "framework/DeclParticle.h"
#include "framework/DeclSkin.h"
#include "gamesys/SaveGame.h"

/*
===============================================================================

	How variables of classes with SAVE_MEMBERS are saved, see idlib/ReflectionMarks.h

	Save_WriteValue and Save_ReadValue choose the functions of idSaveGame and
	idRestoreGame by the C++ type. Structs and classes of any other type work if they
	have these functions:

		void		Save( idSaveGame *savefile ) const;
		void		Restore( idRestoreGame *savefile );

===============================================================================
*/

typedef struct savedType_s {
	idStr					( *getName )( void );		// a variable is only restored if this is the same
	void					( *write )( idSaveGame *savefile, const void *value );
	void					( *read )( idRestoreGame *savefile, void *value );
} savedType_t;

template< class type >
struct idIsList : std::false_type {};
template< class element >			// std::true_type has a member that is called type
struct idIsList< idList<element> > : std::true_type { typedef element element_t; };

template< class type >
struct idIsInterpolate : std::false_type {};
template< class element >
struct idIsInterpolate< idInterpolate<element> > : std::true_type { typedef element element_t; };

template< class type >
constexpr bool Save_HasFunctions = requires( type &value, idSaveGame *savefile, idRestoreGame *restorefile ) {
	const_cast<const type &>( value ).Save( savefile );
	value.Restore( restorefile );
};

/*
================
Save_GetTypeName
================
*/
template< class type >
idStr Save_GetTypeName( void ) {
	if constexpr( std::is_array_v< type > ) {
		return va( "%s[%d]", Save_GetTypeName< std::remove_extent_t< type > >().c_str(), static_cast<int>( std::extent_v< type > ) );
	} else if constexpr( idIsList< type >::value ) {
		return va( "list of %s", Save_GetTypeName< typename idIsList< type >::element_t >().c_str() );
	} else if constexpr( std::is_pointer_v< type > ) {
		return std::is_base_of_v< idClass, std::remove_pointer_t< type > > ? "object" : "asset";
	} else if constexpr( std::is_enum_v< type > ) {
		return "int";
	} else if constexpr( std::is_floating_point_v< type > ) {
		return "float";
	} else if constexpr( std::is_same_v< type, bool > ) {
		return "bool";
	} else if constexpr( std::is_integral_v< type > ) {
		return sizeof( type ) == 4 ? "int" : sizeof( type ) == 2 ? "short" : "byte";
	} else if constexpr( std::is_same_v< type, idStr > ) {
		return "idStr";
	} else if constexpr( std::is_same_v< type, idVec3 > ) {
		return "idVec3";
	} else if constexpr( std::is_same_v< type, idAngles > ) {
		return "idAngles";
	} else {
		return va( "struct of %d bytes", static_cast<int>( sizeof( type ) ) );
	}
}

/*
================
Save_WriteValue
================
*/
template< class type >
void Save_WriteValue( idSaveGame *savefile, const type &value ) {
	if constexpr( std::is_array_v< type > ) {
		for( const auto &element : value ) {
			Save_WriteValue( savefile, element );
		}
	} else if constexpr( idIsList< type >::value ) {
		savefile->WriteInt( value.Num() );
		for( int i = 0; i < value.Num(); i++ ) {
			Save_WriteValue( savefile, value[ i ] );
		}
	} else if constexpr( idIsInterpolate< type >::value ) {
		savefile->WriteFloat( value.GetStartTime() );
		savefile->WriteFloat( value.GetDuration() );
		Save_WriteValue( savefile, value.GetStartValue() );
		Save_WriteValue( savefile, value.GetEndValue() );
	} else if constexpr( std::is_pointer_v< type > ) {
		typedef std::remove_cv_t< std::remove_pointer_t< type > > target_t;

		if constexpr( std::is_base_of_v< idClass, target_t > ) {
			savefile->WriteObject( value );
		} else if constexpr( std::is_same_v< target_t, idMaterial > ) {
			savefile->WriteMaterial( value );
		} else if constexpr( std::is_same_v< target_t, idDeclSkin > ) {
			savefile->WriteSkin( value );
		} else if constexpr( std::is_same_v< target_t, idDeclParticle > ) {
			savefile->WriteParticle( value );
		} else if constexpr( std::is_same_v< target_t, idDeclFX > ) {
			savefile->WriteFX( value );
		} else if constexpr( std::is_same_v< target_t, idSoundShader > ) {
			savefile->WriteSoundShader( value );
		} else if constexpr( std::is_same_v< target_t, idDeclModelDef > ) {
			savefile->WriteModelDef( value );
		} else if constexpr( std::is_same_v< target_t, idRenderModel > ) {
			savefile->WriteModel( value );
		} else if constexpr( std::is_same_v< target_t, idClipModel > ) {
			savefile->WriteClipModel( value );
		} else if constexpr( std::is_same_v< target_t, idUserInterface > ) {
			savefile->WriteUserInterface( value, value ? value->IsUniqued() : false );
		} else {
			static_assert( std::is_same_v< type, void >, "savegames can't have pointers to this type. Use NOT_SAVED, and set the variable in Restore" );
		}
	} else if constexpr( std::is_enum_v< type > ) {
		savefile->WriteInt( static_cast<int>( value ) );
	} else if constexpr( std::is_same_v< type, bool > ) {
		savefile->WriteBool( value );
	} else if constexpr( std::is_same_v< type, float > ) {
		savefile->WriteFloat( value );
	} else if constexpr( std::is_integral_v< type > && sizeof( type ) <= 4 ) {
		if constexpr( sizeof( type ) == 4 ) {
			savefile->WriteInt( static_cast<int>( value ) );
		} else if constexpr( sizeof( type ) == 2 ) {
			savefile->WriteShort( static_cast<short>( value ) );
		} else {
			savefile->WriteByte( static_cast<byte>( value ) );
		}
	} else if constexpr( std::is_same_v< type, idStr > ) {
		savefile->WriteString( value );
	} else if constexpr( std::is_same_v< type, idVec2 > ) {
		savefile->WriteVec2( value );
	} else if constexpr( std::is_same_v< type, idVec3 > ) {
		savefile->WriteVec3( value );
	} else if constexpr( std::is_same_v< type, idVec4 > ) {
		savefile->WriteVec4( value );
	} else if constexpr( std::is_same_v< type, idVec6 > ) {
		savefile->WriteVec6( value );
	} else if constexpr( std::is_same_v< type, idMat3 > ) {
		savefile->WriteMat3( value );
	} else if constexpr( std::is_same_v< type, idAngles > ) {
		savefile->WriteAngles( value );
	} else if constexpr( std::is_same_v< type, idBounds > ) {
		savefile->WriteBounds( value );
	} else if constexpr( std::is_same_v< type, idDict > ) {
		savefile->WriteDict( &value );
	} else if constexpr( std::is_same_v< type, renderEntity_t > ) {
		savefile->WriteRenderEntity( value );
	} else if constexpr( std::is_same_v< type, renderLight_t > ) {
		savefile->WriteRenderLight( value );
	} else if constexpr( std::is_same_v< type, renderProbe_t > ) {
		savefile->WriteRenderProbe( value );
	} else if constexpr( std::is_same_v< type, refSound_t > ) {
		savefile->WriteRefSound( value );
	} else if constexpr( std::is_same_v< type, renderView_t > ) {
		savefile->WriteRenderView( value );
	} else if constexpr( std::is_same_v< type, usercmd_t > ) {
		savefile->WriteUsercmd( value );
	} else if constexpr( std::is_same_v< type, contactInfo_t > ) {
		savefile->WriteContactInfo( value );
	} else if constexpr( std::is_same_v< type, trace_t > ) {
		savefile->WriteTrace( value );
	} else if constexpr( std::is_same_v< type, idTraceModel > ) {
		savefile->WriteTraceModel( value );
	} else if constexpr( std::is_base_of_v< idClass, type > ) {
		savefile->WriteStaticObject( value );
	} else {
		static_assert( Save_HasFunctions< type >, "savegames can't have this type. Use NOT_SAVED, or give the type the functions Save and Restore" );
		value.Save( savefile );
	}
}

/*
================
Save_ReadValue
================
*/
template< class type >
void Save_ReadValue( idRestoreGame *savefile, type &value ) {
	if constexpr( std::is_array_v< type > ) {
		for( auto &element : value ) {
			Save_ReadValue( savefile, element );
		}
	} else if constexpr( idIsList< type >::value ) {
		int num;
		savefile->ReadInt( num );
		value.SetNum( num );
		for( int i = 0; i < num; i++ ) {
			Save_ReadValue( savefile, value[ i ] );
		}
	} else if constexpr( idIsInterpolate< type >::value ) {
		float startTime, duration;
		typename idIsInterpolate< type >::element_t startValue, endValue;
		savefile->ReadFloat( startTime );
		savefile->ReadFloat( duration );
		Save_ReadValue( savefile, startValue );
		Save_ReadValue( savefile, endValue );
		value.Init( startTime, duration, startValue, endValue );
	} else if constexpr( std::is_pointer_v< type > ) {
		typedef std::remove_cv_t< std::remove_pointer_t< type > > target_t;

		if constexpr( std::is_base_of_v< idClass, target_t > ) {
			idClass *object;
			savefile->ReadObject( object );
			if ( object && !object->IsType( target_t::Type ) ) {
				savefile->Error( "the savegame has an object of class '%s' instead of '%s'", object->GetClassname(), target_t::Type.classname );
			}
			value = static_cast<target_t *>( object );
		} else if constexpr( std::is_same_v< target_t, idMaterial > ) {
			savefile->ReadMaterial( value );
		} else if constexpr( std::is_same_v< target_t, idDeclSkin > ) {
			savefile->ReadSkin( value );
		} else if constexpr( std::is_same_v< target_t, idDeclParticle > ) {
			savefile->ReadParticle( value );
		} else if constexpr( std::is_same_v< target_t, idDeclFX > ) {
			savefile->ReadFX( value );
		} else if constexpr( std::is_same_v< target_t, idSoundShader > ) {
			savefile->ReadSoundShader( value );
		} else if constexpr( std::is_same_v< target_t, idDeclModelDef > ) {
			savefile->ReadModelDef( value );
		} else if constexpr( std::is_same_v< target_t, idRenderModel > ) {
			savefile->ReadModel( value );
		} else if constexpr( std::is_same_v< target_t, idClipModel > ) {
			savefile->ReadClipModel( value );
		} else if constexpr( std::is_same_v< target_t, idUserInterface > ) {
			savefile->ReadUserInterface( value );
		}
		// Save_WriteValue reports the others
	} else if constexpr( std::is_enum_v< type > ) {
		int number;
		savefile->ReadInt( number );
		value = static_cast<type>( number );
	} else if constexpr( std::is_same_v< type, bool > ) {
		savefile->ReadBool( value );
	} else if constexpr( std::is_same_v< type, float > ) {
		savefile->ReadFloat( value );
	} else if constexpr( std::is_integral_v< type > && sizeof( type ) <= 4 ) {
		if constexpr( sizeof( type ) == 4 ) {
			int number;
			savefile->ReadInt( number );
			value = static_cast<type>( number );
		} else if constexpr( sizeof( type ) == 2 ) {
			short number;
			savefile->ReadShort( number );
			value = static_cast<type>( number );
		} else {
			byte number;
			savefile->ReadByte( number );
			value = static_cast<type>( number );
		}
	} else if constexpr( std::is_same_v< type, idStr > ) {
		savefile->ReadString( value );
	} else if constexpr( std::is_same_v< type, idVec2 > ) {
		savefile->ReadVec2( value );
	} else if constexpr( std::is_same_v< type, idVec3 > ) {
		savefile->ReadVec3( value );
	} else if constexpr( std::is_same_v< type, idVec4 > ) {
		savefile->ReadVec4( value );
	} else if constexpr( std::is_same_v< type, idVec6 > ) {
		savefile->ReadVec6( value );
	} else if constexpr( std::is_same_v< type, idMat3 > ) {
		savefile->ReadMat3( value );
	} else if constexpr( std::is_same_v< type, idAngles > ) {
		savefile->ReadAngles( value );
	} else if constexpr( std::is_same_v< type, idBounds > ) {
		savefile->ReadBounds( value );
	} else if constexpr( std::is_same_v< type, idDict > ) {
		savefile->ReadDict( &value );
	} else if constexpr( std::is_same_v< type, renderEntity_t > ) {
		savefile->ReadRenderEntity( value );
	} else if constexpr( std::is_same_v< type, renderLight_t > ) {
		savefile->ReadRenderLight( value );
	} else if constexpr( std::is_same_v< type, renderProbe_t > ) {
		savefile->ReadRenderProbe( value );
	} else if constexpr( std::is_same_v< type, refSound_t > ) {
		savefile->ReadRefSound( value );
	} else if constexpr( std::is_same_v< type, renderView_t > ) {
		savefile->ReadRenderView( value );
	} else if constexpr( std::is_same_v< type, usercmd_t > ) {
		savefile->ReadUsercmd( value );
	} else if constexpr( std::is_same_v< type, contactInfo_t > ) {
		savefile->ReadContactInfo( value );
	} else if constexpr( std::is_same_v< type, trace_t > ) {
		savefile->ReadTrace( value );
	} else if constexpr( std::is_same_v< type, idTraceModel > ) {
		savefile->ReadTraceModel( value );
	} else if constexpr( std::is_base_of_v< idClass, type > ) {
		savefile->ReadStaticObject( value );
	} else if constexpr( Save_HasFunctions< type > ) {
		value.Restore( savefile );
	}
}

/*
================
Type_GetSavedType

For the generated code
================
*/
template< class type >
const savedType_t *Type_GetSavedType( void ) {
	static const savedType_t savedType = {
		.getName = Save_GetTypeName< type >,
		.write = []( idSaveGame *savefile, const void *value ) { Save_WriteValue( savefile, *static_cast<const type *>( value ) ); },
		.read = []( idRestoreGame *savefile, void *value ) { Save_ReadValue( savefile, *static_cast<type *>( value ) ); }
	};
	return &savedType;
}

#endif /* !__SAVEDTYPES_H__ */
