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
#include "idlib/LangDict.h"
#include "framework/async/AsyncNetwork.h"
#include "framework/Licensee.h"
#include "framework/Game.h"
#include "framework/Session_local.h"
#include "sound/sound.h"

#include "framework/async/AsyncClient.h"

const int SETUP_CONNECTION_RESEND_TIME	= 1000;
const int PREDICTION_FAST_ADJUST		= 4;

/*
==================
idAsyncClient::idAsyncClient
==================
*/
idAsyncClient::idAsyncClient( void ) {
	connectionError = CONNECTION_OK;
	guiNetMenu = NULL;
	Clear();
}

/*
==================
idAsyncClient::Clear
==================
*/
void idAsyncClient::Clear( void ) {
	active = false;
	realTime = 0;
	clientTime = 0;
	clientDataChecksum = 0;
	clientNum = 0;
	clientState = CS_DISCONNECTED;
	clientPrediction = 0;
	clientPredictTime = 0;
	lastConnectTime = -9999;
	lastAnswerTime = 0;
	connectSent = false;
	lastPacketTime = -9999;
	lastSnapshotTime = -9999;
	snapshotGameFrame = 0;
	snapshotGameTime = 0;
	snapshotSequence = 0;
	gameInitId = GAME_INIT_ID_INVALID;
	gameFrame = 0;
	gameTimeResidual = 0;
	gameTime = 0;
	memset( userCmds, 0, sizeof( userCmds ) );
	lastFrameDelta = 0;
}

/*
==================
idAsyncClient::Shutdown
==================
*/
void idAsyncClient::Shutdown( void ) {
	guiNetMenu = NULL;
}

/*
==================
idAsyncClient::FindNetMenu

The GUI that is shown while connecting is up to the project
==================
*/
void idAsyncClient::FindNetMenu( void ) {
	if ( uiManager->CheckGui( "guis/netmenu.gui" ) ) {
		guiNetMenu = uiManager->FindGui( "guis/netmenu.gui", true, false, true );
	} else {
		guiNetMenu = NULL;
	}
}

/*
==================
idAsyncClient::ShowConnectStatus

Uses the message box of the engine if the project has no GUI for it
==================
*/
void idAsyncClient::ShowConnectStatus( const char *status ) {
	if ( guiNetMenu ) {
		guiNetMenu->SetStateString( "status", status );
		return;
	}
	if ( clientState != CS_CONNECTING || !idAsyncNetwork::showMessages.GetBool() ) {
		return;
	}
	session->MessageBox( MSG_ABORT, status, common->GetLanguageDict()->GetString( "#str_04318" ), false, "abort" );
}

/*
==================
idAsyncClient::InitPort
==================
*/
bool idAsyncClient::InitPort( void ) {
	// if this is the first time we search for servers, open the UDP port
	if ( !infoPort.GetPort() ) {
		if ( !infoPort.InitForPort( PORT_ANY ) ) {
			common->Printf( "Couldn't open client network port.\n" );
			return false;
		}
	}
	return true;
}

/*
==================
idAsyncClient::ClosePort
==================
*/
void idAsyncClient::ClosePort( void ) {
	infoPort.Close();
}

/*
==================
idAsyncClient::HandleGuiCommandInternal
==================
*/
const char* idAsyncClient::HandleGuiCommandInternal( const char *cmd ) {
	if ( !idStr::Cmp( cmd, "abort" ) ) {
		common->DPrintf( "connection aborted\n" );
		cmdSystem->BufferCommandText( CMD_EXEC_NOW, "disconnect" );
		return "";
	} else {
		common->DWarning( "idAsyncClient::HandleGuiCommand: unknown cmd %s", cmd );
	}
	return NULL;
}

/*
==================
idAsyncClient::HandleGuiCommand
==================
*/
const char* idAsyncClient::HandleGuiCommand( const char *cmd ) {
	return idAsyncNetwork::client.HandleGuiCommandInternal( cmd );
}

/*
==================
idAsyncClient::ConnectToServer
==================
*/
void idAsyncClient::ConnectToServer( const netadr_t adr ) {
	// shutdown any current game. that includes network disconnect
	session->Stop();

	if ( cvarSystem->GetCVarBool( "net_serverDedicated" ) ) {
		common->Printf( "Can't connect to a server as dedicated\n" );
		return;
	}

	serverAddress = adr;

	// clear the client state
	Clear();
	SetConnectionError( CONNECTION_OK, "" );

	// the server only lets us in with the same version of the game
	clientDataChecksum = idAsyncNetwork::GetContentChecksum();

	// SetupConnection() does the rest
	clientState = CS_CONNECTING;

	active = true;

	// without a GUI, this still sets the handler for the button of the message box
	FindNetMenu();
	session->SetGUI( guiNetMenu, HandleGuiCommand );
	ShowConnectStatus( va( common->GetLanguageDict()->GetString( "#str_06749" ), Sys_NetAdrToString( adr ) ) );
}

/*
==================
idAsyncClient::Reconnect
==================
*/
void idAsyncClient::Reconnect( void ) {
	ConnectToServer( serverAddress );
}

