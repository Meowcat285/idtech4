/*
Tests GameNetworkingSockets: a server and a client in one program, or in two.

networktest                      both, over 127.0.0.1
networktest server <port>        waits for one client
networktest client <address>     connects to a server, like 127.0.0.1:27666

The client sends reliable messages, and the server sends each one back. A tenth of all packets is
lost on purpose, so this only ends if lost packets are sent again. Unreliable messages have the size
of a snapshot, and some of them have to arrive.
*/

#include <steam/steamnetworkingsockets.h>
#include <steam/isteamnetworkingutils.h>

#include <chrono>
#include <thread>

#include "sys/platform.h"
#include "idlib/Str.h"
#include "idlib/containers/List.h"
#include "framework/async/AsyncNetwork.h"		// not used, but it has to work together with the library's headers

const int	NUM_RELIABLE = 2000;
const int	NUM_UNRELIABLE = 500;
const int	SNAPSHOT_SIZE = 6000;		// has to be split into several packets
const int	TIMEOUT_SECONDS = 60;

// idlib prints its warnings with it, but nothing here makes it do that
idCommon *	common = NULL;

static HSteamNetConnection	serverConnection = k_HSteamNetConnection_Invalid;
static bool					clientConnected = false;
static bool					failed = false;

static void DebugOutput( ESteamNetworkingSocketsDebugOutputType type, const char *text ) {
	printf( "library: %s\n", text );
}

static void ConnectionStatusChanged( SteamNetConnectionStatusChangedCallback_t *info ) {
	switch( info->m_info.m_eState ) {
		case k_ESteamNetworkingConnectionState_Connecting:
			// only the server has a listen socket here
			if ( info->m_info.m_hListenSocket != k_HSteamListenSocket_Invalid ) {
				serverConnection = info->m_hConn;
				if ( SteamNetworkingSockets()->AcceptConnection( info->m_hConn ) != k_EResultOK ) {
					failed = true;
				}
			}
			break;
		case k_ESteamNetworkingConnectionState_Connected:
			printf( "connected: %s\n", info->m_info.m_szConnectionDescription );
			if ( info->m_info.m_nFlags & ( k_nSteamNetworkConnectionInfoFlags_Unencrypted ) ) {
				printf( "the connection isn't encrypted\n" );
				failed = true;
			}
			if ( info->m_info.m_hListenSocket == k_HSteamListenSocket_Invalid ) {
				clientConnected = true;
			}
			break;
		case k_ESteamNetworkingConnectionState_ProblemDetectedLocally:
			printf( "connection failed: %s\n", info->m_info.m_szEndDebug );
			failed = true;
			break;
		default:
			break;
	}
}

