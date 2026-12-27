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

// before the engine's headers, because those define macros with the names of standard functions
#include <mutex>
#include <string>
#include <vector>
#include <steam/steamnetworkingsockets.h>
#include <steam/isteamnetworkingutils.h>

#include "sys/platform.h"
#include "idlib/BitMsg.h"
#include "idlib/containers/List.h"
#include "framework/Common.h"
#include "framework/CVarSystem.h"

#include "framework/async/MsgChannel.h"

static idCVar net_forceLatency( "net_forceLatency", "0", CVAR_SYSTEM | CVAR_INTEGER | CVAR_NOCHEAT, "for tests, delays all packets that are sent or received by this many milliseconds", 0, 5000 );
static idCVar net_forceDrop( "net_forceDrop", "0", CVAR_SYSTEM | CVAR_INTEGER | CVAR_NOCHEAT, "for tests, loses this percentage of the packets that are sent, and of those that are received", 0, 100 );

// a new connection is refused if this many are waiting for Accept()
const int MAX_NEW_CONNECTIONS			= 64;

// unreliable messages start with the number of reliable messages that were sent before them
const int UNRELIABLE_HEADER_SIZE		= 4;

// time for the library's thread to tell the other side about closed connections
const int CLOSE_TIME					= 200;

static bool								initialized = false;
static int								lastCloseTime = 0;
static bool								closedConnections = false;
static idList<HSteamNetConnection>		newConnections;

typedef struct {
	bool			isError;
	std::string		text;
} libraryMessage_t;

// written by the library's thread
static std::mutex						libraryMessageLock;
static std::vector<libraryMessage_t>	libraryMessages;

/*
==================
Net_DebugOutput

Any thread can call this, but only the main thread can print
==================
*/
static void Net_DebugOutput( ESteamNetworkingSocketsDebugOutputType type, const char *text ) {
	std::lock_guard<std::mutex> lock( libraryMessageLock );
	if ( libraryMessages.size() < 256 ) {
		libraryMessage_t message = { type <= k_ESteamNetworkingSocketsDebugOutputType_Error, text };
		libraryMessages.push_back( message );
	}
}

/*
==================
Net_ConnectionStatusChanged

Only called by Net_RunFrame(). Everything but new connections is noticed through idMsgChannel::GetState()
==================
*/
static void Net_ConnectionStatusChanged( SteamNetConnectionStatusChangedCallback_t *status ) {
	if ( status->m_info.m_hListenSocket == k_HSteamListenSocket_Invalid ||
			status->m_info.m_eState != k_ESteamNetworkingConnectionState_Connecting ) {
		return;
	}
	if ( newConnections.Num() >= MAX_NEW_CONNECTIONS ||
			SteamNetworkingSockets()->AcceptConnection( status->m_hConn ) != k_EResultOK ) {
		SteamNetworkingSockets()->CloseConnection( status->m_hConn, 0, NULL, false );
		return;
	}
	newConnections.Append( status->m_hConn );
}

/*
==================
Net_Init
==================
*/
static bool Net_Init( void ) {
	if ( initialized ) {
		return true;
	}

	SteamDatagramErrMsg error;
	if ( !GameNetworkingSockets_Init( NULL, error ) ) {
		common->Warning( "couldn't initialize the network library: %s", error );
		return false;
	}
	initialized = true;

	ISteamNetworkingUtils *utils = SteamNetworkingUtils();
	utils->SetDebugOutputFunction( k_ESteamNetworkingSocketsDebugOutputType_Warning, Net_DebugOutput );
	utils->SetGlobalCallback_SteamNetConnectionStatusChanged( Net_ConnectionStatusChanged );
	utils->SetGlobalConfigValueInt32( k_ESteamNetworkingConfig_RecvMaxMessageSize, MAX_MESSAGE_SIZE + UNRELIABLE_HEADER_SIZE );

	net_forceLatency.SetModified();
	net_forceDrop.SetModified();
	return true;
}