/*
==================
idAsyncClient::ConnectToServer
==================
*/
void idAsyncClient::ConnectToServer( const char *address ) {
	int serverNum;
	netadr_t adr;
	const char *error = NULL;

	if ( idStr::IsNumeric( address ) ) {
		serverNum = atoi( address );
		if ( serverNum < 0 || serverNum >= serverList.Num() ) {
			error = va( common->GetLanguageDict()->GetString( "#str_06733" ), serverNum );
		} else {
			adr = serverList[ serverNum ].adr;
		}
	} else if ( !Sys_StringToNetAdr( address, &adr, true ) ) {
		error = va( common->GetLanguageDict()->GetString( "#str_06734" ), address );
	}
	if ( error ) {
		// a game that is running goes on
		SetConnectionError( CONNECTION_BAD_ADDRESS, error );
		common->Printf( "%s\n", GetConnectionErrorText() );
		if ( idAsyncNetwork::showMessages.GetBool() ) {
			session->MessageBox( MSG_OK, GetConnectionErrorText(), common->GetLanguageDict()->GetString( "#str_06735" ), true );
		}
		return;
	}
	if ( !adr.port ) {
		adr.port = PORT_SERVER;
	}

	common->Printf( "\"%s\" resolved to %s\n", address, Sys_NetAdrToString( adr ) );

	ConnectToServer( adr );
}

/*
==================
idAsyncClient::DisconnectFromServer
==================
*/
void idAsyncClient::DisconnectFromServer( void ) {
	// the server notices this
	channel.Shutdown();
	clientState = CS_DISCONNECTED;

	active = false;
}

/*
==================
idAsyncClient::GetServerInfo
==================
*/
void idAsyncClient::GetServerInfo( const netadr_t adr ) {
	netadr_t	infoAddress = adr;
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];

	if ( !InitPort() ) {
		return;
	}

	msg.Init( msgBuf, sizeof( msgBuf ) );
	msg.WriteString( "getInfo" );
	msg.WriteInt( serverList.StartQuery() );	// challenge

	infoAddress.port += SERVER_INFO_PORT_OFFSET;
	infoPort.SendPacket( infoAddress, msg.GetData(), msg.GetSize() );
}

/*
==================
idAsyncClient::GetServerInfo
==================
*/
void idAsyncClient::GetServerInfo( const char *address ) {
	netadr_t	adr;

	if ( address && *address != '\0' ) {
		if ( !Sys_StringToNetAdr( address, &adr, true ) ) {
			common->Printf( "Couldn't get server address for \"%s\"\n", address );
			return;
		}
	} else if ( active ) {
		adr = serverAddress;
	} else if ( idAsyncNetwork::server.IsActive() ) {
		// used to be a Sys_StringToNetAdr( "localhost", &adr, true ); and send a packet over loopback
		// but this breaks with net_ip ( typically, for multi-homed servers )
		idAsyncNetwork::server.PrintLocalServerInfo();
		return;
	} else {
		common->Printf( "no server found\n" );
		return;
	}

	if ( !adr.port ) {
		adr.port = PORT_SERVER;
	}

	GetServerInfo( adr );
}

/*
==================
idAsyncClient::GetLANServers
==================
*/
void idAsyncClient::GetLANServers( void ) {
	int			i;
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];
	netadr_t	broadcastAddress;

	if ( !InitPort() ) {
		return;
	}

	msg.Init( msgBuf, sizeof( msgBuf ) );
	msg.WriteString( "getInfo" );
	msg.WriteInt( serverList.StartLANScan() );

	memset( &broadcastAddress, 0, sizeof( broadcastAddress ) );
	broadcastAddress.type = NA_BROADCAST;
	for ( i = 0; i < MAX_SERVER_PORTS; i++ ) {
		broadcastAddress.port = PORT_SERVER + SERVER_INFO_PORT_OFFSET + i;
		infoPort.SendPacket( broadcastAddress, msg.GetData(), msg.GetSize() );
	}
}

/*
==================
idAsyncClient::ListServers
==================
*/
void idAsyncClient::ListServers( void ) {
	int i;

	for ( i = 0; i < serverList.Num(); i++ ) {
		common->Printf( "%3d: %s %dms (%s)\n", i, serverList[i].serverInfo.GetString( "si_name" ), serverList[ i ].ping, Sys_NetAdrToString( serverList[i].adr ) );
	}
}

/*
==================
idAsyncClient::ClearServers
==================
*/
void idAsyncClient::ClearServers( void ) {
	serverList.Clear();
}

/*
==================
idAsyncClient::GetPrediction
==================
*/
int idAsyncClient::GetPrediction( void ) const {
	if ( clientState < CS_CONNECTED ) {
		return -1;
	} else {
		return clientPrediction;
	}
}

/*
==================
idAsyncClient::GetTimeSinceLastPacket
==================
*/
int idAsyncClient::GetTimeSinceLastPacket( void ) const {
	if ( clientState < CS_CONNECTED ) {
		return -1;
	} else {
		return clientTime - lastPacketTime;
	}
}

/*
==================
idAsyncClient::GetOutgoingRate
==================
*/
int idAsyncClient::GetOutgoingRate( void ) const {
	if ( clientState < CS_CONNECTED ) {
		return -1;
	} else {
		return channel.GetOutgoingRate();
	}
}

