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

#ifndef __SCRIPTDECL_H__
#define __SCRIPTDECL_H__

#include "idlib/containers/LinkList.h"

/*
===============================================================================

	Script decls

	A script class that inherits from idDecl is a decl type with the same name:

		class WeaponDef : idDecl {
			[field "health that a hit takes"]
			int		damage = 10;

	The decls are in .decl files in decls/, in the common decl format, and each
	one has a single script object that everything shares. The object stays the
	same when the file changes, and only gets new values.

	Scripts can also add fields to some of the engine's own types, see DeclDamage.h.

===============================================================================
*/

class asIScriptObject;
class asITypeInfo;

class idDeclScript : public idDecl {
public:
							idDeclScript( void );
	virtual					~idDeclScript( void );

	virtual size_t			Size( void ) const;
	virtual const char *	DefaultDefinition( void ) const;
	virtual bool			Parse( const char *text, const int textLength );
	virtual bool			GetBlockFields( const char *blockType, idFieldList &fields ) const;
	virtual void			GetBlockTypes( const char *blockType, idStrList &types ) const;
	virtual void			FreeData( void );

							// NULL if there is no class for the type
	asIScriptObject *		GetInstance( void ) const { return instance; }

							// name of the decl that a script object belongs to, empty if a script created it
	static const char *		GetInstanceName( asIScriptObject *instance );
							// lets go of all script objects, before their module is gone
	static void				ReleaseInstances( void );

protected:
							// creates the script object if there is none yet, and sets all of its variables to their defaults
	bool					CreateInstance( void );
	void					SetInstanceValues( const idDeclBlock &block );

private:
	asIScriptObject *		instance;
	idLinkList<idDeclScript> node;

	asITypeInfo *			GetClass( void ) const;

	static idLinkList<idDeclScript> decls;
};

#endif /* !__SCRIPTDECL_H__ */
