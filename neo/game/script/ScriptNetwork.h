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


#ifndef __SCRIPTNETWORK_H__
#define __SCRIPTNETWORK_H__

/*
===============================================================================

	Script network

	What script classes of entities send over the network:

		class Door : idMover {
			[replicated]
			int		numUses;

			[server]
			void	Use( int strength ) { ... }

	The server writes the variables to the snapshots, and the clients set them. The
	state of a script is apart from the one of the C++ class, because players and
	the world always send it, also when there is a limit on how far things are sent.

	idFieldReader puts a call of CallRemote() at the start of these functions. It
	sends the parameters if the function has to run somewhere else.

===============================================================================
*/

class asIScriptEngine;
class asIScriptFunction;
class asIScriptModule;
class asIScriptObject;
class asITypeInfo;
class idBitMsg;
class idBitMsgDelta;
class idEntity;

// where a function runs
typedef enum {
	REMOTE_SERVER,			// called by the client that owns the entity
	REMOTE_OWNER,			// on the client that owns the entity
	REMOTE_CLIENTS			// on all clients
} remoteTarget_t;

typedef enum {
	NETVALUE_NONE,
	NETVALUE_BOOL,
	NETVALUE_INT,			// and enums
	NETVALUE_FLOAT,
	NETVALUE_STRING,
	NETVALUE_VECTOR,
	NETVALUE_ANGLES,
	NETVALUE_ENTITY,
	NETVALUE_DECL
} netValueType_t;

// variable of a class, or of one that it inherits from
typedef struct netVariable_s {
	int						property;
	netValueType_t			type;
} netVariable_t;

class idScriptNetwork {
public:
	void					Clear( void );

							// for idFieldReader
	void					AddVariable( const char *className, const char *name, const char *fileName, int line, int column );
	void					AddFunction( remoteTarget_t target, const char *className, const char *name, const char *fileName, int line, int column );
	int						NumFunctions( void ) const { return functions.Num(); }

							// checks everything after the module is compiled, returns false after an error
	bool					FindTypes( asIScriptModule *module );

	void					GetVariables( const asITypeInfo *type, idList<netVariable_t> &list ) const;
	bool					HasFunctions( const asITypeInfo *type ) const;

							// Called by a function before it does anything. Returns true if it has nothing to do on
							// this computer
	bool					CallRemote( idEntity *ent, int index ) const;
							// clientNum is the client that sent it, or -1 for the server
	void					ReceiveCall( idEntity *ent, int clientNum, const idBitMsg &msg ) const;

	void					WriteToSnapshot( const idEntity *ent, idBitMsgDelta &msg ) const;
							// reads the state of entity number entityNum, and sets it if the entity exists
	void					ReadFromSnapshot( int entityNum, const idBitMsgDelta &msg ) const;

private:
	// variable or function in a file
	typedef struct netMember_s {
		idStr				className;
		idStr				name;
		idStr				fileName;
		int					line;
		int					column;
		remoteTarget_t		target;
		asIScriptFunction *	function;
	} netMember_t;

	idList<netMember_t>		variables;
	idList<netMember_t>		functions;

	idStr					FindVariableType( asIScriptModule *module, const netMember_t &variable ) const;
	idStr					FindFunction( asIScriptModule *module, netMember_t &member ) const;
	void					Send( const idEntity *ent, const idBitMsg &msg, int clientNum ) const;
};

#endif /* !__SCRIPTNETWORK_H__ */