/*
==================
Net_RunFrame
==================
*/
void Net_RunFrame( void ) {
	if ( !initialized ) {
		return;
	}

	ISteamNetworkingUtils *utils = SteamNetworkingUtils();
	if ( net_forceLatency.IsModified() ) {
		utils->SetGlobalConfigValueInt32( k_ESteamNetworkingConfig_FakePacketLag_Send, net_forceLatency.GetInteger() );
		utils->SetGlobalConfigValueInt32( k_ESteamNetworkingConfig_FakePacketLag_Recv, net_forceLatency.GetInteger() );
		net_forceLatency.ClearModified();
	}
	if ( net_forceDrop.IsModified() ) {
		utils->SetGlobalConfigValueFloat( k_ESteamNetworkingConfig_FakePacketLoss_Send, net_forceDrop.GetInteger() );
		utils->SetGlobalConfigValueFloat( k_ESteamNetworkingConfig_FakePacketLoss_Recv, net_forceDrop.GetInteger() );
		net_forceDrop.ClearModified();
	}

	SteamNetworkingSockets()->RunCallbacks();

	std::vector<libraryMessage_t> messages;
	{
		std::lock_guard<std::mutex> lock( libraryMessageLock );
		messages.swap( libraryMessages );
	}
	for ( size_t i = 0; i < messages.size(); i++ ) {
		if ( messages[i].isError ) {
			common->Printf( "network: %s\n", messages[i].text.c_str() );
		} else {
			common->DPrintf( "network: %s\n", messages[i].text.c_str() );
		}
	}
}

/*
==================
Net_Shutdown
==================
*/
void Net_Shutdown( void ) {
	if ( !initialized ) {
		return;
	}
	if ( closedConnections && Sys_Milliseconds() - lastCloseTime < CLOSE_TIME ) {
		Sys_Sleep( CLOSE_TIME );
	}
	GameNetworkingSockets_Kill();
	newConnections.Clear();
	initialized = false;
}

/*
==================
Net_NetadrToSteam
==================
*/
static SteamNetworkingIPAddr Net_NetadrToSteam( const netadr_t &adr ) {
	SteamNetworkingIPAddr result;
	result.Clear();
	result.SetIPv4( ( (unsigned int)adr.ip[0] << 24 ) | ( adr.ip[1] << 16 ) | ( adr.ip[2] << 8 ) | adr.ip[3], adr.port );
	return result;
}

/*
===============================================================================

	idMsgChannel

===============================================================================
*/

/*
==================
idMsgChannel::idMsgChannel
==================
*/
idMsgChannel::idMsgChannel( void ) {
	heldMessage = NULL;
	Init( k_HSteamNetConnection_Invalid );
}

/*
==================
idMsgChannel::Init
==================
*/
void idMsgChannel::Init( unsigned int newConnection ) {
	connection = newConnection;
	maxRate = 0;
	reliableSent = 0;
	reliableReceived = 0;
	lastUnreliable = 0;
	FreeHeldMessage();
}

/*
==================
idMsgChannel::FreeHeldMessage
==================
*/
void idMsgChannel::FreeHeldMessage( void ) {
	if ( heldMessage != NULL ) {
		heldMessage->Release();
		heldMessage = NULL;
	}
}

/*
==================
idMsgChannel::Connect
==================
*/
bool idMsgChannel::Connect( const netadr_t adr ) {
	Shutdown();
	if ( !Net_Init() ) {
		return false;
	}
	Init( SteamNetworkingSockets()->ConnectByIPAddress( Net_NetadrToSteam( adr ), 0, NULL ) );
	return connection != k_HSteamNetConnection_Invalid;
}