/*
==================
idAsyncClient::GetIncomingRate
==================
*/
int idAsyncClient::GetIncomingRate( void ) const {
	if ( clientState < CS_CONNECTED ) {
		return -1;
	} else {
		return channel.GetIncomingRate();
	}
}

/*
==================
idAsyncClient::GetIncomingPacketLoss
==================
*/
float idAsyncClient::GetIncomingPacketLoss( void ) const {
	if ( clientState < CS_CONNECTED ) {
		return 0.0f;
	} else {
		return channel.GetIncomingPacketLoss();
	}
}

/*
==================
idAsyncClient::DuplicateUsercmds
==================
*/
void idAsyncClient::DuplicateUsercmds( int frame, int time ) {
	int i, previousIndex, currentIndex;

	previousIndex = ( frame - 1 ) & ( MAX_USERCMD_BACKUP - 1 );
	currentIndex = frame & ( MAX_USERCMD_BACKUP - 1 );

	// duplicate previous user commands if no new commands are available for a client
	for ( i = 0; i < MAX_ASYNC_CLIENTS; i++ ) {
		idAsyncNetwork::DuplicateUsercmd( userCmds[previousIndex][i], userCmds[currentIndex][i], frame, time );
	}
}

/*
==================
idAsyncClient::SendUserInfoToServer
==================
*/
void idAsyncClient::SendUserInfoToServer( void ) {
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];
	idDict		info;

	if ( clientState < CS_CONNECTED ) {
		return;
	}

	info = *cvarSystem->MoveCVarsToDict( CVAR_USERINFO );

	// send reliable client info to server
	msg.Init( msgBuf, sizeof( msgBuf ) );
	msg.WriteByte( CLIENT_RELIABLE_MESSAGE_CLIENTINFO );
	msg.WriteDeltaDict( info, &sessLocal.mapSpawnData.userInfo[ clientNum ] );

	if ( !channel.SendReliableMessage( msg ) ) {
		common->Error( "client->server reliable messages overflow\n" );
	}

	sessLocal.mapSpawnData.userInfo[clientNum] = info;
}

/*
==================
idAsyncClient::SendUsercmdsToServer
==================
*/
void idAsyncClient::SendUsercmdsToServer( void ) {
	int			i, numUsercmds, index;
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];
	usercmd_t *	last;

	if ( idAsyncNetwork::verbose.GetInteger() == 2 ) {
		common->Printf( "sending usercmd to server: gameInitId = %d, gameFrame = %d, gameTime = %d\n", gameInitId, gameFrame, gameTime );
	}

	// generate user command for this client
	index = gameFrame & ( MAX_USERCMD_BACKUP - 1 );
	userCmds[index][clientNum] = usercmdGen->GetDirectUsercmd();
	userCmds[index][clientNum].gameFrame = gameFrame;
	userCmds[index][clientNum].gameTime = gameTime;

	// send the user commands to the server
	msg.Init( msgBuf, sizeof( msgBuf ) );
	msg.WriteInt( gameInitId );
	msg.WriteInt( snapshotSequence );
	msg.WriteByte( CLIENT_UNRELIABLE_MESSAGE_USERCMD );
	msg.WriteShort( clientPrediction );

	numUsercmds = idMath::ClampInt( 0, 10, idAsyncNetwork::clientUsercmdBackup.GetInteger() ) + 1;

	// write the user commands
	msg.WriteInt( gameFrame );
	msg.WriteByte( numUsercmds );
	for ( last = NULL, i = gameFrame - numUsercmds + 1; i <= gameFrame; i++ ) {
		index = i & ( MAX_USERCMD_BACKUP - 1 );
		idAsyncNetwork::WriteUserCmdDelta( msg, userCmds[index][clientNum], last );
		last = &userCmds[index][clientNum];
	}

	channel.SendUnreliableMessage( msg );
}

/*
==================
idAsyncClient::InitGame
==================
*/
void idAsyncClient::InitGame( int serverGameInitId, int serverGameFrame, int serverGameTime, const idDict &serverSI ) {
	gameInitId = serverGameInitId;
	gameFrame = snapshotGameFrame = serverGameFrame;
	gameTime = snapshotGameTime = serverGameTime;
	gameTimeResidual = 0;
	memset( userCmds, 0, sizeof( userCmds ) );

	for ( int i = 0; i < MAX_ASYNC_CLIENTS; i++ ) {
		sessLocal.mapSpawnData.userInfo[ i ].Clear();
	}

	sessLocal.mapSpawnData.serverInfo = serverSI;
}

