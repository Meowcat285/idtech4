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

#ifndef __SERVERSCAN_H__
#define __SERVERSCAN_H__

/*
===============================================================================

	Finds servers in the local network, and asks single ones for their details.
	idAsyncClient sends and receives the packets. What a list of servers looks
	like is up to the game.

===============================================================================
*/

typedef struct {
	netadr_t	adr;
	idStr		address;					// adr as text
	idDict		serverInfo;					// cvars with CVAR_SERVERINFO, from the server and so not to be trusted
	int			ping;
	int			clients;
	char		nickname[ MAX_ASYNC_CLIENTS ][ MAX_NICKLEN ];
	short		pings[ MAX_ASYNC_CLIENTS ];
	int			rate[ MAX_ASYNC_CLIENTS ];
	int			challenge;
} networkServer_t;

class idServerScan : public idList<networkServer_t> {
public:
						idServerScan( );

						// adds or updates a server and returns its number, or -1 if nobody asked for it
	int					InfoResponse( networkServer_t &server );

	void				Clear( );

						// called each frame, ends searches after a while
	void				RunFrame( );

						// true while answers can still arrive
	bool				IsSearching( ) const { return searches.Num() > 0; }

						// both return the challenge to send with the question
	int					StartLANScan( );			// also clears the list
	int					StartQuery( );				// for a single server

private:
	static const int	REPLY_TIMEOUT		= 2000;		// milliseconds to wait for answers
	static const int	MAX_SERVERS			= 512;
	static const int	MAX_SEARCHES		= 64;

	typedef struct {
		int				challenge;
		int				startTime;
	} search_t;

	idList<search_t>	searches;
	int					lastChallenge;

	int					StartSearch( );
};

#endif /* !__SERVERSCAN_H__ */