/*
==================
idMsgChannel::Shutdown
==================
*/
void idMsgChannel::Shutdown( void ) {
	if ( connection != k_HSteamNetConnection_Invalid && initialized ) {
		SteamNetworkingSockets()->CloseConnection( connection, 0, NULL, true );
		lastCloseTime = Sys_Milliseconds();
		closedConnections = true;
	}
	Init( k_HSteamNetConnection_Invalid );
}

/*
==================
Net_GetStatus
==================
*/
static bool Net_GetStatus( unsigned int connection, SteamNetConnectionRealTimeStatus_t &status ) {
	return connection != k_HSteamNetConnection_Invalid && initialized &&
			SteamNetworkingSockets()->GetConnectionRealTimeStatus( connection, &status, 0, NULL ) == k_EResultOK;
}

/*
==================
idMsgChannel::GetState
==================
*/
channelState_t idMsgChannel::GetState( void ) const {
	SteamNetConnectionRealTimeStatus_t status;

	if ( connection == k_HSteamNetConnection_Invalid ) {
		return CHANNEL_CLOSED;
	}
	if ( !Net_GetStatus( connection, status ) ) {
		return CHANNEL_LOST;
	}
	switch( status.m_eState ) {
		case k_ESteamNetworkingConnectionState_Connecting:
		case k_ESteamNetworkingConnectionState_FindingRoute:
			return CHANNEL_CONNECTING;
		case k_ESteamNetworkingConnectionState_Connected:
			return CHANNEL_CONNECTED;
		case k_ESteamNetworkingConnectionState_ClosedByPeer:
			return CHANNEL_CLOSED_BY_PEER;
		default:
			return CHANNEL_LOST;
	}
}

/*
==================
idMsgChannel::GetRemoteAddress
==================
*/
netadr_t idMsgChannel::GetRemoteAddress( void ) const {
	SteamNetConnectionInfo_t info;
	netadr_t adr;

	memset( &adr, 0, sizeof( adr ) );
	adr.type = NA_BAD;
	if ( connection == k_HSteamNetConnection_Invalid || !initialized ||
			!SteamNetworkingSockets()->GetConnectionInfo( connection, &info ) ) {
		return adr;
	}
	const unsigned int ip = info.m_addrRemote.GetIPv4();
	if ( ip == 0 ) {
		return adr;
	}
	adr.type = ( ip == 0x7f000001 ) ? NA_LOOPBACK : NA_IP;
	adr.ip[0] = ip >> 24;
	adr.ip[1] = ( ip >> 16 ) & 255;
	adr.ip[2] = ( ip >> 8 ) & 255;
	adr.ip[3] = ip & 255;
	adr.port = info.m_addrRemote.m_port;
	return adr;
}

/*
==================
idMsgChannel::TakeOver
==================
*/
void idMsgChannel::TakeOver( idMsgChannel &other ) {
	Shutdown();
	*this = other;
	other.heldMessage = NULL;
	other.Init( k_HSteamNetConnection_Invalid );
}

/*
==================
idMsgChannel::SetMaxOutgoingRate
==================
*/
void idMsgChannel::SetMaxOutgoingRate( int rate ) {
	maxRate = Max( 1024, rate );
	if ( connection == k_HSteamNetConnection_Invalid || !initialized ) {
		return;
	}
	// the library doesn't estimate the bandwidth yet, it needs the same value for both
	SteamNetworkingUtils()->SetConnectionConfigValueInt32( connection, k_ESteamNetworkingConfig_SendRateMin, maxRate );
	SteamNetworkingUtils()->SetConnectionConfigValueInt32( connection, k_ESteamNetworkingConfig_SendRateMax, maxRate );
}

/*
==================
idMsgChannel::SetTimeout
==================
*/
void idMsgChannel::SetTimeout( int seconds ) {
	if ( connection == k_HSteamNetConnection_Invalid || !initialized ) {
		return;
	}
	SteamNetworkingUtils()->SetConnectionConfigValueInt32( connection, k_ESteamNetworkingConfig_TimeoutConnected, idMath::ClampInt( 1, 3600, seconds ) * 1000 );
}