/*
==================
idAsyncClient::ProcessGameInitMessage

The server let us in, or changes the map
==================
*/
void idAsyncClient::ProcessGameInitMessage( const idBitMsg &msg ) {
	int serverGameInitId, serverGameFrame, serverGameTime;
	idDict serverSI;
	idBitMsg outMsg;
	byte msgBuf[MAX_MESSAGE_SIZE];

	clientNum = msg.ReadByte();
	if ( clientNum < 0 || clientNum >= MAX_ASYNC_CLIENTS ) {
		clientNum = 0;
		common->Error( "bad client number from server" );
	}
	serverGameInitId = msg.ReadInt();
	serverGameFrame = msg.ReadInt();
	serverGameTime = msg.ReadInt();
	msg.ReadDeltaDict( serverSI, NULL );

	if ( clientState == CS_CONNECTING ) {
		// it may have been full before
		SetConnectionError( CONNECTION_OK, "" );
		common->Printf( "connected to %s with %d ping\n", Sys_NetAdrToString( serverAddress ), channel.GetPing() );
		channel.SetTimeout( idAsyncNetwork::clientServerTimeout.GetInteger() );
		clientPredictTime = clientPrediction = idMath::ClampInt( 0, idAsyncNetwork::clientMaxPrediction.GetInteger(), channel.GetPing() );
	}
	clientState = CS_CONNECTED;

	InitGame( serverGameInitId, serverGameFrame, serverGameTime, serverSI );

	if ( idAsyncNetwork::verbose.GetInteger() ) {
		common->Printf( "received gameinit, gameInitId = %d, gameFrame = %d, gameTime = %d\n", gameInitId, gameFrame, gameTime );
	}

	// mute sound
	soundSystem->SetMute( true );

	// load map
	session->SetGUI( NULL, NULL );
	sessLocal.ExecuteMapChange();

	// the server sends snapshots from now on
	outMsg.Init( msgBuf, sizeof( msgBuf ) );
	outMsg.WriteByte( CLIENT_RELIABLE_MESSAGE_READY );
	outMsg.WriteInt( gameInitId );
	// the game knows the name of the player from the start
	sessLocal.mapSpawnData.userInfo[ clientNum ] = *cvarSystem->MoveCVarsToDict( CVAR_USERINFO );
	cvarSystem->ClearModifiedFlags( CVAR_USERINFO );
	outMsg.WriteDeltaDict( sessLocal.mapSpawnData.userInfo[ clientNum ], NULL );
	channel.SendReliableMessage( outMsg );

	lastPacketTime = clientTime;
}

/*
==================
idAsyncClient::ProcessUnreliableServerMessage
==================
*/
void idAsyncClient::ProcessUnreliableServerMessage( const idBitMsg &msg ) {
	int i, j, index, id, numDuplicatedUsercmds, aheadOfServer, numUsercmds, delta;
	int serverGameInitId;
	usercmd_t *last;

	serverGameInitId = msg.ReadInt();

	id = msg.ReadByte();
	switch( id ) {
		case SERVER_UNRELIABLE_MESSAGE_SNAPSHOT: {
			// if the snapshot is from a different game
			if ( serverGameInitId != gameInitId ) {
				if ( idAsyncNetwork::verbose.GetInteger() ) {
					common->Printf( "ignoring snapshot with != gameInitId\n" );
				}
				break;
			}

			snapshotSequence = msg.ReadInt();
			snapshotGameFrame = msg.ReadInt();
			snapshotGameTime = msg.ReadInt();
			numDuplicatedUsercmds = msg.ReadByte();
			aheadOfServer = msg.ReadShort();

			// read the game snapshot
			game->ClientReadSnapshot( clientNum, snapshotSequence, snapshotGameFrame, snapshotGameTime, numDuplicatedUsercmds, aheadOfServer, msg );

			// read user commands of other clients from the snapshot
			for ( last = NULL, i = msg.ReadByte(); i != MAX_ASYNC_CLIENTS; i = msg.ReadByte() ) {
				// also at the end of the message, where -1 is read
				if ( i < 0 || i > MAX_ASYNC_CLIENTS ) {
					common->Error( "snapshot %d contains user commands for bad client %d", snapshotSequence, i );
				}
				numUsercmds = msg.ReadByte();
				if ( numUsercmds < 0 || numUsercmds > MAX_USERCMD_RELAY ) {
					common->Error( "snapshot %d contains too many user commands for client %d", snapshotSequence, i );
					break;
				}
				for ( j = 0; j < numUsercmds; j++ ) {
					index = ( snapshotGameFrame + j ) & ( MAX_USERCMD_BACKUP - 1 );
					idAsyncNetwork::ReadUserCmdDelta( msg, userCmds[index][i], last );
					userCmds[index][i].gameFrame = snapshotGameFrame + j;
					userCmds[index][i].duplicateCount = 0;
					last = &userCmds[index][i];
				}
				// clear all user commands after the ones just read from the snapshot
				for ( j = numUsercmds; j < MAX_USERCMD_BACKUP; j++ ) {
					index = ( snapshotGameFrame + j ) & ( MAX_USERCMD_BACKUP - 1 );
					userCmds[index][i].gameFrame = 0;
					userCmds[index][i].gameTime = 0;
				}
			}

			// if this is the first snapshot after a game init was received
			if ( clientState == CS_CONNECTED ) {
				gameTimeResidual = 0;
				clientState = CS_INGAME;
				assert( !sessLocal.GetActiveMenu( ) );
				if ( idAsyncNetwork::verbose.GetInteger() ) {
					common->Printf( "received first snapshot, gameInitId = %d, gameFrame %d gameTime %d\n", gameInitId, snapshotGameFrame, snapshotGameTime );
				}
			}

			// if the snapshot is newer than the clients current game time
			if ( gameTime < snapshotGameTime || gameTime > snapshotGameTime + idAsyncNetwork::clientMaxPrediction.GetInteger() ) {
				gameFrame = snapshotGameFrame;
				gameTime = snapshotGameTime;
				gameTimeResidual = idMath::ClampInt( -idAsyncNetwork::clientMaxPrediction.GetInteger(), idAsyncNetwork::clientMaxPrediction.GetInteger(), gameTimeResidual );
				clientPredictTime = idMath::ClampInt( -idAsyncNetwork::clientMaxPrediction.GetInteger(), idAsyncNetwork::clientMaxPrediction.GetInteger(), clientPredictTime );
			}

			// adjust the client prediction time based on the snapshot time
			clientPrediction -= ( 1 - ( INTSIGNBITSET( aheadOfServer - idAsyncNetwork::clientPrediction.GetInteger() ) << 1 ) );
			clientPrediction = idMath::ClampInt( idAsyncNetwork::clientPrediction.GetInteger(), idAsyncNetwork::clientMaxPrediction.GetInteger(), clientPrediction );
			delta = gameTime - ( snapshotGameTime + clientPrediction );
			clientPredictTime -= ( delta / PREDICTION_FAST_ADJUST ) + ( 1 - ( INTSIGNBITSET( delta ) << 1 ) );

			lastSnapshotTime = clientTime;

			if ( idAsyncNetwork::verbose.GetInteger() == 2 ) {
				common->Printf( "received snapshot, gameInitId = %d, gameFrame = %d, gameTime = %d\n", gameInitId, gameFrame, gameTime );
			}

			if ( numDuplicatedUsercmds && ( idAsyncNetwork::verbose.GetInteger() == 2 ) ) {
				common->Printf( "server duplicated %d user commands before snapshot %d\n", numDuplicatedUsercmds, snapshotGameFrame );
			}
			break;
		}
		default: {
			common->Printf( "unknown unreliable server message %d\n", id );
			break;
		}
	}
}

