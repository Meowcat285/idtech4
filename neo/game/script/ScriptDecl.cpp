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

#include "Game_local.h"
#include "script/ScriptSystem.h"
#include "script/ScriptDecl.h"

idLinkList<idDeclScript> idDeclScript::decls;

/*
================
idDeclScript::idDeclScript
================
*/
idDeclScript::idDeclScript( void ) {
	instance = NULL;
	node.SetOwner( this );
	node.AddToEnd( decls );
}

/*
================
idDeclScript::~idDeclScript
================
*/
idDeclScript::~idDeclScript( void ) {
	if ( instance ) {
		instance->Release();
	}
}

/*
================
idDeclScript::Size
================
*/
size_t idDeclScript::Size( void ) const {
	return sizeof( *this );
}

/*
================
idDeclScript::DefaultDefinition
================
*/
const char *idDeclScript::DefaultDefinition( void ) const {
	return "{ }";
}

/*
================
idDeclScript::GetClass
================
*/
asITypeInfo *idDeclScript::GetClass( void ) const {
	return gameLocal.scriptSystem.FindDeclClass( declManager->GetDeclNameFromType( GetType() ) );
}

/*
================
idDeclScript::GetInstanceName
================
*/
const char *idDeclScript::GetInstanceName( asIScriptObject *instance ) {
	// __name is the first variable of idDecl, see Script_GenerateClasses
	return *static_cast<idStr *>( instance->GetAddressOfProperty( 0 ) );
}

/*
================
idDeclScript::ReleaseInstances
================
*/
void idDeclScript::ReleaseInstances( void ) {
	for( idDeclScript *decl = decls.Next(); decl; decl = decl->node.Next() ) {
		if ( decl->instance ) {
			decl->instance->Release();
			decl->instance = NULL;
		}
		// the next one that needs it parses it again
		decl->Invalidate();
	}
}

/*
================
idDeclScript::FreeData

Scripts can still have the object, so Parse only changes its values
================
*/
void idDeclScript::FreeData( void ) {
}

/*
================
idDeclScript::GetBlockFields
================
*/
bool idDeclScript::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	return gameLocal.scriptSystem.GetBlockFields( GetClass(), blockType, fields );
}

/*
================
idDeclScript::GetBlockTypes
================
*/
void idDeclScript::GetBlockTypes( const char *blockType, idStrList &types ) const {
	const idScriptFields &fields = gameLocal.scriptSystem.GetFields();

	fields.GetBlockTypes( fields.FindBlockClass( GetClass(), blockType ), types );
}

/*
================
idDeclScript::CreateInstance
================
*/
bool idDeclScript::CreateInstance( void ) {
	asIScriptObject *defaults;

	asITypeInfo *type = GetClass();
	if ( !type ) {
		gameLocal.Warning( "file %s, line %d: the script class '%s' is gone", GetFileName(), GetLineNum(), declManager->GetDeclNameFromType( GetType() ) );
		return false;
	}

	defaults = static_cast<asIScriptObject *>( type->GetEngine()->CreateScriptObject( type ) );
	if ( !defaults ) {
		gameLocal.Warning( "script class '%s' needs a constructor without parameters that works without a map", type->GetName() );
		return false;
	}
	if ( !instance ) {
		instance = defaults;
	} else {
		instance->CopyFrom( defaults );
		defaults->Release();
	}
	// decls that hold each other can already get this one now
	*static_cast<idStr *>( instance->GetAddressOfProperty( 0 ) ) = GetName();
	return true;
}

/*
================
idDeclScript::SetInstanceValues
================
*/
void idDeclScript::SetInstanceValues( const idDeclBlock &block ) {
	gameLocal.scriptSystem.GetFields().SetBlockValues( instance, block, va( "%s '%s'", declManager->GetDeclNameFromType( GetType() ), GetName() ) );
}

/*
================
idDeclScript::Parse
================
*/
bool idDeclScript::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	if ( !CreateInstance() ) {
		return false;
	}
	if ( !ParseBlock( text, textLength, block ) ) {
		MakeDefault();
		return false;
	}
	SetInstanceValues( block );
	return true;
}