/*
==================
idMsgChannel::GetPing
==================
*/
int idMsgChannel::GetPing( void ) const {
	SteamNetConnectionRealTimeStatus_t status;
	return Net_GetStatus( connection, status ) ? Max( 0, status.m_nPing ) : 0;
}

/*
==================
idMsgChannel::GetOutgoingRate
==================
*/
int idMsgChannel::GetOutgoingRate( void ) const {
	SteamNetConnectionRealTimeStatus_t status;
	return Net_GetStatus( connection, status ) ? idMath::Ftoi( status.m_flOutBytesPerSec ) : 0;
}

/*
==================
idMsgChannel::GetIncomingRate
==================
*/
int idMsgChannel::GetIncomingRate( void ) const {
	SteamNetConnectionRealTimeStatus_t status;
	return Net_GetStatus( connection, status ) ? idMath::Ftoi( status.m_flInBytesPerSec ) : 0;
}

/*
==================
idMsgChannel::GetIncomingPacketLoss
==================
*/
float idMsgChannel::GetIncomingPacketLoss( void ) const {
	SteamNetConnectionRealTimeStatus_t status;
	// the quality is negative until there was enough data to measure it
	if ( !Net_GetStatus( connection, status ) || status.m_flConnectionQualityLocal < 0.0f ) {
		return 0.0f;
	}
	return 100.0f * ( 1.0f - status.m_flConnectionQualityLocal );
}

/*
==================
idMsgChannel::ReadyToSend
==================
*/
bool idMsgChannel::ReadyToSend( void ) const {
	SteamNetConnectionRealTimeStatus_t status;
	return Net_GetStatus( connection, status ) && status.m_cbPendingUnreliable == 0;
}

/*
==================
idMsgChannel::SendUnreliableMessage
==================
*/
void idMsgChannel::SendUnreliableMessage( const idBitMsg &msg ) {
	byte	buffer[UNRELIABLE_HEADER_SIZE + MAX_MESSAGE_SIZE];

	if ( connection == k_HSteamNetConnection_Invalid || !initialized ) {
		return;
	}
	assert( msg.GetSize() <= MAX_MESSAGE_SIZE );

	const int header = LittleInt( reliableSent );
	memcpy( buffer, &header, UNRELIABLE_HEADER_SIZE );
	memcpy( buffer + UNRELIABLE_HEADER_SIZE, msg.GetData(), msg.GetSize() );
	SteamNetworkingSockets()->SendMessageToConnection( connection, buffer, UNRELIABLE_HEADER_SIZE + msg.GetSize(), k_nSteamNetworkingSend_UnreliableNoNagle, NULL );
}

/*
==================
idMsgChannel::SendReliableMessage
==================
*/
bool idMsgChannel::SendReliableMessage( const idBitMsg &msg ) {
	if ( connection == k_HSteamNetConnection_Invalid || !initialized ) {
		return true;
	}
	assert( msg.GetSize() <= MAX_MESSAGE_SIZE );

	// other errors mean that the connection is gone, which is noticed through GetState()
	if ( SteamNetworkingSockets()->SendMessageToConnection( connection, msg.GetData(), msg.GetSize(), k_nSteamNetworkingSend_Reliable, NULL ) == k_EResultLimitExceeded ) {
		return false;
	}
	reliableSent++;
	return true;
}