/*
===============
idAsyncClient::ReadLocalizedServerString
===============
*/
void idAsyncClient::ReadLocalizedServerString( const idBitMsg &msg, char *out, int maxLen ) {
	msg.ReadString( out, maxLen );
	// look up localized string. if the message is not an #str_ format, we'll just get it back unchanged
	const char *localized = common->GetLanguageDict()->GetString( out );
	if ( localized != out ) {
		idStr::Copynz( out, localized, maxLen );
	}
}

/*
==================
idAsyncClient::ProcessReliableServerMessage
==================
*/
void idAsyncClient::ProcessReliableServerMessage( const idBitMsg &msg ) {
	int id = msg.ReadByte();

	switch( id ) {
		case SERVER_RELIABLE_MESSAGE_REFUSED: {
			if ( clientState == CS_CONNECTING ) {
				ProcessRefusedMessage( msg );
			}
			return;
		}
		case SERVER_RELIABLE_MESSAGE_GAMEINIT: {
			ProcessGameInitMessage( msg );
			return;
		}
	}

	if ( clientState < CS_CONNECTED ) {
		common->Printf( "unexpected reliable message %d from server\n", id );
		return;
	}

	switch( id ) {
		case SERVER_RELIABLE_MESSAGE_CLIENTINFO: {
			int clientNum;
			clientNum = msg.ReadByte();
			if ( clientNum < 0 || clientNum >= MAX_ASYNC_CLIENTS ) {
				common->Error( "bad client number %d from server", clientNum );
			}

			idDict &info = sessLocal.mapSpawnData.userInfo[ clientNum ];
			bool haveBase = ( msg.ReadBits( 1 ) != 0 );

#if ID_CLIENTINFO_TAGS
			int checksum = info.Checksum();
			int srv_checksum = msg.ReadInt();
			if ( checksum != srv_checksum ) {
				common->DPrintf( "SERVER_RELIABLE_MESSAGE_CLIENTINFO %d (haveBase: %s): != checksums srv: 0x%x local: 0x%x\n", clientNum, haveBase ? "true" : "false", checksum, srv_checksum );
				info.Print();
			} else {
				common->DPrintf( "SERVER_RELIABLE_MESSAGE_CLIENTINFO %d (haveBase: %s): checksums ok 0x%x\n", clientNum, haveBase ? "true" : "false", checksum );
			}
#endif

			if ( haveBase ) {
				msg.ReadDeltaDict( info, &info );
			} else {
				msg.ReadDeltaDict( info, NULL );
			}

			// server forces us to a different userinfo
			if ( clientNum == idAsyncClient::clientNum ) {
				common->DPrintf( "local user info modified by server\n" );
				cvarSystem->SetCVarsFromDict( info, CVAR_USERINFO );
				cvarSystem->ClearModifiedFlags( CVAR_USERINFO ); // don't emit back
			}
			game->SetUserInfo( clientNum, info, true, false );
			break;
		}
		case SERVER_RELIABLE_MESSAGE_SYNCEDCVARS: {
			idDict &info = sessLocal.mapSpawnData.syncedCVars;
			msg.ReadDeltaDict( info, &info );
			cvarSystem->SetCVarsFromDict( info, CVAR_NETWORKSYNC );
			if ( !idAsyncNetwork::allowCheats.GetBool() ) {
				cvarSystem->ResetFlaggedVariables( CVAR_CHEAT );
			}
			break;
		}
		case SERVER_RELIABLE_MESSAGE_DISCONNECT: {
			int clientNum;
			char string[MAX_STRING_CHARS];
			clientNum = msg.ReadInt( );
			const connectionError_t error = msg.ReadByte() == CONNECTION_KICKED ? CONNECTION_KICKED : CONNECTION_CLOSED;
			ReadLocalizedServerString( msg, string, MAX_STRING_CHARS );
			if ( clientNum == idAsyncClient::clientNum ) {
				ConnectionFailed( error, string, "#str_04319" );
			} else if ( clientNum >= 0 && clientNum < MAX_ASYNC_CLIENTS ) {
				common->Printf( "client %d %s\n", clientNum, string );
				sessLocal.mapSpawnData.userInfo[ clientNum ].Clear();
			}
			break;
		}
		case SERVER_RELIABLE_MESSAGE_APPLYSNAPSHOT: {
			int sequence;
			sequence = msg.ReadInt();
			if ( !game->ClientApplySnapshot( clientNum, sequence ) ) {
				session->Stop();
				common->Error( "couldn't apply snapshot %d", sequence );
			}
			break;
		}
		case SERVER_RELIABLE_MESSAGE_RELOAD: {
			if ( idAsyncNetwork::verbose.GetBool() ) {
				common->Printf( "got MESSAGE_RELOAD from server\n" );
			}
			// the server restarts to load an addon. This tries to connect until it is back
			Reconnect();
			break;
		}
		case SERVER_RELIABLE_MESSAGE_ENTERGAME: {
			game->SetUserInfo( clientNum, sessLocal.mapSpawnData.userInfo[ clientNum ], true, false );
			break;
		}
		case SERVER_RELIABLE_MESSAGE_GAME: {
			game->ClientProcessReliableMessage( clientNum, msg );
			break;
		}
		default: {
			common->Printf( "unknown reliable server message %d\n", id );
			break;
		}
	}
}

