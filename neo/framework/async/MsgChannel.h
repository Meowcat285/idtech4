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

#ifndef __MSGCHANNEL_H__
#define __MSGCHANNEL_H__

#include "sys/sys_public.h"

/*
===============================================================================

  Connections between the server and the clients.

  Valve's GameNetworkingSockets does the work: it encrypts the packets, splits
  up large messages, sends lost reliable messages again, limits the rate and
  notices when the other side is gone. It has its own thread, so connections
  stay alive while a map is loading.

===============================================================================
*/

#define	MAX_MESSAGE_SIZE				16384		// max length of a message, connections with longer ones are closed

typedef enum {
	CHANNEL_CLOSED,				// not used
	CHANNEL_CONNECTING,
	CHANNEL_CONNECTED,
	CHANNEL_CLOSED_BY_PEER,		// messages that arrived before can still be received
	CHANNEL_LOST				// couldn't connect, or timed out
} channelState_t;

struct SteamNetworkingMessage_t;

/*
===============================================================================

  Message channel to the other side of a connection.

  Unreliable messages may get lost, but the ones that arrive are in order and
  without duplicates. Reliable messages always arrive, in order. An unreliable
  message is only received after all reliable messages that were sent before it.

  A closed channel ignores everything that is sent. The server uses one for the
  local client.

===============================================================================
*/

class idMsgChannel {
public:
					idMsgChannel();

					// Starts to connect to a server.
	bool			Connect( const netadr_t adr );
					// Closes the connection. Reliable messages that were already sent still arrive.
	void			Shutdown( void );
					// Moves the connection of the other channel into this one.
	void			TakeOver( idMsgChannel &other );

	channelState_t	GetState( void ) const;

					// Returns the address of the other side.
	netadr_t		GetRemoteAddress( void ) const;

					// Sets the maximum outgoing rate in bytes per second.
	void			SetMaxOutgoingRate( int rate );
	int				GetMaxOutgoingRate( void ) const { return maxRate; }

					// The connection is lost if nothing arrives for this time.
	void			SetTimeout( int seconds );

					// Returns the round trip time in milliseconds.
	int				GetPing( void ) const;

					// Returns the recent average rates in bytes per second.
	int				GetOutgoingRate( void ) const;
	int				GetIncomingRate( void ) const;

					// Returns the percentage of incoming packets that got lost recently.
	float			GetIncomingPacketLoss( void ) const;

					// Returns false while an earlier unreliable message still waits because of the maximum rate.
	bool			ReadyToSend( void ) const;

	void			SendUnreliableMessage( const idBitMsg &msg );

					// Returns false if too many messages are waiting.
	bool			SendReliableMessage( const idBitMsg &msg );

					// Stores the next message in the buffer of msg, and returns false if there is none.
	bool			ReceiveMessage( idBitMsg &msg, bool &reliable );

private:
	friend class	idMsgListener;

	unsigned int	connection;				// handle, 0 if closed
	int				maxRate;

	// order of the messages
	int				reliableSent;			// number of reliable messages sent
	int				reliableReceived;		// number of reliable messages received
	int64_t			lastUnreliable;			// number of the newest unreliable message
	SteamNetworkingMessage_t *heldMessage;	// arrived before a reliable message that was sent earlier

	void			Init( unsigned int newConnection );
	void			FreeHeldMessage( void );
};

/*
===============================================================================

  The port of a server that clients connect to. There can only be one.

===============================================================================
*/

class idMsgListener {
public:
					idMsgListener();

	bool			InitForPort( int portNumber );
					// Also closes the connections of all channels from Accept().
	void			Close( void );
	int				GetPort( void ) const { return port; }

					// Returns true if someone connected.
	bool			Accept( idMsgChannel &channel );

private:
	unsigned int	listenSocket;			// handle, 0 if closed
	int				port;
};

// Has to be called regularly, for new connections and for messages of the library
void				Net_RunFrame( void );
void				Net_Shutdown( void );

#endif /* !__MSGCHANNEL_H__ */