/*
==================
idMsgChannel::ReceiveMessage

A message is copied before the caller sees it, because errors in the game code leave the caller with an exception
==================
*/
bool idMsgChannel::ReceiveMessage( idBitMsg &msg, bool &reliable ) {
	SteamNetworkingMessage_t *message;

	while( connection != k_HSteamNetConnection_Invalid && initialized ) {

		// hand out the unreliable message if all reliable messages before it were received
		if ( heldMessage != NULL ) {
			int numReliable;
			memcpy( &numReliable, heldMessage->m_pData, UNRELIABLE_HEADER_SIZE );
			if ( LittleInt( numReliable ) <= reliableReceived ) {
				const int size = heldMessage->m_cbSize - UNRELIABLE_HEADER_SIZE;
				const bool fits = ( size <= msg.GetMaxSize() );
				if ( fits ) {
					msg.BeginWriting();
					msg.WriteData( (const byte *)heldMessage->m_pData + UNRELIABLE_HEADER_SIZE, size );
					msg.BeginReading();
				}
				FreeHeldMessage();
				if ( fits ) {
					reliable = false;
					return true;
				}
			}
		}

		if ( SteamNetworkingSockets()->ReceiveMessagesOnConnection( connection, &message, 1 ) < 1 ) {
			return false;
		}

		if ( message->m_nFlags & k_nSteamNetworkingSend_Reliable ) {
			reliableReceived++;
			const bool fits = ( message->m_cbSize <= msg.GetMaxSize() );
			if ( fits ) {
				msg.BeginWriting();
				msg.WriteData( message->m_pData, message->m_cbSize );
				msg.BeginReading();
			}
			message->Release();
			if ( fits ) {
				reliable = true;
				return true;
			}
			continue;
		}

		// they can arrive in another order, and a newer message replaces one that is still held
		if ( message->m_cbSize < UNRELIABLE_HEADER_SIZE || message->m_nMessageNumber <= lastUnreliable ) {
			message->Release();
			continue;
		}
		lastUnreliable = message->m_nMessageNumber;
		FreeHeldMessage();
		heldMessage = message;
	}
	return false;
}

/*
===============================================================================

	idMsgListener

===============================================================================
*/

/*
==================
idMsgListener::idMsgListener
==================
*/
idMsgListener::idMsgListener( void ) {
	listenSocket = k_HSteamListenSocket_Invalid;
	port = 0;
}

/*
==================
idMsgListener::InitForPort
==================
*/
bool idMsgListener::InitForPort( int portNumber ) {
	netadr_t adr;

	Close();
	if ( !Net_Init() ) {
		return false;
	}

	// all network interfaces, unless net_ip picks one
	memset( &adr, 0, sizeof( adr ) );
	const char *ip = cvarSystem->GetCVarString( "net_ip" );
	if ( ip[0] != '\0' && idStr::Icmp( ip, "localhost" ) != 0 ) {
		if ( !Sys_StringToNetAdr( ip, &adr, true ) ) {
			common->Printf( "net_ip is not a valid address: %s\n", ip );
			return false;
		}
	}
	adr.port = portNumber;

	listenSocket = SteamNetworkingSockets()->CreateListenSocketIP( Net_NetadrToSteam( adr ), 0, NULL );
	if ( listenSocket == k_HSteamListenSocket_Invalid ) {
		return false;
	}
	port = portNumber;
	return true;
}

/*
==================
idMsgListener::Close
==================
*/
void idMsgListener::Close( void ) {
	if ( listenSocket == k_HSteamListenSocket_Invalid ) {
		return;
	}
	if ( initialized ) {
		// this doesn't tell anyone, so first let the library finish with the channels that were just closed
		if ( closedConnections && Sys_Milliseconds() - lastCloseTime < CLOSE_TIME ) {
			Sys_Sleep( CLOSE_TIME );
		}
		SteamNetworkingSockets()->CloseListenSocket( listenSocket );
	}
	newConnections.Clear();
	listenSocket = k_HSteamListenSocket_Invalid;
	port = 0;
}

/*
==================
idMsgListener::Accept
==================
*/
bool idMsgListener::Accept( idMsgChannel &channel ) {
	if ( newConnections.Num() == 0 ) {
		return false;
	}
	channel.Shutdown();
	channel.Init( newConnections[0] );
	newConnections.RemoveIndex( 0 );
	return true;
}