/*
==================
idAsyncClient::ProcessRefusedMessage
==================
*/
void idAsyncClient::ProcessRefusedMessage( const idBitMsg &msg ) {
	char		string[ MAX_STRING_CHARS ];
	int			reason, gameReply;
	const char	*retpass;

	reason = msg.ReadInt();
	gameReply = msg.ReadInt();
	ReadLocalizedServerString( msg, string, MAX_STRING_CHARS );

	// SetupConnection() tries again after a while, unless this disconnects
	channel.Shutdown();
	lastConnectTime = lastAnswerTime = clientTime;

	if ( reason == SERVER_REFUSED_BY_GAME && gameReply == ALLOW_BADPASS ) {
		if ( !idAsyncNetwork::showMessages.GetBool() ) {
			ConnectionFailed( CONNECTION_BAD_PASSWORD, string, "#str_04323" );
			return;
		}
		ShowConnectStatus( string );
		SetConnectionError( CONNECTION_BAD_PASSWORD, string );
		retpass = session->MessageBox( MSG_PROMPT, common->GetLanguageDict()->GetString ( "#str_04321" ), string, true, "passprompt_ok" );
		if ( retpass ) {
			// #790
			cvarSystem->SetCVarString( "password", "" );
			cvarSystem->SetCVarString( "password", retpass );
			// not earlier, retpass is a buffer that the next message box overwrites
			SetConnectionError( CONNECTION_OK, "" );
			ShowConnectStatus( va( common->GetLanguageDict()->GetString( "#str_06749" ), Sys_NetAdrToString( serverAddress ) ) );
		} else {
			cmdSystem->BufferCommandText( CMD_EXEC_NOW, "disconnect" );
		}
	} else if ( reason == SERVER_REFUSED_BY_GAME && gameReply == ALLOW_NO ) {
		ConnectionFailed( CONNECTION_REFUSED, string, "#str_06735" );
	} else if ( reason == SERVER_REFUSED_BADVERSION ) {
		// asking again won't help
		ConnectionFailed( CONNECTION_BAD_VERSION, string, "#str_06735" );
	} else {
		// the GUI has an abort button
		common->Printf( "%s\n", string );
		SetConnectionError( reason == SERVER_REFUSED_FULL ? CONNECTION_SERVER_FULL : CONNECTION_NOT_READY, string );
		ShowConnectStatus( string );
	}
}