int main( int argc, char **argv ) {
	// something from the engine, so that its code is linked too
	idStr mode = ( argc > 1 ) ? argv[1] : "both";
	mode.ToLower();
	const bool isServer = ( mode != "client" );
	const bool isClient = ( mode != "server" );

	setvbuf( stdout, NULL, _IONBF, 0 );

	SteamDatagramErrMsg error;
	if ( !GameNetworkingSockets_Init( NULL, error ) ) {
		printf( "GameNetworkingSockets_Init failed: %s\n", error );
		return 1;
	}
	SteamNetworkingUtils()->SetDebugOutputFunction( k_ESteamNetworkingSocketsDebugOutputType_Warning, DebugOutput );
	SteamNetworkingUtils()->SetGlobalConfigValueFloat( k_ESteamNetworkingConfig_FakePacketLoss_Send, 10.0f );
	SteamNetworkingUtils()->SetGlobalCallback_SteamNetConnectionStatusChanged( ConnectionStatusChanged );
	ISteamNetworkingSockets *sockets = SteamNetworkingSockets();

	SteamNetworkingIPAddr address;
	address.Clear();
	address.SetIPv6LocalHost( 27666 );
	address.SetIPv4( 0x7f000001, 27666 );
	if ( isClient && argc > 2 ) {
		address.ParseString( argv[2] );
	}

	if ( isServer ) {
		SteamNetworkingIPAddr any;
		any.Clear();
		any.m_port = ( argc > 2 ) ? atoi( argv[2] ) : 27666;
		if ( sockets->CreateListenSocketIP( any, 0, NULL ) == k_HSteamListenSocket_Invalid ) {
			printf( "can't listen on port %d\n", any.m_port );
			return 1;
		}
	}
	HSteamNetConnection client = k_HSteamNetConnection_Invalid;
	if ( isClient ) {
		client = sockets->ConnectByIPAddress( address, 0, NULL );
	}

	idList<byte> snapshot;
	snapshot.SetNum( SNAPSHOT_SIZE );
	memset( snapshot.Ptr(), 0xff, SNAPSHOT_SIZE );		// starts with -1, reliable messages with their number

	int numSent = 0, numReturned = 0, numEchoed = 0, numUnreliable = 0, numUnreliableSent = 0;
	const auto start = std::chrono::steady_clock::now();
	while( !failed ) {
		sockets->RunCallbacks();

		if ( isServer && serverConnection != k_HSteamNetConnection_Invalid ) {
			SteamNetworkingMessage_t *message;
			while( sockets->ReceiveMessagesOnConnection( serverConnection, &message, 1 ) > 0 ) {
				int number;
				memcpy( &number, message->m_pData, sizeof( number ) );
				if ( number == -1 ) {
					numUnreliable += ( message->m_cbSize == SNAPSHOT_SIZE );
				} else {
					failed |= ( number != numEchoed++ );
				}
				if ( number != -1 || numUnreliable == 1 ) {
					sockets->SendMessageToConnection( serverConnection, message->m_pData, message->m_cbSize, k_nSteamNetworkingSend_Reliable, NULL );
				}
				message->Release();
			}
			if ( !isClient && numEchoed == NUM_RELIABLE ) {
				sockets->FlushMessagesOnConnection( serverConnection );
				std::this_thread::sleep_for( std::chrono::seconds( 2 ) );
				break;
			}
		}

		if ( isClient && clientConnected ) {
			for( int i = 0; i < 20 && numSent < NUM_RELIABLE; i++, numSent++ ) {
				sockets->SendMessageToConnection( client, &numSent, sizeof( numSent ), k_nSteamNetworkingSend_Reliable, NULL );
			}
			if ( numUnreliableSent < NUM_UNRELIABLE ) {
				sockets->SendMessageToConnection( client, snapshot.Ptr(), snapshot.Num(), k_nSteamNetworkingSend_Unreliable, NULL );
				numUnreliableSent++;
			}
			SteamNetworkingMessage_t *message;
			while( sockets->ReceiveMessagesOnConnection( client, &message, 1 ) > 0 ) {
				int number;
				memcpy( &number, message->m_pData, sizeof( number ) );
				if ( number != -1 ) {
					failed |= ( number != numReturned++ );
				}
				message->Release();
			}
			if ( numReturned == NUM_RELIABLE && numUnreliableSent == NUM_UNRELIABLE ) {
				break;
			}
		}

		if ( std::chrono::steady_clock::now() - start > std::chrono::seconds( TIMEOUT_SECONDS ) ) {
			printf( "timeout\n" );
			failed = true;
		}
		std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
	}

	if ( isClient ) {
		printf( "client: %d of %d reliable messages came back in order\n", numReturned, NUM_RELIABLE );
	}
	if ( isServer ) {
		printf( "server: got %d of %d reliable and %d snapshots of %d bytes\n", numEchoed, NUM_RELIABLE, numUnreliable, SNAPSHOT_SIZE );
		failed |= ( numUnreliable == 0 );
	}
	GameNetworkingSockets_Kill();
	printf( failed ? "FAILED\n" : "OK\n" );
	return failed ? 1 : 0;
}