/*
==================
idAsyncClient::ProcessInfoResponseMessage
==================
*/
void idAsyncClient::ProcessInfoResponseMessage( const netadr_t from, const idBitMsg &msg ) {
	int i, protocol, index;
	networkServer_t serverInfo;
	bool verbose = false;

	if ( from.type == NA_LOOPBACK || cvarSystem->GetCVarBool( "developer" ) ) {
		verbose = true;
	}

	serverInfo.clients = 0;
	serverInfo.adr = from;
	serverInfo.adr.port -= SERVER_INFO_PORT_OFFSET;	// the port to connect to
	serverInfo.challenge = msg.ReadInt();			// challenge
	protocol = msg.ReadInt();
	if ( protocol != ASYNC_PROTOCOL_VERSION ) {
		common->Printf( "server %s ignored - protocol %d.%d, expected %d.%d\n", Sys_NetAdrToString( serverInfo.adr ), protocol >> 16, protocol & 0xffff, ASYNC_PROTOCOL_MAJOR, ASYNC_PROTOCOL_MINOR );
		return;
	}
	msg.ReadDeltaDict( serverInfo.serverInfo, NULL );

	if ( verbose ) {
		common->Printf( "server IP = %s\n", Sys_NetAdrToString( serverInfo.adr ) );
		serverInfo.serverInfo.Print();
	}
	for ( i = msg.ReadByte(); i >= 0 && i < MAX_ASYNC_CLIENTS && serverInfo.clients < MAX_ASYNC_CLIENTS; i = msg.ReadByte() ) {
		serverInfo.pings[ serverInfo.clients ] = msg.ReadShort();
		serverInfo.rate[ serverInfo.clients ] = msg.ReadInt();
		msg.ReadString( serverInfo.nickname[ serverInfo.clients ], MAX_NICKLEN );
		if ( verbose ) {
			common->Printf( "client %2d: %s, ping = %d, rate = %d\n", i, serverInfo.nickname[ serverInfo.clients ], serverInfo.pings[ serverInfo.clients ], serverInfo.rate[ serverInfo.clients ] );
		}
		serverInfo.clients++;
	}
	index = serverList.InfoResponse( serverInfo );

	if ( index < 0 ) {
		return;
	}

	common->Printf( "%d: server %s - protocol %d.%d - %s\n", index, Sys_NetAdrToString( serverInfo.adr ), protocol >> 16, protocol & 0xffff, serverInfo.serverInfo.GetString( "si_name" ) );
}

/*
==================
idAsyncClient::ProcessInfoMessages

Answers to GetServerInfo() and GetLANServers()
==================
*/
void idAsyncClient::ProcessInfoMessages( void ) {
	int			size;
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];
	char		string[MAX_STRING_CHARS];
	netadr_t	from;

	while( infoPort.GetPacket( from, msgBuf, size, sizeof( msgBuf ) ) ) {
		msg.Init( msgBuf, sizeof( msgBuf ) );
		msg.SetSize( size );
		msg.BeginReading();
		msg.ReadString( string, sizeof( string ) );
		if ( idStr::Icmp( string, "infoResponse" ) == 0 ) {
			ProcessInfoResponseMessage( from, msg );
		}
	}
}

/*
==================
idAsyncClient::ProcessServerMessages
==================
*/
void idAsyncClient::ProcessServerMessages( void ) {
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];
	bool		reliable;

	msg.Init( msgBuf, sizeof( msgBuf ) );

	while( channel.ReceiveMessage( msg, reliable ) ) {
		lastPacketTime = clientTime;
		if ( reliable ) {
			ProcessReliableServerMessage( msg );
		} else if ( clientState >= CS_CONNECTED ) {
			ProcessUnreliableServerMessage( msg );
		}
	}

	// while connecting, SetupConnection() tries again
	if ( clientState < CS_CONNECTED ) {
		return;
	}

	switch( channel.GetState() ) {
		case CHANNEL_CLOSED_BY_PEER:
			ConnectionFailed( CONNECTION_CLOSED, "#str_04320", "#str_04329" );
			break;
		case CHANNEL_LOST:
			ConnectionFailed( CONNECTION_LOST, "#str_04328", "#str_04329" );
			break;
		default:
			break;
	}
}

/*
==================
idAsyncClient::SetConnectionError
==================
*/
void idAsyncClient::SetConnectionError( connectionError_t error, const char *text ) {
	connectionError = error;
	connectionErrorText = common->GetLanguageDict()->GetString( text );
}

/*
==================
idAsyncClient::ConnectionFailed

Also when the server ends a connection
==================
*/
void idAsyncClient::ConnectionFailed( connectionError_t error, const char *text, const char *title ) {
	SetConnectionError( error, text );
	common->Printf( "%s\n", GetConnectionErrorText() );

	session->StopBox();
	if ( idAsyncNetwork::showMessages.GetBool() ) {
		session->MessageBox( MSG_OK, GetConnectionErrorText(), common->GetLanguageDict()->GetString( title ), true );
	}
	cmdSystem->BufferCommandText( CMD_EXEC_NOW, "disconnect" );
}

/*
==================
idAsyncClient::SetupConnection
==================
*/
void idAsyncClient::SetupConnection( void ) {
	idBitMsg	msg;
	byte		msgBuf[MAX_MESSAGE_SIZE];

	const int timeout = idAsyncNetwork::clientConnectTimeout.GetInteger();
	if ( timeout > 0 && clientTime - lastAnswerTime >= SEC2MS( timeout ) ) {
		ConnectionFailed( CONNECTION_NO_ANSWER, "#str_06750", "#str_06735" );
		return;
	}

	switch( channel.GetState() ) {
		case CHANNEL_CLOSED:
			if ( clientTime - lastConnectTime >= SETUP_CONNECTION_RESEND_TIME ) {
				common->Printf( "connecting to %s\n", Sys_NetAdrToString( serverAddress ) );
				channel.Connect( serverAddress );
				lastConnectTime = clientTime;
				connectSent = false;
			}
			break;
		case CHANNEL_CONNECTING:
			break;
		case CHANNEL_CONNECTED:
			if ( connectSent ) {
				break;
			}
			msg.Init( msgBuf, sizeof( msgBuf ) );
			msg.WriteByte( CLIENT_RELIABLE_MESSAGE_CONNECT );
			msg.WriteInt( ASYNC_PROTOCOL_VERSION );
			msg.WriteString( cvarSystem->GetCVarString( "fs_game" ) );
			msg.WriteInt( clientDataChecksum );
			msg.WriteInt( idAsyncNetwork::clientMaxRate.GetInteger() );
			msg.WriteString( cvarSystem->GetCVarString( "com_guid" ) );
			msg.WriteString( cvarSystem->GetCVarString( "password" ), -1, false );
			channel.SendReliableMessage( msg );
			connectSent = true;
			break;
		default:
			// try again
			channel.Shutdown();
			lastConnectTime = clientTime;
			break;
	}
}

/*
==================
idAsyncClient::SendReliableGameMessage
==================
*/
void idAsyncClient::SendReliableGameMessage( const idBitMsg &msg ) {
	idBitMsg	outMsg;
	byte		msgBuf[MAX_MESSAGE_SIZE];

	if ( clientState < CS_INGAME ) {
		return;
	}

	outMsg.Init( msgBuf, sizeof( msgBuf ) );
	outMsg.WriteByte( CLIENT_RELIABLE_MESSAGE_GAME );
	outMsg.WriteData( msg.GetData(), msg.GetSize() );
	if ( !channel.SendReliableMessage( outMsg ) ) {
		common->Error( "client->server reliable messages overflow\n" );
	}
}

/*
==================
idAsyncClient::UpdateTime
==================
*/
int idAsyncClient::UpdateTime( int clamp ) {
	int time, msec;

	time = Sys_Milliseconds();
	msec = idMath::ClampInt( 0, clamp, time - realTime );
	realTime = time;
	clientTime += msec;
	return msec;
}

/*
==================
idAsyncClient::RunFrame
==================
*/
void idAsyncClient::RunFrame( void ) {
	ProcessInfoMessages();
	serverList.RunFrame();

	if ( clientState == CS_DISCONNECTED ) {
		return;
	}

	gameTimeResidual += UpdateTime( 100 );

	// process incoming messages until enough time lapsed to run a new game frame
	while( 1 ) {
		Net_RunFrame();
		ProcessServerMessages();
		if ( clientState == CS_DISCONNECTED ) {
			return;
		}

		gameTimeResidual += UpdateTime( 100 );
		if ( clientState < CS_INGAME || gameTimeResidual + clientPredictTime >= USERCMD_MSEC ) {
			break;
		}
		Sys_Sleep( 1 );
	}

	if ( clientState < CS_INGAME ) {
		if ( clientState < CS_CONNECTED ) {
			SetupConnection();
		}
		// also need to read mouse for the connecting guis
		usercmdGen->GetDirectUsercmd();
		gameTimeResidual = 0;
		// nothing else limits the frame rate now
		Sys_Sleep( 1 );
		return;
	}

	// check for user info changes
	if ( cvarSystem->GetModifiedFlags() & CVAR_USERINFO ) {
		game->ThrottleUserInfo( );
		SendUserInfoToServer( );
		game->SetUserInfo( clientNum, sessLocal.mapSpawnData.userInfo[ clientNum ], true, false );
		cvarSystem->ClearModifiedFlags( CVAR_USERINFO );
	}

	if ( gameTimeResidual + clientPredictTime >= USERCMD_MSEC ) {
		lastFrameDelta = 0;
	}

	// generate user commands for the predicted time
	while ( gameTimeResidual + clientPredictTime >= USERCMD_MSEC ) {

		// send the user commands of this client to the server
		SendUsercmdsToServer();

		// update time
		gameFrame++;
		gameTime += USERCMD_MSEC;
		gameTimeResidual -= USERCMD_MSEC;

		// run from the snapshot up to the local game frame
		while ( snapshotGameFrame < gameFrame ) {

			lastFrameDelta++;

			// duplicate usercmds for clients if no new ones are available
			DuplicateUsercmds( snapshotGameFrame, snapshotGameTime );

			// indicate the last prediction frame before a render
			bool lastPredictFrame = ( snapshotGameFrame + 1 >= gameFrame && gameTimeResidual + clientPredictTime < USERCMD_MSEC );

			// run client prediction
			gameReturn_t ret = game->ClientPrediction( clientNum, userCmds[ snapshotGameFrame & ( MAX_USERCMD_BACKUP - 1 ) ], lastPredictFrame );

			idAsyncNetwork::ExecuteSessionCommand( ret.sessionCommand );

			snapshotGameFrame++;
			snapshotGameTime += USERCMD_MSEC;
		}
	}
}
